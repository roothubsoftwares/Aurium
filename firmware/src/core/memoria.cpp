#include "memoria.h"

#include <Arduino.h>
#include "esp_heap_caps.h"
#include "multi_heap.h"
#include "soc/soc_memory_layout.h"

extern "C" void* registered_heaps;  // o começo da lista de heaps

namespace memoria {

Estado ler() {
    const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    return {
        heap_caps_get_free_size(caps),
        heap_caps_get_largest_free_block(caps),
        heap_caps_get_minimum_free_size(caps),
    };
}

bool cabeTls() {
    const Estado e = ler();
    return e.livre >= 82 * 1024 && e.maiorBloco >= 32 * 1024;
}

namespace {
size_t g_limpos = 0;
uint32_t g_us = 0;
bool g_defeito = false, g_inteira = true;

// O teste do boot usa toda a RAM, e a "menor marca" ficaria em zero para sempre. O ESP-IDF não tem
// como recomeçá-la: aqui ela é ajustada no próprio registro do heap, só se ele estiver onde se
// espera (os valores lidos batem com os das funções públicas).
struct Heap {  // heap_t do ESP-IDF 4.4 (heap_private.h)
    uint32_t caps[SOC_MEMORY_TYPE_NO_PRIOS];
    intptr_t ini, fim;
    portMUX_TYPE trava;
    multi_heap_handle_t heap;
    Heap* prox;
};
void zerarMenorMarca() {
    for (Heap* h = (Heap*)registered_heaps; h; h = h->prox) {
        if (!h->heap || (intptr_t)h->heap < h->ini || (intptr_t)h->heap >= h->fim) continue;
        size_t* m = (size_t*)h->heap;  // trava, livre, menor marca...
        // As públicas descontam até 12 bytes por bloco (a proteção contra estouro).
        if (m[1] - multi_heap_free_size(h->heap) > 12 || m[2] - multi_heap_minimum_free_size(h->heap) > 12) continue;
        m[2] = m[1];
    }
}
}  // namespace

void limparNoBoot() {
    constexpr uint32_t CAPS = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    constexpr int MAX = 32;
    void* bloco[MAX];
    int n = 0;
    const uint32_t t0 = micros();
    g_inteira = heap_caps_check_integrity_all(false);
    while (n < MAX) {
        const size_t t = heap_caps_get_largest_free_block(CAPS) & ~3u;
        if (t < 256) break;
        uint32_t* p = (uint32_t*)heap_caps_malloc(t, CAPS);
        if (!p) break;
        for (uint32_t v : {0xAAAAAAAAu, 0x55555555u, 0u}) {
            for (size_t i = 0; i < t / 4; i++) ((volatile uint32_t*)p)[i] = v;
            for (size_t i = 0; i < t / 4; i++) if (((volatile uint32_t*)p)[i] != v) g_defeito = true;
        }
        bloco[n++] = p;
        g_limpos += t;
    }
    while (n) heap_caps_free(bloco[--n]);
    zerarMenorMarca();
    g_us = micros() - t0;
}

void relatarBoot() {
    Serial.printf("[mem] boot limpo: %u KB testados e zerados em %u ms%s%s\n", (unsigned)(g_limpos / 1024),
                  (unsigned)(g_us / 1000), g_inteira ? "" : ", HEAP CORROMPIDO", g_defeito ? ", RAM COM DEFEITO" : "");
}

bool defeito() { return g_defeito || !g_inteira; }

void imprimir(const char* rotulo) {
    Estado e = ler();
    Serial.printf("[mem] %-12s livre=%.1f KB maior=%.1f KB menor=%.1f KB\n", rotulo,
                  e.livre / 1024.0f, e.maiorBloco / 1024.0f, e.menorMarca / 1024.0f);
}

}  // namespace memoria

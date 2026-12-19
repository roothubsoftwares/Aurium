#include "memoria.h"

#include <Arduino.h>
#include "esp_heap_caps.h"

namespace memoria {

Estado ler() {
    const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    return {
        heap_caps_get_free_size(caps),
        heap_caps_get_largest_free_block(caps),
        heap_caps_get_minimum_free_size(caps),
    };
}

void imprimir(const char* rotulo) {
    Estado e = ler();
    Serial.printf("[mem] %-12s livre=%.1f KB maior=%.1f KB menor=%.1f KB\n", rotulo,
                  e.livre / 1024.0f, e.maiorBloco / 1024.0f, e.menorMarca / 1024.0f);
}

}  // namespace memoria

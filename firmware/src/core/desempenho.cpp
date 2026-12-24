#include "desempenho.h"

#include <Arduino.h>
#include <esp_freertos_hooks.h>
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <lwip/netif.h>
#include <lwip/pbuf.h>
#include "memoria.h"

namespace desempenho {

namespace {

// Os ganchos rodam na interrupção do relógio, que continua durante uma gravação na flash: código e
// dados na RAM.
DRAM_ATTR volatile uint32_t g_ticks[2], g_ocupado[2];
DRAM_ATTR TaskHandle_t g_ociosa[2];
void IRAM_ATTR contar(int n) {
    g_ticks[n] = g_ticks[n] + 1;
    if (xTaskGetCurrentTaskHandleForCPU(n) != g_ociosa[n]) g_ocupado[n] = g_ocupado[n] + 1;
}
void IRAM_ATTR gancho0() { contar(0); }
void IRAM_ATTR gancho1() { contar(1); }

volatile uint32_t g_recebidos = 0, g_enviados = 0;  // cada um é escrito por uma tarefa só
netif_input_fn g_entrada = nullptr;
netif_linkoutput_fn g_saida = nullptr;
err_t entrada(struct pbuf* p, struct netif* n) {
    g_recebidos = g_recebidos + p->tot_len;
    return g_entrada(p, n);
}
err_t saida(struct netif* n, struct pbuf* p) {
    g_enviados = g_enviados + p->tot_len;
    return g_saida(n, p);
}
// A interface refaz os ponteiros quando o Wi-Fi liga: confere a cada amostra.
void contarRede() {
    esp_netif_t* e = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    struct netif* n = e ? (struct netif*)esp_netif_get_netif_impl(e) : nullptr;
    if (!n) return;
    if (n->input && n->input != entrada) { g_entrada = n->input; n->input = entrada; }
    if (n->linkoutput && n->linkoutput != saida) { g_saida = n->linkoutput; n->linkoutput = saida; }
}

uint8_t g_cpu[AMOSTRAS], g_mem[AMOSTRAS];
uint16_t g_rede[AMOSTRAS];
uint32_t g_n = 0, g_ultima = 0;

}  // namespace

void iniciar() {
    for (int i = 0; i < 2; i++) g_ociosa[i] = xTaskGetIdleTaskHandleForCPU(i);
    esp_register_freertos_tick_hook_for_cpu(gancho0, 0);
    esp_register_freertos_tick_hook_for_cpu(gancho1, 1);
    g_ultima = millis();
}

void atualizar() {
    const uint32_t passou = millis() - g_ultima;
    if (passou < 1000) return;
    g_ultima = millis();
    static uint32_t ticks, ocupado, bytes;
    const uint32_t t = g_ticks[0] + g_ticks[1], o = g_ocupado[0] + g_ocupado[1], b = g_recebidos + g_enviados;
    const int k = g_n % AMOSTRAS;
    g_cpu[k] = t != ticks ? min(100u, (unsigned)((o - ocupado) * 100 / (t - ticks))) : 0;
    g_mem[k] = 100 - memoria::ler().livre / (ESP.getHeapSize() / 100);
    g_rede[k] = min(65535u, (unsigned)((uint64_t)(b - bytes) * 10000 / 1024 / passou));
    ticks = t;
    ocupado = o;
    bytes = b;
    g_n++;
    contarRede();
}

uint32_t contador() { return g_n; }
int quantas() { return g_n < AMOSTRAS ? g_n : AMOSTRAS; }

int amostra(Medida m, int i) {
    if (i < 0 || i >= quantas()) return 0;
    const int k = (g_n - quantas() + i) % AMOSTRAS;
    return m == Medida::Cpu ? g_cpu[k] : m == Medida::Memoria ? g_mem[k] : g_rede[k];
}
int agora(Medida m) { return amostra(m, quantas() - 1); }

}  // namespace desempenho

#include "sistema.h"

#include <Arduino.h>
#include "esp_task_wdt.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "config.h"
#include "m5remote.h"
#include "memoria.h"
#include "shell_serial.h"
#include "wifi.h"

namespace sistema {

namespace {

constexpr uint32_t RELATORIO_RAM_MS = 10000;

uint32_t g_ultimoRelatorio = 0;
bool g_apagada = false;
bool g_bloqueio = false;
uint8_t g_brilho = 80;

}  // namespace

void iniciarVigia() {
    // O watchdog de tarefas do ESP-IDF já vem ligado (5 s); põe o loop do Arduino nele.
    if (esp_task_wdt_add(nullptr) == ESP_OK) Serial.println("[sistema] watchdog do loop ligado (5 s)");
    else Serial.println("[sistema] watchdog do loop: falhou");
}

void tick() {
    esp_task_wdt_reset();
    hal::atualizar();
    teclado::atualizar();
    shell_serial::atualizar();
    wifi::atualizar();
    m5remote::atualizar();

    const uint32_t agora = millis();
    const config::Aparelho& cfg = config::aparelho();
    const uint32_t parado = agora - teclado::ultimaAtividade();
    // 9.9: "Bloquear após" conta o tempo sem nenhuma tecla, mesmo com a tela acesa.
    if (cfg.bloquearSeg && parado >= cfg.bloquearSeg * 1000UL) g_bloqueio = true;
    if (!g_apagada && cfg.apagarTelaSeg && parado >= cfg.apagarTelaSeg * 1000UL) {
        g_apagada = true;
        if (!cfg.bloquearSeg) g_bloqueio = true;  // "Bloquear após: ao apagar a tela"
        hal::brilho(0);
        Serial.println("[sistema] tela apagada");
    } else if (g_apagada && parado < 50) {
        // Alguma tecla: acende e engole essa tecla.
        teclado::ignorarAteSoltar();
        g_apagada = false;
        hal::brilho(g_brilho);
        Serial.println("[sistema] tela acesa");
    }

    if (agora - g_ultimoRelatorio >= RELATORIO_RAM_MS) {
        g_ultimoRelatorio = agora;
        memoria::imprimir("periodico");
    }
    delay(10);
}

bool telaApagada() { return g_apagada; }
bool bloqueioPendente() { return g_bloqueio; }
void limparBloqueio() { g_bloqueio = false; }

uint8_t brilho() { return g_brilho; }

void definirBrilho(uint8_t valor) {
    g_brilho = valor;
    if (!g_apagada) hal::brilho(valor);
}

}  // namespace sistema

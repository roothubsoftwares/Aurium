#include "sistema.h"
#include "bateria.h"
#include "ota.h"
#include "pacotes.h"
#include "bluetooth.h"
#include "../ui/aviso_bluetooth.h"
#include "../ui/aviso_bateria.h"

#include <Arduino.h>
#include "esp_task_wdt.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "central.h"
#include "config.h"
#include "desempenho.h"
#include "dispositivos.h"
#include "inicio.h"
#include "m5remote.h"
#include "memoria.h"
#include "shell_serial.h"
#include "wifi.h"
#include "radio.h"
#include "registro.h"
#include "../ui/navegar.h"
#include "../ui/ponteiro.h"
#include "receptor.h"
#include "../ui/pedido_remoto.h"

namespace sistema {

namespace {

constexpr uint32_t RELATORIO_RAM_MS = 10000;

uint32_t g_ultimoRelatorio = 0;
bool g_apagada = false;
uint32_t g_atividadeAoApagar = 0;  // uma tecla depois disso acende, mesmo numa volta demorada
bool g_bloqueio = false;
bool g_saida = false;            // outra tela foi pedida (ui/navegar)
bool g_troca = false;            // o bloqueio no lugar terminou em "trocar de perfil"
bool (*g_noLugar)() = nullptr;   // roda a tela de bloqueio por cima da tela atual
bool g_pausado = false;
bool g_dentro = false;           // já dentro do bloqueio (o tick() dele não abre outro)
uint8_t g_brilho = 80;

}  // namespace

void iniciarVigia() {
    // O watchdog de tarefas do ESP-IDF já vem ligado (5 s); põe o loop do Arduino nele.
    if (esp_task_wdt_add(nullptr) == ESP_OK) Serial.println("[sistema] watchdog do loop ligado (5 s)");
    else Serial.println("[sistema] watchdog do loop: falhou");
}

void tick() {
    esp_task_wdt_reset();
    registro::inicioDaVolta();
    hal::atualizar();
    receptor::antes();
    teclado::atualizar();
    receptor::depois();          // o teclado e o mouse USB
    ponteiro::atualizar();
    dispositivos::atualizar();   // o botão G0 religa o teclado
    shell_serial::atualizar();
    wifi::atualizar();
    m5remote::atualizar();
    bluetooth::atualizar();
    central::verificar();        // o PC (modo central) instalando um app ou o sistema
    pedido_remoto::verificar();  // um PC pedindo pelo cabo: pop-up em qualquer tela
    aviso_bluetooth::verificar();  // o código de um celular pareando
    radio::atualizar();
    bateria::atualizar();
    desempenho::atualizar();     // o último minuto, para o Gerenciador de tarefas
    inicio::atualizar();
    aviso_bateria::verificar();  // 20% e 80% (9.12), por cima de qualquer tela
    navegar::verificar();        // print, ajuda e avisos pedidos por um atalho
    registro::atualizar();
    ota::tick();                 // a reserva do sistema no cartão, quando o aparelho está calmo
    pacotes::tick();             // o que falta baixar para o cartão, também na calma

    const uint32_t agora = millis();
    const config::Aparelho& cfg = config::aparelho();
    const uint32_t parado = agora - teclado::ultimaAtividade();
    // 9.9: "Bloquear após" conta o tempo sem nenhuma tecla, mesmo com a tela acesa.
    if (cfg.bloquearSeg && parado >= cfg.bloquearSeg * 1000UL) g_bloqueio = true;
    if (!g_apagada && cfg.apagarTelaSeg && parado >= cfg.apagarTelaSeg * 1000UL) {
        g_apagada = true;
        g_atividadeAoApagar = teclado::ultimaAtividade();
        if (!cfg.bloquearSeg) g_bloqueio = true;  // "Bloquear após: ao apagar a tela"
        hal::brilho(0);
        Serial.println("[sistema] tela apagada");
        registro::evento("Tela apagada por falta de uso");
    } else if (g_apagada && teclado::ultimaAtividade() != g_atividadeAoApagar) {
        // Alguma tecla: acende e engole essa tecla.
        teclado::ignorarAteSoltar();
        g_apagada = false;
        hal::brilho(g_brilho);
        Serial.println("[sistema] tela acesa");
        registro::evento("Tela acesa");
    }

    // Bloqueio no lugar: a tela de bloqueio abre aqui, por cima de qualquer tela, e quem
    // chamou o tick() continua do jeito que estava depois de desbloquear.
    if (g_bloqueio && g_noLugar && !g_pausado && !g_dentro && !g_troca) {
        g_dentro = true;
        registro::evento("Bloqueou a tela");
        const bool desbloqueou = g_noLugar();
        registro::evento(desbloqueou ? "Desbloqueou a tela" : "Saiu da conta pela tela de bloqueio");
        g_dentro = false;
        g_bloqueio = !desbloqueou;  // a tela de bloqueio limpa o pedido; a troca o mantém
        g_troca = !desbloqueou;
    }

    if (agora - g_ultimoRelatorio >= RELATORIO_RAM_MS) {
        g_ultimoRelatorio = agora;
        memoria::imprimir("periodico");
    }
    delay(10);
    registro::fimDaVolta();
}

bool telaApagada() { return g_apagada; }
bool bloqueado() { return g_dentro; }
bool bloqueioPendente() { return g_bloqueio || g_saida; }
void definirSaida(bool sim) { g_saida = sim; }
void limparBloqueio() { g_bloqueio = false; g_troca = false; }
void definirBloqueioNoLugar(bool (*fn)()) { g_noLugar = fn; }
void pausarBloqueioNoLugar(bool pausar) { g_pausado = pausar; }
void pedirBloqueio() { g_bloqueio = true; }
bool trocaPendente() { return g_troca; }

uint8_t brilho() { return g_brilho; }

void definirBrilho(uint8_t valor) {
    g_brilho = valor;
    if (!g_apagada) hal::brilho(valor);
}

bool g_fadePendente = false;

void apagarParaEntrar(int ms) {
    esmaecer(false, ms);
    g_fadePendente = true;
}

void acenderSePendente(int ms) {
    if (!g_fadePendente) return;
    g_fadePendente = false;
    esmaecer(true, ms);
}

void esmaecer(bool acender, int ms) {
    if (g_apagada) return;
    constexpr int PASSOS = 12;
    for (int i = 1; i <= PASSOS; i++) {
        const int k = acender ? i : PASSOS - i;
        hal::brilho((uint8_t)(g_brilho * k * k / (PASSOS * PASSOS)));  // curva suave para o olho
        delay(ms / PASSOS);
    }
}

}  // namespace sistema

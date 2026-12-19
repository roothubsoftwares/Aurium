#include "tela_boot.h"

#include <Arduino.h>
#include "../hal/hal.h"
#include "cores.h"

namespace tela_boot {

namespace {

constexpr uint32_t TEMPO_MINIMO_MS = 3000;
constexpr uint32_t PASSO_MS = 300;

constexpr int PONTO_Y = 116, PONTO_R = 4;
constexpr int PONTO_X[3] = {104, 120, 136};
constexpr uint16_t PONTO_COR[3] = {cor::BOOT_PONTO_1, cor::BOOT_PONTO_2, cor::BOOT_PONTO_3};

uint32_t g_inicio = 0;
uint32_t g_ultimoPasso = 0;
int g_passo = 0;

void desenharPontos() {
    auto& t = hal::tela();
    t.startWrite();
    for (int i = 0; i < 3; i++) {
        // A cada passo as cores andam um ponto para a direita; a do último volta ao primeiro.
        int corIndice = (i - g_passo % 3 + 3) % 3;
        t.fillCircle(PONTO_X[i], PONTO_Y, PONTO_R, PONTO_COR[corIndice]);
    }
    t.endWrite();
}

}  // namespace

void desenharFundoELogo() {
    auto& t = hal::tela();
    t.startWrite();
    t.fillScreen(cor::BOOT_FUNDO);
    t.fillCircle(120, 65, 24, cor::BRANCO);      // anel externo
    t.fillCircle(120, 65, 16, cor::BOOT_FUNDO);  // miolo
    t.fillRect(138, 59, 5, 30, cor::BRANCO);     // haste
    t.endWrite();
}

void mostrar() {
    g_inicio = millis();
    g_ultimoPasso = g_inicio;
    g_passo = 0;
    desenharFundoELogo();
    desenharPontos();
}

void animar() {
    uint32_t agora = millis();
    if (agora - g_ultimoPasso < PASSO_MS) return;
    g_ultimoPasso = agora;
    g_passo++;
    desenharPontos();
}

void esperarMinimo() {
    while (millis() - g_inicio < TEMPO_MINIMO_MS) {
        animar();
        delay(10);
    }
}

}  // namespace tela_boot

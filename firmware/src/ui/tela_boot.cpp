#include "tela_boot.h"

#include <Arduino.h>
#include <Preferences.h>
#include "../hal/hal.h"
#include "cores.h"
#include "icone_alfa.h"
#include "../recursos/gerado/recursos.h"

namespace tela_boot {

namespace {

constexpr uint32_t TEMPO_MINIMO_MS = 3000;
constexpr uint32_t PASSO_MS = 300;

// Layout da imagem de referência de 2026-12-19 (341x192, reduzida para 240x135).
constexpr int LOGO_X = 83, LOGO_Y = 22, LOGO_W = 74, LOGO_H = 73;  // logo "a" + "aurium"
constexpr int PONTO_Y = 113, PONTO_R = 3, PONTOS = 4;
constexpr int PONTO_X[PONTOS] = {107, 116, 125, 134};

uint32_t g_inicio = 0;
uint32_t g_ultimoPasso = 0;
int g_passo = 0;
bool g_escuro = false;  // o modo da última conta usada

void desenharPontos() {
    auto& t = hal::tela();
    t.startWrite();
    // O ponto na cor padrão anda para a direita a cada passo; do último volta ao primeiro.
    for (int i = 0; i < PONTOS; i++)
        t.fillCircle(PONTO_X[i], PONTO_Y, PONTO_R,
                     i == g_passo % PONTOS ? cor::DESTAQUE : cor::tema(g_escuro).trilho);
    t.endWrite();
}

}  // namespace

// Desenho antigo (fundo azul e "a" branco), que continua em Desligar e Dormir.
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
    Preferences n;
    n.begin("boot", false);
    g_escuro = n.getBool("escuro", false);
    n.end();
    const uint16_t f = cor::tema(g_escuro).fundo;
    auto& t = hal::tela();
    t.startWrite();
    t.fillScreen(f);
    icone_alfa::mascara(logo_boot, LOGO_W, LOGO_H, LOGO_X, LOGO_Y, cor::DESTAQUE, f);
    t.endWrite();
    desenharPontos();
}

void lembrarModo(bool escuro) {
    if (escuro == g_escuro) return;
    g_escuro = escuro;
    Preferences n;
    n.begin("boot", false);
    n.putBool("escuro", escuro);
    n.end();
}

void animar() {
    uint32_t agora = millis();
    if (agora - g_ultimoPasso < PASSO_MS) return;
    g_ultimoPasso = agora;
    g_passo++;
    desenharPontos();
}

bool minimoCumprido() { return millis() - g_inicio >= TEMPO_MINIMO_MS; }

void esperarMinimo() {
    while (millis() - g_inicio < TEMPO_MINIMO_MS) {
        animar();
        delay(10);
    }
}

}  // namespace tela_boot

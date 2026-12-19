#include "tela_energia.h"

#include <Arduino.h>
#include <SD.h>
#include "esp_sleep.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "cores.h"
#include "fundo.h"
#include "tela_boot.h"
#include "texto.h"

namespace tela_energia {

namespace {

// Igual à tela de carregamento, com a mensagem em duas linhas no lugar dos 3 pontos.
void mostrarMensagem(idioma::T l1, idioma::T l2) {
    tela_boot::desenharFundoELogo();
    const Fundo f = Fundo::cor(cor::BOOT_FUNDO);
    texto::desenhar(f, texto::Fonte::R14, idioma::tr(l1), 120, 100, cor::BRANCO, texto::Alinha::Centro);
    texto::desenhar(f, texto::Fonte::R14, idioma::tr(l2), 120, 117, cor::BRANCO, texto::Alinha::Centro);
}

// Passo 2 das duas opções: suspender e guardar os apps abertos em /usuarios/<conta>/sessao/
// (ainda não há apps), fechar o que estava sendo gravado no SD e desligar os rádios.
void prepararParaDesligar() {
    if (hal::sdMontado()) SD.end();
    Serial.println("[energia] SD fechado");
}

}  // namespace

void desligar() {
    Serial.println("[energia] desligar");
    prepararParaDesligar();
    mostrarMensagem(idioma::T::DesligarLinha1, idioma::T::DesligarLinha2);
    for (;;) {
        // Continua dando tick (watchdog e shell), mas descarta as teclas e não apaga a tela.
        sistema::tick();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {}
    }
}

void dormir() {
    Serial.println("[energia] dormir");
    prepararParaDesligar();
    mostrarMensagem(idioma::T::DormirLinha1, idioma::T::DormirLinha2);
    for (uint32_t t0 = millis(); millis() - t0 < 3000;) {
        sistema::tick();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {}
    }
    hal::brilho(0);
    hal::tela().sleep();
    Serial.println("[energia] sono profundo (G0 acorda)");
    Serial.flush();
    delay(50);
    // G0 (GPIO0) tem pull-up e vai a 0 ao apertar.
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
    esp_deep_sleep_start();
}

}  // namespace tela_energia

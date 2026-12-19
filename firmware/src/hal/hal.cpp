#include "hal.h"

#include <M5Cardputer.h>
#include <SD.h>
#include <SPI.h>

namespace hal {

namespace {
Modelo g_modelo = Modelo::Desconhecido;
bool g_sd = false;

// SD do Cardputer (clássico; o Adv usa os mesmos pinos, conferir no aparelho).
constexpr int SD_SCK = 40, SD_MISO = 39, SD_MOSI = 14, SD_CS = 12;
// FSPI (SPI2), o mesmo SPI padrão que a prova de conceito usa: o HSPI conflita com a tela.
SPIClass& g_spiSD = SPI;
}  // namespace

void iniciar() {
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);
    // Rotação 0 = paisagem com o teclado embaixo neste aparelho (a 1 deixava a imagem
    // deitada, conferido pelo usuário em 2026-12-18).
    M5Cardputer.Display.setRotation(0);

    switch (M5.getBoard()) {
        case m5::board_t::board_M5Cardputer: g_modelo = Modelo::Classico; break;
        case m5::board_t::board_M5CardputerADV: g_modelo = Modelo::Adv; break;
        default: g_modelo = Modelo::Desconhecido; break;
    }
}

void atualizar() { M5.update(); }

Modelo modelo() { return g_modelo; }

const char* nomeModelo() {
    switch (g_modelo) {
        case Modelo::Classico: return "M5 Cardputer";
        case Modelo::Adv: return "M5 Cardputer-Adv";
        default: return "desconhecido";
    }
}

M5GFX& tela() { return M5Cardputer.Display; }

void brilho(uint8_t valor) { M5Cardputer.Display.setBrightness(valor); }

void volume(uint8_t porcento) { M5Cardputer.Speaker.setVolume(porcento * 255 / 100); }

void bip() { M5Cardputer.Speaker.tone(2000, 60); }

int bateriaPorcento() { return M5.Power.getBatteryLevel(); }

bool carregando() { return M5.Power.isCharging() == m5::Power_Class::is_charging; }

bool montarSD() {
    if (g_sd) return true;
    g_spiSD.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    g_sd = SD.begin(SD_CS, g_spiSD, 25000000);
    return g_sd;
}

bool sdMontado() { return g_sd; }

}  // namespace hal

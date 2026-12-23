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

static LGFX_Sprite* g_desvio = nullptr;
LovyanGFX& tela() {
    if (g_desvio) return *g_desvio;
    return M5Cardputer.Display;
}
void desviar(LGFX_Sprite* s) { g_desvio = s; }

void dormirTela() { M5Cardputer.Display.sleep(); }

void brilho(uint8_t valor) { M5Cardputer.Display.setBrightness(valor); }

void volume(uint8_t porcento) { M5Cardputer.Speaker.setVolume(porcento * 255 / 100); }

void bip() { M5Cardputer.Speaker.tone(2000, 60); }
void tom(int hz, int ms) { M5Cardputer.Speaker.tone(hz, ms, 0, true); }

int bateriaPorcento() { return M5.Power.getBatteryLevel(); }

bool carregando() { return M5.Power.isCharging() == m5::Power_Class::is_charging; }

bool montarSD() {
#ifdef AURIUM_TESTE_SEM_SD
    return false;  // teste: PLATFORMIO_BUILD_FLAGS="-DAURIUM_TESTE_SEM_SD" (o mesmo no upload)
#endif
    if (g_sd) return true;
    g_spiSD.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    g_sd = SD.begin(SD_CS, g_spiSD, 25000000);
    // Um reinício no meio de uma leitura (travamento, reset pela USB) deixa o cartão preso
    // numa transferência: ele continua ligado e não responde (f_mount 3). Só a chave
    // destravava (2026-12-20). Mais de 74 pulsos de relógio com o CS em alto fazem o cartão
    // largar o que estava fazendo; depois tenta de novo, mais devagar.
    for (int tentativa = 0; !g_sd && tentativa < 3; tentativa++) {
        SD.end();
        pinMode(SD_CS, OUTPUT);
        digitalWrite(SD_CS, HIGH);
        g_spiSD.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
        for (int i = 0; i < 64; i++) g_spiSD.transfer(0xFF);
        g_spiSD.endTransaction();
        delay(50);
        g_sd = SD.begin(SD_CS, g_spiSD, tentativa == 0 ? 10000000 : 4000000);
        Serial.printf("[sd] nova tentativa %d: %s\n", tentativa + 1, g_sd ? "montado" : "falhou");
    }
    return g_sd;
}

bool sdMontado() { return g_sd; }

}  // namespace hal

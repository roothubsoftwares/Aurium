#include "hal.h"

#include <M5Cardputer.h>
#include <lgfx/v1/panel/Panel_ST7789.hpp>
#include <SD.h>
#include <ff.h>
#include <diskio.h>
#include <sd_diskio.h>
#include <SPI.h>
#include <esp_task_wdt.h>

namespace hal {

namespace {
Modelo g_modelo = Modelo::Desconhecido;
bool g_sd = false;
bool g_sdJaFoi = false, g_sdFalhou = false;

// SD do Cardputer (clássico; o Adv usa os mesmos pinos, conferir no aparelho).
constexpr int SD_SCK = 40, SD_MISO = 39, SD_MOSI = 14, SD_CS = 12;
// FSPI (SPI2), o mesmo SPI padrão que a prova de conceito usa: o HSPI conflita com a tela.
SPIClass& g_spiSD = SPI;

// Um cartão mudo pode segurar uma leitura por mais que os 5 s do watchdog: a tarefa sai dele e volta.
struct SemVigia {
    const bool estava = esp_task_wdt_status(nullptr) == ESP_OK;
    SemVigia() { if (estava) esp_task_wdt_delete(nullptr); }
    ~SemVigia() { if (estava) esp_task_wdt_add(nullptr); }
};
}  // namespace

namespace {
// O painel do aparelho com um aviso: tudo o que se desenha ou lê passa pelo setWindow.
void (*g_aviso)(int, int, int, int, bool) = nullptr;
struct Painel : lgfx::Panel_ST7789 {
    bool lendo = false, cru = false;
    explicit Painel(const lgfx::Panel_ST7789& p) : lgfx::Panel_ST7789(p) {}
    void setWindow(uint_fast16_t xs, uint_fast16_t ys, uint_fast16_t xe, uint_fast16_t ye) override {
        if (g_aviso && !cru) {
            cru = true;
            g_aviso(xs, ys, xe - xs + 1, ye - ys + 1, lendo);
            cru = false;
        }
        lgfx::Panel_ST7789::setWindow(xs, ys, xe, ye);
    }
    void readRect(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h, void* dst, lgfx::pixelcopy_t* p) override {
        lendo = true;
        lgfx::Panel_ST7789::readRect(x, y, w, h, dst, p);
        lendo = false;
    }
};
Painel* g_painel = nullptr;
}  // namespace

void aoDesenhar(void (*aviso)(int, int, int, int, bool)) {
    if (!g_painel) {
        auto& t = M5Cardputer.Display;
        g_painel = new Painel(*static_cast<lgfx::Panel_ST7789*>(t.getPanel()));
        t.setPanel(g_painel);
    }
    g_aviso = aviso;
}
void entre(void (*fazer)()) {
    if (!g_painel) return;
    g_painel->startWrite();
    fazer();
    g_painel->endWrite();
}
void escreverCru(int x, int y, int w, int h, const uint16_t* px) {
    const bool antes = g_painel->cru;
    g_painel->cru = true;
    g_painel->setWindow(x, y, x + w - 1, y + h - 1);
    g_painel->bus()->writeBytes((const uint8_t*)px, w * h * 2, true, false);
    g_painel->bus()->wait();
    g_painel->cru = antes;
}
void lerCru(int x, int y, int w, int h, uint16_t* px) {
    const bool antes = g_painel->cru;
    g_painel->cru = true;
    lgfx::pixelcopy_t p(nullptr, lgfx::color_depth_t::rgb565_2Byte, g_painel->getReadDepth(), false, nullptr);
    g_painel->readRect(x, y, w, h, px, &p);
    g_painel->cru = antes;
}

void iniciar() {
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);
    auto som = M5Cardputer.Speaker.config();
    som.dma_buf_count = 5;  // 27 ms na fila em vez de 43: 3 KB de RAM a menos
    M5Cardputer.Speaker.config(som);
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

int ouvirMicrofone() {
    constexpr int N = 512;
    int16_t* b = (int16_t*)malloc(N * sizeof(int16_t));
    if (!b) return -1;
    M5Cardputer.Speaker.end();  // os dois dividem um pino
    int maior = -1;
    if (M5Cardputer.Mic.begin()) {
        for (int k = 0; k < 20; k++) {
            if (!M5Cardputer.Mic.record(b, N, 16000)) break;
            while (M5Cardputer.Mic.isRecording()) delay(1);
            if (k < 4) continue;  // o começo é o microfone se acertando
            int lo = 32767, hi = -32768;
            for (int i = 0; i < N; i++) { lo = min(lo, (int)b[i]); hi = max(hi, (int)b[i]); }
            maior = max(maior, hi - lo);
        }
        M5Cardputer.Mic.end();
    }
    M5Cardputer.Speaker.begin();
    free(b);
    return maior;
}

void reiniciarSom() {
    M5Cardputer.Speaker.end();
    delay(50);
    M5Cardputer.Speaker.begin();
}

void reiniciarTela() {
    auto& t = M5Cardputer.Display;
    const uint8_t b = t.getBrightness();
    t.getPanel()->init(true);
    t.invertDisplay(t.getPanel()->getInvert());
    t.setRotation(0);
    t.setBrightness(b);
}

bool telaResponde() {
    auto& t = M5Cardputer.Display;
    const uint16_t antes = t.readPixel(239, 134);
    bool ok = true;
    for (uint16_t c : {(uint16_t)0xF81F, (uint16_t)0x07E0}) {
        t.drawPixel(239, 134, c);
        ok &= t.readPixel(239, 134) == c;
    }
    t.drawPixel(239, 134, antes);
    return ok;
}

void reiniciarBateria() { M5.Power.begin(); }

bool tocouG0() {
    static bool pronto = false, baixo = false;
    static uint32_t desde = 0;
    if (!pronto) { pinMode(0, INPUT_PULLUP); pronto = true; return false; }
    const bool b = !digitalRead(0);
    if (b == baixo) return false;
    const bool toque = !b && millis() - desde >= 30;
    baixo = b;
    desde = millis();
    return toque;
}

int bateriaPorcento() { return M5.Power.getBatteryLevel(); }

int bateriaMv() { return M5.Power.getBatteryVoltage(); }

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
    if (g_sd) { g_sdJaFoi = true; g_sdFalhou = false; }
    return g_sd;
}

bool sdMontado() { return g_sd; }
bool sdFalhou() { return g_sdFalhou; }

bool sdResponde() {
    if (!g_sd) return false;
    uint8_t* b = (uint8_t*)malloc(512);
    if (!b) return true;  // sem RAM para conferir: não é culpa do cartão
    const SemVigia sem;
    const bool ok = SD.readRAW(b, 0) && b[510] == 0x55 && b[511] == 0xAA;
    free(b);
    g_sdFalhou = !ok;
    return ok;
}

EstadoSD reconectarSD() {
    const SemVigia sem;
    SD.end();
    g_sd = false;
    g_spiSD.end();
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);
    delay(200);
    if (montarSD()) return EstadoSD::Montado;
    if (g_sdJaFoi) g_sdFalhou = true;
    // Não montou: o cartão está mudo ou o sistema de arquivos é que não serve?
    const uint8_t d = sdcard_init(SD_CS, &g_spiSD, 4000000);
    const bool vivo = d != 0xFF && !(disk_initialize(d) & STA_NOINIT);
    if (d != 0xFF) sdcard_uninit(d);
    return vivo ? EstadoSD::SemFormato : EstadoSD::SemResposta;
}

namespace { uint8_t g_cru = 0xFF; }  // o cartão aberto pelo modo pendrive

uint32_t cartaoSoltar() {
    if (!g_sd) return 0;
    SD.end();
    g_sd = false;
    g_cru = sdcard_init(SD_CS, &g_spiSD, 25000000);
    if (g_cru != 0xFF && !(disk_initialize(g_cru) & STA_NOINIT)) {
        const uint32_t n = sdcard_num_sectors(g_cru);
        if (n && sdcard_sector_size(g_cru) == 512) return n;
    }
    cartaoRetomar();
    return 0;
}

void cartaoRetomar() {
    if (g_cru != 0xFF) sdcard_uninit(g_cru);
    g_cru = 0xFF;
    montarSD();
}

bool cartaoLer(uint32_t setor, void* b, uint32_t n) {
    return g_cru != 0xFF && disk_read(g_cru, (BYTE*)b, setor, n) == RES_OK;
}

bool cartaoGravar(uint32_t setor, const void* b, uint32_t n) {
    return g_cru != 0xFF && disk_write(g_cru, (const BYTE*)b, setor, n) == RES_OK;
}

}  // namespace hal

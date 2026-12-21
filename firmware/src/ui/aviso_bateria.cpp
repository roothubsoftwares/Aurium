#include "aviso_bateria.h"

#include <Arduino.h>
#include <SD.h>
#include "../core/bateria.h"
#include "../core/config.h"
#include "../core/drives.h"
#include "../core/idioma.h"
#include "../core/m5remote.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "popup.h"

namespace aviso_bateria {

namespace {

constexpr int FAIXA = 8;
constexpr const char* ARQ_SD = "/tmp/.tela_aviso.raw";
constexpr const char* ARQ_C = "/.tela_aviso.raw";

bool g_liberado = false;
int g_pausado = 0;
bool g_mostrando = false;
bool g_armado20 = true, g_armado80 = true;
int g_teste = 0;
uint32_t g_ultimaVez = 0;

const char* L(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

// Onde guardar a tela: o cartão, ou o C: sem ele.
fs::FS* disco(const char*& caminho) {
    if (hal::sdMontado()) { caminho = ARQ_SD; return &SD; }
    if (drives::cMontado()) { caminho = ARQ_C; return &drives::c(); }
    return nullptr;
}

bool guardar() {
    const char* p;
    fs::FS* fs = disco(p);
    if (!fs) return false;
    auto& t = hal::tela();
    const int W = t.width(), H = t.height();
    uint16_t* buf = (uint16_t*)malloc(W * FAIXA * 2);
    if (!buf) return false;
    if (fs == &SD) SD.mkdir("/tmp");
    File f = fs->open(p, FILE_WRITE);
    bool ok = (bool)f;
    for (int y = 0; ok && y < H; y += FAIXA) {
        const int h = H - y < FAIXA ? H - y : FAIXA;
        t.readRect(0, y, W, h, buf);
        ok = f.write((const uint8_t*)buf, W * h * 2) == (size_t)(W * h * 2);
    }
    if (f) f.close();
    free(buf);
    if (!ok) fs->remove(p);
    return ok;
}

void restaurar() {
    const char* p;
    fs::FS* fs = disco(p);
    if (!fs) return;
    auto& t = hal::tela();
    const int W = t.width(), H = t.height();
    uint16_t* buf = (uint16_t*)malloc(W * FAIXA * 2);
    File f = fs->open(p, FILE_READ);
    if (buf && f) {
        for (int y = 0; y < H; y += FAIXA) {
            const int h = H - y < FAIXA ? H - y : FAIXA;
            if (f.read((uint8_t*)buf, W * h * 2) != W * h * 2) break;
            t.pushImage(0, y, W, h, (const lgfx::swap565_t*)buf);
        }
    }
    if (f) f.close();
    free(buf);
    fs->remove(p);
}

bool podeMostrar() {
    if (!g_liberado || g_pausado || g_mostrando || popup::aberto()) return false;
    if (sistema::telaApagada() || sistema::bloqueioPendente() || sistema::trocaPendente()) return false;
    const auto r = m5remote::estado();
    return r != m5remote::Estado::EmSessao && r != m5remote::Estado::Vendo;
}

void mostrar(int limite) {
    g_mostrando = true;
    const char* titulo = L("Saúde da bateria", "Battery health", "Salud de la batería");
    const char* msg = limite == 20
        ? L("A bateria chegou a 20%. Para manter a saúde da bateria, carregue o dispositivo.",
            "The battery is at 20%. To keep your battery healthy, charge your device.",
            "La batería está al 20%. Para cuidar de la batería, carga tu dispositivo.")
        : L("A bateria chegou a 80%. Para manter a saúde da bateria, desconecte o carregador.",
            "The battery is at 80%. To keep your battery healthy, unplug the charger.",
            "La batería está al 80%. Para cuidar de la batería, desconecta el cargador.");
    Serial.printf("[bateria] aviso de %d%%\n", limite);
    const bool guardou = guardar();
    popup::mostrar(popup::Categoria::Info, titulo, msg);
    if (guardou) restaurar();
    else Serial.println("[bateria] tela nao guardada (sem espaco ou RAM)");
    g_mostrando = false;
}

}  // namespace

void liberar(bool sim) { g_liberado = sim; }
void pausar(bool sim) { g_pausado += sim ? 1 : -1; if (g_pausado < 0) g_pausado = 0; }
void testar(int limite) { g_teste = limite; }

void verificar() {
    if (g_mostrando) return;
    const uint32_t ms = millis();
    if (ms - g_ultimaVez < 1000) return;  // a carga muda devagar: uma conta por segundo
    g_ultimaVez = ms;

    const int pct = bateria::porcento();
    const bool chg = bateria::carregando();
    // Rearma: o de 20% acima de 25% ou na carga; o de 80% fora da carga.
    if (chg || pct > 25) g_armado20 = true;
    if (!chg) g_armado80 = true;

    if (g_teste) {
        if (!podeMostrar()) return;
        const int l = g_teste;
        g_teste = 0;
        mostrar(l);
        return;
    }
    if (!config::aparelho().saudeBateria || pct < 0) return;
    int limite = 0;
    if (!chg && pct <= 20 && g_armado20) limite = 20;
    else if (chg && pct >= 80 && g_armado80) limite = 80;
    if (!limite || !podeMostrar()) return;
    // Uma vez por cruzamento: só volta depois de rearmar.
    if (limite == 20) g_armado20 = false; else g_armado80 = false;
    // [ABERTO] Aqui também entra a notificação, quando ela existir.
    mostrar(limite);
}

}  // namespace aviso_bateria

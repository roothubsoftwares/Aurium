#include "tela_guardada.h"

#include <Arduino.h>
#include <SD.h>
#include "../core/drives.h"
#include "../hal/hal.h"
#include "ponteiro.h"

namespace tela_guardada {

namespace {
constexpr int FAIXA = 8;

// Um app em Lua limita o desenho à área dele: o aviso precisa da tela toda.
int32_t g_corte[3][4];
int g_nivel = 0;
bool g_noCartao[3];  // onde cada uma foi guardada: o cartão pode sair com o aviso na tela
alvo::Guardados* g_alvos[3];

fs::FS* disco(const char* nome, char* caminho, size_t tam, bool sd) {
    snprintf(caminho, tam, sd ? "/tmp/.tela_%s.raw" : "/.tela_%s.raw", nome);
    if (sd) return hal::sdMontado() ? &SD : nullptr;
    return drives::cMontado() ? &drives::c() : nullptr;
}
}  // namespace

bool guardar(const char* nome) {
    char p[40];
    const bool sd = hal::sdMontado();
    fs::FS* fs = disco(nome, p, sizeof(p), sd);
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
    if (!ok) { fs->remove(p); return false; }
    if (g_nivel < 3) { g_noCartao[g_nivel] = sd; g_alvos[g_nivel] = alvo::guardar(); int32_t* c = g_corte[g_nivel]; t.getClipRect(&c[0], &c[1], &c[2], &c[3]); }
    g_nivel++;
    t.clearClipRect();
    return true;
}

void restaurar(const char* nome) {
    char p[40];
    const bool sd = g_nivel > 0 && g_nivel <= 3 ? g_noCartao[g_nivel - 1] : hal::sdMontado();
    fs::FS* fs = disco(nome, p, sizeof(p), sd);  // sem o disco, ainda devolve os alvos e o recorte
    auto& t = hal::tela();
    t.clearClipRect();
    const int W = t.width(), H = t.height();
    uint16_t* buf = (uint16_t*)malloc(W * FAIXA * 2);
    File f = fs ? fs->open(p, FILE_READ) : File();
    if (buf && f) {
        for (int y = 0; y < H; y += FAIXA) {
            const int h = H - y < FAIXA ? H - y : FAIXA;
            if (f.read((uint8_t*)buf, W * h * 2) != W * h * 2) break;
            t.pushImage(0, y, W, h, (const lgfx::swap565_t*)buf);
        }
    }
    if (f) f.close();
    free(buf);
    if (fs) fs->remove(p);
    if (g_nivel > 0 && --g_nivel < 3) { alvo::devolver(g_alvos[g_nivel]); const int32_t* c = g_corte[g_nivel]; t.setClipRect(c[0], c[1], c[2], c[3]); }
}

}  // namespace tela_guardada

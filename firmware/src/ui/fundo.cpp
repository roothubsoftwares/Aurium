#include "fundo.h"

#include <Arduino.h>
#include <SD.h>
#include "../hal/hal.h"
#include "../recursos/gerado/recursos.h"

namespace fundo {

namespace {

constexpr size_t TAM_RAW = LARGURA * ALTURA * 2;
constexpr int LINHAS_POR_FAIXA = 10;  // 240 x 10 x 2 = 4,8 KB por faixa

const char* const LOCKED_SD = "/system/wallpapers/locked.raw";
const char* const DASHBOARD_SD = "/system/wallpapers/dashboard.raw";

// Abre o .raw do fundo se ele existir e tiver o tamanho certo.
File abrirRaw(const Fundo& f) {
    if (!f.caminhoSD || !hal::sdMontado()) return File();
    File arq = SD.open(f.caminhoSD, FILE_READ);
    if (arq && arq.size() != TAM_RAW) {
        Serial.printf("[fundo] %s com tamanho errado (%u)\n", f.caminhoSD, (unsigned)arq.size());
        arq.close();
        return File();
    }
    return arq;
}

void preencherCor(uint16_t* destino, size_t n, uint16_t cor565) {
    uint16_t be = (uint16_t)((cor565 >> 8) | (cor565 << 8));
    for (size_t i = 0; i < n; i++) destino[i] = be;
}

bool limitar(int& x, int& y, int& w, int& h) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LARGURA) w = LARGURA - x;
    if (y + h > ALTURA) h = ALTURA - y;
    return w > 0 && h > 0;
}

void instalar(const char* caminho, const uint8_t* dados, size_t tam) {
    if (SD.exists(caminho)) {
        // Confere o conteúdo, não só o tamanho: quando o wallpaper padrão muda num firmware
        // novo, a cópia do SD é trocada.
        File f = SD.open(caminho, FILE_READ);
        bool ok = f && f.size() == tam;
        uint8_t buf[512];
        for (size_t p = 0; ok && p < tam; p += sizeof(buf)) {
            const size_t n = tam - p < sizeof(buf) ? tam - p : sizeof(buf);
            ok = f.read(buf, n) == n && !memcmp(buf, dados + p, n);
        }
        f.close();
        if (ok) return;
    }
    File f = SD.open(caminho, FILE_WRITE);
    if (!f) { Serial.printf("[fundo] nao consegui criar %s\n", caminho); return; }
    size_t escrito = f.write(dados, tam);
    f.close();
    Serial.printf("[fundo] %s instalado (%u bytes)\n", caminho, (unsigned)escrito);
}

}  // namespace

Fundo bloqueioPadrao() {
    Fundo f;
    f.caminhoSD = LOCKED_SD;
    f.flash = wallpaper_locked;
    return f;
}

Fundo areaDeTrabalhoPadrao() {
    Fundo f;
    f.caminhoSD = DASHBOARD_SD;
    f.flash = wallpaper_dashboard;
    return f;
}

void instalarPadroes() {
    if (!hal::sdMontado()) return;
    instalar(LOCKED_SD, wallpaper_locked, wallpaper_locked_tam);
    instalar(DASHBOARD_SD, wallpaper_dashboard, wallpaper_dashboard_tam);
}

// Escurece as linhas que caem no gradiente (big-endian, como na tela).
int inicioGradiente(const Fundo& f) { return ALTURA - f.gradAltura; }

void aplicarGradiente(const Fundo& f, int y, int w, int h, uint16_t* buf) {
    const int y0 = inicioGradiente(f);
    for (int l = 0; l < h; l++) {
        const int yy = y + l - y0;
        if (yy < 0) continue;
        // 0 em cima e gradMax (em 1/256) em baixo.
        const int k = 256 - (f.gradMax * (yy + 1)) / f.gradAltura;
        uint16_t* p = buf + (size_t)l * w;
        for (int i = 0; i < w; i++) {
            const uint16_t v = (uint16_t)(p[i] << 8 | p[i] >> 8);
            const int r = ((v >> 11) * k) >> 8, g = (((v >> 5) & 63) * k) >> 8, b = ((v & 31) * k) >> 8;
            const uint16_t n = (uint16_t)(r << 11 | g << 5 | b);
            p[i] = (uint16_t)(n << 8 | n >> 8);
        }
    }
}

void lerSemGradiente(const Fundo& f, int x, int y, int w, int h, uint16_t* destino);

void ler(const Fundo& f, int x, int y, int w, int h, uint16_t* destino) {
    lerSemGradiente(f, x, y, w, h, destino);
    if (f.gradiente && y + h > inicioGradiente(f)) aplicarGradiente(f, y, w, h, destino);
}

void lerSemGradiente(const Fundo& f, int x, int y, int w, int h, uint16_t* destino) {
    if (f.solido) { preencherCor(destino, (size_t)w * h, f.corSolida); return; }
    File arq = abrirRaw(f);
    for (int l = 0; l < h; l++) {
        uint16_t* linha = destino + (size_t)l * w;
        size_t off = ((size_t)(y + l) * LARGURA + x) * 2;
        if (arq) {
            arq.seek(off);
            if (arq.read((uint8_t*)linha, w * 2) == (size_t)w * 2) continue;
        }
        if (f.flash) memcpy(linha, f.flash + off, w * 2);
        else preencherCor(linha, w, 0);
    }
    if (arq) arq.close();
}

void restaurar(const Fundo& f, int x, int y, int w, int h) {
    if (!limitar(x, y, w, h)) return;
    auto& t = hal::tela();
    const bool comGradiente = f.gradiente && y + h > inicioGradiente(f);
    if (f.solido && !comGradiente) { t.fillRect(x, y, w, h, f.corSolida); return; }

    File arq = f.solido ? File() : abrirRaw(f);
    if (!arq && f.flash && !comGradiente) {
        // Direto da flash, linha a linha: não precisa de buffer.
        t.startWrite();
        for (int l = 0; l < h; l++) {
            size_t off = ((size_t)(y + l) * LARGURA + x) * 2;
            t.pushImage(x, y + l, w, 1, (const lgfx::swap565_t*)(f.flash + off));
        }
        t.endWrite();
        return;
    }
    if (arq) arq.close();

    int linhas = LINHAS_POR_FAIXA * LARGURA / w;
    if (linhas > h) linhas = h;
    if (linhas < 1) linhas = 1;
    uint16_t* buf = (uint16_t*)malloc((size_t)w * linhas * 2);
    if (!buf) { t.fillRect(x, y, w, h, 0); return; }
    for (int l = 0; l < h; l += linhas) {
        int n = (h - l < linhas) ? h - l : linhas;
        ler(f, x, y + l, w, n, buf);
        t.pushImage(x, y + l, w, n, (const lgfx::swap565_t*)buf);
    }
    free(buf);
}

void desenhar(const Fundo& f) { restaurar(f, 0, 0, LARGURA, ALTURA); }

}  // namespace fundo

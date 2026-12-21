#include <stdlib.h>
#include "icone_alfa.h"

#include <M5GFX.h>
#include "../hal/hal.h"

namespace icone_alfa {

namespace {

uint16_t misturar(uint16_t de, uint16_t para, int a) {  // a: 0 = de, 255 = para
    const int r = ((de >> 11) * (255 - a) + (para >> 11) * a + 127) / 255;
    const int g = (((de >> 5) & 63) * (255 - a) + ((para >> 5) & 63) * a + 127) / 255;
    const int b = ((de & 31) * (255 - a) + (para & 31) * a + 127) / 255;
    return (uint16_t)(r << 11 | g << 5 | b);
}

inline uint16_t troca(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }

}  // namespace

void desenhar(const uint8_t* d, int x, int y, const Fundo& f) {
    const int w = d[0], h = d[1];
    if (w > 40) return;  // ícones de até 40 px (os de img/Icon/ passaram a 36 em 2026-12-20)
    auto& t = hal::tela();
    // O fundo atrás do ícone inteiro numa leitura só (até 40 x 40 x 2 = 3,2 KB): antes era
    // uma leitura por linha, e cada uma abria o .raw do wallpaper no SD de novo (2026-12-20:
    // a área de trabalho abria o arquivo mais de 300 vezes e os ícones apareciam devagar).
    uint16_t* bloco = (uint16_t*)malloc((size_t)w * h * 2);
    if (bloco) {
        fundo::ler(f, x, y, w, h, bloco);  // big-endian
        const uint8_t* p = d + 4;
        for (int i = 0; i < w * h; i++, p += 3) {
            const uint16_t cor = (uint16_t)(p[0] << 8 | p[1]);
            bloco[i] = troca(misturar(troca(bloco[i]), cor, p[2]));
        }
        t.pushImage(x, y, w, h, (const lgfx::swap565_t*)bloco);
        free(bloco);
        return;
    }
    // Sem RAM para o bloco: linha a linha, como antes.
    uint16_t linha[40];
    for (int l = 0; l < h; l++) {
        fundo::ler(f, x, y + l, w, 1, linha);  // big-endian
        const uint8_t* p = d + 4 + (size_t)l * w * 3;
        for (int c = 0; c < w; c++, p += 3) {
            const uint16_t cor = (uint16_t)(p[0] << 8 | p[1]);
            linha[c] = troca(misturar(troca(linha[c]), cor, p[2]));
        }
        t.pushImage(x, y + l, w, 1, (const lgfx::swap565_t*)linha);
    }
}

void desenhar(LGFX_Sprite& s, const uint8_t* d, int x, int y, uint16_t fundo) {
    const int w = d[0], h = d[1];
    const uint8_t* p = d + 4;
    for (int l = 0; l < h; l++)
        for (int c = 0; c < w; c++, p += 3)
            if (p[2]) s.drawPixel(x + c, y + l, misturar(fundo, (uint16_t)(p[0] << 8 | p[1]), p[2]));
}

void mascara(const uint8_t* m, int w, int h, int x, int y, uint16_t cor, uint16_t fundo) {
    auto& t = hal::tela();
    t.startWrite();
    for (int l = 0; l < h; l++)
        for (int c = 0; c < w; c++)
            if (m[l * w + c]) t.drawPixel(x + c, y + l, misturar(fundo, cor, m[l * w + c]));
    t.endWrite();
}

void mascara(const uint8_t* m, int w, int h, int x, int y, uint16_t cor, const Fundo& f) {
    if (w > 40) return;
    auto& t = hal::tela();
    // O fundo numa leitura só, como no desenhar acima.
    uint16_t* bloco = (uint16_t*)malloc((size_t)w * h * 2);
    if (bloco) {
        fundo::ler(f, x, y, w, h, bloco);
        for (int i = 0; i < w * h; i++) bloco[i] = troca(misturar(troca(bloco[i]), cor, m[i]));
        t.pushImage(x, y, w, h, (const lgfx::swap565_t*)bloco);
        free(bloco);
        return;
    }
    uint16_t linha[40];
    for (int l = 0; l < h; l++) {
        fundo::ler(f, x, y + l, w, 1, linha);  // big-endian
        for (int c = 0; c < w; c++) linha[c] = troca(misturar(troca(linha[c]), cor, m[l * w + c]));
        t.pushImage(x, y + l, w, 1, (const lgfx::swap565_t*)linha);
    }
}

void mascara(LGFX_Sprite& s, const uint8_t* m, int w, int h, int x, int y, uint16_t cor, uint16_t fundo) {
    for (int l = 0; l < h; l++)
        for (int c = 0; c < w; c++)
            if (m[l * w + c]) s.drawPixel(x + c, y + l, misturar(fundo, cor, m[l * w + c]));
}

}  // namespace icone_alfa

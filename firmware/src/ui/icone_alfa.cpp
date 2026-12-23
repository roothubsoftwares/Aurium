#include <stdlib.h>
#include "icone_alfa.h"

#include <Arduino.h>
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
    if (w > 64) return;
    auto& t = hal::tela();
    // O fundo atrás do ícone inteiro numa leitura só (36 x 36 x 2 = 2,6 KB): antes era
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
    uint16_t linha[64];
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
    if (w > 64) return;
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
    uint16_t linha[64];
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

void sobre(LGFX_Sprite& s, const uint8_t* d, int x, int y) {
    const int w = d[0], h = d[1];
    const uint8_t* p = d + 4;
    for (int l = 0; l < h; l++)
        for (int c = 0; c < w; c++, p += 3)
            if (p[2]) s.drawPixel(x + c, y + l, misturar((uint16_t)s.readPixel(x + c, y + l), (uint16_t)(p[0] << 8 | p[1]), p[2]));
}

void silhueta(LGFX_Sprite& s, const uint8_t* d, int x, int y, uint16_t cor) {
    const uint8_t* p = d + 4;
    for (int l = 0; l < d[1]; l++)
        for (int c = 0; c < d[0]; c++, p += 3)
            if (p[2]) s.drawPixel(x + c, y + l, misturar((uint16_t)s.readPixel(x + c, y + l), cor, p[2]));
}

void mascaraSobre(LGFX_Sprite& s, const uint8_t* m, int w, int h, int x, int y, uint16_t cor) {
    for (int l = 0; l < h; l++)
        for (int c = 0; c < w; c++)
            if (m[l * w + c]) s.drawPixel(x + c, y + l, misturar((uint16_t)s.readPixel(x + c, y + l), cor, m[l * w + c]));
}

uint8_t* reduzir(const uint8_t* d, int lado) {
    const int w = d[0], h = d[1], maior = w > h ? w : h;
    const int nw = maior ? (w * lado + maior / 2) / maior : 0, nh = maior ? (h * lado + maior / 2) / maior : 0;
    uint8_t* o = nw && nh ? (uint8_t*)malloc(4 + (size_t)nw * nh * 3) : nullptr;
    if (!o) return nullptr;
    o[0] = nw; o[1] = nh; o[2] = o[3] = 0;
    uint8_t* q = o + 4;
    // Média da área, pesada pelo alfa e por quanto de cada pixel cai dentro (em 1/16).
    for (int y = 0; y < nh; y++)
        for (int x = 0; x < nw; x++, q += 3) {
            const int x0 = x * w * 16 / nw, x1 = (x + 1) * w * 16 / nw, y0 = y * h * 16 / nh, y1 = (y + 1) * h * 16 / nh;
            uint32_t r = 0, g = 0, b = 0, a = 0, area = 0;
            for (int py = y0 / 16; py * 16 < y1 && py < h; py++)
                for (int px = x0 / 16; px * 16 < x1 && px < w; px++) {
                    const int cx = min(x1, px * 16 + 16) - max(x0, px * 16), cy = min(y1, py * 16 + 16) - max(y0, py * 16);
                    const uint8_t* p = d + 4 + (size_t)(py * w + px) * 3;
                    const uint16_t c = (uint16_t)(p[0] << 8 | p[1]);
                    const uint32_t k = cx * cy, ka = k * p[2];
                    r += (c >> 11) * ka; g += ((c >> 5) & 63) * ka; b += (c & 31) * ka; a += ka; area += k;
                }
            const uint16_t c = a ? (uint16_t)((r / a) << 11 | (g / a) << 5 | (b / a)) : 0;
            q[0] = c >> 8; q[1] = c & 255; q[2] = area ? a / area : 0;
        }
    return o;
}

}  // namespace icone_alfa

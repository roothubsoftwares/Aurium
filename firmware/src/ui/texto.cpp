#include "texto.h"

#include <Arduino.h>
#include <M5GFX.h>
#include "../hal/hal.h"
#include "../recursos/gerado/recursos.h"

namespace texto {

namespace {

struct FonteCarregada {
    explicit FonteCarregada(const uint8_t* d) : dados(d) {}
    const uint8_t* dados;
    lgfx::PointerWrapper wrapper;
    lgfx::VLWfont vlw;
    bool pronta = false;
};

// As tabelas de cada fonte (~1,7 KB de RAM cada) são carregadas no primeiro uso.
// O programa de recuperação (recuperacao/) só leva três: ele tem 768 KB ao todo.
#ifdef AURIUM_RECUPERACAO
#define EXTRA(f) fonte_roboto_12
#else
#define EXTRA(f) f
#endif
FonteCarregada g_fontes[] = {
    FonteCarregada(fonte_roboto_12), FonteCarregada(EXTRA(fonte_roboto_14)),
    FonteCarregada(EXTRA(fonte_roboto_18)), FonteCarregada(EXTRA(fonte_roboto_40)), FonteCarregada(EXTRA(fonte_roboto_22)),
    FonteCarregada(EXTRA(fonte_poppins_12)), FonteCarregada(fonte_roboto_m12), FonteCarregada(EXTRA(fonte_roboto_m8)),
    FonteCarregada(EXTRA(fonte_roboto_34)), FonteCarregada(EXTRA(fonte_ubuntu_12)), FonteCarregada(EXTRA(fonte_ubuntu_b12)),
    FonteCarregada(fonte_roboto_m14), FonteCarregada(EXTRA(fonte_roboto_16)), FonteCarregada(EXTRA(fonte_roboto_m16)),
    FonteCarregada(EXTRA(fonte_roboto_26)),
};

const lgfx::IFont* obter(Fonte f) {
    FonteCarregada& fc = g_fontes[(int)f];
    if (!fc.pronta) {
        fc.wrapper.set(fc.dados);
        fc.pronta = fc.vlw.loadFont(&fc.wrapper);
        if (!fc.pronta) {
            Serial.printf("[texto] falha ao carregar a fonte %d\n", (int)f);
            return &fonts::Font0;
        }
    }
    return &fc.vlw;
}

// Sprite sem buffer, só para medir; o buffer é criado na hora de desenhar.
LGFX_Sprite& medidor() {
    static LGFX_Sprite s(&hal::tela());
    return s;
}

}  // namespace

const lgfx::IFont* fonte(Fonte f) { return obter(f); }

constexpr size_t PAPEL = 240 * 15 * 2;
static uint16_t* g_papel = nullptr;

void reservarPapel(bool sim) {
    if (sim && !g_papel) g_papel = (uint16_t*)malloc(PAPEL);
    if (!sim) { free(g_papel); g_papel = nullptr; }
}

bool papel(LGFX_Sprite& s, int w, int h) {
    s.setColorDepth(16);
    if (!g_papel || (size_t)w * h * 2 > PAPEL) return s.createSprite(w, h);
    s.setBuffer(g_papel, w, h, 16);
    return true;
}

int largura(Fonte f, const char* utf8) {
    auto& s = medidor();
    s.setFont(obter(f));
    return s.textWidth(utf8);
}

int altura(Fonte f) {
    auto& s = medidor();
    s.setFont(obter(f));
    return s.fontHeight();
}

Caixa desenhar(const Fundo& fundo, Fonte f, const char* utf8, int x, int y, uint16_t cor,
               Alinha alinha) {
    Caixa c;
    c.w = largura(f, utf8);
    c.h = altura(f);
    c.x = alinha == Alinha::Centro ? x - c.w / 2 : alinha == Alinha::Direita ? x - c.w : x;
    c.y = y;
    // Recorta na tela.
    int x0 = c.x < 0 ? 0 : c.x, y0 = c.y < 0 ? 0 : c.y;
    int x1 = c.x + c.w > fundo::LARGURA ? fundo::LARGURA : c.x + c.w;
    int y1 = c.y + c.h > fundo::ALTURA ? fundo::ALTURA : c.y + c.h;
    if (x1 <= x0 || y1 <= y0) return c;

    LGFX_Sprite s(&hal::tela());
    if (!papel(s, x1 - x0, y1 - y0)) {
        // Sem RAM para o texto inteiro: em faixas, no buffer reservado.
        const int n = g_papel ? PAPEL / 2 / (x1 - x0) : 0;
        if (!n) Serial.printf("[texto] sem RAM para %dx%d\n", x1 - x0, y1 - y0);
        for (int y = y0; n && y < y1; y += n) {
            const int k = y1 - y < n ? y1 - y : n;
            papel(s, x1 - x0, k);
            fundo::ler(fundo, x0, y, x1 - x0, k, g_papel);
            s.setFont(obter(f));
            s.setTextColor(cor);
            s.setTextDatum(top_left);
            s.drawString(utf8, c.x - x0, c.y - y);
            s.pushSprite(x0, y);
        }
        return c;
    }
    // O buffer de um sprite de 16 bits já está em RGB565 big-endian, igual ao fundo.
    fundo::ler(fundo, x0, y0, x1 - x0, y1 - y0, (uint16_t*)s.getBuffer());
    s.setFont(obter(f));
    s.setTextColor(cor);  // sem cor de fundo: o antialias mistura com o fundo do buffer
    s.setTextDatum(top_left);
    s.drawString(utf8, c.x - x0, c.y - y0);
    s.pushSprite(x0, y0);
    s.deleteSprite();
    return c;
}

Caixa trocar(const Fundo& fundo, const Caixa& antiga, Fonte f, const char* utf8, int x, int y,
             uint16_t cor, Alinha alinha) {
    Caixa nova;
    nova.w = largura(f, utf8);
    nova.h = altura(f);
    nova.x = alinha == Alinha::Centro ? x - nova.w / 2 : alinha == Alinha::Direita ? x - nova.w : x;
    nova.y = y;
    // Apaga só as sobras da caixa antiga que a nova não cobre (evita piscar).
    if (antiga.w > 0) {
        if (antiga.x < nova.x) fundo::restaurar(fundo, antiga.x, antiga.y, nova.x - antiga.x, antiga.h);
        int fimA = antiga.x + antiga.w, fimN = nova.x + nova.w;
        if (fimA > fimN) fundo::restaurar(fundo, fimN, antiga.y, fimA - fimN, antiga.h);
        if (antiga.y != nova.y || antiga.h != nova.h)
            fundo::restaurar(fundo, antiga.x, antiga.y, antiga.w, antiga.h);
    }
    return desenhar(fundo, f, utf8, x, y, cor, alinha);
}

void faixa(const Fundo& fundo, Fonte f, const char* utf8, int x, int y, int w, int h, uint16_t cor,
           Alinha alinha, int32_t sombra, int dy) {
    LGFX_Sprite s(&hal::tela());
    if (!papel(s, w, h)) {  // sem RAM: o caminho de sempre
        fundo::restaurar(fundo, x, y, w, h);
        desenhar(fundo, f, utf8, alinha == Alinha::Centro ? x + w / 2 : alinha == Alinha::Direita ? x + w : x, y + dy, cor, alinha);
        return;
    }
    fundo::ler(fundo, x, y, w, h, (uint16_t*)s.getBuffer());
    s.setFont(obter(f));
    s.setTextDatum(top_left);
    const int tw = s.textWidth(utf8);
    const int tx = alinha == Alinha::Centro ? (w - tw) / 2 : alinha == Alinha::Direita ? w - tw : 0;
    if (sombra >= 0) {
        s.setTextColor((uint16_t)sombra);
        s.drawString(utf8, tx + 1, dy + 1);
    }
    s.setTextColor(cor);
    s.drawString(utf8, tx, dy);
    s.pushSprite(x, y);
    s.deleteSprite();
}

}  // namespace texto

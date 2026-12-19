#include "campo.h"

#include <Arduino.h>
#include "../hal/hal.h"
#include "texto.h"

namespace campo {

namespace {

using teclado::Tecla;
using texto::Fonte;

constexpr uint16_t BRANCO = 0xFFFF;
constexpr uint16_t TEXTO = 0x2104;  // #222222
constexpr uint16_t BORDA = 0x83EF;  // #827E7E
constexpr uint32_t PISCAR_MS = 500;
constexpr uint32_t REVELAR_MS = 2000;  // último caractere visível antes de virar •

const Fundo CAIXA = Fundo::cor(BRANCO);

}  // namespace

void Campo::limpar() {
    memset(buf, 0, sizeof(buf));
    tam = 0;
    revelando = false;
}

void desenharConteudo(Campo& c) {
    auto& t = hal::tela();
    t.fillRect(c.fx + 1, c.y + 1, LARGURA - 2, ALTURA - 2, BRANCO);
    char vis[200];
    if (c.mascara) {
        vis[0] = 0;
        const int pontos = c.revelando && c.tam > 0 ? c.tam - 1 : c.tam;
        for (int i = 0; i < pontos && strlen(vis) + 4 < sizeof(vis); i++) strcat(vis, "•");
        if (pontos < c.tam) {
            size_t n = strlen(vis);
            vis[n] = c.buf[c.tam - 1];
            vis[n + 1] = 0;
        }
    } else if (c.formatar) {
        c.formatar(c.buf, vis);
    } else {
        strlcpy(vis, c.buf, sizeof(vis));
    }
    // Se não couber, rola para a esquerda e mostra o fim (sem cortar no meio de um UTF-8).
    const char* p = vis;
    while (*p && texto::largura(Fonte::R14, p) > LARGURA - 12) {
        p++;
        while (((uint8_t)*p & 0xC0) == 0x80) p++;
    }
    int h = texto::altura(Fonte::R14);
    int ty = c.y + (ALTURA - h) / 2;
    int xFim = c.fx + 5;
    if (*p) {
        texto::Caixa cx = texto::desenhar(CAIXA, Fonte::R14, p, c.fx + 5, ty, TEXTO);
        xFim = cx.x + cx.w;
    }
    if (c.ativo && c.cursor) t.drawFastVLine(xFim + 1, c.y + 6, ALTURA - 12, TEXTO);
}

void desenharCampo(Campo& c) {
    auto& t = hal::tela();
    int wr = c.larguraRotulo ? c.larguraRotulo : texto::largura(Fonte::R18, c.rotulo);
    int gx = 120 - (wr + 10 + LARGURA) / 2;
    c.fx = gx + wr + 10;
    fundo::restaurar(c.fundo, 0, c.y, 240, ALTURA);
    int h = texto::altura(Fonte::R18);
    texto::desenhar(c.fundo, Fonte::R18, c.rotulo, gx, c.y + (ALTURA - h) / 2, c.corRotulo);
    t.fillRect(c.fx, c.y, LARGURA, ALTURA, BRANCO);
    t.drawRect(c.fx, c.y, LARGURA, ALTURA, BORDA);
    c.cursor = true;
    c.piscou = millis();
    desenharConteudo(c);
}

void piscar(Campo& c) {
    if (c.revelando && millis() - c.revelouEm >= REVELAR_MS) {
        c.revelando = false;
        desenharConteudo(c);
    }
    if (!c.ativo || millis() - c.piscou < PISCAR_MS) return;
    c.piscou = millis();
    c.cursor = !c.cursor;
    desenharConteudo(c);
}

bool editar(Campo& c, const teclado::Evento& ev) {
    if (ev.tecla == Tecla::Del) {
        if (c.tam > 0) c.buf[--c.tam] = 0;
        c.revelando = false;
    } else if ((ev.tecla == Tecla::Caractere || ev.tecla == Tecla::Espaco) && !ev.ehEsc()) {
        if (c.soNumeros && !(ev.c >= '0' && ev.c <= '9')) return true;
        if (c.tam >= c.max) return true;
        c.buf[c.tam++] = ev.c;
        c.buf[c.tam] = 0;
        if (c.mascara && c.revelar) {
            c.revelando = true;
            c.revelouEm = millis();
        }
    } else {
        return false;
    }
    c.cursor = true;
    c.piscou = millis();
    desenharConteudo(c);
    return true;
}

}  // namespace campo

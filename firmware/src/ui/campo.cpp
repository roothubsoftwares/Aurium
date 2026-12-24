#include "campo.h"
#include "../core/idioma.h"

#include <Arduino.h>
#include "../hal/hal.h"
#include "ponteiro.h"
#include "texto.h"
#include "seletor.h"

namespace campo {

namespace {

using teclado::Tecla;
using texto::Fonte;

constexpr uint16_t BRANCO = 0xFFFF;
constexpr uint32_t PISCAR_MS = 500;
constexpr uint32_t REVELAR_MS = 2000;  // último caractere visível antes de virar •

const Fundo CAIXA = Fundo::cor(BRANCO);

char g_copia[COPIA_MAX] = "";

// O começo do último caractere UTF-8 de um texto de n bytes.
int inicioDoUltimo(const char* s, int n) {
    do { n--; } while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80);
    return n;
}

}  // namespace

void copiar(const char* s) { strlcpy(g_copia, s, sizeof(g_copia)); }
const char* copiado() { return g_copia; }

namespace historico {
namespace {
constexpr int N = 8;
char g_t[N][COPIA_MAX];
int g_pos = 0, g_topo = 0;  // g_pos: onde está o texto de agora; g_topo: o último para refazer
const void* g_dono = nullptr;
bool g_digitando = false;
uint32_t g_em = 0;
}  // namespace

void reiniciar(const void* dono) {
    memset(g_t, 0, sizeof(g_t));
    g_pos = g_topo = 0;
    g_dono = dono;
    g_digitando = false;
}

void antes(const void* dono, const char* texto, bool digitando) {
    if (dono != g_dono) reiniciar(dono);
    const bool segue = digitando && g_digitando && millis() - g_em < 1500;
    g_digitando = digitando;
    g_em = millis();
    if (segue) return;
    if (g_pos == N - 1) { memmove(g_t[0], g_t[1], sizeof(g_t[0]) * (N - 1)); g_pos--; }
    strlcpy(g_t[g_pos], texto, sizeof(g_t[0]));
    g_topo = ++g_pos;
}

bool desfazer(const void* dono, char* texto, size_t tam) {
    if (dono != g_dono || !g_pos) return false;
    strlcpy(g_t[g_pos], texto, sizeof(g_t[0]));  // para o refazer
    strlcpy(texto, g_t[--g_pos], tam);
    g_digitando = false;
    return true;
}

bool refazer(const void* dono, char* texto, size_t tam) {
    if (dono != g_dono || g_pos >= g_topo) return false;
    strlcpy(texto, g_t[++g_pos], tam);
    g_digitando = false;
    return true;
}
}  // namespace historico

void Campo::limpar() {
    tudo = false;
    memset(buf, 0, sizeof(buf));
    tam = 0;
    revelando = false;
}

void desenharConteudo(Campo& c) {
    auto& t = hal::tela();
    alvo::caixa(c.fx, c.y, c.largura, c.altura, c.ativo);
    t.fillRect(c.fx + 1, c.y + 1, c.largura - 2, c.altura - 2, BRANCO);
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
    while (*p && texto::largura(c.fonte, p) > c.largura - 12) {
        p++;
        while (((uint8_t)*p & 0xC0) == 0x80) p++;
    }
    int h = texto::altura(c.fonte);
    int ty = c.y + (c.altura - h) / 2;
    const int margem = c.altura >= 20 ? 5 : 3;
    int xFim = c.fx + margem;
    if (*p && c.tudo) {  // selecionado: a faixa na cor de destaque
        const uint16_t f = seletor::cor();
        const int w = texto::largura(c.fonte, p);
        t.fillRect(xFim - 1, ty - 1, w + 2, h + 1, f);
        texto::desenhar(Fundo::cor(f), c.fonte, p, xFim, ty, BRANCO);
        return;
    }
    if (*p) {
        texto::Caixa cx = texto::desenhar(CAIXA, c.fonte, p, c.fx + margem, ty, c.corTexto);
        xFim = cx.x + cx.w;
    }
    const int folga = c.altura / 5;
    if (c.ativo && c.cursor) t.drawFastVLine(xFim + 1, c.y + folga, c.altura - 2 * folga, c.corTexto);
}

void desenharCampo(Campo& c) {
    auto& t = hal::tela();
    if (c.xFixo >= 0) {
        c.fx = c.xFixo;
    } else {
        int wr = c.larguraRotulo ? c.larguraRotulo : texto::largura(Fonte::R18, c.rotulo);
        int gx = 120 - (wr + 10 + c.largura) / 2;
        c.fx = gx + wr + 10;
        fundo::restaurar(c.fundo, 0, c.y, 240, c.altura);
        int h = texto::altura(Fonte::R18);
        texto::desenhar(c.fundo, Fonte::R18, c.rotulo, gx, c.y + (c.altura - h) / 2, c.corRotulo);
    }
    t.fillRect(c.fx, c.y, c.largura, c.altura, BRANCO);
    t.drawRect(c.fx, c.y, c.largura, c.altura, seletor::cor());
    c.cursor = true;
    c.piscou = millis();
    if (c.ativo) historico::reiniciar(&c);
    desenharConteudo(c);
}

void desenharDica(const Campo& c) {
    if (c.ativo || c.tam) return;
    const char* s = idioma::atual() == idioma::Lingua::Pt ? "Enter: digitar"
                  : idioma::atual() == idioma::Lingua::Es ? "Enter: escribir" : "Enter: type";
    texto::desenhar(Fundo::cor(0xFFFF), texto::Fonte::R12, s, c.fx + 5,
                    c.y + (c.altura - texto::altura(texto::Fonte::R12)) / 2, 0x738E);  // #707070
}

void piscar(Campo& c) {
    if (c.ativo) teclado::marcarDigitacao();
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
    const bool digita = (ev.tecla == Tecla::Caractere || ev.tecla == Tecla::Espaco) && !ev.ehEsc();
    auto lembrar = [&](bool digitando) { if (!c.mascara) historico::antes(&c, c.buf, digitando); };
    auto apagarTudo = [&] { memset(c.buf, 0, sizeof(c.buf)); c.tam = 0; };
    auto por = [&](const char* s, int n) {  // um caractere (1 a 4 bytes), se couber
        if (c.tam + n > c.max || c.tam + n >= (int)sizeof(c.buf)) return false;
        memcpy(c.buf + c.tam, s, n);
        c.tam += n;
        c.buf[c.tam] = 0;
        return true;
    };

    if (ev.c2 && ev.tecla == Tecla::Caractere) {  // uma letra com acento, do teclado USB
        // Nas senhas não entra: no teclado do aparelho não daria para digitar depois.
        if (c.mascara || c.soNumeros) return true;
        if (!c.tudo && c.tam + 2 > c.max) return true;
        lembrar(!c.tudo);
        if (c.tudo) apagarTudo();
        c.tudo = false;
        const char par[2] = {ev.c, ev.c2};
        por(par, 2);
    } else if (digita && ev.ctrl) {
        const char k = tolower(ev.c);
        c.revelando = false;
        if (k == 'a') c.tudo = c.tam > 0;
        else if ((k == 'c' || k == 'x') && !c.mascara && c.tam) {  // sem seleção, vale o texto todo
            copiar(c.buf);
            if (k == 'x') { lembrar(false); apagarTudo(); c.tudo = false; }
        } else if (k == 'v' && g_copia[0]) {
            lembrar(false);
            if (c.tudo) apagarTudo();
            c.tudo = false;
            for (const char* p = g_copia; *p;) {
                int n = 1;
                while (((uint8_t)p[n] & 0xC0) == 0x80) n++;
                if (!c.soNumeros || (*p >= '0' && *p <= '9'))
                    if (!por(p, n)) break;
                p += n;
            }
        } else if ((k == 'z' || k == 'y') && !c.mascara) {
            c.tudo = false;
            if (k == 'z' ? historico::desfazer(&c, c.buf, sizeof(c.buf)) : historico::refazer(&c, c.buf, sizeof(c.buf)))
                c.tam = strlen(c.buf);
        }
    } else if (ev.tecla == Tecla::Del) {
        if (c.tam) lembrar(false);
        if (c.tudo) apagarTudo();
        else if (c.tam > 0) {  // um caractere inteiro (UTF-8)
            const int i = inicioDoUltimo(c.buf, c.tam);
            memset(c.buf + i, 0, c.tam - i);
            c.tam = i;
        }
        c.tudo = false;
        c.revelando = false;
    } else if (digita) {
        const char ch = ev.tecla == Tecla::Espaco ? ' ' : ev.c;
        if (c.soNumeros && !(ch >= '0' && ch <= '9')) return true;
        if (!c.tudo && c.tam >= c.max) return true;
        lembrar(ch != ' ' && !c.tudo);
        if (c.tudo) apagarTudo();
        c.tudo = false;
        por(&ch, 1);
        if (c.mascara && c.revelar) {
            c.revelando = true;
            c.revelouEm = millis();
        }
    } else {
        if (c.tudo) { c.tudo = false; desenharConteudo(c); }
        return false;
    }
    c.cursor = true;
    c.piscou = millis();
    desenharConteudo(c);
    return true;
}

}  // namespace campo

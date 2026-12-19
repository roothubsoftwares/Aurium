#include "popup.h"

#include <Arduino.h>
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../core/config.h"
#include "cores.h"
#include "texto.h"

namespace popup {

namespace {

using texto::Alinha;
using texto::Fonte;

bool g_escuro = false;

constexpr uint16_t COR_ATRAS = 0x5AEB;   // #5E5E5E
constexpr uint16_t COR_BORDA = 0x528A;   // #505050
constexpr uint16_t AMARELO = 0xFE00;     // #FFC107
constexpr uint16_t VERMELHO = 0xE1C6;    // #E53935
constexpr uint16_t VERDE = 0x4508;       // #43A047

uint16_t corCaixa() { return g_escuro ? cor::ESCURO_FUNDO : cor::CLARO_FUNDO; }
uint16_t corTexto() { return g_escuro ? cor::CLARO_FUNDO : cor::ESCURO_FUNDO; }

struct Botao {
    Escolha escolha;
    const char* rotulo;  // ex.: "Sim" (a primeira letra vira o atalho)
    char atalho;
    texto::Caixa caixa;
};

// Linha grossa de 2 px.
void linha2(int x0, int y0, int x1, int y1, uint16_t c) {
    auto& t = hal::tela();
    t.drawLine(x0, y0, x1, y1, c);
    t.drawLine(x0 + 1, y0, x1 + 1, y1, c);
}

void desenharIcone(Categoria cat) {
    auto& t = hal::tela();
    switch (cat) {
        case Categoria::Alerta:
        case Categoria::Decisao:
            t.fillTriangle(24, 13, 15, 30, 33, 30, AMARELO);
            t.fillRect(23, 18, 2, 7, cor::ESCURO_FUNDO);  // "!" sempre escuro sobre o amarelo
            t.fillRect(23, 27, 2, 2, cor::ESCURO_FUNDO);
            break;
        case Categoria::Erro:
            t.fillCircle(24, 22, 9, VERMELHO);
            t.fillCircle(24, 22, 7, corCaixa());
            linha2(18, 16, 30, 28, VERMELHO);
            break;
        case Categoria::Sucesso:
            t.fillCircle(24, 22, 9, VERDE);
            linha2(20, 22, 23, 25, cor::BRANCO);
            linha2(23, 25, 29, 18, cor::BRANCO);
            break;
    }
}

void desenharX() {
    uint16_t c = corTexto();
    linha2(215, 18, 223, 26, c);
    linha2(222, 18, 214, 26, c);
}

// Corta o texto com "…" para caber em max px.
void cortar(Fonte f, const char* in, char* out, size_t tam, int max) {
    strlcpy(out, in, tam);
    if (texto::largura(f, out) <= max) return;
    size_t n = strlen(out);
    while (n > 0) {
        do { n--; } while (n > 0 && ((uint8_t)out[n] & 0xC0) == 0x80);  // não corta no meio de um UTF-8
        if (n + 4 > tam) continue;
        strcpy(out + n, "…");
        if (texto::largura(f, out) <= max) return;
    }
}

// Quebra a mensagem por palavra em até 3 linhas de 208 px.
void desenharMensagem(const Fundo& caixa, const char* msg) {
    constexpr int X = 16, LARG = 208, TOPOS[3] = {45, 61, 77};
    char linha[96] = "";
    char tentativa[96];
    int nLinha = 0;
    const char* p = msg;
    while (*p && nLinha < 3) {
        const char* fim = p;
        while (*fim && *fim != ' ') fim++;
        size_t lenPalavra = fim - p;
        snprintf(tentativa, sizeof(tentativa), "%s%s%.*s", linha, *linha ? " " : "", (int)lenPalavra, p);
        if (*linha && texto::largura(Fonte::R12, tentativa) > LARG) {
            if (nLinha == 2) {  // não cabe: corta a última linha com "…"
                char cortado[96];
                snprintf(tentativa, sizeof(tentativa), "%s %s", linha, p);
                cortar(Fonte::R12, tentativa, cortado, sizeof(cortado), LARG);
                texto::desenhar(caixa, Fonte::R12, cortado, X, TOPOS[2], corTexto());
                Serial.printf("[popup] mensagem com mais de 3 linhas: \"%s\"\n", msg);
                return;
            }
            texto::desenhar(caixa, Fonte::R12, linha, X, TOPOS[nLinha++], corTexto());
            snprintf(linha, sizeof(linha), "%.*s", (int)lenPalavra, p);
        } else {
            strlcpy(linha, tentativa, sizeof(linha));
        }
        p = *fim ? fim + 1 : fim;
    }
    if (*linha && nLinha < 3) texto::desenhar(caixa, Fonte::R12, linha, X, TOPOS[nLinha], corTexto());
}

void desenharFoco(const Botao* b, int n, int foco) {
    auto& t = hal::tela();
    for (int i = 0; i < n; i++) {
        const auto& c = b[i].caixa;
        const uint16_t cf = i == foco ? corTexto() : corCaixa();
        t.drawRect(c.x - 3, c.y - 2, c.w + 6, c.h + 3, cf);
        // 9.7: borda grossa (o 2º px fica para fora; apagado também quando a opção muda).
        t.drawRect(c.x - 4, c.y - 3, c.w + 8, c.h + 5, config::conta().bordaGrossa ? cf : corCaixa());
    }
}

}  // namespace

void temaEscuro(bool escuro) { g_escuro = escuro; }

Escolha mostrar(Categoria cat, const char* titulo, const char* mensagem) {
    using idioma::T;
    using idioma::tr;
    auto& t = hal::tela();
    const Fundo caixa = Fundo::cor(corCaixa());
    const bool temX = cat != Categoria::Decisao;

    t.startWrite();
    t.fillScreen(COR_ATRAS);
    t.fillRect(6, 6, 228, 123, corCaixa());
    t.drawRect(6, 6, 228, 123, COR_BORDA);
    desenharIcone(cat);
    if (temX) desenharX();
    t.drawFastHLine(16, 37, 208, corTexto());
    t.drawFastHLine(16, 100, 208, corTexto());
    t.endWrite();

    char tituloCortado[64];
    cortar(Fonte::R14, titulo, tituloCortado, sizeof(tituloCortado), (temX ? 210 : 223) - 38);
    texto::desenhar(caixa, Fonte::R14, tituloCortado, 38, 15, corTexto());
    desenharMensagem(caixa, mensagem);

    // Botões da esquerda para a direita.
    Botao botoes[3];
    int n = 0;
    auto add = [&](Escolha e, T rotulo) {
        botoes[n].escolha = e;
        botoes[n].rotulo = tr(rotulo);
        char a = botoes[n].rotulo[0];
        botoes[n].atalho = (a >= 'A' && a <= 'Z') ? a - 'A' + 'a' : a;
        n++;
    };
    switch (cat) {
        case Categoria::Alerta: add(Escolha::Cancelar, T::Cancelar); add(Escolha::Nao, T::Nao); add(Escolha::Sim, T::Sim); break;
        case Categoria::Decisao: add(Escolha::Nao, T::Nao); add(Escolha::Sim, T::Sim); break;
        default: add(Escolha::Ok, T::Ok); break;
    }
    // Alinhados à direita, o último termina em x = 223, 16 px entre eles. O rótulo
    // aparece como "[S]im": a letra entre colchetes é o atalho.
    char rotulos[3][24];
    int x = 223;
    for (int i = n - 1; i >= 0; i--) {
        snprintf(rotulos[i], sizeof(rotulos[i]), "[%.1s]%s", botoes[i].rotulo, botoes[i].rotulo + 1);
        int w = texto::largura(Fonte::R12, rotulos[i]);
        x -= w;
        botoes[i].caixa = texto::desenhar(caixa, Fonte::R12, rotulos[i], x, 108, corTexto());
        x -= 16;
    }
    int foco = n - 1;  // começa no botão da direita (Sim ou Ok)
    desenharFoco(botoes, n, foco);

    const Escolha saidaX = cat == Categoria::Alerta ? Escolha::Cancelar : Escolha::Ok;
    for (;;) {
        sistema::tick();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo == teclado::Tipo::Atalho) continue;  // atalhos do sistema: depois
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            if (temX && (ev.ehEsc() || (ev.tecla == teclado::Tecla::Caractere && (ev.c == 'x' || ev.c == 'X'))))
                return saidaX;
            if (ev.tecla == teclado::Tecla::Esquerda && foco > 0) desenharFoco(botoes, n, --foco);
            else if (ev.tecla == teclado::Tecla::Direita && foco < n - 1) desenharFoco(botoes, n, ++foco);
            else if (ev.tecla == teclado::Tecla::Enter) return botoes[foco].escolha;
            else if (ev.tecla == teclado::Tecla::Caractere) {
                char c = (ev.c >= 'A' && ev.c <= 'Z') ? ev.c - 'A' + 'a' : ev.c;
                for (int i = 0; i < n; i++)
                    if (botoes[i].atalho == c) return botoes[i].escolha;
            }
        }
    }
}

}  // namespace popup

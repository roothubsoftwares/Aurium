#include "popup.h"

#include <Arduino.h>
#include <math.h>
#include <stdlib.h>
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "cores.h"
#include "texto.h"
#include "seletor.h"
#include "../core/registro.h"

namespace popup {

namespace {

using texto::Fonte;

bool g_escuro = false;

// --- Layout (tela 240x135; protótipo de 2026-12-19) ----------------------------------
constexpr int CX = 5, CY = 5, CW = 230, CH = 125, RAIO = 3;  // caixa: 5 px das bordas
constexpr int TIT_X = 11, TIT_Y = 8, TIT_FIM = 205;          // título em Roboto Medium 12
constexpr int FECHAR_X = 217, FECHAR_Y = 8, FECHAR_TAM = 14, FECHAR_CY = 15;  // ×
constexpr int ICONE_X = 12, ICONE_Y = 34, ICONE_TAM = 32;
constexpr int TXT_X = 54, TXT_Y = 26, TXT_PASSO = 14, TXT_LINHAS = 5, TXT_LARG = 152;  // Roboto 12
constexpr int SETA_X = 216, SETA_Y = 85, SETA_W = 9, SETA_H = 8;  // ▼ (ou ▲ no fim do texto)
constexpr int LINHA_Y = 102, LINHA_X0 = 13, LINHA_X1 = 226;
constexpr int BOT_Y = 109, BOT_FIM = 221, BOT_ESPACO = 14;  // Roboto Medium 12

// --- Cores ------------------------------------------------------------------------------
// Tema claro / escuro. As cores escuras dos ícones são as claras com a mesma "subida" de
// claridade do vermelho (#BA0000 → #FF7D7D, ~60% do caminho até o branco, em HSL).
constexpr uint16_t AMARELO_CLARO = 0xFD2A, AMARELO_ESCURO = 0xFED7;  // #F9A454 / #FDDABA
constexpr uint16_t VERMELHO_CLARO = 0xB800, VERMELHO_ESCURO = 0xFBEF;  // #BA0000 / #FF7D7D
constexpr uint16_t VERDE_CLARO = 0x3666, VERDE_ESCURO = 0xAF55;  // #33CC33 / #ADEBAD

uint16_t corCaixa() { return g_escuro ? 0x3186 : cor::BRANCO; }   // #333 / #FFF
uint16_t corTexto() { return g_escuro ? 0xE73C : 0x3186; }        // #E6E6E6 / #333
uint16_t corX() { return corTexto(); }  // [ABERTO] cor do × no tema escuro
uint16_t vermelho() { return g_escuro ? VERMELHO_ESCURO : VERMELHO_CLARO; }

// A cor no tema escuro: a mesma subida de claridade (HSL) do vermelho #BA0000 → #FF7D7D,
// ~60% do caminho até o branco. Para cores que a conta pode trocar (o azul padrão).
uint16_t clarear(uint16_t c) {
    float r = (c >> 11) / 31.0f, g = ((c >> 5) & 63) / 63.0f, b = (c & 31) / 31.0f;
    const float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b));
    float h = 0, s = 0, l = (mx + mn) / 2;
    const float d = mx - mn;
    if (d > 0) {
        s = d / (1 - fabsf(2 * l - 1));
        if (mx == r) h = fmodf((g - b) / d, 6);
        else if (mx == g) h = (b - r) / d + 2;
        else h = (r - g) / d + 4;
    }
    l += 0.5988f * (1 - l);
    const float C = (1 - fabsf(2 * l - 1)) * s, X = C * (1 - fabsf(fmodf(h, 2) - 1)), m = l - C / 2;
    float rr = 0, gg = 0, bb = 0;
    if (h < 0) h += 6;
    if (h < 1) { rr = C; gg = X; } else if (h < 2) { rr = X; gg = C; } else if (h < 3) { gg = C; bb = X; }
    else if (h < 4) { gg = X; bb = C; } else if (h < 5) { rr = X; bb = C; } else { rr = C; bb = X; }
    const int R = (int)((rr + m) * 31 + 0.5f), G = (int)((gg + m) * 63 + 0.5f), B = (int)((bb + m) * 31 + 0.5f);
    return (uint16_t)((R << 11) | (G << 5) | B);
}

// RGB565 nativo → bytes trocados (a ordem da tela, swap565).
inline uint16_t troca(uint16_t v) { return (uint16_t)((v << 8) | (v >> 8)); }

uint16_t misturar(uint16_t fundo, uint16_t cor, uint8_t a) {
    if (a == 0) return fundo;
    if (a == 255) return cor;
    const int r1 = fundo >> 11, g1 = (fundo >> 5) & 63, b1 = fundo & 31;
    const int r2 = cor >> 11, g2 = (cor >> 5) & 63, b2 = cor & 31;
    const int r = (r1 * (255 - a) + r2 * a + 127) / 255;
    const int g = (g1 * (255 - a) + g2 * a + 127) / 255;
    const int b = (b1 * (255 - a) + b2 * a + 127) / 255;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

// Pinta uma máscara de cobertura (gerar_recursos.py, MASCARAS) na cor pedida sobre um
// fundo liso. Uma linha por vez: no máximo 64 bytes de pilha.
void desenharMascara(int x, int y, int w, int h, const uint8_t* m, uint16_t cor, uint16_t fundo) {
    auto& t = hal::tela();
    uint16_t linha[40];
    for (int l = 0; l < h; l++) {
        for (int c = 0; c < w; c++) linha[c] = troca(misturar(fundo, cor, m[l * w + c]));
        t.pushImage(x, y + l, w, 1, (const lgfx::swap565_t*)linha);
    }
}

// Escurece 50% o que já está na tela (puxa cada canal para o preto). A tela do Cardputer
// devolve os pixels pela SPI, então isso não precisa de framebuffer: faixas de 8 linhas.
void escurecerTela() {
    auto& t = hal::tela();
    constexpr int FAIXA = 8;
    const int W = t.width(), H = t.height();
    uint16_t* buf = (uint16_t*)malloc(W * FAIXA * 2);
    if (!buf) {  // sem memória: um cinza escuro liso, como antes
        t.fillScreen(0x3186);
        return;
    }
    for (int y = 0; y < H; y += FAIXA) {
        const int h = (H - y) < FAIXA ? (H - y) : FAIXA;
        t.readRect(0, y, W, h, buf);  // vem em swap565
        for (int i = 0; i < W * h; i++) buf[i] = troca((troca(buf[i]) >> 1) & 0x7BEF);
        t.pushImage(0, y, W, h, (const lgfx::swap565_t*)buf);
    }
    free(buf);
}

void desenharIcone(Categoria cat) {
    const uint16_t f = corCaixa();
    switch (cat) {
        case Categoria::Alerta:
        case Categoria::Decisao:
            desenharMascara(ICONE_X, ICONE_Y, 32, 32, pop_alerta, g_escuro ? AMARELO_ESCURO : AMARELO_CLARO, f);
            break;
        case Categoria::Erro: desenharMascara(ICONE_X, ICONE_Y, 32, 32, pop_erro, vermelho(), f); break;
        case Categoria::Bloqueio: desenharMascara(ICONE_X, ICONE_Y, 32, 32, pop_bloqueio, vermelho(), f); break;
        case Categoria::Sucesso:
            desenharMascara(ICONE_X, ICONE_Y, 32, 32, pop_sucesso, g_escuro ? VERDE_ESCURO : VERDE_CLARO, f);
            break;
        case Categoria::Info:
            desenharMascara(ICONE_X, ICONE_Y, 33, 33, pop_info, g_escuro ? clarear(seletor::cor()) : seletor::cor(), f);
            break;
    }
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

// --- Mensagem: quebrada por palavra em linhas guardadas como (início, tamanho) ----------
constexpr int MAX_LINHAS = 48;
struct Linhas {
    uint16_t ini[MAX_LINHAS];
    uint8_t tam[MAX_LINHAS];
    int n = 0;
};

void quebrar(const char* msg, Linhas& L) {
    L.n = 0;
    const char* p = msg;
    char tentativa[128];
    while (*p && L.n < MAX_LINHAS) {
        const char* ini = p;
        const char* fimBom = p;  // fim da linha que ainda cabe
        const char* q = p;
        for (;;) {
            const char* fimPalavra = q;
            while (*fimPalavra && *fimPalavra != ' ' && *fimPalavra != '\n') fimPalavra++;
            int len = fimPalavra - ini;
            if (len >= (int)sizeof(tentativa)) len = sizeof(tentativa) - 1;
            memcpy(tentativa, ini, len);
            tentativa[len] = 0;
            if (fimBom != ini && texto::largura(Fonte::R12, tentativa) > TXT_LARG) break;  // vai para a próxima
            fimBom = fimPalavra;
            if (*fimPalavra != ' ') break;  // fim do texto ou do parágrafo
            q = fimPalavra + 1;
        }
        L.ini[L.n] = ini - msg;
        L.tam[L.n] = fimBom - ini;
        L.n++;
        p = fimBom;
        if (*p == ' ' || *p == '\n') p++;
    }
    if (*p) Serial.println("[popup] mensagem com mais de 48 linhas: cortada");
}

int ultimaPrimeira(const Linhas& L) { return L.n > TXT_LINHAS ? L.n - TXT_LINHAS : 0; }

// --- Itens que recebem o foco: o ▼, os botões e o × -----------------------------------
constexpr int ITEM_SETA = -1, ITEM_X = -2;

struct Botao {
    Escolha escolha;
    const char* rotulo;
    char atalho;     // a primeira letra, em minúscula
    uint16_t cor;
    int x;           // onde o texto começa
};

struct Estado {
    Categoria cat;
    bool temX;
    const char* msg;
    Linhas* linhas;
    int primeira = 0;  // primeira linha visível
    Botao botoes[3];
    int n = 0;
    int ordem[6];      // ordem do Tab
    int nOrdem = 0;
    int foco = 0;      // item em foco (ITEM_SETA, ITEM_X ou índice do botão)

    // ▼ enquanto há texto abaixo; no fim, ▲ para voltar ao começo.
    bool temSeta() const { return ultimaPrimeira(*linhas) > 0; }
    bool paraBaixo() const { return primeira < ultimaPrimeira(*linhas); }
};

void desenharSeta(const Estado& e) {
    auto& t = hal::tela();
    t.fillRect(SETA_X, SETA_Y, SETA_W, SETA_H, corCaixa());
    if (!e.temSeta()) return;
    const int x0 = SETA_X, x1 = SETA_X + SETA_W - 1, xm = SETA_X + SETA_W / 2;
    if (e.paraBaixo()) t.fillTriangle(x0, SETA_Y, x1, SETA_Y, xm, SETA_Y + SETA_H - 1, seletor::cor());
    else t.fillTriangle(x0, SETA_Y + SETA_H - 1, x1, SETA_Y + SETA_H - 1, xm, SETA_Y, seletor::cor());
}

void desenharTexto(Estado& e) {
    const Fundo caixa = Fundo::cor(corCaixa());
    hal::tela().fillRect(TXT_X, TXT_Y - 1, SETA_X - 9 - TXT_X, TXT_LINHAS * TXT_PASSO + 3, corCaixa());
    char buf[128];
    const Linhas& L = *e.linhas;
    for (int v = 0; v < TXT_LINHAS && e.primeira + v < L.n; v++) {
        const int i = e.primeira + v;
        const int n = L.tam[i] < sizeof(buf) - 1 ? L.tam[i] : sizeof(buf) - 1;
        memcpy(buf, e.msg + L.ini[i], n);
        buf[n] = 0;
        if (n) texto::desenhar(caixa, Fonte::R12, buf, TXT_X, TXT_Y + v * TXT_PASSO, corTexto());
    }
    desenharSeta(e);
}

// O seletor (seção 5, "Seletor") marca o item em foco: antes do ▼, do × ou do botão.
void marcar(const Estado& e, int item, bool ativo) {
    const uint16_t f = corCaixa();
    if (item == ITEM_SETA) seletor::desenharEm(SETA_X, SETA_Y + SETA_H / 2, ativo && e.temSeta(), f);
    else if (item == ITEM_X) seletor::desenharEm(FECHAR_X + 3, FECHAR_CY, ativo, f);
    else seletor::desenhar(e.botoes[item].x, BOT_Y, Fonte::M12, ativo, f);
}

void montarOrdem(Estado& e, bool naoVermelho) {
    e.nOrdem = 0;
    if (e.temSeta()) e.ordem[e.nOrdem++] = ITEM_SETA;
    // Botões: o principal (Sim/Ok) primeiro, a não ser que o Não esteja em vermelho.
    int sim = -1, nao = -1;
    for (int i = 0; i < e.n; i++) {
        if (e.botoes[i].escolha == Escolha::Sim || e.botoes[i].escolha == Escolha::Ok) sim = i;
        if (e.botoes[i].escolha == Escolha::Nao) nao = i;
    }
    if (naoVermelho && nao >= 0) e.ordem[e.nOrdem++] = nao;
    if (sim >= 0) e.ordem[e.nOrdem++] = sim;
    for (int i = e.n - 1; i >= 0; i--)  // o resto, da direita para a esquerda
        if (i != sim && !(naoVermelho && i == nao)) e.ordem[e.nOrdem++] = i;
    if (e.temX) e.ordem[e.nOrdem++] = ITEM_X;
}

void focar(Estado& e, int item) {
    if (item == e.foco) return;
    marcar(e, e.foco, false);
    e.foco = item;
    marcar(e, e.foco, true);
}

void rolar(Estado& e, int delta, bool naoVermelho) {
    int nova = e.primeira + delta;
    const int ult = ultimaPrimeira(*e.linhas);
    if (nova < 0) nova = 0;
    if (nova > ult) nova = ult;
    if (nova == e.primeira) return;
    (void)naoVermelho;
    marcar(e, e.foco, false);
    e.primeira = nova;
    desenharTexto(e);
    marcar(e, e.foco, true);
}

}  // namespace

void temaEscuro(bool escuro) { g_escuro = escuro; }

namespace {
Escolha mostrarInterno(Categoria cat, const char* titulo, const char* mensagem, bool naoVermelho, int espera);
}

int g_abertos = 0;  // pop-ups na tela agora (um aviso do sistema não abre por cima)

bool aberto() { return g_abertos > 0; }

void registrar(const char* titulo, Escolha e) {
    static const char* const NOMES[] = {"Sim", "Não", "Cancelar", "Ok"};
    registro::evento("Aviso \"%s\": %s", titulo, NOMES[(int)e]);
}

Escolha mostrar(Categoria cat, const char* titulo, const char* mensagem, bool naoVermelho) {
    g_abertos++;
    const Escolha e = mostrarInterno(cat, titulo, mensagem, naoVermelho, 0);
    g_abertos--;
    registrar(titulo, e);
    return e;
}

Escolha mostrarComEspera(const char* titulo, const char* mensagem, int segundos) {
    g_abertos++;
    const Escolha e = mostrarInterno(Categoria::Alerta, titulo, mensagem, false, segundos);
    g_abertos--;
    registrar(titulo, e);
    return e;
}

namespace {
Escolha mostrarInterno(Categoria cat, const char* titulo, const char* mensagem, bool naoVermelho, int espera) {
    using idioma::T;
    using idioma::tr;
    using teclado::Tecla;
    auto& t = hal::tela();
    const Fundo caixa = Fundo::cor(corCaixa());

    static Linhas linhas;  // ~150 bytes fora da pilha
    Estado e;
    e.cat = cat;
    e.temX = cat != Categoria::Decisao;
    e.msg = mensagem ? mensagem : "";
    e.linhas = &linhas;
    quebrar(e.msg, linhas);

    Serial.printf("[popup] categoria %d: %s\n", (int)cat, titulo ? titulo : "");
    escurecerTela();
    t.startWrite();
    t.fillRoundRect(CX, CY, CW, CH, RAIO, corCaixa());
    t.drawRoundRect(CX, CY, CW, CH, RAIO, seletor::cor());
    desenharIcone(cat);
    if (e.temX) desenharMascara(FECHAR_X, FECHAR_Y, FECHAR_TAM, FECHAR_TAM, pop_fechar, corX(), corCaixa());
    t.drawFastHLine(LINHA_X0, LINHA_Y, LINHA_X1 - LINHA_X0 + 1, seletor::cor());
    t.endWrite();

    char tituloCortado[64];
    cortar(Fonte::M12, titulo ? titulo : "", tituloCortado, sizeof(tituloCortado), TIT_FIM - TIT_X);
    texto::desenhar(caixa, Fonte::M12, tituloCortado, TIT_X, TIT_Y, corTexto());
    desenharTexto(e);

    // Botões da esquerda para a direita. Cancelar e Não em #333 (o Não em vermelho quando
    // é o indicado); Sim e Ok na cor padrão.
    auto add = [&](Escolha esc, T rotulo, uint16_t c) {
        Botao& b = e.botoes[e.n++];
        b.escolha = esc;
        b.rotulo = tr(rotulo);
        const char a = b.rotulo[0];
        b.atalho = (a >= 'A' && a <= 'Z') ? a - 'A' + 'a' : a;
        b.cor = c;
    };
    const uint16_t corNao = naoVermelho ? vermelho() : corTexto();
    constexpr uint16_t CINZA_OK = 0xA514;  // #A1A1A1: o Ok ainda não vale
    if (espera > 0) {
        add(Escolha::Cancelar, T::Cancelar, corTexto());
        add(Escolha::Ok, T::Ok, CINZA_OK);
    } else switch (cat) {
        case Categoria::Alerta:
            add(Escolha::Cancelar, T::Cancelar, corTexto());
            add(Escolha::Nao, T::Nao, corNao);
            add(Escolha::Sim, T::Sim, seletor::cor());
            break;
        case Categoria::Decisao:
            add(Escolha::Nao, T::Nao, corNao);
            add(Escolha::Sim, T::Sim, seletor::cor());
            break;
        default: add(Escolha::Ok, T::Ok, seletor::cor()); break;
    }
    // Alinhados à direita (o último termina em x = 221), com a primeira letra sublinhada:
    // é o atalho.
    int x = BOT_FIM;
    for (int i = e.n - 1; i >= 0; i--) {
        Botao& b = e.botoes[i];
        x -= texto::largura(Fonte::M12, b.rotulo);
        b.x = x;
        texto::desenhar(caixa, Fonte::M12, b.rotulo, x, BOT_Y, b.cor);
        char letra[5] = {b.rotulo[0], 0};
        if (((uint8_t)letra[0] & 0xE0) == 0xC0) { letra[1] = b.rotulo[1]; letra[2] = 0; }  // letra acentuada
        t.drawFastHLine(x, BOT_Y + 13, texto::largura(Fonte::M12, letra), b.cor);
        x -= BOT_ESPACO;
    }

    montarOrdem(e, naoVermelho);
    e.foco = e.ordem[0];  // o ▼ quando há mais texto; senão o botão principal
    if (espera > 0) e.foco = 0;  // com espera, o foco começa no Cancelar
    marcar(e, e.foco, true);

    // Contador embaixo da mensagem (5.ª linha do texto); no fim, o Ok fica na cor de destaque.
    const uint32_t fimEspera = millis() + (uint32_t)espera * 1000;
    int ultimoSeg = -1;
    texto::Caixa cxContador;
    auto esperando = [&] { return espera > 0 && (int32_t)(fimEspera - millis()) > 0; };
    auto atualizarContador = [&] {
        if (espera <= 0) return;
        const int32_t falta = (int32_t)(fimEspera - millis());
        const int seg = falta > 0 ? (falta + 999) / 1000 : 0;
        if (seg == ultimoSeg) return;
        ultimoSeg = seg;
        const int y = TXT_Y + (TXT_LINHAS - 1) * TXT_PASSO;
        if (seg > 0) {
            char buf[48];
            snprintf(buf, sizeof(buf), idioma::atual() == idioma::Lingua::Pt ? "Aguarde %d s para continuar"
                                       : idioma::atual() == idioma::Lingua::Es ? "Espera %d s para continuar"
                                                                                : "Wait %d s to continue", seg);
            cxContador = texto::trocar(caixa, cxContador, Fonte::M12, buf, TXT_X, y, seletor::cor());
        } else {
            cxContador = texto::trocar(caixa, cxContador, Fonte::M12, "", TXT_X, y, corTexto());
            Botao& ok = e.botoes[1];
            ok.cor = seletor::cor();
            texto::desenhar(caixa, Fonte::M12, ok.rotulo, ok.x, BOT_Y, ok.cor);
            t.drawFastHLine(ok.x, BOT_Y + 13, texto::largura(Fonte::M12, "O"), ok.cor);
        }
    };
    atualizarContador();

    auto posicao = [&](int item) {
        for (int i = 0; i < e.nOrdem; i++) if (e.ordem[i] == item) return i;
        return 0;
    };
    auto ativar = [&](int item, Escolha& saida) -> bool {
        if (item == ITEM_SETA) {  // ▼ desce uma tela; o ▲ volta ao começo
            rolar(e, e.paraBaixo() ? TXT_LINHAS : -e.primeira, naoVermelho);
            return false;
        }
        if (item == ITEM_X) { saida = cat == Categoria::Alerta ? Escolha::Cancelar : Escolha::Ok; return true; }
        if (e.botoes[item].escolha == Escolha::Ok && esperando()) return false;  // o Ok ainda não vale
        saida = e.botoes[item].escolha;
        return true;
    };
    const Escolha saidaX = cat == Categoria::Alerta ? Escolha::Cancelar : Escolha::Ok;

    for (;;) {
        sistema::tick();
        atualizarContador();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo == teclado::Tipo::Atalho) {
                if (cat == Categoria::Info && (ev.c == 'i' || ev.c == 'I')) return Escolha::Ok;  // Opt + I fecha a ajuda
                continue;  // atalhos do sistema: depois
            }
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            const char c = (ev.tecla == Tecla::Caractere && ev.c >= 'A' && ev.c <= 'Z') ? ev.c - 'A' + 'a' : ev.c;
            const bool car = ev.tecla == Tecla::Caractere;
            if (e.temX && (ev.ehEsc() || (car && c == 'x'))) return saidaX;
            // ▼ / ▲ sem o Fn: aqui não há o que digitar.
            // Sem texto para rolar, ↓ leva aos botões e ↑ volta ao ▼ / ▲.
            if (ev.tecla == Tecla::Baixo || (car && (c == '.' || c == '>'))) {
                if (e.paraBaixo()) rolar(e, TXT_LINHAS, naoVermelho);
                else if (e.foco == ITEM_SETA || e.foco == ITEM_X) focar(e, e.ordem[e.temSeta() ? 1 : 0]);
                continue;
            }
            if (ev.tecla == Tecla::Cima || (car && (c == ';' || c == ':'))) {
                if (e.foco >= 0 && e.temSeta()) focar(e, ITEM_SETA);
                else rolar(e, -TXT_LINHAS, naoVermelho);
                continue;
            }
            if (ev.tecla == Tecla::Tab) {
                const int p = posicao(e.foco);
                focar(e, e.ordem[(p + (ev.shift ? e.nOrdem - 1 : 1)) % e.nOrdem]);
                continue;
            }
            const bool esq = ev.tecla == Tecla::Esquerda || (car && c == ',');
            const bool dir = ev.tecla == Tecla::Direita || (car && c == '/');
            if (esq || dir) {  // ← / → andam pelos botões, da esquerda para a direita
                int i = e.foco >= 0 ? e.foco : (dir ? -1 : e.n);
                i += dir ? 1 : -1;
                if (i >= 0 && i < e.n) focar(e, i);
                else if (dir && e.temX) focar(e, ITEM_X);
                continue;
            }
            if (ev.tecla == Tecla::Enter) {
                Escolha s;
                if (ativar(e.foco, s)) return s;
                continue;
            }
            if (car)
                for (int i = 0; i < e.n; i++)
                    if (e.botoes[i].atalho == c && !(e.botoes[i].escolha == Escolha::Ok && esperando()))
                        return e.botoes[i].escolha;
        }
    }
}
}  // namespace

}  // namespace popup

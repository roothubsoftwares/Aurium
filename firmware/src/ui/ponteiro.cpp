#include "ponteiro.h"

#include <Arduino.h>
#include <new>
#include "../core/config.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "barra.h"
#include "navegar.h"
#include "popup.h"
#include "seletor.h"

using teclado::Evento;
using teclado::Tecla;
using teclado::Tipo;

namespace alvo {

enum class Que : uint8_t { Item, Letra, Tecla, Valor, Caixa, Barra, Painel, RodaDeLado };

struct Alvo {
    Que que;
    uint8_t dado;  // a letra, a tecla ou o valor
    int16_t x, y, w, h, px, py;
    bool tem(int a, int b) const { return a >= x && a < x + w && b >= y && b < y + h; }
    bool igual(const Alvo& o) const { return que == o.que && x == o.x && y == o.y; }
};

constexpr int MAX = 56;
Alvo g_a[MAX];
int g_n = 0;
int g_dx = 0;
int g_parado = 0;

struct Foco { int16_t x, y; bool ha, fora; } g_foco = {};

struct Guardados { int n; Foco foco; Alvo a[1]; };

namespace {

void tirar(int i) { memmove(g_a + i, g_a + i + 1, (--g_n - i) * sizeof(Alvo)); }

void por(Que q, int dado, int x, int y, int w, int h, int px, int py) {
    x += g_dx;
    if (px < 0) px = x + w / 2; else px += g_dx;
    if (py < 0) py = y + h / 2;
    const Alvo a = {q, (uint8_t)dado, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (int16_t)px, (int16_t)py};
    for (int i = g_n - 1; i >= 0; i--) if (g_a[i].igual(a)) tirar(i);
    if (g_n == MAX) tirar(0);
    g_a[g_n++] = a;
}

// O ponto do alvo foi pintado por cima: ele não está mais na tela.
void pintou(int x, int y, int w, int h) {
    if (g_parado) return;
    for (int i = g_n - 1; i >= 0; i--) {
        const Alvo& a = g_a[i];
        if (a.px >= x && a.px < x + w && a.py >= y && a.py < y + h) tirar(i);
    }
    if (g_foco.ha && g_foco.x >= x && g_foco.x < x + w && g_foco.y >= y && g_foco.y < y + h) g_foco.ha = false;
}

const Alvo* achar(Que q) {
    for (int i = g_n - 1; i >= 0; i--) if (g_a[i].que == q) return &g_a[i];
    return nullptr;
}

const Alvo* em(int x, int y) {
    const Alvo* p = nullptr;
    // Fora do painel, só a barra (se ele não a cobriu).
    const Alvo* painel = achar(Que::Painel);
    const bool fora = painel && !painel->tem(x, y);
    // O menor vence: um botão dentro de uma linha.
    for (int i = 0; i < g_n; i++) {
        const Alvo& a = g_a[i];
        if (a.que == Que::Painel || a.que == Que::RodaDeLado || !a.tem(x, y)) continue;
        if (fora && a.que != Que::Barra) continue;
        if (!p || a.w * a.h < p->w * p->h) p = &a;
    }
    return p;
}

}  // namespace

void item(int x, int y, int w, int h, int px, int py) {
    for (int i = g_n - 1; i >= 0; i--) {
        const Alvo& a = g_a[i];
        if ((a.que == Que::Letra || a.que == Que::Item) && a.px >= x + g_dx && a.px < x + g_dx + w && a.py >= y && a.py < y + h) tirar(i);
    }
    por(Que::Item, 0, x, y, w, h, px, py);
}
void porTab(int x, int y, int w, int h) { item(x, y, w, h); g_a[g_n - 1].dado = 1; }
void aba(int x, int y, int w, int h) { item(x, y, w, h); g_a[g_n - 1].dado = 2; }
void letra(int x, int y, int w, int h, char c) { por(Que::Letra, c, x - 4, y - 2, w + 8, h + 4, x + w / 2, y + h / 2); }
void tecla(int x, int y, int w, int h, Tecla t, int px, int py) { por(Que::Tecla, (int)t, x, y, w, h, px, py); }
void valor(int x, int y, int w, int h, int porcento) { por(Que::Valor, porcento, x, y, w, h, -1, -1); }
void caixa(int x, int y, int w, int h, bool digitando) { por(Que::Caixa, digitando, x, y, w, h, x + 1, y); }
void painel(int x, int y, int w, int h, int px, int py) { por(Que::Painel, 0, x, y, w, h, px, py); }
void barra(int h) { por(Que::Barra, 0, 0, 0, 240, h, 120, h / 2); }
void rodaDeLado(int px, int py) { por(Que::RodaDeLado, 0, 0, 0, 240, 135, px, py); }
void rodaComShift(int px, int py) { por(Que::RodaDeLado, 1, 0, 0, 240, 135, px, py); }

void foco(int x, int y, bool fora) { g_foco = {(int16_t)(x + g_dx), (int16_t)y, true, fora}; }
void semFoco(int x, int y) { if (g_foco.ha && g_foco.x == x + g_dx && g_foco.y == y) g_foco.ha = false; }

Guardados* guardar() {
    Guardados* g = (Guardados*)malloc(sizeof(Guardados) + g_n * sizeof(Alvo));
    if (!g) return nullptr;
    g->n = g_n;
    g->foco = g_foco;
    memcpy(g->a, g_a, g_n * sizeof(Alvo));
    return g;
}
void devolver(Guardados* g) {
    if (!g) return;
    g_n = g->n;
    g_foco = g->foco;
    memcpy(g_a, g->a, g_n * sizeof(Alvo));
    free(g);
}
void deslocar(int dx) { g_dx = dx; }
Parado::Parado() { g_parado++; }
Parado::~Parado() { g_parado--; }

void listar(void (*linha)(const char*)) {
    static const char* const N[] = {"item", "letra", "tecla", "valor", "caixa", "barra", "painel", "roda"};
    char s[80];
    for (int i = 0; i < g_n; i++) {
        const Alvo& a = g_a[i];
        if (a.que == Que::Letra) snprintf(s, sizeof(s), "%s %d,%d %dx%d '%c'", N[(int)a.que], a.x, a.y, a.w, a.h, a.dado);
        else snprintf(s, sizeof(s), "%s %d,%d %dx%d %d", N[(int)a.que], a.x, a.y, a.w, a.h, a.dado);
        linha(s);
    }
    snprintf(s, sizeof(s), "foco %s %d,%d", g_foco.ha ? "em" : "nao sei", g_foco.x, g_foco.y);
    linha(s);
}

}  // namespace alvo

namespace ponteiro {

namespace {

using alvo::Alvo;
using alvo::Que;

// --- A seta (modelo E, escolhido pelo mantenedor em 2026-12-23; docs/propostas/mouse_seta.py) ---
// Cada ponto: quanto cobre do fundo (byte alto) e a claridade, do contorno ao branco (byte baixo).
// A ponta que clica é o ponto (1, 1).
constexpr int SW = 9, SH = 12;
const uint16_t SETA[SW * SH] = {
    0xC21E, 0xD01E, 0x131A, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
    0xF31E, 0xFF8F, 0xC81E, 0x0D27, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
    0xEF1D, 0xFFFF, 0xFF81, 0xBD1D, 0x091C, 0x0000, 0x0000, 0x0000, 0x0000,
    0xEF1D, 0xFFFF, 0xFFFE, 0xFF75, 0xB11E, 0x0533, 0x0000, 0x0000, 0x0000,
    0xEF1D, 0xFFFF, 0xFFFF, 0xFFFC, 0xFF69, 0xA41D, 0x0200, 0x0000, 0x0000,
    0xEF1D, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFA, 0xFF5D, 0x961E, 0x0100, 0x0000,
    0xEF1D, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFF6, 0xFF54, 0x881E, 0x0000,
    0xEF1D, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFF2, 0xFF4A, 0x731F,
    0xEF1D, 0xFFFF, 0xFFFE, 0xFF91, 0xFF56, 0xFF56, 0xFF56, 0xFF47, 0xB81E,
    0xEF1D, 0xFFFA, 0xFF6E, 0xC01E, 0x411F, 0x401F, 0x401F, 0x401F, 0x0E24,
    0xF61E, 0xFF54, 0xA31D, 0x062A, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
    0x661E, 0x721D, 0x0100, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
};

int g_x = 120, g_y = 67;
uint8_t g_botoes = 0, g_apertados = 0;
bool g_ha = false;          // há um mouse em uso
bool g_naTela = false;      // a seta está desenhada agora
int g_sx, g_sy, g_sw, g_sh; // onde
uint16_t g_fundo[SW * SH];  // o que estava embaixo dela
Captura g_captura = nullptr;
int g_escondido = 0;
bool g_app = false, g_appUsa = false;

bool pode() { return g_ha && (!g_captura || popup::aberto()) && !g_escondido && !(g_app && !g_appUsa && !popup::aberto()) && !sistema::telaApagada(); }

void tirarSeta() {
    if (!g_naTela) return;
    g_naTela = false;
    hal::escreverCru(g_sx, g_sy, g_sw, g_sh, g_fundo);
}

// Antes de qualquer desenho ou leitura da tela.
void aoDesenhar(int x, int y, int w, int h, bool leitura) {
    if (g_naTela && x < g_sx + g_sw && x + w > g_sx && y < g_sy + g_sh && y + h > g_sy) tirarSeta();
    if (!leitura && w >= 3 && h >= 3) alvo::pintou(x, y, w, h);
}

void porSeta() {
    if (g_naTela) return;
    g_sx = max(0, g_x - 1);
    g_sy = max(0, g_y - 1);
    const int fx = g_sx - (g_x - 1), fy = g_sy - (g_y - 1);  // o pedaço que ficou fora da tela
    g_sw = min(SW - fx, 240 - g_sx);
    g_sh = min(SH - fy, 135 - g_sy);
    hal::lerCru(g_sx, g_sy, g_sw, g_sh, g_fundo);
    uint16_t b[SW * SH];
    for (int j = 0; j < g_sh; j++)
        for (int i = 0; i < g_sw; i++) {
            const uint16_t s = SETA[(j + fy) * SW + i + fx], c = g_fundo[j * g_sw + i];
            const int a = s >> 8, v = s & 255;
            const uint16_t f = (uint16_t)(c << 8 | c >> 8);  // a tela fala com os bytes trocados
            const int r = ((f >> 11) * (255 - a) + (v >> 3) * a) / 255, g = (((f >> 5) & 63) * (255 - a) + (v >> 2) * a) / 255,
                      z = ((f & 31) * (255 - a) + (v >> 3) * a) / 255;
            const uint16_t o = (uint16_t)(r << 11 | g << 5 | z);
            b[j * g_sw + i] = (uint16_t)(o << 8 | o >> 8);
        }
    hal::escreverCru(g_sx, g_sy, g_sw, g_sh, b);
    g_naTela = true;
}

// --- O clique: um passo por volta, conferindo onde o foco está ----------------------------------

struct Ida {
    bool ha = false, direito = false;
    Alvo a;
    int querido = 0;        // Valor: a porcentagem do clique
    int passos = 0, semSair = 0;
    int fx = -1, fy = -1;   // onde o foco estava antes do último passo
    int valorAntes = -1;
    int voltas = 0;         // quantas vezes mudou de sentido: passou por cima e não parou nele
    Tecla ultima = Tecla::Nenhuma;
} g_ida;
bool g_rodouParaCima = false;

void mandar(Tecla t, char c = 0, bool shift = false) {
    Evento ev;
    ev.shift = shift;
    ev.tecla = t;
    ev.c = t == Tecla::Espaco ? ' ' : c;
    ev.fn = t != Tecla::Caractere;
    teclado::injetar(ev);
}

bool focado(const Alvo& a) {
    // O seletor fica antes do item: vale o ponto onde o item começa.
    const int x = alvo::g_foco.x, y = alvo::g_foco.y;
    return alvo::g_foco.ha && y >= a.y && y < a.y + a.h && x >= a.x - 3 && x < a.x + a.w;
}

void passo() {
    if (teclado::pendente()) return;
    // A rodinha não leva o foco para a barra: ele volta para a tela.
    if (g_rodouParaCima) {
        g_rodouParaCima = false;
        if (barra::foco().item != barra::Item::Nenhum && !popup::aberto()) { mandar(Tecla::Baixo); return; }
    }
    if (!g_ida.ha) return;
    Ida& i = g_ida;
    const Alvo* a = nullptr;
    for (int k = 0; k < alvo::g_n; k++) if (alvo::g_a[k].igual(i.a)) a = &alvo::g_a[k];
    if (!a || ++i.passos > 60) { i.ha = false; return; }  // a tela mudou
    if (barra::foco().item != barra::Item::Nenhum && !popup::aberto()) { mandar(Tecla::Baixo); return; }
    if (a->que == Que::Caixa && a->dado) { i.ha = false; return; }  // já está digitando
    if (a->que == Que::Letra && a->dado < 32) {  // um alvo numerado de um app em Lua: vale sempre
        i.ha = false;
        mandar(Tecla::Caractere, a->dado, i.direito);
        return;
    }
    if (a->que == Que::Letra && !i.direito && !alvo::g_foco.fora && !teclado::digitando()) {
        i.ha = false;
        mandar(Tecla::Caractere, a->dado);
        return;
    }
    if (focado(*a) || (a->que == Que::Valor && !alvo::g_foco.ha) ||
        (a->que == Que::Valor && alvo::g_foco.y >= a->y && alvo::g_foco.y < a->y + a->h)) {
        if (a->que == Que::Valor) {
            const int d = i.querido - a->dado;
            if (abs(d) <= 5 || i.valorAntes == a->dado) { i.ha = false; return; }
            i.valorAntes = a->dado;
            mandar(d > 0 ? Tecla::Direita : Tecla::Esquerda);
            return;
        }
        i.ha = false;
        if (a->que == Que::Item && a->dado == 2) return;  // a aba já trocou
        if (i.direito) {
            Evento ev;
            ev.tipo = Tipo::MenuOpcoes;
            ev.tecla = Tecla::Enter;
            teclado::injetar(ev);
        } else mandar(Tecla::Enter);
        return;
    }
    // Anda até lá. Se a seta não mexeu no foco, tenta o Tab, que passa por tudo.
    const int fx = alvo::g_foco.ha ? alvo::g_foco.x : -1, fy = alvo::g_foco.ha ? alvo::g_foco.y : -1;
    if (fx < 0 || (fx == i.fx && fy == i.fy)) i.semSair++;
    i.fx = fx;
    i.fy = fy;
    if (i.semSair > 10) { i.ha = false; return; }
    const bool naFila = fx >= 0 && fy >= a->y && fy < a->y + a->h;
    if (i.semSair || (a->que == Que::Item && a->dado && !(a->dado == 2 && naFila))) { mandar(Tecla::Tab); return; }
    const Tecla t = fy < a->y ? Tecla::Baixo : fy >= a->y + a->h ? Tecla::Cima : fx < a->x ? Tecla::Direita : Tecla::Esquerda;
    const bool contrario = (t == Tecla::Cima && i.ultima == Tecla::Baixo) || (t == Tecla::Baixo && i.ultima == Tecla::Cima) ||
                           (t == Tecla::Esquerda && i.ultima == Tecla::Direita) || (t == Tecla::Direita && i.ultima == Tecla::Esquerda);
    if (contrario && ++i.voltas > 2) { i.ha = false; return; }  // não recebe o foco (um item apagado)
    i.ultima = t;
    mandar(t);
}

void clicar(bool direito) {
    const Alvo* a = alvo::em(g_x, g_y);
    g_ida.ha = false;
    if (!a) {
        const Alvo* p = alvo::achar(Que::Painel);
        if (p && !direito && !p->tem(g_x, g_y)) mandar(Tecla::Esc);
        // O botão direito num lugar vazio volta. No Terminal ele é copiar e colar.
        const Alvo* r = alvo::achar(Que::RodaDeLado);
        if (direito && !popup::aberto() && !(r && r->dado)) mandar(Tecla::Esc);
        return;
    }
    if (a->que == Que::Barra) {
        if (!direito) navegar::cliqueNaBarra(g_x);
        return;
    }
    if (a->que == Que::Tecla) {
        if (!direito) mandar((Tecla)a->dado);
        return;
    }
    if (direito && a->que != Que::Item && !(a->que == Que::Letra && a->dado < 32)) return;
    g_ida = Ida();
    g_ida.ha = true;
    g_ida.direito = direito;
    g_ida.a = *a;
    if (a->que == Que::Valor) g_ida.querido = constrain((g_x - a->x) * 100 / max(1, a->w - 1), 0, 100);
}

// O que o mouse fez, com a seta já no lugar novo.
void agir(bool andou, int roda, uint8_t novos, uint8_t botoes) {
    if (!pode()) return;
    if (roda && alvo::g_foco.ha && alvo::g_foco.fora && !popup::aberto()) {
        mandar(Tecla::Baixo);  // o foco estava num botão do cabeçalho: volta para a lista
    } else if (roda) {
        const Alvo* r = popup::aberto() ? nullptr : alvo::achar(Que::RodaDeLado);
        const bool lado = r && !r->dado, shift = r && r->dado;
        for (int i = min(abs(roda), 4); i > 0; i--)
            mandar(roda > 0 ? lado ? Tecla::Esquerda : Tecla::Cima : lado ? Tecla::Direita : Tecla::Baixo, 0, shift);
        g_rodouParaCima = roda > 0 && !r;
    }
    if (novos & ESQUERDO) clicar(false);
    else if (novos & DIREITO) clicar(true);
    else if (novos & VOLTAR) mandar(Tecla::Esc);
    else if ((botoes & ESQUERDO) && g_ida.ha && g_ida.a.que == Que::Valor)  // arrastando a barra de volume
        g_ida.querido = constrain((g_x - g_ida.a.x) * 100 / max(1, g_ida.a.w - 1), 0, 100);
    else if ((botoes & ESQUERDO) && andou && !g_ida.ha) {
        const Alvo* a = alvo::em(g_x, g_y);
        if (a && a->que == Que::Valor) clicar(false);
    }
}

}  // namespace

void iniciar() { hal::aoDesenhar(aoDesenhar); }

void mover(int dx, int dy, int roda, uint8_t botoes) {
    teclado::marcarAtividade();
    const uint8_t novos = botoes & ~g_botoes;
    g_botoes = botoes;
    if (sistema::telaApagada()) return;  // só acorda a tela
    g_apertados |= novos;
    if (g_captura && !popup::aberto()) { g_captura(dx, dy, roda, botoes); return; }
    // A seta só aparece quando um mouse se mexe ou é apertado: o receptor de um teclado, que também
    // se anuncia como mouse, manda avisos vazios.
    if (dx || dy || roda || botoes) g_ha = true;
    if (dx || dy) {
        // A tela é pequena: o movimento encolhe pela velocidade escolhida, sem perder os restos.
        static const uint8_t PASSO[5] = {18, 28, 42, 60, 85};  // % de px por ponto do mouse
        static int rx = 0, ry = 0;
        const int v = PASSO[constrain((int)config::aparelho().mouseVel, 1, 5) - 1] * (max(abs(dx), abs(dy)) > 14 ? 3 : 2) / 2;
        rx += dx * v;
        ry += dy * v;
        irPara(g_x + rx / 100, g_y + ry / 100);
        rx %= 100;
        ry %= 100;
    }
    agir(dx || dy, roda, novos, botoes);
}

void apontar(int x, int y, int roda, uint8_t botoes) {
    teclado::marcarAtividade();
    const uint8_t novos = botoes & ~g_botoes;
    g_botoes = botoes;
    if (sistema::telaApagada()) return;  // só acorda a tela
    g_apertados |= novos;
    if (g_captura && !popup::aberto()) return;  // o mouse está controlando um computador
    const bool andou = x != g_x || y != g_y;
    irPara(x, y);
    agir(andou, roda, novos, botoes);
}

void largar() {
    g_botoes = 0;
    sumir();
}

void irPara(int x, int y) {
    g_ha = true;
    x = constrain(x, 0, 239);
    y = constrain(y, 0, 134);
    if (x == g_x && y == g_y) return;
    if (g_naTela) hal::entre([] { tirarSeta(); });
    g_x = x;
    g_y = y;
}

void teclou() { sumir(); }

void sumir() {
    g_ha = false;
    if (g_naTela) hal::entre([] { tirarSeta(); });
}

void atualizar() {
    passo();
    if (!pode()) { if (g_naTela) hal::entre([] { tirarSeta(); }); return; }
    if (!g_naTela) hal::entre([] { porSeta(); });
}

Capturar::Capturar(Captura c) : antes(g_captura) { g_captura = c; g_ida.ha = false; }
Capturar::~Capturar() { g_captura = antes; }
Esconder::Esconder() { g_escondido++; }
Esconder::~Esconder() { g_escondido--; }
App::App() : antes(g_app), usava(g_appUsa) { g_app = true; g_appUsa = false; }
App::~App() { g_app = antes; g_appUsa = usava; }
void appUsaMouse() { g_appUsa = true; }

uint8_t apertados() { const uint8_t b = g_apertados; g_apertados = 0; return b; }

Estado estado() { return {g_x, g_y, g_botoes, pode()}; }

}  // namespace ponteiro

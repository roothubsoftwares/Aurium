#include "barra.h"
#include "../core/bateria.h"

#include <Arduino.h>
#include <math.h>
#include <M5GFX.h>
#include "../core/apps.h"
#include "../core/config.h"
#include "../core/registro.h"
#include "../core/relogio.h"
#include "../core/tarefas.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "cores.h"
#include "estilo.h"
#include "fundo.h"
#include "icone_alfa.h"
#include "icones_apps.h"
#include "ponteiro.h"
#include "texto.h"

namespace barra {

namespace {

constexpr int APPS_X = 17, APPS_PASSO = 15, MAX_ABERTOS = 6;
constexpr int BAT_W = 24, BAT_H = 10;  // o corpo; o pino (2x4) fica à esquerda
constexpr int HORA_FIM = 235, HORA_FIM_JANELA = 208;
constexpr uint16_t VERDE_FRENTE = 0x3FE0;  // #39FF02
constexpr uint16_t VERDE_NOTIF = 0x9FE0;  // #99FF00

// Cores da bateria pela carga.
uint16_t corBateria(int pct) {
    if (pct <= 20) return 0xF9E7;  // #FF3B3B
    if (pct <= 50) return 0xFE00;  // #FFC107
    return 0x3FE0;                 // #39FF02
}

char g_abertos[MAX_ABERTOS][24];
int g_nAbertos = 0;
char g_naTela[24] = "";
bool g_notif = false, g_atualizacao = false, g_janela = false, g_textoDaConta = false;
Fundo g_mesa;
bool g_temMesa = false;
Foco g_foco;

bool naMesa() { return g_temMesa && !g_janela; }
int nivelBarra() { return naMesa() || g_textoDaConta ? estilo::nivel() : 0; }

struct Estado {
    int hora = -1, minuto = -1, bateria = -2;
    int nivel = 0;
    bool mesa = false;
    bool fn = false, caps = false, notif = false, atualizacao = false, janela = false;
    uint16_t corBarra = 0;
    bool porcentagem = true, h24 = true;
    Foco foco;
    bool operator!=(const Estado& o) const {
        return hora != o.hora || minuto != o.minuto || bateria != o.bateria || fn != o.fn || caps != o.caps ||
               nivel != o.nivel || mesa != o.mesa || notif != o.notif || janela != o.janela || atualizacao != o.atualizacao || corBarra != o.corBarra ||
               porcentagem != o.porcentagem || h24 != o.h24 || foco.item != o.foco.item ||
               foco.indice != o.foco.indice;
    }
};

Estado g_desenhado;
struct Caixa { Foco foco; int16_t x, w; };
Caixa g_caixas[MAX_ITENS + 2];  // onde cada item ficou (para o mouse)
int g_nCaixas = 0;
uint32_t g_ultimaLeitura = 0;
int g_bateria = -1;

void lerAbertos() {
    g_nAbertos = 0;
    if (g_naTela[0]) strlcpy(g_abertos[g_nAbertos++], g_naTela, sizeof(g_abertos[0]));
    const char* conta = config::idConta();
    if (!conta[0]) return;
    tarefas::Tarefa t[MAX_ABERTOS];
    const int n = tarefas::listar(conta, t, MAX_ABERTOS);
    static int ultimoN = -1;
    if (n != ultimoN) { Serial.printf("[barra] %d app(s) aberto(s)\n", n); ultimoN = n; }
    for (int i = 0; i < n && g_nAbertos < MAX_ABERTOS; i++) {
        if (!strcmp(t[i].id, g_naTela)) continue;
        strlcpy(g_abertos[g_nAbertos++], t[i].id, sizeof(g_abertos[0]));
    }
}

Estado lerEstado() {
    Estado e;
    relogio::horaMinuto(e.hora, e.minuto);
    // A bateria muda devagar: lê no máximo a cada 5 s.
    if (g_ultimaLeitura == 0 || millis() - g_ultimaLeitura > 5000) {
        g_bateria = hal::bateriaPorcento();
        g_ultimaLeitura = millis();
    }
    e.bateria = g_bateria;
    e.fn = teclado::fnFixado();
    e.caps = teclado::capsLock();
    e.nivel = nivelBarra();
    e.mesa = naMesa();
    e.notif = g_notif;
    e.atualizacao = g_atualizacao;
    e.janela = g_janela;
    e.corBarra = config::conta().corBarra;           // 9.3
    e.porcentagem = config::conta().porcentagem;
    e.h24 = config::aparelho().formato24h;           // 9.5
    e.foco = g_foco;
    return e;
}

// Luminância relativa (WCAG), em milésimos, de uma cor RGB565.
int luminancia(uint16_t c) {
    auto canal = [](int v) {  // 0..255 → linear, em milésimos
        const float s = v / 255.0f;
        return (int)(1000 * (s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f)));
    };
    const int r = canal(((c >> 11) & 0x1F) * 255 / 31), g = canal(((c >> 5) & 0x3F) * 255 / 63), b = canal((c & 0x1F) * 255 / 31);
    return (2126 * r + 7152 * g + 722 * b) / 10000;
}

// Contraste WCAG entre duas cores, x100 (100 = nenhum, 2100 = preto com branco).
int contraste(uint16_t a, uint16_t b) {
    int la = luminancia(a), lb = luminancia(b);
    if (la < lb) { const int t = la; la = lb; lb = t; }
    return (la + 50) * 100 / (lb + 50);
}

// Escreve o texto terminando em xFim, no topo da barra. Devolve onde ele começa.
int textoDireita(LGFX_Sprite& s, texto::Fonte f, const char* str, int xFim, uint16_t corT) {
    s.setFont(texto::fonte(f));
    const int w = s.textWidth(str);
    s.setTextColor(corT);
    s.drawString(str, xFim - w, 0);
    return xFim - w;
}

// O ícone quase todo da cor da barra (o do Aurium Remote na cor padrão): sumiria nela.
bool iconeSome(const uint8_t* d, uint16_t fundo, uint32_t minimo) {
    uint32_t soma = 0, peso = 0;
    const uint8_t* p = d + 4;
    for (int i = 0; i < d[0] * d[1]; i++, p += 3) {
        if (p[2] < 64) continue;
        soma += contraste((uint16_t)(p[0] << 8 | p[1]), fundo) * p[2];
        peso += p[2];
    }
    return peso && soma / peso < minimo;
}

// Ícone pequeno de um app aberto: o de img/Icon/ ou, sem ele, um quadrado na cor do app (com um
// contorno, se ela sumir na barra).
void iconeAberto(LGFX_Sprite& s, const char* id, int x, int meio, uint16_t corT) {
    if (const uint8_t* d = icones_apps::pequeno(id)) {
        const int ix = x + (12 - icone_alfa::largura(d)) / 2, iy = meio - 5 + (10 - icone_alfa::altura(d)) / 2;
        // Os de uma cor só (Remote e Configurações) não perdem nada como silhueta: trocam antes.
        const bool umaCor = !strcmp(id, "remote") || !strcmp(id, "configuracoes");
        if (iconeSome(d, (uint16_t)s.readPixel(x + 5, meio), umaCor ? 200 : 130)) icone_alfa::silhueta(s, d, ix, iy, corT);
        else icone_alfa::sobre(s, d, ix, iy);
        return;
    }
    const int i = apps::procurar(id);
    const uint16_t c = i >= 0 ? apps::app(i).cor : 0x8410;
    const bool some = contraste(c, (uint16_t)s.readPixel(x + 5, meio)) < 150;
    s.fillRoundRect(x + 1, meio - 5, 9, 9, 2, c);
    if (some) s.drawRoundRect(x + 1, meio - 5, 9, 9, 2, corT);
}

void desenharBateria(LGFX_Sprite& s, int x, int y, int carga, bool porcentagem, uint16_t corT) {
    const int pct = carga < 0 ? 0 : carga > 100 ? 100 : carga;
    s.fillRect(x - 2, y + 3, 2, 4, corT);
    s.fillRect(x, y, BAT_W, BAT_H, cor::BRANCO);
    s.drawRect(x, y, BAT_W, BAT_H, corT);
    const int w = ((BAT_W - 2) * pct + 50) / 100;
    s.fillRect(x + 1, y + 1, w < 1 ? 1 : w, BAT_H - 2, corBateria(pct));
    if (!porcentagem) return;  // 9.3
    char t[6];
    if (carga < 0) strcpy(t, "--%");
    else snprintf(t, sizeof(t), "%d%%", pct);
    s.setFont(texto::fonte(texto::Fonte::M8));
    s.setTextColor(cor::PRETO);
    s.drawString(t, x + (BAT_W - s.textWidth(t)) / 2, y + (BAT_H - s.fontHeight()) / 2);
}

void desenharEstado(const Estado& e) {
    const int B = estilo::altInfo(e.nivel), meio = B / 2;
    LGFX_Sprite s(&hal::tela());
    s.setColorDepth(16);
    if (!s.createSprite(240, B)) {
        Serial.println("[barra] sem RAM para o buffer");
        return;
    }
    uint16_t corT;
    if (e.mesa) {
        fundo::ler(g_mesa, 0, 0, 240, B, (uint16_t*)s.getBuffer());
        corT = g_mesa.barraClara ? 0x3186 : cor::BRANCO;
    } else {
        s.fillScreen(e.corBarra);
        corT = corDoTexto(e.corBarra);
    }
    s.setTextDatum(top_left);
    g_nCaixas = 0;
    auto contorno = [&](Item it, int x, int w, int indice = 0) {
        if (g_nCaixas < MAX_ITENS + 2) {
            Caixa& c = g_caixas[g_nCaixas++];
            c.foco.item = it;
            c.foco.indice = indice;
            c.x = x;
            c.w = w;
        }
        if (it == Item::App && e.foco.indice != indice) return;
        if (e.foco.item == it) s.drawRoundRect(x, 1, w, B - 2, 2, corT);
    };

    icone_alfa::mascaraSobre(s, ba_launcher, 8, 8, 4, meio - 3, corT);
    contorno(Item::Launcher, 1, 14);
    int x = APPS_X;
    for (int i = 0; i < g_nAbertos; i++, x += APPS_PASSO) {
        iconeAberto(s, g_abertos[i], x, meio, corT);
        if (g_naTela[0] && !strcmp(g_abertos[i], g_naTela)) s.fillRect(x + 1, B - 2, 10, 1, VERDE_FRENTE);
        contorno(Item::App, x - 1, 14, i);
    }

    // Da direita para a esquerda: Fechar, Minimizar, hora, bateria, atualização, notificação.
    if (e.janela) {
        s.fillRect(213, meio + 3, 8, 2, corT);
        for (int i = 0; i < 8; i++) {  // X de 8 px com traço de 2
            const int a = i < 7 ? i + 1 : 7, b = i < 7 ? 6 - i : 0;
            const int y = meio - 3 + i;
            s.drawPixel(228 + i, y, corT); s.drawPixel(228 + a, y, corT);
            s.drawPixel(235 - i, y, corT); s.drawPixel(228 + b, y, corT);
        }
        contorno(Item::Minimizar, 211, 12);
        contorno(Item::Fechar, 226, 12);
    }
    char hora[8];
    int hh = e.hora;
    if (!e.h24) hh = hh % 12 == 0 ? 12 : hh % 12;  // 12 h: de 1 a 12
    snprintf(hora, sizeof(hora), e.h24 ? "%02d:%02d" : "%d:%02d", hh, e.minuto);
    const int fim = e.janela ? HORA_FIM_JANELA : HORA_FIM;
    x = textoDireita(s, estilo::info(e.nivel), hora, fim, corT);
    contorno(Item::Hora, x - 3, fim - x + 6);
    x -= 4;
    if (e.mesa) {
        x -= BAT_W;
        desenharBateria(s, x, meio - 4, e.bateria, e.porcentagem, corT);
        x -= 6;
    }
    if (e.atualizacao) {
        x -= 11;
        icone_alfa::mascaraSobre(s, ic_download, 11, 11, x, meio - 5, corT);
        contorno(Item::Atualizacao, x - 1, 13);
        x -= 4;
    }
    if (e.notif) {
        x -= 5;
        s.fillCircle(x + 2, meio, 2, VERDE_NOTIF);
        contorno(Item::Notificacao, x - 2, 9);
        x -= 4;
    }
    if (e.caps) x = textoDireita(s, texto::Fonte::R12, "Aa", x, corT) - 4;
    if (e.fn) x = textoDireita(s, texto::Fonte::R12, "Fn", x, corT) - 4;

    s.pushSprite(0, 0);
    s.deleteSprite();
    alvo::barra(B);
    g_desenhado = e;
}

}  // namespace

uint16_t corDoTexto(uint16_t c) { return contraste(cor::BRANCO, c) >= 280 ? cor::BRANCO : cor::PRETO; }

void desenhar() {
    lerAbertos();
    desenharEstado(lerEstado());
}

void atualizar() {
    Estado e = lerEstado();
    if (e != g_desenhado) desenharEstado(e);
}

void definirFoco(Foco f) {
    g_foco = f;
    atualizar();
}

void definirJanela(bool sim, bool textoDaConta) {
    g_janela = sim;
    g_textoDaConta = sim && textoDaConta;
    atualizar();
}

void definirMesa(const Fundo* f) {
    g_temMesa = f != nullptr;
    if (f) g_mesa = *f;
}

void bateriaEm(int x, int y, uint16_t cor, uint16_t fundo) {
    LGFX_Sprite s(&hal::tela());
    s.setColorDepth(16);
    if (!s.createSprite(BAT_W + 2, BAT_H)) return;
    s.fillScreen(fundo);
    s.setTextDatum(top_left);
    desenharBateria(s, 2, 0, lerEstado().bateria, config::conta().porcentagem, cor);
    s.pushSprite(x - 2, y);
    s.deleteSprite();
}

int altura() { return estilo::altInfo(nivelBarra()); }

Foco foco() { return g_foco; }
bool emJanela() { return g_janela; }
const char* appNaTela() { return g_naTela; }

void definirAppNaTela(const char* id) {
    // O registro de uso: o app que abriu e como ele saiu (minimizado fica nos abertos).
    if (id && strcmp(id, g_naTela)) {
        const int i = apps::procurar(id);
        registro::lugar(i >= 0 ? apps::nome(i) : id);
        registro::evento("Abriu %s", i >= 0 ? apps::nome(i) : id);
    } else if (!id && g_naTela[0]) {
        const int i = apps::procurar(g_naTela);
        bool minimizado = false;
        tarefas::Tarefa t[MAX_ABERTOS];
        const int n = tarefas::listar(config::idConta(), t, MAX_ABERTOS);
        for (int k = 0; k < n; k++) minimizado |= !strcmp(t[k].id, g_naTela);
        registro::evento("%s %s", minimizado ? "Minimizou" : "Fechou", i >= 0 ? apps::nome(i) : g_naTela);
        registro::lugar("Área de trabalho");
    }
    strlcpy(g_naTela, id ? id : "", sizeof(g_naTela));
    bateria::definirApp(id);
}

Foco itemEm(int x) {
    for (int i = 0; i < g_nCaixas; i++)
        if (x >= g_caixas[i].x - 1 && x <= g_caixas[i].x + g_caixas[i].w) return g_caixas[i].foco;
    return {};
}

int quantidadeAbertos() { return g_nAbertos; }
const char* aberto(int i) { return i >= 0 && i < g_nAbertos ? g_abertos[i] : ""; }

void definirNotificacao(bool sim) { g_notif = sim; }
void definirAtualizacao(bool sim) { g_atualizacao = sim; }

int itens(Foco* out) {
    int n = 0;
    auto por = [&](Item it, int indice = 0) { out[n].item = it; out[n++].indice = indice; };
    por(Item::Launcher);
    for (int i = 0; i < g_nAbertos; i++) por(Item::App, i);
    if (g_notif) por(Item::Notificacao);
    if (g_atualizacao) por(Item::Atualizacao);
    por(Item::Hora);
    return n;
}
static_assert(MAX_ITENS >= MAX_ABERTOS + 4, "todos os itens cabem");

}  // namespace barra

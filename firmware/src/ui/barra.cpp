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
#include "../core/wifi.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "cores.h"
#include "icone_alfa.h"
#include "icones_apps.h"
#include "texto.h"

namespace barra {

namespace {

constexpr int ALTURA = 15, ESPACO = 4;
constexpr int LAUNCHER_X = 3, ICONE_Y = 2;
constexpr int APPS_X = 20, APPS_ESPACO = 6, MAX_ABERTOS = 6;
constexpr int BAT_W = 24, BAT_H = 11, BAT_Y = 2;  // corpo; o pino fica à direita (2x5)
constexpr int HORA_FIM = 236, HORA_FIM_JANELA = 204;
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
bool g_notif = false, g_atualizacao = false, g_janela = false;
Foco g_foco;

struct Estado {
    int hora = -1, minuto = -1, bateria = -2;
    bool fn = false, caps = false, wifi = false, notif = false, atualizacao = false, janela = false;
    uint16_t corBarra = 0;
    bool porcentagem = true, h24 = true;
    Foco foco;
    bool operator!=(const Estado& o) const {
        return hora != o.hora || minuto != o.minuto || bateria != o.bateria || fn != o.fn || caps != o.caps ||
               wifi != o.wifi || notif != o.notif || janela != o.janela || atualizacao != o.atualizacao || corBarra != o.corBarra ||
               porcentagem != o.porcentagem || h24 != o.h24 || foco.item != o.foco.item ||
               foco.indice != o.foco.indice;
    }
};

Estado g_desenhado;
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
    e.wifi = wifi::estado() == wifi::Estado::Conectado;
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

// Texto e ícones da barra: o branco ou o preto, o que contrastar mais com a cor da barra.
uint16_t corDaFrente(uint16_t fundo) {
    return contraste(cor::BRANCO, fundo) >= contraste(cor::PRETO, fundo) ? cor::BRANCO : cor::PRETO;
}

// Escreve o texto terminando em xFim, centrado na altura. Devolve onde ele começa.
int textoDireita(LGFX_Sprite& s, texto::Fonte f, const char* str, int xFim, uint16_t corT) {
    s.setFont(texto::fonte(f));
    int w = s.textWidth(str);
    int y = (ALTURA - s.fontHeight()) / 2;
    s.setTextColor(corT);
    s.drawString(str, xFim - w, y);
    return xFim - w;
}

void contorno(LGFX_Sprite& s, int x, int y, int w, int h, uint16_t cor) {
    s.drawRect(x - 2, y - 2, w + 4, h + 4 > ALTURA ? ALTURA : h + 4, cor);
}

// Ícone pequeno de um app aberto: o de img/Icon/ ou, sem ele, um quadrado na cor do app.
int iconeAberto(LGFX_Sprite& s, const char* id, int x, uint16_t corBarra, int& w, int& h) {
    const uint8_t* d = icones_apps::pequeno(id);
    if (d) {
        w = icone_alfa::largura(d);
        h = icone_alfa::altura(d);
        const int y = ICONE_Y + (10 - h) / 2;
        icone_alfa::desenhar(s, d, x, y, corBarra);
        return y;
    }
    const int i = apps::procurar(id);
    w = h = 9;
    s.fillRoundRect(x, ICONE_Y, 9, 9, 2, i >= 0 ? apps::app(i).cor : 0x8410);
    return ICONE_Y;
}

void desenharEstado(const Estado& e) {
    LGFX_Sprite s(&hal::tela());
    s.setColorDepth(16);
    if (!s.createSprite(240, ALTURA)) {
        Serial.println("[barra] sem RAM para o buffer");
        return;
    }
    const uint16_t fundo = e.corBarra;
    const uint16_t corT = corDaFrente(fundo);
    s.fillScreen(fundo);
    s.setTextDatum(top_left);

    // Launcher.
    icone_alfa::desenhar(s, ic_launcher, LAUNCHER_X, ICONE_Y, fundo);
    if (e.foco.item == Item::Launcher) contorno(s, LAUNCHER_X, ICONE_Y, 11, 11, corT);

    // Apps abertos; o que está na tela tem a bolinha de 2 px embaixo.
    int x = APPS_X;
    for (int i = 0; i < g_nAbertos; i++) {
        int w, h;
        const int y = iconeAberto(s, g_abertos[i], x, fundo, w, h);
        if (g_naTela[0] && !strcmp(g_abertos[i], g_naTela)) s.fillRect(x + w / 2 - 1, 12, 2, 2, corT);
        if (e.foco.item == Item::App && e.foco.indice == i) contorno(s, x, y, w, h, corT);
        x += w + APPS_ESPACO;
    }

    // Da direita para a esquerda: hora, bateria, caixa de status, Aa e Fn.
    char hora[8];
    int hh = e.hora;
    if (!e.h24) hh = hh % 12 == 0 ? 12 : hh % 12;  // 12 h: de 1 a 12
    snprintf(hora, sizeof(hora), e.h24 ? "%02d:%02d" : "%d:%02d", hh, e.minuto);
    if (e.janela) {
        // Minimizar (o traço fica em y 7 e 8) e Fechar (X de ~10 px), como no protótipo.
        icone_alfa::mascara(s, jan_minimizar, 20, 20, 206, -9, corT, fundo);
        icone_alfa::mascara(s, jan_fechar, 20, 20, 221, -2, corT, fundo);
        if (e.foco.item == Item::Minimizar) contorno(s, 211, 3, 10, 9, corT);
        if (e.foco.item == Item::Fechar) contorno(s, 226, 3, 10, 10, corT);
    }
    x = textoDireita(s, texto::Fonte::M12, hora, e.janela ? HORA_FIM_JANELA : HORA_FIM, corT) - ESPACO;

    // Bateria: corpo com contorno na cor da carga, a carga proporcional e a porcentagem
    // dentro (9.3: desligada, só o desenho).
    const int pct = e.bateria < 0 ? 0 : (e.bateria > 100 ? 100 : e.bateria);
    const uint16_t cb = corBateria(pct);
    const int bx = x - 2 - BAT_W;
    // Contorno e pino na cor da carga; se ela some na cor da barra (ex.: verde numa barra
    // verde), ficam na cor do texto da barra.
    const uint16_t cc = contraste(cb, fundo) < 200 ? corT : cb;
    s.fillRect(bx + BAT_W, BAT_Y + 3, 2, 5, cc);  // pino
    s.drawRect(bx, BAT_Y, BAT_W, BAT_H, cc);
    s.fillRect(bx + 1, BAT_Y + 1, BAT_W - 2, BAT_H - 2, cor::BRANCO);
    const int carga = ((BAT_W - 4) * pct + 50) / 100;
    if (carga > 0) s.fillRect(bx + 2, BAT_Y + 2, carga, BAT_H - 4, cb);
    if (e.porcentagem) {
        char t[6];
        if (e.bateria < 0) snprintf(t, sizeof(t), "--%%");
        else snprintf(t, sizeof(t), "%d%%", pct);
        s.setFont(texto::fonte(texto::Fonte::M8));
        s.setTextColor(cor::PRETO);
        const int tw = s.textWidth(t);
        s.drawString(t, bx + (BAT_W - tw) / 2, BAT_Y + (BAT_H - s.fontHeight()) / 2);
    }
    x = bx - ESPACO - 1;

    // Caixa de status (da direita para a esquerda: Wi-Fi, volume, download, bolinha verde).
    if (e.wifi) {
        x -= 11;
        icone_alfa::mascara(s, ic_wifi, 11, 11, x, ICONE_Y, corT, fundo);
        if (e.foco.item == Item::Wifi) contorno(s, x, ICONE_Y, 11, 11, corT);
        x -= ESPACO;
    }
    x -= 11;  // o volume aparece sempre (2026-12-22)
    icone_alfa::mascara(s, ic_volume, 11, 11, x, ICONE_Y, corT, fundo);
    if (e.foco.item == Item::Volume) contorno(s, x, ICONE_Y, 11, 11, corT);
    x -= ESPACO;
    if (e.atualizacao) {
        x -= 11;
        icone_alfa::mascara(s, ic_download, 11, 11, x, ICONE_Y, corT, fundo);
        if (e.foco.item == Item::Atualizacao) contorno(s, x, ICONE_Y, 11, 11, corT);
        x -= ESPACO;
    }
    if (e.notif) {
        x -= 5;
        s.fillCircle(x + 2, 7, 2, VERDE_NOTIF);
        if (e.foco.item == Item::Notificacao) contorno(s, x, 5, 5, 5, corT);
        x -= ESPACO;
    }

    if (e.caps) x = textoDireita(s, texto::Fonte::R12, "Aa", x, corT) - ESPACO;
    if (e.fn) x = textoDireita(s, texto::Fonte::R12, "Fn", x, corT) - ESPACO;

    s.pushSprite(0, 0);
    s.deleteSprite();
    g_desenhado = e;
}

}  // namespace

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

void definirJanela(bool sim) {
    g_janela = sim;
    atualizar();
}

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

int quantidadeAbertos() { return g_nAbertos; }
const char* aberto(int i) { return i >= 0 && i < g_nAbertos ? g_abertos[i] : ""; }

void definirNotificacao(bool sim) { g_notif = sim; }
void definirAtualizacao(bool sim) { g_atualizacao = sim; }

int itensStatus(Item* out, int max) {
    int n = 0;
    if (g_notif && n < max) out[n++] = Item::Notificacao;
    if (g_atualizacao && n < max) out[n++] = Item::Atualizacao;
    if (n < max) out[n++] = Item::Volume;
    if (wifi::estado() == wifi::Estado::Conectado && n < max) out[n++] = Item::Wifi;
    return n;
}

}  // namespace barra

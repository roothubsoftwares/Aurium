#include "barra.h"

#include <Arduino.h>
#include <M5GFX.h>
#include "../core/config.h"
#include "../core/relogio.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "cores.h"
#include "texto.h"

namespace barra {

namespace {

constexpr int ALTURA = 15, MARGEM = 5, ESPACO = 4;


struct Estado {
    int hora = -1, minuto = -1, bateria = -2;
    bool fn = false, caps = false;
    uint16_t corBarra = 0;
    bool porcentagem = true, h24 = true;
    bool operator!=(const Estado& o) const {
        return hora != o.hora || minuto != o.minuto || bateria != o.bateria || fn != o.fn || caps != o.caps ||
               corBarra != o.corBarra || porcentagem != o.porcentagem || h24 != o.h24;
    }
};

Estado g_desenhado;
uint32_t g_ultimaLeitura = 0;
int g_bateria = -1;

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
    e.corBarra = config::conta().corBarra;           // 9.3
    e.porcentagem = config::conta().porcentagem;
    e.h24 = config::aparelho().formato24h;           // 9.5
    return e;
}

bool corEscura(uint16_t c) {
    int r = (c >> 11) << 3, g = ((c >> 5) & 0x3F) << 2, b = (c & 0x1F) << 3;
    return (r * 299 + g * 587 + b * 114) / 1000 < 128;
}

// Escreve o texto terminando em xFim, centrado na altura. Devolve onde ele começa.
int textoDireita(LGFX_Sprite& s, const char* str, int xFim, uint16_t corT) {
    s.setFont(texto::fonte(texto::Fonte::R12));
    int w = s.textWidth(str);
    int y = (ALTURA - s.fontHeight()) / 2;
    s.setTextColor(corT);
    s.drawString(str, xFim - w, y);
    return xFim - w;
}

void desenharEstado(const Estado& e) {
    LGFX_Sprite s(&hal::tela());
    s.setColorDepth(16);
    if (!s.createSprite(240, ALTURA)) {
        Serial.println("[barra] sem RAM para o buffer");
        return;
    }
    const uint16_t corT = corEscura(e.corBarra) ? cor::BRANCO : cor::PRETO;
    s.fillScreen(e.corBarra);
    s.setTextDatum(top_left);

    // ☰ à esquerda: três traços de 10x2, centrados na altura.
    for (int i = 0; i < 3; i++) s.fillRect(MARGEM, 3 + i * 4, 10, 2, corT);

    // Da direita para a esquerda: porcentagem, bateria, hora, indicadores.
    int x = 240 - MARGEM;
    int pct = e.bateria < 0 ? 0 : (e.bateria > 100 ? 100 : e.bateria);
    if (e.porcentagem) {
        char t[8];
        if (e.bateria < 0) snprintf(t, sizeof(t), "--%%");
        else snprintf(t, sizeof(t), "%d%%", pct);
        x = textoDireita(s, t, x, corT) - ESPACO;
    }
    int bx = x - 20;
    s.fillRect(bx, 3, 20, 8, cor::BATERIA_CORPO);
    int carga = (18 * pct + 50) / 100;
    if (carga > 0) s.fillRect(bx + 1, 4, carga, 6, cor::BATERIA_CARGA);
    x = bx - ESPACO;

    char hora[8];
    int h = e.hora;
    if (!e.h24) h = h % 12 == 0 ? 12 : h % 12;  // 12 h: de 1 a 12
    snprintf(hora, sizeof(hora), e.h24 ? "%02d:%02d" : "%d:%02d", h, e.minuto);
    x = textoDireita(s, hora, x, corT) - ESPACO;

    if (e.caps) x = textoDireita(s, "Aa", x, corT) - ESPACO;
    if (e.fn) x = textoDireita(s, "Fn", x, corT) - ESPACO;

    s.pushSprite(0, 0);
    s.deleteSprite();
    g_desenhado = e;
}

}  // namespace

void desenhar() { desenharEstado(lerEstado()); }

void atualizar() {
    Estado e = lerEstado();
    if (e != g_desenhado) desenharEstado(e);
}

}  // namespace barra

#include "gaveta.h"

#include <Arduino.h>
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "ponteiro.h"

namespace gaveta {

namespace {

constexpr uint32_t DURACAO = 500;

uint16_t* ler(const Gaveta& g) {
    uint16_t* b = (uint16_t*)malloc((size_t)g.w * g.h * 2);
    if (!b) return nullptr;
    for (int l = 0; l < g.h; l += 8)
        hal::tela().readRect(g.x, g.y + l, g.w, g.h - l < 8 ? g.h - l : 8, b + l * g.w);  // swap565
    return b;
}

// Marcado pelo relógio: abrindo, começa depressa e pousa devagar; fechando, o contrário.
void deslizar(const Gaveta& g, const uint16_t* painel, bool abrindo) {
    auto& t = hal::tela();
    const int total = g.w;
    int antes = abrindo ? 0 : total, quadros = 0;
    const uint32_t t0 = millis();
    for (bool fim = false; !fim;) {
        const uint32_t dt = millis() - t0;
        fim = dt >= DURACAO;
        const float k = fim ? 1.0f : (float)dt / DURACAO;
        const float r = 1.0f - k;
        const int v = abrindo ? (int)(total * (1.0f - r * r * r) + 0.5f) : (int)(total * (1.0f - k * k * k) + 0.5f);
        // As teclas apertadas no meio ficam na fila.
        hal::atualizar();
        teclado::atualizar();
        if (v == antes) { delay(2); continue; }
        t.startWrite();
        if (v < antes) {  // o pedaço que o painel deixou
            if (g.daEsquerda) t.setClipRect(g.x + v, g.y, antes - v, g.h);
            else t.setClipRect(g.x + g.w - antes, g.y, antes - v, g.h);
            t.pushImage(g.x, g.y, g.w, g.h, (const lgfx::swap565_t*)g.embaixo);
        }
        if (v > 0) {
            t.setClipRect(g.x, g.y, g.w, g.h);
            t.pushImage(g.daEsquerda ? g.x - g.w + v : g.x + g.w - v, g.y, g.w, g.h,
                        (const lgfx::swap565_t*)painel);
        }
        t.endWrite();
        antes = v;
        quadros++;
    }
    t.clearClipRect();
    Serial.printf("[gaveta] %s: %d quadros em %u ms\n", abrindo ? "abriu" : "fechou", quadros, (unsigned)(millis() - t0));
}

}  // namespace

void Gaveta::abrir(const std::function<void(int x)>& desenhar) {
    soltar();
    embaixo = ler(*this);
    LGFX_Sprite s(&hal::tela());
    s.setColorDepth(16);
    if (!embaixo || !s.createSprite(w, y + h)) {
        soltar();
        desenhar(x);
        return;
    }
    hal::desviar(&s);
    alvo::deslocar(x);
    desenhar(0);
    alvo::deslocar(0);
    hal::desviar(nullptr);
    const alvo::Parado parado;  // o painel entra na tela com os alvos dele
    deslizar(*this, (const uint16_t*)s.getBuffer() + y * w, true);
}

void Gaveta::fechar() {
    if (!embaixo) return;
    if (uint16_t* painel = ler(*this)) {
        deslizar(*this, painel, false);
        free(painel);
    }
    soltar();
}

void Gaveta::soltar() {
    free(embaixo);
    embaixo = nullptr;
}

}  // namespace gaveta

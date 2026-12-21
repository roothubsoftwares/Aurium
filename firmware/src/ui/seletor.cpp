#include "seletor.h"

#include <math.h>
#include "../core/config.h"
#include "../hal/hal.h"

namespace seletor {

namespace {

// Topo das maiúsculas e altura delas em cada fonte (Roboto: ascent − altura do "H").
void capitais(texto::Fonte f, int& topo, int& alt) {
    switch (f) {
        case texto::Fonte::R12: topo = 3; alt = 9; break;
        case texto::Fonte::R14: topo = 3; alt = 10; break;
        case texto::Fonte::R18: topo = 4; alt = 13; break;
        case texto::Fonte::R22: topo = 5; alt = 16; break;
        case texto::Fonte::M12: topo = 3; alt = 9; break;
        default: topo = 4; alt = 13; break;
    }
}
}  // namespace

// A cor de destaque é a da conta (Personalizar → Cores). A barra superior usa a cor como foi
// escolhida; aqui, uma cor clara demais (o branco da paleta) sumiria no fundo branco das
// telas, então o seletor, as caixas, as chaves e os botões ficam em #808080 (2026-12-21).
uint16_t cor() {
    const uint16_t c = config::conta().corBarra;
    auto lin = [](float v) { return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); };
    const float L = 0.2126f * lin(((c >> 11) & 0x1F) / 31.0f) + 0.7152f * lin(((c >> 5) & 0x3F) / 63.0f) +
                    0.0722f * lin((c & 0x1F) / 31.0f);
    const float contrasteComBranco = 1.05f / (L + 0.05f);
    return contrasteComBranco < 1.5f ? 0x8410 : c;  // #808080
}
void definirCor(uint16_t c) { config::conta().corBarra = c; }

void desenharEm(int xObjeto, int cy, bool ativo, uint16_t corFundo);

void desenhar(int xTexto, int yTexto, texto::Fonte f, bool ativo, uint16_t corFundo) {
    int topo, alt;
    capitais(f, topo, alt);
    desenharEm(xTexto, yTexto + topo + (alt - ALTURA + 1) / 2 + ALTURA / 2, ativo, corFundo);
}

void desenharEm(int xObjeto, int cy, bool ativo, uint16_t corFundo) {
    const int x = xObjeto - RECUO;
    const int y = cy - ALTURA / 2;
    auto& t = hal::tela();
    // Linhas de 1, 3, 5, 5, 3 e 1 px: o triângulo fica simétrico em 6 px de altura.
    static const uint8_t larg[ALTURA] = {1, 3, 5, 5, 3, 1};
    t.startWrite();
    for (int i = 0; i < ALTURA; i++) {
        t.drawFastHLine(x, y + i, LARGURA, corFundo);
        if (ativo) t.drawFastHLine(x, y + i, larg[i], cor());
    }
    t.endWrite();
}

void triangulo(int xObjeto, int cy) {
    const int x = xObjeto - RECUO;
    const int y = cy - ALTURA / 2;
    static const uint8_t larg[ALTURA] = {1, 3, 5, 5, 3, 1};
    auto& t = hal::tela();
    t.startWrite();
    for (int i = 0; i < ALTURA; i++) t.drawFastHLine(x, y + i, larg[i], cor());
    t.endWrite();
}

}  // namespace seletor

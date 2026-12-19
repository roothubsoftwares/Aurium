#include "seletor.h"

#include "../hal/hal.h"

namespace seletor {

namespace {
uint16_t g_cor = 0x0476;  // #008EB5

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

uint16_t cor() { return g_cor; }
void definirCor(uint16_t c) { g_cor = c; }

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
        if (ativo) t.drawFastHLine(x, y + i, larg[i], g_cor);
    }
    t.endWrite();
}

void triangulo(int xObjeto, int cy) {
    const int x = xObjeto - RECUO;
    const int y = cy - ALTURA / 2;
    static const uint8_t larg[ALTURA] = {1, 3, 5, 5, 3, 1};
    auto& t = hal::tela();
    t.startWrite();
    for (int i = 0; i < ALTURA; i++) t.drawFastHLine(x, y + i, larg[i], g_cor);
    t.endWrite();
}

}  // namespace seletor

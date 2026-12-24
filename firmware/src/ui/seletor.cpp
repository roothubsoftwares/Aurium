#include "seletor.h"

#include <math.h>
#include "../core/config.h"
#include "../hal/hal.h"
#include "ponteiro.h"
#include "cores.h"
#include "estilo.h"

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
        case texto::Fonte::M14: topo = 3; alt = 10; break;
        case texto::Fonte::R16: case texto::Fonte::M16: topo = 4; alt = 11; break;
        default: topo = 4; alt = 13; break;
    }
}
}  // namespace

// A cor de destaque é a da conta (Personalizar → Cores). A barra superior usa a cor como foi
// escolhida; aqui ela é ajustada ao fundo do modo da conta (2026-12-22), com a mesma matiz: no
// claro, uma cor clara demais escurece até contrastar 3:1 com o fundo; no escuro, uma cor
// escura clareia até 4,5:1.
namespace {
float luminancia(float r, float g, float b) {
    auto lin = [](float v) { return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); };
    return 0.2126f * lin(r) + 0.7152f * lin(g) + 0.0722f * lin(b);
}
float luminancia(uint16_t c) { return luminancia((c >> 11) / 31.0f, (c >> 5 & 63) / 63.0f, (c & 31) / 31.0f); }

uint16_t legivel(uint16_t c, bool escuro) {
    const float Lf = luminancia(cor::tema(escuro).fundo);
    const float v[3] = {(c >> 11) / 31.0f, (c >> 5 & 63) / 63.0f, (c & 31) / 31.0f};
    const float mx = fmaxf(v[0], fmaxf(v[1], v[2])), mn = fminf(v[0], fminf(v[1], v[2]));
    const float l0 = (mx + mn) / 2, meia = 1 - fabsf(2 * l0 - 1);
    float o[3] = {v[0], v[1], v[2]};
    auto falta = [&] {
        const float L = luminancia(o[0], o[1], o[2]) + 0.05f;
        return escuro ? L / (Lf + 0.05f) < 4.5f : (Lf + 0.05f) / L < 3.0f;
    };
    for (float l = l0; falta() && l > 0 && l < 1;) {
        l += escuro ? 0.01f : -0.01f;
        const float k = meia > 0.02f ? (1 - fabsf(2 * l - 1)) / meia * (1 - fabsf(l - l0) * 0.9f) : 0;
        for (int i = 0; i < 3; i++) o[i] = fminf(1, fmaxf(0, l + (v[i] - l0) * k));
    }
    return (uint16_t)((int)(o[0] * 31 + 0.5f) << 11 | (int)(o[1] * 63 + 0.5f) << 5 | (int)(o[2] * 31 + 0.5f));
}
}  // namespace

uint16_t cor() {
    // Muitas telas chamam isto dentro de laços: a conta só é refeita quando algo muda.
    static uint32_t chave = 0xFFFFFFFF;
    static uint16_t pronta = 0;
    const config::Conta& c = config::conta();
    const uint32_t k = (uint32_t)c.temaEscuro << 16 | c.corBarra;
    if (k != chave) { pronta = legivel(c.corBarra, c.temaEscuro); chave = k; }
    return pronta;
}
uint16_t corNoModo(uint16_t c, bool escuro) { return legivel(c, escuro); }
void definirCor(uint16_t c) { config::conta().corBarra = c; }

void desenharEm(int xObjeto, int cy, bool ativo, uint16_t corFundo);

void desenhar(int xTexto, int yTexto, texto::Fonte f, bool ativo, uint16_t corFundo) {
    int topo, alt;
    capitais(f, topo, alt);
    desenharEm(xTexto, yTexto + topo + (alt - ALTURA + 1) / 2 + ALTURA / 2, ativo, corFundo);
}

static void pintar(int x, int y, uint16_t c) {
    static const uint8_t LARG[ALTURA] = {1, 2, 3, 4, 4, 3, 2, 1};
    for (int i = 0; i < ALTURA; i++) hal::tela().drawFastHLine(x, y + i, LARG[i], c);
}

void desenharEm(int xObjeto, int cy, bool ativo, uint16_t corFundo) {
    const int x = xObjeto - RECUO, y = cy - ALTURA / 2;
    auto& t = hal::tela();
    t.startWrite();
    t.fillRect(x, y, LARGURA, ALTURA, corFundo);
    if (ativo) pintar(x, y, estilo::corSeta(corFundo));
    t.endWrite();
    if (ativo) alvo::foco(xObjeto, cy);
    else alvo::semFoco(xObjeto, cy);
}

void triangulo(int xObjeto, int cy, uint16_t c) {
    hal::tela().startWrite();
    pintar(xObjeto - RECUO, cy - ALTURA / 2, c);
    hal::tela().endWrite();
    alvo::foco(xObjeto, cy);
}

}  // namespace seletor

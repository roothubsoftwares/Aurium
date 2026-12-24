#pragma once
// A linha das listas do sistema (2026-12-22): a mesma no Lançador, no painel de energia, nas
// Configurações e no menu das pastas. A seta, o ícone de 12 px 14 px depois do começo do painel
// (ou da tela) e o texto 16 px depois do ícone, em Roboto 12; só o item em foco fica em negrito.
// 16 px entre as linhas (22 nos menus curtos).

#include "atalho.h"
#include "fundo.h"
#include "icone_alfa.h"
#include "ponteiro.h"
#include "seletor.h"
#include "texto.h"

namespace linha {

constexpr int ICONE = 12;                 // lado do ícone (máscara)
constexpr int ICONE_X = 14, TEXTO_X = 30; // a partir do começo do painel; sem ícone, o texto fica em ICONE_X
constexpr int PASSO = 16;
constexpr int PASSO_MENU = 22;             // nos menus curtos (Lançador e energia): mais respiro
constexpr int CENTRO = 7;                 // o meio da linha, a partir do topo do texto

inline texto::Fonte fonte(bool foco) { return foco ? texto::Fonte::M12 : texto::Fonte::R12; }

// 'y' é o topo do texto. O texto já vem cortado, e a linha já vem limpa. icone pode ser nullptr.
// 'letra': a posição da letra de atalho no 'nome' inteiro (ui/atalho.h), ou -1.
inline texto::Caixa desenhar(const uint8_t* icone, const char* rotulo, int x0, int y, bool foco, uint16_t cor,
                             uint16_t fundo, int letra = -1, const char* nome = nullptr) {
    if (icone) icone_alfa::mascara(icone, ICONE, ICONE, x0 + ICONE_X, y + 1, cor, fundo);
    const auto c = texto::desenhar(Fundo::cor(fundo), fonte(foco), rotulo, x0 + (icone ? TEXTO_X : ICONE_X), y, cor);
    atalho::sublinhar(fonte(foco), nome ? nome : rotulo, rotulo, letra, c.x, y, cor);
    // Clicável de ponta a ponta. O clique segue a seta: num título, que não a recebe, não faz nada.
    alvo::item(x0, y - 1, 240 - x0, PASSO, c.x + 2, y + CENTRO);
    if (foco) seletor::desenhar(x0 + ICONE_X, y, texto::Fonte::R12, true, fundo);
    return c;
}

}  // namespace linha

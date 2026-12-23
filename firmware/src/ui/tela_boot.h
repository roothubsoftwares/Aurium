#pragma once
// Tela de carregamento (CLAUDE.md, seção 5, "Tela de carregamento (boot)").
// Desenhada direto na GRAM com primitivas: não usa SD nem framebuffer.

#include <stdint.h>

namespace tela_boot {

// Desenha fundo, logo "a" e os 3 pontos. Marca o início dos 3 s mínimos.
void mostrar();

// Anda a animação dos pontos (~300 ms por passo). Chamar no loop enquanto carrega.
void animar();

// O modo claro ou escuro da conta aberta: a próxima tela de carregamento já sai nele.
void lembrarModo(bool escuro);

// Mantém a tela até completar o tempo mínimo de 3 s desde mostrar(), animando.
void esperarMinimo();
bool minimoCumprido();  // já passaram os 3 s mínimos

// Fundo + logo, sem os pontos (usado também por Desligar, Dormir e downloads).
void desenharFundoELogo();

}  // namespace tela_boot

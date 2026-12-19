#pragma once
// Serviços que rodam em toda volta do loop, em qualquer tela: botões, teclado, shell da
// serial, relatório periódico de RAM (CLAUDE.md, seção 3) e o tempo sem uso (seção 9.9).

#include <stdint.h>

namespace sistema {

// Liga o watchdog do loop: se nenhum tick() acontecer em 5 s, o aparelho reinicia
// (e o boot seguinte mostra o motivo na serial). Chamar no fim do setup().
void iniciarVigia();

// Chamar uma vez por volta em todo laço de tela. Inclui uma pausa curta (~10 ms).
void tick();

// --- Tela e bloqueio (9.9) ---------------------------------------------------------------
// Padrão: apagar a tela após 1 min; bloquear "ao apagar a tela". (Depois vêm das
// Configurações.) A tecla que acende a tela não faz mais nada.

bool telaApagada();

// true quando a conta aberta deve ser bloqueada (a tela apagou). A tela de área de
// trabalho consulta isto e volta; a tela de bloqueio chama limparBloqueio().
bool bloqueioPendente();
void limparBloqueio();

uint8_t brilho();
void definirBrilho(uint8_t valor);

}  // namespace sistema

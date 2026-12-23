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
bool bloqueado();  // a tela de bloqueio está aberta por cima

// true quando a conta aberta deve ser bloqueada (a tela apagou). A tela de área de
// trabalho consulta isto e volta; a tela de bloqueio chama limparBloqueio().
// Também é true quando a tela tem de sair por outro motivo: um atalho ou a barra pediram
// outra tela (ui/navegar.h). Quem abriu a tela (a área de trabalho) sabe a diferença.
bool bloqueioPendente();
void limparBloqueio();
void definirSaida(bool sim);

// Bloqueio no lugar (2026-12-20): com a conta aberta, o tick() abre a tela de bloqueio por
// cima da tela atual e, ao desbloquear, devolve a tela como estava. 'fn' roda o bloqueio e
// devolve true se a conta desbloqueou, false se pediu para trocar de perfil (aí
// bloqueioPendente() e trocaPendente() ficam true, e as telas saem até o login).
// nullptr desliga (antes do login): as telas voltam a só consultar bloqueioPendente().
void definirBloqueioNoLugar(bool (*fn)());
// Pausa o bloqueio no lugar (o Aurium Remote encerra a sessão antes de bloquear).
void pausarBloqueioNoLugar(bool pausar);
// Opt + L: bloqueia na próxima volta do tick().
void pedirBloqueio();
bool trocaPendente();

uint8_t brilho();
void definirBrilho(uint8_t valor);
// Fade pela luz da tela (sem framebuffer, seção 6): apaga até o preto ou acende até o
// brilho da conta em ~ms. Não muda o brilho guardado.
void esmaecer(bool acender, int ms = 250);
// Entrada na conta (2026-12-21): apaga a tela e deixa um fade-in pendente, que a primeira
// tela desenhada depois chama com acenderSePendente().
void apagarParaEntrar(int ms = 150);
void acenderSePendente(int ms = 500);

}  // namespace sistema

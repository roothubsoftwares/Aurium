#pragma once
// O mouse na tela (2026-12-23): a seta, o que é clicável e o que um clique faz. O receptor USB
// (core/receptor) e o teste pela serial chamam mover().
//
// A tela não conhece o mouse. Ao desenhar, cada peça comum diz onde ficou (alvo::...): a linha das
// listas, os botões com letra sublinhada, os itens das pastas, a barra. O clique vira teclas: leva
// o foco até o alvo, com as setas, e aperta Enter, ou manda a letra do botão. Um alvo some sozinho
// quando algo é desenhado por cima do ponto dele (hal::aoDesenhar), então uma tela que saiu não
// deixa nada clicável para trás.

#include <stdint.h>
#include "../hal/teclado.h"

namespace alvo {

// Um item que recebe o foco (com a seta do seletor) e abre com Enter. (px, py) é o ponto que, se for
// pintado por cima, tira o alvo; sem ele, o centro. Tira os alvos menores que ficaram dentro.
void item(int x, int y, int w, int h, int px = -1, int py = -1);
// O mesmo, para o que o Tab alcança mais depressa que as setas (os botões do cabeçalho).
void porTab(int x, int y, int w, int h);
// Uma aba: o Tab leva até a fila delas, e daí as setas trocam. Não aperta Enter no fim.
void aba(int x, int y, int w, int h);
// Um botão com letra de atalho (atalho::sublinhar já registra).
void letra(int x, int y, int w, int h, char c);
// Clicar vale como apertar esta tecla.
void tecla(int x, int y, int w, int h, teclado::Tecla t, int px = -1, int py = -1);
// Uma barra de valor (volume, brilho) na linha em foco: ← e → até chegar onde a pessoa clicou.
void valor(int x, int y, int w, int h, int porcento);
// Uma caixa de texto: o clique começa a digitar.
void caixa(int x, int y, int w, int h, bool digitando);
// Um painel por cima da tela: clicar fora dele vale Esc. O ponto (px, py) é dele.
void painel(int x, int y, int w, int h, int px, int py);
// A barra superior, com 'h' de altura (o clique é de ui/navegar).
void barra(int h);
// Aqui a rodinha anda para os lados (o dock, os cartões da Visão de tarefas).
void rodaDeLado(int px, int py);
// E aqui ela vale Shift + ↑ e ↓ (o Terminal, que rola assim).
void rodaComShift(int px, int py);

// Onde está o foco: a tela não usa o seletor e marca de outro jeito. 'fora': o foco está num botão
// do cabeçalho, onde as letras de atalho não valem.
void foco(int x, int y, bool fora = false);
void semFoco(int x, int y);  // o foco saiu dali

// Quem guarda e devolve os pixels da tela guarda e devolve os alvos também (nullptr = sem RAM).
struct Guardados;
Guardados* guardar();
void devolver(Guardados* g);  // e libera
// O que se desenha agora vai para um buffer que entra na tela 'dx' px à direita (ui/gaveta).
void deslocar(int dx);
struct Parado { Parado(); ~Parado(); };  // desenhar não tira alvos enquanto existir

void listar(void (*linha)(const char*));  // teste

}  // namespace alvo

namespace ponteiro {

constexpr uint8_t ESQUERDO = 1, DIREITO = 2, MEIO = 4, VOLTAR = 8;

void iniciar();
// Um aviso do mouse: quanto andou, em px, a rodinha (+ = para cima) e os botões apertados.
void mover(int dx, int dy, int roda, uint8_t botoes);
// O mesmo, com o lugar exato na tela: o mouse do computador, no Aurium Remote (2026-12-24).
void apontar(int x, int y, int roda, uint8_t botoes);
void largar();              // esse mouse saiu: solta os botões e a seta some
void irPara(int x, int y);  // teste
void teclou();              // uma tecla do teclado USB: a seta some até o mouse se mexer
void sumir();               // o mouse saiu, ou a pessoa voltou ao teclado
void atualizar();           // no tick(): os passos do clique e a seta de volta à tela

// Quem usa o mouse de outro jeito (o PC no Aurium Remote) recebe tudo e a seta some.
using Captura = void (*)(int dx, int dy, int roda, uint8_t botoes);
struct Capturar { explicit Capturar(Captura c); ~Capturar(); Captura antes; };
// Telas sem mouse (a instalação, os jogos).
struct Esconder { Esconder(); ~Esconder(); };
// Um app em Lua só tem a seta depois de registrar um alvo.
struct App { App(); ~App(); bool antes, usava; };
void appUsaMouse();

struct Estado { int x, y; uint8_t botoes; bool visivel; };
Estado estado();
uint8_t apertados();  // os botões apertados desde a última pergunta (o Terminal)

}  // namespace ponteiro

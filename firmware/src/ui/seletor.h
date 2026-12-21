#pragma once
// Triângulo seletor, igual em todo o sistema (decidido em 2026-12-19): 5 px de largura,
// 6 px de altura, apontando para a direita, 4 px antes do texto em foco e centrado na
// altura das maiúsculas dele. Cor de destaque padrão #008EB5, até a conta trocar a cor.

#include <stdint.h>
#include "texto.h"

namespace seletor {

constexpr int LARGURA = 5, ALTURA = 6, ESPACO = 4;
constexpr int RECUO = LARGURA + ESPACO;  // do começo do triângulo ao começo do texto

// Cor de destaque da conta (padrão #008EB5); a barra superior usa a mesma.
uint16_t cor();
void definirCor(uint16_t c);

// Desenha (ou apaga, com 'ativo' falso, pintando na cor de fundo) o seletor do texto que
// começa em (xTexto, yTexto), o topo da linha usado por texto::desenhar.
void desenhar(int xTexto, int yTexto, texto::Fonte f, bool ativo, uint16_t corFundo);

// O mesmo para um ícone ou objeto que começa em x, centrado na altura cy.
void desenharEm(int x, int cy, bool ativo, uint16_t corFundo);

// Só o triângulo, sem pintar o quadro em volta: sobre wallpaper (quem chama apaga relendo
// o fundo). O quadro ocupa x - RECUO a x - RECUO + LARGURA, cy - 3 a cy + 2.
void triangulo(int xObjeto, int cy);

}  // namespace seletor

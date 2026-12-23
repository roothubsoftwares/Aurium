#pragma once
// Seta seletora, igual em todo o sistema (2026-12-22): 4 px de largura, 8 px de altura,
// apontando para a direita, 4 px antes do texto em foco e centrada na altura das maiúsculas
// dele. Branca sobre fundo escuro e #333333 sobre fundo claro.

#include <stdint.h>
#include "texto.h"

namespace seletor {

constexpr int LARGURA = 4, ALTURA = 8, ESPACO = 4;
constexpr int RECUO = LARGURA + ESPACO;  // do começo do triângulo ao começo do texto

// Cor de destaque da conta (padrão: cor::DESTAQUE, em cores.h), já legível no modo claro ou
// escuro. A barra superior usa a cor pura (config::conta().corBarra).
uint16_t cor();
uint16_t corNoModo(uint16_t c, bool escuro);  // uma cor qualquer, com o mesmo ajuste
void definirCor(uint16_t c);

// Desenha (ou apaga, com 'ativo' falso, pintando na cor de fundo) o seletor do texto que
// começa em (xTexto, yTexto), o topo da linha usado por texto::desenhar.
void desenhar(int xTexto, int yTexto, texto::Fonte f, bool ativo, uint16_t corFundo);

// O mesmo para um ícone ou objeto que começa em x, centrado na altura cy.
void desenharEm(int x, int cy, bool ativo, uint16_t corFundo);

// Só o triângulo, sem pintar o quadro em volta: sobre wallpaper (quem chama apaga relendo
// o fundo). O quadro ocupa x - RECUO a x - RECUO + LARGURA, cy - 4 a cy + 3.
void triangulo(int xObjeto, int cy, uint16_t cor = 0xFFFF);

}  // namespace seletor

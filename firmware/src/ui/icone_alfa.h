#pragma once
// Ícones com transparência (img/Icon/, gerar_recursos.py ICONES_ALFA): cabeçalho de 4 bytes
// (largura, altura) e, por pixel, RGB565 big-endian + alfa. Misturados na hora com o que
// estiver atrás: o wallpaper (lido do fundo, uma linha por vez) ou uma cor lisa.

#include <stdint.h>
#include "fundo.h"

namespace lgfx { inline namespace v1 { class LGFX_Sprite; } }
using LGFX_Sprite = lgfx::v1::LGFX_Sprite;

namespace icone_alfa {

inline int largura(const uint8_t* d) { return d[0]; }
inline int altura(const uint8_t* d) { return d[1]; }

// Sobre o fundo, direto na tela.
void desenhar(const uint8_t* d, int x, int y, const Fundo& f);

// Sobre uma cor lisa, num sprite (a barra superior).
void desenhar(LGFX_Sprite& s, const uint8_t* d, int x, int y, uint16_t fundo);

// Máscara de cobertura pintada numa cor sobre uma cor lisa, direto na tela (só os pixels
// cobertos são escritos, então o quadro da máscara pode passar por cima de outra coisa).
void mascara(const uint8_t* m, int w, int h, int x, int y, uint16_t cor, uint16_t fundo);
// O mesmo sobre um wallpaper (lê o fundo linha a linha; até 40 px de largura).
void mascara(const uint8_t* m, int w, int h, int x, int y, uint16_t cor, const Fundo& f);

// Máscara de cobertura (1 byte por pixel) pintada numa cor, num sprite.
void mascara(LGFX_Sprite& s, const uint8_t* m, int w, int h, int x, int y, uint16_t cor, uint16_t fundo);

// Os mesmos num sprite, por cima do que já está desenhado nele (a barra sobre a foto).
void sobre(LGFX_Sprite& s, const uint8_t* d, int x, int y);
void silhueta(LGFX_Sprite& s, const uint8_t* d, int x, int y, uint16_t cor);  // só a forma, numa cor
void mascaraSobre(LGFX_Sprite& s, const uint8_t* m, int w, int h, int x, int y, uint16_t cor);

// Uma cópia menor de um ícone, com 'lado' px no lado maior (malloc: quem chama libera).
uint8_t* reduzir(const uint8_t* d, int lado);

}  // namespace icone_alfa

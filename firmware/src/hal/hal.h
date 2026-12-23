#pragma once
// HAL do Aurium: isola as diferenças entre o Cardputer clássico e o Cardputer-Adv
// (CLAUDE.md, seção 2). O resto do sistema só fala com estas funções.

#include <M5GFX.h>

namespace hal {

enum class Modelo { Desconhecido, Classico, Adv };

// Liga tela, teclado e alto-falante. Chamar uma vez, no começo do setup().
void iniciar();

// Atualiza botões e energia. Chamar a cada volta do loop.
void atualizar();

Modelo modelo();
const char* nomeModelo();

// A tela desenha direto na GRAM do ST7789, sem framebuffer (seção 6).
LovyanGFX& tela();
// Tudo o que se desenha vai para o sprite até desviar(nullptr) (ui/gaveta). Sem tick() no meio.
void desviar(LGFX_Sprite* s);
void dormirTela();
void brilho(uint8_t valor);  // 0 a 255
void volume(uint8_t porcento);  // 0 a 100 (9.8)
void bip();
void tom(int hz, int ms);  // troca o som que estiver tocando                     // um bip curto, para a pessoa ouvir o volume

// Bateria
int bateriaPorcento();     // 0 a 100, ou -1 se não der para ler
bool carregando();

// Cartão SD. Os pinos ficam aqui porque podem mudar entre os modelos.
bool montarSD();
bool sdMontado();

}  // namespace hal

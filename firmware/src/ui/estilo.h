#pragma once
// Texto padrão do sistema (CLAUDE.md, seção 5, "Visual novo"; 2026-12-22): três estilos, cada
// um com três tamanhos (Configurações → Acessibilidade). O texto define a altura do layout:
// a barra, o cabeçalho e as linhas crescem com ele.

#include <stdint.h>
#include "texto.h"

namespace estilo {

int nivel();            // 0 pequeno (o padrão), 1 médio, 2 grande
texto::Fonte titulo();  // Roboto Medium 14, 16 ou 18
texto::Fonte info(int nivel = -1);  // Roboto Medium 12, 14 ou 16 (-1 = o tamanho da conta)
texto::Fonte leitura(); // Roboto 12, 14 ou 16
int altInfo(int nivel = -1);  // altura da linha de informação: 15, 17 ou 19
int altTitulo();              // e da linha de título: 17, 19 ou 22

bool claro(uint16_t cor);          // sobre esta cor o texto fica escuro
uint16_t corSeta(uint16_t fundo);  // a seta de seleção: branca, ou #333333 num fundo claro
uint16_t destaque();               // a cor de destaque (tema escuro: 27% mais perto do branco)
uint16_t misturar(uint16_t de, uint16_t para, int a);  // a: 0 = de, 255 = para

}  // namespace estilo

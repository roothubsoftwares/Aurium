#pragma once
// Ícones dos apps (CLAUDE.md, seção 5): quadrados opacos de 52, 42 e 24 px.
// PROVISÓRIO: enquanto não há ícones de verdade (icon.png convertido pelo `aurium
// package`), cada app é um quadrado da cor dele com a inicial do nome.

#include <stdint.h>

namespace icone {

// tamanho: 52, 42 ou 24.
void desenhar(int app, int x, int y, int tamanho);

}  // namespace icone

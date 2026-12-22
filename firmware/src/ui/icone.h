#pragma once
// Ícones dos apps (CLAUDE.md, seção 5): quadrados opacos de 52, 42 e 24 px.
// O app que tem ícone de verdade (icones_apps.h) aparece com ele, centrado no quadrado: o de
// 36 px nos grandes e o de 20 px nos de 24. Os outros são um quadrado da cor do app com a
// inicial do nome (PROVISÓRIO).

#include <stdint.h>
#include "fundo.h"

namespace icone {

// tamanho: 52, 42 ou 24.
void desenhar(int app, int x, int y, int tamanho, const Fundo& fundo);

}  // namespace icone

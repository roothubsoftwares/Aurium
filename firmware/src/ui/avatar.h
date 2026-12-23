#pragma once
// Fotos padrão das contas (2026-12-23): 5 animais de montanha, cada um em 2 fundos, 40x40, num
// círculo da cor do fundo. Desenhados por tools/gerar_avatares.py.

namespace avatar {

constexpr int QUANTIDADE = 10;
constexpr int TAMANHO = 40;

// Círculo de raio r com centro em (cx, cy), na cor do fundo do desenho, e o desenho no meio.
void desenhar(int n, int cx, int cy, int r);

}  // namespace avatar

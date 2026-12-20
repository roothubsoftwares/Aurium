#pragma once
// Fotos padrão das contas (2026-12-20): 10 desenhos de 40x40 dentro de um círculo da cor do
// fundo deles. Origem e créditos em tools/gerar_avatares.py (não aparecem no aparelho).

namespace avatar {

constexpr int QUANTIDADE = 10;
constexpr int TAMANHO = 40;

// Círculo de raio r com centro em (cx, cy), na cor do fundo do desenho, e o desenho no meio.
void desenhar(int n, int cx, int cy, int r);

}  // namespace avatar

#pragma once
// Barra superior (CLAUDE.md, seção 5, "Barra superior"): faixa de 240x15 com ☰, hora,
// bateria e indicadores. Tem só o próprio desenho; quem chama decide quando ela aparece.

namespace barra {

// Desenha a barra inteira.
void desenhar();

// Redesenha se algo mudou (minuto, bateria, Fn, Caps). Chamar no loop das telas com barra.
void atualizar();

}  // namespace barra

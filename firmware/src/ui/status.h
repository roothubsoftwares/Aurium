#pragma once
// Status (CLAUDE.md, seção 5, "Visual novo"; 2026-12-22): o painel que a hora da barra abre, à
// direita, por cima de qualquer tela (o resto fica escurecido 50%): bateria, hora, data, os
// atalhos que ligam e desligam, volume e brilho. Esc ou Del fecham.

namespace status {

enum class Saida { Fechou, Wifi };  // Wifi: ligou o Wi-Fi sem nenhuma rede salva; abrir a tela dele

// Quem chama guarda a tela de baixo (ou a redesenha) depois.
Saida abrir();

}  // namespace status

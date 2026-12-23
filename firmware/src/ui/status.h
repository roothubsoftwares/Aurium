#pragma once
// Status (CLAUDE.md, seção 5, "Visual novo"; 2026-12-22): o painel que a hora da barra abre, à
// direita, por cima de qualquer tela (o resto fica escurecido 50%): hora, data, os
// atalhos, volume e brilho. Esc ou Del fecham. No Wi-Fi, o Enter liga e desliga, e segurar o Enter
// abre as Configurações dele.

namespace status {

// O que abrir depois: a tela do Wi-Fi (também ao ligá-lo sem nenhuma rede salva) ou do Bluetooth nas
// Configurações, ou o Aurium Remote.
enum class Saida { Fechou, Wifi, Bluetooth, Remote };

// Quem chama guarda a tela de baixo (ou a redesenha) depois.
Saida abrir();

}  // namespace status

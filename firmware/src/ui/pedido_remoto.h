#pragma once
// Pedido de acesso de um PC pelo cabo USB, com o app Aurium Remote fechado: o pop-up de
// Decisão aparece por cima da tela que estiver aberta (core/m5remote.h, pedidoLocal). A
// tela de baixo é guardada no SD antes (não há framebuffer) e volta depois.
namespace pedido_remoto {
void verificar();

// Depois do Sim: "É um computador seguro?" (ele passa a entrar sem perguntar). O nome é o do PC.
bool perguntarSeguro(const char* nome);  // chamado pelo sistema::tick()
}

#pragma once
// Guarda a tela inteira num arquivo e a devolve: para um aviso ou a ajuda abrirem por cima de
// qualquer tela sem ela saber. A tela é lida de volta pela SPI em faixas de 8 linhas (não há
// framebuffer, CLAUDE.md seção 6). Vai para o cartão ou, sem ele, para o C:.

#include <functional>
#include <stdint.h>

namespace tela_guardada {

// 'nome' distingue quem guardou: um aviso pode abrir por cima da ajuda.
bool guardar(const char* nome);
void restaurar(const char* nome);  // devolve a tela e apaga o arquivo

}  // namespace tela_guardada

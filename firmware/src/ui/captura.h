#pragma once
// Print da tela (Opt + Espaço, 2026-12-22): um BMP de 240x135 em Documentos/prints da conta,
// que o PC abre direto. A tela é lida de volta pela SPI, uma linha por vez.

#include <stddef.h>

namespace captura {

// Devolve false se não gravou (sem espaço, sem disco). 'nome' recebe o nome do arquivo.
bool salvar(char* nome, size_t tam);

}  // namespace captura

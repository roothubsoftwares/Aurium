#pragma once
// Comandos do shell (CLAUDE.md, seção 11, "App Terminal"), os mesmos na serial USB
// (core/shell_serial) e na tela do Terminal. A saída vai para quem chamou (um Print).

#include <Print.h>

namespace shell {

enum class Origem { Serial, Tela };

// Executa uma linha ("ls /documentos"). Devolve false se o comando não existe aqui (a serial
// ainda tem os dela: envio de arquivos e o Aurium Remote). A linha é alterada.
// Modo desenvolvedor ligado (ou um build de teste).
bool liberado();

bool executar(char* linha, Print& out, Origem origem);

}  // namespace shell

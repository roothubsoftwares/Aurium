#pragma once
// Instalador de Pacotes (CLAUDE.md, seções 11 e 12.2): mostra o que um .aup vai instalar
// (nome, versão, autor, origem e permissões), pergunta o disco e instala (core/aup.h).

#include <FS.h>

namespace app_instalador {

enum class Saida { Fechar, Bloquear };

// O app: a lista dos .aup de /instalar/ do cartão.
Saida executar();

// Abre um pacote (pelo Arquivos ou pelo Terminal). Desenha por cima da tela; quem chamou
// redesenha depois. true = instalou.
bool abrir(fs::FS& fs, const char* arquivo);

}  // namespace app_instalador

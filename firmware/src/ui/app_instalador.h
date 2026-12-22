#pragma once
// Instalador de Pacotes (CLAUDE.md, seções 11 e 12.2): mostra o que um .aup vai instalar
// (nome, versão, autor, origem e permissões), pergunta o disco e instala (core/aup.h).

#include <FS.h>
#include "janela.h"

namespace app_instalador {

enum class Saida { Fechar, Minimizar, Bloquear };

// O app: a lista dos .aup de /instalar/ do cartão.
Saida executar();

// Abre um pacote (pelo Arquivos ou pelo Terminal). Desenha por cima da tela; quem chamou
// redesenha depois. true = instalou.
bool abrir(fs::FS& fs, const char* arquivo);

// "Internet, Bluetooth": os nomes das permissões (bit i = aup::PERMISSOES[i]).
void listaPermissoes(uint8_t permissoes, char* out, size_t tam);

// A conta pode instalar apps (administrador)? Senão, mostra o aviso.
bool permitido(const char* titulo);

// Como a pessoa saiu do último abrir(): por Minimizar ou Fechar (barra, Opt + H, Opt + Q)?
// Quem abriu por cima da própria janela (Arquivos, Terminal, Loja) se minimiza junto.
using janela::pedido;
using janela::Pedido;

}  // namespace app_instalador

#pragma once
// Instalador de Pacotes (CLAUDE.md, seções 11 e 12.2): mostra o que um .aup vai instalar
// (nome, versão, autor, origem e permissões), pergunta o disco e instala (core/aup.h).
// Também desinstala.

#include <FS.h>
#include "janela.h"

namespace app_instalador {

enum class Saida { Fechar, Minimizar, Bloquear };

// O app: a lista dos .aup de /instalar/ do cartão.
Saida executar();

// Abre um pacote (pelo Arquivos, pelo Terminal ou, com daLoja, pela Loja, que só aceita assinados). Desenha por cima da tela; quem chamou
// redesenha depois. true = instalou.
struct Combinado {  // o que a pessoa já aceitou na Loja: instala sem perguntar de novo
    const char* id;
    const char* versao;
    uint8_t permissoes;
    bool noC;
};
bool abrir(fs::FS& fs, const char* arquivo, const Combinado* c = nullptr, bool daLoja = false);

// "Onde você quer instalar?": C: ou D:, com o espaço livre e as permissões do app. Falso se
// a pessoa desistiu.
bool escolherDisco(const char* nome, uint8_t permissoes, bool& noC);

// Desinstala para todas as contas, com as perguntas (administrador). true = saiu.
bool desinstalar(const char* id, const char* nome);

// Apaga o estado suspenso de um app em todas as contas (a versão nova pode não entender o velho).
void esquecerEstado(const char* id);

// "Internet, Bluetooth": os nomes das permissões (bit i = aup::PERMISSOES[i]).
void listaPermissoes(uint8_t permissoes, char* out, size_t tam);

// A conta pode instalar apps (administrador)? Senão, mostra o aviso.
bool permitido(const char* titulo);

// Como a pessoa saiu do último abrir(): por Minimizar ou Fechar (barra, Opt + H, Opt + Q)?
// Quem abriu por cima da própria janela (Arquivos, Terminal, Loja) se minimiza junto.
using janela::pedido;
using janela::Pedido;

}  // namespace app_instalador

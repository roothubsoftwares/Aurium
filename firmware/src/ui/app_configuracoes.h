#pragma once
// App nativo Configurações (CLAUDE.md, seção 9). Tudo é salvo na hora.

namespace configuracoes {

enum class Saida { Fechar, Bloquear };

// 'conta' pode mudar de índice se outra conta for excluída (Usuários).
Saida executar(int& conta);

}  // namespace configuracoes

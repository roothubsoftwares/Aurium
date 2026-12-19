#pragma once
// App nativo Configurações (CLAUDE.md, seção 9). Tudo é salvo na hora.

namespace configuracoes {

enum class Saida { Fechar, Bloquear };

// Itens que outras telas abrem direto (a barra superior da área de trabalho).
constexpr int ITEM_WIFI = 1, ITEM_UPDATE = 10;

// 'conta' pode mudar de índice se outra conta for excluída (Usuários). Com 'direto' >= 0,
// abre só aquele item e fecha ao sair dele.
Saida executar(int& conta, int direto = -1);

}  // namespace configuracoes

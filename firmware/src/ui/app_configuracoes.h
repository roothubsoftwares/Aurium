#pragma once
// App nativo Configurações (CLAUDE.md, seção 9). Tudo é salvo na hora.

namespace configuracoes {

// Minimizar: as Configurações entram nos abertos (barra e Visão de tarefas) e voltam para o
// item em que estavam.
enum class Saida { Fechar, Bloquear, Minimizar };

// Itens que outras telas abrem direto (a barra superior da área de trabalho).
constexpr int ITEM_WIFI = 1, ITEM_UPDATE = 11;

// 'conta' pode mudar de índice se outra conta for excluída (Usuários). Com 'direto' >= 0,
// abre só aquele item e fecha ao sair dele.
Saida executar(int& conta, int direto = -1);

}  // namespace configuracoes

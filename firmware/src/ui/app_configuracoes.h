#pragma once
// App nativo Configurações (CLAUDE.md, seção 9). Tudo é salvo na hora.

namespace configuracoes {

// Minimizar: as Configurações entram nos abertos (barra e Visão de tarefas) e voltam para o
// item em que estavam.
enum class Saida { Fechar, Bloquear, Minimizar };

// Itens que outras telas abrem direto (a barra superior e o menu do Launcher). Sempre por
// estes nomes: o static_assert de app_configuracoes.cpp confere com a ordem do menu.
constexpr int ITEM_BLUETOOTH = 0, ITEM_WIFI = 1, ITEM_VOLUME = 8, ITEM_TELA = 9, ITEM_UPDATE = 11;

// 'conta' pode mudar de índice se outra conta for excluída (Usuários). Com 'direto' >= 0,
// abre só aquele item e fecha ao sair dele.
Saida executar(int& conta, int direto = -1);

}  // namespace configuracoes

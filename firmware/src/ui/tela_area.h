#pragma once
// Área de trabalho (CLAUDE.md, seção 5, "Visual novo"): a barra superior e o dock sobre a foto,
// o menu do Lançador, e a pilha de janelas (ao sair de um app volta o que estava embaixo).

namespace tela_area {

enum class Saida { Bloquear, TrocarConta };

// Fica na área de trabalho até bloquear (Opt + L ou a tela apagar por tempo sem uso) ou
// até a pessoa escolher "Trocar de conta" no menu de energia. Dormir e Desligar não voltam.
Saida executar(int& conta);  // a conta pode mudar de índice (Configurações → Usuários)

}  // namespace tela_area

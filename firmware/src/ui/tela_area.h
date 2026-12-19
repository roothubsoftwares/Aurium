#pragma once
// Área de trabalho (CLAUDE.md, seção 5, "Área de trabalho (dashboard)"): barra superior,
// carrossel de 3 ícones, a grade com todos os apps (☰), o botão ⏻ e o menu de energia.

namespace tela_area {

enum class Saida { Bloquear, TrocarConta };

// Fica na área de trabalho até bloquear (Opt + L ou a tela apagar por tempo sem uso) ou
// até a pessoa escolher "Trocar de conta" no menu de energia. Dormir e Desligar não voltam.
Saida executar(int& conta);  // a conta pode mudar de índice (Configurações → Usuários)

}  // namespace tela_area

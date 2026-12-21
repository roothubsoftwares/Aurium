#pragma once
// Tela de bloqueio (escolher a conta) e tela de senha do login (CLAUDE.md, seção 5,
// "Tela de bloqueio e tela de senha"). Sem barra superior.

namespace tela_login {

// Mostra o login e só volta quando alguém entra. Devolve o índice da conta.
// Precisa de pelo menos uma conta.
int executar();

enum class Desbloqueio { Entrou, Voltou, TrocarPerfil };

// Tela de senha do desbloqueio (pós-login, seção 5, item 3): mesma tela de senha, com a
// seta de voltar para o bloqueio e o texto "Trocar de perfil [Opt + Esc]".
// Volta sozinha se nada for digitado até a tela apagar.
Desbloqueio senhaDesbloqueio(int conta, bool comFade = false);  // comFade: a tela entra acendendo

}  // namespace tela_login

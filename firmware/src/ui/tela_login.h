#pragma once
// Tela de bloqueio (escolher a conta) e tela de senha do login (CLAUDE.md, seção 5,
// "Tela de bloqueio e tela de senha"). Sem barra superior.

namespace tela_login {

// Mostra o login e só volta quando alguém entra. Devolve o índice da conta.
// Precisa de pelo menos uma conta.
int executar();

// TrocarPerfil: pelo Sair, com os programas fechados. TrocarConta: pelo painel de energia, com eles
// guardados (voltam quando a conta entrar de novo).
enum class Desbloqueio { Entrou, Voltou, TrocarPerfil, TrocarConta };

// Tela de senha do desbloqueio (pós-login, seção 5, item 3): mesma tela de senha, com a
// seta de voltar para o bloqueio e o texto "Trocar de perfil [Opt + Esc]".
// Volta sozinha se nada for digitado até a tela apagar.
Desbloqueio senhaDesbloqueio(int conta, bool comFade = false);  // comFade: a tela entra acendendo

}  // namespace tela_login

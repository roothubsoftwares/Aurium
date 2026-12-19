#pragma once
// Primeira inicialização (CLAUDE.md, seção 10): idioma, Wi-Fi, nome do usuário, senha,
// fuso horário, data e hora (só sem Wi-Fi) e nome do equipamento.
// O passo 7 (downloads) ainda está em aberto no CLAUDE.md e é pulado.

namespace tela_setup {

// Roda o setup inteiro, cria a conta de administrador e grava as configurações.
// Devolve o índice da conta criada (o sistema abre a área de trabalho sem pedir a senha).
int executar();

}  // namespace tela_setup

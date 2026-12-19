#pragma once
// Primeira inicialização (CLAUDE.md, seção 10): idioma, Wi-Fi, nome do usuário, senha,
// fuso horário, data e hora (só sem Wi-Fi) e nome do equipamento.
// O passo 7 (downloads) ainda está em aberto no CLAUDE.md e é pulado.

namespace tela_setup {

// Roda o setup inteiro, cria a conta de administrador e grava as configurações.
// Devolve o índice da conta criada (o sistema abre a área de trabalho sem pedir a senha).
int executar();

// Só para testes de desenvolvimento: mostra a tela de idioma e volta (Enter ou Esc), sem
// gravar nada e sem mudar o idioma em uso.
void previaIdioma();

// O mesmo para as telas de Wi-Fi: não grava nenhuma rede e no fim volta para as salvas.
void previaWifi();

// Pedido de prévia feito pelo shell da serial ("previa idioma" = 1, "previa wifi" = 2);
// vale para o próximo boot.
extern int g_previaPedida;

}  // namespace tela_setup

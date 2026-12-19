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

// O mesmo para a tela do nome do usuário: o nome digitado não é gravado.
void previaNome();

// O mesmo para a criação da senha: a senha digitada é apagada e não é gravada.
void previaSenha();

// O mesmo para o nome do equipamento: o nome digitado não é gravado.
void previaAparelho();

// O mesmo para o fuso horário: a lista (com Wi-Fi conectado) ou a hora atual (sem Wi-Fi).
// Nada é gravado.
void previaFuso();

// A tela de atualização (passo 7) com as redes salvas: baixa e instala os itens de novo.
void previaAtualizacao();

// Pedido de prévia feito pelo shell da serial ("previa idioma" = 1, "previa wifi" = 2, "previa nome" = 3, "previa senha" = 4, "previa aparelho" = 5, "previa fuso" = 6, "previa atualizacao" = 7);
// vale para o próximo boot.
extern int g_previaPedida;

}  // namespace tela_setup

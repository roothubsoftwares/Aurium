#pragma once
// Primeira inicialização (CLAUDE.md, seção 10): idioma, restauração (só com dados de antes),
// aparência, cor, Wi-Fi, nome, senha, fuso ou hora, nome do aparelho e atualização.

#include <stdint.h>

namespace tela_setup {

// Roda a instalação inteira, cria a conta de administrador e grava as configurações.
// Devolve o índice da conta criada (o sistema abre a área de trabalho sem pedir a senha).
int executar();

// A tela de progresso da instalação, também usada pela Recuperação (Configurações).
namespace progresso {
void abrir(const uint8_t* icone, const char* titulo);
void passo(float feito, const char* texto);  // 0 a 1; texto nullptr = o mesmo de antes
void fim();                                  // cheia, "Tudo pronto" por 1,5 s
}  // namespace progresso

// Testes de desenvolvimento ("previa <tela>" no shell da serial): uma tela da instalação antes
// do login, sem gravar nada. O pedido vale para o próximo boot. 0 = nome desconhecido.
int numeroDaPrevia(const char* nome);
void previa(int qual);
extern int g_previaPedida;

}  // namespace tela_setup

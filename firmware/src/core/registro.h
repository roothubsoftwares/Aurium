#pragma once
// Registro de uso e de travamentos (2026-12-22), em todos os aparelhos: o que a pessoa fez, a
// conta, a hora, os reinícios e, num travamento, onde ele aconteceu (backtrace do núcleo).
//
// Fica no C: (/logs/reg-<n>.tsv), em 4 partes que somam no máximo 1/16 da memória interna;
// quando enche, a parte mais antiga é apagada. As linhas esperam num buffer da memória RTC,
// que sobrevive a um travamento: as últimas ações antes dele não se perdem.
//
// NUNCA entram: letras, números e símbolos digitados, nem o que está numa caixa de texto.
// Das teclas, só setas, Enter, Esc, Del, Tab e as combinações com Ctrl, Alt e Opt.
//
// Só a tarefa principal pode chamar.

#include <Print.h>
#include <stdint.h>
#include "../hal/teclado.h"

namespace registro {

// No boot, depois de drives::iniciar(): grava o motivo do reinício (e o travamento).
void iniciar(int motivo);
// O último boot terminou num travamento? Escreve uma linha curta sobre ele (tela azul).
bool travamento(char* out, unsigned tam);

void usuario(const char* nome);  // a conta em uso ("" = nenhuma)
void lugar(const char* onde);    // o app ou a tela em que a pessoa está
void evento(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void tecla(const teclado::Evento& ev);

void gravar();     // descarrega o buffer agora (antes de desligar, reiniciar ou dormir)
void atualizar();  // a cada volta: descarrega de tempos em tempos e vê o Wi-Fi

// A volta do loop: uma pausa longa entre duas voltas entra no registro como lentidão.
void inicioDaVolta();
void fimDaVolta();

// Escreve o registro inteiro, do mais novo para o mais antigo, numa planilha que o Excel
// abre com dois cliques (UTF-16 com TAB entre as colunas). Devolve quantas linhas, ou -1.
int exportar(Print& saida);
// As últimas n linhas em UTF-8, a mais nova primeiro (shell).
int listar(Print& saida, int n);

// Para o Aurium Remote do PC (core/central.h), que lê as partes como estão na flash.
constexpr int MAX_PARTES = 8;
struct Parte { int n; uint32_t tam; };
int listarPartes(Parte* out, int max);  // da mais antiga para a mais nova; grava o que espera antes
size_t ler(int parte, uint32_t pos, uint8_t* out, size_t tam);  // 0 = acabou, ou a parte não existe mais

}  // namespace registro

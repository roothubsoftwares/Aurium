#pragma once
// O que as janelas nativas simples têm em comum (Instalador, Loja): cores do tema, textos
// cortados, as setas sem o Fn, o foco no Minimizar e no Fechar da barra, a tela de progresso
// e o estado guardado ao minimizar.

#include <Arduino.h>
#include <functional>
#include "../hal/teclado.h"
#include "atalho.h"
#include "texto.h"

namespace janela {

const char* L(const char* pt, const char* en, const char* es);

bool escuro();
uint16_t corFundo();
uint16_t corTexto();
uint16_t corValor();
uint16_t corLinha();
uint16_t corVermelho();  // as cores do pop-up de Erro
uint16_t corVerde();     // e do de Sucesso

// Texto cortado com "…" para caber em 'largura'.
void cortar(texto::Fonte f, const char* in, char* out, size_t tam, int largura);
void escrever(texto::Fonte f, const char* s, int x, int y, uint16_t cor, int largura);

// Como a pessoa pediu para sair da janela pelos botões da barra (os atalhos: ui/navegar.h).
enum class Pedido { Nenhum, Minimizar, Fechar };
Pedido pedido();
void limparPedido();

// Fora das caixas de texto, ; . , / são as setas, com ou sem o Fn. Outra letra = Nenhuma.
teclado::Tecla seta(const teclado::Evento& ev);

// A próxima tecla (Esc e as setas valem com ou sem o Fn). Falso quando a tela tem de sair:
// pedido() diz como, ou é o bloqueio. 'ocioso' roda a cada volta sem tecla; se devolver
// true, a espera acaba com k = Tecla::Nenhuma.
using Ocioso = std::function<bool()>;
bool esperar(teclado::Tecla& k, const Ocioso& ocioso = nullptr);

// Letras de atalho da tela (ui/atalho.h), enquanto o objeto existir: a letra de um botão sai do
// esperar() como Enter, e letraApertada() diz de qual (-1 se foi mesmo o Enter).
struct Atalhos {
    Atalhos(const atalho::Marca* m, int n);
    ~Atalhos();
    const atalho::Marca* antes;
    int nAntes;
};
int letraApertada();

// O foco subiu para o Minimizar e o Fechar da barra. true = voltou para a tela; false = a
// tela tem de sair.
bool naBarra(const Ocioso& ocioso = nullptr);

void limpar();  // fundo do tema embaixo da barra

// A mesma barra de progresso do passo 7 do setup.
void telaProgresso(const char* nome, const char* msg);
void progresso(uint32_t feito, uint32_t total);

// Minimizar (seção 7): um texto em /tmp/<app>/state.json da conta e o resumo da Visão de
// tarefas. retomar() devolve o texto e apaga o estado: a janela está aberta de novo.
void guardar(const char* app, const char* valor, const char* resumo);
String retomar(const char* app);

}  // namespace janela

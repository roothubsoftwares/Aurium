#pragma once
// Atalhos do sistema e a barra dentro dos apps (CLAUDE.md, seção 5; atalhos de 2026-12-22).
//
// Todo evento do teclado passa por aqui antes da tela (teclado::definirFiltro). Um atalho que
// leva a outro lugar vira um pedido: sistema::bloqueioPendente() fica true, a tela em uso
// guarda o estado e sai como no bloqueio, e a área de trabalho, que abriu tudo, vê o pedido e
// abre o destino. Assim nenhuma janela precisa conhecer os atalhos nem os outros apps.
//
// Vale só com a conta aberta: na tela de bloqueio, no login e no setup o filtro não age.

#include "../hal/teclado.h"

namespace navegar {

enum class Destino : uint8_t { Nenhum, Area, Launcher, Tarefas, TrocaRapida, Configuracoes, App };

struct Pedido {
    Destino destino = Destino::Nenhum;
    int item = -1;         // Configurações: o item aberto direto (-1 = o menu)
    char app[24] = "";     // App: qual
    bool fechar = false;   // Area: o app da tela fecha em vez de minimizar
    char origem[24] = "";  // o app que estava na tela
};

void iniciar();            // liga o filtro do teclado
void liberar(bool sim);    // a conta abriu ou fechou
void pausar(bool sim);     // a tela de bloqueio está por cima (e cancela o que estava pedido)

bool pendente();
Destino destino();
Pedido tomar();            // tira o pedido: quem chama vai cumprir

void irParaApp(const char* id);  // a tela em uso guarda o estado e o app abre por cima
void irParaArea();         // a tela em uso guarda o estado e sai, como no Minimizar

void cliqueNaBarra(int x);  // o mouse, em qualquer janela ou na área de trabalho
bool fechando();           // a saída pedida é o Fechar: a tela não guarda o estado

void naVisaoDeTarefas(bool sim);  // lá, Opt + Tab fecha e Alt + Tab anda pelos cartões

void verificar();          // no tick(): o print, a ajuda e os avisos, por cima da tela atual

}  // namespace navegar

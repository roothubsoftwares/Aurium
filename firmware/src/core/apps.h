#pragma once
// Lista de apps da área de trabalho (CLAUDE.md, seção 5, "Ordem dos apps", e seção 11).
//
// Por enquanto só os apps nativos da v1 (sem o Launcher, que é a própria área de
// trabalho). Os instalados de /apps/ entram aqui quando existir o Instalador.
// Ordem alfabética pelo nome na tela, no idioma atual, sem diferenciar maiúsculas nem
// acentos ("Árvore" fica junto de "Arquivos").

#include <stdint.h>

namespace apps {

struct App {
    const char* id;          // ex.: "configuracoes"
    const char* nome[3];     // pt, en, es
    uint16_t cor;            // cor do ícone provisório
    bool lua;                // app em Lua instalado no SD (/apps/<id>/)
};

// Relê os apps em Lua de /apps/. Por enquanto nenhum é assinado (12.1), então só
// aparecem com o modo desenvolvedor ligado (12.3).
void recarregar();

// Ordena de novo (chamar depois de trocar o idioma).
void ordenar();

int quantidade();
const App& app(int i);
const char* nome(int i);  // no idioma atual
int procurar(const char* id);  // índice na lista, ou -1

}  // namespace apps

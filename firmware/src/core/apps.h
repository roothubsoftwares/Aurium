#pragma once
// Lista de apps da área de trabalho (CLAUDE.md, seção 5, "Ordem dos apps", e seção 11).
//
// Por enquanto só os apps nativos da v1 (sem o Launcher, que é a própria área de
// trabalho). Os instalados de /apps/ entram aqui quando existir o Instalador.
// Ordem alfabética pelo nome na tela, no idioma atual, sem diferenciar maiúsculas nem
// acentos ("Árvore" fica junto de "Arquivos").

#include <stdint.h>
#include <FS.h>

namespace apps {

struct App {
    const char* id;          // ex.: "configuracoes"
    const char* nome[3];     // pt, en, es
    uint16_t cor;            // cor do ícone provisório
    bool lua;                // app em Lua instalado em /apps/<id>/
    bool assinado;           // app em Lua com assinatura válida: roda sem o modo desenvolvedor
    bool noC;                // o app em Lua está na memória interna (C:); senão, no cartão (D:)
};

// Relê os apps em Lua de /apps/. Os assinados (12.1) aparecem sempre; os outros, só com o
// modo desenvolvedor ligado (12.3).
void recarregar();

// Ordena de novo (chamar depois de trocar o idioma).
void ordenar();

int quantidade();
const App& app(int i);
const char* nome(int i);  // no idioma atual
// O nome tem o texto (sem diferenciar maiúsculas nem acentos)? 0 = não, 1 = no meio de uma
// palavra, 2 = no começo de uma.
int casa(int i, const char* texto);
bool nativo(const char* id);   // o id é de um app do sistema?
int procurar(const char* id);  // índice na lista, ou -1

// Os arquivos de um app em Lua, no disco em que ele está (2026-12-21: C: ou cartão).
// rel = "" para a pasta do app; senão "main.lua", "lang/pt.json"...
bool caminho(const char* id, const char* rel, char* out, size_t tam);
fs::FS& disco(const char* id);
bool existe(const char* id, const char* rel);
File abrir(const char* id, const char* rel);

// Leva o app (só o código; os dados da conta ficam no cartão) para o outro disco.
bool mover(const char* id, bool paraC);

}  // namespace apps

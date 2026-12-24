#pragma once
// As páginas do Gerenciador de tarefas (CLAUDE.md, seção 8). A moldura (as abas, a barra, minimizar)
// é de ui/app_tarefas.cpp; cada página só desenha o próprio conteúdo e cuida das próprias teclas.

#include <memory>
#include "../hal/teclado.h"
#include "atalho.h"

namespace tarefas_paginas {

// O que a moldura faz depois de uma tecla: nada, subir para as abas ou para a barra, desenhar tudo
// de novo (houve um pop-up ou outra vista) ou fechar.
enum class Depois : uint8_t { Nada, Abas, Barra, Redesenhar, Fechar };

struct Pagina {
    static constexpr int MAX_LETRAS = 2;
    virtual ~Pagina() {}
    virtual void desenhar() = 0;                        // sobre o fundo já limpo
    virtual void reler() {}                             // a cada volta
    virtual Depois tecla(teclado::Tecla k, int letra) = 0;  // letra: o atalho apertado (com Enter), ou -1
    virtual void foco(bool) {}                          // o conteúdo ganhou ou perdeu o foco
    virtual bool comAbas() const { return true; }
    atalho::Marca letras[MAX_LETRAS];
};

std::unique_ptr<Pagina> desempenho();
std::unique_ptr<Pagina> aoLigar();
std::unique_ptr<Pagina> dispositivos();
std::unique_ptr<Pagina> erros();  // só no modo desenvolvedor, como a Ao ligar

int antesDasAbas();  // até onde vai um texto na linha das abas (x)

}  // namespace tarefas_paginas

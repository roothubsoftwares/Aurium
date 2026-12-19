#pragma once
// Downloads do setup (passo 7, seção 10). Por enquanto, um teste: o pacote do francês,
// baixado do repositório do projeto por HTTPS e conferido pelo SHA-256 gravado no firmware.
// [ABERTO: trocar pelo índice assinado (Ed25519) do aurium.roothub.com.br quando existir, 12.1.]

#include <stddef.h>

namespace pacotes {

struct Item {
    const char* nome;      // o que aparece na tela ("Français")
    const char* host;
    const char* caminho;
    const char* sha256;    // em hexadecimal, minúsculo
    const char* destino;   // onde fica no SD
    size_t maximo;         // tamanho máximo aceito
};

// O que o setup baixa, na ordem.
int quantidade();
const Item& item(int i);

enum class Etapa { Conectando, Baixando, Conferindo, Instalando };

// Baixa, confere e instala um item. 'aviso' é chamado a cada etapa e a cada pedaço baixado
// (lido e total em bytes; total 0 = desconhecido). Devolve true se instalou.
bool instalar(const Item& it, void (*aviso)(void* ctx, Etapa e, size_t lido, size_t total), void* ctx);

}  // namespace pacotes

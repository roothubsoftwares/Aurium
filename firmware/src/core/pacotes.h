#pragma once
// Downloads do setup (passo 7, seção 10): o francês e os papéis de parede que não ficam no
// firmware, do repositório do projeto, por HTTPS e com o SHA-256 gravado no firmware. Com
// o cartão posto depois da instalação, eles baixam sozinhos, com o aparelho parado (tick).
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
bool cabe(const Item& it);                  // há um cartão? (sem ele, nada é baixado)

// A pessoa apagou este arquivo do cartão: ele não volta sozinho. A Loja o traz de novo.
bool apagado(const Item& it);
void marcarApagado(const char* destino, bool sim);

enum class Etapa { Conectando, Baixando, Conferindo, Instalando };

// Baixa, confere e instala um item. 'aviso' é chamado a cada etapa e a cada pedaço baixado
// (lido e total em bytes; total 0 = desconhecido); 'parar' pode interromper. Devolve true se instalou.
bool instalar(const Item& it, void (*aviso)(void* ctx, Etapa e, size_t lido, size_t total), void* ctx,
              bool (*parar)() = nullptr);

void tick();           // a cada volta: baixa o que falta, um item por vez
void pararDownload();  // o cartão vai sair

}  // namespace pacotes

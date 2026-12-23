#pragma once
// Letras de atalho (pedido do mantenedor em 2026-12-23): cada botão ou item de menu tem uma letra
// sublinhada, e apertá-la vale como o Enter nele. A letra é a primeira do nome; se outro item já a
// tem, a primeira de outra palavra dele ("Aurium Remote" → R); se nenhuma está livre, uma das
// seguintes ("Bateria" → A). Não vale para o que não é botão (redes Wi-Fi, arquivos, contas), nem
// enquanto se digita numa caixa de texto.

#include <stdint.h>
#include "../hal/teclado.h"
#include "texto.h"

namespace atalho {

struct Marca {
    char letra = 0;   // minúscula e sem acento; 0 = sem atalho
    int16_t pos = -1; // onde ela está no nome, em bytes
};

// Escolhe as letras na ordem dada. Um nome nullptr fica sem atalho. 'reservadas': letras que a tela
// já usa para outra coisa.
void escolher(const char* const* nomes, int n, Marca* saida, const char* reservadas = "");

// O item da letra apertada, ou -1.
int achar(const Marca* m, int n, const teclado::Evento& ev);

// O traço embaixo da letra 'pos' de um texto que começa em (x, yTopo). 'escrito' é o que está na
// tela: se o nome foi cortado antes da letra, não há traço.
void sublinhar(texto::Fonte f, const char* nome, const char* escrito, int pos, int x, int yTopo, uint16_t cor);
inline void sublinhar(texto::Fonte f, const char* nome, int pos, int x, int yTopo, uint16_t cor) {
    sublinhar(f, nome, nome, pos, x, yTopo, cor);
}

// A próxima letra, minúscula e sem acento (0 no fim). Anda o ponteiro.
char dobrar(const char*& p);

}  // namespace atalho

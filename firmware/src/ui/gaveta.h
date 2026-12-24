#pragma once
// Gaveta (2026-12-22): um painel que entra deslizando e, ao fechar, volta pelo mesmo caminho, em
// 0,5 s cada. O Status vem da direita; o menu do Lançador, da esquerda (2026-12-23).
//
// O painel é montado num sprite (hal::desviar) e o que estava embaixo dele fica na RAM até fechar
// (~32 KB; durante a animação, o dobro). Sem RAM para isso, abre e fecha na hora.

#include <functional>
#include <stdint.h>

namespace gaveta {

struct Gaveta {
    int x, y, w, h;
    bool daEsquerda;              // false: entra pela direita
    uint16_t* embaixo = nullptr;  // o que estava na tela, já escurecido

    Gaveta(int x, int y, int w, int h, bool daEsquerda) : x(x), y(y), w(w), h(h), daEsquerda(daEsquerda) {}
    Gaveta(const Gaveta&) = delete;
    Gaveta& operator=(const Gaveta&) = delete;
    ~Gaveta() { soltar(); }

    // 'desenhar' recebe o x onde o painel começa: 0 no sprite, ou o da tela (sem animação). O y
    // é sempre o da tela.
    void abrir(const std::function<void(int x)>& desenhar);
    void fechar();  // o painel sai como estiver na tela
    void soltar();  // devolve a RAM sem animar
};

}  // namespace gaveta

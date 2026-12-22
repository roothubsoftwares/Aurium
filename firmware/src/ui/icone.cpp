#include "icone.h"

#include "../core/apps.h"
#include "../hal/hal.h"
#include "cores.h"
#include "fundo.h"
#include "icone_alfa.h"
#include "icones_apps.h"
#include "texto.h"

namespace icone {

void desenhar(int app, int x, int y, int tamanho, const Fundo& fundo) {
    const apps::App& a = apps::app(app);
    const uint8_t* d = tamanho >= 36 ? icones_apps::grande(a.id) : icones_apps::lista(a.id);
    if (d) {
        icone_alfa::desenhar(d, x + (tamanho - icone_alfa::largura(d)) / 2, y + (tamanho - icone_alfa::altura(d)) / 2, fundo);
        return;
    }
    hal::tela().fillRect(x, y, tamanho, tamanho, a.cor);

    // Inicial do nome (pode ser um caractere UTF-8 de 2 bytes, como "Á").
    const char* nome = apps::nome(app);
    char ini[4] = {nome[0], 0, 0, 0};
    if (((unsigned char)nome[0] & 0xE0) == 0xC0) ini[1] = nome[1];
    if (ini[0] >= 'a' && ini[0] <= 'z') ini[0] = ini[0] - 'a' + 'A';

    texto::Fonte f = tamanho >= 40 ? texto::Fonte::R18 : texto::Fonte::R12;
    int h = texto::altura(f);
    texto::desenhar(Fundo::cor(a.cor), f, ini, x + tamanho / 2, y + (tamanho - h) / 2, cor::BRANCO,
                    texto::Alinha::Centro);
}

}  // namespace icone

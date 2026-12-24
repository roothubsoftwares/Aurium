#include "atalho.h"

#include <Arduino.h>
#include "../hal/hal.h"
#include "ponteiro.h"

namespace atalho {

char dobrar(const char*& p) {
    unsigned c = (uint8_t)*p;
    if (!c) return 0;
    p++;
    if (c >= 0xC0) {
        const bool latim = c < 0xE0 && ((uint8_t)*p & 0xC0) == 0x80;
        const unsigned u = latim ? ((c & 0x1F) << 6) | ((uint8_t)*p & 0x3F) : 0;
        while (((uint8_t)*p & 0xC0) == 0x80) p++;
        static const char* const MAPA = "aaaaaaaceeeeiiiidnooooo_ouuuuyts"
                                        "aaaaaaaceeeeiiiidnooooo_ouuuuyty";
        return (u >= 0xC0 && u <= 0xFF) ? MAPA[u - 0xC0] : '?';
    }
    return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c;
}

void escolher(const char* const* nomes, int n, Marca* saida, const char* reservadas) {
    uint64_t usadas = 0;  // um bit por letra ou número
    auto indice = [](char c) -> int { return c >= 'a' && c <= 'z' ? c - 'a' : c >= '0' && c <= '9' ? 26 + c - '0' : -1; };
    for (const char* r = reservadas; *r; r++) if (indice(*r) >= 0) usadas |= 1ULL << indice(*r);
    for (int i = 0; i < n; i++) {
        saida[i] = Marca();
        if (!nomes[i]) continue;
        // Primeiro o começo de cada palavra; depois qualquer letra.
        for (int volta = 0; volta < 2 && !saida[i].letra; volta++) {
            bool comeco = true;
            for (const char* p = nomes[i]; *p;) {
                const char* aqui = p;
                const char c = dobrar(p);
                const int b = indice(c);
                if (b >= 0 && (comeco || volta) && !(usadas >> b & 1)) {
                    usadas |= 1ULL << b;
                    saida[i].letra = c;
                    saida[i].pos = aqui - nomes[i];
                    break;
                }
                comeco = b < 0;
            }
        }
    }
}

int achar(const Marca* m, int n, const teclado::Evento& ev) {
    if (ev.tipo != teclado::Tipo::Tecla || ev.tecla != teclado::Tecla::Caractere || ev.ctrl || ev.alt || ev.repeticao)
        return -1;
    const char s[2] = {ev.c, 0};
    const char* p = s;
    const char c = dobrar(p);
    for (int i = 0; c && i < n; i++) if (m[i].letra == c) return i;
    return -1;
}

void sublinhar(texto::Fonte f, const char* nome, const char* escrito, int pos, int x, int yTopo, uint16_t cor) {
    if (pos < 0) return;
    const char* fim = nome + pos;
    if (!dobrar(fim)) return;
    const int ate = fim - nome;
    if (strncmp(nome, escrito, ate)) return;  // cortado antes dela
    char antes[64], letra[5];
    if (pos >= (int)sizeof(antes) || ate - pos >= (int)sizeof(letra)) return;
    memcpy(antes, nome, pos);
    antes[pos] = 0;
    memcpy(letra, nome + pos, ate - pos);
    letra[ate - pos] = 0;
    const int dx = pos ? texto::largura(f, antes) : 0;
    const char* p = letra;
    alvo::letra(x, yTopo, texto::largura(f, escrito), texto::altura(f), dobrar(p));
    hal::tela().drawFastHLine(x + dx, yTopo + texto::altura(f) - 1, texto::largura(f, letra), cor);
}

}  // namespace atalho

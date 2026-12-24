#pragma once
// Onde ficam os botões, o movimento e a rodinha nos dados de um mouse USB. Cada mouse arruma os
// dados do seu jeito e conta isso num "descritor"; no modo simples, igual em todos, a maioria não
// manda a rodinha. Teste, sem um mouse: "hid testar" na serial.

#include <stdint.h>

namespace hid_mouse {

struct Campo { uint8_t id = 0; uint16_t bit = 0; uint8_t bits = 0; };  // bits = 0: não tem
struct Mapa {
    bool temId = false;
    Campo botoes, x, y, roda;
    bool vale() const { return x.bits && y.bits; }
};

// Lê o descritor. Sem X e Y, o mapa não vale e o mouse fica no modo simples.
inline Mapa ler(const uint8_t* d, int n) {
    struct Global { uint16_t pagina = 0; uint32_t tam = 0, qtd = 0; uint8_t id = 0; };
    Mapa m;
    Global g, pilha[4];
    int topo = 0;
    uint16_t bits[16] = {};  // onde cada relatório (pelo número dele) está
    uint8_t ids[16] = {};
    int nIds = 0;
    uint32_t usos[8] = {}, menor = 0;
    int nUsos = 0;
    for (int i = 0; i < n;) {
        const uint8_t b = d[i];
        if (b == 0xFE) { if (i + 1 >= n) break; i += 3 + d[i + 1]; continue; }
        const int tam = (b & 3) == 3 ? 4 : b & 3;
        if (i + tam >= n && tam) break;
        uint32_t v = 0;
        for (int k = 0; k < tam; k++) v |= (uint32_t)d[i + 1 + k] << 8 * k;
        i += 1 + tam;
        switch (b & 0xFC) {
            case 0x04: g.pagina = v; break;
            case 0x74: g.tam = v; break;
            case 0x94: g.qtd = v; break;
            case 0x84: g.id = v; m.temId = true; break;
            case 0xA4: if (topo < 4) pilha[topo++] = g; break;
            case 0xB4: if (topo > 0) g = pilha[--topo]; break;
            case 0x08: if (nUsos < 8) usos[nUsos++] = tam == 4 ? v : (uint32_t)g.pagina << 16 | v; break;
            case 0x18: menor = tam == 4 ? v : (uint32_t)g.pagina << 16 | v; break;
            case 0x80: {  // Input: os próximos bits do relatório
                int k = 0;
                while (k < nIds && ids[k] != g.id) k++;
                if (k == nIds) { if (nIds == 16) return Mapa(); ids[nIds++] = g.id; }
                if (g.tam > 32 || g.qtd > 256) return Mapa();
                for (uint32_t q = 0; q < g.qtd && !(v & 1); q++) {  // bit 0: enchimento
                    const uint32_t uso = nUsos ? usos[q < (uint32_t)nUsos ? q : nUsos - 1] : menor + q;
                    Campo c;
                    c.id = g.id;
                    c.bit = bits[k] + q * g.tam;
                    c.bits = g.tam;
                    if (uso == 0x10030 && !m.x.bits) m.x = c;
                    else if (uso == 0x10031 && !m.y.bits) m.y = c;
                    else if (uso == 0x10038 && !m.roda.bits) m.roda = c;
                    else if (uso == 0x90001 && !m.botoes.bits) { m.botoes = c; m.botoes.bits = g.tam * g.qtd > 8 ? 8 : g.tam * g.qtd; }
                }
                bits[k] += g.tam * g.qtd;
                nUsos = 0; menor = 0;
                break;
            }
            case 0x90: case 0xB0: case 0xA0: case 0xC0: nUsos = 0; menor = 0; break;
            default: break;
        }
    }
    return m;
}

inline int32_t valor(const Campo& c, bool temId, const uint8_t* d, int n, bool sinal) {
    if (!c.bits) return 0;
    const int de = c.bit + (temId ? 8 : 0);
    if (de + c.bits > n * 8 || (temId && d[0] != c.id)) return 0;
    uint32_t v = 0;
    for (int i = 0; i < c.bits; i++) v |= (uint32_t)(d[(de + i) / 8] >> (de + i) % 8 & 1) << i;
    if (sinal && c.bits < 32 && v >> (c.bits - 1) & 1) v |= ~0u << c.bits;
    return (int32_t)v;
}

// Passa um relatório para o do modo simples com a rodinha: botões, x, y, roda. Falso se não é do mouse.
inline bool simples(const Mapa& m, const uint8_t* d, int n, uint8_t* s) {
    if (n < 1 || (m.temId && d[0] != m.x.id && d[0] != m.roda.id)) return false;
    auto oito = [](int32_t v) { return (uint8_t)(int8_t)(v > 127 ? 127 : v < -127 ? -127 : v); };
    s[0] = (uint8_t)valor(m.botoes, m.temId, d, n, false);
    s[1] = oito(valor(m.x, m.temId, d, n, true));
    s[2] = oito(valor(m.y, m.temId, d, n, true));
    s[3] = oito(valor(m.roda, m.temId, d, n, true));
    return true;
}

}  // namespace hid_mouse

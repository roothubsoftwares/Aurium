// O que ui/texto.cpp usa de ui/fundo.cpp, só com cor lisa: aqui não há papel de parede.
#include "../src/hal/hal.h"
#include "../src/ui/fundo.h"

namespace fundo {

void ler(const Fundo& f, int, int, int w, int h, uint16_t* destino) {
    const uint16_t c = __builtin_bswap16(f.corSolida);  // a ordem de bytes da tela
    for (int i = 0; i < w * h; i++) destino[i] = c;
}

void restaurar(const Fundo& f, int x, int y, int w, int h) { hal::tela().fillRect(x, y, w, h, f.corSolida); }

}  // namespace fundo

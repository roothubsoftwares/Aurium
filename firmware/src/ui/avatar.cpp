// Fotos padrão das contas. Desenhos do DiceBear (https://www.dicebear.com/):
// "Lorelei" de Lisa Wischofsky (CC0 1.0) e "Bottts" de Pablo Stanley (free for personal and
// commercial use). Créditos só no código: a pessoa que usa o aparelho não vê.
#include "avatar.h"

#include <stddef.h>
#include <stdint.h>

#include "../hal/hal.h"

extern const uint8_t avatares[];

namespace avatar {

void desenhar(int n, int cx, int cy, int r) {
    if (n < 0 || n >= QUANTIDADE) n = 0;
    const uint8_t* p = avatares + (size_t)n * TAMANHO * TAMANHO * 2;
    auto& t = hal::tela();
    t.fillCircle(cx, cy, r, (uint16_t)((p[0] << 8) | p[1]));  // o fundo do desenho é liso
    // Linha a linha, direto da flash (RGB565 big-endian), sem buffer na RAM.
    for (int l = 0; l < TAMANHO; l++)
        t.pushImage(cx - TAMANHO / 2, cy - TAMANHO / 2 + l, TAMANHO, 1,
                    (const lgfx::swap565_t*)(p + l * TAMANHO * 2));
}

}  // namespace avatar

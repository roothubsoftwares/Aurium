#include "captura.h"

#include <Arduino.h>
#include <time.h>
#include "../core/drives.h"
#include "../core/relogio.h"
#include "../hal/hal.h"
#include "app_pastas.h"

namespace captura {

namespace cam = app_pastas::caminhos;

bool salvar(char* nome, size_t tam) {
    auto& t = hal::tela();
    const int W = t.width(), H = t.height();
    const uint32_t dados = (uint32_t)W * 3 * H;  // 720 bytes por linha: já é múltiplo de 4
    if (!hal::sdMontado() && drives::cTotal() - drives::cUsado() < dados + 128 * 1024) return false;

    char pasta[120], c[180], base[40];
    cam::documentos(pasta, sizeof(pasta));
    strlcat(pasta, "/prints", sizeof(pasta));
    if (!cam::existe(pasta) && !cam::criarPasta(pasta)) return false;
    if (relogio::acertado()) {
        const time_t agora = time(nullptr);
        struct tm m;
        localtime_r(&agora, &m);
        strftime(base, sizeof(base), "print-%Y%m%d-%H%M%S", &m);
    } else {
        strlcpy(base, "print", sizeof(base));
    }
    for (int i = 1;; i++) {
        if (i == 1) snprintf(nome, tam, "%s.bmp", base);
        else snprintf(nome, tam, "%s-%d.bmp", base, i);
        snprintf(c, sizeof(c), "%s/%s", pasta, nome);
        if (!cam::existe(c)) break;
        if (i > 999) return false;
    }

    constexpr int FAIXA = 9;  // 135 linhas em 15 faixas
    uint16_t* px = (uint16_t*)malloc(W * FAIXA * 2);
    uint8_t* bgr = (uint8_t*)malloc(W * FAIXA * 3);
    File f = px && bgr ? cam::abrir(c, FILE_WRITE) : File();
    bool ok = (bool)f;
    if (ok) {
        uint8_t h[54] = {'B', 'M'};
        auto u32 = [&](int o, uint32_t v) { for (int i = 0; i < 4; i++) h[o + i] = v >> (8 * i); };
        u32(2, sizeof(h) + dados);
        u32(10, sizeof(h));
        u32(14, 40);
        u32(18, W);
        u32(22, H);
        h[26] = 1;
        h[28] = 24;
        u32(34, dados);
        ok = f.write(h, sizeof(h)) == sizeof(h);
    }
    for (int fim = H; ok && fim > 0; fim -= FAIXA) {  // o BMP vai da última linha para a primeira
        const int n = fim < FAIXA ? fim : FAIXA;
        t.readRect(0, fim - n, W, n, px);
        uint8_t* d = bgr;
        for (int y = n - 1; y >= 0; y--)
            for (int x = 0; x < W; x++) {
                const uint16_t p = __builtin_bswap16(px[y * W + x]);
                *d++ = (p & 0x1F) * 255 / 31;
                *d++ = ((p >> 5) & 0x3F) * 255 / 63;
                *d++ = (p >> 11) * 255 / 31;
            }
        ok = f.write(bgr, W * n * 3) == (size_t)(W * n * 3);
    }
    if (f) f.close();
    free(px);
    free(bgr);
    if (!ok) cam::apagarTudo(c);
    return ok;
}

}  // namespace captura

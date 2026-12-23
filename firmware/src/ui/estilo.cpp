#include "estilo.h"

#include <math.h>
#include "../core/config.h"
#include "seletor.h"

namespace estilo {

using texto::Fonte;

int nivel() {
    const int n = config::conta().tamanhoTexto;
    return n > 2 ? 0 : n;
}

namespace {
int ou(int n) { return n < 0 ? nivel() : n; }
}  // namespace

Fonte titulo() {
    static const Fonte F[3] = {Fonte::M14, Fonte::M16, Fonte::R18};  // a R18 é Medium
    return F[nivel()];
}
Fonte info(int n) {
    static const Fonte F[3] = {Fonte::M12, Fonte::M14, Fonte::M16};
    return F[ou(n)];
}
Fonte leitura() {
    static const Fonte F[3] = {Fonte::R12, Fonte::R14, Fonte::R16};
    return F[nivel()];
}
int altInfo(int n) {
    static const uint8_t A[3] = {15, 17, 19};
    return A[ou(n)];
}
int altTitulo() {
    static const uint8_t A[3] = {17, 19, 22};
    return A[nivel()];
}

bool claro(uint16_t c) {
    auto lin = [](float v) { return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); };
    // Acima de 0,245 de luminância, o #333333 contrasta mais que o branco (WCAG).
    return 0.2126f * lin((c >> 11) / 31.0f) + 0.7152f * lin(((c >> 5) & 63) / 63.0f) + 0.0722f * lin((c & 31) / 31.0f) > 0.245f;
}

uint16_t corSeta(uint16_t fundo) { return claro(fundo) ? 0x3186 : 0xFFFF; }

uint16_t misturar(uint16_t de, uint16_t para, int a) {
    const int r = ((de >> 11) * (255 - a) + (para >> 11) * a + 127) / 255;
    const int g = (((de >> 5) & 63) * (255 - a) + ((para >> 5) & 63) * a + 127) / 255;
    const int b = ((de & 31) * (255 - a) + (para & 31) * a + 127) / 255;
    return (uint16_t)(r << 11 | g << 5 | b);
}

// A cor de destaque, legível no modo da conta.
uint16_t destaque() { return seletor::cor(); }

}  // namespace estilo

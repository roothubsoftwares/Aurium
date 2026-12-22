#include <M5Cardputer.h>
#include "camada.h"

namespace {
uint32_t g_fundo = 0;
int g_fonte = 2;
float g_tam = 1;
M5GFX& T() { return M5Cardputer.Display; }
uint32_t c(uint32_t rgb) { return lgfx::color888(rgb >> 16, rgb >> 8, rgb); }
void aplicar(int fonte, float tam) {
    static const lgfx::IFont* const F[] = {&fonts::Font0, &fonts::DejaVu9, &fonts::DejaVu12,
                                           &fonts::DejaVu18, &fonts::DejaVu24, &fonts::DejaVu40};
    T().setFont(F[constrain(fonte, 0, 5)]);
    T().setTextSize(tam);
}
}  // namespace

// O programa acha que a tela começa em 0; aqui tudo desce 15 px, e o que sai da janela é cortado
// pelo clip que o sistema liga antes de abrir o programa.
void cm_limpar(uint32_t cor) { g_fundo = cor; T().fillRect(0, JANELA_Y, JANELA_L, JANELA_A, c(cor)); }
uint32_t cm_fundo() { return g_fundo; }
void cm_ret(int x, int y, int w, int h, int r, uint32_t cor, bool cheio) {
    y += JANELA_Y;
    if (cheio) T().fillRoundRect(x, y, w, h, r, c(cor)); else T().drawRoundRect(x, y, w, h, r, c(cor));
}
void cm_circulo(int x, int y, int r, uint32_t cor, bool cheio) {
    y += JANELA_Y;
    if (cheio) T().fillCircle(x, y, r, c(cor)); else T().drawCircle(x, y, r, c(cor));
}
void cm_linha(int x0, int y0, int x1, int y1, uint32_t cor) {
    T().drawLine(x0, y0 + JANELA_Y, x1, y1 + JANELA_Y, c(cor));
}
void cm_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t cor, bool cheio) {
    y0 += JANELA_Y; y1 += JANELA_Y; y2 += JANELA_Y;
    if (cheio) T().fillTriangle(x0, y0, x1, y1, x2, y2, c(cor)); else T().drawTriangle(x0, y0, x1, y1, x2, y2, c(cor));
}
int cm_texto(int fonte, float tam, int x, int y, uint32_t cor, uint32_t fundo, const char* t) {
    aplicar(fonte, tam);
    const int cx = T().getCursorX(), cy = T().getCursorY();
    T().setTextColor(c(cor), c(fundo));
    const int w = T().drawString(t, x, y + JANELA_Y);
    T().setCursor(cx, cy);
    aplicar(g_fonte, g_tam);
    return w;
}
int cm_altura(int fonte, float tam) {
    aplicar(fonte, tam);
    const int h = T().fontHeight();
    aplicar(g_fonte, g_tam);
    return h;
}
void cm_cursor(int x, int y) { T().setCursor(x, y + JANELA_Y); }
void cm_cor_texto(uint32_t cor, uint32_t fundo) { T().setTextColor(c(cor), c(fundo)); }
void cm_fonte(int fonte, float tam) { g_fonte = fonte; g_tam = tam; aplicar(fonte, tam); }
void cm_print(const char* t) { T().print(t); }
void cm_tom(int hz, int ms) { M5Cardputer.Speaker.tone(hz, ms); }

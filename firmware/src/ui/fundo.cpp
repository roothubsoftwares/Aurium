#include "fundo.h"

#include <Arduino.h>
#include <SD.h>
#include <math.h>
#include "../hal/hal.h"
#include "../core/drives.h"
#include "../recursos/gerado/recursos.h"

namespace fundo {

namespace {

constexpr size_t TAM_RAW = LARGURA * ALTURA * 2;
constexpr int LINHAS_POR_FAIXA = 10;  // 240 x 10 x 2 = 4,8 KB por faixa

const char* const NOITE_SD = "/system/wallpapers/noite.raw";
const char* const ALVORADA_SD = "/system/wallpapers/alvorada.raw";

// Abre o .raw do fundo se ele existir e tiver o tamanho certo.
// Os wallpapers do sistema vêm direto da flash (mais rápido que o cartão e sem depender
// dele, docs/PLANO_ARMAZENAMENTO.md); só a imagem própria da conta é lida de um drive (C:).
File abrirRaw(const Fundo& f) {
    if (!f.caminhoSD || (f.flash && !strncmp(f.caminhoSD, "/system/wallpapers/", 19))) return File();
    if (!drives::montado(f.caminhoSD)) return File();
    File arq = drives::de(f.caminhoSD).open(f.caminhoSD, FILE_READ);
    if (arq && arq.size() != TAM_RAW) {
        Serial.printf("[fundo] %s com tamanho errado (%u)\n", f.caminhoSD, (unsigned)arq.size());
        arq.close();
        return File();
    }
    return arq;
}

void preencherCor(uint16_t* destino, size_t n, uint16_t cor565) {
    uint16_t be = (uint16_t)((cor565 >> 8) | (cor565 << 8));
    for (size_t i = 0; i < n; i++) destino[i] = be;
}

bool limitar(int& x, int& y, int& w, int& h) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LARGURA) w = LARGURA - x;
    if (y + h > ALTURA) h = ALTURA - y;
    return w > 0 && h > 0;
}

}  // namespace

struct Wall { const char* sd; const uint8_t* flash; const uint8_t* mini; size_t tam; };
const Wall WALLS[N_WALLPAPERS] = {
    {ALVORADA_SD, wallpaper_alvorada, mini_alvorada, 0},
    {NOITE_SD, wallpaper_noite, mini_noite, 0},
    {"/system/wallpapers/dia.raw", wallpaper_dia, mini_dia, 0},
    {"/system/wallpapers/dourado.raw", wallpaper_dourado, mini_dourado, 0},
    {"/system/wallpapers/nevoa.raw", wallpaper_nevoa, mini_nevoa, 0},
    {"/system/wallpapers/aurora.raw", wallpaper_aurora, mini_aurora, 0},
};

Fundo wallpaper(int i) {
    if (i < 0 || i >= N_WALLPAPERS) i = 0;
    Fundo f;
    f.caminhoSD = WALLS[i].sd;
    f.flash = WALLS[i].flash;
    return f;
}

const uint8_t* miniatura(int i) { return WALLS[i < 0 || i >= N_WALLPAPERS ? 0 : i].mini; }

void caminhoProprio(const char* idConta, bool bloqueio, char* buf, int tam) {
    snprintf(buf, tam, "/usuarios/%s/config/%s.raw", idConta ? idConta : "",
             bloqueio ? "fundo_bloqueio" : "fundo_area");
}

Fundo daConta(int32_t pref, bool bloqueio, const char* idConta) {
    const Fundo padrao = bloqueio ? bloqueioPadrao() : areaDeTrabalhoPadrao();
    if (pref >= 0) return Fundo::cor((uint16_t)pref);
    const int img = imagemDaPref(pref);
    if (img >= 0) return wallpaper(img);
    if (pref == PREF_PROPRIA && idConta && *idConta) {
        // Um buffer para cada tipo: o Fundo guarda só o ponteiro. Se o arquivo faltar, as
        // linhas vêm do padrão da flash.
        static char area[64], bloq[64];
        char* b = bloqueio ? bloq : area;
        caminhoProprio(idConta, bloqueio, b, sizeof(area));
        Fundo f = padrao;
        f.caminhoSD = b;
        return f;
    }
    return padrao;
}

Fundo bloqueioPadrao() { return wallpaper(1); }
Fundo areaDeTrabalhoPadrao() { return wallpaper(0); }

void instalarPadroes() {
    // Desde 2026-12-20 os wallpapers padrão são lidos da flash: as cópias antigas do cartão
    // (/system/wallpapers/*.raw) não são mais usadas nem atualizadas.
}

// Escurece as linhas que caem no gradiente (big-endian, como na tela).
int inicioGradiente(const Fundo& f) { return ALTURA - f.gradAltura; }

void aplicarGradiente(const Fundo& f, int y, int w, int h, uint16_t* buf) {
    const int y0 = inicioGradiente(f);
    for (int l = 0; l < h; l++) {
        const int yy = y + l - y0;
        if (yy < 0) continue;
        // 0 em cima e gradMax (em 1/256) em baixo.
        const int k = 256 - (f.gradMax * (yy + 1)) / f.gradAltura;
        uint16_t* p = buf + (size_t)l * w;
        for (int i = 0; i < w; i++) {
            const uint16_t v = (uint16_t)(p[i] << 8 | p[i] >> 8);
            const int r = ((v >> 11) * k) >> 8, g = (((v >> 5) & 63) * k) >> 8, b = ((v & 31) * k) >> 8;
            const uint16_t n = (uint16_t)(r << 11 | g << 5 | b);
            p[i] = (uint16_t)(n << 8 | n >> 8);
        }
    }
}

// As placas da barra e do dock (área de trabalho).
void aplicarMesa(const Fundo& f, int x, int y, int w, int h, uint16_t* buf) {
    constexpr int OPACO = 77;  // 30%, em 1/256
    // Quanto cobre cada pixel do canto de raio 4 (o resto do quadro é inteiro).
    static const uint8_t CANTO[4][4] = {{0, 15, 53, 74}, {15, 74, 77, 77}, {53, 77, 77, 77}, {74, 77, 77, 77}};
    for (int l = 0; l < h; l++) {
        const int yy = y + l;
        const bool barra = yy < f.barraAltura;
        const int dy = yy - DOCK_Y;
        if (!barra && (!f.dockL || dy < 0 || dy >= DOCK_ALTURA)) continue;
        const int alvo = (barra ? f.barraClara : f.dockClaro) ? 1 : 0;
        const int cl = dy < DOCK_ALTURA / 2 ? dy : DOCK_ALTURA - 1 - dy;
        uint16_t* p = buf + (size_t)l * w;
        for (int i = 0; i < w; i++) {
            int k = OPACO;
            if (!barra) {
                const int dx = x + i - f.dockX;
                if (dx < 0 || dx >= f.dockL) continue;
                const int cc = dx < f.dockL / 2 ? dx : f.dockL - 1 - dx;
                if (cl < 4 && cc < 4) k = CANTO[cl][cc];
            }
            const uint16_t v = (uint16_t)(p[i] << 8 | p[i] >> 8);
            int r = v >> 11, g = (v >> 5) & 63, b = v & 31;
            r += ((alvo * 31 - r) * k) / 256;
            g += ((alvo * 63 - g) * k) / 256;
            b += ((alvo * 31 - b) * k) / 256;
            const uint16_t n = (uint16_t)(r << 11 | g << 5 | b);
            p[i] = (uint16_t)(n << 8 | n >> 8);
        }
    }
}

void lerSemGradiente(const Fundo& f, int x, int y, int w, int h, uint16_t* destino);

// O gradiente ou as placas mudam alguma coisa entre estas linhas?
bool temEfeito(const Fundo& f, int y, int h) {
    return (f.gradiente && y + h > inicioGradiente(f)) ||
           (f.barraAltura && (y < f.barraAltura || (f.dockL && y + h > DOCK_Y && y < DOCK_Y + DOCK_ALTURA)));
}

void ler(const Fundo& f, int x, int y, int w, int h, uint16_t* destino) {
    lerSemGradiente(f, x, y, w, h, destino);
    if (f.gradiente && y + h > inicioGradiente(f)) aplicarGradiente(f, y, w, h, destino);
    if (f.barraAltura) aplicarMesa(f, x, y, w, h, destino);
}

void lerSemGradiente(const Fundo& f, int x, int y, int w, int h, uint16_t* destino) {
    if (f.solido) { preencherCor(destino, (size_t)w * h, f.corSolida); return; }
    File arq = abrirRaw(f);
    for (int l = 0; l < h; l++) {
        uint16_t* linha = destino + (size_t)l * w;
        size_t off = ((size_t)(y + l) * LARGURA + x) * 2;
        if (arq) {
            arq.seek(off);
            if (arq.read((uint8_t*)linha, w * 2) == (size_t)w * 2) continue;
        }
        if (f.flash) memcpy(linha, f.flash + off, w * 2);
        else preencherCor(linha, w, 0);
    }
    if (arq) arq.close();
}

void restaurar(const Fundo& f, int x, int y, int w, int h) {
    if (!limitar(x, y, w, h)) return;
    auto& t = hal::tela();
    const bool comEfeito = temEfeito(f, y, h);
    if (f.solido && !comEfeito) { t.fillRect(x, y, w, h, f.corSolida); return; }

    File arq = f.solido ? File() : abrirRaw(f);
    if (!arq && f.flash && !comEfeito) {
        // Direto da flash, linha a linha: não precisa de buffer.
        t.startWrite();
        for (int l = 0; l < h; l++) {
            size_t off = ((size_t)(y + l) * LARGURA + x) * 2;
            t.pushImage(x, y + l, w, 1, (const lgfx::swap565_t*)(f.flash + off));
        }
        t.endWrite();
        return;
    }
    if (arq) arq.close();

    int linhas = LINHAS_POR_FAIXA * LARGURA / w;
    if (linhas > h) linhas = h;
    if (linhas < 1) linhas = 1;
    uint16_t* buf = (uint16_t*)malloc((size_t)w * linhas * 2);
    if (!buf) { t.fillRect(x, y, w, h, 0); return; }
    for (int l = 0; l < h; l += linhas) {
        int n = (h - l < linhas) ? h - l : linhas;
        ler(f, x, y + l, w, n, buf);
        t.pushImage(x, y + l, w, n, (const lgfx::swap565_t*)buf);
    }
    free(buf);
}

void desenhar(const Fundo& f) { restaurar(f, 0, 0, LARGURA, ALTURA); }

namespace {
// A faixa de y0 a y1 é clara? (a luminância média, medida em 1 de cada 3 linhas)
bool faixaClara(const Fundo& f, int y0, int y1) {
    float lin[64];
    for (int i = 0; i < 64; i++) {
        const float v = i / 63.0f;
        lin[i] = v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
    }
    uint16_t linha[LARGURA];
    float soma = 0;
    int n = 0;
    for (int y = y0; y < y1; y += 3) {
        lerSemGradiente(f, 0, y, LARGURA, 1, linha);
        for (int x = 0; x < LARGURA; x += 2, n++) {
            const uint16_t v = (uint16_t)(linha[x] << 8 | linha[x] >> 8);
            soma += 0.2126f * lin[(v >> 11) * 63 / 31] + 0.7152f * lin[(v >> 5) & 63] + 0.0722f * lin[(v & 31) * 63 / 31];
        }
    }
    return soma / n > 0.245f;  // a partir daí o #333333 contrasta mais que o branco
}
}  // namespace

void medirMesa(Fundo& f, int barraAltura) {
    f.barraAltura = barraAltura;
    f.barraClara = faixaClara(f, 0, barraAltura);
    f.dockClaro = faixaClara(f, 85, DOCK_Y + DOCK_ALTURA);  // o nome do app em foco e o dock
}

}  // namespace fundo

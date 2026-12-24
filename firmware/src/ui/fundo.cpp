#include "fundo.h"

#include <Arduino.h>
#include <SD.h>
#include <math.h>
#include "../hal/hal.h"
#include "../core/config.h"
#include "../core/drives.h"
#include "../core/pacotes.h"
#include "../recursos/gerado/recursos.h"

namespace fundo {

namespace {

constexpr size_t TAM_RAW = LARGURA * ALTURA * 2;
constexpr int LINHAS_POR_FAIXA = 10;  // 240 x 10 x 2 = 4,8 KB por faixa

const char* const ALVORADA_SD = "/system/wallpapers/alvorada.raw";

// Abre o .raw do fundo se ele existir e tiver o tamanho certo.
// O padrão vem direto da flash; os outros do sistema, do cartão, e a imagem própria
// da conta, do C:.
File abrirRaw(const Fundo& f) {
    if (!f.caminhoSD || !drives::montado(f.caminhoSD)) return File();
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

struct Wall { const char* sd; const uint8_t* flash; };
const Wall WALLS[N_WALLPAPERS] = {
    {ALVORADA_SD, wallpaper_alvorada},
    {"/system/wallpapers/noite.raw", nullptr},
    {"/system/wallpapers/dia.raw", nullptr},
    {"/system/wallpapers/dourado.raw", nullptr},
    {"/system/wallpapers/nevoa.raw", nullptr},
    {"/system/wallpapers/aurora.raw", nullptr},
};

Fundo wallpaper(int i) {
    if (i < 0 || i >= N_WALLPAPERS) i = 0;
    Fundo f;
    // Os que não ficam no firmware vêm do cartão; sem o arquivo, aparece o padrão.
    if (!WALLS[i].flash && !falta(i)) f.caminhoSD = WALLS[i].sd;
    f.flash = WALLS[i].flash ? WALLS[i].flash : WALLS[0].flash;
    return f;
}

bool falta(int i) { return i >= 0 && i < N_WALLPAPERS && !WALLS[i].flash && !drives::existe(WALLS[i].sd); }
const char* caminho(int i) { return i >= 0 && i < N_WALLPAPERS ? WALLS[i].sd : nullptr; }

void caminhoPapel(const char* id, char* buf, int tam) { snprintf(buf, tam, "/system/wallpapers/%s.raw", id); }

int numero(const char* id) {
    char c[56];
    caminhoPapel(id, c, sizeof(c));
    for (int i = 0; i < N_WALLPAPERS; i++)
        if (!strcmp(WALLS[i].sd, c)) return i;
    return -1;
}

int listarPapeis(char (*ids)[TAM_ID], int max) {
    if (!hal::sdMontado()) return 0;
    File d = SD.open("/system/wallpapers");
    int n = 0;
    if (d && d.isDirectory()) {
        for (File f = d.openNextFile(); f && n < max; f = d.openNextFile()) {
            const char* nome = f.name();
            const int t = (int)strlen(nome) - 4;
            if (f.isDirectory() || f.size() != TAM_RAW || t < 1 || t >= TAM_ID || strcmp(nome + t, ".raw") || nome[0] == '.') continue;
            char id[TAM_ID];
            snprintf(id, sizeof(id), "%.*s", t, nome);
            if (numero(id) == 0) continue;  // uma cópia antiga do padrão
            int k = n++;
            for (; k > 0 && strcmp(ids[k - 1], id) > 0; k--) memcpy(ids[k], ids[k - 1], TAM_ID);
            memcpy(ids[k], id, TAM_ID);
        }
    }
    if (d) d.close();
    return n;
}

namespace {
// A conta deixa de usar a imagem própria: volta o padrão e o arquivo sai do C:.
void soltarPropria(bool bloqueio) {
    config::Conta& c = config::conta();
    (bloqueio ? c.fundoBloqueio : c.fundoArea) = config::COR_PADRAO;
    (bloqueio ? c.papelBloqueio : c.papelArea)[0] = 0;
    char p[64];
    caminhoProprio(config::idConta(), bloqueio, p, sizeof(p));
    if (drives::existe(p)) drives::de(p).remove(p);
}
}  // namespace

bool apagarPapel(const char* id) {
    char p[56];
    caminhoPapel(id, p, sizeof(p));
    const int s = numero(id);
    if (s == 0 || !drives::existe(p) || !SD.remove(p)) return false;
    pacotes::marcarApagado(p, true);
    config::Conta& c = config::conta();
    for (const bool b : {false, true}) {
        int32_t& pref = b ? c.fundoBloqueio : c.fundoArea;
        if (s > 0 && imagemDaPref(pref) == s) pref = config::COR_PADRAO;
        else if (pref == PREF_PROPRIA && !strcmp(b ? c.papelBloqueio : c.papelArea, id)) soltarPropria(b);
    }
    config::salvarConta();
    Serial.printf("[fundo] %s apagado\n", id);
    return true;
}

bool usarPapel(const char* id, bool bloqueio) {
    config::Conta& c = config::conta();
    const int s = numero(id);
    if (s >= 0) {
        soltarPropria(bloqueio);
        (bloqueio ? c.fundoBloqueio : c.fundoArea) = prefImagem(s);
    } else {
        char origem[56], destino[64];
        caminhoPapel(id, origem, sizeof(origem));
        caminhoProprio(config::idConta(), bloqueio, destino, sizeof(destino));
        if (drives::existe(destino)) drives::de(destino).remove(destino);
        if (!drives::copiar(origem, destino)) {
            soltarPropria(bloqueio);  // uma cópia pela metade não serve de fundo
            config::salvarConta();
            return false;
        }
        (bloqueio ? c.fundoBloqueio : c.fundoArea) = PREF_PROPRIA;
        strlcpy(bloqueio ? c.papelBloqueio : c.papelArea, id, TAM_ID);
    }
    config::salvarConta();
    return true;
}

void miniatura(const Fundo& f, uint16_t* destino) {
    uint16_t linha[LARGURA];
    File arq = f.solido ? File() : abrirRaw(f);
    for (int y = 0; y < MINI_A; y++) {
        const size_t off = (size_t)((y * 2 + 1) * ALTURA / (MINI_A * 2)) * LARGURA * 2;
        if (!(arq && arq.seek(off) && arq.read((uint8_t*)linha, sizeof(linha)) == sizeof(linha))) {
            if (f.flash) memcpy(linha, f.flash + off, sizeof(linha));
            else preencherCor(linha, LARGURA, f.corSolida);
        }
        for (int x = 0; x < MINI_L; x++) {  // a média dos pixels que viram um só
            const int a = x * LARGURA / MINI_L, b = (x + 1) * LARGURA / MINI_L;
            int r = 0, g = 0, az = 0;
            for (int i = a; i < b; i++) {
                const uint16_t v = __builtin_bswap16(linha[i]);
                r += v >> 11; g += (v >> 5) & 63; az += v & 31;
            }
            *destino++ = __builtin_bswap16((uint16_t)(r / (b - a) << 11 | g / (b - a) << 5 | az / (b - a)));
        }
    }
    if (arq) arq.close();
}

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

// Sem o cartão, o mesmo da área de trabalho (wallpaper() já cai para ele).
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

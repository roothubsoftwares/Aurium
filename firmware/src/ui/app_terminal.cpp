#include "app_terminal.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <M5GFX.h>
#include <memory>
#include <new>
#include "../core/apps.h"
#include "../core/arquivos.h"
#include "../core/config.h"
#include "../core/drives.h"
#include "../core/idioma.h"
#include "../core/shell.h"
#include "../core/sistema.h"
#include "../core/tarefas.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "app_pastas.h"
#include "app_instalador.h"
#include "barra.h"
#include "ponteiro.h"
#include "campo.h"
#include "texto.h"

namespace app_terminal {

namespace {

using teclado::Tecla;
using teclado::Tipo;
using texto::Fonte;
namespace cam = app_pastas::caminhos;

const char* L(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

// --- Cores (protótipo de 2026-12-21): fundo #000000, caminho #0FCBFF, o resto do Ubuntu --
constexpr uint16_t rgb(uint32_t c) {
    return (uint16_t)((((c >> 19) & 0x1F) << 11) | (((c >> 10) & 0x3F) << 5) | ((c >> 3) & 0x1F));
}
constexpr uint16_t COR_FUNDO = rgb(0x000000);
enum Cor : uint8_t { Branco, Verde, Azul, Vermelho, Amarelo, Cinza, Ciano, N_CORES };
const uint16_t PALETA[N_CORES] = {rgb(0xFFFFFF), rgb(0x8AE234), rgb(0x0FCBFF), rgb(0xEF2929),
                                  rgb(0xFCE94F), rgb(0xD3D7CF), rgb(0x34E2E2)};
constexpr uint8_t NEGRITO = 0x80, SELECAO = 0x40;

// --- Grade de texto ---------------------------------------------------------------------
// Ubuntu Mono 12: 6 px por caractere, 39 colunas a partir de x = 2. As linhas vão de y = 15
// (embaixo da barra) até o fim da tela.
constexpr int X0 = 2, Y0 = 15, CW = 6, COLS = 39;
constexpr int MAX_LINHAS = 150;  // o que dá para rolar para cima
int LH = 13, ROWS = 9;

// Os caracteres ficam em Latin-1 (a fonte tem ASCII e Latin-1); 0x80 a 0x82 são •, … e −.
struct Linha {
    char c[COLS];
    uint8_t a[COLS];  // cor (Cor) e NEGRITO
    uint8_t n;
};
Linha* g_l = nullptr;
int g_ini = 0, g_qtd = 0;
bool g_fimLinha = true;  // o próximo caractere começa uma linha nova
int g_rolagem = 0;       // linhas roladas para cima (0 = no fim)
LGFX_Sprite* g_spr = nullptr;

Linha& linha(int i) { return g_l[(g_ini + i) % MAX_LINHAS]; }
void novaLinha() {
    if (g_qtd < MAX_LINHAS) g_qtd++;
    else g_ini = (g_ini + 1) % MAX_LINHAS;
    linha(g_qtd - 1).n = 0;
}
void limparTela() {
    g_ini = g_qtd = 0;
    g_fimLinha = true;
    g_rolagem = 0;
}

// A saída dos comandos: entende UTF-8, \n, \t e as cores ANSI mais comuns ("\033[1;34m").
class Escritor : public Print {
public:
    uint8_t attr = Branco;
    void put(uint8_t c) {
        if (g_fimLinha || !g_qtd) { novaLinha(); g_fimLinha = false; }
        Linha* l = &linha(g_qtd - 1);
        if (l->n >= COLS) { novaLinha(); l = &linha(g_qtd - 1); }
        l->c[l->n] = (char)c;
        l->a[l->n] = attr;
        l->n++;
    }
    void quebra() {
        if (g_fimLinha && g_qtd) { novaLinha(); return; }  // linha vazia
        if (!g_qtd) novaLinha();
        g_fimLinha = true;
    }
    void garantirQuebra() {
        if (!g_fimLinha) g_fimLinha = true;
    }
    size_t write(uint8_t b) override {
        if (m_esc == 1) { m_esc = b == '[' ? 2 : 0; m_n = 0; return 1; }
        if (m_esc == 2) {
            if ((b >= '0' && b <= '9') || b == ';') {
                if (m_n < (int)sizeof(m_buf) - 1) m_buf[m_n++] = (char)b;
            } else {
                m_buf[m_n] = 0;
                if (b == 'm') sgr();
                m_esc = 0;
            }
            return 1;
        }
        if (m_falta) {
            if ((b & 0xC0) != 0x80) { m_falta = 0; return write(b); }
            m_cp = (m_cp << 6) | (b & 0x3F);
            if (--m_falta == 0) codigo(m_cp);
            return 1;
        }
        if (b == 0x1B) { m_esc = 1; return 1; }
        if (b == '\n') { quebra(); return 1; }
        if (b == '\r') return 1;
        if (b == '\t') {
            do put(' ');
            while (g_qtd && linha(g_qtd - 1).n % 8 && linha(g_qtd - 1).n < COLS);
            return 1;
        }
        if (b < 0x20) return 1;
        if (b < 0x80) { put(b); return 1; }
        if ((b & 0xE0) == 0xC0) { m_cp = b & 0x1F; m_falta = 1; }
        else if ((b & 0xF0) == 0xE0) { m_cp = b & 0x0F; m_falta = 2; }
        else if ((b & 0xF8) == 0xF0) { m_cp = b & 0x07; m_falta = 3; }
        else put('?');
        return 1;
    }
    using Print::write;

private:
    void codigo(uint32_t cp) {
        if (cp >= 0xA0 && cp <= 0xFF) put((uint8_t)cp);
        else if (cp == 0x2022) put(0x80);
        else if (cp == 0x2026) put(0x81);
        else if (cp == 0x2212) put(0x82);
        else put('?');
    }
    void sgr() {
        const char* p = m_buf;
        if (!*p) { attr = Branco; return; }
        while (*p) {
            const int v = atoi(p);
            if (v == 0) attr = Branco;
            else if (v == 1) attr |= NEGRITO;
            else if (v == 22) attr &= ~NEGRITO;
            else {
                uint8_t c = 0xFF;
                switch (v) {
                    case 31: case 91: case 35: case 95: c = Vermelho; break;
                    case 32: case 92: c = Verde; break;
                    case 33: case 93: c = Amarelo; break;
                    case 34: case 94: c = Azul; break;
                    case 36: case 96: c = Ciano; break;
                    case 37: case 97: case 39: c = Branco; break;
                    case 90: c = Cinza; break;
                }
                if (c != 0xFF) attr = (attr & NEGRITO) | c;
            }
            while (*p && *p != ';') p++;
            if (*p) p++;
        }
    }
    int m_esc = 0, m_n = 0, m_falta = 0;
    uint32_t m_cp = 0;
    char m_buf[16];
};
Escritor g_out;

// --- Caminhos -----------------------------------------------------------------------------
// No Terminal: "/" tem os dois discos, "/int" (memória interna) e "/sd" (cartão). Na janela de
// pastas (app_pastas::caminhos), o cartão é "/..." e a memória interna "/.c/...".
constexpr size_t TAM_CAM = 160;
char g_cwd[TAM_CAM] = "/";
char g_home[TAM_CAM] = "/";

void janelaParaVirtual(const char* j, char* out, size_t tam) {
    if (!strncmp(j, "/.c", 3) && (j[3] == 0 || j[3] == '/')) snprintf(out, tam, "/int%s", j + 3);
    else snprintf(out, tam, "/sd%s", strcmp(j, "/") ? j : "");
}

// "" = a raiz do Terminal (os dois discos). false = fora dos discos.
bool paraJanela(const char* v, char* out, size_t tam) {
    if (!strcmp(v, "/")) { out[0] = 0; return true; }
    if (!strncmp(v, "/int", 4) && (!v[4] || v[4] == '/')) snprintf(out, tam, "/.c%s", v + 4);
    else if (!strncmp(v, "/sd", 3) && (!v[3] || v[3] == '/')) snprintf(out, tam, "%s", v[3] ? v + 3 : "/");
    else return false;
    return true;
}

// Junta o argumento ao diretório atual e resolve ".", ".." e "~". "C:\..." e "D:/..."
// (os nomes antigos) ainda levam ao disco certo.
bool resolver(const char* arg, char* out, size_t tam) {
    char tmp[TAM_CAM * 2];
    if (!arg || !*arg) arg = "~";
    char a[TAM_CAM];
    strlcpy(a, arg, sizeof(a));
    for (char* p = a; *p; p++)
        if (*p == '\\') *p = '/';
    if (a[0] == '~') snprintf(tmp, sizeof(tmp), "%s/%s", g_home, a + 1);
    else if ((a[0] == 'c' || a[0] == 'C' || a[0] == 'd' || a[0] == 'D') && a[1] == ':')
        snprintf(tmp, sizeof(tmp), "/%s/%s", tolower(a[0]) == 'c' ? "int" : "sd", a + 2);
    else if (a[0] == '/') strlcpy(tmp, a, sizeof(tmp));
    else snprintf(tmp, sizeof(tmp), "%s/%s", g_cwd, a);
    // Monta de novo, parte por parte.
    char res[TAM_CAM] = "";
    size_t n = 0;
    char* salvo = nullptr;
    for (char* parte = strtok_r(tmp, "/", &salvo); parte; parte = strtok_r(nullptr, "/", &salvo)) {
        if (!strcmp(parte, ".")) continue;
        if (!strcmp(parte, "..")) {
            char* b = strrchr(res, '/');
            if (b) { *b = 0; n = b - res; }
            continue;
        }
        const size_t k = strlen(parte);
        if (n + 1 + k >= sizeof(res)) return false;
        res[n++] = '/';
        memcpy(res + n, parte, k);
        n += k;
        res[n] = 0;
    }
    strlcpy(out, n ? res : "/", tam);
    return true;
}

// Como o caminho aparece no prompt: "~" e o que vem depois, ou o caminho inteiro.
void mostrado(const char* v, char* out, size_t tam) {
    const size_t h = strlen(g_home);
    if (!strncmp(v, g_home, h) && (v[h] == 0 || v[h] == '/')) snprintf(out, tam, "~%s", v + h);
    else strlcpy(out, v, tam);
}

const char* nomeBase(const char* c) {
    const char* b = strrchr(c, '/');
    return b ? b + 1 : c;
}

// O item existe, a conta o vê e (se pasta) é uma pasta. j = o caminho da janela.
enum class Tipo2 { Nada, Arquivo, Pasta };
Tipo2 tipoDe(const char* v, char* j, size_t tj) {
    if (!paraJanela(v, j, tj)) return Tipo2::Nada;
    if (!j[0]) return Tipo2::Pasta;  // a raiz
    if (!cam::montado(j) || !cam::caminhoVisivel(j) || !cam::existe(j)) return Tipo2::Nada;
    File f = cam::abrir(j, FILE_READ);
    if (!f) return Tipo2::Nada;
    const bool pasta = f.isDirectory();
    f.close();
    return pasta ? Tipo2::Pasta : Tipo2::Arquivo;
}

// A pasta dos Documentos, a raiz de um disco e "/usuarios" não se apagam nem se movem.
bool protegido(const char* j) {
    if (!strcmp(j, "/") || !strcmp(j, "/.c")) return true;
    const char* p = !strncmp(j, "/.c", 3) ? j + 3 : j;
    if (!strcmp(p, "/usuarios")) return true;
    if (strncmp(p, "/usuarios/", 10)) return false;
    const char* b = strchr(p + 10, '/');
    return !b || !strcmp(b, "/documentos");
}

void erro(const char* cmd, const char* msg, const char* item = nullptr) {
    g_out.attr = Vermelho;
    if (item) g_out.printf("%s: %s: %s\n", cmd, item, msg);
    else g_out.printf("%s: %s\n", cmd, msg);
    g_out.attr = Branco;
}
const char* T_NAO_EXISTE() { return L("não existe", "no such file or directory", "no existe"); }
const char* T_SEM_PERMISSAO() { return L("sem permissão", "permission denied", "permiso denegado"); }

// --- Prompt e linha de comando ----------------------------------------------------------
constexpr int MAX_ENTRADA = 120;
char g_in[MAX_ENTRADA + 1] = "";
int g_inN = 0, g_cur = 0;
bool g_tudo = false;  // Ctrl + A: a linha está selecionada
constexpr int MAX_PROMPT = 96;
char g_pc[MAX_PROMPT];
uint8_t g_pa[MAX_PROMPT];
int g_pn = 0;

// O nome do equipamento (Configurações → Sistema → Sobre o dispositivo), como um hostname do
// Linux: os espaços viram "-".
void nomeHost(char* out, size_t tam) {
    strlcpy(out, config::aparelho().nome[0] ? config::aparelho().nome : "M5", tam);
    for (char* p = out; *p; p++)
        if (*p == ' ') *p = '-';
}

void montarPrompt() {
    g_pn = 0;
    auto add = [](const char* s, uint8_t a) {  // UTF-8 → Latin-1 (a grade guarda um byte por letra)
        for (; *s && g_pn < MAX_PROMPT - 2; s++) {
            uint8_t c = (uint8_t)*s;
            if ((c & 0xE0) == 0xC0 && ((uint8_t)s[1] & 0xC0) == 0x80) { c = (uint8_t)(((c & 0x1F) << 6) | (s[1] & 0x3F)); s++; }
            else if (c >= 0x80) { while (((uint8_t)s[1] & 0xC0) == 0x80) s++; c = '?'; }
            g_pc[g_pn] = (char)c;
            g_pa[g_pn++] = a;
        }
    };
    char host[24], quem[56];
    nomeHost(host, sizeof(host));
    snprintf(quem, sizeof(quem), "%s@%s", config::idConta(), host);
    add(quem, Verde | NEGRITO);
    add(":", Branco);
    char m[TAM_CAM];
    mostrado(g_cwd, m, sizeof(m));
    add(m, Azul | NEGRITO);
    add("$ ", Branco);
}

int linhasEntrada() { return (g_pn + g_inN) / COLS + 1; }  // o cursor pode ficar depois do fim

// Histórico (só na RAM; volta ao minimizar pelo state.json).
constexpr int MAX_HIST = 16;
char g_hist[MAX_HIST][MAX_ENTRADA + 1];
int g_nHist = 0, g_posHist = -1;
char g_rascunho[MAX_ENTRADA + 1];

void guardarHistorico(const char* s) {
    if (!*s || (g_nHist && !strcmp(g_hist[g_nHist - 1], s))) return;
    if (g_nHist == MAX_HIST) {
        memmove(g_hist[0], g_hist[1], sizeof(g_hist[0]) * (MAX_HIST - 1));
        g_nHist--;
    }
    strlcpy(g_hist[g_nHist++], s, sizeof(g_hist[0]));
}

// --- Desenho ------------------------------------------------------------------------------
bool g_cursorAceso = true;
bool g_sair = false;
bool g_minimizar = false;  // o Instalador aberto pelo install foi minimizado: o Terminal vai junto

// Foco (2026-12-21): na linha de comando ou nos botões da barra (Minimizar e Fechar). Fn + ▲
// passa do comando mais antigo do histórico para o Minimizar.
enum class Zona : uint8_t { Linha, Minimizar, Fechar };
Zona g_zona = Zona::Linha;
void focarZona(Zona z) {
    g_zona = z;
    barra::Foco f;
    f.item = z == Zona::Minimizar ? barra::Item::Minimizar : z == Zona::Fechar ? barra::Item::Fechar : barra::Item::Nenhum;
    barra::definirFoco(f);
}
uint32_t g_piscou = 0;

int utf8De(uint8_t c, char* o) {
    if (c < 0x80) { o[0] = (char)c; return 1; }
    if (c == 0x80) { memcpy(o, "\xE2\x80\xA2", 3); return 3; }
    if (c == 0x81) { memcpy(o, "\xE2\x80\xA6", 3); return 3; }
    if (c == 0x82) { memcpy(o, "\xE2\x88\x92", 3); return 3; }
    if (c < 0xA0) { o[0] = '?'; return 1; }
    o[0] = (char)(0xC0 | (c >> 6));
    o[1] = (char)(0x80 | (c & 0x3F));
    return 2;
}

// O que o mouse selecionou: do primeiro ao último caractere, contados desde a primeira linha.
int g_selDe = -1, g_selAte = -1;
bool selecionou() { return g_selDe >= 0; }

// 'quem': a linha, contada desde a primeira (-1: nenhuma).
void desenharCelulas(int y, const char* c, const uint8_t* a, int n, int cursor, int quem = -1) {
    if (!g_spr) return;
    uint8_t marcado[COLS];
    if (selecionou() && quem >= 0 && n > 0 && g_selDe < quem * COLS + n && g_selAte >= quem * COLS) {
        for (int i = 0; i < n; i++) {
            const int k = quem * COLS + i;
            marcado[i] = k >= g_selDe && k <= g_selAte ? a[i] | SELECAO : a[i];
        }
        a = marcado;
    }
    g_spr->fillScreen(COR_FUNDO);
    g_spr->setTextDatum(top_left);
    for (int i = 0; i < n;) {
        int j = i;
        while (j < n && a[j] == a[i]) j++;
        char buf[COLS * 3 + 1];
        int k = 0;
        for (int t = i; t < j; t++) k += utf8De((uint8_t)c[t], buf + k);
        buf[k] = 0;
        g_spr->setFont(texto::fonte(a[i] & NEGRITO ? Fonte::UB12 : Fonte::U12));
        const uint16_t corLetra = PALETA[a[i] & 0x3F];
        if (a[i] & SELECAO) g_spr->fillRect(X0 + i * CW, 0, (j - i) * CW, LH, corLetra);
        g_spr->setTextColor(a[i] & SELECAO ? COR_FUNDO : corLetra);
        g_spr->drawString(buf, X0 + i * CW, 0);
        i = j;
    }
    if (cursor >= 0 && g_cursorAceso) {  // cursor de bloco, como no Ubuntu
        g_spr->fillRect(X0 + cursor * CW, 0, CW, LH, PALETA[Branco]);
        if (cursor < n && c[cursor] != ' ') {
            char buf[4];
            buf[utf8De((uint8_t)c[cursor], buf)] = 0;
            g_spr->setFont(texto::fonte(a[cursor] & NEGRITO ? Fonte::UB12 : Fonte::U12));
            g_spr->setTextColor(COR_FUNDO);
            g_spr->drawString(buf, X0 + cursor * CW, 0);
        }
    }
    g_spr->pushSprite(0, y);
}

// Linha r da entrada (prompt + o que foi digitado), com o cursor se ele estiver nela.
void desenharEntrada(int y, int r) {
    char c[COLS];
    uint8_t a[COLS];
    int n = 0;
    const int total = g_pn + g_inN;
    for (int i = r * COLS; i < total && n < COLS; i++, n++) {
        if (i < g_pn) { c[n] = g_pc[i]; a[n] = g_pa[i]; }
        else { c[n] = g_in[i - g_pn]; a[n] = g_tudo ? (uint8_t)(Branco | SELECAO) : (uint8_t)Branco; }
    }
    const int pc = g_pn + g_cur;
    const int cursor = g_rolagem == 0 && g_zona == Zona::Linha && pc / COLS == r ? pc % COLS : -1;
    desenharCelulas(y, c, a, n, cursor, g_qtd + r);
}

int totalLinhas() { return g_qtd + linhasEntrada(); }
int primeiraLinha() {
    const int t = totalLinhas();
    const int p = t - g_rolagem - ROWS;
    return p < 0 ? 0 : p;
}

void desenhar() {
    const int topo = primeiraLinha(), total = totalLinhas();
    for (int r = 0; r < ROWS; r++) {
        const int i = topo + r, y = Y0 + r * LH;
        if (i < g_qtd) desenharCelulas(y, linha(i).c, linha(i).a, linha(i).n, -1, i);
        else if (i < total) desenharEntrada(y, i - g_qtd);
        else desenharCelulas(y, nullptr, nullptr, 0, -1);
    }
    // O que sobra embaixo da última linha.
    const int fim = Y0 + ROWS * LH;
    if (fim < 135) hal::tela().fillRect(0, fim, 240, 135 - fim, COR_FUNDO);
    alvo::rodaComShift(2, Y0 + 2);
}

// Só a linha do cursor (o pisca-pisca).
void desenharCursor() {
    if (g_rolagem) return;
    const int r = g_qtd + (g_pn + g_cur) / COLS - primeiraLinha();
    if (r >= 0 && r < ROWS) desenharEntrada(Y0 + r * LH, (g_pn + g_cur) / COLS);
    alvo::rodaComShift(2, Y0 + 2);
}

// --- Comandos -----------------------------------------------------------------------------
constexpr int MAX_ARGS = 10;

struct Item {
    char nome[64];
    bool pasta;
    uint32_t tam;
};

int compararItens(const void* a, const void* b) {
    return strcasecmp(((const Item*)a)->nome, ((const Item*)b)->nome);
}

int larguraUtf8(const char* s) {
    int n = 0;
    for (; *s; s++)
        if (((uint8_t)*s & 0xC0) != 0x80) n++;
    return n;
}

// Lê uma pasta (até max itens visíveis). Devolve quantos; -1 se não abriu.
int lerPasta(const char* v, Item* it, int max) {
    char j[TAM_CAM];
    if (!paraJanela(v, j, sizeof(j))) return -1;
    if (!j[0]) {  // a raiz: os dois discos
        int n = 0;
        if (drives::cMontado()) { strlcpy(it[n].nome, "int", 64); it[n].pasta = true; it[n++].tam = 0; }
        if (hal::sdMontado()) { strlcpy(it[n].nome, "sd", 64); it[n].pasta = true; it[n++].tam = 0; }
        return n;
    }
    File d = cam::abrir(j, FILE_READ);
    if (!d || !d.isDirectory()) { if (d) d.close(); return -1; }
    int n = 0;
    for (File f = d.openNextFile(); f && n < max; f = d.openNextFile()) {
        const char* nm = nomeBase(f.name());
        if (cam::visivel(j, nm)) {
            strlcpy(it[n].nome, nm, sizeof(it[n].nome));
            it[n].pasta = f.isDirectory();
            it[n].tam = f.isDirectory() ? 0 : f.size();
            n++;
        }
        f.close();
        sistema::tick();
    }
    d.close();
    qsort(it, n, sizeof(Item), compararItens);
    return n;
}

void tamanhoCurto(uint32_t b, char* o, size_t t) {
    if (b < 1024) snprintf(o, t, "%u", (unsigned)b);
    else if (b < 1024 * 1024) snprintf(o, t, "%.1fK", b / 1024.0f);
    else snprintf(o, t, "%.1fM", b / 1048576.0f);
}

void cmdLs(int argc, char** argv) {
    bool longo = false;
    const char* alvo = nullptr;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-') { if (strchr(argv[i], 'l')) longo = true; }
        else alvo = argv[i];
    }
    char v[TAM_CAM], j[TAM_CAM];
    if (!resolver(alvo ? alvo : g_cwd, v, sizeof(v))) { erro("ls", T_NAO_EXISTE(), alvo); return; }
    const Tipo2 t = tipoDe(v, j, sizeof(j));
    if (t == Tipo2::Nada) { erro("ls", T_NAO_EXISTE(), alvo ? alvo : v); return; }
    if (t == Tipo2::Arquivo) { g_out.println(nomeBase(v)); return; }
    constexpr int MAX = 96;
    Item* it = (Item*)malloc(sizeof(Item) * MAX);
    if (!it) { erro("ls", L("sem memória", "out of memory", "sin memoria")); return; }
    const int n = lerPasta(v, it, MAX);
    if (n < 0) { erro("ls", T_NAO_EXISTE(), alvo); free(it); return; }
    if (longo) {
        for (int i = 0; i < n; i++) {
            char tm[12];
            tamanhoCurto(it[i].tam, tm, sizeof(tm));
            g_out.printf("%s %6s ", it[i].pasta ? "d" : "-", it[i].pasta ? "-" : tm);
            g_out.attr = it[i].pasta ? (Azul | NEGRITO) : Branco;
            g_out.println(it[i].nome);
            g_out.attr = Branco;
        }
    } else if (n) {
        // Em colunas, de cima para baixo, como o ls do Linux.
        int maior = 1;
        for (int i = 0; i < n; i++) {
            const int w = larguraUtf8(it[i].nome);
            if (w > maior) maior = w;
        }
        const int lc = maior + 2 > COLS ? COLS : maior + 2;
        const int nc = (COLS + 2) / lc < 1 ? 1 : (COLS + 2) / lc;
        const int nl = (n + nc - 1) / nc;
        for (int r = 0; r < nl; r++) {
            for (int c = 0; c < nc; c++) {
                const int i = c * nl + r;
                if (i >= n) break;
                g_out.attr = it[i].pasta ? (Azul | NEGRITO) : Branco;
                g_out.print(it[i].nome);
                g_out.attr = Branco;
                const int prox = (c + 1) * nl + r;
                if (prox < n)
                    for (int k = larguraUtf8(it[i].nome); k < lc; k++) g_out.write(' ');
            }
            g_out.write('\n');
        }
    }
    free(it);
}

void cmdCd(int argc, char** argv) {
    char v[TAM_CAM], j[TAM_CAM];
    const char* alvo = argc > 1 ? argv[1] : "~";
    if (!resolver(alvo, v, sizeof(v))) { erro("cd", T_NAO_EXISTE(), alvo); return; }
    const Tipo2 t = tipoDe(v, j, sizeof(j));
    if (t == Tipo2::Nada) { erro("cd", T_NAO_EXISTE(), alvo); return; }
    if (t != Tipo2::Pasta) { erro("cd", L("não é uma pasta", "not a directory", "no es una carpeta"), alvo); return; }
    strlcpy(g_cwd, v, sizeof(g_cwd));
}

void cmdCat(int argc, char** argv) {
    if (argc < 2) { erro("cat", L("falta o arquivo", "missing file operand", "falta el archivo")); return; }
    for (int i = 1; i < argc; i++) {
        char v[TAM_CAM], j[TAM_CAM];
        if (!resolver(argv[i], v, sizeof(v)) || tipoDe(v, j, sizeof(j)) == Tipo2::Nada) {
            erro("cat", T_NAO_EXISTE(), argv[i]);
            continue;
        }
        File f = cam::abrir(j, FILE_READ);
        if (!f || f.isDirectory()) {
            erro("cat", L("é uma pasta", "is a directory", "es una carpeta"), argv[i]);
            if (f) f.close();
            continue;
        }
        uint8_t buf[256];
        size_t total = 0;
        bool binario = false;
        while (f.available() && total < 16384) {
            const int n = f.read(buf, sizeof(buf));
            if (n <= 0) break;
            if (!total)
                for (int k = 0; k < n; k++) binario = binario || buf[k] == 0;
            if (binario) break;
            g_out.write(buf, n);
            total += n;
            sistema::tick();
        }
        const bool sobrou = f.available();
        f.close();
        if (binario) erro("cat", L("arquivo binário", "binary file", "archivo binario"), argv[i]);
        else if (sobrou) { g_out.garantirQuebra(); g_out.attr = Cinza; g_out.println(L("(… cortado em 16 KB)", "(… cut at 16 KB)", "(… cortado en 16 KB)")); g_out.attr = Branco; }
        g_out.garantirQuebra();
    }
}

// Confere se dá para mudar o caminho (criar, apagar, mover para lá).
bool podeMudar(const char* cmd, const char* v, const char* j) {
    if (!j[0] || !cam::podeMudar(j)) { erro(cmd, T_SEM_PERMISSAO(), v); return false; }
    return true;
}

void cmdMkdir(int argc, char** argv) {
    bool pais = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-p")) { pais = true; continue; }
        char v[TAM_CAM], j[TAM_CAM];
        if (!resolver(argv[i], v, sizeof(v)) || !paraJanela(v, j, sizeof(j))) { erro("mkdir", T_NAO_EXISTE(), argv[i]); continue; }
        if (!podeMudar("mkdir", argv[i], j)) continue;
        if (cam::existe(j)) { if (!pais) erro("mkdir", L("já existe", "file exists", "ya existe"), argv[i]); continue; }
        if (pais) {  // cria as pastas do caminho que faltarem
            char p[TAM_CAM];
            strlcpy(p, j, sizeof(p));
            for (char* s = p + 1; *s; s++) {
                if (*s != '/') continue;
                *s = 0;
                if (cam::podeMudar(p) && !cam::existe(p)) cam::criarPasta(p);
                *s = '/';
            }
        }
        if (!cam::criarPasta(j)) erro("mkdir", L("não foi possível criar", "cannot create directory", "no se pudo crear"), argv[i]);
    }
}

void cmdTouch(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        char v[TAM_CAM], j[TAM_CAM];
        if (!resolver(argv[i], v, sizeof(v)) || !paraJanela(v, j, sizeof(j))) { erro("touch", T_NAO_EXISTE(), argv[i]); continue; }
        if (cam::existe(j)) continue;
        if (!podeMudar("touch", argv[i], j)) continue;
        File f = cam::abrir(j, FILE_WRITE);
        if (!f) erro("touch", L("não foi possível criar", "cannot touch", "no se pudo crear"), argv[i]);
        else f.close();
    }
}

void cmdRm(int argc, char** argv, bool soPastaVazia) {
    bool rec = false, forca = false;
    const char* cmd = soPastaVazia ? "rmdir" : "rm";
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1]) {
            if (strchr(argv[i], 'r') || strchr(argv[i], 'R')) rec = true;
            if (strchr(argv[i], 'f')) forca = true;
            continue;
        }
        char v[TAM_CAM], j[TAM_CAM];
        const Tipo2 t = resolver(argv[i], v, sizeof(v)) ? tipoDe(v, j, sizeof(j)) : Tipo2::Nada;
        if (t == Tipo2::Nada) { if (!forca) erro(cmd, T_NAO_EXISTE(), argv[i]); continue; }
        if (!j[0] || protegido(j)) { erro(cmd, T_SEM_PERMISSAO(), argv[i]); continue; }
        if (!podeMudar(cmd, argv[i], j)) continue;
        if (t == Tipo2::Pasta && soPastaVazia) {
            File d = cam::abrir(j, FILE_READ);
            File f = d ? d.openNextFile() : File();
            const bool vazia = !f;
            if (f) f.close();
            if (d) d.close();
            if (!vazia) { erro(cmd, L("a pasta não está vazia", "directory not empty", "la carpeta no está vacía"), argv[i]); continue; }
        } else if (t == Tipo2::Pasta && !rec) {
            erro(cmd, L("é uma pasta (use -r)", "is a directory (use -r)", "es una carpeta (use -r)"), argv[i]);
            continue;
        }
        if (!cam::apagarTudo(j)) erro(cmd, L("não foi possível apagar", "cannot remove", "no se pudo borrar"), argv[i]);
    }
}

// cp e mv: "origem destino"; se o destino é uma pasta, o item vai para dentro dela.
void cmdCpMv(int argc, char** argv, bool mover) {
    const char* cmd = mover ? "mv" : "cp";
    bool rec = mover;
    const char* arg[2];
    int n = 0;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1]) { if (strchr(argv[i], 'r') || strchr(argv[i], 'R')) rec = true; continue; }
        if (n < 2) arg[n++] = argv[i];
    }
    if (n < 2) { erro(cmd, L("uso: origem destino", "usage: source destination", "uso: origen destino")); return; }
    char vo[TAM_CAM], jo[TAM_CAM], vd[TAM_CAM], jd[TAM_CAM];
    const Tipo2 to = resolver(arg[0], vo, sizeof(vo)) ? tipoDe(vo, jo, sizeof(jo)) : Tipo2::Nada;
    if (to == Tipo2::Nada) { erro(cmd, T_NAO_EXISTE(), arg[0]); return; }
    if (to == Tipo2::Pasta && !rec) { erro(cmd, L("é uma pasta (use -r)", "is a directory (use -r)", "es una carpeta (use -r)"), arg[0]); return; }
    if (!jo[0] || (mover && protegido(jo))) { erro(cmd, T_SEM_PERMISSAO(), arg[0]); return; }
    if (mover && !podeMudar(cmd, arg[0], jo)) return;
    if (!resolver(arg[1], vd, sizeof(vd))) { erro(cmd, T_NAO_EXISTE(), arg[1]); return; }
    if (tipoDe(vd, jd, sizeof(jd)) == Tipo2::Pasta) {
        const size_t k = strlen(vd);
        if (k + 1 + strlen(nomeBase(vo)) >= sizeof(vd)) { erro(cmd, L("nome longo demais", "name too long", "nombre demasiado largo")); return; }
        snprintf(vd + k, sizeof(vd) - k, "%s%s", k > 1 ? "/" : "", nomeBase(vo));
    }
    if (!paraJanela(vd, jd, sizeof(jd)) || !jd[0]) { erro(cmd, T_SEM_PERMISSAO(), arg[1]); return; }
    if (!podeMudar(cmd, arg[1], jd)) return;
    const size_t ko = strlen(jo);
    if (!strcmp(jo, jd) || (!strncmp(jd, jo, ko) && jd[ko] == '/')) {
        erro(cmd, L("não dá para pôr uma pasta dentro dela mesma", "cannot copy a directory into itself", "no se puede poner una carpeta dentro de sí misma"));
        return;
    }
    if (cam::existe(jd)) { erro(cmd, L("o destino já existe", "destination exists", "el destino ya existe"), arg[1]); return; }
    const bool ok = mover ? cam::mover(jo, jd) : cam::copiar(jo, jd);
    if (!ok) erro(cmd, L("não foi possível", "failed", "no se pudo"), arg[0]);
}

// echo texto [> arquivo | >> arquivo]
void cmdEcho(int argc, char** argv) {
    int fim = argc;
    const char* dest = nullptr;
    bool somar = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], ">") || !strcmp(argv[i], ">>")) {
            somar = argv[i][1] == '>';
            dest = i + 1 < argc ? argv[i + 1] : nullptr;
            fim = i;
            if (!dest) { erro("echo", L("falta o arquivo", "missing file", "falta el archivo")); return; }
            break;
        }
    }
    if (!dest) {
        for (int i = 1; i < fim; i++) { g_out.print(argv[i]); if (i + 1 < fim) g_out.write(' '); }
        g_out.write('\n');
        return;
    }
    char v[TAM_CAM], j[TAM_CAM];
    if (!resolver(dest, v, sizeof(v)) || !paraJanela(v, j, sizeof(j))) { erro("echo", T_NAO_EXISTE(), dest); return; }
    if (!podeMudar("echo", dest, j)) return;
    File f = cam::abrir(j, somar && cam::existe(j) ? FILE_APPEND : FILE_WRITE);
    if (!f) { erro("echo", L("não foi possível gravar", "cannot write", "no se pudo escribir"), dest); return; }
    for (int i = 1; i < fim; i++) { f.print(argv[i]); if (i + 1 < fim) f.write(' '); }
    const bool ok = f.write('\n') == 1;
    f.close();
    if (!ok) erro("echo", L("não foi possível gravar", "cannot write", "no se pudo escribir"), dest);
}

// locate [-i] texto: procura nos dois discos o que a conta vê.
bool contem(const char* s, const char* p, bool semCaixa) {
    if (!semCaixa) return strstr(s, p) != nullptr;
    const size_t n = strlen(p);
    for (; *s; s++)
        if (!strncasecmp(s, p, n)) return true;
    return false;
}
struct Busca {
    const char* padrao;
    bool semCaixa;
    int achados, vistos;
    char v[TAM_CAM], j[TAM_CAM], m[TAM_CAM];  // um caminho só, que cresce e encolhe: na pilha, 8 níveis não cabiam
};
void procurar(Busca& b, int nivel) {
    if (nivel > 8 || b.achados >= 40 || b.vistos >= 4000) return;
    char* const j = b.j;
    const size_t base = strlen(b.v);
    if (!paraJanela(b.v, j, TAM_CAM) || !j[0]) return;
    File d = cam::abrir(j, FILE_READ);
    if (!d || !d.isDirectory()) { if (d) d.close(); return; }
    // Os nomes das subpastas vão para uma lista curta, para não deixar várias pastas abertas.
    constexpr int MAX_SUB = 24;
    char (*sub)[64] = (char(*)[64])malloc(64 * MAX_SUB);
    int ns = 0;
    for (File f = d.openNextFile(); f && b.achados < 40; f = d.openNextFile()) {
        b.vistos++;
        const char* nm = nomeBase(f.name());
        if (cam::visivel(j, nm)) {
            if (contem(nm, b.padrao, b.semCaixa)) {
                snprintf(b.v + base, TAM_CAM - base, "/%s", nm);
                mostrado(b.v, b.m, TAM_CAM);
                b.v[base] = 0;
                g_out.println(b.m);
                b.achados++;
            }
            if (f.isDirectory() && sub && ns < MAX_SUB) strlcpy(sub[ns++], nm, 64);
        }
        f.close();
        if (!(b.vistos % 16)) sistema::tick();
    }
    d.close();
    for (int i = 0; i < ns; i++) {
        if (base + 1 + strlen(sub[i]) >= TAM_CAM) continue;  // o caminho não cabe
        snprintf(b.v + base, TAM_CAM - base, "/%s", sub[i]);
        procurar(b, nivel + 1);
        b.v[base] = 0;
    }
    free(sub);
}
void cmdLocate(int argc, char** argv) {
    std::unique_ptr<Busca> dono(new (std::nothrow) Busca());
    if (!dono) { erro("locate", L("sem memória", "out of memory", "sin memoria")); return; }
    Busca& b = *dono;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-i")) b.semCaixa = true;
        else b.padrao = argv[i];
    }
    if (!b.padrao) { erro("locate", L("falta o que procurar", "no pattern", "falta qué buscar")); return; }
    if (drives::cMontado()) { strlcpy(b.v, "/int", TAM_CAM); procurar(b, 0); }
    if (hal::sdMontado()) { strlcpy(b.v, "/sd", TAM_CAM); procurar(b, 0); }
    if (b.achados >= 40) { g_out.attr = Cinza; g_out.println(L("(mostrando os 40 primeiros)", "(first 40 shown)", "(se muestran los 40 primeros)")); g_out.attr = Branco; }
}

void cmdPs() {
    tarefas::Tarefa t[tarefas::MAX];
    const int n = tarefas::listar(config::idConta(), t, tarefas::MAX);
    g_out.attr = NEGRITO;
    g_out.println(L("APP            RESUMO", "APP            SUMMARY", "APP            RESUMEN"));
    g_out.attr = Branco;
    g_out.printf("%-14s %s\n", "terminal", L("(na tela)", "(on screen)", "(en pantalla)"));
    for (int i = 0; i < n; i++) g_out.printf("%-14s %s\n", t[i].id, t[i].resumo);
}

void cmdKill(int argc, char** argv) {
    if (argc < 2) { erro("kill", L("uso: kill <app>", "usage: kill <app>", "uso: kill <app>")); return; }
    tarefas::Tarefa t[tarefas::MAX];
    const int n = tarefas::listar(config::idConta(), t, tarefas::MAX);
    for (int i = 0; i < n; i++) {
        if (strcmp(t[i].id, argv[1])) continue;
        char p[80];
        snprintf(p, sizeof(p), "/usuarios/%s/tmp/%s", config::idConta(), t[i].id);
        if (drives::montado(p) && drives::existe(p)) arquivos::apagarRecursivo(p);
        tarefas::remover(config::idConta(), t[i].id);
        barra::desenhar();
        g_out.printf(L("%s fechado\n", "%s closed\n", "%s cerrado\n"), t[i].id);
        return;
    }
    erro("kill", L("não está aberto", "not running", "no está abierto"), argv[1]);
}

// Abre a tela do Instalador por cima do Terminal.
void cmdInstall(int argc, char** argv) {
    char v[160], j[160];
    if (argc < 2) { erro("install", L("uso: install <arquivo .aup ou .py>", "usage: install <.aup or .py file>", "uso: install <archivo .aup o .py>")); return; }
    if (!resolver(argv[1], v, sizeof(v)) || tipoDe(v, j, sizeof(j)) != Tipo2::Arquivo) { erro("install", T_NAO_EXISTE(), argv[1]); return; }
    const bool ok = app_instalador::abrir(app_pastas::disco(j), app_pastas::caminhoNoDisco(j));
    if (app_instalador::pedido() == app_instalador::Pedido::Minimizar) g_sair = g_minimizar = true;
    barra::desenhar();
    if (ok) g_out.println(L("instalado", "installed", "instalado"));
    else erro("install", L("não instalado", "not installed", "no instalado"));
}

void cmdApps() {
    for (int i = 0; i < apps::quantidade(); i++) {
        const auto& a = apps::app(i);
        g_out.printf("%-14s %s%s\n", a.id, apps::nome(i), a.lua ? (a.noC ? " (int)" : " (sd)") : "");
    }
}

void cmdHistory() {
    for (int i = 0; i < g_nHist; i++) g_out.printf("%4d  %s\n", i + 1, g_hist[i]);
}

void cmdHelp() {
    g_out.attr = NEGRITO;
    g_out.println(L("Comandos:", "Commands:", "Comandos:"));
    g_out.attr = Branco;
    g_out.println("ls cd pwd cat mkdir touch rm rmdir cp mv\n"
                  "echo locate clear history ps kill apps\n"
                  "whoami hostname uname free df uptime\n"
                  "date ver reboot exit help");
    g_out.attr = Cinza;
    g_out.println(L("Windows: dir cls type copy move del ren md\n"
                    "         Get-Process Stop-Process\n"
                    "/int: memória interna. /sd: cartão.\n"
                    "~: Documentos. Fn + ; e .: histórico;\n"
                    "Shift junto: rolar. Tab completa.",
                    "Windows: dir cls type copy move del ren md\n"
                    "         Get-Process Stop-Process\n"
                    "/int: internal storage. /sd: SD card.\n"
                    "~: Documents. Fn + ; and .: history;\n"
                    "with Shift: scroll. Tab completes.",
                    "Windows: dir cls type copy move del ren md\n"
                    "         Get-Process Stop-Process\n"
                    "/int: memoria interna. /sd: tarjeta.\n"
                    "~: Documentos. Fn + ; y .: historial;\n"
                    "con Shift: desplazar. Tab completa."));
    g_out.attr = Branco;
}

// Separa a linha em argumentos ("entre aspas" vale como um só).
int separar(char* s, char** argv) {
    int n = 0;
    while (*s && n < MAX_ARGS) {
        while (*s == ' ') s++;
        if (!*s) break;
        if (*s == '"' || *s == '\'') {
            const char q = *s++;
            argv[n++] = s;
            while (*s && *s != q) s++;
        } else {
            argv[n++] = s;
            while (*s && *s != ' ') s++;
        }
        if (*s) *s++ = 0;
    }
    return n;
}


void rodar(const char* linhaOriginal) {
    char buf[MAX_ENTRADA + 1];
    strlcpy(buf, linhaOriginal, sizeof(buf));
    char* argv[MAX_ARGS];
    const int argc = separar(buf, argv);
    if (!argc) return;
    const char* c = argv[0];
    auto eh = [c](const char* a) { return !strcasecmp(c, a); };

    if (eh("ls") || eh("dir") || eh("Get-ChildItem") || eh("ll")) {
        if (eh("ll")) { char l[] = "-l"; char* a2[] = {argv[0], l, argc > 1 ? argv[1] : nullptr}; cmdLs(argc > 1 ? 3 : 2, a2); }
        else cmdLs(argc, argv);
    } else if (eh("cd") || eh("Set-Location") || eh("chdir")) cmdCd(argc, argv);
    else if (eh("pwd") || eh("Get-Location")) g_out.println(g_cwd);
    else if (eh("cat") || eh("type") || eh("Get-Content")) cmdCat(argc, argv);
    else if (eh("mkdir") || eh("md")) cmdMkdir(argc, argv);
    else if (eh("touch")) cmdTouch(argc, argv);
    else if (eh("rm") || eh("del") || eh("erase") || eh("Remove-Item")) cmdRm(argc, argv, false);
    else if (eh("rmdir") || eh("rd")) cmdRm(argc, argv, true);
    else if (eh("cp") || eh("copy") || eh("Copy-Item")) cmdCpMv(argc, argv, false);
    else if (eh("mv") || eh("move") || eh("ren") || eh("rename") || eh("Move-Item")) cmdCpMv(argc, argv, true);
    else if (eh("echo") || eh("Write-Output")) cmdEcho(argc, argv);
    else if (eh("locate") || eh("find")) cmdLocate(argc, argv);
    else if (eh("clear") || eh("cls") || eh("Clear-Host")) limparTela();
    else if (eh("history")) cmdHistory();
    else if (eh("ps") || eh("Get-Process") || eh("tasklist")) cmdPs();
    else if (eh("kill") || eh("Stop-Process") || eh("taskkill")) cmdKill(argc, argv);
    else if (eh("apps")) cmdApps();
    else if (eh("install")) cmdInstall(argc, argv);
    else if (eh("whoami")) g_out.println(config::idConta());
    else if (eh("hostname")) { char h[24]; nomeHost(h, sizeof(h)); g_out.println(h); }
    else if (eh("uname")) {
        if (argc > 1 && !strcmp(argv[1], "-a")) g_out.printf("Aurium M5 %s %s\n", AURIUM_VERSAO, hal::nomeModelo());
        else g_out.println("Aurium");
    } else if (eh("help") || eh("ajuda") || eh("?")) cmdHelp();
    else if (eh("exit") || eh("logout")) g_sair = true;
    else if (eh("date")) { char d[] = "data"; shell::executar(d, g_out, shell::Origem::Tela); }
    else if (eh("sudo") || eh("wifi") || eh("bt") || eh("ping") || eh("uninstall") ||
             eh("lua") || eh("nano") || eh("vi")) {
        g_out.attr = Amarelo;
        g_out.printf(L("%s: em breve\n", "%s: coming soon\n", "%s: próximamente\n"), c);
        g_out.attr = Branco;
    } else {
        // Os comandos do shell de todos (core/shell.h): ver, free, df, uptime, reboot...
        char outra[MAX_ENTRADA + 1];
        strlcpy(outra, linhaOriginal, sizeof(outra));
        if (!shell::executar(outra, g_out, shell::Origem::Tela))
            erro(c, L("comando não encontrado", "command not found", "comando no encontrado"));
    }
}

void executarLinha() {
    // A linha digitada fica na tela, com o prompt.
    for (int i = 0; i < g_pn; i++) { g_out.attr = g_pa[i]; g_out.put((uint8_t)g_pc[i]); }
    g_out.attr = Branco;
    for (int i = 0; i < g_inN; i++) g_out.put((uint8_t)g_in[i]);
    g_out.quebra();
    g_in[g_inN] = 0;
    char cmd[MAX_ENTRADA + 1];
    strlcpy(cmd, g_in, sizeof(cmd));
    guardarHistorico(cmd);
    g_inN = g_cur = 0;
    g_in[0] = 0;
    g_posHist = -1;
    Serial.printf("[terminal] %s\n", cmd);
    rodar(cmd);
    g_out.attr = Branco;
    g_out.garantirQuebra();
    g_rolagem = 0;
    g_tudo = false;
    campo::historico::reiniciar(g_in);
    montarPrompt();
}

// --- Edição da linha ----------------------------------------------------------------------
void inserir(char ch) {
    if (g_inN >= MAX_ENTRADA) return;
    memmove(g_in + g_cur + 1, g_in + g_cur, g_inN - g_cur);
    g_in[g_cur++] = ch;
    g_inN++;
}
void apagarAntes() {
    if (!g_cur) return;
    memmove(g_in + g_cur - 1, g_in + g_cur, g_inN - g_cur);
    g_cur--;
    g_inN--;
}
void trocarLinha(const char* s) {
    strlcpy(g_in, s, sizeof(g_in));
    g_inN = g_cur = strlen(g_in);
}

// Antes de mudar a linha (Ctrl + Z).
void lembrar(bool digitando = false) {
    g_in[g_inN] = 0;
    campo::historico::antes(g_in, g_in, digitando);
}
void esvaziar() { g_inN = g_cur = 0; g_in[0] = 0; g_tudo = false; }

// Ctrl + tecla na linha. Falso se não é uma das de editar.
bool editarComCtrl(char k) {
    g_in[g_inN] = 0;
    switch (k) {
        case 'a': g_tudo = g_inN > 0; g_cur = g_inN; return true;
        case 'c':  // sem seleção, o Ctrl + C cancela a linha, como no Linux
            if (!g_tudo) return false;
            campo::copiar(g_in);
            return true;
        case 'x':
            if (!g_inN) return true;
            campo::copiar(g_in);
            lembrar();
            esvaziar();
            return true;
        case 'v':
            lembrar();
            if (g_tudo) esvaziar();
            for (const char* p = campo::copiado(); *p; p++)
                if ((uint8_t)*p >= 0x20 && (uint8_t)*p < 0x7F) inserir(*p);
            return true;
        case 'z': case 'y':
            g_tudo = false;
            if (k == 'z' ? campo::historico::desfazer(g_in, g_in, sizeof(g_in))
                         : campo::historico::refazer(g_in, g_in, sizeof(g_in)))
                g_inN = g_cur = strlen(g_in);
            return true;
    }
    return false;
}

// Tab: completa o comando (a primeira palavra) ou o nome do arquivo.
void completar() {
    int ini = g_cur;
    while (ini > 0 && g_in[ini - 1] != ' ') ini--;
    char palavra[MAX_ENTRADA + 1];
    memcpy(palavra, g_in + ini, g_cur - ini);
    palavra[g_cur - ini] = 0;
    bool primeira = true;
    for (int i = 0; i < ini; i++) primeira = primeira && g_in[i] == ' ';

    constexpr int MAX = 48;
    Item* it = (Item*)malloc(sizeof(Item) * MAX);
    if (!it) return;
    int n = 0;
    const char* prefixo = palavra;
    if (primeira && !strchr(palavra, '/')) {
        static const char* const CMDS[] = {"apps", "cat", "cd", "clear", "cp", "date", "df", "echo", "exit",
                                           "free", "help", "history", "hostname", "kill", "locate", "ls",
                                           "mkdir", "mv", "ps", "pwd", "reboot", "rm", "rmdir", "touch", "travar",
                                           "uname", "uptime", "ver", "whoami"};
        for (const char* c : CMDS) { strlcpy(it[n].nome, c, 64); it[n].pasta = false; it[n++].tam = 0; }
    } else {
        // A pasta é o que vem antes da última "/".
        char pasta[TAM_CAM] = "";
        const char* b = strrchr(palavra, '/');
        if (b) {
            const size_t k = b - palavra;
            memcpy(pasta, palavra, k);
            pasta[k] = 0;
            if (!k) strlcpy(pasta, "/", sizeof(pasta));
            prefixo = b + 1;
        }
        char v[TAM_CAM];
        if (resolver(pasta[0] ? pasta : g_cwd, v, sizeof(v))) n = lerPasta(v, it, MAX);
        if (n < 0) n = 0;
    }
    // Só os que começam com o prefixo.
    const size_t lp = strlen(prefixo);
    int m = 0;
    for (int i = 0; i < n; i++)
        if (!strncmp(it[i].nome, prefixo, lp)) it[m++] = it[i];
    if (m == 1) {
        for (const char* s = it[0].nome + lp; *s; s++) inserir(*s);
        inserir(it[0].pasta ? '/' : ' ');
    } else if (m > 1) {
        // O começo comum a todos; se não cresce, mostra as opções.
        size_t comum = strlen(it[0].nome);
        for (int i = 1; i < m; i++) {
            size_t k = 0;
            while (k < comum && it[i].nome[k] == it[0].nome[k]) k++;
            comum = k;
        }
        if (comum > lp) {
            for (size_t k = lp; k < comum; k++) inserir(it[0].nome[k]);
        } else {
            for (int i = 0; i < g_pn; i++) { g_out.attr = g_pa[i]; g_out.put((uint8_t)g_pc[i]); }
            g_out.attr = Branco;
            for (int i = 0; i < g_inN; i++) g_out.put((uint8_t)g_in[i]);
            g_out.quebra();
            for (int i = 0; i < m; i++) {
                g_out.attr = it[i].pasta ? (Azul | NEGRITO) : Branco;
                g_out.print(it[i].nome);
                g_out.attr = Branco;
                g_out.print("  ");
            }
            g_out.garantirQuebra();
        }
    }
    free(it);
}

// --- O mouse: arrastar seleciona; o botão direito copia o que está selecionado ou cola ------
void copiarSelecao() {
    char t[128];
    int k = 0;
    const int total = totalLinhas();
    for (int i = g_selDe / COLS; i <= g_selAte / COLS && i < total; i++) {
        const bool saida = i < g_qtd;
        const int n = saida ? linha(i).n : min(COLS, g_pn + g_inN - (i - g_qtd) * COLS);
        for (int c = 0; c < n; c++) {
            const int p = i * COLS + c, e = (i - g_qtd) * COLS + c;
            if (p < g_selDe || p > g_selAte) continue;
            char u[4];
            const int b = utf8De((uint8_t)(saida ? linha(i).c[c] : e < g_pn ? g_pc[e] : g_in[e - g_pn]), u);
            if (k + b >= (int)sizeof(t)) break;
            memcpy(t + k, u, b);
            k += b;
        }
        // Uma linha cheia continua na seguinte; as outras acabam ali.
        if (n < COLS && i < g_selAte / COLS && k + 1 < (int)sizeof(t)) t[k++] = ' ';
    }
    while (k && t[k - 1] == ' ') k--;
    t[k] = 0;
    if (k) campo::copiar(t);
}

// true: a tela mudou.
bool usarMouse() {
    static int ancora = -1;
    const uint8_t novos = ponteiro::apertados();
    const auto m = ponteiro::estado();
    if (!m.visivel) { ancora = -1; return false; }
    const bool dentro = m.y >= Y0;
    const int r = constrain((m.y - Y0) / LH, 0, ROWS - 1), c = constrain((m.x - X0) / CW, 0, COLS - 1);
    const int aqui = (primeiraLinha() + r) * COLS + c;
    bool mudou = false;
    if ((novos & ponteiro::DIREITO) && dentro) {
        if (selecionou()) { copiarSelecao(); g_selDe = g_selAte = -1; }
        else { editarComCtrl('v'); g_rolagem = 0; }
        return true;
    }
    if ((novos & ponteiro::ESQUERDO) && dentro) {
        ancora = aqui;
        mudou = selecionou();
        g_selDe = g_selAte = -1;
    }
    if (!(m.botoes & ponteiro::ESQUERDO)) { ancora = -1; return mudou; }
    if (ancora < 0 || (aqui == ancora && !selecionou())) return mudou;
    const int de = min(ancora, aqui), ate = max(ancora, aqui);
    mudou |= de != g_selDe || ate != g_selAte;
    g_selDe = de;
    g_selAte = ate;
    return mudou;
}

// --- Estado (minimizar) -------------------------------------------------------------------
void pastaEstado(char* out, size_t tam) { snprintf(out, tam, "/usuarios/%s/tmp/terminal", config::idConta()); }

void salvarEstado() {
    char pasta[80], arq[96];
    pastaEstado(pasta, sizeof(pasta));
    snprintf(arq, sizeof(arq), "%s/state.json", pasta);
    arquivos::criarPastas(pasta);
    JsonDocument doc;
    doc["cwd"] = g_cwd;
    JsonArray h = doc["hist"].to<JsonArray>();
    for (int i = 0; i < g_nHist; i++) h.add(g_hist[i]);
    File f = drives::de(arq).open(arq, FILE_WRITE);
    if (!f) { Serial.println("[terminal] nao gravou o estado"); return; }
    serializeJson(doc, f);
    f.close();
    char m[TAM_CAM], resumo[64];
    mostrado(g_cwd, m, sizeof(m));
    snprintf(resumo, sizeof(resumo), L("Em %s", "In %s", "En %s"), m);
    tarefas::registrar(config::idConta(), "terminal", resumo);
}

void lerEstado() {
    char pasta[80], arq[96];
    pastaEstado(pasta, sizeof(pasta));
    snprintf(arq, sizeof(arq), "%s/state.json", pasta);
    if (!drives::montado(arq) || !drives::existe(arq)) return;
    File f = drives::de(arq).open(arq, FILE_READ);
    JsonDocument doc;
    const bool ok = f && !deserializeJson(doc, f);
    if (f) f.close();
    arquivos::apagarRecursivo(pasta);
    tarefas::remover(config::idConta(), "terminal");
    if (!ok) return;
    // O caminho salvo pode ter sido mexido: só vale se for uma pasta que a conta vê.
    char v[TAM_CAM], j[TAM_CAM];
    const char* c = doc["cwd"] | "";
    if (c[0] == '/' && resolver(c, v, sizeof(v)) && tipoDe(v, j, sizeof(j)) == Tipo2::Pasta)
        strlcpy(g_cwd, v, sizeof(g_cwd));
    g_nHist = 0;
    for (JsonVariant x : doc["hist"].as<JsonArray>())
        if (g_nHist < MAX_HIST) strlcpy(g_hist[g_nHist++], x | "", sizeof(g_hist[0]));
}

// Teclas de seta: com o Fn, chegam como Cima, Baixo...
Tecla seta(const teclado::Evento& ev) { return ev.tecla; }

}  // namespace

Saida executar() {
    g_l = (Linha*)malloc(sizeof(Linha) * MAX_LINHAS);
    g_spr = new LGFX_Sprite(&hal::tela());
    LH = texto::altura(Fonte::U12);
    if (LH < 10 || LH > 16) LH = 13;
    ROWS = (135 - Y0) / LH;
    if (!g_l || !g_spr || (g_spr->setColorDepth(16), !g_spr->createSprite(240, LH))) {
        free(g_l);
        g_l = nullptr;
        delete g_spr;
        g_spr = nullptr;
        Serial.println("[terminal] sem memoria");
        return Saida::Fechar;
    }
    limparTela();
    g_out.attr = Branco;
    g_inN = g_cur = 0;
    g_in[0] = 0;
    g_posHist = -1;
    g_nHist = 0;
    g_sair = g_minimizar = false;
    g_tudo = false;
    g_selDe = g_selAte = -1;
    ponteiro::apertados();
    campo::historico::reiniciar(g_in);
    g_zona = Zona::Linha;
    char j[TAM_CAM];
    cam::documentos(j, sizeof(j));
    janelaParaVirtual(j, g_home, sizeof(g_home));
    strlcpy(g_cwd, g_home, sizeof(g_cwd));
    lerEstado();
    montarPrompt();

    barra::definirJanela(true);
    barra::desenhar();
    desenhar();
    Serial.printf("[terminal] aberto (%d linhas de %d px)\n", ROWS, LH);

    Saida saida = Saida::Fechar;
    bool sair = false;
    g_piscou = millis();
    while (!sair) {
        sistema::tick();
        if (sistema::bloqueioPendente()) { saida = Saida::Bloquear; break; }
        barra::atualizar();
        if (millis() - g_piscou > 500) {
            g_piscou = millis();
            g_cursorAceso = !g_cursorAceso;
            desenharCursor();
        }
        if (g_zona == Zona::Linha) teclado::marcarDigitacao();
        teclado::Evento ev;
        bool mudou = usarMouse();
        while (!sair && teclado::proximo(ev)) {
            if (ev.tipo == Tipo::Atalho) {
                if (ev.c == 'i') {  // a ajuda do Terminal, na própria tela
                    for (int i = 0; i < g_pn; i++) { g_out.attr = g_pa[i]; g_out.put((uint8_t)g_pc[i]); }
                    g_out.attr = Branco;
                    g_out.quebra();
                    cmdHelp();
                    g_out.garantirQuebra();
                    g_rolagem = 0;
                    mudou = true;
                }
                continue;
            }
            if (ev.tipo == Tipo::MenuOpcoes) { executarLinha(); mudou = true; continue; }  // Enter segurado
            if (ev.tipo != Tipo::Tecla) continue;
            // Escrever desfaz a seleção do mouse; o Ctrl + C a copia e as setas de rolar a mantêm.
            if (selecionou() && !((ev.tecla == Tecla::Cima || ev.tecla == Tecla::Baixo) && (ev.shift || ev.ctrl))) {
                const bool copia = ev.ctrl && tolower(ev.c) == 'c';
                if (copia) copiarSelecao();
                g_selDe = g_selAte = -1;
                mudou = true;
                if (copia) continue;
            }
            g_cursorAceso = true;
            g_piscou = millis();
            const Tecla t = seta(ev);
            if (g_zona != Zona::Linha) {  // nos botões da barra
                if (t == Tecla::Esquerda) focarZona(Zona::Minimizar);
                else if (t == Tecla::Direita || (t == Tecla::Tab && g_zona == Zona::Minimizar)) focarZona(Zona::Fechar);
                else if (t == Tecla::Enter) {
                    saida = g_zona == Zona::Minimizar ? Saida::Minimizar : Saida::Fechar;
                    sair = true;
                } else if (t == Tecla::Baixo || t == Tecla::Esc || t == Tecla::Del || t == Tecla::Tab) {
                    focarZona(Zona::Linha);
                    mudou = true;
                } else if (t == Tecla::Caractere || t == Tecla::Espaco) {  // digitar volta para a linha
                    focarZona(Zona::Linha);
                    if (t == Tecla::Espaco) inserir(' ');
                    else if (!ev.ctrl && (uint8_t)ev.c >= 0x20 && (uint8_t)ev.c < 0x7F) inserir(ev.c);
                    mudou = true;
                }
                continue;
            }
            const int total = totalLinhas();
            if ((t == Tecla::Cima || t == Tecla::Baixo) && (ev.shift || ev.ctrl)) {  // rolar
                const int max = total - ROWS > 0 ? total - ROWS : 0;
                g_rolagem += t == Tecla::Cima ? 1 : -1;
                if (g_rolagem < 0) g_rolagem = 0;
                if (g_rolagem > max) g_rolagem = max;
                mudou = true;
                continue;
            }
            g_rolagem = 0;
            mudou = true;
            // Qualquer tecla que não edita desfaz a seleção.
            if (t != Tecla::Del && t != Tecla::Espaco && t != Tecla::Caractere) g_tudo = false;
            switch (t) {
                case Tecla::Enter: executarLinha(); break;
                case Tecla::Del: lembrar(); if (g_tudo) esvaziar(); else apagarAntes(); break;
                case Tecla::Espaco: lembrar(); if (g_tudo) esvaziar(); inserir(' '); break;
                case Tecla::Tab: completar(); break;
                case Tecla::Esquerda: if (g_cur > 0) g_cur--; break;
                case Tecla::Direita:  // linha vazia: pula direto para o Minimizar
                    if (g_inN == 0) { focarZona(Zona::Minimizar); break; }
                    if (g_cur < g_inN) g_cur++;
                    break;
                case Tecla::Esc: g_inN = g_cur = 0; g_in[0] = 0; g_posHist = -1; break;
                case Tecla::Cima:
                    // Sem comando mais antigo no histórico, ▲ sobe para os botões da barra.
                    if (!g_nHist || g_posHist == 0) { focarZona(Zona::Minimizar); break; }
                    if (g_posHist < 0) { g_in[g_inN] = 0; strlcpy(g_rascunho, g_in, sizeof(g_rascunho)); g_posHist = g_nHist; }
                    trocarLinha(g_hist[--g_posHist]);
                    break;
                case Tecla::Baixo:
                    if (g_posHist < 0) break;
                    if (++g_posHist >= g_nHist) { g_posHist = -1; trocarLinha(g_rascunho); }
                    else trocarLinha(g_hist[g_posHist]);
                    break;
                case Tecla::Caractere:
                    if (ev.ctrl) {
                        const char k = tolower(ev.c);
                        if (editarComCtrl(k)) break;
                        g_tudo = false;
                        if (k == 'c') {  // cancela a linha, como no Linux
                            for (int i = 0; i < g_pn; i++) { g_out.attr = g_pa[i]; g_out.put((uint8_t)g_pc[i]); }
                            g_out.attr = Branco;
                            for (int i = 0; i < g_inN; i++) g_out.put((uint8_t)g_in[i]);
                            g_out.print("^C");
                            g_out.quebra();
                            g_out.garantirQuebra();
                            g_inN = g_cur = 0;
                            g_posHist = -1;
                        } else if (k == 'l') limparTela();
                        else if (k == 'e') g_cur = g_inN;
                        else if (k == 'u') { lembrar(); memmove(g_in, g_in + g_cur, g_inN - g_cur); g_inN -= g_cur; g_cur = 0; }
                        break;
                    }
                    if ((uint8_t)ev.c >= 0x20 && (uint8_t)ev.c < 0x7F) {
                        lembrar(!g_tudo);
                        if (g_tudo) esvaziar();
                        inserir(ev.c);
                    }
                    break;
                default: break;
            }
            if (g_sair) { saida = g_minimizar ? Saida::Minimizar : Saida::Fechar; sair = true; }
        }
        if (mudou && !sair) desenhar();
    }
    if (saida != Saida::Fechar) salvarEstado();
    barra::definirFoco({});
    barra::definirJanela(false);
    g_spr->deleteSprite();
    delete g_spr;
    g_spr = nullptr;
    free(g_l);
    g_l = nullptr;
    Serial.printf("[terminal] %s\n", saida == Saida::Fechar ? "fechado" : "minimizado");
    return saida;
}

}  // namespace app_terminal

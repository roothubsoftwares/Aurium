#include "app_pastas.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <SD.h>
#include <stdlib.h>
#include "../core/apps.h"
#include "../core/arquivos.h"
#include "../core/tarefas.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "barra.h"
#include "icone_alfa.h"
#include "popup.h"
#include "seletor.h"
#include "texto.h"

namespace app_pastas {

namespace {

using teclado::Tecla;
using teclado::Tipo;
using texto::Alinha;
using texto::Fonte;

const char* L(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

// --- Cores (tema da conta) --------------------------------------------------------------
bool escuro() { return config::conta().temaEscuro; }
uint16_t corFundo() { return escuro() ? 0x3186 : 0xFFFF; }
uint16_t corTexto() { return escuro() ? 0xE73C : 0x3186; }   // #333333 no claro
uint16_t corLinha() { return escuro() ? 0x7BEF : 0x9CD3; }   // #999999 no claro
uint16_t corApagada() { return escuro() ? 0xA514 : 0x83EF; }
uint16_t corBarra() { return config::conta().corBarra; }
// Texto da barra de título: branco sobre cor escura, preto sobre cor clara (como a barra).
uint16_t corTitulo() {
    const uint16_t c = corBarra();
    const int r = (c >> 11) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
    return (r * 299 + g * 587 + b * 114) / 1000 > 160 ? 0x0000 : 0xFFFF;
}

// --- Geometria (protótipo de 2026-12-19) ------------------------------------------------
constexpr int TITULO_Y = 15, TITULO_H = 15;          // barra de título: y 15 a 29
constexpr int TOPO = 30;                              // começo da janela
constexpr int DIVISAO_X = 51;                         // linha vertical entre a lateral e o conteúdo
constexpr int CAMINHO_LINHA_Y = 46;                   // linha embaixo do caminho
constexpr int SEP_BUSCAR_X = 210, SEP_MAIS_X = 225;   // separadores da busca e do menu
constexpr int BAIXO_LINHA_Y = 115;                    // linha em cima do nome
constexpr int NOME_Y = 119;
constexpr int CAMINHO_X = 54, CAMINHO_FIM = 207;
constexpr int CONT_X = 52, CONT_Y = CAMINHO_LINHA_Y + 1, CONT_W = 240 - CONT_X, CONT_H = BAIXO_LINHA_Y - CONT_Y;

constexpr int COLUNAS = 4, LINHAS = 2;
constexpr int COL_CX[COLUNAS] = {82, 122, 162, 202};
constexpr int LIN_CY[LINHAS] = {64, 97};
constexpr int LADO_CX = 28, LADO_ESQ = 16;           // a lateral: ícones começam em x 16
constexpr int LADO_CY[2] = {47, 76};

// --- Itens -----------------------------------------------------------------------------
enum class Tipo2 : uint8_t { Pasta, Arquivo, Disco };
struct Item {
    char nome[64];
    Tipo2 tipo;
    int8_t cheia;  // pasta: -1 = ainda não sei, 0 vazia, 1 com algo dentro
};
constexpr int MAX_ITENS = 96;
Item* g_itens = nullptr;
int g_n = 0;
bool g_cortada = false;  // a pasta tinha mais de MAX_ITENS itens

enum class Zona : uint8_t { Lado, Conteudo, Buscar, Mais, Minimizar, Fechar };
enum class Raiz : uint8_t { MeuM5, Documentos };

struct Estado {
    Raiz raiz = Raiz::MeuM5;
    char caminho[160] = "";  // caminho real no SD; "" = o próprio Meu M5 (o aparelho)
    char base[64] = "";      // pasta Documentos da conta
    Zona zona = Zona::Lado;
    int foco = 0;            // item em foco no conteúdo
    int topo = 0;            // primeira linha mostrada
    const char* titulo = "";
    const uint8_t* iconeTitulo = nullptr;
    bool semSD = false;
};

bool ehAdmin() {
    const char* id = config::idConta();
    for (int i = 0; i < contas::quantidade(); i++)
        if (!strcmp(contas::conta(i).id, id)) return contas::conta(i).admin;
    return false;
}

// O que o usuário comum não vê (CLAUDE.md, seções 9.13 e 11, "App Arquivos"). No modo
// desenvolvedor aparece tudo.
bool visivel(const char* pasta, const char* nome) {
    if (nome[0] == '.' || !strcmp(nome, "System Volume Information")) return false;
    if (config::aparelho().modoDesenvolvedor) return true;
    if (!strcmp(pasta, "/")) {
        static const char* const OCULTAS[] = {"system", "apps", "config", "cache", "logs"};
        for (const char* o : OCULTAS)
            if (!strcmp(nome, o)) return false;
        return true;
    }
    if (!strcmp(pasta, "/usuarios")) return ehAdmin() || !strcmp(nome, config::idConta());
    // Dentro de uma conta, só os documentos (estado dos apps e preferências são do sistema).
    if (!strncmp(pasta, "/usuarios/", 10) && !strchr(pasta + 10, '/')) return !strcmp(nome, "documentos");
    return true;
}

bool temConteudo(const char* caminho) {
    File d = SD.open(caminho);
    if (!d || !d.isDirectory()) return false;
    bool tem = false;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        const char* n = f.name();
        const char* barra = strrchr(n, '/');
        if (barra) n = barra + 1;
        f.close();
        if (visivel(caminho, n)) { tem = true; break; }
    }
    d.close();
    return tem;
}

int comparar(const void* a, const void* b) {
    const Item& x = *(const Item*)a;
    const Item& y = *(const Item*)b;
    if (x.tipo != y.tipo) return x.tipo == Tipo2::Pasta ? -1 : 1;
    return strcasecmp(x.nome, y.nome);
}

void juntar(char* out, size_t tam, const char* pasta, const char* nome) {
    if (!strcmp(pasta, "/")) snprintf(out, tam, "/%s", nome);
    else snprintf(out, tam, "%s/%s", pasta, nome);
}

void listar(Estado& e) {
    g_n = 0;
    g_cortada = false;
    e.semSD = false;
    if (e.raiz == Raiz::MeuM5 && !e.caminho[0]) {  // o aparelho: os discos
        File r = SD.open("/");
        if (!r) { e.semSD = true; return; }
        r.close();
        Item& it = g_itens[g_n++];
        strlcpy(it.nome, L("Cartão SD", "SD card", "Tarjeta SD"), sizeof(it.nome));
        it.tipo = Tipo2::Disco;
        it.cheia = 1;
        return;
    }
    File d = SD.open(e.caminho);
    if (!d || !d.isDirectory()) { Serial.printf("[pastas] nao abriu %s\n", e.caminho); return; }
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        const char* n = f.name();
        const char* barra = strrchr(n, '/');
        if (barra) n = barra + 1;
        const bool pasta = f.isDirectory();
        f.close();
        if (!visivel(e.caminho, n) || strlen(n) >= sizeof(Item::nome)) continue;
        if (g_n >= MAX_ITENS) { g_cortada = true; break; }
        Item& it = g_itens[g_n++];
        strlcpy(it.nome, n, sizeof(it.nome));
        it.tipo = pasta ? Tipo2::Pasta : Tipo2::Arquivo;
        it.cheia = -1;
    }
    d.close();
    qsort(g_itens, g_n, sizeof(Item), comparar);
    if (g_cortada) Serial.printf("[pastas] %s tem mais de %d itens; mostrando os primeiros\n", e.caminho, MAX_ITENS);
}

// --- Desenho ---------------------------------------------------------------------------
struct Area { int x0, y0, x1, y1; };

// Onde o desenho do ícone está de verdade (sem a margem transparente).
Area conteudoIcone(const uint8_t* d) {
    const int w = d[0], h = d[1];
    Area a{w, h, -1, -1};
    const uint8_t* p = d + 4;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++, p += 3)
            if (p[2] > 40) {
                if (x < a.x0) a.x0 = x;
                if (y < a.y0) a.y0 = y;
                if (x > a.x1) a.x1 = x;
                if (y > a.y1) a.y1 = y;
            }
    if (a.x1 < 0) return Area{0, 0, w - 1, h - 1};
    return a;
}

// Desenha o ícone com o desenho centrado em (cx, cy); devolve onde o desenho começa (x).
int iconeCentrado(const uint8_t* d, int cx, int cy) {
    const Area a = conteudoIcone(d);
    const int x = cx - (a.x0 + a.x1 + 1) / 2, y = cy - (a.y0 + a.y1 + 1) / 2;
    icone_alfa::desenhar(d, x, y, Fundo::cor(corFundo()));
    return x + a.x0;
}

// Só a posição (para o seletor), sem desenhar.
int esquerdaIcone(const uint8_t* d, int cx) {
    const Area a = conteudoIcone(d);
    return cx - (a.x0 + a.x1 + 1) / 2 + a.x0;
}

void cortar(Fonte f, const char* in, char* out, size_t tam, int largura) {
    strlcpy(out, in, tam);
    if (texto::largura(f, out) <= largura) return;
    size_t n = strlen(out);
    while (n > 0) {
        do { n--; } while (n > 0 && ((uint8_t)out[n] & 0xC0) == 0x80);
        out[n] = 0;
        char t[200];
        snprintf(t, sizeof(t), "%s…", out);
        if (texto::largura(f, t) <= largura) { strlcpy(out, t, tam); return; }
    }
}

const char* nomeMeuM5() {
    const int i = apps::procurar("meu_m5");
    return i >= 0 ? apps::nome(i) : "Meu M5";
}
const char* nomeDocumentos() { return L("Documentos", "Documents", "Documentos"); }

Estado* g_e = nullptr;  // a janela aberta (para conferir as pastas na hora de desenhar)

const uint8_t* iconeItem(int i) {
    Item& it = g_itens[i];
    if (it.tipo == Tipo2::Disco) return ic_disco;
    if (it.tipo == Tipo2::Arquivo) return ic_arquivo;
    if (it.cheia < 0) {
        // Só confere as pastas que aparecem na tela.
        char c[224];
        juntar(c, sizeof(c), g_e->caminho, it.nome);
        it.cheia = temConteudo(c) ? 1 : 0;
    }
    return it.cheia ? ic_arquivos : ic_pasta_vazia;
}

const uint8_t* iconeLado(int i) { return i == 0 ? ic_meu_m5 : ic_arquivos; }

void desenharTitulo(const Estado& e) {
    auto& t = hal::tela();
    const uint16_t fb = corBarra(), ft = corTitulo();
    t.fillRect(0, TITULO_Y, 240, TITULO_H, fb);
    int x = 4;
    if (e.iconeTitulo) {
        const int h = icone_alfa::altura(e.iconeTitulo);
        icone_alfa::desenhar(e.iconeTitulo, x, TITULO_Y + (TITULO_H - h) / 2, Fundo::cor(fb));
    }
    char buf[48];
    cortar(Fonte::M12, e.titulo, buf, sizeof(buf), 180);
    texto::desenhar(Fundo::cor(fb), Fonte::M12, buf, 19, TITULO_Y + 1, ft);
    icone_alfa::mascara(jan_minimizar, 20, 20, 207, 9, ft, fb);
    icone_alfa::mascara(jan_fechar, 20, 20, 222, 13, ft, fb);
}

void desenharCaminho(const Estado& e) {
    auto& t = hal::tela();
    t.fillRect(DIVISAO_X + 1, TOPO, SEP_BUSCAR_X - DIVISAO_X - 1, CAMINHO_LINHA_Y - TOPO, corFundo());
    // Os pedaços do caminho, como o usuário vê.
    const char* partes[24];
    int np = 0;
    char copia[160];
    const char* resto = "";
    if (e.raiz == Raiz::Documentos) {
        partes[np++] = nomeDocumentos();
        resto = e.caminho + strlen(e.base);
    } else {
        partes[np++] = nomeMeuM5();
        if (e.caminho[0]) {
            partes[np++] = L("Cartão SD", "SD card", "Tarjeta SD");
            resto = e.caminho;
        }
    }
    strlcpy(copia, resto, sizeof(copia));
    for (char* p = strtok(copia, "/"); p && np < 24; p = strtok(nullptr, "/")) partes[np++] = p;

    char s[200];
    const int largura = CAMINHO_FIM - CAMINHO_X;
    for (int k = 0; k < np; k++) {
        s[0] = 0;
        if (k > 0) strlcat(s, "... > ", sizeof(s));
        for (int i = k; i < np; i++) {
            strlcat(s, partes[i], sizeof(s));
            strlcat(s, " >", sizeof(s));
            if (i + 1 < np) strlcat(s, " ", sizeof(s));
        }
        if (texto::largura(Fonte::R12, s) <= largura) break;
        if (k == np - 1) { char c[200]; cortar(Fonte::R12, s, c, sizeof(c), largura); strlcpy(s, c, sizeof(s)); }
    }
    texto::desenhar(Fundo::cor(corFundo()), Fonte::R12, s, CAMINHO_X, TOPO + 1, corTexto());
    // A caixa do texto tem a altura da linha da fonte: garante a linha de baixo inteira.
    t.drawFastHLine(DIVISAO_X + 1, CAMINHO_LINHA_Y, 240 - DIVISAO_X - 1, corLinha());
}

void desenharLado(const Estado& e) {
    hal::tela().fillRect(0, TOPO, DIVISAO_X, BAIXO_LINHA_Y - TOPO, corFundo());
    for (int i = 0; i < 2; i++) iconeCentrado(iconeLado(i), LADO_CX, LADO_CY[i]);
}

void desenharConteudo(Estado& e) {
    hal::tela().fillRect(CONT_X, CONT_Y, CONT_W, CONT_H, corFundo());
    if (e.semSD || g_n == 0) {
        const char* msg = e.semSD ? L("Cartão SD não encontrado", "SD card not found", "Tarjeta SD no encontrada")
                                  : L("Pasta vazia", "Empty folder", "Carpeta vacía");
        texto::desenhar(Fundo::cor(corFundo()), Fonte::R12, msg, CONT_X + CONT_W / 2, 72, corApagada(), Alinha::Centro);
        return;
    }
    for (int l = 0; l < LINHAS; l++)
        for (int c = 0; c < COLUNAS; c++) {
            const int i = (e.topo + l) * COLUNAS + c;
            if (i >= g_n) return;
            iconeCentrado(iconeItem(i), COL_CX[c], LIN_CY[l]);
        }
}

void desenharEstrutura() {
    auto& t = hal::tela();
    t.fillRect(0, TOPO, 240, 135 - TOPO, corFundo());
    t.drawFastVLine(DIVISAO_X, TOPO, BAIXO_LINHA_Y - TOPO, corLinha());
    t.drawFastHLine(DIVISAO_X + 1, CAMINHO_LINHA_Y, 240 - DIVISAO_X - 1, corLinha());
    t.drawFastVLine(SEP_BUSCAR_X, TOPO, CAMINHO_LINHA_Y - TOPO, corLinha());
    t.drawFastVLine(SEP_MAIS_X, TOPO, CAMINHO_LINHA_Y - TOPO, corLinha());
    t.drawFastHLine(0, BAIXO_LINHA_Y, 240, corLinha());
    icone_alfa::mascara(jan_buscar, 14, 14, 211, TOPO + 1, corTexto(), corFundo());
    icone_alfa::mascara(jan_mais, 14, 14, 226, TOPO + 1, corTexto(), corFundo());
}

int ladoAtual(const Estado& e) { return e.raiz == Raiz::MeuM5 ? 0 : 1; }

// O seletor ou o contorno do que está em foco (ativo = falso apaga).
void marcar(const Estado& e, bool ativo) {
    auto& t = hal::tela();
    switch (e.zona) {
        case Zona::Lado: {
            const int i = ladoAtual(e);
            seletor::desenharEm(esquerdaIcone(iconeLado(i), LADO_CX), LADO_CY[i], ativo, corFundo());
            break;
        }
        case Zona::Conteudo: {
            if (g_n == 0) break;
            const int l = e.foco / COLUNAS - e.topo, c = e.foco % COLUNAS;
            if (l < 0 || l >= LINHAS) break;
            seletor::desenharEm(esquerdaIcone(iconeItem(e.foco), COL_CX[c]), LIN_CY[l], ativo, corFundo());
            break;
        }
        case Zona::Buscar: t.drawRect(211, TOPO + 1, 13, 14, ativo ? seletor::cor() : corFundo()); break;
        case Zona::Mais: t.drawRect(229, TOPO + 1, 8, 14, ativo ? seletor::cor() : corFundo()); break;
        case Zona::Minimizar: t.drawRect(209, TITULO_Y + 1, 15, 13, ativo ? corTitulo() : corBarra()); break;
        case Zona::Fechar: t.drawRect(224, TITULO_Y + 1, 15, 13, ativo ? corTitulo() : corBarra()); break;
    }
}

void desenharNome(const Estado& e) {
    hal::tela().fillRect(0, BAIXO_LINHA_Y + 1, 240, 135 - BAIXO_LINHA_Y - 1, corFundo());
    const char* n = "";
    switch (e.zona) {
        case Zona::Lado: n = ladoAtual(e) == 0 ? nomeMeuM5() : nomeDocumentos(); break;
        case Zona::Conteudo: n = g_n ? g_itens[e.foco].nome : ""; break;
        case Zona::Buscar: n = L("Buscar", "Search", "Buscar"); break;
        case Zona::Mais: n = L("Mais opções", "More options", "Más opciones"); break;
        case Zona::Minimizar: n = L("Minimizar", "Minimize", "Minimizar"); break;
        case Zona::Fechar: n = L("Fechar", "Close", "Cerrar"); break;
    }
    char buf[80];
    cortar(Fonte::M12, n, buf, sizeof(buf), 230);
    texto::desenhar(Fundo::cor(corFundo()), Fonte::M12, buf, 120, NOME_Y, corTexto(), Alinha::Centro);
}

void desenharTudo(Estado& e) {
    barra::desenhar();
    desenharTitulo(e);
    desenharEstrutura();
    desenharLado(e);
    desenharCaminho(e);
    desenharConteudo(e);
    marcar(e, true);
    desenharNome(e);
}

// --- Navegação -------------------------------------------------------------------------
// Garante que o item em foco aparece; devolve verdadeiro se a grade rolou.
bool rolarAteFoco(Estado& e) {
    const int l = e.foco / COLUNAS;
    const int antes = e.topo;
    if (l < e.topo) e.topo = l;
    if (l >= e.topo + LINHAS) e.topo = l - LINHAS + 1;
    return e.topo != antes;
}

void irPara(Estado& e, Raiz raiz, const char* caminho, const char* focoNome) {
    e.raiz = raiz;
    strlcpy(e.caminho, caminho, sizeof(e.caminho));
    listar(e);
    e.foco = 0;
    if (focoNome)
        for (int i = 0; i < g_n; i++)
            if (!strcmp(g_itens[i].nome, focoNome)) { e.foco = i; break; }
    e.topo = 0;
    rolarAteFoco(e);
    Serial.printf("[pastas] %s\n", e.caminho[0] ? e.caminho : "(meu m5)");
}

void irRaiz(Estado& e, int lado) {
    if (lado == 0) irPara(e, Raiz::MeuM5, "", nullptr);
    else irPara(e, Raiz::Documentos, e.base, nullptr);
}

// Volta uma pasta. Falso se já está no começo (Meu M5 ou Documentos).
bool subir(Estado& e) {
    if (e.raiz == Raiz::MeuM5 && !e.caminho[0]) return false;
    if (e.raiz == Raiz::Documentos && !strcmp(e.caminho, e.base)) return false;
    if (!strcmp(e.caminho, "/")) { irPara(e, Raiz::MeuM5, "", nullptr); return true; }
    char pai[160], veio[64];
    strlcpy(pai, e.caminho, sizeof(pai));
    char* b = strrchr(pai, '/');
    strlcpy(veio, b + 1, sizeof(veio));
    if (b == pai) b[1] = 0;
    else *b = 0;
    irPara(e, e.raiz, pai, veio);
    return true;
}

void emBreve(Estado& e, const char* titulo) {
    popup::mostrar(popup::Categoria::Info, titulo, L("Em breve.", "Coming soon.", "Próximamente."));
    desenharTudo(e);
}

void abrirItem(Estado& e) {
    if (!g_n) return;
    const Item& it = g_itens[e.foco];
    if (it.tipo == Tipo2::Disco) { irPara(e, Raiz::MeuM5, "/", nullptr); return; }
    if (it.tipo == Tipo2::Pasta) {
        char c[160];
        if (strlen(e.caminho) + strlen(it.nome) + 2 > sizeof(c)) return;
        juntar(c, sizeof(c), e.caminho, it.nome);
        irPara(e, e.raiz, c, nullptr);
        return;
    }
    // PROVISÓRIO: os apps que abrem arquivos (Editor, Gravador, Instalador) ainda não existem.
    char tit[64];
    strlcpy(tit, it.nome, sizeof(tit));
    popup::mostrar(popup::Categoria::Info, tit,
                   L("Ainda não há um app para abrir este arquivo.", "There is no app to open this file yet.",
                     "Todavía no hay una app para abrir este archivo."));
    desenharTudo(e);
}

Tecla seta(const teclado::Evento& ev) {
    if (ev.tipo != Tipo::Tecla) return Tecla::Nenhuma;
    if (ev.tecla == Tecla::Caractere) {
        switch (ev.c) {
            case ';': case ':': return Tecla::Cima;
            case '.': case '>': return Tecla::Baixo;
            case ',': case '<': return Tecla::Esquerda;
            case '/': case '?': return Tecla::Direita;
        }
        return Tecla::Nenhuma;
    }
    return ev.tecla;
}

// --- Minimizar: estado em JSON (seção 7) ------------------------------------------------
// /usuarios/<conta>/tmp/<app>/state.json, como os apps em Lua; o app entra nos abertos
// (barra e Visão de tarefas) e volta de onde estava.
void pastaEstado(const char* app, char* out, size_t tam) {
    snprintf(out, tam, "/usuarios/%s/tmp/%s", config::idConta(), app);
}

void salvarEstado(const Estado& e, const char* app) {
    char pasta[80], arq[96];
    pastaEstado(app, pasta, sizeof(pasta));
    snprintf(arq, sizeof(arq), "%s/state.json", pasta);
    if (!SD.exists(pasta)) SD.mkdir(pasta);
    JsonDocument doc;
    doc["raiz"] = (int)e.raiz;
    doc["caminho"] = e.caminho;
    doc["zona"] = (int)e.zona;
    doc["foco"] = e.foco;
    doc["topo"] = e.topo;
    File f = SD.open(arq, FILE_WRITE);
    if (!f) { Serial.println("[pastas] nao gravou o estado"); return; }
    serializeJson(doc, f);
    f.close();
    // Resumo da Visão de tarefas: a pasta aberta.
    const char* ultimo = strrchr(e.caminho, '/');
    const char* onde = e.raiz == Raiz::Documentos && !strcmp(e.caminho, e.base) ? nomeDocumentos()
                       : !e.caminho[0]                                          ? nomeMeuM5()
                       : !strcmp(e.caminho, "/")                                ? L("Cartão SD", "SD card", "Tarjeta SD")
                                                                                : ultimo + 1;
    char resumo[64];
    snprintf(resumo, sizeof(resumo), L("Em %s", "In %s", "En %s"), onde);
    tarefas::registrar(config::idConta(), app, resumo);
    Serial.printf("[pastas] minimizado: %s\n", e.caminho[0] ? e.caminho : "(meu m5)");
}

void apagarEstado(const char* app) {
    char pasta[80];
    pastaEstado(app, pasta, sizeof(pasta));
    if (SD.exists(pasta)) arquivos::apagarRecursivo(pasta);
    tarefas::remover(config::idConta(), app);
}

// O caminho salvo vem do SD, que pode ter sido mexido em outro computador: só vale se
// cada pasta dele for uma que esta conta vê.
bool caminhoValido(const Estado& e, const char* c) {
    if (!c[0]) return e.raiz == Raiz::MeuM5;
    if (c[0] != '/' || strstr(c, "/..") || strstr(c, "//")) return false;
    if (e.raiz == Raiz::Documentos && strncmp(c, e.base, strlen(e.base))) return false;
    if (strcmp(c, "/")) {
        char pai[160] = "/", nome[64];
        const char* p = c + 1;
        while (*p) {
            const char* fim = strchr(p, '/');
            const size_t n = fim ? (size_t)(fim - p) : strlen(p);
            if (!n || n >= sizeof(nome)) return false;
            memcpy(nome, p, n);
            nome[n] = 0;
            if (!visivel(pai, nome)) return false;
            char prox[160];
            juntar(prox, sizeof(prox), pai, nome);
            strlcpy(pai, prox, sizeof(pai));
            p = fim ? fim + 1 : p + n;
        }
    }
    File d = SD.open(c);
    const bool ok = d && d.isDirectory();
    if (d) d.close();
    return ok;
}

// Volta de onde estava; falso se não há estado (ou ele não vale mais).
bool restaurar(Estado& e, const char* app) {
    char arq[96];
    pastaEstado(app, arq, sizeof(arq));
    strlcat(arq, "/state.json", sizeof(arq));
    File f = SD.open(arq, FILE_READ);
    if (!f) return false;
    JsonDocument doc;
    const bool lido = !deserializeJson(doc, f);
    f.close();
    apagarEstado(app);  // aberto de novo: está na tela, não mais suspenso
    if (!lido) return false;
    const int raiz = doc["raiz"] | -1;
    const char* c = doc["caminho"] | "";
    if (raiz != 0 && raiz != 1) return false;
    e.raiz = (Raiz)raiz;
    if (!caminhoValido(e, c)) { Serial.println("[pastas] estado salvo invalido; comecando do inicio"); return false; }
    irPara(e, e.raiz, c, nullptr);
    const int zona = doc["zona"] | 0;
    e.zona = zona >= 0 && zona <= (int)Zona::Fechar ? (Zona)zona : Zona::Lado;
    if (e.zona == Zona::Minimizar) e.zona = g_n ? Zona::Conteudo : Zona::Lado;  // voltou pelo Minimizar
    const int foco = doc["foco"] | 0;
    e.foco = foco >= 0 && foco < g_n ? foco : 0;
    e.topo = doc["topo"] | 0;
    if (e.topo < 0 || e.topo > (g_n + COLUNAS - 1) / COLUNAS) e.topo = 0;
    rolarAteFoco(e);
    if (e.zona == Zona::Conteudo && !g_n) e.zona = Zona::Lado;
    Serial.printf("[pastas] restaurado: %s\n", e.caminho[0] ? e.caminho : "(meu m5)");
    return true;
}

}  // namespace

Saida executar(Inicio inicio) {
    g_itens = (Item*)malloc(sizeof(Item) * MAX_ITENS);
    if (!g_itens) {
        popup::mostrar(popup::Categoria::Erro, "Arquivos", L("Sem memória.", "Out of memory.", "Sin memoria."));
        return Saida::Fechar;
    }
    Estado e;
    g_e = &e;
    snprintf(e.base, sizeof(e.base), "/usuarios/%s/documentos", config::idConta());
    const char* app = inicio == Inicio::MeuM5 ? "meu_m5" : "arquivos";
    if (inicio == Inicio::MeuM5) {
        e.titulo = nomeMeuM5();
        e.iconeTitulo = ic_meu_m5_p;
        irRaiz(e, 0);
        e.zona = Zona::Lado;
    } else {
        const int i = apps::procurar("arquivos");
        e.titulo = i >= 0 ? apps::nome(i) : "Arquivos";
        e.iconeTitulo = ic_arquivos_p;
        irRaiz(e, 1);
        e.zona = g_n ? Zona::Conteudo : Zona::Lado;
    }
    restaurar(e, app);
    desenharTudo(e);

    Saida saida = Saida::Fechar;
    bool sair = false;
    while (!sair) {
        sistema::tick();
        if (sistema::bloqueioPendente()) { saida = Saida::Bloquear; break; }
        barra::atualizar();
        teclado::Evento ev;
        while (!sair && teclado::proximo(ev)) {
            if (ev.tipo == Tipo::Atalho) {
                if (ev.c == 'l') { saida = Saida::Bloquear; sair = true; }
                else if (ev.c == 'h') { saida = Saida::Minimizar; sair = true; }
                else if (ev.c == 'q') { saida = Saida::Fechar; sair = true; }
                continue;
            }
            if (ev.tipo == Tipo::MenuOpcoes || ev.tipo == Tipo::ToqueOpt) {
                emBreve(e, L("Mais opções", "More options", "Más opciones"));
                continue;
            }
            if (ev.tipo != Tipo::Tecla) continue;

            const Zona antes = e.zona;
            const int focoAntes = e.foco, ladoAntes = ladoAtual(e);
            const char* caminhoAntes = nullptr;
            char guardado[160];
            strlcpy(guardado, e.caminho, sizeof(guardado));
            caminhoAntes = guardado;
            const Raiz raizAntes = e.raiz;
            const int topoAntes = e.topo;
            const Tecla t = seta(ev);
            const bool voltar = ev.ehEsc() || ev.tecla == Tecla::Del;
            const bool enter = ev.tecla == Tecla::Enter;

            if (ev.tecla == Tecla::Tab) {
                static const Zona ORDEM[] = {Zona::Conteudo, Zona::Lado, Zona::Buscar, Zona::Mais, Zona::Minimizar,
                                             Zona::Fechar};
                int k = 0;
                while (ORDEM[k] != e.zona) k++;
                do { k = (k + 1) % 6; } while (ORDEM[k] == Zona::Conteudo && g_n == 0);
                e.zona = ORDEM[k];
                if (e.zona == Zona::Conteudo) rolarAteFoco(e);
            } else {
                switch (e.zona) {
                    case Zona::Lado:
                        if (t == Tecla::Cima && ladoAtual(e) == 1) irRaiz(e, 0);
                        else if (t == Tecla::Baixo && ladoAtual(e) == 0) irRaiz(e, 1);
                        else if ((t == Tecla::Direita || enter) && g_n) e.zona = Zona::Conteudo;
                        else if (voltar) { saida = Saida::Fechar; sair = true; }
                        break;
                    case Zona::Conteudo:
                        if (t == Tecla::Esquerda) {
                            if (e.foco % COLUNAS == 0) e.zona = Zona::Lado;
                            else e.foco--;
                        } else if (t == Tecla::Direita) {
                            if (e.foco + 1 < g_n && e.foco % COLUNAS < COLUNAS - 1) e.foco++;
                        } else if (t == Tecla::Cima) {
                            if (e.foco >= COLUNAS) e.foco -= COLUNAS;
                            else e.zona = Zona::Buscar;
                        } else if (t == Tecla::Baixo) {
                            if (e.foco + COLUNAS < g_n) e.foco += COLUNAS;
                            else if (e.foco / COLUNAS < (g_n - 1) / COLUNAS) e.foco = g_n - 1;
                        } else if (enter) {
                            abrirItem(e);
                        } else if (voltar) {
                            if (!subir(e)) e.zona = Zona::Lado;
                        }
                        rolarAteFoco(e);
                        break;
                    case Zona::Buscar:
                        if (t == Tecla::Direita) e.zona = Zona::Mais;
                        else if (t == Tecla::Cima) e.zona = Zona::Minimizar;
                        else if (t == Tecla::Baixo || voltar) e.zona = g_n ? Zona::Conteudo : Zona::Lado;
                        else if (t == Tecla::Esquerda) e.zona = Zona::Lado;
                        else if (enter) emBreve(e, L("Buscar", "Search", "Buscar"));
                        break;
                    case Zona::Mais:
                        if (t == Tecla::Esquerda) e.zona = Zona::Buscar;
                        else if (t == Tecla::Cima) e.zona = Zona::Fechar;
                        else if (t == Tecla::Baixo || voltar) e.zona = g_n ? Zona::Conteudo : Zona::Lado;
                        else if (enter) emBreve(e, L("Mais opções", "More options", "Más opciones"));
                        break;
                    case Zona::Minimizar:
                        if (t == Tecla::Direita) e.zona = Zona::Fechar;
                        else if (t == Tecla::Baixo || voltar) e.zona = Zona::Buscar;
                        else if (enter) { saida = Saida::Minimizar; sair = true; }
                        break;
                    case Zona::Fechar:
                        if (t == Tecla::Esquerda) e.zona = Zona::Minimizar;
                        else if (t == Tecla::Baixo || voltar) e.zona = Zona::Mais;
                        else if (enter) { saida = Saida::Fechar; sair = true; }
                        break;
                }
            }
            if (sair) break;

            const bool mudouLugar = e.raiz != raizAntes || strcmp(e.caminho, caminhoAntes);
            if (mudouLugar) {
                // O lugar mudou: o seletor antigo some junto com a grade e a lateral.
                if (antes == Zona::Lado || e.zona == Zona::Lado) {
                    Estado velho = e;
                    velho.zona = Zona::Lado;
                    velho.raiz = raizAntes;
                    if (antes == Zona::Lado && ladoAntes != ladoAtual(e)) marcar(velho, false);
                }
                if (antes != Zona::Lado && antes != Zona::Conteudo) {
                    Estado velho = e;
                    velho.zona = antes;
                    marcar(velho, false);
                }
                desenharCaminho(e);
                desenharConteudo(e);
                marcar(e, true);
                desenharNome(e);
                continue;
            }
            if (e.topo != topoAntes) {
                desenharConteudo(e);
                if (antes != Zona::Conteudo) {
                    Estado velho = e;
                    velho.zona = antes;
                    marcar(velho, false);
                }
                marcar(e, true);
                desenharNome(e);
                continue;
            }
            if (e.zona != antes || e.foco != focoAntes) {
                Estado velho = e;
                velho.zona = antes;
                velho.foco = focoAntes;
                marcar(velho, false);
                marcar(e, true);
                desenharNome(e);
            }
        }
    }
    // Minimizar guarda a janela; o bloqueio também (ele não fecha nada, seção 5). Fechar a
    // descarta (o estado antigo já saiu ao abrir).
    if (saida != Saida::Fechar) salvarEstado(e, app);
    free(g_itens);
    g_itens = nullptr;
    g_n = 0;
    g_e = nullptr;
    return saida;
}

}  // namespace app_pastas

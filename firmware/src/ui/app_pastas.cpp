#include "cores.h"
#include "app_pastas.h"
#include "app_instalador.h"

#include <Arduino.h>
#include <memory>
#include <new>
#include <vector>
#include <ArduinoJson.h>
#include <SD.h>
#include <sys/stat.h>
#include "../core/drives.h"
#include <stdlib.h>
#include "../core/apps.h"
#include "../core/arquivos.h"
#include "../core/aup.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../core/tarefas.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "barra.h"
#include "../core/registro.h"
#include "campo.h"
#include "estilo.h"
#include "icone_alfa.h"
#include "pasta.h"
#include "popup.h"
#include "linha.h"
#include "ponteiro.h"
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
uint16_t corFundo() { return cor::tema(escuro()).fundo; }
uint16_t corTexto() { return cor::tema(escuro()).texto; }   // #333333 no claro
uint16_t corLinha() { return cor::tema(escuro()).linha; }   // #999999 no claro
uint16_t corApagada() { return cor::tema(escuro()).apagado; }

// A janela em si (caminho, botões, itens, rolagem) é a padrão do sistema: ui/pasta.h.

// --- Itens -----------------------------------------------------------------------------
enum class Tipo2 : uint8_t { Pasta, Arquivo, Disco };
struct Item {
    char nome[64];   // nome no SD
    Tipo2 tipo;
    int8_t cheia;    // pasta: -1 = ainda não sei, 0 vazia, 1 com algo dentro
    bool marcado;    // escolhido no modo Selecionar
};
constexpr int MAX_ITENS = 96;
Item* g_itens = nullptr;
int g_n = 0;

using pasta::Zona;

struct Estado {
    char caminho[160] = "";  // caminho real no SD; "" = o próprio Meu M5 (o aparelho)
    char base[64] = "";      // Documentos da conta (onde o Arquivos começa)
    pasta::Janela j;         // o item em foco, a rolagem e o botão em foco
    bool semSD = false;
    bool selecionando = false;  // modo Selecionar (Enter marca e desmarca)
    bool lixeira = false;       // a janela é a Lixeira (lista sem subpastas, menu próprio)
};
Estado* g_e = nullptr;  // a janela aberta (para o desenho e a ordenação)

// --- Os dois discos (2026-12-21) ----------------------------------------------------------
// Na janela, os caminhos do cartão (D:) são os de sempre ("/usuarios/..."); os da memória
// interna (C:, LittleFS) levam "/.c" na frente. No cartão um nome com "." nunca aparece,
// então não há como confundir.
bool ehC(const char* p) { return !strncmp(p, "/.c", 3) && (p[3] == 0 || p[3] == '/'); }
const char* real(const char* p) { return ehC(p) ? (p[3] ? p + 3 : "/") : p; }
fs::FS& fsDe(const char* p) { return ehC(p) ? drives::c() : (fs::FS&)SD; }
bool montadoJ(const char* p) { return ehC(p) ? drives::cMontado() : hal::sdMontado(); }
File abrir(const char* p, const char* modo = FILE_READ) {
    if (!montadoJ(p)) return File();
    if (!strcmp(modo, FILE_READ) && ehC(p)) {  // o LittleFS avisa no log quando não existe
        char r[200];
        snprintf(r, sizeof(r), "/littlefs%s", real(p));
        struct stat st;
        if (stat(r, &st) != 0) return File();
    }
    return fsDe(p).open(real(p), modo);
}
bool existeJ(const char* p) {
    if (!montadoJ(p)) return false;
    if (!ehC(p)) return SD.exists(p);
    char r[200];
    snprintf(r, sizeof(r), "/littlefs%s", real(p));
    struct stat st;
    return stat(r, &st) == 0;
}
bool criarPastaJ(const char* p) { return montadoJ(p) && fsDe(p).mkdir(real(p)); }
bool removerJ(const char* p) { return montadoJ(p) && fsDe(p).remove(real(p)); }
bool apagarTudoJ(const char* p, int nivel = 0) {
    File d = abrir(p);
    if (!d) return false;
    if (!d.isDirectory()) { d.close(); return removerJ(p); }
    bool ok = true;
    for (;;) {  // junta os nomes antes de apagar: apagar enquanto lê a pasta confunde a FAT
        String filhos[16];
        int n = 0;
        for (File f = d.openNextFile(); f && n < 16; f = d.openNextFile()) {
            const char* nm = f.name();
            const char* b = strrchr(nm, '/');
            filhos[n++] = String(p) + "/" + (b ? b + 1 : nm);
            f.close();
        }
        if (!n) break;
        d.close();
        for (int i = 0; i < n; i++) ok &= nivel < 16 && apagarTudoJ(filhos[i].c_str(), nivel + 1);
        if (!ok) return false;
        d = abrir(p);
        if (!d) return false;
    }
    d.close();
    return fsDe(p).rmdir(real(p)) && ok;
}
// Os Documentos da conta: no cartão; sem ele, os do C:.
void pastaDocumentos(char* out, size_t tam) {
    snprintf(out, tam, hal::sdMontado() ? "/usuarios/%s/documentos" : "/.c/usuarios/%s/documentos", config::idConta());
    if (!hal::sdMontado()) criarPastaJ(out);
}
const char* nomeInterno() { return L("Memória interna", "Internal storage", "Memoria interna"); }

int contaPorId(const char* id) {
    for (int i = 0; i < contas::quantidade(); i++)
        if (!strcmp(contas::conta(i).id, id)) return i;
    return -1;
}

bool ehAdmin() {
    const int i = contaPorId(config::idConta());
    return i >= 0 && contas::conta(i).admin;
}

// O que o usuário comum não vê (CLAUDE.md, seções 9.13 e 11, "App Arquivos"). No modo
// desenvolvedor aparece tudo.
bool visivel(const char* pasta, const char* nome) {
    if (nome[0] == '.' || !strcmp(nome, "System Volume Information")) return false;
    const bool c = ehC(pasta);
    pasta = real(pasta);
    if (config::aparelho().modoDesenvolvedor) return true;
    if (c && !strcmp(pasta, "/")) return !strcmp(nome, "usuarios");  // no C:, só as contas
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

// O nome que aparece na tela: as pastas do sistema e das contas ganham nome de gente.
const char* nomeMostrado(const char* pasta, const char* nome) {
    pasta = real(pasta);
    if (!strcmp(pasta, "/") && !strcmp(nome, "usuarios")) return L("Usuário", "Users", "Usuarios");
    if (!strcmp(pasta, "/usuarios")) {
        const int i = contaPorId(nome);
        if (i >= 0) return contas::conta(i).nome;
    }
    if (!strncmp(pasta, "/usuarios/", 10) && !strchr(pasta + 10, '/') && !strcmp(nome, "documentos"))
        return L("Documentos", "Documents", "Documentos");
    return nome;
}

const char* nomeMeuM5() {
    const int i = apps::procurar("meu_m5");
    return i >= 0 ? apps::nome(i) : "Meu M5";
}
// Lixeira da conta (2026-12-20): os itens excluídos vão para /usuarios/<conta>/lixeira, cada
// um com um arquivo oculto ".<nome>.orig" com a pasta de onde veio (para Restaurar).
void pastaLixeira(char* out, size_t tam) { snprintf(out, tam, "/usuarios/%s/lixeira", config::idConta()); }
bool ehLixeira(const char* p) {
    char l[64];
    pastaLixeira(l, sizeof(l));
    return !strcmp(p, l);
}
void arquivoOrigem(const char* nome, char* out, size_t tam) {
    char l[64];
    pastaLixeira(l, sizeof(l));
    snprintf(out, tam, "%s/.%s.orig", l, nome);
}

const char* nomeLixeira() {
    const int i = apps::procurar("lixeira");
    return i >= 0 ? apps::nome(i) : "Lixeira";
}

const char* nomeCartao() { return L("Cartão SD", "SD card", "Tarjeta SD"); }

bool temConteudo(const char* caminho) {
    File d = abrir(caminho);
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
    return strcasecmp(nomeMostrado(g_e->caminho, x.nome), nomeMostrado(g_e->caminho, y.nome));
}

void juntar(char* out, size_t tam, const char* pasta, const char* nome) {
    if (!strcmp(pasta, "/")) snprintf(out, tam, "/%s", nome);
    else snprintf(out, tam, "%s/%s", pasta, nome);
}

// Ao escolher uma imagem (Personalizar, 2026-12-20), só aparecem as pastas e as imagens.
bool g_soImagens = false;
bool ehImagem(const char* n) {
    const char* p = strrchr(n, '.');
    if (!p) return false;
    return !strcasecmp(p, ".jpg") || !strcasecmp(p, ".jpeg") || !strcasecmp(p, ".png") || !strcasecmp(p, ".bmp");
}

void formatarTamanho(uint64_t b, char* out, size_t tam);
char g_livre[2][16], g_total[2][16];  // de cada disco (0 = interna), medidos ao abrir o Meu M5

void medirDiscos() {
    for (int c = 0; c < 2; c++) {
        g_livre[c][0] = 0;
        if (!montadoJ(c ? "/" : "/.c")) continue;
        if (c && !hal::sdResponde()) continue;
        const uint64_t t = c ? SD.totalBytes() : drives::cTotal(), u = c ? SD.usedBytes() : drives::cUsado();
        if (!t) continue;
        formatarTamanho(t - u, g_livre[c], sizeof(g_livre[c]));
        formatarTamanho(t, g_total[c], sizeof(g_total[c]));
    }
}

// Na lista, "11,60 GB livres"; no rodapé dos blocos, também o total.
const char* notaItem(int i) {
    if (g_itens[i].tipo != Tipo2::Disco) return nullptr;
    const int c = !ehC(g_itens[i].nome);
    if (!g_livre[c][0]) return c ? L("não responde", "not responding", "no responde") : nullptr;
    static char s[64];
    if (g_e->j.lista) snprintf(s, sizeof(s), L("%s livres", "%s free", "%s libres"), g_livre[c]);
    else snprintf(s, sizeof(s), L("%s livres de %s", "%s free of %s", "%s libres de %s"), g_livre[c], g_total[c]);
    return s;
}

void listar(Estado& e) {
    g_n = 0;
    e.semSD = false;
    if (!e.caminho[0]) {  // o aparelho: os discos (o nome do item é a raiz dele na janela)
        for (const char* raiz : {"/.c", "/"}) {
            if (!montadoJ(raiz)) continue;
            Item& it = g_itens[g_n++];
            strlcpy(it.nome, raiz, sizeof(it.nome));
            it.tipo = Tipo2::Disco;
            it.cheia = 1;
            it.marcado = false;
        }
        e.semSD = !g_n;
        medirDiscos();
        return;
    }
    File d = abrir(e.caminho);
    if (!d || !d.isDirectory()) { Serial.printf("[pastas] nao abriu %s\n", e.caminho); return; }
    bool cortada = false;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        const char* n = f.name();
        const char* barra = strrchr(n, '/');
        if (barra) n = barra + 1;
        const bool pasta = f.isDirectory();
        f.close();
        if (!visivel(e.caminho, n) || strlen(n) >= sizeof(Item::nome)) continue;
        if (g_soImagens && !pasta && !ehImagem(n)) continue;
        if (g_n >= MAX_ITENS) { cortada = true; break; }
        Item& it = g_itens[g_n++];
        strlcpy(it.nome, n, sizeof(it.nome));
        it.tipo = pasta ? Tipo2::Pasta : Tipo2::Arquivo;
        it.cheia = -1;
        it.marcado = false;
    }
    d.close();
    qsort(g_itens, g_n, sizeof(Item), comparar);
    if (cortada) Serial.printf("[pastas] %s tem mais de %d itens; mostrando os primeiros\n", e.caminho, MAX_ITENS);
}

// --- Desenho ---------------------------------------------------------------------------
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

const uint8_t* iconeItem(int i, int lado) {
    using pasta::Icone;
    Item& it = g_itens[i];
    if (it.tipo == Tipo2::Disco) return pasta::icone(Icone::Disco, lado);
    if (it.tipo == Tipo2::Arquivo) {
        const char* ponto = strrchr(it.nome, '.');
        return pasta::icone(ponto && !strcasecmp(ponto, ".txt") ? Icone::Texto : Icone::Arquivo, lado);
    }
    if (it.cheia < 0) {  // só confere as pastas que aparecem na tela
        char c[224];
        juntar(c, sizeof(c), g_e->caminho, it.nome);
        it.cheia = temConteudo(c) ? 1 : 0;
    }
    return pasta::icone(it.cheia ? Icone::Pasta : Icone::PastaVazia, lado);
}

const char* nomeItem(int i) {
    if (g_itens[i].tipo == Tipo2::Disco) return ehC(g_itens[i].nome) ? nomeInterno() : nomeCartao();
    return nomeMostrado(g_e->caminho, g_itens[i].nome);
}

int nMarcados() {
    int n = 0;
    for (int i = 0; i < g_n; i++) n += g_itens[i].marcado;
    return n;
}

// "/Usuário/Enrique/Documentos/"; no aparelho, "Meu M5". Se não couber em 'largura' (0 =
// sem limite), o começo vira "…/".
void montarCaminho(const char* caminho, char* s, size_t tam, int largura) {
    if (!caminho[0]) {
        strlcpy(s, nomeMeuM5(), tam);
    } else {
        // Os pedaços, já com o nome que aparece na tela.
        const char* partes[24];
        int np = 0;
        const bool c = ehC(caminho);
        char copia[160], pai[160];
        strlcpy(pai, c ? "/.c" : "/", sizeof(pai));
        strlcpy(copia, real(caminho), sizeof(copia));
        for (char* p = strtok(copia, "/"); p && np < 24; p = strtok(nullptr, "/")) {
            partes[np++] = nomeMostrado(pai, p);
            char prox[160];
            juntar(prox, sizeof(prox), pai, p);
            strlcpy(pai, prox, sizeof(pai));
        }
        for (int k = 0; k <= np; k++) {
            strlcpy(s, k ? "…/" : c ? (np ? "/int/" : "/int") : (np ? "/sd/" : "/sd"), tam);
            for (int i = k; i < np; i++) {
                strlcat(s, partes[i], tam);
                if (i + 1 < np) strlcat(s, "/", tam);
            }
            if (!largura || texto::largura(estilo::info(), s) <= largura) break;
            if (k == np - 1) {
                char c[240];
                cortar(estilo::info(), s, c, sizeof(c), largura);
                strlcpy(s, c, tam);
                break;
            }
        }
    }
}

void textoCaminho(const Estado& e, char* s, size_t tam) {
    if (e.lixeira && !e.selecionando) {
        strlcpy(s, nomeLixeira(), tam);
    } else if (e.selecionando) {
        const int n = nMarcados();
        snprintf(s, tam, n == 1 ? L("%d selecionado", "%d selected", "%d seleccionado")
                                : L("%d selecionados", "%d selected", "%d seleccionados"), n);
    } else {
        montarCaminho(e.caminho, s, tam, pasta::larguraTitulo(e.j));
    }
}

void desenharCaminho(const Estado& e) {
    char s[240];
    textoCaminho(e, s, sizeof(s));
    pasta::titulo(e.j, s);
}

// O que a janela padrão mostra agora: a pasta aberta.
void preparar(Estado& e) {
    e.j.n = g_n;
    e.j.marcando = e.selecionando;
    e.j.vazio = e.semSD     ? L("Cartão SD não encontrado", "SD card not found", "Tarjeta SD no encontrada")
                : e.lixeira ? L("Lixeira vazia", "Trash is empty", "Papelera vacía")
                            : L("Pasta vazia", "Empty folder", "Carpeta vacía");
    e.j.nome = nomeItem;
    e.j.icone = iconeItem;
    e.j.nota = notaItem;
    e.j.marcado = [](int i) { return g_itens[i].marcado; };
    pasta::ajustar(e.j);
}

void desenharTudo(Estado& e) {
    barra::definirJanela(true, true);  // o Instalador, aberto por cima, pode ter mudado
    preparar(e);
    char s[240];
    textoCaminho(e, s, sizeof(s));
    pasta::desenhar(e.j, s);
}

// --- Navegação -------------------------------------------------------------------------
void rolarAteFoco(Estado& e) { preparar(e); }

void irPara(Estado& e, const char* caminho, const char* focoNome) {
    strlcpy(e.caminho, caminho, sizeof(e.caminho));
    listar(e);
    e.j.foco = 0;
    if (focoNome)
        for (int i = 0; i < g_n; i++)
            if (!strcmp(g_itens[i].nome, focoNome)) { e.j.foco = i; break; }
    e.j.topo = 0;
    rolarAteFoco(e);
    Serial.printf("[pastas] %s\n", e.caminho[0] ? e.caminho : "(meu m5)");
    static char ultima[sizeof(e.caminho)] = "";
    if (strcmp(ultima, e.caminho)) registro::evento("Abriu a pasta %s", e.caminho[0] ? e.caminho : "Meu M5");
    strlcpy(ultima, e.caminho, sizeof(ultima));
}

// Volta uma pasta. Falso se já está no aparelho (o começo de tudo).
bool subir(Estado& e) {
    if (!e.caminho[0] || e.lixeira) return false;
    if (!strcmp(e.caminho, "/") || !strcmp(e.caminho, "/.c")) { irPara(e, "", nullptr); return true; }
    char pai[160], veio[64];
    strlcpy(pai, e.caminho, sizeof(pai));
    char* b = strrchr(pai, '/');
    strlcpy(veio, b + 1, sizeof(veio));
    if (b == pai) b[1] = 0;
    else *b = 0;
    irPara(e, pai, veio);
    return true;
}

void emBreve(Estado& e, const char* titulo) {
    popup::mostrar(popup::Categoria::Info, titulo, L("Em breve.", "Coming soon.", "Próximamente."));
    desenharTudo(e);
}

bool g_minimizar = false;  // o Instalador, aberto por cima, foi minimizado: a janela vai junto

void abrirItem(Estado& e) {
    if (!g_n) return;
    const Item& it = g_itens[e.j.foco];
    if (it.tipo == Tipo2::Disco) { irPara(e, it.nome, nullptr); return; }
    if (it.tipo == Tipo2::Pasta) {
        char c[160];
        if (strlen(e.caminho) + strlen(it.nome) + 2 > sizeof(c)) return;
        juntar(c, sizeof(c), e.caminho, it.nome);
        irPara(e, c, nullptr);
        return;
    }
    const size_t nNome = strlen(it.nome);
    if (aup::abrivel(it.nome)) {  // pacote de app ou projeto do UIFlow2: o Instalador
        char c[160];
        if (strlen(e.caminho) + nNome + 2 > sizeof(c)) return;
        juntar(c, sizeof(c), e.caminho, it.nome);
        app_instalador::abrir(fsDe(c), real(c));
        g_minimizar = app_instalador::pedido() == app_instalador::Pedido::Minimizar;
        if (!sistema::bloqueioPendente() && !g_minimizar) desenharTudo(e);
        return;
    }
    // PROVISÓRIO: os apps que abrem arquivos (Editor, Gravador; serão da Loja) ainda não existem.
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

// --- Operações com arquivos (menu ⋮, 2026-12-20) ----------------------------------------
// Só se muda o que está nos Documentos de uma conta que se vê (a própria; um administrador
// vê todas). No modo desenvolvedor, qualquer pasta. Copiar pode sair de qualquer lugar.
bool podeEscrever(const char* p) {
    if (!p[0]) return false;
    if (!montadoJ(p)) return false;
    if (config::aparelho().modoDesenvolvedor) return true;
    p = real(p);
    if (strncmp(p, "/usuarios/", 10)) return false;
    const char* id = p + 10;
    const char* b = strchr(id, '/');
    if (!b || strncmp(b, "/documentos", 11) || (b[11] && b[11] != '/')) return false;
    char conta[32];
    const size_t n = b - id;
    if (!n || n >= sizeof(conta)) return false;
    memcpy(conta, id, n);
    conta[n] = 0;
    return ehAdmin() || !strcmp(conta, config::idConta());
}

// Os itens em que a ação vale: os marcados (modo Selecionar) ou o que está em foco.
int alvos(const Estado& e, int* out) {
    if (!e.caminho[0] || !g_n) return 0;
    int n = 0;
    if (e.selecionando) {
        for (int i = 0; i < g_n; i++)
            if (g_itens[i].marcado) out[n++] = i;
        return n;
    }
    out[0] = e.j.foco;
    return 1;
}

bool nomeValido(const char* n) {
    if (!n[0] || n[0] == '.' || n[0] == ' ' || strlen(n) >= sizeof(Item::nome)) return false;
    if (n[strlen(n) - 1] == ' ' || n[strlen(n) - 1] == '.') return false;
    for (const char* p = n; *p; p++)
        if (strchr("/\\:*?\"<>|", *p) || (uint8_t)*p < 32) return false;
    return true;
}

// Escurece 40% um pedaço da tela (o resto da janela atrás do menu, como no protótipo).
void escurecer(int x, int y, int w, int h) {
    auto& t = hal::tela();
    constexpr int FAIXA = 8;
    uint16_t* buf = (uint16_t*)malloc(w * FAIXA * 2);
    if (!buf) return;
    for (int yy = y; yy < y + h; yy += FAIXA) {
        const int hh = (y + h - yy) < FAIXA ? (y + h - yy) : FAIXA;
        t.readRect(x, yy, w, hh, buf);  // swap565
        for (int i = 0; i < w * hh; i++) {
            const uint16_t v = (buf[i] >> 8) | (buf[i] << 8);
            const uint16_t r = ((v >> 11) * 3) / 5, g = (((v >> 5) & 63) * 3) / 5, b = ((v & 31) * 3) / 5;
            const uint16_t o = (r << 11) | (g << 5) | b;
            buf[i] = (o >> 8) | (o << 8);
        }
        t.pushImage(x, yy, w, hh, (const lgfx::swap565_t*)buf);
    }
    free(buf);
}

// Caixa de texto para um nome (Nova pasta, Renomear). Falso se cancelou.
bool pedirNome(const char* titulo, const char* inicial, char* out, size_t tam) {
    auto& t = hal::tela();
    constexpr int BX = 20, BY = 38, BW = 200, BH = 70;
    t.fillRoundRect(BX, BY, BW, BH, 3, corFundo());
    t.drawRoundRect(BX, BY, BW, BH, 3, seletor::cor());
    texto::desenhar(Fundo::cor(corFundo()), Fonte::M12, titulo, BX + 8, BY + 4, corTexto());
    texto::desenhar(Fundo::cor(corFundo()), Fonte::R12,
                    L("Enter confirma · Esc cancela", "Enter confirms · Esc cancels", "Enter confirma · Esc cancela"),
                    BX + 8, BY + 52, corApagada());
    campo::Campo c;
    c.xFixo = BX + 8;
    c.y = BY + 24;
    c.largura = BW - 16;
    c.altura = 22;
    c.fonte = Fonte::R12;
    c.corTexto = 0x3186;
    c.max = sizeof(c.buf) - 3;
    strlcpy(c.buf, inicial, sizeof(c.buf));
    c.tam = strlen(c.buf);
    campo::desenharCampo(c);
    while (true) {
        sistema::tick();
        if (sistema::bloqueioPendente()) return false;
        campo::piscar(c);
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != Tipo::Tecla) continue;
            if (ev.ehEsc()) return false;
            if (ev.tecla == Tecla::Enter) {
                if (!c.tam) continue;
                strlcpy(out, c.buf, tam);
                return true;
            }
            campo::editar(c, ev);
        }
        delay(10);
    }
}

void erro(const char* msg) { popup::mostrar(popup::Categoria::Erro, L("Arquivos", "Files", "Archivos"), msg); }

// "nome (2).txt" se "nome.txt" já existe na pasta.
// Um nome comprido perde o fim da base, nunca o número: sem ele, a cópia cairia em cima do original.
bool nomeLivre(const char* pasta, const char* nome, char* out, size_t tam) {
    char c[224];
    juntar(c, sizeof(c), pasta, nome);
    strlcpy(out, nome, tam);
    if (!existeJ(c)) return true;
    const char* ponto = strrchr(nome, '.');
    const size_t base = ponto && ponto != nome ? (size_t)(ponto - nome) : strlen(nome);
    for (int k = 2; k < 100; k++) {
        char fim[72];
        const size_t nf = snprintf(fim, sizeof(fim), " (%d)%s", k, nome + base);
        if (nf + 2 > tam) return false;
        size_t b = base;
        if (b + nf + 1 > tam) {
            b = tam - 1 - nf;
            while (b > 0 && ((uint8_t)nome[b] & 0xC0) == 0x80) b--;  // não corta no meio de um acento
        }
        snprintf(out, tam, "%.*s%s", (int)b, nome, fim);
        juntar(c, sizeof(c), pasta, out);
        if (!existeJ(c)) return true;
    }
    return false;
}

bool copiarArquivo(const char* de, const char* para, uint8_t* buf, size_t tb) {
    File a = abrir(de, FILE_READ);
    if (!a) return false;
    File b = abrir(para, FILE_WRITE);
    if (!b) { a.close(); return false; }
    // read() devolve 0 tanto no fim quanto num erro do cartão: quem diz o fim é o tamanho. Quem
    // chama pode apagar a origem depois, então confere também o que ficou gravado.
    const size_t total = a.size();
    size_t feito = 0;
    while (feito < total) {
        const size_t n = a.read(buf, tb);
        if (!n || b.write(buf, n) != n) break;
        feito += n;
        sistema::tick();
    }
    a.close();
    b.close();
    bool ok = feito == total;
    if (ok) {
        File f = abrir(para);
        ok = f && f.size() == total;
        if (f) f.close();
    }
    if (!ok) removerJ(para);
    return ok;
}

bool copiarTudo(const char* de, const char* para, uint8_t* buf, size_t tb, int nivel = 0) {
    File d = abrir(de);
    if (!d) return false;
    if (!d.isDirectory()) { d.close(); return copiarArquivo(de, para, buf, tb); }
    if (nivel > 12 || !criarPastaJ(para)) { d.close(); return false; }
    bool ok = true;
    for (File f = d.openNextFile(); f && ok; f = d.openNextFile()) {
        const char* n = f.name();
        const char* barra = strrchr(n, '/');
        if (barra) n = barra + 1;
        // Fora da pilha: isto se repete a cada pasta dentro de pasta.
        std::unique_ptr<char[]> nomes(new (std::nothrow) char[2 * 224]);
        if (!nomes) { f.close(); ok = false; break; }
        char *a = nomes.get(), *b = a + 224;
        juntar(a, 224, de, n);
        juntar(b, 224, para, n);
        f.close();
        ok = copiarTudo(a, b, buf, tb, nivel + 1);
    }
    d.close();
    return ok;
}

// 'para' é a própria 'de', ou fica dentro dela: copiar não teria fim e mover perderia a pasta.
bool dentroDeSi(const char* de, const char* para) {
    const size_t n = strlen(de);
    return !strncasecmp(para, de, n) && (!para[n] || para[n] == '/');
}

// Mover: no mesmo disco, renomeia; de um disco para o outro, copia e apaga a origem.
bool moverJ(const char* de, const char* para, uint8_t* buf, size_t tb) {
    if (ehC(de) == ehC(para)) return fsDe(de).rename(real(de), real(para));
    if (!copiarTudo(de, para, buf, tb)) { apagarTudoJ(para); return false; }
    return apagarTudoJ(de);
}
bool moverJ(const char* de, const char* para) {
    if (ehC(de) == ehC(para)) return montadoJ(de) && fsDe(de).rename(real(de), real(para));
    uint8_t* buf = (uint8_t*)malloc(2048);
    if (!buf) return false;
    const bool ok = moverJ(de, para, buf, 2048);
    free(buf);
    return ok;
}

void sairSelecao(Estado& e) {
    e.selecionando = false;
    for (int i = 0; i < g_n; i++) g_itens[i].marcado = false;
}

// --- Desfazer (Ctrl + Z) e refazer (Ctrl + Y) -----------------------------------------------
// Tudo vira um "mover": colar movendo, renomear, mandar para a Lixeira e restaurar já são; o que
// foi criado (cópia, pasta nova) é desfeito indo para a Lixeira, nunca apagado de vez. Só
// "Excluir definitivo" não tem volta.
struct Passo { String de, para; };  // de vazio: foi criado ("para" não existia)
struct Mudanca { std::vector<Passo> passos; };
std::vector<Mudanca> g_diario;
size_t g_feitas = 0;  // as primeiras g_feitas estão feitas; as outras, desfeitas
char g_diarioConta[24] = "";
constexpr size_t DIARIO_MAX = 8, DIARIO_BYTES = 10 * 1024;

void limparDiario() {
    g_diario.clear();
    g_diario.shrink_to_fit();
    g_feitas = 0;
}

void anotar(Mudanca&& m) {
    if (m.passos.empty()) return;
    if (strcmp(g_diarioConta, config::idConta())) limparDiario();
    strlcpy(g_diarioConta, config::idConta(), sizeof(g_diarioConta));
    g_diario.resize(g_feitas);
    g_diario.push_back(std::move(m));
    auto bytes = [] {
        size_t b = 0;
        for (const Mudanca& x : g_diario)
            for (const Passo& p : x.passos) b += p.de.length() + p.para.length() + 2 * sizeof(String) + 16;
        return b;
    };
    while (!g_diario.empty() && (g_diario.size() > DIARIO_MAX || bytes() > DIARIO_BYTES)) g_diario.erase(g_diario.begin());
    g_feitas = g_diario.size();
}

void separarCaminho(const char* c, char* pasta, size_t tam, char* nome, size_t tn) {
    strlcpy(pasta, c, tam);
    char* b = strrchr(pasta, '/');
    strlcpy(nome, b ? b + 1 : c, tn);
    if (b) b[b == pasta ? 1 : 0] = 0;
}

// Move e cuida do arquivo que guarda de onde veio cada item da Lixeira.
bool moverComOrigem(const char* de, const char* para) {
    if (!moverJ(de, para)) return false;
    char pd[224], pp[224], nd[64], np[64], orig[224];
    separarCaminho(de, pd, sizeof(pd), nd, sizeof(nd));
    separarCaminho(para, pp, sizeof(pp), np, sizeof(np));
    if (ehLixeira(pd)) { arquivoOrigem(nd, orig, sizeof(orig)); removerJ(orig); }
    if (ehLixeira(pp)) {
        arquivoOrigem(np, orig, sizeof(orig));
        File f = SD.open(orig, FILE_WRITE);
        if (f) { f.print(pd); f.close(); }
    }
    return true;
}

// Um recado curto no lugar do caminho.
void recado(Estado& e, const char* s) {
    pasta::titulo(e.j, s);
    delay(700);
    desenharCaminho(e);
}

void desfazer(Estado& e, bool refazer) {
    const bool minha = !strcmp(g_diarioConta, config::idConta());
    if (!minha || (refazer ? g_feitas >= g_diario.size() : !g_feitas)) {
        recado(e, refazer ? L("Nada para refazer", "Nothing to redo", "Nada que rehacer")
                          : L("Nada para desfazer", "Nothing to undo", "Nada que deshacer"));
        return;
    }
    Mudanca& m = g_diario[refazer ? g_feitas : g_feitas - 1];
    int falhas = 0;
    char foco[64] = "", pasta[224];
    for (size_t k = 0; k < m.passos.size(); k++) {
        Passo& p = m.passos[refazer ? k : m.passos.size() - 1 - k];
        if (!refazer && !p.de.length()) {  // foi criado: vai para a Lixeira
            char l[64], n[64], livre[64], c[224];
            pastaLixeira(l, sizeof(l));
            if (!hal::sdMontado()) { falhas++; continue; }
            if (!SD.exists(l)) SD.mkdir(l);
            separarCaminho(p.para.c_str(), pasta, sizeof(pasta), n, sizeof(n));
            if (!nomeLivre(l, n, livre, sizeof(livre))) { falhas++; continue; }
            juntar(c, sizeof(c), l, livre);
            p.de = c;
        }
        const char* a = refazer ? p.de.c_str() : p.para.c_str();
        const char* b = refazer ? p.para.c_str() : p.de.c_str();
        if (!existeJ(a) || existeJ(b) || !moverComOrigem(a, b)) { falhas++; continue; }
        separarCaminho(b, pasta, sizeof(pasta), foco, sizeof(foco));
    }
    if (refazer) g_feitas++; else g_feitas--;
    registro::evento("%s nos Arquivos (%u item(ns))", refazer ? "Refez" : "Desfez", (unsigned)m.passos.size());
    // A pasta aberta pode ter sido a que saiu.
    char onde[sizeof(e.caminho)];
    strlcpy(onde, e.caminho[0] && !e.lixeira && !existeJ(e.caminho) ? e.base : e.caminho, sizeof(onde));
    sairSelecao(e);
    irPara(e, onde, foco);
    if (falhas) erro(L("Alguns itens não puderam voltar.", "Some items could not be reverted.",
                       "Algunos elementos no pudieron volver."));
}

// Área de transferência de Copiar e Mover: a pasta de origem e os nomes (só com a janela aberta).
struct Clip {
    char conta[24] = "";
    char pasta[160] = "";
    char (*nomes)[64] = nullptr;
    int n = 0;
    bool mover = false;
} g_clip;

void limparClip() {
    free(g_clip.nomes);
    g_clip.nomes = nullptr;
    g_clip.n = 0;
}

void guardar(Estado& e, bool mover, bool avisar = true) {
    int idx[MAX_ITENS];
    const int n = alvos(e, idx);
    if (!n) return;
    limparClip();
    g_clip.nomes = (char(*)[64])malloc(n * 64);
    if (!g_clip.nomes) { erro(L("Sem memória.", "Out of memory.", "Sin memoria.")); return; }
    for (int k = 0; k < n; k++) strlcpy(g_clip.nomes[k], g_itens[idx[k]].nome, 64);
    g_clip.n = n;
    g_clip.mover = mover;
    strlcpy(g_clip.pasta, e.caminho, sizeof(g_clip.pasta));
    strlcpy(g_clip.conta, config::idConta(), sizeof(g_clip.conta));
    sairSelecao(e);
    if (!avisar) return;
    popup::mostrar(popup::Categoria::Info, mover ? L("Mover", "Move", "Mover") : L("Copiar", "Copy", "Copiar"),
                   e.lixeira ? L("Abra a pasta de destino nos Arquivos e escolha Colar no menu de opções.",
                                 "Open the destination folder in Files and choose Paste in the options menu.",
                                 "Abre la carpeta de destino en Archivos y elige Pegar en el menú de opciones.")
                             : L("Abra a pasta de destino e escolha Colar no menu de opções.",
                                 "Open the destination folder and choose Paste in the options menu.",
                                 "Abre la carpeta de destino y elige Pegar en el menú de opciones."));
}

void colar(Estado& e) {
    if (!g_clip.n) return;
    uint8_t* buf = (uint8_t*)malloc(2048);
    if (!buf) { erro(L("Sem memória.", "Out of memory.", "Sin memoria.")); return; }
    pasta::titulo(e.j, g_clip.mover ? L("Movendo…", "Moving…", "Moviendo…") : L("Copiando…", "Copying…", "Copiando…"));
    int falhas = 0;
    Mudanca m;
    char primeiro[64] = "";
    for (int k = 0; k < g_clip.n; k++) {
        char de[224], para[224], nome[64];
        juntar(de, sizeof(de), g_clip.pasta, g_clip.nomes[k]);
        // Uma pasta não vai para dentro dela mesma.
        const size_t ld = strlen(de);
        if (!strncmp(e.caminho, de, ld) && (e.caminho[ld] == 0 || e.caminho[ld] == '/')) { falhas++; continue; }
        if (g_clip.mover && !strcmp(g_clip.pasta, e.caminho)) continue;  // já está aqui
        if (!nomeLivre(e.caminho, g_clip.nomes[k], nome, sizeof(nome))) { falhas++; continue; }
        juntar(para, sizeof(para), e.caminho, nome);
        const bool ok = g_clip.mover ? moverJ(de, para, buf, 2048) : copiarTudo(de, para, buf, 2048);
        if (!ok) { falhas++; Serial.printf("[pastas] falhou: %s -> %s\n", de, para); continue; }
        if (g_clip.mover && ehLixeira(g_clip.pasta)) {  // saiu da Lixeira: não tem mais origem
            char orig[224];
            arquivoOrigem(g_clip.nomes[k], orig, sizeof(orig));
            removerJ(orig);
        }
        if (!primeiro[0]) strlcpy(primeiro, nome, sizeof(primeiro));
        m.passos.push_back({g_clip.mover ? String(de) : String(), String(para)});
    }
    free(buf);
    registro::evento("%s %u item(ns) para %s (falhas: %d)", g_clip.mover ? "Moveu" : "Copiou", (unsigned)m.passos.size(),
                     e.caminho, falhas);
    anotar(std::move(m));
    if (g_clip.mover) limparClip();  // movido: a origem não existe mais
    irPara(e, e.caminho, primeiro[0] ? primeiro : nullptr);
    if (falhas) erro(L("Alguns itens não puderam ser colados.", "Some items could not be pasted.",
                       "Algunos elementos no se pudieron pegar."));
}

void novaPasta(Estado& e) {
    char nome[64];
    if (!pedirNome(L("Nova pasta", "New folder", "Nueva carpeta"), "", nome, sizeof(nome))) return;
    char c[224];
    juntar(c, sizeof(c), e.caminho, nome);
    if (!nomeValido(nome)) { erro(L("Esse nome não pode ser usado.", "That name can't be used.", "Ese nombre no se puede usar.")); return; }
    if (existeJ(c)) { erro(L("Já existe um item com esse nome.", "An item with that name already exists.", "Ya existe un elemento con ese nombre.")); return; }
    if (!criarPastaJ(c)) { erro(L("Não foi possível criar a pasta.", "Couldn't create the folder.", "No se pudo crear la carpeta.")); return; }
    registro::evento("Criou a pasta %s", c);
    Mudanca m;
    m.passos.push_back({String(), String(c)});
    anotar(std::move(m));
    irPara(e, e.caminho, nome);
}

void renomear(Estado& e) {
    int idx[MAX_ITENS];
    const int n = alvos(e, idx);
    if (n != 1) {
        popup::mostrar(popup::Categoria::Info, L("Renomear", "Rename", "Renombrar"),
                       L("Escolha um item só.", "Choose a single item.", "Elige un solo elemento."));
        return;
    }
    const Item& it = g_itens[idx[0]];
    char nome[64];
    if (!pedirNome(L("Renomear", "Rename", "Renombrar"), it.nome, nome, sizeof(nome)) || !strcmp(nome, it.nome)) return;
    if (!nomeValido(nome)) { erro(L("Esse nome não pode ser usado.", "That name can't be used.", "Ese nombre no se puede usar.")); return; }
    char de[224], para[224];
    juntar(de, sizeof(de), e.caminho, it.nome);
    juntar(para, sizeof(para), e.caminho, nome);
    if (strcasecmp(nome, it.nome) && existeJ(para)) { erro(L("Já existe um item com esse nome.", "An item with that name already exists.", "Ya existe un elemento con ese nombre.")); return; }
    if (!fsDe(de).rename(real(de), real(para))) { erro(L("Não foi possível renomear.", "Couldn't rename.", "No se pudo renombrar.")); return; }
    registro::evento("Renomeou %s para %s", de, nome);
    Mudanca m;
    m.passos.push_back({String(de), String(para)});
    anotar(std::move(m));
    sairSelecao(e);
    irPara(e, e.caminho, nome);
}

void excluir(Estado& e) {
    int idx[MAX_ITENS];
    const int n = alvos(e, idx);
    if (!n) return;
    char msg[160];
    if (n == 1) snprintf(msg, sizeof(msg), L("Excluir \"%s\"? Não dá para desfazer.", "Delete \"%s\"? This can't be undone.",
                                           "¿Eliminar \"%s\"? No se puede deshacer."), g_itens[idx[0]].nome);
    else snprintf(msg, sizeof(msg), L("Excluir %d itens? Não dá para desfazer.", "Delete %d items? This can't be undone.",
                                    "¿Eliminar %d elementos? No se puede deshacer."), n);
    if (popup::mostrar(popup::Categoria::Decisao, L("Excluir", "Delete", "Eliminar"), msg, true) != popup::Escolha::Sim) return;
    int falhas = 0;
    for (int k = 0; k < n; k++) {
        const Item& it = g_itens[idx[k]];
        char c[224];
        juntar(c, sizeof(c), e.caminho, it.nome);
        const bool ok = it.tipo == Tipo2::Pasta ? apagarTudoJ(c) : removerJ(c);
        if (!ok) falhas++;
        else if (e.lixeira) {
            char orig[224];
            arquivoOrigem(it.nome, orig, sizeof(orig));
            removerJ(orig);
        }
    }
    const int foco = e.j.foco;
    registro::evento("Excluiu de vez %d item(ns) de %s", n - falhas, e.caminho);
    sairSelecao(e);
    irPara(e, e.caminho, nullptr);
    e.j.foco = foco < g_n ? foco : (g_n ? g_n - 1 : 0);
    rolarAteFoco(e);
    if (falhas) erro(L("Alguns itens não puderam ser excluídos.", "Some items could not be deleted.",
                       "Algunos elementos no se pudieron eliminar."));
}

// Excluir nos Arquivos: vai para a Lixeira da conta (dá para restaurar).
void paraLixeira(Estado& e) {
    int idx[MAX_ITENS];
    const int n = alvos(e, idx);
    if (!n) return;
    char l[64];
    pastaLixeira(l, sizeof(l));
    if (!hal::sdMontado()) {  // a Lixeira fica no cartão: sem ele, só excluir de vez
        excluir(e);
        return;
    }
    if (!SD.exists(l)) SD.mkdir(l);
    int falhas = 0;
    Mudanca m;
    for (int k = 0; k < n; k++) {
        const Item& it = g_itens[idx[k]];
        char de[224], para[224], nome[64];
        juntar(de, sizeof(de), e.caminho, it.nome);
        if (!nomeLivre(l, it.nome, nome, sizeof(nome))) { falhas++; continue; }
        juntar(para, sizeof(para), l, nome);
        if (!moverComOrigem(de, para)) { falhas++; continue; }
        m.passos.push_back({String(de), String(para)});
    }
    registro::evento("Mandou %d item(ns) de %s para a Lixeira", n - falhas, e.caminho);
    anotar(std::move(m));
    const int foco = e.j.foco;
    sairSelecao(e);
    irPara(e, e.caminho, nullptr);
    e.j.foco = foco < g_n ? foco : (g_n ? g_n - 1 : 0);
    rolarAteFoco(e);
    Serial.printf("[pastas] %d item(ns) para a lixeira\n", n - falhas);
    if (falhas) erro(L("Alguns itens não puderam ser excluídos.", "Some items could not be deleted.",
                       "Algunos elementos no se pudieron eliminar."));
}

// Restaurar: de volta para a pasta de onde veio (ou para os Documentos, se ela não existe mais).
void restaurarItens(Estado& e) {
    int idx[MAX_ITENS];
    const int n = alvos(e, idx);
    if (!n) return;
    int falhas = 0;
    bool paraDocs = false;
    Mudanca m;
    for (int k = 0; k < n; k++) {
        const Item& it = g_itens[idx[k]];
        char orig[224], pasta[160] = "", de[224], para[224], nome[64];
        arquivoOrigem(it.nome, orig, sizeof(orig));
        File f = SD.open(orig, FILE_READ);
        if (f) {
            const int m = f.readBytes(pasta, sizeof(pasta) - 1);
            pasta[m > 0 ? m : 0] = 0;
            f.close();
        }
        File d = pasta[0] == '/' && !strstr(pasta, "/..") ? abrir(pasta) : File();
        const bool existe = d && d.isDirectory();
        if (d) d.close();
        if (!existe || !podeEscrever(pasta)) {
            strlcpy(pasta, e.base, sizeof(pasta));
            paraDocs = true;
        }
        juntar(de, sizeof(de), e.caminho, it.nome);
        if (!nomeLivre(pasta, it.nome, nome, sizeof(nome))) { falhas++; continue; }
        juntar(para, sizeof(para), pasta, nome);
        if (!moverComOrigem(de, para)) { falhas++; continue; }
        m.passos.push_back({String(de), String(para)});
    }
    registro::evento("Restaurou %d item(ns) da Lixeira", n - falhas);
    anotar(std::move(m));
    sairSelecao(e);
    irPara(e, e.caminho, nullptr);
    if (falhas) erro(L("Alguns itens não puderam ser restaurados.", "Some items could not be restored.",
                       "Algunos elementos no se pudieron restaurar."));
    else if (paraDocs)
        popup::mostrar(popup::Categoria::Info, L("Restaurar", "Restore", "Restaurar"),
                       L("A pasta de origem não existe mais: o item foi para os Documentos.",
                         "The original folder no longer exists: the item went to Documents.",
                         "La carpeta de origen ya no existe: el elemento fue a Documentos."));
}

// Tamanho de uma pasta (com tudo dentro), parando em 2000 itens para não travar.
void somar(const char* c, uint64_t& bytes, int& itens, int nivel = 0) {
    File d = abrir(c);
    if (!d) return;
    if (!d.isDirectory()) { bytes += d.size(); d.close(); return; }
    for (File f = d.openNextFile(); f && itens < 2000; f = d.openNextFile()) {
        itens++;
        if (f.isDirectory() && nivel < 12) {
            const char* n = f.name();
            const char* barra = strrchr(n, '/');
            if (barra) n = barra + 1;
            char a[224];
            juntar(a, sizeof(a), c, n);
            f.close();
            somar(a, bytes, itens, nivel + 1);
        } else {
            bytes += f.size();
            f.close();
        }
    }
    d.close();
}

void formatarTamanho(uint64_t b, char* out, size_t tam) {
    const bool pt = idioma::atual() != idioma::Lingua::En;
    if (b < 1024) snprintf(out, tam, "%u B", (unsigned)b);
    else if (b < 1024 * 1024) snprintf(out, tam, "%.1f KB", b / 1024.0);
    else if (b < 1024ull * 1024 * 1024) snprintf(out, tam, "%.1f MB", b / 1048576.0);
    else snprintf(out, tam, "%.2f GB", b / 1073741824.0);
    if (pt) for (char* p = out; *p; p++) if (*p == '.') *p = ',';
}

void detalhes(Estado& e) {
    if (!g_n) return;
    const Item& it = g_itens[e.j.foco];
    char msg[400], tam[24], local[240];
    if (it.tipo == Tipo2::Disco) {
        char livre[24], usado[24], total[24];
        const bool c = ehC(it.nome);
        const uint64_t u = c ? drives::cUsado() : SD.usedBytes(), t = c ? drives::cTotal() : SD.totalBytes();
        formatarTamanho(t > u ? t - u : 0, livre, sizeof(livre));
        formatarTamanho(u, usado, sizeof(usado));
        formatarTamanho(t, total, sizeof(total));
        snprintf(msg, sizeof(msg), L("Livre: %s\nUsado: %s\nTotal: %s", "Free: %s\nUsed: %s\nTotal: %s", "Libre: %s\nUsado: %s\nTotal: %s"),
                 livre, usado, total);
        popup::comBarra(t ? (int)(u * 100 / t) : 0);
        char tit[64];
        strlcpy(tit, nomeItem(e.j.foco), sizeof(tit));
        popup::mostrar(popup::Categoria::Info, tit, msg);
        return;
    }
    char c[224];
    juntar(c, sizeof(c), e.caminho, it.nome);
    uint64_t bytes = 0;
    int itens = 0;
    if (it.tipo == Tipo2::Pasta) {
        pasta::titulo(e.j, L("Calculando…", "Calculating…", "Calculando…"));
        somar(c, bytes, itens);
    }
    time_t quando = 0;
    File f = abrir(c);
    if (f) {
        if (it.tipo != Tipo2::Pasta) bytes = f.size();
        quando = f.getLastWrite();
        f.close();
    }
    formatarTamanho(bytes, tam, sizeof(tam));
    char data[40];
    if (quando > 978307200) {  // depois de 2001: a hora estava acertada quando foi gravado
        struct tm tm;
        localtime_r(&quando, &tm);
        strftime(data, sizeof(data), "%d/%m/%Y %H:%M", &tm);
    } else {
        strlcpy(data, L("desconhecida", "unknown", "desconocida"), sizeof(data));
    }
    montarCaminho(e.caminho, local, sizeof(local), 0);
    const char* tipo = it.tipo == Tipo2::Pasta ? L("pasta", "folder", "carpeta") : L("arquivo", "file", "archivo");
    if (it.tipo == Tipo2::Pasta)
        snprintf(msg, sizeof(msg), L("Tipo: %s\nTamanho: %s (%d itens)\nModificado: %s\nLocal: %s",
                                     "Type: %s\nSize: %s (%d items)\nModified: %s\nLocation: %s",
                                     "Tipo: %s\nTamaño: %s (%d elementos)\nModificado: %s\nUbicación: %s"),
                 tipo, tam, itens, data, local);
    else
        snprintf(msg, sizeof(msg), L("Tipo: %s\nTamanho: %s\nModificado: %s\nLocal: %s",
                                     "Type: %s\nSize: %s\nModified: %s\nLocation: %s",
                                     "Tipo: %s\nTamaño: %s\nModificado: %s\nUbicación: %s"),
                 tipo, tam, data, local);
    char tit[64];
    strlcpy(tit, nomeItem(e.j.foco), sizeof(tit));
    popup::mostrar(popup::Categoria::Info, tit, msg);
}

// --- Menu ⋮ (protótipo de 2026-12-20) -------------------------------------------------------
// Painel à direita (x 113 a 239) com a janela atrás escurecida; 7 itens por tela, rola.
enum class Acao : int8_t {
    Nenhuma = -1, Colar, NovaPasta, Selecionar, SelecionarTudo, Mover, Excluir, Recortar, Copiar, Renomear, Atalho,
    Detalhes, Restaurar, ExcluirDefinitivo
};
constexpr int MENU_X = 113, MENU_Y0 = 21, MENU_LINHAS = 7;

const uint8_t* iconeAcao(Acao a, const Estado& e) {
    switch (a) {
        case Acao::Colar: return mn_colar;
        case Acao::NovaPasta: return mn_nova_pasta;
        case Acao::Selecionar: return e.selecionando ? mn_desselecionar : mn_selecionar;
        case Acao::SelecionarTudo: return mn_selecionar_tudo;
        case Acao::Mover: return mn_mover;
        case Acao::Excluir: return mn_excluir;
        case Acao::Recortar: return mn_recortar;
        case Acao::Copiar: return mn_copiar;
        case Acao::Renomear: return mn_renomear;
        case Acao::Atalho: return mn_atalho;
        case Acao::Detalhes: return mn_detalhes;
        case Acao::Restaurar: return mn_restaurar;
        case Acao::ExcluirDefinitivo: return mn_excluir_def;
        default: return nullptr;
    }
}

const char* nomeAcao(Acao a, const Estado& e) {
    switch (a) {
        case Acao::Colar: return L("Colar", "Paste", "Pegar");
        case Acao::NovaPasta: return L("Nova pasta", "New folder", "Nueva carpeta");
        case Acao::Selecionar: return e.selecionando ? L("Sair da seleção", "Stop selecting", "Salir de la selección")
                                                     : L("Selecionar", "Select", "Seleccionar");
        case Acao::SelecionarTudo: return L("Selecionar tudo", "Select all", "Seleccionar todo");
        case Acao::Mover: return L("Mover", "Move", "Mover");
        case Acao::Excluir: return L("Excluir", "Delete", "Eliminar");
        case Acao::Recortar: return L("Recortar", "Cut", "Cortar");
        case Acao::ExcluirDefinitivo: return L("Excluir definitivo", "Delete forever", "Eliminar definitivamente");
        case Acao::Copiar: return L("Copiar", "Copy", "Copiar");
        case Acao::Renomear: return L("Renomear", "Rename", "Renombrar");
        case Acao::Atalho: return L("Adicionar à tela inicial", "Add to home screen", "Añadir a inicio");
        case Acao::Detalhes: return L("Detalhes", "Details", "Detalles");
        case Acao::Restaurar: return L("Restaurar", "Restore", "Restaurar");
        default: return "";
    }
}

bool acaoAtiva(Acao a, const Estado& e) {
    int idx[MAX_ITENS];
    const int n = alvos(e, idx);
    const bool aqui = e.lixeira || podeEscrever(e.caminho);
    switch (a) {
        case Acao::Colar: return aqui;
        case Acao::NovaPasta: return aqui;
        case Acao::Selecionar: return (e.lixeira || e.caminho[0]) && g_n;
        case Acao::SelecionarTudo: return (e.lixeira || e.caminho[0]) && g_n;
        case Acao::Mover: case Acao::Excluir: case Acao::Recortar: return n && aqui;
        case Acao::ExcluirDefinitivo: return n > 0;
        case Acao::Renomear: return n == 1 && aqui;
        case Acao::Copiar: return n > 0;
        case Acao::Atalho: return n == 1;
        case Acao::Detalhes: return g_n > 0;
        case Acao::Restaurar: return n > 0;
        default: return false;
    }
}

// curto: só as ações de um item (a Lixeira, com Enter ou Opt num item).
Acao menu(Estado& e, bool curto) {
    Acao itens[14];
    int n = 0;
    if (e.lixeira) {
        itens[n++] = Acao::ExcluirDefinitivo;
        if (!curto) {
            itens[n++] = Acao::Selecionar;
            itens[n++] = Acao::SelecionarTudo;
        }
        itens[n++] = Acao::Restaurar;
        itens[n++] = Acao::Mover;
    } else {
        if (g_clip.n && !strcmp(g_clip.conta, config::idConta())) itens[n++] = Acao::Colar;
        for (Acao a : {Acao::NovaPasta, Acao::Selecionar, Acao::SelecionarTudo, Acao::Mover, Acao::Excluir,
                       Acao::Recortar, Acao::Copiar, Acao::Renomear, Acao::Atalho, Acao::Detalhes})
            itens[n++] = a;
    }
    bool ativo[14];
    int foco = -1;
    for (int i = 0; i < n; i++) {
        ativo[i] = acaoAtiva(itens[i], e);
        if (foco < 0 && ativo[i]) foco = i;
    }
    if (foco < 0) foco = 0;
    int topo = 0;
    const char* nomes[14];
    atalho::Marca marcas[14];
    for (int i = 0; i < n; i++) nomes[i] = ativo[i] ? nomeAcao(itens[i], e) : nullptr;
    atalho::escolher(nomes, n, marcas);
    auto& t = hal::tela();
    barra::definirFoco({});
    const int A = barra::altura();
    escurecer(0, A, MENU_X, 135 - A);
    auto desenhar = [&]() {
        t.fillRect(MENU_X, A, 240 - MENU_X, 135 - A, corFundo());
        alvo::painel(MENU_X, A, 240 - MENU_X, 135 - A, 239, 134);
        for (int l = 0; l < MENU_LINHAS && topo + l < n; l++) {
            const int i = topo + l, y = MENU_Y0 + l * linha::PASSO;
            char buf[48];
            cortar(linha::fonte(i == foco), nomeAcao(itens[i], e), buf, sizeof(buf), 240 - MENU_X - linha::TEXTO_X - 2);
            const uint16_t c = ativo[i] ? corTexto() : corApagada();
            linha::desenhar(iconeAcao(itens[i], e), buf, MENU_X, y, i == foco, c, corFundo(), marcas[i].pos,
                            nomeAcao(itens[i], e));
        }
    };
    desenhar();
    while (true) {
        sistema::tick();
        if (sistema::bloqueioPendente()) return Acao::Nenhuma;
        barra::atualizar();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != Tipo::Tecla) continue;
            const Tecla s = seta(ev);
            if (ev.ehEsc() || ev.tecla == Tecla::Del || s == Tecla::Esquerda) return Acao::Nenhuma;
            if (ev.tecla == Tecla::Enter) {
                if (ativo[foco]) return itens[foco];
                continue;
            }
            const int letra = atalho::achar(marcas, n, ev);
            if (letra >= 0) return itens[letra];
            int d = s == Tecla::Cima ? -1 : (s == Tecla::Baixo || ev.tecla == Tecla::Tab) ? 1 : 0;
            if (!d) continue;
            int k = foco;
            for (int passo = 0; passo < n; passo++) {
                k = (k + d + n) % n;
                if (ativo[k]) break;
            }
            foco = k;
            if (foco < topo) topo = foco;
            if (foco >= topo + MENU_LINHAS) topo = foco - MENU_LINHAS + 1;
            desenhar();
        }
        delay(10);
    }
}

void executarAcao(Estado& e, Acao a) {
    switch (a) {
        case Acao::Colar: colar(e); break;
        case Acao::NovaPasta: novaPasta(e); break;
        case Acao::Selecionar:
            if (e.selecionando) sairSelecao(e);
            else {
                e.selecionando = true;
                e.j.zona = Zona::Itens;
            }
            break;
        case Acao::SelecionarTudo:
            e.selecionando = true;
            e.j.zona = Zona::Itens;
            for (int i = 0; i < g_n; i++) g_itens[i].marcado = true;
            break;
        case Acao::Mover: guardar(e, true); break;
        case Acao::Recortar: guardar(e, true, false); break;  // como o Ctrl + X: guarda sem o aviso
        case Acao::Copiar: guardar(e, false); break;
        case Acao::ExcluirDefinitivo: excluir(e); break;
        case Acao::Excluir:
            if (e.lixeira) excluir(e);  // na Lixeira, apaga de vez
            else paraLixeira(e);
            break;
        case Acao::Restaurar: restaurarItens(e); break;
        case Acao::Renomear: renomear(e); break;
        case Acao::Atalho:
            // PROVISÓRIO: a área de trabalho ainda só guarda apps, não atalhos para pastas.
            popup::mostrar(popup::Categoria::Info, nomeAcao(a, e), L("Em breve.", "Coming soon.", "Próximamente."));
            break;
        case Acao::Detalhes: detalhes(e); break;
        default: break;
    }
    desenharTudo(e);
}

void executarMenu(Estado& e, bool curto = false) { executarAcao(e, menu(e, curto)); }

// Ctrl + A, C, X, V, Z e Y na lista: o mesmo que no menu, com um recado curto no caminho.
void comCtrl(Estado& e, char k) {
    const Acao a = k == 'a' ? Acao::SelecionarTudo : k == 'c' ? Acao::Copiar : k == 'x' ? Acao::Recortar
                 : k == 'v' ? Acao::Colar : Acao::Nenhuma;
    if (k == 'z' || k == 'y') {
        desfazer(e, k == 'y');
        desenharTudo(e);
        return;
    }
    if (a == Acao::Nenhuma) return;
    if (a == Acao::Colar && (e.lixeira || !g_clip.n || strcmp(g_clip.conta, config::idConta()))) {
        recado(e, L("Nada para colar", "Nothing to paste", "Nada que pegar"));
        return;
    }
    if (!acaoAtiva(a, e)) { recado(e, L("Aqui não dá", "Not available here", "Aquí no se puede")); return; }
    int idx[MAX_ITENS];
    const int n = alvos(e, idx);
    if (a == Acao::Copiar) { guardar(e, false, false); desenharTudo(e); }
    else executarAcao(e, a);
    if (a == Acao::Copiar || a == Acao::Recortar) {
        char s[40];
        snprintf(s, sizeof(s), a == Acao::Copiar ? L("Copiado: %d item(ns)", "Copied: %d item(s)", "Copiado: %d elemento(s)")
                                                 : L("Recortado: %d item(ns)", "Cut: %d item(s)", "Cortado: %d elemento(s)"), n);
        recado(e, s);
    }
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
    arquivos::criarPastas(pasta);
    JsonDocument doc;
    doc["caminho"] = e.caminho;
    doc["zona"] = (int)e.j.zona;
    doc["foco"] = e.j.foco;
    doc["topo"] = e.j.topo;
    File f = drives::de(arq).open(arq, FILE_WRITE);  // tmp/ fica no C:
    if (!f) { Serial.println("[pastas] nao gravou o estado"); return; }
    serializeJson(doc, f);
    f.close();
    // Resumo da Visão de tarefas: a pasta aberta, com o nome que aparece na tela.
    const char* onde;
    if (!e.caminho[0]) onde = nomeMeuM5();
    else if (!strcmp(e.caminho, "/")) onde = nomeCartao();
    else if (!strcmp(e.caminho, "/.c")) onde = nomeInterno();
    else {
        char pai[160];
        strlcpy(pai, e.caminho, sizeof(pai));
        char* b = strrchr(pai, '/');
        const char* nome = e.caminho + (b - pai) + 1;
        if (b == pai) b[1] = 0;
        else *b = 0;
        onde = nomeMostrado(pai, nome);
    }
    char resumo[64];
    snprintf(resumo, sizeof(resumo), L("Em %s", "In %s", "En %s"), onde);
    tarefas::registrar(config::idConta(), app, resumo);
    Serial.printf("[pastas] minimizado: %s\n", e.caminho[0] ? e.caminho : "(meu m5)");
}

void apagarEstado(const char* app) {
    char pasta[80];
    pastaEstado(app, pasta, sizeof(pasta));
    if (drives::montado(pasta) && drives::existe(pasta)) arquivos::apagarRecursivo(pasta);
    tarefas::remover(config::idConta(), app);
}

// O caminho salvo vem do SD, que pode ter sido mexido em outro computador: só vale se
// cada pasta dele for uma que esta conta vê.
bool caminhoValido(const char* c, bool soPasta = true) {
    if (!c[0]) return true;
    if (c[0] != '/' || strstr(c, "/..") || strstr(c, "//")) return false;
    if (strcmp(c, "/") && strcmp(c, "/.c")) {
        char pai[160], nome[64];
        strlcpy(pai, ehC(c) ? "/.c" : "/", sizeof(pai));
        const char* p = ehC(c) ? c + 4 : c + 1;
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
    File d = abrir(c);
    const bool ok = d && (!soPasta || d.isDirectory());
    if (d) d.close();
    return ok;
}

// Volta de onde estava; falso se não há estado (ou ele não vale mais).
bool restaurar(Estado& e, const char* app) {
    char arq[96];
    pastaEstado(app, arq, sizeof(arq));
    strlcat(arq, "/state.json", sizeof(arq));
    if (!drives::montado(arq) || !drives::existe(arq)) return false;
    File f = drives::de(arq).open(arq, FILE_READ);
    if (!f) return false;
    JsonDocument doc;
    const bool lido = !deserializeJson(doc, f);
    f.close();
    apagarEstado(app);  // aberto de novo: está na tela, não mais suspenso
    if (!lido) return false;
    const char* c = doc["caminho"] | "";
    if (!caminhoValido(c)) { Serial.println("[pastas] estado salvo invalido; comecando do inicio"); return false; }
    irPara(e, c, nullptr);
    const int zona = doc["zona"] | 0;
    e.j.zona = zona >= 0 && zona <= (int)Zona::Mais ? (Zona)zona : Zona::Itens;
    const int foco = doc["foco"] | 0;
    e.j.foco = foco >= 0 && foco < g_n ? foco : 0;
    const int topo = doc["topo"] | 0;
    e.j.topo = topo >= 0 && topo <= e.j.foco ? topo : 0;
    rolarAteFoco(e);
    Serial.printf("[pastas] restaurado: %s\n", e.caminho[0] ? e.caminho : "(meu m5)");
    return true;
}

}  // namespace

fs::FS& disco(const char* caminho) { return fsDe(caminho); }
const char* caminhoNoDisco(const char* caminho) { return real(caminho); }

bool lixeiraCheia() {
    if (!config::idConta()[0]) return false;
    char l[64];
    pastaLixeira(l, sizeof(l));
    File d = SD.open(l);
    if (!d || !d.isDirectory()) return false;
    bool tem = false;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        const char* n = f.name();
        const char* b = strrchr(n, '/');
        if (b) n = b + 1;
        f.close();
        if (n[0] != '.') { tem = true; break; }
    }
    d.close();
    return tem;
}

// --- Escolher uma imagem (Personalizar → Tela de fundo → Escolher, 2026-12-20) -----------
// A mesma janela, com 3 itens por tela, só pastas e imagens, e o botão "Escolher" embaixo à
// direita (protótipo). Enter numa pasta entra; numa imagem (ou no Escolher), escolhe.
namespace {
constexpr int ESC_LINHA_Y = 109, ESC_BOTAO_Y = 116, ESC_BOTAO_FIM = 230;

const char* textoEscolher() { return L("Escolher", "Choose", "Elegir"); }

atalho::Marca letraEscolher() {
    const char* const nome = textoEscolher();
    atalho::Marca m;
    atalho::escolher(&nome, 1, &m);
    return m;
}

void desenharBotaoEscolher(bool foco) {
    auto& t = hal::tela();
    t.fillRect(150, ESC_LINHA_Y + 1, 90, 135 - ESC_LINHA_Y - 1, corFundo());
    texto::Caixa c = texto::desenhar(Fundo::cor(corFundo()), Fonte::M12, textoEscolher(), ESC_BOTAO_FIM, ESC_BOTAO_Y,
                                     seletor::cor(), Alinha::Direita);
    atalho::sublinhar(Fonte::M12, textoEscolher(), letraEscolher().pos, c.x, ESC_BOTAO_Y, seletor::cor());
    if (foco) seletor::desenhar(c.x, ESC_BOTAO_Y, Fonte::M12, true, corFundo());
}

void desenharEscolha(Estado& e, bool focoBotao) {
    auto& t = hal::tela();
    preparar(e);
    t.fillRect(0, barra::altura(), 240, estilo::altInfo(), corFundo());
    desenharCaminho(e);
    pasta::itens(e.j);
    t.fillRect(0, ESC_LINHA_Y, 240, 135 - ESC_LINHA_Y, corFundo());
    t.drawFastHLine(0, ESC_LINHA_Y, 240, corLinha());
    desenharBotaoEscolher(focoBotao);
    if (!focoBotao) pasta::marcar(e.j, true);
}
}  // namespace

bool escolherImagem(char* destino, size_t tam) {
    g_itens = (Item*)malloc(sizeof(Item) * MAX_ITENS);
    if (!g_itens) {
        popup::mostrar(popup::Categoria::Erro, "Arquivos", L("Sem memória.", "Out of memory.", "Sin memoria."));
        return false;
    }
    Estado e;
    g_e = &e;
    pastaDocumentos(e.base, sizeof(e.base));
    g_soImagens = true;
    e.j.lista = true;
    e.j.botaoModo = e.j.botaoBuscar = e.j.botaoMais = false;
    e.j.fim = ESC_LINHA_Y;
    irPara(e, e.base, nullptr);
    bool botao = false, escolheu = false, sair = false;
    barra::desenhar();
    desenharEscolha(e, botao);
    auto escolher = [&]() -> bool {
        if (!g_n || g_itens[e.j.foco].tipo != Tipo2::Arquivo) return false;
        if (strlen(e.caminho) + strlen(g_itens[e.j.foco].nome) + 2 > tam) return false;
        juntar(destino, tam, e.caminho, g_itens[e.j.foco].nome);
        return true;
    };
    while (!sair) {
        sistema::tick();
        if (sistema::bloqueioPendente()) break;
        barra::atualizar();
        teclado::Evento ev;
        while (!sair && teclado::proximo(ev)) {
            if (ev.tipo != Tipo::Tecla) continue;
            Estado antes = e;
            const bool botaoAntes = botao;
            const Tecla t = seta(ev);
            const bool voltar = ev.ehEsc() || ev.tecla == Tecla::Del;
            const atalho::Marca letra = letraEscolher();
            const bool pelaLetra = atalho::achar(&letra, 1, ev) == 0;
            if (pelaLetra) botao = true;
            const bool enter = ev.tecla == Tecla::Enter || pelaLetra;
            if (ev.tecla == Tecla::Tab) {
                botao = !botao && g_n ? true : false;
                if (!g_n) botao = true;
            } else if (botao) {
                if (enter) {
                    if (escolher()) { escolheu = true; sair = true; }
                    else if (g_n && g_itens[e.j.foco].tipo != Tipo2::Arquivo) abrirItem(e);
                } else if ((t == Tecla::Cima || t == Tecla::Esquerda) && g_n) botao = false;
                else if (voltar) sair = true;
            } else {
                if (t == Tecla::Cima) { if (e.j.foco > 0) e.j.foco--; }
                else if (t == Tecla::Baixo) {
                    if (e.j.foco + 1 < g_n) e.j.foco++;
                    else botao = true;
                } else if (t == Tecla::Direita || enter) {
                    if (g_n && g_itens[e.j.foco].tipo == Tipo2::Arquivo) {
                        if (enter && escolher()) { escolheu = true; sair = true; }
                    } else abrirItem(e);
                } else if (t == Tecla::Esquerda || voltar) {
                    if (!subir(e) && voltar) sair = true;
                }
                rolarAteFoco(e);
            }
            if (sair) break;
            if (!g_n) botao = true;
            const bool mudouLugar = strcmp(e.caminho, antes.caminho) != 0;
            if (mudouLugar || e.j.topo != antes.j.topo) {
                desenharEscolha(e, botao);
            } else if (botao != botaoAntes || e.j.foco != antes.j.foco) {
                if (!botaoAntes) pasta::marcar(antes.j, false);
                desenharBotaoEscolher(botao);
                if (!botao) pasta::marcar(e.j, true);
            }
        }
    }
    g_soImagens = false;
    free(g_itens);
    g_itens = nullptr;
    g_n = 0;
    g_e = nullptr;
    return escolheu;
}

Saida executar(Inicio inicio) {
    g_itens = (Item*)malloc(sizeof(Item) * MAX_ITENS);
    if (!g_itens) {
        popup::mostrar(popup::Categoria::Erro, "Arquivos", L("Sem memória.", "Out of memory.", "Sin memoria."));
        return Saida::Fechar;
    }
    Estado e;
    g_e = &e;
    pastaDocumentos(e.base, sizeof(e.base));
    const char* app = inicio == Inicio::MeuM5 ? "meu_m5" : inicio == Inicio::Lixeira ? "lixeira" : "arquivos";
    e.lixeira = inicio == Inicio::Lixeira;
    if (e.lixeira) {
        char l[64];
        pastaLixeira(l, sizeof(l));
        if (hal::sdMontado() && !SD.exists(l)) SD.mkdir(l);
        // A Lixeira é uma lista só: volta para ela, com o item em foco de antes.
        int foco = 0, topo = 0;
        char arq[96];
        pastaEstado(app, arq, sizeof(arq));
        strlcat(arq, "/state.json", sizeof(arq));
        File f = drives::existe(arq) ? drives::de(arq).open(arq, FILE_READ) : File();
        if (f) {
            JsonDocument doc;
            if (!deserializeJson(doc, f)) { foco = doc["foco"] | 0; topo = doc["topo"] | 0; }
            f.close();
            apagarEstado(app);
        }
        irPara(e, l, nullptr);
        e.j.foco = foco >= 0 && foco < g_n ? foco : 0;
        e.j.topo = topo >= 0 && topo <= e.j.foco ? topo : 0;
        rolarAteFoco(e);
    } else if (!restaurar(e, app)) {
        irPara(e, inicio == Inicio::MeuM5 ? "" : e.base, nullptr);
    }
    e.j.lista = config::conta().pastasEmLista;
    desenharTudo(e);

    Saida saida = Saida::Fechar;
    bool sair = false;
    while (!sair) {
        sistema::tick();
        if (sistema::bloqueioPendente()) { saida = Saida::Bloquear; break; }
        barra::atualizar();
        teclado::Evento ev;
        while (!sair && teclado::proximo(ev)) {
            if (ev.tipo == Tipo::MenuOpcoes) {  // "botão direito": o menu ⋮
                pasta::marcar(e.j, false);
                executarMenu(e, e.lixeira && !e.selecionando && e.j.zona == Zona::Itens);
                continue;
            }
            if (ev.tipo != Tipo::Tecla) continue;
            if (ev.ctrl && ev.tecla == Tecla::Caractere) { comCtrl(e, tolower(ev.c)); continue; }

            const Tecla t = ev.ehEsc() ? Tecla::Esc : seta(ev);
            if (e.selecionando && e.j.zona == Zona::Itens && g_n && (t == Tecla::Enter || t == Tecla::Espaco)) {
                g_itens[e.j.foco].marcado = !g_itens[e.j.foco].marcado;
                pasta::item(e.j, e.j.foco);
                pasta::marcar(e.j, true);
                desenharCaminho(e);
                continue;
            }
            char antes[sizeof(e.caminho)];
            strlcpy(antes, e.caminho, sizeof(antes));
            const pasta::Acao a = pasta::tecla(e.j, t);
            switch (a) {
                case pasta::Acao::Abrir:
                case pasta::Acao::Entrar:
                    if (e.selecionando) break;  // a seleção é desta pasta
                    if (e.lixeira) {  // não se entra nas pastas da Lixeira: Enter abre as ações do item
                        if (a == pasta::Acao::Abrir) { pasta::marcar(e.j, false); executarMenu(e, true); }
                        break;
                    }
                    abrirItem(e);
                    if (g_minimizar) { g_minimizar = false; saida = Saida::Minimizar; sair = true; }
                    break;
                case pasta::Acao::Subir:
                case pasta::Acao::Voltar:
                    if (e.selecionando) { sairSelecao(e); desenharTudo(e); break; }
                    // No aparelho não há para onde voltar: Esc e Del fecham a janela.
                    if (!subir(e) && a == pasta::Acao::Voltar) { saida = Saida::Fechar; sair = true; }
                    break;
                case pasta::Acao::Modo:
                    config::conta().pastasEmLista = e.j.lista;
                    config::salvarConta();
                    break;
                case pasta::Acao::Buscar: emBreve(e, L("Buscar", "Search", "Buscar")); break;
                case pasta::Acao::Menu: executarMenu(e); break;
                case pasta::Acao::Minimizar: saida = Saida::Minimizar; sair = true; break;
                case pasta::Acao::Fechar: saida = Saida::Fechar; sair = true; break;
                default: break;
            }
            if (!sair && !sistema::bloqueioPendente() && strcmp(e.caminho, antes)) {  // entrou ou saiu de uma pasta
                desenharCaminho(e);
                pasta::itens(e.j);
                pasta::marcar(e.j, true);
            }
        }
    }
    // Minimizar guarda a janela; o bloqueio também (ele não fecha nada, seção 5). Fechar a
    // descarta (o estado antigo já saiu ao abrir).
    if (saida != Saida::Fechar) salvarEstado(e, app);
    else limparDiario();
    barra::definirFoco({});
    barra::definirJanela(false);
    // A área de transferência fica (Mover da Lixeira e Colar nos Arquivos).
    free(g_itens);
    g_itens = nullptr;
    g_n = 0;
    g_e = nullptr;
    return saida;
}

namespace caminhos {
void documentos(char* out, size_t tam) { pastaDocumentos(out, tam); }
bool visivel(const char* pasta, const char* nome) { return app_pastas::visivel(pasta, nome); }
bool caminhoVisivel(const char* caminho) { return caminhoValido(caminho, false); }
bool podeMudar(const char* caminho) { return podeEscrever(caminho); }
bool montado(const char* caminho) { return montadoJ(caminho); }
bool existe(const char* caminho) { return existeJ(caminho); }
File abrir(const char* caminho, const char* modo) { return app_pastas::abrir(caminho, modo); }
bool criarPasta(const char* caminho) { return criarPastaJ(caminho); }
bool apagarTudo(const char* caminho) { return apagarTudoJ(caminho); }
bool mover(const char* de, const char* para) {
    // Só trocar maiúsculas do nome é permitido.
    if (dentroDeSi(de, para) && (para[strlen(de)] || !strcmp(de, para))) return false;
    return moverJ(de, para);
}
bool copiar(const char* de, const char* para) {
    if (dentroDeSi(de, para)) return false;
    uint8_t* buf = (uint8_t*)malloc(2048);
    if (!buf) return false;
    const bool ok = copiarTudo(de, para, buf, 2048);
    free(buf);
    return ok;
}
bool admin() { return ehAdmin(); }
}  // namespace caminhos

}  // namespace app_pastas

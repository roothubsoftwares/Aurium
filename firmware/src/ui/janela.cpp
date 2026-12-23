#include "cores.h"
#include "janela.h"

#include <ArduinoJson.h>
#include <M5GFX.h>
#include "../core/arquivos.h"
#include "../core/config.h"
#include "../core/drives.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../core/tarefas.h"
#include "../hal/hal.h"
#include "barra.h"
#include "fundo.h"
#include "seletor.h"

namespace janela {

using teclado::Tecla;
using teclado::Tipo;
using texto::Alinha;
using texto::Fonte;

namespace {
Pedido g_pedido = Pedido::Nenhum;
int g_larguraFeita = -1;
const atalho::Marca* g_marcas = nullptr;
int g_nMarcas = 0, g_letra = -1;

void caminhoEstado(char* out, size_t tam, const char* app, const char* arq) {
    snprintf(out, tam, "/usuarios/%s/tmp/%s%s", config::idConta(), app, arq);
}
}  // namespace

Pedido pedido() { return g_pedido; }
void limparPedido() { g_pedido = Pedido::Nenhum; }

const char* L(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

bool escuro() { return config::conta().temaEscuro; }
uint16_t corFundo() { return cor::tema(escuro()).fundo; }
uint16_t corTexto() { return cor::tema(escuro()).texto; }
uint16_t corValor() { return cor::tema(escuro()).apagado; }
uint16_t corLinha() { return cor::tema(escuro()).linha; }
uint16_t corVermelho() { return escuro() ? 0xFBEF : 0xB800; }
uint16_t corVerde() { return escuro() ? 0xAF55 : 0x3666; }

void cortar(Fonte f, const char* in, char* out, size_t tam, int largura) {
    strlcpy(out, in, tam);
    size_t n = strlen(out);
    while (texto::largura(f, out) > largura && n > 0) {
        do { n--; } while (n > 0 && ((uint8_t)out[n] & 0xC0) == 0x80);
        if (n + 4 > tam) continue;
        strcpy(out + n, "…");
    }
}

void escrever(Fonte f, const char* s, int x, int y, uint16_t cor, int largura) {
    char b[160];
    cortar(f, s, b, sizeof(b), largura);
    texto::desenhar(Fundo::cor(corFundo()), f, b, x, y, cor);
}

// Fora das caixas de texto, ; . , / são as setas, com ou sem o Fn.
Tecla seta(const teclado::Evento& ev) {
    if (ev.ehEsc()) return Tecla::Esc;
    if (ev.tecla != Tecla::Caractere) return ev.tecla;
    switch (ev.c) {
        case ';': case ':': return Tecla::Cima;
        case '.': case '>': return Tecla::Baixo;
        case ',': case '<': return Tecla::Esquerda;
        case '/': case '?': return Tecla::Direita;
    }
    return Tecla::Nenhuma;
}

Atalhos::Atalhos(const atalho::Marca* m, int n) : antes(g_marcas), nAntes(g_nMarcas) { g_marcas = m; g_nMarcas = n; }
Atalhos::~Atalhos() { g_marcas = antes; g_nMarcas = nAntes; }
int letraApertada() { return g_letra; }

bool esperar(Tecla& k, const Ocioso& ocioso) {
    g_letra = -1;
    for (;;) {
        sistema::tick();
        if (sistema::bloqueioPendente()) return false;
        barra::atualizar();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != Tipo::Tecla) continue;
            g_letra = atalho::achar(g_marcas, g_nMarcas, ev);
            k = g_letra >= 0 ? Tecla::Enter : seta(ev);
            if (k != Tecla::Nenhuma) return true;
        }
        if (ocioso && ocioso()) { k = Tecla::Nenhuma; return true; }
    }
}

bool naBarra(const Ocioso& ocioso) {
    const Atalhos nenhum(nullptr, 0);  // aqui o Enter é do Minimizar ou do Fechar
    bool fechar = false;
    Tecla k;
    for (;;) {
        barra::Foco f;
        f.item = fechar ? barra::Item::Fechar : barra::Item::Minimizar;
        barra::definirFoco(f);
        if (!esperar(k, ocioso)) break;
        if (k == Tecla::Esquerda) fechar = false;
        else if (k == Tecla::Direita) fechar = true;
        else if (k == Tecla::Tab && !fechar) fechar = true;
        else if (k == Tecla::Tab || k == Tecla::Baixo || k == Tecla::Esc || k == Tecla::Del) {
            barra::definirFoco({});
            return true;
        } else if (k == Tecla::Enter) {
            g_pedido = fechar ? Pedido::Fechar : Pedido::Minimizar;
            break;
        }
    }
    barra::definirFoco({});
    return false;
}

void limpar() {
    hal::tela().fillRect(0, 15, 240, 120, corFundo());
    barra::desenhar();
}

// --- Progresso: a mesma barra do passo 7 do setup ---------------------------------------
void telaProgresso(const char* nome, const char* msg) {
    limpar();
    char b[64];
    cortar(Fonte::M12, nome, b, sizeof(b), 220);
    texto::desenhar(Fundo::cor(corFundo()), Fonte::M12, b, 120, 52, corTexto(), Alinha::Centro);
    hal::tela().fillRoundRect(30, 76, 180, 8, 4, cor::tema(escuro()).trilho);
    texto::desenhar(Fundo::cor(corFundo()), Fonte::R12, msg, 120, 92, corValor(), Alinha::Centro);
    g_larguraFeita = -1;
}

void progresso(uint32_t feito, uint32_t total) {
    const int w = total ? (int)(180.0f * feito / total) : 180;
    if (w == g_larguraFeita || w < 8) return;
    g_larguraFeita = w;
    hal::tela().fillRoundRect(30, 76, w, 8, 4, seletor::cor());
}

// --- Estado ao minimizar -----------------------------------------------------------------
void guardar(const char* app, const char* valor, const char* resumo) {
    char c[96];
    caminhoEstado(c, sizeof(c), app, "");
    arquivos::criarPastas(c);
    caminhoEstado(c, sizeof(c), app, "/state.json");
    File f = drives::de(c).open(c, FILE_WRITE);
    if (!f) { Serial.printf("[%s] nao gravou o estado\n", app); return; }
    JsonDocument doc;
    doc["foco"] = valor;
    serializeJson(doc, f);
    f.close();
    tarefas::registrar(config::idConta(), app, resumo);
}

String retomar(const char* app) {
    char c[96];
    String valor;
    caminhoEstado(c, sizeof(c), app, "/state.json");
    if (drives::montado(c) && drives::existe(c)) {
        File f = drives::de(c).open(c, FILE_READ);
        JsonDocument doc;
        if (f && !deserializeJson(doc, f)) valor = doc["foco"] | "";
        if (f) f.close();
        caminhoEstado(c, sizeof(c), app, "");
        arquivos::apagarRecursivo(c);
    }
    tarefas::remover(config::idConta(), app);
    return valor;
}

}  // namespace janela

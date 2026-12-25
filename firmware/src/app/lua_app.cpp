#include "../ui/cores.h"
#include "../ui/seletor.h"
#include "lua_app.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <M5GFX.h>
#include <SD.h>
#include <memory>
#include <vector>
#include "mbedtls/sha256.h"
#include "../core/drives.h"
#include "esp_task_wdt.h"
#include "../core/tarefas.h"
#include "../ui/ajuda.h"
#include "py/camada.h"
#include "py/motor.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include "../core/aup.h"
#include "../core/apps.h"
#include "../core/arquivos.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/ir.h"
#include "../core/m5remote.h"
#include "../core/memoria.h"
#include "../core/radio.h"
#include "../core/registro.h"
#include "../core/relogio.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../ui/barra.h"
#include "../ui/icone_alfa.h"
#include "../ui/janela.h"
#include "../ui/pasta.h"
#include "../ui/navegar.h"
#include "../ui/ponteiro.h"
#include "../ui/popup.h"
#include "../core/bluetooth.h"
#include "../core/shell.h"
#include "../ui/tela_azul.h"
#include "../ui/texto.h"

namespace lua_app {

namespace {

using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

// Área do app: a tela menos a barra superior.
constexpr int TOPO = 15, LARGURA = 240, ALTURA = 120;
constexpr uint32_t TEMPO_MAXIMO_MS = 5000;  // um callback não pode passar disso
constexpr uint32_t TICK_MS = 100, TICK_MIN_MS = 20;  // o app muda com sys.ritmo()

// --- Estado do app aberto ------------------------------------------------------------------
lua_State* L = nullptr;
size_t g_usado = 0, g_pico = 0;
const size_t g_limite = LIMITE_KB * 1024;
char g_id[24] = "";
char g_nome[32] = "";
char g_conta[24] = "";
uint32_t g_inicioCb = 0;
bool g_pedirFechar = false;
bool g_redesenhar = false;
uint32_t g_ritmo = TICK_MS;

// ui.quadro(): as funções de desenho escrevem numa faixa da tela, em RAM, em vez de na tela.
constexpr int FAIXA = 30;                // linhas por faixa (14,4 KB); sem RAM, metade
LGFX_Sprite* g_faixa = nullptr;          // criada no primeiro quadro, some com o app
bool g_noQuadro = false;
bool g_naBarra = false, g_focoFechar = false;  // o foco está no Minimizar ou no Fechar da barra
int g_faixaY = 0;                        // a primeira linha da faixa, na área do app
bool g_python = false;      // o app aberto é em Python
bool g_podeIr = false;      // o manifesto pede a permissão "ir"
bool g_podeRadio = false;   // "net" e "audio"
bool g_volumeMudou = false; // radio.volume(): grava ao sair do app
bool g_digitando = false;  // ui.digitar(true): ; . , / escrevem em vez de serem setas

bool escuro() { return config::conta().temaEscuro; }

// ui.pasta{}: a janela padrão do sistema aberta pelo app (ui/pasta.h). Os itens são copiados
// da tabela na chamada; os nomes continuam no Lua, presos por 'nomes'.
struct ItemPasta { const char* nome; pasta::Icone icone; bool marcado; };
struct Pasta {
    bool aberta = false;
    pasta::Janela j;
    std::vector<ItemPasta> itens;
    char titulo[96] = "", vazio[64] = "";
    int opcoes = LUA_NOREF, nomes = LUA_NOREF;  // no registro do Lua
} g_pasta;

uint16_t corFundo() { return g_pasta.aberta ? janela::corFundo() : cor::tema(escuro()).fundo; }

// O app não desenha na barra nem, com a janela aberta, no cabeçalho dela.
void recortar() {
    const int y = g_pasta.aberta ? pasta::conteudoY(g_pasta.j) : TOPO;
    hal::tela().setClipRect(0, y, LARGURA, TOPO + ALTURA - y);
}
uint16_t corTexto() { return cor::tema(escuro()).texto; }
uint16_t corSecundaria() { return cor::tema(escuro()).apagado; }

// ==========================================================================================
// Memória: alocador com limite (seção 6). Conta só o que o Lua do app aloca.
// ==========================================================================================

// O Lua só junta o lixo quando chega perto do limite do app, e antes disso o aparelho ficava sem RAM:
// o cartão e as telas também precisam dela (2026-12-23). Com menos de RESERVA livre, a alocação é
// recusada uma vez: o Lua junta o lixo na hora e pede de novo. O PISO nunca é do app: abaixo dele o
// app fecha com a tela azul, em vez de o sistema inteiro cair.
// Os objetos do Lua são quase todos pequenos, e cada malloc gasta uns 16 bytes a mais: 109 KB de app
// ocupavam 148 KB do aparelho (medido em 2026-12-23). Os de até 128 bytes ficam juntos em páginas de
// 512 bytes, uma por tamanho (de 8 em 8): com 1 KB, 12 KB ficavam vagos dentro delas (2026-12-25). A página vazia volta para o sistema.
struct Pagina {
    Pagina *ant, *prox;  // a fila das que têm lugar
    void* vagos;         // os lugares livres, um apontando para o outro
    uint16_t usados;
    uint8_t classe;      // tamanho / 8 - 1
    uint32_t dados[];
};
constexpr size_t PAGINA = 512 - 16, MAIOR_PEQUENO = 128;
constexpr int MAX_PAGINAS = 320;
Pagina* g_paginas[MAX_PAGINAS];  // em ordem de endereço
Pagina* g_comLugar[MAIOR_PEQUENO / 8];
int g_nPaginas = 0;

int lugarDaPagina(const void* p) {  // quantas começam antes de p
    int a = 0, b = g_nPaginas;
    while (a < b) {
        const int m = (a + b) / 2;
        if ((const uint8_t*)g_paginas[m] <= (const uint8_t*)p) a = m + 1;
        else b = m;
    }
    return a;
}

Pagina* paginaDe(const void* p) {
    const int i = lugarDaPagina(p) - 1;
    return i >= 0 && (const uint8_t*)p < (const uint8_t*)g_paginas[i] + PAGINA ? g_paginas[i] : nullptr;
}

void porNaFila(Pagina* g) {
    g->ant = nullptr;
    g->prox = g_comLugar[g->classe];
    if (g->prox) g->prox->ant = g;
    g_comLugar[g->classe] = g;
}

void tirarDaFila(Pagina* g) {
    if (g->ant) g->ant->prox = g->prox;
    else g_comLugar[g->classe] = g->prox;
    if (g->prox) g->prox->ant = g->ant;
}

void* pegar(size_t n) {
    if (n > MAIOR_PEQUENO) return malloc(n);
    const int classe = (n - 1) / 8;
    Pagina* g = g_comLugar[classe];
    if (!g) {
        if (g_nPaginas == MAX_PAGINAS || !(g = (Pagina*)malloc(PAGINA))) return malloc(n);
        const int i = lugarDaPagina(g);
        memmove(&g_paginas[i + 1], &g_paginas[i], (g_nPaginas - i) * sizeof(g_paginas[0]));
        g_paginas[i] = g;
        g_nPaginas++;
        g->usados = 0;
        g->classe = classe;
        g->vagos = nullptr;
        const size_t tam = (classe + 1) * 8;
        uint8_t* ini = (uint8_t*)g->dados + (8 - ((uintptr_t)g->dados & 7)) % 8;
        for (uint8_t* p = ini; p + tam <= (uint8_t*)g + PAGINA; p += tam) { *(void**)p = g->vagos; g->vagos = p; }
        porNaFila(g);
    }
    void* p = g->vagos;
    g->vagos = *(void**)p;
    g->usados++;
    if (!g->vagos) tirarDaFila(g);
    return p;
}

void soltar(void* p) {
    if (!p) return;
    Pagina* g = paginaDe(p);
    if (!g) { free(p); return; }
    if (!g->vagos) porNaFila(g);
    *(void**)p = g->vagos;
    g->vagos = p;
    if (--g->usados) return;
    tirarDaFila(g);
    const int i = lugarDaPagina(g) - 1;
    memmove(&g_paginas[i], &g_paginas[i + 1], (g_nPaginas - i - 1) * sizeof(g_paginas[0]));
    g_nPaginas--;
    free(g);
}

void* mudar(void* p, size_t antigo, size_t n) {
    Pagina* g = p ? paginaDe(p) : nullptr;
    if (g && n <= (size_t)(g->classe + 1) * 8 && n > (size_t)g->classe * 8) return p;
    if (p && !g && n > MAIOR_PEQUENO) return realloc(p, n);
    void* q = pegar(n);
    if (!q) return p && n <= antigo ? p : nullptr;  // encolher nunca falha
    if (p) { memcpy(q, p, antigo < n ? antigo : n); soltar(p); }
    return q;
}

constexpr size_t RESERVA = 36 * 1024, PISO = 14 * 1024, LIXO = 8 * 1024, LIXO_RADIO = 3 * 1024;
size_t g_vivo = 0;        // o uso logo depois da última limpeza
bool g_limpando = false;  // recusou: o próximo pedido vem com o lixo já junto
int g_limpezas = 0;

void* alocar(void*, void* ptr, size_t osize, size_t nsize) {
    const size_t antigo = ptr ? osize : 0;
    if (nsize == 0) {
        soltar(ptr);
        g_usado -= antigo;
        return nullptr;
    }
    if (g_usado - antigo + nsize > g_limite) return nullptr;  // o Lua tenta um GC e depois dá erro
    if (nsize > antigo) {
        if (g_limpando || g_usado < g_vivo) { g_limpando = false; g_vivo = g_usado; }
        const size_t livre = ESP.getFreeHeap(), falta = nsize - antigo;
        if (livre < falta + RESERVA && g_usado > g_vivo + (g_podeRadio ? LIXO_RADIO : LIXO)) { g_limpando = true; g_limpezas++; return nullptr; }
        if (livre < falta + PISO) return nullptr;
    }
    void* p = mudar(ptr, antigo, nsize);
    if (!p) return nullptr;
    g_usado = g_usado - antigo + nsize;
    if (g_usado > g_pico) g_pico = g_usado;
    return p;
}

// Um app travado num laço não pode travar o sistema.
void gancho(lua_State* l, lua_Debug*) {
    esp_task_wdt_reset();
    if (millis() - g_inicioCb > TEMPO_MAXIMO_MS)
        luaL_error(l, "%s", idioma::atual() == idioma::Lingua::Pt   ? "o app ficou 5 s sem responder"
                            : idioma::atual() == idioma::Lingua::Es ? "la app no respondió en 5 s"
                                                                    : "the app did not respond for 5 s");
}

// ==========================================================================================
// Caminhos e log
// ==========================================================================================

void caminhoEstado(const char* conta, const char* id, char* out, size_t tam) {
    snprintf(out, tam, "/usuarios/%s/tmp/%s/state.json", conta, id);
}

void registrar(const char* fmt, ...) {
    char linha[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(linha, sizeof(linha), fmt, ap);
    va_end(ap);
    Serial.printf("[app:%s] %s\n", g_id, linha);
    if (!hal::sdMontado()) return;
    File f = SD.open("/logs/apps.log", FILE_APPEND);
    if (!f) return;
    int h, m;
    relogio::horaMinuto(h, m);
    f.printf("%02d:%02d %s: %s\n", h, m, g_id, linha);
    f.close();
}

// ==========================================================================================
// Lua <-> JSON (estado da suspensão e o módulo json)
// ==========================================================================================

void paraJson(lua_State* l, int idx, JsonVariant v, int prof);

void valorParaJson(lua_State* l, int idx, JsonVariant v, int prof) {
    switch (lua_type(l, idx)) {
        case LUA_TBOOLEAN: v.set((bool)lua_toboolean(l, idx)); break;
        case LUA_TNUMBER:
            if (lua_isinteger(l, idx)) v.set((long)lua_tointeger(l, idx));
            else v.set((double)lua_tonumber(l, idx));
            break;
        case LUA_TSTRING: v.set(lua_tostring(l, idx)); break;
        case LUA_TTABLE: paraJson(l, idx, v, prof + 1); break;
        default: break;  // funções e afins não vão para o JSON
    }
}

void paraJson(lua_State* l, int idx, JsonVariant v, int prof) {
    if (prof > 8) return;
    idx = lua_absindex(l, idx);
    const lua_Integer n = luaL_len(l, idx);
    // Lista: só as chaves 1..n.
    bool lista = n > 0;
    if (lista) {
        lua_pushnil(l);
        while (lua_next(l, idx)) {
            lua_pop(l, 1);
            if (!lua_isinteger(l, -1) || lua_tointeger(l, -1) < 1 || lua_tointeger(l, -1) > n) lista = false;
        }
    }
    if (lista) {
        JsonArray a = v.to<JsonArray>();
        for (lua_Integer i = 1; i <= n; i++) {
            lua_rawgeti(l, idx, i);
            valorParaJson(l, -1, a.add<JsonVariant>(), prof);
            lua_pop(l, 1);
        }
        return;
    }
    JsonObject o = v.to<JsonObject>();
    lua_pushnil(l);
    while (lua_next(l, idx)) {
        char chave[48];
        if (lua_type(l, -2) == LUA_TSTRING) strlcpy(chave, lua_tostring(l, -2), sizeof(chave));
        else if (lua_isinteger(l, -2)) snprintf(chave, sizeof(chave), "%ld", (long)lua_tointeger(l, -2));
        else { lua_pop(l, 1); continue; }
        valorParaJson(l, -1, o[chave].to<JsonVariant>(), prof);
        lua_pop(l, 1);
    }
}

void deJson(lua_State* l, JsonVariantConst v) {
    if (v.is<bool>()) lua_pushboolean(l, v.as<bool>());
    else if (v.is<long>()) lua_pushinteger(l, v.as<long>());
    else if (v.is<double>()) lua_pushnumber(l, v.as<double>());
    else if (v.is<const char*>()) lua_pushstring(l, v.as<const char*>());
    else if (v.is<JsonArrayConst>()) {
        JsonArrayConst a = v.as<JsonArrayConst>();
        lua_createtable(l, a.size(), 0);
        int i = 1;
        for (JsonVariantConst x : a) { deJson(l, x); lua_rawseti(l, -2, i++); }
    } else if (v.is<JsonObjectConst>()) {
        JsonObjectConst o = v.as<JsonObjectConst>();
        lua_createtable(l, 0, o.size());
        for (JsonPairConst p : o) { deJson(l, p.value()); lua_setfield(l, -2, p.key().c_str()); }
    } else {
        lua_pushnil(l);
    }
}

// ==========================================================================================
// API: ui
// ==========================================================================================

Fonte fonteDe(int tamanho, bool negrito = false) {
    if (negrito && tamanho <= 14) return tamanho <= 12 ? Fonte::M12 : Fonte::M14;
    switch (tamanho) {
        case 10: return Fonte::R12;
        case 12: return Fonte::R12;
        case 18: return Fonte::R18;
        case 34: return Fonte::M34;  // só algarismos, ":" e "-"
        case 40: return Fonte::R40;  // só algarismos, ":" e "-"
        default: return Fonte::R14;
    }
}

uint16_t corArg(lua_State* l, int idx, uint16_t padrao) {
    return lua_isnoneornil(l, idx) ? padrao : (uint16_t)luaL_checkinteger(l, idx);
}

// Onde desenhar (a tela ou a faixa do quadro) e o que somar ao y do app.
lgfx::LovyanGFX& alvo() {
    if (g_noQuadro) return *g_faixa;
    return hal::tela();
}
int dy() { return g_noQuadro ? -g_faixaY : TOPO; }

int ui_limpar(lua_State* l) {
    alvo().fillRect(0, dy(), LARGURA, ALTURA, corArg(l, 1, corFundo()));
    return 0;
}

// ui.texto(x, y, texto, {tamanho=14, negrito=, cor=, fundo=, alinha="esquerda"|"centro"|"direita"}) -> largura
int ui_texto(lua_State* l) {
    int x = luaL_checkinteger(l, 1), y = luaL_checkinteger(l, 2);
    const char* s = luaL_checkstring(l, 3);
    int tamanho = 14;
    uint16_t cor = corTexto(), fundoCor = corFundo();
    Alinha a = Alinha::Esquerda;
    bool negrito = false;
    if (lua_istable(l, 4)) {
        lua_getfield(l, 4, "negrito"); negrito = lua_toboolean(l, -1); lua_pop(l, 1);
        lua_getfield(l, 4, "tamanho"); if (lua_isinteger(l, -1)) tamanho = lua_tointeger(l, -1); lua_pop(l, 1);
        lua_getfield(l, 4, "cor"); if (lua_isinteger(l, -1)) cor = lua_tointeger(l, -1); lua_pop(l, 1);
        lua_getfield(l, 4, "fundo"); if (lua_isinteger(l, -1)) fundoCor = lua_tointeger(l, -1); lua_pop(l, 1);
        lua_getfield(l, 4, "alinha");
        const char* al = lua_tostring(l, -1);
        if (al && !strcmp(al, "centro")) a = Alinha::Centro;
        else if (al && !strcmp(al, "direita")) a = Alinha::Direita;
        lua_pop(l, 1);
    }
    if (g_noQuadro) {  // por cima do que já está no quadro, sem cor de fundo
        const int w = texto::largura(fonteDe(tamanho, negrito), s);
        g_faixa->setFont(texto::fonte(fonteDe(tamanho, negrito)));
        g_faixa->setTextColor(cor);
        g_faixa->setTextDatum(top_left);
        g_faixa->drawString(s, a == Alinha::Centro ? x - w / 2 : a == Alinha::Direita ? x - w : x, y + dy());
        lua_pushinteger(l, w);
        return 1;
    }
    texto::Caixa c = texto::desenhar(Fundo::cor(fundoCor), fonteDe(tamanho, negrito), s, x, y + TOPO, cor, a);
    lua_pushinteger(l, c.w);
    return 1;
}

int ui_largura_texto(lua_State* l) {
    lua_pushinteger(l, texto::largura(fonteDe(luaL_optinteger(l, 2, 14), lua_toboolean(l, 3)), luaL_checkstring(l, 1)));
    return 1;
}

int ui_altura_texto(lua_State* l) {
    lua_pushinteger(l, texto::altura(fonteDe(luaL_optinteger(l, 1, 14))));
    return 1;
}

int ui_retangulo(lua_State* l) {
    int x = luaL_checkinteger(l, 1), y = luaL_checkinteger(l, 2) + dy();
    int w = luaL_checkinteger(l, 3), h = luaL_checkinteger(l, 4);
    uint16_t c = corArg(l, 5, corTexto());
    int raio = luaL_optinteger(l, 7, 0);
    auto& t = alvo();
    if (lua_toboolean(l, 6)) { if (raio) t.fillRoundRect(x, y, w, h, raio, c); else t.fillRect(x, y, w, h, c); }
    else { if (raio) t.drawRoundRect(x, y, w, h, raio, c); else t.drawRect(x, y, w, h, c); }
    return 0;
}

int ui_circulo(lua_State* l) {
    int x = luaL_checkinteger(l, 1), y = luaL_checkinteger(l, 2) + dy(), r = luaL_checkinteger(l, 3);
    uint16_t c = corArg(l, 4, corTexto());
    if (lua_toboolean(l, 5)) alvo().fillCircle(x, y, r, c);
    else alvo().drawCircle(x, y, r, c);
    return 0;
}

int ui_linha(lua_State* l) {
    alvo().drawLine(luaL_checkinteger(l, 1), luaL_checkinteger(l, 2) + dy(), luaL_checkinteger(l, 3),
                    luaL_checkinteger(l, 4) + dy(), corArg(l, 5, corTexto()));
    return 0;
}

int ui_triangulo(lua_State* l) {
    alvo().fillTriangle(luaL_checkinteger(l, 1), luaL_checkinteger(l, 2) + dy(), luaL_checkinteger(l, 3),
                        luaL_checkinteger(l, 4) + dy(), luaL_checkinteger(l, 5), luaL_checkinteger(l, 6) + dy(),
                        corArg(l, 7, corTexto()));
    return 0;
}

// ui.pixels(x, y, largura, desenho, cores, [escala], [espelhado]): um desenho em pixels. Cada
// caractere é um pixel, linha por linha; cores["R"] é a cor do "R", e o que não está em
// 'cores' é transparente.
int ui_pixels(lua_State* l) {
    const int x = luaL_checkinteger(l, 1), y = luaL_checkinteger(l, 2) + dy();
    const int larg = luaL_checkinteger(l, 3), e = constrain((int)luaL_optinteger(l, 6, 1), 1, 16);
    size_t n;
    const char* d = luaL_checklstring(l, 4, &n);
    luaL_checktype(l, 5, LUA_TTABLE);
    const bool esp = lua_toboolean(l, 7);
    luaL_argcheck(l, larg > 0 && larg <= LARGURA, 3, "largura de 1 a 240");
    auto& t = alvo();
    const int fim = g_noQuadro ? g_faixa->height() : TOPO + ALTURA;
    int ultimo = -1;       // a cor do último caractere, para não procurar de novo
    bool tem = false;
    uint16_t cor = 0;
    for (int lin = 0; lin * larg < (int)n; lin++) {
        const int yy = y + lin * e;
        if (yy >= fim) break;
        if (yy + e <= 0) continue;
        const char* p = d + lin * larg;
        const int cols = min(larg, (int)n - lin * larg);
        for (int c = 0; c < cols;) {
            const char ch = p[c];
            int k = c + 1;
            while (k < cols && p[k] == ch) k++;
            if (ch != ultimo) {
                lua_pushlstring(l, &ch, 1);
                lua_rawget(l, 5);
                tem = lua_isinteger(l, -1);
                cor = tem ? lua_tointeger(l, -1) : 0;
                lua_pop(l, 1);
                ultimo = ch;
            }
            if (tem) t.fillRect(x + (esp ? larg - k : c) * e, yy, (k - c) * e, e, cor);
            c = k;
        }
    }
    return 0;
}

// Um arquivo do pacote do app: "codigos/tv.bin". Nada de ".." nem de "/" no começo.
File abrirDoPacote(lua_State* l, int idx) {
    const char* nome = luaL_checkstring(l, idx);
    const size_t n = strlen(nome);
    bool ok = n > 0 && n <= 64 && nome[0] != '/' && !strstr(nome, "..");
    for (const char* p = nome; *p && ok; p++)
        ok = isalnum((unsigned char)*p) || *p == '_' || *p == '-' || *p == '.' || *p == '/';
    if (!ok) luaL_error(l, "nome de arquivo invalido: %s", nome);
    return apps::existe(g_id, nome) ? apps::abrir(g_id, nome) : File();
}

// ui.imagem(x, y, arquivo) -> true se desenhou. Um desenho com transparência do pacote, de até
// 64x64, no formato de icones/ (docs/api-apps.md). Fora do ui.quadro, sobre a cor de fundo.
int ui_imagem(lua_State* l) {
    const int x = luaL_checkinteger(l, 1), y = luaL_checkinteger(l, 2);
    uint8_t* d = nullptr;
    {
        File f = abrirDoPacote(l, 3);
        const size_t n = f ? f.size() : 0;
        if (n > 4 && n <= 4 + 64 * 64 * 3) d = (uint8_t*)malloc(n);
        if (d && (f.read(d, n) != n || d[0] > 64 || d[1] > 64 || n != 4 + (size_t)d[0] * d[1] * 3)) {
            free(d);
            d = nullptr;
        }
        if (f) f.close();
    }
    if (d) {
        if (g_noQuadro) icone_alfa::sobre(*g_faixa, d, x, y + dy());
        else icone_alfa::desenhar(d, x, y + TOPO, Fundo::cor(corFundo()));
        free(d);
    }
    lua_pushboolean(l, d != nullptr);
    return 1;
}

// ui.quadro(f): desenha a área toda sem piscar. f(y0, y1) é chamada uma vez por faixa da tela
// (y0 a y1) e deve desenhar o quadro inteiro; o que cair fora da faixa é ignorado, e pode ser
// pulado para ganhar tempo.
// Um lugar inteiro guardado antes de o app carregar: depois dele a RAM fica em pedaços menores.
bool g_faixaMenor = false;  // memoria_kb de 100 ou mais
void* g_lugar = nullptr;
void soltarLugar() { free(g_lugar); g_lugar = nullptr; }

int ui_quadro(lua_State* l) {
    luaL_checktype(l, 1, LUA_TFUNCTION);
    if (g_noQuadro) return luaL_error(l, "ui.quadro dentro de outro ui.quadro");
    if (!g_faixa) {
        LGFX_Sprite* s = new (std::nothrow) LGFX_Sprite(&hal::tela());
        if (s) s->setColorDepth(16);
        soltarLugar();
        // Num app grande, a faixa menor: ela fica na RAM enquanto o app estiver aberto.
        const bool cheia = !g_faixaMenor;
        if (!s || (!(cheia && s->createSprite(LARGURA, FAIXA)) && !s->createSprite(LARGURA, FAIXA / 2) && !s->createSprite(LARGURA, FAIXA / 4))) {
            delete s;
            return luaL_error(l, "sem memoria para o ui.quadro");
        }
        g_faixa = s;
    }
    const int h = g_faixa->height();
    for (int y = 0; y < ALTURA; y += h) {
        lua_pushvalue(l, 1);
        lua_pushinteger(l, y);
        lua_pushinteger(l, y + h - 1);
        g_faixaY = y;
        g_noQuadro = true;
        const int st = lua_pcall(l, 2, 0, 0);
        g_noQuadro = false;
        if (st != LUA_OK) return lua_error(l);
        g_faixa->pushSprite(0, y + TOPO);
    }
    return 0;
}

// ui.cor(r, g, b) ou ui.cor("#RRGGBB") -> RGB565
int ui_cor(lua_State* l) {
    long r, g, b;
    if (lua_type(l, 1) == LUA_TSTRING) {
        const char* s = lua_tostring(l, 1);
        if (*s == '#') s++;
        long v = strtol(s, nullptr, 16);
        r = (v >> 16) & 0xFF; g = (v >> 8) & 0xFF; b = v & 0xFF;
    } else {
        r = luaL_checkinteger(l, 1); g = luaL_checkinteger(l, 2); b = luaL_checkinteger(l, 3);
    }
    lua_pushinteger(l, ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    return 1;
}

// ui.popup{categoria="alerta"|"decisao"|"erro"|"bloqueio"|"sucesso"|"info", titulo=, mensagem=,
//          nao_vermelho=false} -> "sim"|"nao"|"cancelar"|"ok"
int ui_popup(lua_State* l) {
    luaL_checktype(l, 1, LUA_TTABLE);
    if (g_noQuadro) return luaL_error(l, "ui.popup dentro do ui.quadro");
    lua_getfield(l, 1, "categoria");
    const char* c = luaL_optstring(l, -1, "sucesso");
    popup::Categoria cat = !strcmp(c, "alerta") ? popup::Categoria::Alerta
                         : !strcmp(c, "decisao") ? popup::Categoria::Decisao
                         : !strcmp(c, "erro") ? popup::Categoria::Erro
                         : !strcmp(c, "bloqueio") ? popup::Categoria::Bloqueio
                         : !strcmp(c, "info") ? popup::Categoria::Info : popup::Categoria::Sucesso;
    lua_getfield(l, 1, "titulo");
    lua_getfield(l, 1, "mensagem");
    lua_getfield(l, 1, "nao_vermelho");
    // Copia antes: o pop-up roda o sistema enquanto espera.
    char tit[64];
    static char msg[512];
    strlcpy(tit, luaL_optstring(l, -3, ""), sizeof(tit));
    strlcpy(msg, luaL_optstring(l, -2, ""), sizeof(msg));
    const bool naoVermelho = lua_toboolean(l, -1);
    lua_pop(l, 4);
    hal::tela().clearClipRect();
    popup::Escolha e = popup::mostrar(cat, tit, msg, naoVermelho);
    g_inicioCb = millis();  // o tempo esperando a pessoa não conta
    // Sem framebuffer: limpa a área e pede ao app para redesenhar (seção 5, "Pop-up").
    barra::desenhar();
    hal::tela().fillRect(0, TOPO, LARGURA, ALTURA, corFundo());
    recortar();
    g_redesenhar = true;
    lua_pushstring(l, e == popup::Escolha::Sim ? "sim" : e == popup::Escolha::Nao ? "nao"
                      : e == popup::Escolha::Cancelar ? "cancelar" : "ok");
    return 1;
}

// ==========================================================================================
// API: sys
// ==========================================================================================

void esquecerPasta() {
    g_pasta.aberta = false;
    g_pasta.j = pasta::Janela();
    std::vector<ItemPasta>().swap(g_pasta.itens);
    g_pasta.titulo[0] = 0;
    g_pasta.opcoes = g_pasta.nomes = LUA_NOREF;
}

// O campo da tabela no topo da pilha é uma função?
bool temFuncao(lua_State* l, const char* campo) {
    lua_getfield(l, 1, campo);
    const bool f = lua_isfunction(l, -1);
    lua_pop(l, 1);
    return f;
}

// ui.pasta{titulo=, itens={"nome" | {nome=, icone=, marcado=}}, modo="blocos"|"lista", foco=, vazio=,
//          ao_abrir=f(i, item), ao_voltar=f(), ao_menu=f(i, item), ao_buscar=f()}
// ui.pasta{titulo=, desenhar=f(x, y, w, h)}: a mesma janela, com o conteúdo desenhado pelo app.
// ui.pasta(): fecha a janela.
// ui.alvo(x, y, w, h, tecla): o que o mouse aperta ali; clicar vale como a tecla ("enter", "cima",
// "esc"... ou uma letra). Registrar de novo a cada on_draw. Sem nenhum, o app não tem a seta.
int ui_alvo(lua_State* l) {
    static const struct { const char* nome; Tecla t; } T[] = {
        {"enter", Tecla::Enter}, {"del", Tecla::Del}, {"tab", Tecla::Tab}, {"espaco", Tecla::Espaco}, {"esc", Tecla::Esc},
        {"cima", Tecla::Cima}, {"baixo", Tecla::Baixo}, {"esquerda", Tecla::Esquerda}, {"direita", Tecla::Direita}};
    const int x = luaL_checkinteger(l, 1), y = luaL_checkinteger(l, 2) + dy(), w = luaL_checkinteger(l, 3), h = luaL_checkinteger(l, 4);
    // Um número de 1 a 31 volta no on_key como {tecla = "clique", alvo = n}.
    if (lua_type(l, 5) == LUA_TNUMBER) {
        const lua_Integer n = luaL_checkinteger(l, 5);
        if (g_noQuadro) return luaL_error(l, "ui.alvo dentro do ui.quadro");
        if (n < 1 || n > 31) return luaL_error(l, "ui.alvo: use um numero de 1 a 31");
        ponteiro::appUsaMouse();
        ::alvo::letra(x + 4, y + 2, w - 8, h - 4, (char)n);
        return 0;
    }
    const char* s = luaL_checkstring(l, 5);
    if (g_noQuadro) return luaL_error(l, "ui.alvo dentro do ui.quadro");
    ponteiro::appUsaMouse();
    for (const auto& t : T) if (!strcmp(t.nome, s)) { ::alvo::tecla(x, y, w, h, t.t); return 0; }
    if (!s[0] || s[1]) return luaL_error(l, "ui.alvo: tecla desconhecida");
    ::alvo::letra(x + 4, y + 2, w - 8, h - 4, s[0]);
    return 0;
}

int ui_pasta(lua_State* l) {
    if (g_noQuadro) return luaL_error(l, "ui.pasta dentro do ui.quadro");
    constexpr int MAX_ITENS = 1000;
    const bool abrir = !lua_isnoneornil(l, 1);
    if (abrir) {
        ponteiro::appUsaMouse();
        luaL_checktype(l, 1, LUA_TTABLE);
        lua_settop(l, 1);
        lua_getfield(l, 1, "titulo");
        const char* tit = luaL_optstring(l, -1, g_nome);
        // Chamar de novo com o mesmo título atualiza a janela: o foco e o modo ficam.
        const bool mesma = g_pasta.aberta && !strncmp(tit, g_pasta.titulo, sizeof(g_pasta.titulo) - 1);
        pasta::Janela j;
        j.livre = temFuncao(l, "desenhar");
        j.botaoModo = !j.livre;
        j.botaoBuscar = !j.livre && temFuncao(l, "ao_buscar");
        j.botaoMais = !j.livre && temFuncao(l, "ao_menu");
        if (mesma) { j.lista = g_pasta.j.lista; j.foco = g_pasta.j.foco; j.topo = g_pasta.j.topo; j.zona = g_pasta.j.zona; }
        else {
            lua_getfield(l, 1, "modo");
            j.lista = lua_isstring(l, -1) && !strcmp(lua_tostring(l, -1), "lista");
            lua_pop(l, 1);
        }
        lua_getfield(l, 1, "foco");
        if (lua_isinteger(l, -1)) j.foco = lua_tointeger(l, -1) - 1;
        lua_pop(l, 1);
        lua_getfield(l, 1, "vazio");
        const char* vazio = luaL_optstring(l, -1, janela::L("Pasta vazia", "Empty folder", "Carpeta vacía"));
        lua_getfield(l, 1, "itens");
        if (!lua_isnil(l, -1)) luaL_checktype(l, -1, LUA_TTABLE);
        const int itens = lua_gettop(l);
        const int n = lua_istable(l, itens) ? (int)lua_rawlen(l, itens) : 0;
        if (n > MAX_ITENS) return luaL_error(l, "ui.pasta: no maximo %d itens", MAX_ITENS);
        lua_createtable(l, n, 0);
        const int nomes = itens + 1;
        g_pasta.aberta = false;  // daqui em diante um erro deixa o app sem janela
        g_pasta.itens.clear();
        g_pasta.itens.reserve(n);
        for (int i = 1; i <= n; i++) {
            ItemPasta it{"", pasta::Icone::Arquivo, false};
            lua_rawgeti(l, itens, i);
            if (lua_istable(l, -1)) {
                lua_getfield(l, -1, "icone");
                const char* ic = luaL_optstring(l, -1, "arquivo");
                it.icone = !strcmp(ic, "pasta") ? pasta::Icone::Pasta : !strcmp(ic, "pasta_vazia") ? pasta::Icone::PastaVazia
                         : !strcmp(ic, "texto") ? pasta::Icone::Texto : !strcmp(ic, "disco") ? pasta::Icone::Disco
                                                : pasta::Icone::Arquivo;
                lua_getfield(l, -2, "marcado");
                it.marcado = lua_toboolean(l, -1);
                j.marcando |= !lua_isnil(l, -1);
                lua_getfield(l, -3, "nome");
            } else {
                lua_pushvalue(l, -1);
            }
            it.nome = lua_tostring(l, -1);
            if (!it.nome) return luaL_error(l, "ui.pasta: o item %d nao tem nome", i);
            lua_rawseti(l, nomes, i);
            g_pasta.itens.push_back(it);
            lua_settop(l, nomes);
        }
        j.n = n;
        j.vazio = g_pasta.vazio;
        j.nome = [](int i) { return g_pasta.itens[i].nome; };
        j.icone = [](int i, int lado) { return pasta::icone(g_pasta.itens[i].icone, lado); };
        j.marcado = [](int i) { return g_pasta.itens[i].marcado; };
        strlcpy(g_pasta.titulo, tit, sizeof(g_pasta.titulo));
        strlcpy(g_pasta.vazio, vazio, sizeof(g_pasta.vazio));
        luaL_unref(l, LUA_REGISTRYINDEX, g_pasta.nomes);
        g_pasta.nomes = luaL_ref(l, LUA_REGISTRYINDEX);
        luaL_unref(l, LUA_REGISTRYINDEX, g_pasta.opcoes);
        lua_pushvalue(l, 1);
        g_pasta.opcoes = luaL_ref(l, LUA_REGISTRYINDEX);
        g_pasta.j = j;
        g_pasta.aberta = true;
    } else {
        luaL_unref(l, LUA_REGISTRYINDEX, g_pasta.nomes);
        luaL_unref(l, LUA_REGISTRYINDEX, g_pasta.opcoes);
        esquecerPasta();
    }
    barra::definirFoco({});
    barra::definirJanela(true, abrir);  // com a janela, a barra segue o tamanho do texto
    if (abrir) pasta::ajustar(g_pasta.j);
    lua_getglobal(l, "ui");  // o fundo da janela não é o dos apps
    if (lua_istable(l, -1)) {
        lua_getfield(l, -1, "cores");
        if (lua_istable(l, -1)) { lua_pushinteger(l, corFundo()); lua_setfield(l, -2, "fundo"); }
    }
    recortar();
    g_redesenhar = true;
    return 0;
}

// ui.pasta_foco([i]) -> o item em foco (1 = o primeiro) ou nil; com i, muda o foco.
int ui_pasta_foco(lua_State* l) {
    pasta::Janela& j = g_pasta.j;
    if (!g_pasta.aberta || !j.n) { lua_pushnil(l); return 1; }
    if (!lua_isnoneornil(l, 1)) {
        j.foco = luaL_checkinteger(l, 1) - 1;
        pasta::ajustar(j);
        g_redesenhar = true;
    }
    lua_pushinteger(l, j.foco + 1);
    return 1;
}

int ui_digitar(lua_State* l) { g_digitando = lua_toboolean(l, 1); return 0; }

int sys_millis(lua_State* l) { lua_pushinteger(l, (lua_Integer)(millis() & 0x7FFFFFFF)); return 1; }

// sys.hora() -> hora, minuto, acertada
int sys_hora(lua_State* l) {
    int h, m;
    relogio::horaMinuto(h, m);
    lua_pushinteger(l, h);
    lua_pushinteger(l, m);
    lua_pushboolean(l, relogio::acertado());  // 9.5: a API avisa quando a hora não está acertada
    return 3;
}

// sys.data() -> {dia, mes, ano, dia_semana} ou nil se a hora não foi acertada
int sys_data(lua_State* l) {
    if (!relogio::acertado()) { lua_pushnil(l); return 1; }
    time_t agora = time(nullptr);
    struct tm t;
    localtime_r(&agora, &t);
    lua_createtable(l, 0, 4);
    lua_pushinteger(l, t.tm_mday); lua_setfield(l, -2, "dia");
    lua_pushinteger(l, t.tm_mon + 1); lua_setfield(l, -2, "mes");
    lua_pushinteger(l, t.tm_year + 1900); lua_setfield(l, -2, "ano");
    lua_pushinteger(l, t.tm_wday); lua_setfield(l, -2, "dia_semana");
    return 1;
}

int sys_idioma(lua_State* l) { lua_pushstring(l, config::codigo(idioma::atual())); return 1; }
int sys_fechar(lua_State*) { g_pedirFechar = true; return 0; }
int sys_bip(lua_State*) { hal::bip(); return 0; }

// sys.tom(hz, ms): um som simples; o próximo troca o que estiver tocando.
int sys_tom(lua_State* l) {
    hal::tom(constrain((int)luaL_checknumber(l, 1), 40, 8000), constrain((int)luaL_checknumber(l, 2), 5, 1000));
    return 0;
}

// sys.ritmo(ms): de quanto em quanto tempo o on_tick roda (20 a 1000).
int sys_ritmo(lua_State* l) {
    g_ritmo = constrain((int)luaL_checkinteger(l, 1), (int)TICK_MIN_MS, 1000);
    return 0;
}

// sys.apertada("esquerda") -> a tecla está segurada agora? Os nomes de on_key ou um caractere.
int sys_apertada(lua_State* l) {
    static const struct { const char* nome; int8_t x, y; } NOMES[] = {
        {"cima", 11, 2}, {"baixo", 11, 3}, {"esquerda", 10, 3}, {"direita", 12, 3}, {"enter", 13, 2},
        {"espaco", 13, 3}, {"tab", 0, 1}, {"del", 13, 0}, {"esc", 0, 0}};
    static const char* const LINHAS[4] = {"`1234567890-=", "\tqwertyuiop[]\\", "\t\tasdfghjkl;'", "\t\t\tzxcvbnm,./"};
    const char* n = luaL_checkstring(l, 1);
    int x = -1, y = -1;
    for (const auto& k : NOMES) if (!strcmp(n, k.nome)) { x = k.x; y = k.y; }
    if (x < 0 && n[0] > ' ' && !n[1])
        for (int i = 0; i < 4; i++)
            if (const char* p = strchr(LINHAS[i], tolower(n[0]))) { x = p - LINHAS[i]; y = i; }
    if (x < 0) return luaL_error(l, "tecla desconhecida: %s", n);
    constexpr int OPT_X = 1, OPT_Y = 3;  // Opt + tecla é do sistema
    lua_pushboolean(l, !g_naBarra && !teclado::apertada(OPT_X, OPT_Y) && teclado::apertada(x, y));
    return 1;
}

int sys_tema(lua_State* l) { lua_pushstring(l, escuro() ? "escuro" : "claro"); return 1; }

// sys.memoria() -> usado, limite (bytes)
int sys_memoria(lua_State* l) {
    lua_pushinteger(l, g_usado);
    lua_pushinteger(l, g_limite);
    return 2;
}

int lua_print(lua_State* l) {
    int n = lua_gettop(l);
    String s;
    for (int i = 1; i <= n; i++) {
        if (i > 1) s += '\t';
        s += luaL_tolstring(l, i, nullptr);
        lua_pop(l, 1);
    }
    Serial.printf("[app:%s] %s\n", g_id, s.c_str());
    return 0;
}

// ==========================================================================================
// Os programas do app: main.lua e os que o pacote.codigo() abre
// ==========================================================================================

// A mensagem no topo da pilha é a de falta de memória do Lua?
bool faltouMemoria() { const char* m = lua_tostring(L, -1); return m && strstr(m, "not enough memory"); }

constexpr int MAX_CODIGOS = 8;
aup::Codigo* g_codigos = nullptr;  // o que a assinatura diz de cada .lua
int g_nCodigos = 0;
bool g_livreDeAssinatura = false;  // modo desenvolvedor: o código pode mudar no cartão

enum class Carga { Ok, NaoExiste, Alterado, Falhou };  // Falhou: a mensagem do Lua está na pilha

// O texto do programa vai direto do disco para o compilador do Lua, em pedaços: com o arquivo
// inteiro na memória, um app de 34 KB não abria (2026-12-23). O SHA-256 sai na mesma leitura, e o
// programa só é devolvido se for o assinado.
// Compilar aqui deixa a RAM esburacada e o programa com os dados de depuração. O compilado vai para um
// arquivo na flash (C:), a memória é limpa e ele volta de lá inteiro e compacto (2026-12-23). Só
// existe com o app aberto: quem escreveu foi este sistema, do código já conferido, e o hash dele
// fica na RAM. Voltar a uma parte já usada não compila de novo.
struct Pronto { bool ha; size_t tam; uint8_t sha[32]; };
Pronto g_prontos[MAX_CODIGOS + 1];

void nomePronto(int i, char* out, size_t tam) { snprintf(out, tam, "/lua%d.part", i); }

void apagarProntos() {
    char c[16];
    for (int i = 0; i <= MAX_CODIGOS; i++) {
        if (!g_prontos[i].ha) continue;
        nomePronto(i, c, sizeof(c));
        drives::c().remove(c);
        g_prontos[i].ha = false;
    }
}

struct Fluxo {
    File f;
    mbedtls_sha256_context sha;
    size_t n = 0, total = 0;
    bool ok = true;
    uint8_t b[512];
    Fluxo() { mbedtls_sha256_init(&sha); mbedtls_sha256_starts_ret(&sha, 0); }
    ~Fluxo() { mbedtls_sha256_free(&sha); }
    void descarregar() {
        mbedtls_sha256_update_ret(&sha, b, n);
        ok = ok && f.write(b, n) == n;
        total += n;
        n = 0;
    }
};

// A função no topo da pilha vai para a flash. Ela continua na pilha.
bool guardarPronto(lua_State* l, int i, const char* nome) {
    if (!drives::cMontado()) return false;
    char c[16];
    nomePronto(i, c, sizeof(c));
    std::unique_ptr<Fluxo> x(new (std::nothrow) Fluxo);
    if (!x || !(x->f = drives::c().open(c, FILE_WRITE))) return false;
    const lua_Writer gravar = [](lua_State*, const void* p, size_t n, void* ud) -> int {
        Fluxo& x = *(Fluxo*)ud;
        for (const uint8_t* q = (const uint8_t*)p; n && x.ok;) {
            const size_t k = min(n, sizeof(x.b) - x.n);
            memcpy(x.b + x.n, q, k);
            x.n += k; q += k; n -= k;
            if (x.n == sizeof(x.b)) x.descarregar();
        }
        return x.ok ? 0 : 1;
    };
    // Só um app sem assinatura, no modo desenvolvedor, guarda os números das linhas para as mensagens de erro.
    bool ok = lua_dump(l, gravar, x.get(), !g_livreDeAssinatura || apps::existe(g_id, "SIGNATURE")) == 0;
    x->descarregar();
    ok = ok && x->ok;
    x->f.close();
    if (!ok) { drives::c().remove(c); return false; }
    g_prontos[i].tam = x->total;
    mbedtls_sha256_finish_ret(&x->sha, g_prontos[i].sha);
    return g_prontos[i].ha = true;
}

// Deixa a função na pilha. Falso (sem nada na pilha) se o arquivo não serve.
bool lerPronto(lua_State* l, int i, const char* nome) {
    char c[16];
    nomePronto(i, c, sizeof(c));
    std::unique_ptr<Fluxo> x(new (std::nothrow) Fluxo);
    if (!x || !(x->f = drives::c().open(c, FILE_READ)) || x->f.size() != g_prontos[i].tam) return false;
    const lua_Reader ler = [](lua_State*, void* p, size_t* n) -> const char* {
        Fluxo& x = *(Fluxo*)p;
        *n = x.f.read(x.b, sizeof(x.b));
        mbedtls_sha256_update_ret(&x.sha, x.b, *n);
        return *n ? (const char*)x.b : nullptr;
    };
    const int st = lua_load(l, ler, x.get(), nome, "b");
    size_t n = 1;
    while (n) ler(l, x.get(), &n);
    x->f.close();
    uint8_t h[32];
    mbedtls_sha256_finish_ret(&x->sha, h);
    if (st == LUA_OK && !memcmp(h, g_prontos[i].sha, 32)) return true;
    lua_pop(l, 1);
    return false;
}

Carga carregar(lua_State* l, const char* rel) {
    const aup::Codigo* certo = nullptr;
    for (int i = 0; i < g_nCodigos; i++) if (!strcmp(g_codigos[i].nome, rel)) certo = &g_codigos[i];
    if (!certo && !g_livreDeAssinatura) return apps::existe(g_id, rel) ? Carga::Alterado : Carga::NaoExiste;
    const int qual = certo ? certo - g_codigos : MAX_CODIGOS;  // o último não é reaproveitado
    char nome[64];
    snprintf(nome, sizeof(nome), "=%s/%s", g_id, rel);
    if (certo && g_prontos[qual].ha && lerPronto(l, qual, nome)) return Carga::Ok;
    struct Leitura {
        File f;
        mbedtls_sha256_context sha;
        size_t lidos = 0;
        char b[512];
    };
    std::unique_ptr<Leitura> x(new (std::nothrow) Leitura);
    if (!x) { lua_pushstring(l, "sem memoria"); return Carga::Falhou; }
    x->f = apps::abrir(g_id, rel);
    if (!x->f) return Carga::NaoExiste;
    mbedtls_sha256_init(&x->sha);
    mbedtls_sha256_starts_ret(&x->sha, 0);
    const lua_Reader ler = [](lua_State*, void* p, size_t* n) -> const char* {
        Leitura& x = *(Leitura*)p;
        *n = x.f.read((uint8_t*)x.b, sizeof(x.b));
        x.lidos += *n;
        mbedtls_sha256_update_ret(&x.sha, (const uint8_t*)x.b, *n);
        return *n ? x.b : nullptr;
    };
    const int st = lua_load(l, ler, x.get(), nome, "t");  // só texto: bytecode é recusado
    size_t n = 1;
    while (n) ler(l, x.get(), &n);  // com um erro, o Lua para antes do fim
    uint8_t h[32];
    mbedtls_sha256_finish_ret(&x->sha, h);
    mbedtls_sha256_free(&x->sha);
    x->f.close();
    if (!g_livreDeAssinatura && (x->lidos != certo->tam || memcmp(h, certo->sha, 32))) {
        lua_pop(l, 1);
        Serial.printf("[app:%s] %s diferente do assinado: bloqueado\n", g_id, rel);
        return Carga::Alterado;
    }
    x.reset();
    if (st != LUA_OK) return Carga::Falhou;
    if (!guardarPronto(l, qual, nome)) return Carga::Ok;  // sem a flash, vale o que está na RAM
    lua_pop(l, 1);
    lua_gc(l, LUA_GCCOLLECT, 0);
    if (lerPronto(l, qual, nome)) return Carga::Ok;
    lua_pushstring(l, "not enough memory");
    return Carga::Falhou;
}

// ==========================================================================================
// API: dados (arquivos do app em /data/<app_id>/ da conta, seção 7.1)
// ==========================================================================================

const char* caminhoDado(lua_State* l, int idx, char* out, size_t tam) {
    const char* nome = luaL_checkstring(l, idx);
    // Só nomes simples: nada de "/" nem "..", para não sair da pasta do app.
    size_t n = strlen(nome);
    bool ok = n > 0 && n <= 40 && nome[0] != '.';
    for (const char* p = nome; *p && ok; p++)
        ok = isalnum((unsigned char)*p) || *p == '_' || *p == '-' || *p == '.';
    if (!ok) luaL_error(l, "nome de arquivo invalido: %s", nome);
    snprintf(out, tam, "/usuarios/%s/data/%s/%s", g_conta, g_id, nome);
    return out;
}

void pastaDados(char* out, size_t tam) { snprintf(out, tam, "/usuarios/%s/data/%s", g_conta, g_id); }

// dados.ler(nome, [inicio], [quantos]) -> os bytes ou nil, como o pacote.ler
int dados_ler(lua_State* l) {
    char c[96];
    caminhoDado(l, 1, c, sizeof(c));
    const lua_Integer ini = luaL_optinteger(l, 2, 0), quantos = luaL_optinteger(l, 3, -1);
    luaL_argcheck(l, ini >= 0, 2, "o inicio nao pode ser negativo");
    File f = SD.exists(c) ? SD.open(c, FILE_READ) : File();
    if (!f || (size_t)ini > f.size()) { if (f) f.close(); lua_pushnil(l); return 1; }
    size_t n = f.size() - ini;
    f.close();
    if (quantos >= 0 && (size_t)quantos < n) n = quantos;
    // O tamanho certo de uma vez: crescer aos poucos gastava quase o triplo do arquivo.
    luaL_Buffer b;
    char* p = luaL_buffinitsize(l, &b, n);
    f = SD.open(c, FILE_READ);
    const size_t lidos = f && f.seek(ini) ? f.read((uint8_t*)p, n) : 0;
    if (f) f.close();
    luaL_pushresultsize(&b, lidos);
    return 1;
}

int dados_gravar(lua_State* l) {
    char c[96], pasta[80];
    caminhoDado(l, 1, c, sizeof(c));
    size_t n;
    const char* s = luaL_checklstring(l, 2, &n);
    pastaDados(pasta, sizeof(pasta));
    arquivos::criarPastas(pasta);
    File f = SD.open(c, FILE_WRITE);
    bool ok = f && f.write((const uint8_t*)s, n) == n;
    if (f) f.close();
    lua_pushboolean(l, ok);
    return 1;
}

int dados_apagar(lua_State* l) {
    char c[96];
    caminhoDado(l, 1, c, sizeof(c));
    lua_pushboolean(l, SD.exists(c) && SD.remove(c));
    return 1;
}

int dados_listar(lua_State* l) {
    char pasta[80];
    pastaDados(pasta, sizeof(pasta));
    lua_newtable(l);
    File d = SD.open(pasta);
    int i = 1;
    for (File f = d ? d.openNextFile() : File(); f; f = d.openNextFile()) {
        if (!f.isDirectory()) { lua_pushstring(l, f.name()); lua_rawseti(l, -2, i++); }
        f.close();
    }
    if (d) d.close();
    return 1;
}

// ==========================================================================================
// API: pacote (os arquivos que vieram com o app, só para ler) e ir (infravermelho)
// ==========================================================================================

// pacote.ler(arquivo, [inicio], [quantos]) -> os bytes ou nil. O começo do arquivo é 0. Ler um
// pedaço por vez deixa o app usar arquivos maiores que o limite de memória (seção 6).
int pacote_ler(lua_State* l) {
    const lua_Integer ini = luaL_optinteger(l, 2, 0), quantos = luaL_optinteger(l, 3, -1);
    luaL_argcheck(l, ini >= 0, 2, "o inicio nao pode ser negativo");
    size_t n = 0;
    {
        File f = abrirDoPacote(l, 1);
        if (!f || (size_t)ini > f.size()) { if (f) f.close(); lua_pushnil(l); return 1; }
        n = f.size() - ini;
        f.close();
    }
    if (quantos >= 0 && (size_t)quantos < n) n = quantos;
    // A memória do Lua vem antes de abrir: um erro dela pularia o fechamento do arquivo.
    luaL_Buffer b;
    char* p = luaL_buffinitsize(l, &b, n);
    size_t lidos = 0;
    {
        File f = abrirDoPacote(l, 1);
        if (f && f.seek(ini)) lidos = f.read((uint8_t*)p, n);
        if (f) f.close();
    }
    if (lidos != n) { lua_pushnil(l); return 1; }
    luaL_pushresultsize(&b, n);
    return 1;
}

// pacote.copiar(arquivo, inicio, quantos, nome) -> true se um pedaço do arquivo do pacote virou o
// arquivo 'nome' do dados. Vai aos poucos: o pedaço pode ser maior que a memória.
int pacote_copiar(lua_State* l) {
    char c[96], pasta[80];
    caminhoDado(l, 4, c, sizeof(c));
    const lua_Integer ini = luaL_checkinteger(l, 2);
    lua_Integer falta = luaL_checkinteger(l, 3);
    luaL_argcheck(l, ini >= 0, 2, "o inicio nao pode ser negativo");
    luaL_argcheck(l, falta >= 0, 3, "a quantidade nao pode ser negativa");
    bool ok = false;
    {
        File de = abrirDoPacote(l, 1);
        ok = de && (size_t)ini + falta <= de.size() && de.seek(ini);
        pastaDados(pasta, sizeof(pasta));
        if (ok) arquivos::criarPastas(pasta);
        File para = ok ? SD.open(c, FILE_WRITE) : File();
        ok = ok && para;
        uint8_t b[512];
        while (ok && falta) {
            const size_t q = falta < (lua_Integer)sizeof(b) ? falta : sizeof(b);
            ok = de.read(b, q) == q && para.write(b, q) == q;
            falta -= q;
        }
        if (para) para.close();
        if (de) de.close();
        if (!ok && SD.exists(c)) SD.remove(c);
    }
    lua_pushboolean(l, ok);
    return 1;
}

// pacote.codigo(arquivo) -> uma função que roda outro .lua do pacote. Serve para um app grande ter
// na memória só a parte em uso.
int pacote_codigo(lua_State* l) {
    const char* nome = luaL_checkstring(l, 1);
    const size_t n = strlen(nome);
    if (n < 5 || n >= sizeof(aup::Codigo::nome) || strcmp(nome + n - 4, ".lua") || nome[0] == '/' || strstr(nome, ".."))
        return luaL_error(l, "nome de programa invalido: %s", nome);
    const Carga c = carregar(l, nome);
    if (c == Carga::Ok) return 1;
    if (c == Carga::NaoExiste) return luaL_error(l, "%s nao encontrado", nome);
    if (c == Carga::Alterado) return luaL_error(l, "%s foi alterado: instale o app de novo", nome);
    return lua_error(l);
}

int pacote_tamanho(lua_State* l) {
    File f = abrirDoPacote(l, 1);
    if (!f) { lua_pushnil(l); return 1; }
    lua_pushinteger(l, f.size());
    f.close();
    return 1;
}

// ir.enviar(hz, duracoes) -> true se enviou. As durações, em microssegundos, alternam aceso e
// apagado: uma tabela de números ou um texto de string.pack("<I2").
int ir_enviar(lua_State* l) {
    if (!g_podeIr) return luaL_error(l, "falta a permissao \"ir\" no manifest.json");
    const uint32_t hz = luaL_checkinteger(l, 1);
    size_t n;
    const uint16_t* us;
    if (lua_istable(l, 2)) {
        n = lua_rawlen(l, 2);
        luaL_argcheck(l, n > 0 && n <= ir::MAX_DURACOES, 2, "de 1 a 2048 duracoes");
        uint16_t* v = (uint16_t*)lua_newuserdatauv(l, n * 2, 0);  // o coletor do Lua libera
        for (size_t i = 0; i < n; i++) {
            lua_rawgeti(l, 2, i + 1);
            const lua_Integer d = lua_tointeger(l, -1);
            v[i] = d < 1 ? 1 : d > 65535 ? 65535 : d;
            lua_pop(l, 1);
        }
        us = v;
    } else {
        const char* s = luaL_checklstring(l, 2, &n);
        luaL_argcheck(l, n >= 2 && n % 2 == 0 && n / 2 <= ir::MAX_DURACOES, 2, "de 1 a 2048 duracoes de 2 bytes");
        void* v = lua_newuserdatauv(l, n, 0);  // alinhado
        memcpy(v, s, n);
        us = (const uint16_t*)v;
        n /= 2;
    }
    lua_pushboolean(l, ir::enviar(hz, us, n));
    return 1;
}

// ==========================================================================================
// API: radio (0.0.14). Quem toca é o sistema (core/radio.h): continua com o app minimizado.
// ==========================================================================================

void conferirRadio(lua_State* l) {
    if (!g_podeRadio) luaL_error(l, "faltam as permissoes \"net\" e \"audio\" no manifest.json");
}

// radio.tocar(url, nome) -> true se começou a conectar.
int radio_tocar(lua_State* l) {
    conferirRadio(l);
    if (!radio::ativa()) lua_gc(l, LUA_GCCOLLECT, 0);  // a RAM dela sai do que o app não usa mais
    lua_pushboolean(l, radio::tocar(luaL_checkstring(l, 1), luaL_optstring(l, 2, ""), g_id));
    return 1;
}

int radio_parar(lua_State* l) {
    conferirRadio(l);
    if (!strcmp(radio::app(), g_id)) radio::parar();
    return 0;
}

// radio.estado() -> {estado, erro, nome, url, titulo, kbps, nivel}
int radio_estado(lua_State* l) {
    conferirRadio(l);
    static const char* const ESTADOS[] = {"parada", "conectando", "tocando", "pausada", "erro"};
    static const char* const FALHAS[] = {"", "wifi", "memoria", "servidor", "formato"};
    const bool meu = !strcmp(radio::app(), g_id);
    const radio::Info i = meu ? radio::info() : radio::Info{};
    lua_createtable(l, 0, 7);
    const auto texto = [l](const char* campo, const char* v) { lua_pushstring(l, v); lua_setfield(l, -2, campo); };
    texto("estado", ESTADOS[(int)i.estado]);
    texto("erro", FALHAS[(int)i.falha]);
    texto("nome", meu ? radio::nome() : "");
    texto("url", meu ? radio::url() : "");
    texto("titulo", meu ? i.titulo : "");
    lua_pushinteger(l, i.kbps); lua_setfield(l, -2, "kbps");
    lua_pushinteger(l, i.nivel); lua_setfield(l, -2, "nivel");
    return 1;
}

// radio.volume([0 a 100]) -> o volume do aparelho
int radio_volume(lua_State* l) {
    conferirRadio(l);
    uint8_t& v = config::aparelho().volume;
    if (!lua_isnoneornil(l, 1)) {
        const lua_Integer novo = luaL_checkinteger(l, 1);
        v = novo < 0 ? 0 : novo > 100 ? 100 : novo;
        hal::volume(v);
        g_volumeMudou = true;
    }
    lua_pushinteger(l, v);
    return 1;
}

// ==========================================================================================
// API: json
// ==========================================================================================

// Fora das funções: se o Lua ficar sem memória no meio, ele sai com um longjmp, que pula os
// destrutores. Assim o que sobrou é solto na próxima chamada ou ao fechar o app.
JsonDocument g_json;
String g_jsonTexto;

int json_codificar(lua_State* l) {
    g_json.clear();
    g_jsonTexto = "";
    if (lua_istable(l, 1)) paraJson(l, 1, g_json.to<JsonVariant>(), 0);
    else valorParaJson(l, 1, g_json.to<JsonVariant>(), 0);
    serializeJson(g_json, g_jsonTexto);
    g_json.clear();
    lua_pushlstring(l, g_jsonTexto.c_str(), g_jsonTexto.length());
    g_jsonTexto = String();
    return 1;
}

int json_decodificar(lua_State* l) {
    size_t n;
    const char* s = luaL_checklstring(l, 1, &n);
    if (deserializeJson(g_json, s, n)) { g_json.clear(); lua_pushnil(l); return 1; }
    deJson(l, g_json.as<JsonVariantConst>());
    g_json.clear();
    return 1;
}

// ==========================================================================================
// Montagem do ambiente (sandbox)
// ==========================================================================================

void registrarModulo(const char* nome, const luaL_Reg* funcs) {
    luaL_newlib(L, funcs);  // (luaL_newlib é macro: precisa do array de verdade)
    lua_setglobal(L, nome);
}

void montarAmbiente() {
    // Só as bibliotecas seguras: nada de io, os, package (require) nem debug.
    luaL_requiref(L, LUA_GNAME, luaopen_base, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    luaL_requiref(L, LUA_COLIBNAME, luaopen_coroutine, 1);
    lua_settop(L, 0);
    // Tira o que lê arquivos ou carrega código de fora (bytecode inclusive).
    for (const char* f : {"dofile", "loadfile", "load"}) { lua_pushnil(L); lua_setglobal(L, f); }
    lua_getglobal(L, "string"); lua_pushnil(L); lua_setfield(L, -2, "dump"); lua_pop(L, 1);
    lua_pushcfunction(L, lua_print); lua_setglobal(L, "print");

    static const luaL_Reg UI[] = {
        {"limpar", ui_limpar}, {"texto", ui_texto}, {"largura_texto", ui_largura_texto},
        {"altura_texto", ui_altura_texto}, {"retangulo", ui_retangulo}, {"circulo", ui_circulo},
        {"linha", ui_linha}, {"triangulo", ui_triangulo}, {"cor", ui_cor}, {"popup", ui_popup},
        {"digitar", ui_digitar}, {"pixels", ui_pixels}, {"quadro", ui_quadro}, {"imagem", ui_imagem},
        {"pasta", ui_pasta}, {"pasta_foco", ui_pasta_foco}, {"alvo", ui_alvo},
        {nullptr, nullptr}};
    luaL_newlib(L, UI);
    lua_pushinteger(L, LARGURA); lua_setfield(L, -2, "LARGURA");
    lua_pushinteger(L, ALTURA); lua_setfield(L, -2, "ALTURA");
    lua_createtable(L, 0, 6);  // ui.cores: as do tema da conta
    lua_pushinteger(L, corFundo()); lua_setfield(L, -2, "fundo");
    lua_pushinteger(L, corTexto()); lua_setfield(L, -2, "texto");
    lua_pushinteger(L, corSecundaria()); lua_setfield(L, -2, "secundario");
    lua_pushinteger(L, seletor::cor()); lua_setfield(L, -2, "destaque");
    lua_pushinteger(L, 0xFFFF); lua_setfield(L, -2, "branco");
    lua_pushinteger(L, 0x0000); lua_setfield(L, -2, "preto");
    lua_setfield(L, -2, "cores");
    lua_setglobal(L, "ui");

    static const luaL_Reg SYS[] = {
        {"millis", sys_millis}, {"hora", sys_hora}, {"data", sys_data}, {"idioma", sys_idioma},
        {"fechar", sys_fechar}, {"bip", sys_bip}, {"tema", sys_tema}, {"memoria", sys_memoria},
        {"tom", sys_tom}, {"ritmo", sys_ritmo}, {"apertada", sys_apertada},
        {nullptr, nullptr}};
    registrarModulo("sys", SYS);

    static const luaL_Reg DADOS[] = {
        {"ler", dados_ler}, {"gravar", dados_gravar}, {"apagar", dados_apagar}, {"listar", dados_listar},
        {nullptr, nullptr}};
    registrarModulo("dados", DADOS);

    static const luaL_Reg PACOTE[] = {{"ler", pacote_ler}, {"tamanho", pacote_tamanho}, {"copiar", pacote_copiar}, {"codigo", pacote_codigo}, {nullptr, nullptr}};
    registrarModulo("pacote", PACOTE);

    static const luaL_Reg IR[] = {{"enviar", ir_enviar}, {nullptr, nullptr}};
    registrarModulo("ir", IR);

    static const luaL_Reg RADIO[] = {{"tocar", radio_tocar}, {"parar", radio_parar}, {"estado", radio_estado}, {"volume", radio_volume}, {nullptr, nullptr}};
    registrarModulo("radio", RADIO);

    static const luaL_Reg JSON[] = {{"codificar", json_codificar}, {"decodificar", json_decodificar}, {nullptr, nullptr}};
    registrarModulo("json", JSON);
}

// deJson fora de uma função do app: sem memória, o erro do Lua derrubaria o sistema.
int deJsonProtegido(lua_State* l) {
    deJson(l, *(const JsonVariantConst*)lua_touserdata(l, 1));
    return 1;
}
bool porJson(JsonVariantConst v) {  // na pilha: o valor, ou nada se falhou
    lua_pushcfunction(L, deJsonProtegido);
    lua_pushlightuserdata(L, &v);
    if (lua_pcall(L, 1, 1, 0) == LUA_OK) return true;
    lua_pop(L, 1);
    return false;
}

// Textos do app: lang/<idioma>.json vira a tabela global L; sem o idioma, cai para o inglês.
void carregarTextos() {
    char c[64];
    File f;
    for (const char* cod : {config::codigo(idioma::atual()), "en"}) {
        snprintf(c, sizeof(c), "lang/%s.json", cod);
        f = apps::abrir(g_id, c);  // no disco em que o app está (C: ou cartão)
        if (f) break;
    }
    if (!f) { lua_newtable(L); lua_setglobal(L, "L"); return; }
    JsonDocument doc;
    DeserializationError erro = deserializeJson(doc, f);
    f.close();
    if (erro || !porJson(doc.as<JsonVariantConst>())) lua_newtable(L);
    lua_setglobal(L, "L");
}

// ==========================================================================================
// Chamadas ao app
// ==========================================================================================

enum class Res { Ok, NaoExiste, Erro, Memoria };
char g_erro[160] = "";

// Roda a função que está na pilha, com 'nargs' argumentos (e 'nret' resultados).
Res rodar(int nargs, int nret) {
    g_inicioCb = millis();
    recortar();
    int st = lua_pcall(L, nargs, nret, 0);
    hal::tela().clearClipRect();
    if (st == LUA_OK) return Res::Ok;
    strlcpy(g_erro, lua_tostring(L, -1) ? lua_tostring(L, -1) : "?", sizeof(g_erro));
    lua_pop(L, 1);
    return st == LUA_ERRMEM ? Res::Memoria : Res::Erro;
}

// Chama a função global 'nome' com 'nargs' argumentos já na pilha (e 'nret' resultados).
Res chamar(const char* nome, int nargs = 0, int nret = 0) {
    lua_getglobal(L, nome);
    if (!lua_isfunction(L, -1)) {
        lua_pop(L, 1 + nargs);
        return Res::NaoExiste;
    }
    lua_insert(L, -1 - nargs);
    return rodar(nargs, nret);
}

// Uma função da tabela do ui.pasta: ao_abrir, ao_voltar... Com 'item', passa o número e o item.
Res chamarPasta(const char* campo, bool item = false) {
    lua_rawgeti(L, LUA_REGISTRYINDEX, g_pasta.opcoes);
    lua_pushstring(L, campo);
    lua_rawget(L, -2);
    if (!lua_isfunction(L, -1)) { lua_pop(L, 2); return Res::NaoExiste; }
    lua_remove(L, -2);
    if (!item || !g_pasta.j.n) return rodar(0, 0);
    lua_pushinteger(L, g_pasta.j.foco + 1);
    lua_rawgeti(L, LUA_REGISTRYINDEX, g_pasta.opcoes);
    lua_pushstring(L, "itens");
    lua_rawget(L, -2);
    lua_remove(L, -2);
    if (lua_istable(L, -1)) { lua_rawgeti(L, -1, g_pasta.j.foco + 1); lua_remove(L, -2); }
    return rodar(2, 0);
}

// A tela do app: a janela, se houver, ou o on_draw().
Res redesenhar() {
    if (!g_pasta.aberta) {
        const Res r = chamar("on_draw");
        return r == Res::NaoExiste ? Res::Ok : r;
    }
    pasta::desenhar(g_pasta.j, g_pasta.titulo);
    if (!g_pasta.j.livre) return Res::Ok;
    lua_rawgeti(L, LUA_REGISTRYINDEX, g_pasta.opcoes);
    lua_pushstring(L, "desenhar");
    lua_rawget(L, -2);
    lua_remove(L, -2);
    const int y = pasta::conteudoY(g_pasta.j) - TOPO;
    for (int v : {0, y, LARGURA, ALTURA - y}) lua_pushinteger(L, v);
    return rodar(4, 0);
}

void telaInicial() {
    barra::desenhar();
    hal::tela().fillRect(0, TOPO, LARGURA, ALTURA, corFundo());
}

// Tela azul (seção 6): o app passou do limite. O aparelho fica nela até religar pela chave.
[[noreturn]] void telaAzul() {
    // Antes de soltar a memória do app, para a RAM livre do registro ser a do erro.
    registro::evento("Memória cheia: %s, maior bloco %u KB", g_nome, (unsigned)(memoria::ler().maiorBloco / 1024));
    char m[64];
    // Longe do limite: quem ficou sem memória foi o aparelho, e não o app.
    if (g_pico + 8 * 1024 < g_limite)
        snprintf(m, sizeof(m), janela::L("Memória cheia: o app usava %u KB", "Memory full: the app used %u KB", "Memoria llena: la app usaba %u KB"),
                 (unsigned)((g_pico + 1023) / 1024));
    else
        snprintf(m, sizeof(m), janela::L("Memória: %u KB de %u KB", "Memory: %u KB of %u KB", "Memoria: %u KB de %u KB"),
             (unsigned)((g_pico + 1023) / 1024), (unsigned)LIMITE_KB);
    // A memória do app sai antes: sem ela livre, os textos da tela azul não apareciam.
    if (L) { lua_close(L); L = nullptr; }
    delete g_faixa;
    g_faixa = nullptr;
    tela_azul::mostrar(g_nome, m);
}

void mostrarErro() {
    registrar("erro: %s", g_erro);
    registro::evento("Erro no app: %s, %s", g_nome, g_erro);
    hal::tela().clearClipRect();
    popup::mostrar(popup::Categoria::Erro, g_nome, g_erro);
}

// Fora de um campo de texto (ui.digitar), ; . , / são as setas, com ou sem o Fn (seção 5).
Tecla teclaDe(const teclado::Evento& ev) {
    if (ev.tecla != Tecla::Caractere || g_digitando) return ev.tecla;
    switch (ev.c) {
        case ';': case ':': return Tecla::Cima;
        case '.': case '>': return Tecla::Baixo;
        case ',': case '<': return Tecla::Esquerda;
        case '/': case '?': return Tecla::Direita;
    }
    return ev.tecla;
}

// Todo app tem Minimizar e Fechar na barra (2026-12-21). ↑ e Tab levam até eles quando o
// on_key() do app não devolve true ("usei esta tecla").


void focarBarra(bool sim) {
    g_naBarra = sim;
    if (!sim) g_focoFechar = false;
    barra::Foco f;
    if (sim) f.item = g_focoFechar ? barra::Item::Fechar : barra::Item::Minimizar;
    barra::definirFoco(f);
}

// Uma tecla com o foco na barra. Devolve 'h' (minimizar), 'q' (fechar) ou 0.
char teclaNaBarra(const teclado::Evento& ev) {
    const Tecla t = ev.ehEsc() ? Tecla::Esc : teclaDe(ev);
    if (t == Tecla::Enter) return g_focoFechar ? 'q' : 'h';
    if (t == Tecla::Baixo || t == Tecla::Esc || t == Tecla::Del || (t == Tecla::Tab && g_focoFechar)) {
        focarBarra(false);
        return 0;
    }
    if (t == Tecla::Esquerda) g_focoFechar = false;
    else if (t == Tecla::Direita || t == Tecla::Tab) g_focoFechar = true;
    focarBarra(true);
    return 0;
}

void empurrarTecla(const teclado::Evento& ev) {
    lua_createtable(L, 0, 6);
    if (ev.tecla == Tecla::Caractere && ev.c > 0 && ev.c < 32) {  // clicou num ui.alvo numerado
        lua_pushstring(L, "clique"); lua_setfield(L, -2, "tecla");
        lua_pushinteger(L, ev.c); lua_setfield(L, -2, "alvo");
        lua_pushboolean(L, ev.shift); lua_setfield(L, -2, "direito");
        return;
    }
    const char* nome = "char";
    switch (teclaDe(ev)) {
        case Tecla::Enter: nome = "enter"; break;
        case Tecla::Del: nome = "del"; break;
        case Tecla::Tab: nome = "tab"; break;
        case Tecla::Espaco: nome = "espaco"; break;
        case Tecla::Esc: nome = "esc"; break;
        case Tecla::Cima: nome = "cima"; break;
        case Tecla::Baixo: nome = "baixo"; break;
        case Tecla::Esquerda: nome = "esquerda"; break;
        case Tecla::Direita: nome = "direita"; break;
        default: break;
    }
    if (ev.tipo == teclado::Tipo::MenuOpcoes) nome = "opcoes";
    else if (ev.ehEsc()) nome = "esc";
    lua_pushstring(L, nome); lua_setfield(L, -2, "tecla");
    if (ev.tecla == Tecla::Caractere && !ev.ehEsc()) {
        const char c[3] = {ev.c, ev.c2, 0};  // um acento do teclado USB tem dois bytes
        lua_pushstring(L, c); lua_setfield(L, -2, "char");
    }
    lua_pushboolean(L, ev.shift); lua_setfield(L, -2, "shift");
    lua_pushboolean(L, ev.ctrl); lua_setfield(L, -2, "ctrl");
    lua_pushboolean(L, ev.alt); lua_setfield(L, -2, "alt");
    lua_pushboolean(L, ev.repeticao); lua_setfield(L, -2, "repetida");
}

void apagarEstado();

// Suspende: on_suspend() -> JSON em /usuarios/<conta>/tmp/<id>/state.json (seção 7).
bool suspender() {
    char pasta[80], caminho[96];
    snprintf(pasta, sizeof(pasta), "/usuarios/%s/tmp/%s", g_conta, g_id);
    caminhoEstado(g_conta, g_id, caminho, sizeof(caminho));
    JsonDocument doc;
    char resumo[64] = "";
    // on_suspend() devolve o estado e, opcionalmente, uma linha de resumo para a Visão de
    // tarefas (ex.: "Editando notas.txt").
    Res r = chamar("on_suspend", 0, 2);
    if (r == Res::Ok) {
        if (lua_istable(L, -2)) paraJson(L, -2, doc.to<JsonVariant>(), 0);
        if (lua_type(L, -1) == LUA_TSTRING) strlcpy(resumo, lua_tostring(L, -1), sizeof(resumo));
        lua_pop(L, 2);
    } else if (r == Res::Erro || r == Res::Memoria) {
        mostrarErro();
        return false;
    }
    if (doc.isNull()) doc.to<JsonObject>();
    arquivos::criarPastas(pasta);
    File f = drives::de(caminho).open(caminho, FILE_WRITE);  // tmp/ fica no C:
    size_t n = f ? serializeJson(doc, f) : 0;
    if (f) f.close();
    f = n ? drives::de(caminho).open(caminho, FILE_READ) : File();
    const bool gravou = f && f.size() == measureJson(doc) && !doc.overflowed();
    if (f) f.close();
    if (!gravou) {  // sem espaço no C:: um estado cortado faria o app voltar estragado
        apagarEstado();
        strlcpy(g_erro, idioma::atual() == idioma::Lingua::Pt   ? "Sem espaço na memória interna: o que estava aberto não foi guardado."
                        : idioma::atual() == idioma::Lingua::Es ? "Sin espacio en la memoria interna: lo que estaba abierto no se guardó."
                                                                : "No space in the internal storage: what was open was not kept.", sizeof(g_erro));
        mostrarErro();
        return false;
    }
    tarefas::registrar(g_conta, g_id, resumo);
    registrar("suspenso (%u bytes de estado)", (unsigned)n);
    return true;
}

void apagarEstado() {
    char pasta[80];
    snprintf(pasta, sizeof(pasta), "/usuarios/%s/tmp/%s", g_conta, g_id);
    if (drives::montado(pasta) && drives::existe(pasta)) arquivos::apagarRecursivo(pasta);
    tarefas::remover(g_conta, g_id);
}

void fechar() {
    if (chamar("on_close") == Res::Erro) mostrarErro();
    apagarEstado();
    registrar("fechado");
}

// Lê o arquivo inteiro do SD (o main.lua é texto; nada de bytecode).
char* lerArquivo(const char* id, const char* rel, size_t& n) {
    File f = apps::abrir(id, rel);
    if (!f) return nullptr;
    n = f.size();
    char* buf = (char*)malloc(n + 1);
    if (buf) { f.read((uint8_t*)buf, n); buf[n] = 0; }
    f.close();
    return buf;
}

// ==========================================================================================
// Apps em Python (projetos do UIFlow2)
//
// O programa roda numa tarefa dele, que só existe enquanto o app está aberto, e se reveza com
// a tarefa principal: nunca os dois ao mesmo tempo. O programa passa a vez a cada 30 ms, até
// dentro de um laço (py/motor.c), e o sistema dá a volta normal dele (teclado, barra,
// bloqueio, pop-ups) na pilha de sempre. Um programa preso dentro de uma conta do motor não
// passa a vez: aí o sistema o para à força nas voltas, e o Fechar mata a tarefa.
// ==========================================================================================

constexpr size_t PY_PILHA = 13 * 1024, PY_PILHA_PROGRAMA = 10 * 1024;
constexpr uint32_t PY_PRESO_MS = 1000, PY_FECHAR_MS = 400;

struct FontePy { fonte_t base; char* texto; size_t n, i; };
FontePy g_fonte;
SemaphoreHandle_t g_vezApp = nullptr, g_vezSistema = nullptr;
volatile bool g_pyAcabou = false;
volatile fim_t g_pyFim = FIM_NORMAL;
char g_teclas[32];
uint8_t g_tecIni = 0, g_tecFim = 0;
char g_pyErro[400];   // o que mostrar: o fim do texto do erro
size_t g_pyErroN = 0;

int fontLer(fonte_t* s) {
    auto* f = reinterpret_cast<FontePy*>(s);
    return f->i < f->n ? (uint8_t)f->texto[f->i++] : -1;
}
// O MicroPython já compilou: o texto do programa sai da RAM.
void fontFechar(fonte_t* s) {
    auto* f = reinterpret_cast<FontePy*>(s);
    free(f->texto);
    f->texto = nullptr;
    f->n = f->i = 0;
}

// "Traceback ... line 4 ... ZeroDivisionError: divide by zero" vira "Linha 4: ZeroDivisionError:
// divide by zero" (a última linha do programa citada). O texto inteiro vai para o log antes.
void resumirErro() {
    registrar("erro: %s", g_pyErro);
    while (g_pyErroN && g_pyErro[g_pyErroN - 1] == '\n') g_pyErro[--g_pyErroN] = 0;
    int linha = 0;
    for (const char* p = g_pyErro; (p = strstr(p, "line ")); p += 5) linha = atoi(p + 5);
    const char* fim = strrchr(g_pyErro, '\n');
    char r[sizeof(g_erro)];
    if (linha) snprintf(r, sizeof(r), "%s %d: %s", idioma::atual() == idioma::Lingua::Pt ? "Linha"
                        : idioma::atual() == idioma::Lingua::Es ? "Línea" : "Line", linha, fim ? fim + 1 : g_pyErro);
    else strlcpy(r, fim ? fim + 1 : g_pyErro, sizeof(r));
    strlcpy(g_erro, r, sizeof(g_erro));
}

void tarefaPython(void*) {
    while (xSemaphoreTake(g_vezApp, portMAX_DELAY) != pdTRUE) {}
    g_pyFim = motor_rodar(&g_fonte.base, LIMITE_KB * 1024, PY_PILHA_PROGRAMA);
    g_pyAcabou = true;
    xSemaphoreGive(g_vezSistema);
    for (;;) vTaskSuspend(nullptr);  // quem abriu apaga a tarefa
}

void porTecla(const teclado::Evento& ev) {
    int c = 0;  // os códigos do MatrixKeyboard do UIFlow2
    switch (ev.tecla) {
        case Tecla::Caractere: if (ev.c2) return; c = ev.c; break;
        case Tecla::Enter: c = 0x0D; break;
        case Tecla::Del: c = 0x08; break;
        case Tecla::Espaco: c = ' '; break;
        case Tecla::Esc: c = 0x1B; break;
        case Tecla::Esquerda: c = 180; break;
        case Tecla::Cima: c = 181; break;
        case Tecla::Baixo: c = 182; break;
        case Tecla::Direita: c = 183; break;
        default: return;
    }
    const uint8_t prox = (g_tecFim + 1) % sizeof(g_teclas);
    if (prox == g_tecIni) return;  // o programa não está lendo: descarta
    g_teclas[g_tecFim] = c;
    g_tecFim = prox;
}

// O programa voltaria do começo: o motor não tem como guardar onde ele estava.
void minimizarPython() {
    char pasta[80], caminho[96];
    snprintf(pasta, sizeof(pasta), "/usuarios/%s/tmp/%s", g_conta, g_id);
    caminhoEstado(g_conta, g_id, caminho, sizeof(caminho));
    arquivos::criarPastas(pasta);
    File f = drives::de(caminho).open(caminho, FILE_WRITE);
    if (f) { f.print("{}"); f.close(); }
    tarefas::registrar(g_conta, g_id, idioma::atual() == idioma::Lingua::Pt   ? "Recomeça ao voltar"
                                      : idioma::atual() == idioma::Lingua::Es ? "Vuelve a empezar al abrir"
                                                                              : "Starts over when reopened");
    registrar("minimizado (o programa recomeca ao voltar)");
}

// Dá a vez ao programa e espera ele passar. Falso = não passou em 'ms' e está parado à força.
bool darVez(TaskHandle_t t, uint32_t ms, bool parado) {
    cm_dar_tela();
    if (parado) vTaskResume(t);
    else xSemaphoreGive(g_vezApp);
    bool passou = xSemaphoreTake(g_vezSistema, pdMS_TO_TICKS(ms)) == pdTRUE;
    while (!passou) {
        vTaskSuspend(t);
        passou = xSemaphoreTake(g_vezSistema, 0) == pdTRUE;  // passou bem agora
        if (passou) { vTaskResume(t); break; }
        if (!cm_ocupado) break;
        vTaskResume(t);  // no meio de um desenho: a tela é dele até acabar
        passou = xSemaphoreTake(g_vezSistema, pdMS_TO_TICKS(5)) == pdTRUE;
    }
    cm_tomar_tela();
    return passou;
}

Saida executarPython(char* codigo, size_t n) {
    static StaticSemaphore_t s1, s2;
    g_vezApp = xSemaphoreCreateBinaryStatic(&s1);
    g_vezSistema = xSemaphoreCreateBinaryStatic(&s2);
    g_fonte = {{fontLer, fontFechar}, codigo, n, 0};
    g_pyAcabou = false;
    g_tecIni = g_tecFim = 0;
    g_pyErroN = 0;
    g_pyErro[0] = 0;

    TaskHandle_t t = nullptr;
    // No mesmo núcleo e com a mesma prioridade: parar a tarefa nunca a pega numa seção crítica.
    if (xTaskCreatePinnedToCore(tarefaPython, "python", PY_PILHA, nullptr, uxTaskPriorityGet(nullptr), &t,
                                xPortGetCoreID()) != pdPASS) {
        fontFechar(&g_fonte.base);
        strlcpy(g_erro, "sem memoria", sizeof(g_erro));
        mostrarErro();
        return Saida::Erro;
    }
    g_python = true;
    // Sai dos suspensos: ele está na tela.
    apagarEstado();
    barra::definirJanela(true);
    telaInicial();
    registrar("aberto (Python, %u bytes)", (unsigned)n);

    Saida saida = Saida::Fechou;
    bool rodando = true, parado = false, avisou = false;
    size_t ram = 0;
    unsigned pilha = 0;
    for (;;) {
        if (rodando) {
            const bool passou = darVez(t, parado ? 40 : PY_PRESO_MS, parado);
            if (!passou && !parado) registrar("o programa nao passa a vez (preso numa conta)");
            parado = !passou;
            if (motor_memoria()) ram = motor_memoria();
            if (g_pyAcabou) {
                rodando = false;
                pilha = uxTaskGetStackHighWaterMark(t);
                vTaskDelete(t);
                registrar("programa terminou: fim %d, %u KB tomados, %u KB em uso no pico, pilha livre %u", (int)g_pyFim,
                          (unsigned)(ram / 1024), (unsigned)((motor_pico + 1023) / 1024), pilha);
                if (g_pyFim == FIM_ERRO || g_pyFim == FIM_SEM_MEMORIA) break;
            }
        }
        sistema::tick();
        barra::atualizar();
        // Um erro que o programa pegou e mostrou (print_error_msg) aparece uma vez.
        if (!rodando && g_pyErroN && !avisou) {
            avisou = true;
            resumirErro();
            popup::mostrar(popup::Categoria::Erro, g_nome, g_erro);
            break;
        }
        if (sistema::bloqueioPendente()) { if (!navegar::fechando()) minimizarPython(); saida = Saida::Bloquear; break; }
        teclado::Evento ev;
        char pedido = 0;
        while (!pedido && teclado::proximo(ev)) {
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            if (g_naBarra) pedido = teclaNaBarra(ev);
            else if (ev.tecla == Tecla::Tab) focarBarra(true);  // o Tab é do sistema nestes apps
            else if (!rodando && ev.ehEsc()) pedido = 'q';
            else porTecla(ev);
        }
        if (pedido == 'h') { minimizarPython(); saida = Saida::Suspendeu; break; }
        if (pedido == 'q') break;
    }

    barra::definirFoco({});
    barra::definirJanela(false);
    if (rodando) {
        const uint32_t t0 = millis();
        motor_encerrar();
        while (!g_pyAcabou && millis() - t0 < PY_FECHAR_MS) {
            esp_task_wdt_reset();
            parado = !darVez(t, 50, parado);
        }
        const bool matou = !g_pyAcabou;
        if (motor_memoria()) ram = motor_memoria();
        vTaskDelete(t);
        if (matou) motor_limpar();
        registrar("fechado em %u ms%s; %u KB tomados, %u KB em uso no pico", (unsigned)(millis() - t0),
                  matou ? " (tarefa morta)" : "", (unsigned)(ram / 1024), (unsigned)((motor_pico + 1023) / 1024));
    } else if (g_pyFim == FIM_SEM_MEMORIA) {
        g_pico = ram;
        telaAzul();
    } else if (g_pyFim == FIM_ERRO) {
        resumirErro();
        registro::evento("Erro no app: %s, %s", g_nome, g_erro);
        popup::mostrar(popup::Categoria::Erro, g_nome, g_erro);
        saida = Saida::Erro;
    }
    fontFechar(&g_fonte.base);
    hal::tela().clearClipRect();
    g_python = false;
    return saida;
}

}  // namespace

// O que o motor do Python pede ao sistema (py/camada.h).
}  // namespace lua_app

int cm_tecla() {
    using namespace lua_app;
    if (g_tecIni == g_tecFim) return 0;
    const int c = (uint8_t)g_teclas[g_tecIni];
    g_tecIni = (g_tecIni + 1) % sizeof(g_teclas);
    return c;
}

// Guarda o fim do texto: é onde estão a linha e o nome do erro.
void cm_excecao(const char* s, size_t n) {
    using namespace lua_app;
    constexpr size_t MAX = sizeof(g_pyErro) - 1;
    if (n > MAX) { s += n - MAX; n = MAX; }
    if (g_pyErroN + n > MAX) {
        const size_t sai = g_pyErroN + n - MAX;
        memmove(g_pyErro, g_pyErro + sai, g_pyErroN - sai);
        g_pyErroN -= sai;
    }
    memcpy(g_pyErro + g_pyErroN, s, n);
    g_pyErroN += n;
    g_pyErro[g_pyErroN] = 0;
}

void cm_erro(const char* t) { cm_excecao(t, strlen(t)); }

void cm_ceder() {
    using namespace lua_app;
    xSemaphoreGive(g_vezSistema);
    while (xSemaphoreTake(g_vezApp, portMAX_DELAY) != pdTRUE) {}
}

namespace lua_app {

void fecharSuspenso(const char* id, int conta) {
    char pasta[80];
    snprintf(pasta, sizeof(pasta), "/usuarios/%s/tmp/%s", contas::conta(conta).id, id);
    if (drives::montado(pasta) && drives::existe(pasta)) arquivos::apagarRecursivo(pasta);
    tarefas::remover(contas::conta(conta).id, id);
    if (!strcmp(radio::app(), id)) radio::parar();
    Serial.printf("[app:%s] fechado pela Visao de tarefas\n", id);
}

bool suspenso(const char* id, int conta) {
    char c[96];
    caminhoEstado(contas::conta(conta).id, id, c, sizeof(c));
    return drives::montado(c) && drives::existe(c);
}

const char* aberto() { return L || g_python ? g_id : ""; }

// O pico que o app declara no manifesto, em KB (sem ele, um valor de jogo).
static bool temPermissao(const char* id, const char* qual) {
    JsonDocument doc;
    File f = apps::abrir(id, "manifest.json");
    if (f) { deserializeJson(doc, f); f.close(); }
    for (JsonVariantConst v : doc["permissoes"].as<JsonArrayConst>()) if (!strcmp(v | "", qual)) return true;
    return false;
}

int memoriaDoApp(const char* id) {
    JsonDocument doc;
    File f = apps::abrir(id, "manifest.json");
    if (f) { deserializeJson(doc, f); f.close(); }
    return constrain((int)(doc["memoria_kb"] | 90), 10, (int)LIMITE_KB);
}

Saida executar(const char* id, int conta) {
    const ponteiro::App semMouse;  // a seta só aparece se o app usar ui.alvo ou ui.pasta
    strlcpy(g_id, id, sizeof(g_id));
    strlcpy(g_conta, contas::conta(conta).id, sizeof(g_conta));
    strlcpy(g_nome, id, sizeof(g_nome));
    bool assinado = false;
    for (int i = 0; i < apps::quantidade(); i++)
        if (!strcmp(apps::app(i).id, id)) { strlcpy(g_nome, apps::nome(i), sizeof(g_nome)); assinado = apps::app(i).assinado; }
    g_usado = g_pico = g_vivo = 0;
    g_limpando = false;
    g_limpezas = 0;
    g_pedirFechar = g_redesenhar = g_digitando = g_naBarra = g_focoFechar = g_noQuadro = false;
    g_ritmo = TICK_MS;
    g_podeIr = temPermissao(id, "ir");
    g_podeRadio = temPermissao(id, "net") && temPermissao(id, "audio");
    g_volumeMudou = false;
    // O app da rádio conta também o que ela vai usar.
    const int precisa = memoriaDoApp(id) + 60 + (g_podeRadio && !radio::ativa() ? radio::KB : 0);
    memoria::imprimir("antes do app");
    // Apertado para um jogo: a ligação parada do Aurium Remote (~45 KB) sai e volta depois.
    const memoria::Estado ram = memoria::ler();
    m5remote::Segurar semRemote(false);
    if (ram.livre < (size_t)max(125, precisa) * 1024 || ram.maiorBloco < 60 * 1024) {
        semRemote.ligar();
        memoria::imprimir("sem o remote");
    }
    // Ainda não cabe junto com a rádio: ela para e volta quando este app fechar (seção 7). Se é o app dela, volta
    // logo depois de ele abrir: abrir gasta uns 30 KB a mais por um instante, e dava tela azul (2026-12-25).
    struct SemRadio { bool sim = false; void voltar() { if (sim) { sim = false; radio::pausar(false); } } ~SemRadio() { voltar(); } } semRadio;
    if (radio::ativa() && (memoria::ler().livre < (size_t)precisa * 1024 || memoria::ler().maiorBloco < 50 * 1024)) {
        semRadio.sim = true;
        radio::pausar(true);
        memoria::imprimir("sem a radio");
    }
    // Ainda não cabe: o Bluetooth sai enquanto o app está aberto e volta quando ele fechar.
    struct SemBluetooth { ~SemBluetooth() { bluetooth::pausar(false); } } semBluetooth;
    // Os 60 KB a mais são da tela dos jogos (ui.quadro) e das mensagens que chegarem.
    if (bluetooth::ligado() && (memoria::ler().livre < (size_t)precisa * 1024 || memoria::ler().maiorBloco < 50 * 1024)) {
        bluetooth::pausar(true);
        memoria::imprimir("sem o bt");
    }
    // Com alguém acessando o aparelho, a ligação do Aurium Remote não sai sozinha, e um jogo ficava
    // sem RAM no meio (tela azul no Fórmula GT, 2026-12-24). Os 45 KB: a tela do jogo e o piso.
    if (m5remote::ocupado() && (memoria::ler().livre < (size_t)(memoriaDoApp(id) + 45) * 1024 || memoria::ler().maiorBloco < 32 * 1024)) {
        if (popup::mostrar(popup::Categoria::Decisao, g_nome,
                           janela::L("Não há memória para este app junto com o acesso remoto. Encerrar o acesso e abrir o app?",
                                     "There is not enough memory for this app during remote access. End the access and open the app?",
                                     "No hay memoria para esta app durante el acceso remoto. ¿Terminar el acceso y abrir la app?")) != popup::Escolha::Sim)
            return Saida::Fechou;
        m5remote::encerrarEsperando();
        semRemote.ligar();
        memoria::imprimir("sem o acesso remoto");
        if (memoria::ler().livre < (size_t)(memoriaDoApp(id) + 20) * 1024) {  // melhor um aviso que a tela azul
            registro::evento("Sem memória para abrir: %s, maior bloco %u KB", g_nome, (unsigned)(memoria::ler().maiorBloco / 1024));
            popup::mostrar(popup::Categoria::Erro, g_nome,
                           janela::L("Ainda falta memória para abrir este app. Reinicie o aparelho e tente de novo.",
                                     "There is still not enough memory to open this app. Restart the device and try again.",
                                     "Aún falta memoria para abrir esta app. Reinicia el equipo e inténtalo de nuevo."));
            return Saida::Fechou;
        }
    }

    // Apps não assinados só rodam no modo desenvolvedor (12.1 e 12.3).
    const bool dev = shell::liberado();
    if (!dev && !assinado) {
        popup::mostrar(popup::Categoria::Erro, g_nome,
                       idioma::atual() == idioma::Lingua::Pt ? "App não assinado: ligue o modo desenvolvedor."
                       : idioma::atual() == idioma::Lingua::Es ? "App sin firma: activa el modo desarrollador."
                                                               : "Unsigned app: turn on developer mode.");
        return Saida::Erro;
    }

    // Um projeto do UIFlow2 tem main.py no lugar do main.lua.
    const bool python = !apps::existe(id, "main.lua") && apps::existe(id, "main.py");
    const char* principal = python ? "main.py" : "main.lua";
    if (!python) {
        g_livreDeAssinatura = dev;
        g_nCodigos = 0;
        g_codigos = (aup::Codigo*)malloc(MAX_CODIGOS * sizeof(aup::Codigo));
        if (g_codigos && !dev) g_nCodigos = aup::codigosAssinados(apps::disco(id), id, g_codigos, MAX_CODIGOS);
    }
    struct Soltar { ~Soltar() { texto::reservarPapel(false); apagarProntos(); free(g_codigos); g_codigos = nullptr; g_nCodigos = 0; } } soltar;
    size_t n = 0;
    char* codigo = python ? lerArquivo(id, principal, n) : nullptr;
    if (python ? !codigo : !apps::existe(id, principal)) {
        snprintf(g_erro, sizeof(g_erro), "%s nao encontrado", principal);
        mostrarErro();
        return Saida::Erro;
    }

    // O código que vai rodar é o que foi assinado (7.1). No modo desenvolvedor pode mudar.
    const auto alterado = [] {
        popup::mostrar(popup::Categoria::Bloqueio, g_nome,
                       idioma::atual() == idioma::Lingua::Pt ? "Os arquivos deste app foram alterados. Instale o app de novo."
                       : idioma::atual() == idioma::Lingua::Es ? "Los archivos de esta app fueron alterados. Instala la app de nuevo."
                                                               : "This app's files were changed. Install the app again.");
        return Saida::Erro;
    };

    if (python) {
        if (!dev && !aup::conteudoConfere(apps::disco(id), id, principal, (const uint8_t*)codigo, n)) {
            free(codigo);
            return alterado();
        }
        const Saida s = executarPython(codigo, n);
        memoria::imprimir("depois do app");
        return s;
    }

        g_faixaMenor = memoriaDoApp(id) >= 100;
    g_lugar = g_podeRadio ? nullptr : malloc(LARGURA * (g_faixaMenor ? FAIXA / 2 : FAIXA) * 2 + 32);
    L = lua_newstate(alocar, nullptr);
    if (!L) { soltarLugar(); strlcpy(g_erro, "sem memoria", sizeof(g_erro)); mostrarErro(); return Saida::Erro; }
    lua_sethook(L, gancho, LUA_MASKCOUNT, 1000);
    montarAmbiente();
    carregarTextos();

    g_inicioCb = millis();
    const Carga carga = carregar(L, principal);
    if (carga == Carga::Alterado || carga == Carga::NaoExiste) {
        soltarLugar();
        lua_close(L);
        L = nullptr;
        return alterado();
    }
    int st = carga == Carga::Ok ? LUA_OK : faltouMemoria() ? LUA_ERRMEM : LUA_ERRSYNTAX;
    Res r = Res::Ok;
    if (st == LUA_OK) {
        recortar();
        st = lua_pcall(L, 0, 0, 0);
        hal::tela().clearClipRect();
    }
    if (st != LUA_OK) {
        strlcpy(g_erro, lua_tostring(L, -1) ? lua_tostring(L, -1) : "?", sizeof(g_erro));
        r = st == LUA_ERRMEM ? Res::Memoria : Res::Erro;
    }
    // A RAM é curta: solta o que a carga deixou e faz o coletor começar um ciclo novo com +30%
    // de uso (o normal do Lua é esperar dobrar).
    lua_gc(L, LUA_GCINC, 130, 0, 0);
    lua_gc(L, LUA_GCCOLLECT, 0);
    registrar("aberto: %u KB de %u KB", (unsigned)(g_usado / 1024), (unsigned)LIMITE_KB);

    barra::definirJanela(true, g_pasta.aberta);
    telaInicial();
    // Volta da suspensão (com o estado) ou começa do zero.
    if (r == Res::Ok) {
        char est[96];
        caminhoEstado(g_conta, g_id, est, sizeof(est));
        File f = drives::existe(est) ? drives::de(est).open(est, FILE_READ) : File();
        if (f && !f.size()) { f.close(); f = File(); }  // posto nos abertos ao ligar (core/inicio): começa do zero
        if (f) {
            JsonDocument doc;
            bool ok = !deserializeJson(doc, f);
            f.close();
            if (!ok) lua_newtable(L);
            else if (!porJson(doc.as<JsonVariantConst>())) r = Res::Memoria;
            if (r == Res::Ok) r = chamar("on_resume", 1);
            if (r == Res::NaoExiste) r = chamar("on_start");
            registrar("retomado");
        } else {
            r = chamar("on_start");
        }
        if (r == Res::NaoExiste) r = Res::Ok;
        if (r == Res::Ok) {
            g_redesenhar = false;
            r = redesenhar();
        }
    }

    soltarLugar();
    if (g_podeRadio) {
        texto::reservarPapel(true);
        if (semRadio.sim && !strcmp(radio::app(), id)) {
            lua_gc(L, LUA_GCCOLLECT, 0);
            semRadio.voltar();
        }
    }
    const uint32_t abriuEm = millis();
    Saida saida = Saida::Fechou;
    uint32_t ultimoTick = millis();
    const bool temTick = [] { lua_getglobal(L, "on_tick"); bool t = lua_isfunction(L, -1); lua_pop(L, 1); return t; }();

    size_t menorLivre = SIZE_MAX;
    while (r == Res::Ok) {
        // Cada vez que a RAM livre bate um novo mínimo, fica no log: é o que explica uma queda.
        const size_t livre = ESP.getFreeHeap();
        if (livre + 2048 < menorLivre) {
            menorLivre = livre;
            Serial.printf("[app:%s] usa %u KB, livre %u KB, maior bloco %u KB, %d limpeza(s)\n", g_id, (unsigned)(g_usado / 1024),
                          (unsigned)(livre / 1024), (unsigned)(ESP.getMaxAllocHeap() / 1024), g_limpezas);
        }
        sistema::tick();
        barra::atualizar();
        if (sistema::bloqueioPendente()) {
            if (navegar::fechando()) fechar();  // o Fechar da barra, com o mouse
            else suspender();
            saida = Saida::Bloquear;
            break;
        }
        if (g_digitando) teclado::marcarDigitacao();
        teclado::Evento ev;
        bool acabou = false;
        while (!acabou && r == Res::Ok && teclado::proximo(ev)) {
            // Os atalhos do sistema (Opt + tecla, Alt + Tab) param antes daqui: ui/navegar.
            if (ev.tipo == teclado::Tipo::Atalho || ev.tipo == teclado::Tipo::ToqueOpt) continue;
            if (g_naBarra) {
                const char c = ev.tipo == teclado::Tipo::Tecla ? teclaNaBarra(ev) : 0;
                if (c == 'h') { suspender(); saida = Saida::Suspendeu; acabou = true; }
                else if (c == 'q') { fechar(); saida = Saida::Fechou; acabou = true; }
                continue;
            }
            if (g_pasta.aberta && !g_pasta.j.livre && !g_digitando) {
                // A janela anda sozinha; o app só recebe o que ela não usa.
                pasta::Acao a = pasta::Acao::Nada;
                if (ev.tipo == teclado::Tipo::MenuOpcoes) a = pasta::Acao::Menu;
                else if (ev.tipo == teclado::Tipo::Tecla && !ev.ctrl)
                    a = pasta::tecla(g_pasta.j, ev.ehEsc() ? Tecla::Esc : teclaDe(ev));
                if (a == pasta::Acao::Minimizar) { suspender(); saida = Saida::Suspendeu; acabou = true; continue; }
                if (a == pasta::Acao::Fechar) { fechar(); saida = Saida::Fechou; acabou = true; continue; }
                const bool abre = a == pasta::Acao::Abrir || a == pasta::Acao::Entrar;
                const char* f = abre ? "ao_abrir" : a == pasta::Acao::Menu ? "ao_menu"
                              : a == pasta::Acao::Buscar ? "ao_buscar"
                              : a == pasta::Acao::Voltar || a == pasta::Acao::Subir ? "ao_voltar" : nullptr;
                if (a == pasta::Acao::Usou || a == pasta::Acao::Modo) continue;
                if (f) {
                    r = chamarPasta(f, abre || a == pasta::Acao::Menu);
                    if (r != Res::NaoExiste) { if (g_redesenhar) break; continue; }
                    r = Res::Ok;
                }
            }
            empurrarTecla(ev);
            r = chamar("on_key", 1, 1);
            bool usou = false;
            if (r == Res::Ok) { usou = lua_toboolean(L, -1); lua_pop(L, 1); }
            if (r == Res::NaoExiste) r = Res::Ok;
            const Tecla t = teclaDe(ev);
            if (r == Res::Ok && !usou && !g_digitando && !g_pedirFechar && ev.tipo == teclado::Tipo::Tecla &&
                (t == Tecla::Cima || t == Tecla::Tab))
                focarBarra(true);
        }
        if (acabou) break;
        if (r == Res::Ok && temTick && millis() - ultimoTick >= g_ritmo) {
            ultimoTick = millis();
            lua_pushinteger(L, (lua_Integer)(ultimoTick & 0x7FFFFFFF));
            r = chamar("on_tick", 1);
        }
        if (r == Res::Ok && g_redesenhar) {
            g_redesenhar = false;
            r = redesenhar();
        }
        if (r == Res::Ok && g_pedirFechar) { fechar(); saida = Saida::Fechou; break; }
    }

    barra::definirFoco({});
    barra::definirJanela(false);
    // Minimizado, a rádio continua; fechado ou com erro, para.
    if ((r != Res::Ok || saida == Saida::Fechou) && radio::ativa() && !strcmp(radio::app(), g_id)) radio::parar();
    if (g_volumeMudou) config::salvar();
    if (r == Res::Memoria) {
        registrar("sem memoria: pico %u KB de %u KB", (unsigned)(g_pico / 1024), (unsigned)LIMITE_KB);
        memoria::imprimir("sem memoria");
        apagarEstado();
        telaAzul();
    } else if (r == Res::Erro) {
        // Falhou logo ao voltar: o estado guardado pode ser a causa, e o app falharia sempre.
        if (millis() - abriuEm < 5000) apagarEstado();
        mostrarErro();
        saida = Saida::Erro;
    }

    hal::tela().clearClipRect();
    esquecerPasta();
    lua_close(L);
    L = nullptr;
    g_json.clear();
    g_jsonTexto = String();
    delete g_faixa;
    g_faixa = nullptr;
    Serial.printf("[app:%s] pico de memoria: %u KB (sobra %u bytes nao devolvidos)\n", g_id,
                  (unsigned)(g_pico / 1024), (unsigned)g_usado);
    memoria::imprimir("depois do app");
    return saida;
}

}  // namespace lua_app

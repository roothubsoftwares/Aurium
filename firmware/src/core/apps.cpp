#include "apps.h"

#include "../ui/icones_apps.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <SD.h>
#include <ctype.h>
#include <string.h>
#include "../hal/hal.h"
#include "config.h"
#include "idioma.h"
#include "drives.h"
#include "aup.h"

namespace apps {

namespace {

// Apps nativos da v1 (seção 11). Cores provisórias até haver ícones de verdade.
const App NATIVOS[] = {
    {"configuracoes", {"Configurações", "Settings", "Ajustes"}, 0x6B6D, false},
    {"meu_m5", {"Meu M5", "My M5", "Mi M5"}, 0x0476, false},
    {"lixeira", {"Lixeira", "Trash", "Papelera"}, 0x8410, false},
    {"gravador", {"Gravador", "Recorder", "Grabadora"}, 0xE1C6, false},
    {"editor", {"Editor de texto", "Text editor", "Editor de texto"}, 0x0476, false},
    {"loja", {"Loja", "Store", "Tienda"}, 0xFD20, false},
    {"tarefas", {"Gerenciador de tarefas", "Task manager", "Administrador de tareas"}, 0x4508, false},
    {"arquivos", {"Arquivos", "Files", "Archivos"}, 0xFE00, false},
    {"instalador", {"Instalador de pacotes", "Package installer", "Instalador de paquetes"}, 0x8010, false},
    {"terminal", {"Terminal", "Terminal", "Terminal"}, 0x2104, false},
    {"remote", {"Aurium Remote", "Aurium Remote", "Aurium Remote"}, 0xE8E4, false},
};
constexpr int N_NATIVOS = sizeof(NATIVOS) / sizeof(NATIVOS[0]);
constexpr int MAX_LUA = 24;

// Apps do SD: os textos ficam guardados aqui e o App aponta para eles.
struct Guardado {
    char id[24];
    char nome[3][28];
};
Guardado g_guardados[MAX_LUA];
App g_lua[MAX_LUA];
int g_nLua = 0;

constexpr int MAX = N_NATIVOS + MAX_LUA;
int g_ordem[MAX];
int g_n = N_NATIVOS;
bool g_ordenado = false;

const App& bruto(int k) { return k < N_NATIVOS ? NATIVOS[k] : g_lua[k - N_NATIVOS]; }

uint16_t corDeTexto(const char* c, uint16_t padrao) {
    if (!c || c[0] != '#' || strlen(c) != 7) return padrao;
    long v = strtol(c + 1, nullptr, 16);
    return ((v >> 8) & 0xF800) | ((v >> 5) & 0x07E0) | ((v >> 3) & 0x001F);
}

// id do app: minúsculas, números e _ (7.1).
bool idValido(const char* id) {
    if (!*id) return false;
    for (const char* p = id; *p; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_')) return false;
    return true;
}

// Próximo caractere "de comparação": minúsculo e sem acento (Latin-1 em UTF-8).
char proximo(const unsigned char*& p) {
    if (!*p) return 0;
    unsigned c = *p++;
    if (c >= 0xC0 && (*p & 0xC0) == 0x80) {
        c = ((c & 0x1F) << 6) | (*p++ & 0x3F);
        static const char* const MAPA = "aaaaaaaceeeeiiiidnooooo_ouuuuyts"
                                        "aaaaaaaceeeeiiiidnooooo_ouuuuyty";
        return (c >= 0xC0 && c <= 0xFF) ? MAPA[c - 0xC0] : '~';
    }
    if (c >= 0x80) {
        while ((*p & 0xC0) == 0x80) p++;
        return '~';
    }
    return (char)tolower(c);
}

int comparar(const char* a, const char* b) {
    const unsigned char* pa = (const unsigned char*)a;
    const unsigned char* pb = (const unsigned char*)b;
    for (;;) {
        char ca = proximo(pa), cb = proximo(pb);
        if (ca != cb || !ca) return (int)(unsigned char)ca - (int)(unsigned char)cb;
    }
}

// Os apps de /apps num disco. Um id que já está no outro disco é pulado (vale o do C:).
void lerDisco(fs::FS& fs, bool noC) {
    File raiz = fs.open("/apps");
    if (!raiz || !raiz.isDirectory()) { if (raiz) raiz.close(); return; }
    for (File d = raiz.openNextFile(); d && g_nLua < MAX_LUA; d = raiz.openNextFile()) {
        if (!d.isDirectory()) { d.close(); continue; }
        String dir = String("/apps/") + d.name();
        Guardado& gd = g_guardados[g_nLua];
        strlcpy(gd.id, d.name(), sizeof(gd.id));
        d.close();
        if (!idValido(gd.id)) continue;
        bool repetido = false;
        for (int i = 0; i < g_nLua; i++) repetido |= !strcmp(g_lua[i].id, gd.id);
        if (repetido) { Serial.printf("[apps] %s esta nos dois discos: vale o do C:\n", gd.id); continue; }
        if (!drives::existeEm(fs, (dir + "/manifest.json").c_str()) || 
            (!drives::existeEm(fs, (dir + "/main.lua").c_str()) && !drives::existeEm(fs, (dir + "/main.py").c_str()))) continue;
        const bool assinado = aup::appAssinado(fs, gd.id);
        if (!assinado && !config::aparelho().modoDesenvolvedor) continue;
        File m = fs.open(dir + "/manifest.json");
        if (!m) continue;
        JsonDocument doc;
        DeserializationError erro = deserializeJson(doc, m);
        m.close();
        if (erro) { Serial.printf("[apps] %s: manifest invalido (%s)\n", gd.id, erro.c_str()); continue; }
        static const char* const COD[3] = {"pt", "en", "es"};
        for (int l = 0; l < 3; l++) {
            // Sem o idioma, cai para o inglês (9.6) e depois para o id.
            const char* n = doc["nome"][COD[l]] | (doc["nome"]["en"] | (doc["nome"] | gd.id));
            strlcpy(gd.nome[l], n, sizeof(gd.nome[l]));
        }
        App& a = g_lua[g_nLua];
        a.id = gd.id;
        for (int l = 0; l < 3; l++) a.nome[l] = gd.nome[l];
        a.cor = corDeTexto(doc["cor"] | "", 0x528A);
        a.lua = true;
        a.assinado = assinado;
        a.noC = noC;
        g_nLua++;
    }
    raiz.close();
}

}  // namespace

void recarregar() {
    icones_apps::esquecer();
    g_nLua = 0;
    if (drives::cMontado()) lerDisco(drives::c(), true);
    if (hal::sdMontado()) lerDisco(SD, false);  // sem o cartão, os apps dele não aparecem
    g_n = N_NATIVOS + g_nLua;
    Serial.printf("[apps] %d nativo(s) + %d instalado(s)\n", N_NATIVOS, g_nLua);
    ordenar();
}

void ordenar() {
    const int l = idioma::indice();
    for (int i = 0; i < g_n; i++) g_ordem[i] = i;
    // Inserção: a lista é pequena.
    for (int i = 1; i < g_n; i++) {
        int v = g_ordem[i], j = i - 1;
        while (j >= 0 && comparar(bruto(g_ordem[j]).nome[l], bruto(v).nome[l]) > 0) {
            g_ordem[j + 1] = g_ordem[j];
            j--;
        }
        g_ordem[j + 1] = v;
    }
    g_ordenado = true;
}

int quantidade() { return g_n; }

const App& app(int i) {
    if (!g_ordenado) ordenar();
    return bruto(g_ordem[i]);
}

const char* nome(int i) { return app(i).nome[idioma::indice()]; }

int casa(int i, const char* texto) {
    int melhor = 0;
    bool comeco = true;
    for (const unsigned char* p = (const unsigned char*)nome(i); *p;) {
        const unsigned char *a = p, *b = (const unsigned char*)texto;
        char cb;
        while ((cb = proximo(b)) && proximo(a) == cb) {}
        if (!cb) {
            if (comeco) return 2;
            melhor = 1;
        }
        comeco = proximo(p) == ' ';
    }
    return melhor;
}

bool nativo(const char* id) {
    for (const App& a : NATIVOS)
        if (!strcmp(a.id, id)) return true;
    return false;
}

int procurar(const char* id) {
    for (int i = 0; i < g_n; i++)
        if (!strcmp(app(i).id, id)) return i;
    return -1;
}

namespace {
const App* lua(const char* id) {
    for (int i = 0; i < g_nLua; i++)
        if (!strcmp(g_lua[i].id, id)) return &g_lua[i];
    return nullptr;
}
}  // namespace

bool caminho(const char* id, const char* rel, char* out, size_t tam) {
    if (!idValido(id) || (rel && strstr(rel, ".."))) return false;
    if (rel && *rel) snprintf(out, tam, "/apps/%s/%s", id, rel);
    else snprintf(out, tam, "/apps/%s", id);
    return true;
}

fs::FS& disco(const char* id) {
    const App* a = lua(id);
    return a && a->noC ? drives::c() : (fs::FS&)SD;
}

bool existe(const char* id, const char* rel) {
    char c[128];
    return caminho(id, rel, c, sizeof(c)) && drives::existeEm(disco(id), c);
}

File abrir(const char* id, const char* rel) {
    char c[128];
    if (!existe(id, rel) || !caminho(id, rel, c, sizeof(c))) return File();
    return disco(id).open(c, FILE_READ);
}

bool mover(const char* id, bool paraC) {
    const App* a = lua(id);
    char c[96];
    if (!a || a->noC == paraC || !caminho(id, "", c, sizeof(c))) return false;
    if (!drives::cMontado() || !hal::sdMontado()) return false;
    fs::FS& de = a->noC ? drives::c() : (fs::FS&)SD;
    fs::FS& para = paraC ? drives::c() : (fs::FS&)SD;
    para.mkdir("/apps");
    if (drives::existeEm(para, c)) drives::apagarPasta(para, c);  // sobra de uma tentativa
    const uint32_t t0 = millis();
    if (!drives::copiarPasta(de, c, para, c)) {
        drives::apagarPasta(para, c);
        Serial.printf("[apps] %s: nao copiou para o %s (espaco?)\n", id, paraC ? "C:" : "cartao");
        return false;
    }
    drives::apagarPasta(de, c);
    Serial.printf("[apps] %s movido para o %s em %lu ms\n", id, paraC ? "C:" : "cartao", millis() - t0);
    recarregar();
    return true;
}

}  // namespace apps

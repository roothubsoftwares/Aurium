#include "icones_apps.h"

#include <Arduino.h>
#include <string.h>
#include "../core/apps.h"
#include "../core/aup.h"
#include "../recursos/gerado/recursos.h"
#include "app_pastas.h"

namespace icones_apps {

namespace {
struct Par {
    const char* id;
    const uint8_t* grande;
    const uint8_t* pequeno;
    const uint8_t* lista;  // 20 px (menu do Launcher)
    const uint8_t* dock;   // área de trabalho (16 px)
    const uint8_t* dockFoco;  // 20 px
};
// A Lixeira usa o desenho cheio quando tem algo dentro (app_pastas::lixeiraCheia).
const Par PARES[] = {
    {"meu_m5", ic_meu_m5, ic_meu_m5_p, ic_meu_m5_20, dk_meu_m5, dk_meu_m5_f},
    {"terminal", ic_terminal, ic_terminal_p, ic_terminal_20, dk_terminal, dk_terminal_f},
    {"lixeira", ic_lixeira, ic_lixeira_p, ic_lixeira_20, dk_lixeira, dk_lixeira_f},
    {"arquivos", ic_arquivos, ic_arquivos_p, ic_arquivos_20, dk_arquivos, dk_arquivos_f},
    {"remote", ic_remote, ic_remote_p, ic_remote_20, dk_remote, dk_remote_f},
    {"configuracoes", ic_config, ic_config_p, ic_config_20, dk_config, dk_config_f},
    {"loja", ic_loja, ic_loja_p, ic_loja_20, dk_loja, dk_loja_f},
    {"editor", ic_editor, ic_editor_p, ic_editor_20, dk_editor, dk_editor_f},
    {"instalador", ic_instalador, ic_instalador_p, ic_instalador_20, dk_instalador, dk_instalador_f},
    {"tarefas", ic_tarefas, ic_tarefas_p, ic_tarefas_20, dk_tarefas, dk_tarefas_f},
    {"gravador", ic_gravador, ic_gravador_p, ic_gravador_20, dk_gravador, dk_gravador_f},
};
const Par* achar(const char* id) {
    for (const Par& p : PARES)
        if (!strcmp(p.id, id)) return &p;
    return nullptr;
}

// Um ícone lido de /apps. dados = nullptr: o app não tem (também fica guardado, para a barra
// não procurar no disco a cada vez que é desenhada).
struct Lido {
    char id[24] = "";
    uint8_t* dados = nullptr;
};
Lido g_36[1], g_20[1], g_10[4];
uint8_t g_vez = 0;

template <int N>
const uint8_t* instalado(Lido (&guardados)[N], int lado, const char* id) {
    for (Lido& l : guardados)
        if (!strcmp(l.id, id)) return l.dados;
    const int i = apps::procurar(id);
    if (i < 0 || !apps::app(i).lua) return nullptr;
    Lido& l = guardados[g_vez++ % N];
    free(l.dados);
    l.dados = nullptr;
    strlcpy(l.id, id, sizeof(l.id));
    char rel[16];
    snprintf(rel, sizeof(rel), "icones/%d.bin", lado);
    if (!apps::existe(id, rel)) return nullptr;
    File f = apps::abrir(id, rel);
    const size_t tam = 4 + (size_t)lado * lado * 3;
    uint8_t* d = f && f.size() == tam ? (uint8_t*)malloc(tam) : nullptr;
    const bool ok = d && f.read(d, tam) == tam && d[0] == lado && d[1] == lado &&
                    (!apps::app(i).assinado || aup::conteudoConfere(apps::disco(id), id, rel, d, tam));
    if (f) f.close();
    if (!ok) { free(d); return nullptr; }
    return l.dados = d;
}

template <int N>
void soltar(Lido (&guardados)[N]) {
    for (Lido& l : guardados) { free(l.dados); l = Lido{}; }
}
}  // namespace

void esquecer() {
    soltar(g_36);
    soltar(g_20);
    soltar(g_10);
}

const uint8_t* grande(const char* id) {
    if (!strcmp(id, "lixeira") && app_pastas::lixeiraCheia()) return ic_lixeira_cheia;
    const Par* p = achar(id);
    return p ? p->grande : instalado(g_36, 36, id);
}

const uint8_t* lista(const char* id) {
    if (!strcmp(id, "lixeira") && app_pastas::lixeiraCheia()) return ic_lixeira_cheia_20;
    const Par* p = achar(id);
    return p ? p->lista : instalado(g_20, 20, id);
}

const uint8_t* dock(const char* id, bool foco) {
    if (!strcmp(id, "lixeira") && app_pastas::lixeiraCheia()) return foco ? dk_lixeira_cheia_f : dk_lixeira_cheia;
    const Par* p = achar(id);
    return p ? (foco ? p->dockFoco : p->dock) : nullptr;
}

const uint8_t* pequeno(const char* id) {
    if (!strcmp(id, "lixeira") && app_pastas::lixeiraCheia()) return ic_lixeira_cheia_p;
    const Par* p = achar(id);
    return p ? p->pequeno : instalado(g_10, 10, id);
}

}  // namespace icones_apps

#include "icones_apps.h"

#include <string.h>
#include "../recursos/gerado/recursos.h"
#include "app_pastas.h"

namespace icones_apps {

namespace {
struct Par {
    const char* id;
    const uint8_t* grande;
    const uint8_t* pequeno;
    const uint8_t* lista;  // 20 px (menu do Launcher)
};
// A Lixeira usa o desenho cheio quando tem algo dentro (app_pastas::lixeiraCheia).
const Par PARES[] = {
    {"meu_m5", ic_meu_m5, ic_meu_m5_p, ic_meu_m5_20},
    {"terminal", ic_terminal, ic_terminal_p, ic_terminal_20},
    {"lixeira", ic_lixeira, ic_lixeira_p, ic_lixeira_20},
    {"arquivos", ic_arquivos, ic_arquivos_p, ic_arquivos_20},
    {"remote", ic_remote, ic_remote_p, ic_remote_20},
    {"configuracoes", ic_config, ic_config_p, ic_config_20},
    {"loja", ic_loja, ic_loja_p, ic_loja_20},
    {"editor", ic_editor, ic_editor_p, ic_editor_20},
};
const Par* achar(const char* id) {
    for (const Par& p : PARES)
        if (!strcmp(p.id, id)) return &p;
    return nullptr;
}
}  // namespace

const uint8_t* grande(const char* id) {
    if (!strcmp(id, "lixeira") && app_pastas::lixeiraCheia()) return ic_lixeira_cheia;
    const Par* p = achar(id);
    return p ? p->grande : nullptr;
}

const uint8_t* lista(const char* id) {
    if (!strcmp(id, "lixeira") && app_pastas::lixeiraCheia()) return ic_lixeira_cheia_20;
    const Par* p = achar(id);
    return p ? p->lista : nullptr;
}

const uint8_t* pequeno(const char* id) {
    if (!strcmp(id, "lixeira") && app_pastas::lixeiraCheia()) return ic_lixeira_cheia_p;
    const Par* p = achar(id);
    return p ? p->pequeno : nullptr;
}

}  // namespace icones_apps

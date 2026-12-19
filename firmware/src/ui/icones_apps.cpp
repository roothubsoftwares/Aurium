#include "icones_apps.h"

#include <string.h>
#include "../recursos/gerado/recursos.h"

namespace icones_apps {

namespace {
struct Par {
    const char* id;
    const uint8_t* grande;
    const uint8_t* pequeno;
};
// A Lixeira usa o desenho vazio até existir a lixeira de verdade (ic_lixeira_cheia).
const Par PARES[] = {
    {"meu_m5", ic_meu_m5, ic_meu_m5_p},
    {"terminal", ic_terminal, ic_terminal_p},
    {"lixeira", ic_lixeira, ic_lixeira_p},
    {"arquivos", ic_arquivos, ic_arquivos_p},
    {"remote", ic_remote, ic_remote_p},
};
const Par* achar(const char* id) {
    for (const Par& p : PARES)
        if (!strcmp(p.id, id)) return &p;
    return nullptr;
}
}  // namespace

const uint8_t* grande(const char* id) {
    const Par* p = achar(id);
    return p ? p->grande : nullptr;
}

const uint8_t* pequeno(const char* id) {
    const Par* p = achar(id);
    return p ? p->pequeno : nullptr;
}

}  // namespace icones_apps

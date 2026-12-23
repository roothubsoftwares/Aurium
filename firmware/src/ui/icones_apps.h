#pragma once
// Ícones de img/Icon/ (2026-12-19) por app: o grande (25 a 27 px) da área de trabalho e o
// pequeno (9 a 13 px) da barra superior. nullptr = o app não tem; quem desenha usa o
// ícone provisório (icone.h).
//
// Os apps instalados trazem os seus em /apps/<id>/icones/ (36, 20 e 10 px, feitos pela
// ferramenta da loja). Eles são lidos do disco e só os últimos usados ficam na memória
// (~6 KB): usar o ponteiro logo, sem guardar. Chamar só da tarefa da tela.

#include <stdint.h>

namespace icones_apps {

const uint8_t* grande(const char* id);
const uint8_t* pequeno(const char* id);
const uint8_t* lista(const char* id);  // 20 px, para a lista de apps do menu do Launcher

const uint8_t* dock(const char* id, bool foco);  // o do dock (16 px) e o em foco (20 px); só dos apps nativos

// Os apps mudaram (instalou, removeu, trocou de disco): relê os ícones.
void esquecer();

}  // namespace icones_apps

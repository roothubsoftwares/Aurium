#pragma once
// Transmissor de infravermelho (LED no GPIO 44, no clássico e no Adv). Só envia: o Cardputer
// não tem receptor. Quem usa é a API ir dos apps (app/lua_app.cpp), com a permissão "ir".

#include <stddef.h>
#include <stdint.h>

namespace ir {

constexpr size_t MAX_DURACOES = 2048;

// Envia as durações em microssegundos, alternando aceso e apagado e começando pelo aceso, com
// a portadora em hz. Espera o fim do envio (uns 70 ms numa TV, até ~0,5 s num ar-condicionado).
bool enviar(uint32_t hz, const uint16_t* us, size_t n);

}  // namespace ir

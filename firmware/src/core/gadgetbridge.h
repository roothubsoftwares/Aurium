#pragma once
// O que o Gadgetbridge (Android) manda para um Bangle.js: linhas de JavaScript, como
//   setTime(1734950000);E.setTimeZone(-3.0);...
//   GB({"t":"notify","id":123,"src":"WhatsApp","title":"Ana","body":"Oi"})
// Aqui só se LEEM os campos: nada do que chega é executado.

#include <stddef.h>
#include <stdint.h>

namespace gadgetbridge {

// O objeto da linha GB({...}), ou nullptr.
const char* objeto(const char* linha);
// Os segundos do setTime(...), ou 0.
uint32_t hora(const char* linha);

// Um campo de primeiro nível do objeto, em UTF-8 e só com letras que a fonte do aparelho tem
// (os emojis saem). Falso se não existe.
bool texto(const char* obj, const char* chave, char* out, size_t tam);
bool numero(const char* obj, const char* chave, uint32_t& out);
bool verdadeiro(const char* obj, const char* chave);  // o campo existe e é true

}  // namespace gadgetbridge

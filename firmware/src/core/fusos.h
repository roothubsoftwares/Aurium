#pragma once
// Fusos horários do setup e de Data e hora (CLAUDE.md, seções 9.5 e 10).
// Cada item guarda o fuso de verdade (regra POSIX, com horário de verão onde existe) e a
// latitude/longitude da cidade, para pedir a temperatura sem mandar a localização da pessoa.

#include <stdint.h>

namespace fusos {

struct Fuso {
    const char* zona;      // ex.: "America/Sao_Paulo"
    const char* posix;     // ex.: "<-03>3"
    int16_t minutosUtc;    // deslocamento padrão, para mostrar e ordenar
    const char* cidade[3]; // pt, en, es
    const char* pais[3];   // pt, en, es (o que aparece na lista do setup)
    float lat, lon;
};

int quantidade();
const Fuso& fuso(int i);  // em ordem do menor deslocamento para o maior

// Índice pela zona ("America/Sao_Paulo"), ou -1.
int procurar(const char* zona);

// O primeiro com esse deslocamento padrão (em minutos), ou -1.
int procurarDeslocamento(int minutos);

// "UTC - Brasil −03:00" no idioma atual.
void rotulo(int i, char* out, unsigned tam);

// Aplica o fuso ao relógio do sistema (TZ).
void aplicar(int i);

}  // namespace fusos

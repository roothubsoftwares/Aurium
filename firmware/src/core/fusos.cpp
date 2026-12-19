#include "fusos.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "idioma.h"

namespace fusos {

namespace {

// Do menor deslocamento para o maior.
const Fuso TABELA[] = {
    {"Pacific/Honolulu", "HST10", -600, {"Honolulu", "Honolulu", "Honolulu"}, {"EUA", "USA", "EE. UU."}, 21.31f, -157.86f},
    {"America/Anchorage", "AKST9AKDT,M3.2.0,M11.1.0", -540, {"Anchorage", "Anchorage", "Anchorage"}, {"EUA", "USA", "EE. UU."}, 61.22f, -149.90f},
    {"America/Los_Angeles", "PST8PDT,M3.2.0,M11.1.0", -480, {"Los Angeles", "Los Angeles", "Los Ángeles"}, {"EUA", "USA", "EE. UU."}, 34.05f, -118.24f},
    {"America/Denver", "MST7MDT,M3.2.0,M11.1.0", -420, {"Denver", "Denver", "Denver"}, {"EUA", "USA", "EE. UU."}, 39.74f, -104.99f},
    {"America/Chicago", "CST6CDT,M3.2.0,M11.1.0", -360, {"Chicago", "Chicago", "Chicago"}, {"EUA", "USA", "EE. UU."}, 41.88f, -87.63f},
    {"America/Mexico_City", "CST6", -360, {"Cidade do México", "Mexico City", "Ciudad de México"}, {"México", "Mexico", "México"}, 19.43f, -99.13f},
    {"America/Bogota", "<-05>5", -300, {"Bogotá", "Bogotá", "Bogotá"}, {"Colômbia", "Colombia", "Colombia"}, 4.71f, -74.07f},
    {"America/New_York", "EST5EDT,M3.2.0,M11.1.0", -300, {"Nova York", "New York", "Nueva York"}, {"EUA", "USA", "EE. UU."}, 40.71f, -74.01f},
    {"America/Rio_Branco", "<-05>5", -300, {"Rio Branco", "Rio Branco", "Río Branco"}, {"Brasil", "Brazil", "Brasil"}, -9.97f, -67.81f},
    {"America/Caracas", "<-04>4", -240, {"Caracas", "Caracas", "Caracas"}, {"Venezuela", "Venezuela", "Venezuela"}, 10.48f, -66.90f},
    {"America/Manaus", "<-04>4", -240, {"Manaus", "Manaus", "Manaos"}, {"Brasil", "Brazil", "Brasil"}, -3.12f, -60.02f},
    {"America/Santiago", "<-04>4<-03>,M9.1.6/24,M4.1.6/24", -240, {"Santiago", "Santiago", "Santiago"}, {"Chile", "Chile", "Chile"}, -33.45f, -70.67f},
    {"America/Argentina/Buenos_Aires", "<-03>3", -180, {"Buenos Aires", "Buenos Aires", "Buenos Aires"}, {"Argentina", "Argentina", "Argentina"}, -34.60f, -58.38f},
    {"America/Sao_Paulo", "<-03>3", -180, {"Brasília", "Brasília", "Brasilia"}, {"Brasil", "Brazil", "Brasil"}, -15.79f, -47.88f},
    {"America/Noronha", "<-02>2", -120, {"Fernando de Noronha", "Fernando de Noronha", "Fernando de Noronha"}, {"Brasil", "Brazil", "Brasil"}, -3.85f, -32.42f},
    {"Atlantic/Azores", "<-01>1<+00>,M3.5.0/0,M10.5.0/1", -60, {"Açores", "Azores", "Azores"}, {"Portugal", "Portugal", "Portugal"}, 37.74f, -25.67f},
    {"Europe/Lisbon", "WET0WEST,M3.5.0/1,M10.5.0", 0, {"Lisboa", "Lisbon", "Lisboa"}, {"Portugal", "Portugal", "Portugal"}, 38.72f, -9.14f},
    {"Europe/London", "GMT0BST,M3.5.0/1,M10.5.0", 0, {"Londres", "London", "Londres"}, {"Reino Unido", "United Kingdom", "Reino Unido"}, 51.51f, -0.13f},
    {"Africa/Lagos", "WAT-1", 60, {"Lagos", "Lagos", "Lagos"}, {"Nigéria", "Nigeria", "Nigeria"}, 6.52f, 3.38f},
    {"Europe/Madrid", "CET-1CEST,M3.5.0,M10.5.0/3", 60, {"Madri", "Madrid", "Madrid"}, {"Espanha", "Spain", "España"}, 40.42f, -3.70f},
    {"Europe/Paris", "CET-1CEST,M3.5.0,M10.5.0/3", 60, {"Paris", "Paris", "París"}, {"França", "France", "Francia"}, 48.86f, 2.35f},
    {"Europe/Athens", "EET-2EEST,M3.5.0/3,M10.5.0/4", 120, {"Atenas", "Athens", "Atenas"}, {"Grécia", "Greece", "Grecia"}, 37.98f, 23.73f},
    {"Africa/Johannesburg", "SAST-2", 120, {"Joanesburgo", "Johannesburg", "Johannesburgo"}, {"África do Sul", "South Africa", "Sudáfrica"}, -26.20f, 28.05f},
    {"Europe/Moscow", "MSK-3", 180, {"Moscou", "Moscow", "Moscú"}, {"Rússia", "Russia", "Rusia"}, 55.76f, 37.62f},
    {"Asia/Dubai", "<+04>-4", 240, {"Dubai", "Dubai", "Dubái"}, {"Emirados Árabes", "UAE", "Emiratos Árabes"}, 25.20f, 55.27f},
    {"Asia/Kolkata", "IST-5:30", 330, {"Nova Délhi", "New Delhi", "Nueva Delhi"}, {"Índia", "India", "India"}, 28.61f, 77.21f},
    {"Asia/Bangkok", "<+07>-7", 420, {"Bangcoc", "Bangkok", "Bangkok"}, {"Tailândia", "Thailand", "Tailandia"}, 13.76f, 100.50f},
    {"Asia/Shanghai", "CST-8", 480, {"Pequim", "Beijing", "Pekín"}, {"China", "China", "China"}, 39.90f, 116.41f},
    {"Asia/Tokyo", "JST-9", 540, {"Tóquio", "Tokyo", "Tokio"}, {"Japão", "Japan", "Japón"}, 35.68f, 139.69f},
    {"Australia/Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3", 600, {"Sydney", "Sydney", "Sídney"}, {"Austrália", "Australia", "Australia"}, -33.87f, 151.21f},
    {"Pacific/Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3", 720, {"Auckland", "Auckland", "Auckland"}, {"Nova Zelândia", "New Zealand", "Nueva Zelanda"}, -36.85f, 174.76f},
};
constexpr int N = sizeof(TABELA) / sizeof(TABELA[0]);

}  // namespace

int quantidade() { return N; }
const Fuso& fuso(int i) { return TABELA[i]; }

int procurarDeslocamento(int minutos) {
    for (int i = 0; i < N; i++)
        if (TABELA[i].minutosUtc == minutos) return i;
    return -1;
}

int procurar(const char* zona) {
    for (int i = 0; i < N; i++)
        if (!strcmp(TABELA[i].zona, zona)) return i;
    return -1;
}

void rotulo(int i, char* out, unsigned tam) {
    const Fuso& f = TABELA[i];
    int m = f.minutosUtc < 0 ? -f.minutosUtc : f.minutosUtc;
    // "−" (U+2212) como no CLAUDE.md; a fonte do firmware tem esse caractere.
    // "UTC - Brasil −03:00" (setup, 2026-12-19): o país e o deslocamento. País e deslocamento
    // juntos não se repetem na tabela.
    snprintf(out, tam, "UTC - %s %s%02d:%02d", f.pais[idioma::indice()], f.minutosUtc < 0 ? "−" : "+",
             m / 60, m % 60);
}

void aplicar(int i) {
    if (i < 0 || i >= N) return;
    setenv("TZ", TABELA[i].posix, 1);
    tzset();
}

}  // namespace fusos

#include "relogio.h"

#include <Arduino.h>
#include <sys/time.h>
#include <time.h>

namespace relogio {

namespace {
// Hora sem data: o relógio do sistema vai para 2000-01-01 + a hora digitada (em UTC, sem
// fuso). Fica abaixo do limite de acertado(), então a data não aparece.
constexpr time_t BASE_SEM_DATA = 946684800;
}  // namespace

bool acertado() {
    time_t agora = time(nullptr);
    return agora > 1767225600;  // depois de 2026-01-01: alguém acertou a hora
}

void horaMinuto(int& hora, int& minuto) {
    if (acertado()) {
        time_t agora = time(nullptr);
        struct tm t;
        localtime_r(&agora, &t);
        hora = t.tm_hour;
        minuto = t.tm_min;
        return;
    }
    time_t agora = time(nullptr);
    if (agora >= BASE_SEM_DATA) {  // só a hora foi acertada (acertarHora)
        struct tm t;
        gmtime_r(&agora, &t);
        hora = t.tm_hour;
        minuto = t.tm_min;
        return;
    }
    uint32_t min = millis() / 60000;
    hora = (min / 60) % 24;
    minuto = min % 60;
}

bool data(int& diaSemana, int& dia, int& mes, int& ano) {
    if (!acertado()) return false;
    time_t agora = time(nullptr);
    struct tm t;
    localtime_r(&agora, &t);
    diaSemana = t.tm_wday;
    dia = t.tm_mday;
    mes = t.tm_mon + 1;
    ano = t.tm_year + 1900;
    return true;
}

bool data(int& diaSemana, int& dia, int& mes) {
    if (!acertado()) return false;
    time_t agora = time(nullptr);
    struct tm t;
    localtime_r(&agora, &t);
    diaSemana = t.tm_wday;
    dia = t.tm_mday;
    mes = t.tm_mon + 1;
    return true;
}

bool acertar(int ano, int mes, int dia, int hora, int minuto) {
    if (ano < 2026 || mes < 1 || mes > 12 || dia < 1 || dia > 31 || hora < 0 || hora > 23 || minuto < 0 ||
        minuto > 59)
        return false;
    struct tm t = {};
    t.tm_year = ano - 1900;
    t.tm_mon = mes - 1;
    t.tm_mday = dia;
    t.tm_hour = hora;
    t.tm_min = minuto;
    t.tm_isdst = -1;
    time_t seg = mktime(&t);
    if (seg < 0) return false;
    // Confere se a data existe (mktime normaliza 31/02 para março).
    struct tm volta;
    localtime_r(&seg, &volta);
    if (volta.tm_mday != dia || volta.tm_mon != mes - 1) return false;
    struct timeval tv = {seg, 0};
    settimeofday(&tv, nullptr);
    return true;
}

bool acertarHora(int hora, int minuto) {
    if (hora < 0 || hora > 23 || minuto < 0 || minuto > 59) return false;
    struct timeval tv = {BASE_SEM_DATA + hora * 3600 + minuto * 60, 0};
    settimeofday(&tv, nullptr);
    return true;
}

}  // namespace relogio

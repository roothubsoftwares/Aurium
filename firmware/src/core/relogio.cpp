#include "relogio.h"

#include <Arduino.h>
#include <sys/time.h>
#include <time.h>

namespace relogio {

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
    uint32_t min = millis() / 60000;
    hora = (min / 60) % 24;
    minuto = min % 60;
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

}  // namespace relogio

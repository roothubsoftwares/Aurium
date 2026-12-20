#pragma once
// Hora do sistema (CLAUDE.md, seção 9.5). Sem hora acertada (NTP, celular ou à mão), o
// relógio começa em 00:00 no boot e conta minuto a minuto; a data não aparece.

namespace relogio {

bool acertado();
void horaMinuto(int& hora, int& minuto);

// Data de hoje. Devolve false se a hora não estiver acertada (aí a data não aparece).
// diaSemana: 0 = domingo; mes: 1 a 12.
bool data(int& diaSemana, int& dia, int& mes);
bool data(int& diaSemana, int& dia, int& mes, int& ano);

// Acerta à mão (9.5) ou pela internet/celular. Hora local, sem fuso por enquanto.
bool acertar(int ano, int mes, int dia, int hora, int minuto);

// Acerta só a hora e o minuto (setup sem Wi-Fi, 2026-12-19): a data continua desconhecida,
// então acertado() segue false. Fica no relógio do sistema, que continua contando no Dormir
// e se perde ao desligar pela chave.
bool acertarHora(int hora, int minuto);

}  // namespace relogio

#pragma once
// Temperatura e tempo da tela de bloqueio pós-login (CLAUDE.md, seção 5): só pela internet,
// pelo Open-Meteo, com a latitude e a longitude da cidade do fuso (não manda a localização
// da pessoa). Pede de novo a cada 30 min, e só enquanto a tela de bloqueio está aberta.

#include <stdint.h>

namespace clima {

enum class Tipo : uint8_t { Limpo, PoucasNuvens, Nublado, Neblina, Chuva, Neve, Tempestade };

struct Leitura {
    bool valida = false;  // false: sem Wi-Fi ou sem resposta ainda ("--°C")
    int temperatura = 0;  // °C, arredondada
    Tipo tipo = Tipo::Limpo;
    bool dia = true;
    uint32_t versao = 0;  // muda a cada leitura nova (para redesenhar)
};

// Chamado no laço da tela de bloqueio: pede uma leitura se a última tem mais de 30 min
// (numa tarefa à parte, que some no fim; o TLS custa ~45 KB).
void verificar();
Leitura atual();

}  // namespace clima

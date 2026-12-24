#pragma once
// O histórico do último minuto para o Gerenciador de tarefas (CLAUDE.md, seção 8): a CPU, a RAM e o
// tráfego do Wi-Fi, uma amostra por segundo, sempre (menos de 1 KB).
//
// CPU: o ESP-IDF do Arduino vem sem as estatísticas por tarefa. A cada ms, cada núcleo anota se
// estava ocioso; o que começa e acaba dentro do mesmo ms não aparece. Não há como dizer de qual app é.
// Wi-Fi: os bytes que passam pela interface de rede, nos dois sentidos.

#include <stdint.h>

namespace desempenho {

constexpr int AMOSTRAS = 60;
enum class Medida : uint8_t { Cpu, Memoria, Wifi };

void iniciar();
void atualizar();       // a cada volta do sistema::tick()

uint32_t contador();    // sobe a cada amostra: a tela sabe quando redesenhar
int quantas();          // 0 a AMOSTRAS
// CPU e Memória em %; Wi-Fi em décimos de KB/s. i = 0 é a mais antiga.
int amostra(Medida m, int i);
int agora(Medida m);

}  // namespace desempenho

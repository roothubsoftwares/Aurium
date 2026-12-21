#pragma once
// Registro da bateria (Configurações → Bateria, 2026-12-21): a carga ao longo do tempo, as
// cargas, o tempo na bateria e o consumo estimado de cada parte e de cada app.
//
// Vale para o aparelho todo e fica no C: (/config/bateria.json e /config/bateria.bin), então
// continua de onde parou depois de desligar. O consumo é zerado quando a carga chega a 100%.
//
// O Cardputer clássico não tem um sinal de "carregando" (o carregador da placa não fala com
// o ESP32-S3; o M5Unified só lê a tensão). O sistema conclui que está carregando pelo cabo
// USB ligado a um computador ou pela tensão subindo, e que saiu da carga pela tensão caindo.
//
// O consumo é uma estimativa: o aparelho não mede a corrente de cada parte. Cada parte tem
// um gasto típico (tela pelo brilho, Wi-Fi ligado ou conectado, processador), somado pelo
// tempo em que ficou ligada; o app em primeiro plano leva o gasto da tela e do processador.

#include <stdint.h>
#include <stddef.h>

namespace bateria {

void iniciar();
void atualizar();  // do sistema::tick, a cada volta (faz o trabalho a cada 1 s)
void salvar();     // grava o que está na RAM (antes de desligar)

// O app que está na tela (barra::definirAppNaTela). nullptr = o sistema.
void definirApp(const char* id);

bool carregando();
int porcento();  // -1 sem leitura

// Tempo na bateria (sem carregar) desde a última vez que saiu da carga acima de 90%.
uint32_t segundosNaBateria();

// Uma amostra a cada 2 min do tempo ligado (até 24 h ligadas).
struct Amostra {
    uint32_t ligado;  // segundos ligados, contados desde o começo do registro
    uint32_t epoca;   // hora do relógio (time()), ou 0 se a hora não estava acertada
    uint8_t pct;
    uint8_t flags;    // AM_CARREGANDO
};
constexpr uint8_t AM_CARREGANDO = 1;
constexpr int MAX_AMOSTRAS = 720;

// Copia as amostras, da mais antiga para a mais nova (a última é o momento de agora).
// Devolve quantas; 'buf' precisa de MAX_AMOSTRAS + 1 lugares (cabe na pilha? não: malloc).
int amostras(Amostra* buf, int max);

// Consumo desde a última carga completa, em joules estimados.
enum Parte : uint8_t { Tela, WiFi, Bluetooth, Processador, N_PARTES };
float consumoParte(Parte p);
float consumoTotal();
int appsComConsumo();
const char* appId(int i);
float consumoApp(int i);

}  // namespace bateria

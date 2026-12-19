#pragma once
// Wi-Fi (CLAUDE.md, seção 9.2): busca, conexão, redes salvas e hora pela internet.
// Redes salvas (nome + senha) ficam na NVS, nunca no SD.

#include <stdint.h>

namespace wifi {

struct Rede {
    char ssid[33];
    int8_t rssi;
    bool aberta;
};

constexpr int MAX_REDES = 12;

// --- Busca -------------------------------------------------------------------------------
void iniciarBusca();           // liga o rádio e começa a busca (não bloqueia)
bool buscando();
int quantidadeRedes();         // da mais forte para a mais fraca, sem nomes repetidos
const Rede& rede(int i);

// --- Conexão -----------------------------------------------------------------------------
enum class Estado { Desligado, Conectando, Conectado, Falhou };

void conectar(const char* ssid, const char* senha);  // não bloqueia
Estado estado();
void desligar();               // desliga o rádio e devolve a RAM

// Grava (ou atualiza) a rede na NVS.
void salvarRede(const char* ssid, const char* senha);
int redesSalvas();
bool redeSalva(int i, char* ssid33);       // nome da i-ésima (em ordem de prioridade)
void esquecerRede(int i);
void moverRede(int i, int delta);          // -1 sobe, +1 desce na prioridade
const char* conectadaEm();                 // nome da rede conectada, ou nullptr
void pedirHora();                          // pede a hora pela internet de novo (9.5)

// Chamar no boot: se houver redes salvas, liga o Wi-Fi e conecta na que estiver ao alcance.
void conectarSalvas();

// Fuso da rede pelo IP (ip-api.com), para sugerir no setup. Bloqueia até ~3 s.
// minutosUtc é o deslocamento de agora (com o horário de verão, se houver).
bool fusoPorIp(char* zona, unsigned tam, int& minutosUtc);

// Máquina de estados (conexão automática e NTP). Chamada pelo sistema::tick().
void atualizar();

}  // namespace wifi

#pragma once
// Teclado e mouse USB (2026-12-23): a pecinha de um conjunto sem fio, ou um teclado ou mouse com
// fio (um de cada vez), ligada por um adaptador na única porta do Cardputer.
//
// A porta é a mesma do cabo do computador. Sem computador nela, o sistema confere a cada 1,5 s se
// alguém puxou uma das duas linhas do USB (é assim que um teclado se anuncia); se puxou, a porta vira
// a do lado que manda (usb_modo::Modo::Receptor) até a pecinha sair, e então volta a ser a serial.
//
// Segurança (6.1): o teclado USB faz o mesmo que o do aparelho e nada além disso.

#include <stdint.h>

namespace receptor {

enum class Estado : uint8_t { Desligado, Procurando, Ligando, Pronto, Reiniciar };
Estado estado();
bool temTeclado();
bool temMouse();

void antes();   // no tick(), antes de o teclado ser lido: os modificadores
void depois();  // e depois: as outras teclas e o mouse
void soltar();  // devolve a porta agora (espera até ela voltar)

// O idioma do teclado: 0 = o do sistema, 1 português (ABNT2), 2 inglês, 3 espanhol.
int idiomaDoTeclado();

// Teste: um relatório como o do receptor (1 teclado, 2 mouse).
void simular(uint8_t protocolo, const uint8_t* d, int n);

}  // namespace receptor

#pragma once
// O cabo USB em três papéis (CLAUDE.md, seções 3 e 6.1; 2026-12-23). Normal: a serial de sempre
// (USB-Serial-JTAG). Entradas: teclado e mouse comuns, que qualquer computador reconhece sem
// instalar nada. Pendrive: o cartão SD aparece no computador como um disco.
//
// O ESP32-S3 tem um só conector USB por dentro, dividido entre a serial e o TinyUSB: fora do modo
// Normal a porta COM some do computador (sem shell, sem gravar o firmware, sem Aurium Remote pelo
// cabo). desligar() devolve a serial, sem reiniciar o aparelho.
//
// Segurança (6.1): só uma ação da pessoa no aparelho liga um destes modos, e um de cada vez: o
// teclado nunca aparece junto com o disco. Nada chega do computador além das luzes do teclado.

#include <stdint.h>

namespace usb_modo {

// Receptor: o contrário, um teclado ou mouse ligado no aparelho (core/receptor).
enum class Modo : uint8_t { Normal, Entradas, Pendrive, Receptor };

// Chamar antes do Serial.begin: devolve a serial se o aparelho travou num dos outros modos (a
// escolha fica num registrador que o reinício não apaga).
void aoIniciar();

Modo modo();
bool ligar(Modo m);  // falso se já há outro modo, uma sessão pelo cabo, ou sem o cartão
void desligar();
void religarSerial();  // o computador vê o cabo sair e voltar

// Só para core/receptor: a porta passa a ser dele (e volta), e tirar a serial dela por um instante.
bool receptor(bool sim);
void semPad();
void comPad();

// Há um computador na ponta do cabo? (um carregador não conta)
bool cabo();
bool conectado();    // o computador reconheceu o teclado ou o disco

// --- Entradas ------------------------------------------------------------------------------
// O computador recebe a posição da tecla, não o caractere: o que aparece depende do idioma de
// teclado escolhido nele. Aqui se diz qual é.
enum class Layout : uint8_t { Portugues, Ingles, Espanhol };
Layout layout();
void definirLayout(Layout l);

void texto(char c);                                   // um caractere ASCII
void tecla(uint8_t vk, bool ctrl, bool alt);          // as teclas VK_* que o Remote já usa
void mouse(int dx, int dy);
void botao(uint8_t b, uint8_t acao);                  // como remote_controle::mandarBotao
void rolar(int8_t n);

// --- Pendrive ------------------------------------------------------------------------------
bool ejetado();            // a pessoa usou Ejetar no computador
uint32_t paradoHa();       // ms desde a última leitura ou gravação

}  // namespace usb_modo

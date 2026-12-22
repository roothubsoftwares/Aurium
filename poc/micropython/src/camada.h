// O que o "sistema" oferece ao programa em Python: tela (só a área da janela), teclas e som.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define JANELA_Y 15
#define JANELA_L 240
#define JANELA_A 120
void cm_limpar(uint32_t cor);
uint32_t cm_fundo(void);
void cm_ret(int x, int y, int w, int h, int r, uint32_t cor, bool cheio);
void cm_circulo(int x, int y, int r, uint32_t cor, bool cheio);
void cm_linha(int x0, int y0, int x1, int y1, uint32_t cor);
void cm_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t cor, bool cheio);
int cm_texto(int fonte, float tam, int x, int y, uint32_t cor, uint32_t fundo, const char* t);
int cm_altura(int fonte, float tam);
void cm_cursor(int x, int y);
void cm_cor_texto(uint32_t cor, uint32_t fundo);
void cm_fonte(int fonte, float tam);
void cm_print(const char* t);
void cm_tom(int hz, int ms);
int cm_tecla(void);         // 0 = nenhuma
void cm_erro(const char* t);
void sistema_volta(void);   // barra, teclado e serial; chama motor_encerrar() quando apertam o X
void motor_encerrar(void);
#ifdef __cplusplus
}
#endif

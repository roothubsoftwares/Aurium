// O que o sistema oferece ao programa em Python: tela (só a área da janela), teclas e som.
// As funções de desenho rodam na tarefa do programa; as de baixo, dos dois lados (lua_app.cpp).
#pragma once
#include <stdbool.h>
#include <stddef.h>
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
void cm_saida(const char* s, size_t n);     // print() do programa, para a serial

// A tela troca de mão: o que o sistema mexeu (fonte, cores, cursor, recorte) volta ao que era.
void cm_dar_tela(void);     // ao programa
void cm_tomar_tela(void);   // ao sistema
extern volatile bool cm_ocupado;  // no meio de um desenho: a tarefa não pode ser parada aqui

// Em lua_app.cpp
int cm_tecla(void);         // 0 = nenhuma
void cm_erro(const char* t);                 // um erro que o próprio programa mostrou
void cm_excecao(const char* s, size_t n);    // o texto do erro que fechou o programa, aos pedaços
void cm_ceder(void);        // passa a vez ao sistema e espera ela voltar
void modm5_iniciar(void);
void motor_encerrar(void);
#ifdef __cplusplus
}
#endif

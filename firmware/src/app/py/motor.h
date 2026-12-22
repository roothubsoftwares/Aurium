#pragma once
#include <stddef.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum { FIM_NORMAL, FIM_ERRO, FIM_FECHADO, FIM_SEM_MEMORIA } fim_t;
// De onde vem o programa: ler() devolve um byte, ou -1 no fim. Fica no começo da estrutura de quem usa.
typedef struct fonte_t { int (*ler)(struct fonte_t*); void (*fechar)(struct fonte_t*); } fonte_t;
fim_t motor_rodar(fonte_t* fonte, size_t limite, size_t pilha);
void motor_limpar(void);           // depois de matar a tarefa de um programa preso: devolve a RAM
size_t motor_memoria(void);        // RAM que o programa tomou do sistema até agora
extern volatile unsigned motor_pico;       // pico em uso dentro dela
extern volatile unsigned motor_compilar_ms;
#ifdef __cplusplus
}
#endif

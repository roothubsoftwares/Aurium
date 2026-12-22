// Liga e desliga o MicroPython em volta de um programa.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "py/builtin.h"
#include "py/compile.h"
#include "py/gc.h"
#include "py/lexer.h"
#include "py/mperrno.h"
#include "py/mphal.h"
#include "py/reader.h"
#include "py/runtime.h"
#include "py/stackctrl.h"
#include "shared/runtime/gchelper.h"
#ifndef NO_QSTR   // a passagem que só procura nomes não conhece o ESP-IDF
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
#include "camada.h"
#include "motor.h"

#define PEDACO_INICIAL (24 * 1024)
#define PEDACOS 12
static void* g_pedacos[PEDACOS];
static int g_n;
static size_t g_total, g_limite;
#define RESERVA (32 * 1024)   // o que o programa nunca toma: o sistema precisa para o Wi-Fi e os avisos
volatile unsigned motor_pico, motor_compilar_ms;

size_t motor_memoria(void) { return g_total; }

// O MicroPython pede mais memória aqui quando a dele acaba (mesmo depois do coletor de lixo).
void* motor_alocar(size_t n) {
    if (g_n >= PEDACOS || g_total + n > g_limite) return NULL;
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < n + RESERVA) return NULL;
    void* p = heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (p) { g_pedacos[g_n++] = p; g_total += n; }
    return p;
}
size_t gc_get_max_new_split(void) {
    size_t sobra = g_limite - g_total, bloco = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    size_t livre = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (g_n >= PEDACOS || livre <= RESERVA) return 0;
    if (livre - RESERVA < sobra) sobra = livre - RESERVA;
    return sobra < bloco ? sobra : bloco;
}

void gc_collect(void) {
    gc_info_t i;
    gc_info(&i);
    if (i.used > motor_pico) motor_pico = i.used;
    gc_collect_start();
    gc_helper_collect_regs_and_stack();
    gc_collect_end();
}

static int64_t g_ultimo;
void motor_encerrar(void) { mp_sched_vm_abort(); }

// Chamado pela máquina virtual a cada 64 desvios: a cada 30 ms o programa passa a vez ao sistema.
void motor_gancho(void) {
    if (esp_timer_get_time() - g_ultimo < 30000) return;
    cm_ceder();
    g_ultimo = esp_timer_get_time();
}

// O programa é lido byte a byte (do SD, em pedaços): o arquivo não passa inteiro pela RAM.
static mp_uint_t ler(void* d) { int b = ((fonte_t*)d)->ler(d); return b < 0 ? MP_READER_EOF : (mp_uint_t)b; }
static void fechar(void* d) { ((fonte_t*)d)->fechar(d); }
static void escrever_erro(void* d, const char* s, size_t n) { (void)d; cm_excecao(s, n); }

void motor_limpar(void) {
    MP_STATE_VM(vm_abort) = false;
    while (g_n) heap_caps_free(g_pedacos[--g_n]);
}

fim_t motor_rodar(fonte_t* fonte, size_t limite, size_t pilha) {
    int topo;
    volatile fim_t fim = FIM_NORMAL;
    g_n = 0; g_total = 0; g_limite = limite; motor_pico = 0;
    void* p = motor_alocar(PEDACO_INICIAL);
    if (!p) return FIM_SEM_MEMORIA;
    mp_stack_set_top(&topo);
    mp_stack_set_limit(pilha);
    gc_init(p, (char*)p + PEDACO_INICIAL);
    mp_init();
    modm5_iniciar();
    nlr_buf_t nlr;
    nlr_set_abort(&nlr);
    if (nlr_push(&nlr) == 0) {
        const int64_t t = esp_timer_get_time();
        mp_reader_t leitor = {fonte, ler, fechar};
        mp_lexer_t* lex = mp_lexer_new(MP_QSTR_main, leitor);
        qstr nome = lex->source_name;
        mp_parse_tree_t arvore = mp_parse(lex, MP_PARSE_FILE_INPUT);
        mp_obj_t f = mp_compile(&arvore, nome, false);
        motor_compilar_ms = (esp_timer_get_time() - t) / 1000;
        mp_store_global(MP_QSTR___name__, MP_OBJ_NEW_QSTR(MP_QSTR___main__));
        mp_call_function_0(f);
        nlr_pop();
    } else if (nlr.ret_val == NULL) {
        fim = FIM_FECHADO;             // o X
    } else {
        mp_obj_t e = MP_OBJ_FROM_PTR(nlr.ret_val);
        fim = mp_obj_is_subclass_fast(MP_OBJ_FROM_PTR(mp_obj_get_type(e)), MP_OBJ_FROM_PTR(&mp_type_MemoryError)) ? FIM_SEM_MEMORIA : FIM_ERRO;
        const mp_print_t p = {NULL, escrever_erro};
        mp_obj_print_exception(&p, e);
    }
    nlr_set_abort(NULL);
    gc_info_t i;
    gc_info(&i);
    if (i.used > motor_pico) motor_pico = i.used;
    mp_deinit();
    motor_limpar();
    return fim;
}

// ---- o que o MicroPython pede da plataforma ----
mp_uint_t mp_hal_ticks_ms(void) { return esp_timer_get_time() / 1000; }
mp_uint_t mp_hal_ticks_us(void) { return esp_timer_get_time(); }
mp_uint_t mp_hal_ticks_cpu(void) { return esp_timer_get_time(); }
void mp_hal_delay_ms(mp_uint_t ms) {
    const int64_t fim = esp_timer_get_time() + (int64_t)ms * 1000;
    do {
        // Esperando, o programa passa a vez: a volta do sistema já dura uns 10 ms.
        if (fim - esp_timer_get_time() > 12000) { cm_ceder(); g_ultimo = esp_timer_get_time(); }
        else motor_gancho();
        mp_handle_pending(true);
        int64_t falta = (fim - esp_timer_get_time()) / 1000;
        if (falta <= 12) vTaskDelay(falta > 0 ? falta : 0);
    } while (esp_timer_get_time() < fim);
}
void mp_hal_delay_us(mp_uint_t us) {
    const int64_t fim = esp_timer_get_time() + us;
    while (esp_timer_get_time() < fim) {}
}
void mp_hal_stdout_tx_strn_cooked(const char* s, size_t n) { cm_saida(s, n); }
mp_uint_t mp_hal_stdout_tx_strn(const char* s, size_t n) { cm_saida(s, n); return n; }
mp_import_stat_t mp_import_stat(const char* p) { (void)p; return MP_IMPORT_STAT_NO_EXIST; }
mp_lexer_t* mp_lexer_new_from_file(qstr f) { (void)f; mp_raise_OSError(MP_ENOENT); }
void nlr_jump_fail(void* v) { (void)v; printf("nlr_jump_fail\n"); abort(); }
static mp_obj_t abrir(size_t n, const mp_obj_t* a, mp_map_t* kw) { (void)n; (void)a; (void)kw; mp_raise_OSError(MP_ENOENT); }
MP_DEFINE_CONST_FUN_OBJ_KW(mp_builtin_open_obj, 1, abrir);

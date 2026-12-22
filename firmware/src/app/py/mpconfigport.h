// Configuração do MicroPython do Aurium (apps feitos no UIFlow2).
#pragma once
#include <stdint.h>
#include <alloca.h>

typedef intptr_t mp_int_t;
typedef uintptr_t mp_uint_t;
typedef long mp_off_t;
#define MP_SSIZE_MAX (0x7fffffff)

#define MICROPY_CONFIG_ROM_LEVEL        (MICROPY_CONFIG_ROM_LEVEL_EXTRA_FEATURES)
#define MICROPY_MPHALPORT_H             "port/mphalport.h"
#define mp_hal_pin_obj_t

#define MICROPY_ENABLE_COMPILER         (1)
#define MICROPY_ENABLE_GC               (1)
#define MICROPY_NLR_SETJMP              (1)
#define MICROPY_GCREGS_SETJMP           (1)
#define MICROPY_FLOAT_IMPL              (MICROPY_FLOAT_IMPL_FLOAT)
#define MICROPY_LONGINT_IMPL            (MICROPY_LONGINT_IMPL_MPZ)
#define MICROPY_STACK_CHECK             (1)
#define MICROPY_ENABLE_VM_ABORT         (1)   // o X: encerra sem passar por except nem finally
#define MICROPY_GC_SPLIT_HEAP           (1)   // a memória do app cresce em pedaços, até o limite
#define MICROPY_GC_SPLIT_HEAP_AUTO      (1)
#define MICROPY_MODULE_WEAK_LINKS       (0)

// sem arquivos nem REPL
#define MICROPY_VFS                     (0)
#define MICROPY_PY_SYS_STDFILES         (0)
#define MICROPY_PY_SYS_PS1_PS2          (0)
#define MICROPY_PY_BUILTINS_HELP        (0)
#define MICROPY_PY_BUILTINS_INPUT       (0)
#define MICROPY_HELPER_REPL             (0)
#define MICROPY_REPL_AUTO_INDENT        (0)
#define MICROPY_ENABLE_EXTERNAL_IMPORT  (1)
#define MICROPY_READER_POSIX            (0)

// módulos de fora do núcleo: só os que os projetos simples usam
#define MICROPY_PY_TIME                 (1)
#define MICROPY_PY_TIME_GMTIME_LOCALTIME_MKTIME (0)
#define MICROPY_PY_TIME_TIME_TIME_NS    (0)
#define MICROPY_PY_RANDOM               (1)
#define MICROPY_PY_RANDOM_EXTRA_FUNCS   (1)
#define MICROPY_PY_RANDOM_SEED_INIT_FUNC (esp_random())
#define MICROPY_PY_JSON                 (1)
#define MICROPY_PY_ASYNCIO              (0)
#define MICROPY_PY_BINASCII             (0)
#define MICROPY_PY_DEFLATE              (0)
#define MICROPY_PY_FRAMEBUF             (0)
#define MICROPY_PY_HASHLIB              (0)
#define MICROPY_PY_HEAPQ                (0)
#define MICROPY_PY_OS                   (0)
#define MICROPY_PY_PLATFORM             (0)
#define MICROPY_PY_RE                   (0)
#define MICROPY_PY_SELECT               (0)
#define MICROPY_PY_UCTYPES              (0)

#define MICROPY_HW_BOARD_NAME           "Cardputer"
#define MICROPY_HW_MCU_NAME             "ESP32-S3"

extern uint32_t esp_random(void);
extern void motor_gancho(void);
#define MICROPY_VM_HOOK_COUNT           (64)
#define MICROPY_VM_HOOK_INIT            static unsigned vm_volta = MICROPY_VM_HOOK_COUNT;
#define MICROPY_VM_HOOK_LOOP            if (--vm_volta == 0) { vm_volta = MICROPY_VM_HOOK_COUNT; motor_gancho(); }

#define MP_STATE_PORT                   MP_STATE_VM

#include <stddef.h>
extern void* motor_alocar(size_t n);
#define MP_PLAT_ALLOC_HEAP(n)           motor_alocar(n)
#define MP_PLAT_FREE_HEAP(p)            ((void)(p))

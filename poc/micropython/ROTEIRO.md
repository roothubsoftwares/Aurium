# Prova de conceito: projetos do UIFlow2 (MicroPython) numa janela

Firmware de teste isolado. Pergunta: dá para um projeto feito no UIFlow2 abrir por cima do
sistema, com a barra e o X, sem estourar a flash nem a RAM?

## Como rodar

1. `git clone --depth 1 -b v1.26.1 https://github.com/micropython/micropython.git` numa pasta temporária.
2. `python gerar.py <essa pasta>`: copia o motor para `lib/mpy` e gera os cabeçalhos (não precisa de `make`).
   Repetir ao mudar `src/*.c` (nomes novos) ou `programas/`.
3. `python -m platformio run -e com` (e `-e sem`, o mesmo firmware sem o motor, para comparar).
4. Gravar: **tira o Aurium do aparelho**. Combinar a COM5, copiar antes a flash inteira
   (8 MB, com `verify_flash`), devolver no fim e apagar a cópia: ela tem as senhas do Wi-Fi e os hashes das contas.
5. `python testar.py COM5` (os programas) e `python testar_ciclos.py COM5` (30 aberturas). No aparelho: teclas 1 a 8 abrem um programa, Opt + Q fecha.

## Como funciona

- `motor.c`: liga o MicroPython, roda o programa e devolve toda a memória. O programa é lido byte a byte,
  da flash ou, com `-DCOM_SD`, do cartão em pedaços de 512 bytes (cria e apaga `/cache/.poc_mpy.py`).
- **O X** usa o `VM_ABORT` do MicroPython: o programa para sem passar por `except` nem `finally`. O sistema
  roda a cada 20 ms dentro do programa (`motor_gancho`), então lê o teclado mesmo num laço infinito.
- **A memória cresce em pedaços**, de 24 KB até 120 KB (o limite dos apps em Lua): não precisa de um bloco único.
- `modm5.c`: as bibliotecas da M5 refeitas sobre a janela de 240×120 (`M5`, `Widgets`, `Speaker`,
  `hardware.MatrixKeyboard`, `utility`, `os` vazio).
- `programas/2_circulo_m5.py` é um exemplo oficial da M5 (MIT), sem nenhuma mudança.

## Critérios

| O quê | Passa se |
|---|---|
| Flash | motor + camada M5 ≤ 500 KB |
| RAM | projeto simples ≤ 120 KB, e tudo volta depois de fechar |
| X | fecha um laço infinito e um programa que tenta impedir, em menos de 0,5 s |
| Compatibilidade | um exemplo oficial da M5 roda sem mudar nada |

## Resultados

**2026-12-22, compilação:**

| O quê | Medido |
|---|---|
| Firmware de teste sem o motor / com ele | 552.560 / 769.200 bytes |
| **Custo na flash (motor + camada M5)** | **216.640 bytes (212 KB): passa** |
| Aurium 0.0.7 de hoje com esse custo somado | 2.677.616 + 216.640 = 2,89 MB de 3,34 MB (87%), sobram ~438 KB |
| RAM fixa, com nenhum projeto aberto | ~1,9 KB |

A conta do Aurium é uma soma, não um build de verdade.

**2026-12-22, no Cardputer clássico: os quatro critérios passam.** Logs em `logs/`.

| O quê | Medido |
|---|---|
| RAM de um projeto simples (contador, círculo) | toma 24 KB; usa no pico de 1,5 a 5,6 KB |
| Projeto que pede memória sem parar | para em 120 KB com `MemoryError`; o sistema segue e tudo volta |
| RAM depois de fechar | o primeiro projeto retém 8 KB, uma vez só (causa não procurada); nas 30 aberturas seguintes, nem um byte |
| **X** (medido do PC, 30 vezes, inclusive laço infinito e o programa que tenta impedir) | **no máximo 21 ms** |
| Exemplo oficial da M5, sem mudanças | rodou sem erro (a tela dele não foi conferida) |
| Tela, teclado, som e Opt + Q (projeto 1, visto pelo mantenedor) | certos |
| Compilar o projeto ao abrir | até 13 ms |
| Velocidade | 200 mil voltas de conta em 1,58 s; 500 retângulos em 72 ms |

**Falha conhecida, confirmada:** o programa 8 (`sum(range(100000000))`, um laço dentro do motor) não respondeu
ao X em 15 s; só reiniciando.

**Não testado:** o motor dentro do Aurium de verdade (contas, Wi-Fi e barra ligados; ali o maior bloco livre
medido foi 116 KB), ler o projeto do cartão, minimizar, projetos com Wi-Fi, sensores ou `m5ui`.

**Entrou no firmware em 2026-12-22** (`firmware/src/app/py/`, `docs/apps-uiflow.md`), já testado dentro do Aurium e
com a falha do programa 8 resolvida (o Fechar mata a tarefa). Esta pasta fica como registro.

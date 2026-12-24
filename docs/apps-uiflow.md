# Projetos do UIFlow2 no Aurium

Um projeto feito no UIFlow2 (MicroPython) abre como um app: tem ícone, janela, **Minimizar** e **Fechar**
na barra. O motor é o MicroPython 1.26.1, gravado no firmware; o projeto fica em `/apps`, no cartão ou no C:.

## Como instalar

1. No site do UIFlow2, abra a aba **Python** (`</>`, no alto) e copie todo o código.
2. No PC, cole no Bloco de Notas e salve com o nome que o app vai ter, terminado em `.py` (ex.: `Contador.py`).
   Se o Windows salvar como `Contador.py.txt`, funciona igual.
3. Copie o arquivo para a pasta **`instalar`** do cartão SD.
4. No Cardputer, abra o **Instalador de pacotes**, escolha o arquivo e onde instalar (C: ou D:). Abrir o
   arquivo pela janela de pastas (Enter ou clique), ou `install <arquivo>` no Terminal, abre a mesma tela.
5. O app aparece no Launcher, em **Apps**, com o nome do arquivo.

- Precisa de uma conta de **administrador** e do **modo desenvolvedor** ligado, porque o projeto não é assinado.
  Se ele estiver desligado, o Instalador pergunta se você quer ligar e continua.
  Com ele desligado, o app some da lista.
- **O arquivo `.m5f2`** (menu "Export project to local file" do site) **não serve**: ele guarda só os blocos. O
  Instalador avisa e explica o que fazer.
- Se o projeto usa algo que o Aurium ainda não tem, a tela mostra o quê, em vermelho, antes de instalar.
- **Atualizar:** instale de novo um arquivo com o mesmo nome. Outro nome vira outro app.
- **Tirar:** Configurações → Apps → o app → Desinstalar.
- Até 48 KB de código, em UTF-8 (o padrão do Bloco de Notas).

## Estrutura do app

O Instalador monta esta pasta sozinho. Para fazer à mão (com cor e nome em cada idioma):

```
contador/
├── manifest.json   igual ao dos apps em Lua
└── main.py         o código Python que o UIFlow2 gera, sem mudanças
```

Com `main.lua` e `main.py` na mesma pasta, vale o `main.lua`. Exemplo: `exemplos/uiflow_contador`.
Para mandar pela serial (modo desenvolvedor): `python firmware/tools/aurium_push.py exemplos/uiflow_contador`.
Ele aparece na lista de apps no próximo login.

**Ainda não existe:** gerar um `.aup` assinado com `main.py`
(a ferramenta da loja ainda exige `main.lua`; o Instalador do aparelho já aceita os dois).

## Teclas

| Tecla | O que faz |
|---|---|
| **Tab** | Vai para o Minimizar e o Fechar da barra. ← / → trocam, Enter aperta, Esc volta ao projeto. O projeto nunca recebe o Tab |
| **Opt + tecla** | Atalhos do sistema (Opt + ▼ minimiza, Opt + L bloqueia). O projeto não recebe |
| As outras | Vão para o projeto, como no UIFlow2. `; . , /` são caracteres; com o Fn, são as setas (181, 182, 180 e 183) |

- **Minimizar fecha o programa** e, ao voltar, ele **recomeça do início**: o motor não guarda onde ele estava.
- Bloquear a tela não fecha: o projeto fica parado e continua depois.
- Quando o programa termina sozinho, a janela continua na tela; Esc fecha.

## O que funciona

| Módulo | O quê |
|---|---|
| `M5` | `begin`, `update`, `Lcd` / `Display`, `Speaker`, `Widgets` |
| `M5.Lcd` | cores, retângulos, círculos, linhas, pontos, `drawString`, `print`, `setCursor`, `setFont`, `setTextSize`, `setTextColor` |
| `Widgets` | `Label`, `Title`, `Rectangle`, `Circle`, `Line`, `Triangle`, fontes ASCII7 e DejaVu 9, 12, 18, 24 e 40 |
| `Speaker` | `tone(hz, ms)`. O volume é o do aparelho |
| `hardware` | `MatrixKeyboard` |
| Python | `time`, `random`, `json`, `math`, `sys`, `io`; `utility.print_error_msg` |

**Ainda não funciona:** Wi-Fi e internet, arquivos (`open`), imagens, sensores e a porta Grove, Bluetooth, IR,
microfone, `m5ui` (LVGL), `asyncio` e `import` de outro arquivo do projeto.

- A área do projeto é de **240×120** (a barra ocupa os 15 px de cima). Um projeto feito para 240×135 perde
  as 15 linhas de baixo.
- Um projeto feito para outro aparelho (Core2, 320×240) abre, mas desenha fora da tela.

## Memória e erros

- O projeto começa com 24 KB e cresce até **120 KB**, o limite dos apps em Lua. Mais 13 KB são da pilha dele.
  Os últimos 32 KB livres do aparelho são do sistema: com pouca RAM, o limite é menor.
- Passou do limite: a tela azul `:'(`. Outro erro: um aviso com a linha e o motivo.
- `print()` sai na serial.

## Por dentro

- `firmware/src/app/py/`: a ligação do motor (`motor.c`), as bibliotecas da M5 (`modm5.c`) e a tela (`camada.cpp`).
  A janela está em `app/lua_app.cpp` (`executarPython`).
- O programa roda numa tarefa própria que **se reveza** com o sistema: passa a vez a cada 30 ms, até num laço
  infinito. Se ficar preso numa conta do motor (`sum(range(100000000))`), o sistema o para à força e o Fechar
  mata a tarefa.
- O `.py` solto é instalado por `core/aup.cpp` (`percorrerPy`), pelo mesmo caminho dos `.aup`. A lista de módulos
  de lá (`moduloExiste`) tem que acompanhar a do motor.
- `firmware/lib/mpy/` é gerada: `python tools/gerar_mpy.py <pasta do micropython v1.26.1>`. Rodar de novo ao
  mudar os `.c` de `src/app/py/` ou o `mpconfigport.h`.

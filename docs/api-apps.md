# API dos apps em Lua (rascunho, Aurium OS 0.0.6)

Um app é uma pasta em `/apps/<app_id>/` no SD:

```
manifest.json   id, nome (pt/en/es), versao, autor, permissoes, idiomas, memoria_kb, cor ("#RRGGBB")
main.lua        o código (só texto: bytecode é recusado)
lang/<idioma>.json   textos do app, disponíveis na tabela global L (sem o idioma, usa o inglês)
ajuda/<idioma>.txt   manual do app (opcional), aberto com Opt + I (sem o idioma, usa o inglês)
```

O manual é texto puro em UTF-8: o sistema quebra as linhas pela largura da tela e uma linha em branco
separa os parágrafos. Use só caracteres da fonte do aparelho (ASCII e Latin-1, mais • … −): setas como
`←` não existem e sairiam como quadrados. Sem o arquivo, Opt + I mostra o nome, a versão, o autor e as
permissões do manifesto e o aviso "Este app não tem manual".

Por enquanto nenhum app é assinado: eles só aparecem e rodam com o **modo desenvolvedor** ligado
(Configurações → Sistema). Para mandar um app do PC: `python firmware/tools/aurium_push.py <pasta> COM5`.
Exemplos: `exemplos/dado` e `exemplos/teste_memoria`.

## Ciclo de vida

Funções globais que o app pode definir (todas opcionais):

| Função | Quando |
|---|---|
| `on_start()` | o app abriu do zero |
| `on_resume(estado)` | voltou da suspensão, com a tabela que `on_suspend` devolveu |
| `on_draw()` | o sistema pede para redesenhar tudo (ao abrir, depois de um pop-up) |
| `on_key(t)` | uma tecla: `t.tecla` é `"char"`, `"enter"`, `"del"`, `"esc"`, `"tab"`, `"espaco"`, `"cima"`, `"baixo"`, `"esquerda"`, `"direita"` ou `"opcoes"`; `t.char` traz o caractere; `t.shift`, `t.ctrl`, `t.alt`. Devolva `true` se usou ↑ ou Tab (veja abaixo) |
| `on_tick(ms)` | a cada ~100 ms |
| `on_suspend()` | o app vai ser suspenso (Opt + H, Opt + Espaço, Alt + Tab, bloqueio): devolve uma tabela com o estado (vira JSON em `/tmp/<app_id>/state.json`) e, se quiser, uma linha de resumo para o cartão da Visão de tarefas: `return estado, "Editando notas.txt"` |
| `on_close()` | Opt + Q: o app vai ser fechado de verdade (o estado é apagado) |

- **Minimizar e Fechar** ficam na barra de todos os apps. ↑ e Tab levam o foco até eles, a menos que `on_key`
  devolva `true` para essa tecla. Um jogo que usa ↑ precisa devolver `true`.
- **Setas sem o Fn:** `; . , /` chegam como `"cima"`, `"baixo"`, `"esquerda"` e `"direita"`. Numa caixa de texto,
  chame `ui.digitar(true)` para recebê-las como `"char"`, e `ui.digitar(false)` ao sair dela.
- **Opt + qualquer tecla é do sistema:** o app não recebe. Opt + H suspende, Opt + Q fecha, Opt + L bloqueia,
  Opt + Espaço abre a Visão de tarefas. **Alt + Tab** (troca rápida) também é do sistema.
- Um callback que passe de **5 s** é interrompido com erro (um app travado não trava o sistema).
- **Memória:** limite de **120 KB** (provisório) para tudo o que o Lua do app aloca. Passou disso: tela azul
  com `:'(`, e o app é encerrado. O sistema segue de pé.
- Bibliotecas: `string`, `table`, `math`, `utf8`, `coroutine` e o básico. Não existem `io`, `os`, `require`,
  `load`, `dofile` nem `debug`.

## `ui` (área do app: 240×120, abaixo da barra superior)

| Função | O que faz |
|---|---|
| `ui.limpar([cor])` | pinta a área toda (padrão: o fundo do tema) |
| `ui.texto(x, y, texto, {tamanho, cor, fundo, alinha})` | texto suavizado; `tamanho` 10, 12, 14, 18 ou 40 (40 só algarismos); `alinha` `"esquerda"`, `"centro"` ou `"direita"`; devolve a largura |
| `ui.largura_texto(texto, [tamanho])`, `ui.altura_texto([tamanho])` | medidas |
| `ui.retangulo(x, y, w, h, cor, [cheio], [raio])` | retângulo (com cantos arredondados se `raio`) |
| `ui.circulo(x, y, r, cor, [cheio])`, `ui.linha(x0, y0, x1, y1, cor)`, `ui.triangulo(x0, y0, x1, y1, x2, y2, cor)` | primitivas |
| `ui.cor(r, g, b)` ou `ui.cor("#RRGGBB")` | cor em RGB565 |
| `ui.popup{categoria, titulo, mensagem}` | pop-up do sistema (seção 5); devolve `"sim"`, `"nao"`, `"cancelar"` ou `"ok"`; depois dele o sistema chama `on_draw()` |
| `ui.LARGURA`, `ui.ALTURA`, `ui.cores` | `ui.cores.fundo`, `texto`, `secundario`, `destaque`, `branco`, `preto` (do tema da conta) |

## `sys`

`sys.millis()`, `sys.hora()` → hora, minuto, acertada · `sys.data()` → `{dia, mes, ano, dia_semana}` ou `nil`
se a hora não foi acertada · `sys.idioma()` → `"pt"`/`"en"`/`"es"` · `sys.tema()` → `"claro"`/`"escuro"` ·
`sys.memoria()` → usado, limite (bytes) · `sys.bip()` · `sys.fechar()` · `print(...)` vai para a serial.

## `dados` (arquivos do app, só em `/data/<app_id>/` da conta)

`dados.ler(nome)` → texto ou `nil` · `dados.gravar(nome, texto)` → `true`/`false` · `dados.apagar(nome)` ·
`dados.listar()` → lista de nomes. Nomes simples (letras, números, `_`, `-`, `.`), sem pastas.

## `json`

`json.codificar(tabela)` → texto · `json.decodificar(texto)` → tabela ou `nil`.

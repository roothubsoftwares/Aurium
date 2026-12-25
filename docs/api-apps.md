# API dos apps em Lua (rascunho, Aurium OS 0.0.9)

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

Os apps da Loja são assinados. Um app seu, sem assinatura, só aparece e roda com o **modo desenvolvedor** ligado
(Configurações → Personalizar). O passo a passo está em [Criar apps](CRIAR-APPS.md). Para mandar um app do PC: `python firmware/tools/aurium_push.py <pasta> COM5`.
Exemplos: `exemplos/dado`, `exemplos/pasta` (a janela padrão) e `exemplos/teste_memoria`.

## Ciclo de vida

Funções globais que o app pode definir (todas opcionais):

| Função | Quando |
|---|---|
| `on_start()` | o app abriu do zero |
| `on_resume(estado)` | voltou da suspensão, com a tabela que `on_suspend` devolveu |
| `on_draw()` | o sistema pede para redesenhar tudo (ao abrir, depois de um pop-up) |
| `on_key(t)` | uma tecla: `t.tecla` é `"char"`, `"enter"`, `"del"`, `"esc"`, `"tab"`, `"espaco"`, `"cima"`, `"baixo"`, `"esquerda"`, `"direita"` ou `"opcoes"`; `t.char` traz o caractere; `t.shift`, `t.ctrl`, `t.alt`. Devolva `true` se usou ↑ ou Tab (veja abaixo) |
| `on_tick(ms)` | a cada ~100 ms, ou no ritmo de `sys.ritmo(ms)` |
| `on_suspend()` | o app vai ser suspenso (Minimizar, Opt + ., Opt + Tab, Alt + Tab, Lançador, outro atalho do sistema, bloqueio): devolve uma tabela com o estado (vira JSON em `/tmp/<app_id>/state.json`) e, se quiser, uma linha de resumo para o cartão da Visão de tarefas: `return estado, "Editando notas.txt"` |
| `on_close()` | Fechar da barra: o app vai ser fechado de verdade (o estado é apagado) |

- **Minimizar e Fechar** ficam na barra de todos os apps. ↑ e Tab levam o foco até eles, a menos que `on_key`
  devolva `true` para essa tecla. Um jogo que usa ↑ precisa devolver `true`.
- **Setas sem o Fn:** `; . , /` chegam como `"cima"`, `"baixo"`, `"esquerda"` e `"direita"`. Numa caixa de texto,
  chame `ui.digitar(true)` para recebê-las como `"char"`, e `ui.digitar(false)` ao sair dela.
- **Opt + qualquer tecla é do sistema:** o app não recebe. Um toque no Opt abre o
  Lançador, Opt + . minimiza, Opt + Q fecha, Opt + L bloqueia, Opt + Tab abre a Visão de tarefas e Opt + Espaço tira um
  print. `"opcoes"` só chega ao segurar o Enter. As teclas com Ctrl chegam ao app com `t.ctrl`. **Alt + Tab** (troca rápida) também é do sistema.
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
| `ui.pixels(x, y, largura, desenho, cores, [escala], [espelhado])` | desenho em pixels: `desenho` é um texto com um caractere por pixel, linha por linha, e `cores` diz a cor de cada caractere (`{R = ui.cor("#FF0000")}`); o que não está em `cores` é transparente (desde a 0.0.7) |
| `ui.quadro(f)` | redesenha a área toda sem piscar, para jogos e animações. O sistema chama `f(y0, y1)` uma vez por faixa da tela; `f` desenha o quadro inteiro, e pode pular o que não toca as linhas `y0` a `y1`. Dentro dela, `ui.texto` não pinta fundo e `ui.popup` não vale. As faixas têm 30 linhas, ou 15 num app com `memoria_kb` de 100 ou mais (desde a 0.0.7) |
| `ui.cor(r, g, b)` ou `ui.cor("#RRGGBB")` | cor em RGB565 |
| `ui.popup{categoria, titulo, mensagem}` | pop-up do sistema (seção 5); devolve `"sim"`, `"nao"`, `"cancelar"` ou `"ok"`; depois dele o sistema chama `on_draw()` |
| `ui.pasta{...}`, `ui.pasta_foco([i])` | a janela padrão do sistema: veja abaixo |
| `ui.alvo(x, y, w, h, o)` | o mouse (0.0.13): a área passa a ser clicável. `o` é o nome de uma tecla (`"enter"`, `"esc"`, `"cima"`...) ou uma letra, que chega ao `on_key` como se tivesse sido apertada, ou um número de 1 a 31, que chega como `{tecla = "clique", alvo = n, direito = true ou false}`. Veja abaixo |
| `ui.LARGURA`, `ui.ALTURA`, `ui.cores` | `ui.cores.fundo`, `texto`, `secundario`, `destaque`, `branco`, `preto` (do tema da conta) |

### `ui.alvo`: o mouse

- A seta só aparece num app que chamou `ui.alvo` ou `ui.pasta`. Um jogo que não chama continua sem ela.
- **Chame depois de desenhar**, e de novo a cada desenho: pintar por cima do meio de um alvo o tira.
- Não vale dentro do `ui.quadro`: anote as áreas na primeira faixa e registre no fim.
- A rodinha chega como `"cima"` e `"baixo"`, e o botão direito num lugar vazio, como `"esc"`.
- Para rodar também em sistemas antigos: `if ui.alvo then ... end`.

### `ui.pasta`: a janela padrão do sistema

É a mesma janela do Meu M5 e do Arquivos: caminho em cima, itens em blocos ou em lista, o nome do item em foco
embaixo e a barra de rolagem. O app diz o que há dentro; o sistema desenha, anda com as setas, rola, troca entre
blocos e lista e segue o tema e o tamanho do texto da conta.

```lua
function on_start()
  ui.pasta {
    titulo = "Receitas",
    itens = {
      { nome = "Doces", icone = "pasta" },
      { nome = "Pão caseiro", icone = "texto" },
      "Lista de compras",                     -- só o nome: ícone de arquivo
    },
    ao_abrir = function(i, item) print("abrir", i) end,
    ao_voltar = function() sys.fechar() end,
  }
end
```

| Campo | O que é |
|---|---|
| `titulo` | o caminho, no alto (padrão: o nome do app). Use `/` entre as pastas: `"Receitas/Doces"` |
| `itens` | lista de nomes ou de tabelas `{nome=, icone=, marcado=}`, até 1000. `icone`: `"pasta"`, `"pasta_vazia"`, `"arquivo"`, `"texto"` ou `"disco"`. Com `marcado` em algum item, todos ganham uma caixinha |
| `modo` | como abre: `"blocos"` (padrão) ou `"lista"`. A pessoa troca no botão do alto |
| `foco` | o item em foco ao abrir (1 é o primeiro) |
| `vazio` | o texto quando não há itens (padrão: "Pasta vazia") |
| `ao_abrir(i, item)` | Enter no item (na lista, também →) |
| `ao_voltar()` | Esc ou Del (na lista, também ←) |
| `ao_menu(i, item)` | o botão ⋮ ou segurar o Enter. O ⋮ só aparece com esta função |
| `ao_buscar()` | o botão da lupa, que só aparece com esta função |
| `desenhar(x, y, w, h)` | no lugar de `itens`: o app desenha o conteúdo na área livre, com as funções de sempre. Guie-se por `y` e `h`, que mudam com o tamanho do texto |

- **Para mudar a janela, chame `ui.pasta` de novo.** Com o mesmo `titulo`, o foco e o modo ficam; com outro, é uma
  pasta nova. Mudar a tabela de itens sem chamar não muda a tela.
- `ui.pasta()` fecha a janela e volta ao `on_draw()`. Com ela aberta, o `on_draw()` não é chamado.
- `ui.pasta_foco()` devolve o item em foco (ou `nil`); `ui.pasta_foco(i)` muda.
- `on_key(t)` recebe só o que a janela não usa: letras e, sem `ao_voltar`, o Esc e o Del. Com `desenhar`, recebe tudo.
- Ao voltar da suspensão, abra a janela de novo no `on_resume(estado)`; guarde o foco no `on_suspend()`.
- Um app que usa `ui.pasta` só roda em versões que a têm: ainda não há número de versão para pôr no `aurium_min`.

## `sys`

`sys.millis()`, `sys.hora()` → hora, minuto, acertada · `sys.data()` → `{dia, mes, ano, dia_semana}` ou `nil`
se a hora não foi acertada · `sys.idioma()` → `"pt"`/`"en"`/`"es"` · `sys.tema()` → `"claro"`/`"escuro"` ·
`sys.memoria()` → usado, limite (bytes) · `sys.bip()` · `sys.tom(hz, ms)` · `sys.fechar()` · `print(...)` vai para a serial.

Para jogos (desde a 0.0.7): `sys.ritmo(ms)` muda o intervalo do `on_tick` (20 a 1000 ms) e
`sys.apertada(tecla)` diz se uma tecla está segurada agora (os nomes de `on_key`, como `"esquerda"` e
`"espaco"`, ou um caractere, como `"a"`). Um app que usa essas funções declara `"aurium_min": "0.0.7"`.

## `dados` (arquivos do app, só em `/data/<app_id>/` da conta)

`dados.ler(nome)` → texto ou `nil` · `dados.gravar(nome, texto)` → `true`/`false` · `dados.apagar(nome)` ·
`dados.listar()` → lista de nomes. Nomes simples (letras, números, `_`, `-`, `.`), sem pastas.

## `pacote` e `ir` (desde a 0.0.8)

`pacote.ler(arquivo, [inicio], [quantos])` → os bytes de um arquivo que veio com o app, ou `nil` (o começo é 0; ler
em partes permite arquivos maiores que a memória) · `pacote.tamanho(arquivo)` → bytes ou `nil`.

`pacote.codigo(arquivo)` → uma função que roda outro `.lua` do pacote (0.0.9). Um app grande fica dividido em partes, e só
a parte em uso ocupa memória: solte a anterior antes de abrir a próxima · `pacote.copiar(arquivo, inicio, quantos, nome)` →
`true` se copiou um pedaço do pacote para um arquivo do `dados`, sem passar pela memória do app (0.0.9) ·
`dados.ler` também aceita `[inicio], [quantos]` (0.0.9).

`ir.enviar(hz, duracoes)` → `true` se enviou pelo infravermelho. As durações, em microssegundos, alternam aceso e
apagado: uma tabela ou um texto de `string.pack("<I2")`, até 2048. Exige `"ir"` em `permissoes`. O Cardputer só
envia: não tem receptor.

Também da 0.0.8: `ui.imagem(x, y, arquivo)` desenha um arquivo do pacote de até 64×64 (largura, altura, 0, 0 e, por
pixel, RGB565 com o byte alto antes e alfa); `negrito = true` no `ui.texto` (e `ui.largura_texto(s, tamanho, true)`)
em 12 e 14; o tamanho 34, só algarismos; e `t.repetida` no `on_key`, quando a tecla está segurada.

## `radio` (desde a 0.0.14)

Rádios ao vivo pela internet. Quem toca é o sistema: a música **continua com o app minimizado** e para quando ele é
fechado. Exige `"net"` e `"audio"` em `permissoes`.

| Função | O que faz |
|---|---|
| `radio.tocar(url, [nome])` | liga (ou troca de rádio). Devolve `false` se o endereço não serve ou falta memória ou Wi-Fi |
| `radio.parar()` | para |
| `radio.estado()` | tabela com `estado` (`"parada"`, `"conectando"`, `"tocando"`, `"pausada"` ou `"erro"`), `erro` (`"wifi"`, `"memoria"`, `"servidor"`, `"formato"` ou `""`), `nome`, `url`, `titulo` (a música, quando a rádio informa), `kbps` e `nivel` (o volume do som agora, de 0 a 100, para desenhar) |
| `radio.volume([0 a 100])` | muda o volume do aparelho, se você passar um valor, e devolve o atual |

- Só **MP3** por **`http://`** (não `https://`), até 192 kbps, endereço de até 200 caracteres. Endereços da rede local são recusados.
- Custa ~58 KB, que são do sistema e não contam no limite do app. Um app aberto por cima que não caiba junto **pausa** a
  rádio (`"pausada"`), e ela volta sozinha quando ele fecha.
- O app só vê e só para a rádio que ele mesmo ligou.

## `json`

`json.codificar(tabela)` → texto · `json.decodificar(texto)` → tabela ou `nil`.

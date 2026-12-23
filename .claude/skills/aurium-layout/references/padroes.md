# Medidas e peças do Aurium OS

Resumo de 2026-12-22. Quem manda é o CLAUDE.md e as constantes de `firmware/src/ui/`.

## Grade
| Faixa | y |
|---|---|
| Barra superior | 0 a 14 |
| Caminho e ícones da janela | 15 a 28, linha em 29 |
| Conteúdo de uma janela | 30 a 134 (105 linhas) |
| Conteúdo sem cabeçalho | 15 a 134 (120 linhas) |

Margens: 5 a 10 px à esquerda, conteúdo até x = 228 a 230. Botões no canto terminam em x = 230.

## Fontes que existem no firmware
| Nome | Fonte | Altura da linha | Maiúscula | Uso |
|---|---|---|---|---|
| R12 | Roboto 12 | 15 | 9 | texto comum; **o menor permitido** |
| M12 | Roboto Medium 12 | 15 | 9 | título, botão, item em foco |
| R14 | Roboto 14 | 17 | 10 | destaque leve |
| R18 | Roboto Medium 18 | 22 | 13 | título grande |
| R22 | Roboto 22 | 27 | 16 | boas-vindas |
| M34 | Roboto Medium 34, só `0-9 : -` | 41 | ~24 | hora, valor grande |
| R40 | Roboto Medium 40, só `0-9 : -` | | | valor maior |
| P12 | Poppins Medium 12 | | | só a marca |
| U12, UB12 | Ubuntu Mono 12 | 13 | | Terminal |
| M8 | Roboto Medium 8, só `F n 0-9 % -` | 10 | | bateria e Fn |

`y` é o **topo da linha**: a maiúscula de R12 e M12 começa 3 px abaixo. Para centrar um texto
de 12 em cy, use y = cy - 7. Passo entre linhas de texto corrido: 14 px.
Caracteres: ASCII, Latin-1, `•`, `…`, `−`. Não há setas nem emojis: desenhe triângulos.
Fonte ou tamanho novo custa flash: proponha só se mudar muito a tela.

## Cores
| Papel | Claro | Escuro |
|---|---|---|
| Fundo | `#FFFFFF` | `#333333` |
| Texto e ícones | `#333333` | `#E6E6E6` |
| Valor, texto secundário | `#827E7E` | `#A1A1A1` |
| Linha | `#999999` | `#7B7D7B` |
| Trilho | `#E6E6E6` | `#505050` |
| Erro, ação perigosa | `#BA0000` | `#FF7D7D` |
| Sucesso | `#33CC33` | `#ADEBAD` |
| Aviso | `#F9A454` | `#FDDABA` |

**Destaque**: `#008EB5` por padrão, mas **a conta troca** (18 cores ou qualquer uma). Nenhum
layout pode depender de ele ser azul; teste com `destaque="#FFC107"` também. Uso: barra
superior, seletor, borda das caixas, chave ligada, botão principal.

## Peças
| Peça | Medida | Método |
|---|---|---|
| Seletor ▶ | 5x6, começa 9 px antes do objeto | `seletor(x_objeto, cy)` ou `texto(..., foco=True)` |
| Barra superior | 240x15; os itens dela têm contorno de 1 px em vez do ▶ | `barra()` |
| Janela | caminho em x 5; busca em x 226; Minimizar e Fechar na barra | `janela()` |
| Lista de Configurações | ícone 9 em x 23, texto M12 em x 36, passo 19, 1.º topo em y 34 | |
| Lista de pastas | ícone 26 em x 15, texto R12 em x 45, passo 26, centros a partir de y 46 | |
| Lista de apps | ícone 20 em x 16, texto em x 46, passo 24, 4 por tela | |
| Grade da área de trabalho | ícone 36; centros x 35, 84, 133, 182 e y 45, 91; "+" em x 214 | |
| Grade da Loja | ícone 36; centros x 32, 78, 124, 170, 216 e y 42, 84 | |
| Painel lateral | x 136 a 239 (ou 0 a 119 à esquerda), resto 40% mais escuro, ícone 10, passo 19 | `painel()` |
| Pop-up | 230x125, 6 categorias fixas, fundo 50% mais escuro | `popup()` |
| Chave | 16x8, termina em x 228 | `chave(cy, ligada)` |
| Barra de valor | 122x4 em x 103 | `valor_barra()` |
| Caixa de texto | borda de 1 px no destaque, altura de 18 a 22 | `campo()` |
| Progresso | 180x8 em x 30, raio 4 | `ret()` |
| Mais conteúdo | ▼ ou ▲ de 6x5 | `seta()` |

Raio dos cantos: 3 px (caixas), 4 px (chaves, trilhos). Sem sombras.
Ícones de sistema: Material Symbols em uma cor só, 9 a 14 px. Ícones de app: coloridos,
36 (grade), 20 (lista) e 9 (barra).

## Texto sobre foto
Branco, com um escurecimento por baixo: 25 linhas até 20% na área de trabalho, 110 linhas até
80% no bloqueio (`Tela(wallpaper=..., gradiente=(linhas, força))`). A pessoa pode pôr qualquer
foto de fundo: teste com `dashboard.png` e com uma clara, como `wallpaper/sugar.png`.
O azul do seletor quase some na madeira padrão (1,7:1): sobre foto, o foco precisa de uma base
própria (placa, contorno, tamanho). `MoreAppDashboard.png` é branco: some em placa ou foto clara.

## Teclas
Setas, Enter, Esc/Del (voltar), Tab (próxima zona). Com caixa de texto na tela, as setas pedem
Fn e nenhum botão tem letra de atalho. ↑ no primeiro item sobe ao cabeçalho e dali à barra.
**Opt + qualquer tecla é do sistema.** Segurar o Enter abre o menu do item.
Botão principal: o último à direita. Ação sem volta: Decisão, com o Não em vermelho e em foco.

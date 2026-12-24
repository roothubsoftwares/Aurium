# Medidas e peças do Aurium OS

Resumo de 2026-12-23. Quem manda é o CLAUDE.md (seção 5, "Visual novo" e as notas mais novas) e o
código de `firmware/src/ui/`. O gerador lê as cores direto de `ui/cores.h`.

## O gosto do mantenedor (o que ele aprovou e o que recusou)
- **Imagem primeiro.** Ele escolhe olhando; só depois vai para o aparelho.
- **Menos coisas.** Recusou o Lançador e o Status "entulhados". Cada coisa num lugar só: volume e
  brilho no Status, notificações no Lançador, bateria na barra.
- **Ícones simples:** forma cheia, sem degradê, no máximo 4 cores, legíveis com 10 px.
- **Uma cor de marca**, viva nos dois modos: o roxo escuro foi recusado porque apagou no escuro.
- **Montanhas** são o tema: papéis de parede e fotos das contas (animais de montanha).
- Movimento curto e com sentido: painéis que deslizam em 0,5 s e voltam pelo mesmo caminho.
- Textos para quem não é técnico, sem jargão. Nada de "Pular" ou "Continuar" onde o Enter já serve.

## Grade
| Faixa | y |
|---|---|
| Barra superior | 0 a 14 |
| Cabeçalho da janela | 15 a 29, linha em 30 (nas Configurações, linha em 29) |
| Conteúdo | até 134 (a janela em blocos tem um rodapé a partir de 117) |

Conteúdo até x = 228; botões do canto terminam em x = 230; rolagem de 3 px em x = 233.

## Texto padrão (`ui/estilo.h`)
| Estilo | Pequeno | Médio | Grande | Uso |
|---|---|---|---|---|
| Título | M14 | M16 | R18 (é Medium) | nome do app em foco, títulos |
| Informação | M12 | M14 | M16 | hora, data, caminho, valores |
| Leitura | R12 | R14 | R16 | listas, mensagens |

Alturas: linha de Informação 15, 17, 19; de Título 17, 19, 22. As coordenadas daqui são as do
Pequeno, que é o padrão. **R12 é o menor permitido.** Só para números: M26 (hora do Status), M34
(bloqueio), M8 (bateria). Outras: R22 (boas-vindas), P12 (marca), U12 e UB12 (Terminal).
`y` é o **topo da linha**: a maiúscula começa 3 px abaixo. Para centrar um texto de 12 em cy, use
y = cy - 7. Texto corrido: 14 px entre linhas. Caracteres: ASCII, Latin-1, `•`, `…`, `−`; sem
setas nem emojis. Fonte ou tamanho novo custa flash, e **sobram uns 96 KB**.

## Cores (`ui/cores.h`)
| Papel | Claro | Escuro |
|---|---|---|
| fundo | `#F7F7F7` | `#292D32` |
| texto, ícones | `#333333` | `#E6E6E6` |
| apagado (valor, texto secundário) | `#827E7E` | `#A1A1A1` |
| linha | `#999999` | `#7B7D7B` |
| trilho | `#C0C0C0` | `#525252` |
| faixa | `#E6E6E6` | `#1A1A1A` |
| erro, ação perigosa | `#BA0000` | `#FF7D7D` |
| sucesso | `#33CC33` | `#ADEBAD` |
| aviso | `#F9A454` | `#FDDABA` |

**Destaque:** `#379DF1`, mas **a conta troca** (18 cores de `PALETA`, ou qualquer uma). Nenhum
layout pode depender de ele ser azul: teste também com `destaque="#FFC107"`. A barra usa a cor pura;
as telas, a ajustada ao modo (`t.destaque`). Serve para caixas, chaves, botão principal e barras.
**A seta não usa o destaque**: é branca no escuro e `#333333` no claro.

## Peças
| Peça | Medida | No gerador | No C++ |
|---|---|---|---|
| Mouse | o que for clicável registra com `alvo::` depois de desenhar (CLAUDE.md, seção 5) | — | `ponteiro` |
| Seta de seleção | 4x8, começa 8 px antes do objeto | `seletor()`, `texto(foco=True)` | `seletor::` |
| **Linha de lista** | ícone 12 em x 14, texto em x 30 (14 sem ícone), 16 px entre linhas (22 em menu curto), R12, M12 só no foco | `lista()` | `linha::desenhar` |
| Barra superior | "a", apps a cada 15 px, hora; na área de trabalho, transparente e com a bateria | `barra()` | `barra::` |
| Área de trabalho | foto, dock em y 105 a 128, item em foco maior e com o nome em cima | `dock()` | `tela_area` |
| **Janela padrão** | caminho; blocos 7x3 de 20 px ou lista de 5 com ícone de 16 | `pasta()` | `pasta::` (Lua: `ui.pasta`) |
| Janela das Configurações | caminho, busca, linha em 29, lista a partir de y 34 | `janela()` + `lista()` | `app_configuracoes` |
| Lançador | 120 px à esquerda, entra deslizando da esquerda | `lancador()` | `gaveta::` |
| Status | x 123 a 239, altura toda, vem da direita; resto 50% mais escuro | `status()` | `status::` |
| Menu ⋮ | a partir de x 113; resto 40% mais escuro | `painel()` | |
| Lista de apps | ícone colorido de 20, texto em x 46, 24 px entre linhas, 4 por tela | `app()` | |
| Pop-up | 230x125, 6 categorias fixas, fundo 50% mais escuro | `popup()` | `popup::mostrar` |
| Chave | 16x8, termina em x 228 | `chave(cy, ligada)` | |
| Caixa de texto | borda de 1 px no destaque, altura de 17 a 22 | `campo()` | `campo.h` |
| Mais conteúdo | ▼ ou ▲ de 6x5 | `seta()` | |

Raio dos cantos: 3 ou 4 px. Sem sombras, menos a de 1 px do nome sobre a foto.
**Ícones:** de uma cor (Material Symbols de `img/`) nos menus, 10 a 15 px. Coloridos para apps e
arquivos: 20 (listas, dock em foco), 16 (dock, lista de arquivos), 10 (barra). Ícone novo do sistema
entra em `firmware/tools/desenhar_icones.py` (512x512, sai em `img/Icon/sistema/`). Jogos têm o seu.

## Texto sobre foto
O sistema mede a foto: faixa escura leva placa preta a 30% e texto branco com sombra; faixa clara,
placa branca e texto `#333333`. Teste com `wallpaper/mountain/alvorada.png` (o padrão), `dia.png`
(clara) e `nevoa.png` (clara em cima, escura embaixo). Bloqueio: `noite.png` com
`gradiente=(110, 0.8)`.

## Teclas
- Setas, Enter, Esc/Del (voltar), Tab (próxima zona). ↑ no primeiro item sobe ao cabeçalho e à barra.
- Sem caixa de texto, `; . , /` são as setas mesmo sem o Fn.
- **Letra de atalho:** todo botão e item de menu tem uma letra sublinhada que vale como o Enter
  (`atalhos()`; `atalho::escolher`). Sem letra: valores, redes, contas, arquivos.
- **Caixa de texto:** a tela abre com a seta na caixa e "Enter: digitar"; Enter começa e confirma,
  Esc para. Só as senhas de entrar e desbloquear digitam direto.
- **Opt + qualquer tecla é do sistema.** Segurar o Enter abre o menu do item.
- Botão principal: o último à direita. Ação sem volta: Decisão, com o Não em vermelho e em foco.

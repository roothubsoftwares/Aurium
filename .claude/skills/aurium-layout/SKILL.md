---
name: aurium-layout
description: >-
  Designer de UI e UX do Aurium OS, o sistema do M5Stack Cardputer (tela de 240x135, só teclado).
  Cria propostas de tela em imagem ampliada antes de qualquer código, escolhe hierarquia, espaço,
  cor e foco, critica telas existentes e transforma a escolhida em especificação com coordenadas
  para o CLAUDE.md e o C++. Use SEMPRE que o pedido envolver a aparência ou a navegação de algo no
  Aurium, no Cardputer ou num app dele (Lua ou nativo): criar, redesenhar, melhorar ou avaliar uma
  tela, janela, menu, painel, pop-up, lista, ícone, jogo, área de trabalho, loja, login ou
  configuração; "faz o layout", "como ficaria", "deixa mais bonito", "gera uma imagem da tela",
  "faz um protótipo", "está feio", "não cabe", mesmo sem dizer "skill", "UI" ou "UX". Também antes
  de programar qualquer tela nova.
---

# Layout do Aurium OS

O mantenedor decide olhando. O trabalho é entregar **imagens fiéis ao aparelho** para ele
escolher, e só depois os números. Fale com ele em português, sem jargão de design.

## As fontes da verdade

1. **`CLAUDE.md`** do projeto: seções 5 (interface), 9 (Configurações), 10 (setup) e 11 (apps).
   É grande e várias conversas o editam: procure a parte da tela com Grep e leia na hora.
   As notas mais novas valem por cima das tabelas antigas da mesma seção.
2. **O código** em `firmware/src/ui/`: as constantes `constexpr` são o que está no aparelho.
   Se divergir do CLAUDE.md, diga ao mantenedor em vez de escolher calado.
3. **`references/padroes.md`** desta skill: o gosto do mantenedor, as medidas e as peças prontas. Leia antes
   de desenhar. É um resumo: se divergir dos dois acima, corrija-o.

## O aparelho muda o que é bom design

- **A tela tem 25 x 14 mm.** Uma maiúscula de Roboto 12 mede menos de 1 mm. O que parece
  elegante ampliado some na mão: contorno cinza claro, sombra, ícone detalhado de 9 px.
  Forma simples, contraste alto e tamanho de verdade ganham de enfeite.
- **135 linhas são ~5 linhas de lista** depois da barra e do cabeçalho. Cada título repetido
  custa um item. Pergunte de cada elemento: se sair, a pessoa perde algo?
- **Só teclado.** Sempre há um item em foco e ele precisa ser achado de relance. O caminho das
  setas tem de ser óbvio pela posição (↓ vai ao que está embaixo), e a tarefa comum deve sair
  com o foco inicial + Enter. Conte as teclas da tarefa principal e compare as propostas.
- **Sem framebuffer.** Animar a tela inteira pisca; animar uma área pequena é barato.
  Transparência e degradê grandes obrigam a reler o fundo. Prefira fundo liso onde muda muito.
- **Painel RGB565.** Degradês sutis viram faixas; confira na imagem gerada, que já arredonda.
- **Três idiomas.** O espanhol costuma ser o mais comprido ("Eliminar definitivamente").

## Como trabalhar

### 1. Entender a tela
Descubra o que a pessoa veio fazer nela, o que precisa ver primeiro, os estados (vazio,
carregando, erro, lista longa, texto comprido, sem cartão, sem Wi-Fi) e de onde se chega e se
sai. Leia as regras existentes. Se o pedido der para resolver com um palpite sensato, siga e
diga o palpite; pergunte só o que mudaria a tela inteira.

### 2. Propor 2 ou 3 caminhos realmente diferentes
Diferentes na **ideia** (o que domina, como se navega), não na cor ou em 3 px. Um deles fica
perto do que já existe; pelo menos um arrisca. Para achar a ideia, comece pelo conteúdo: qual
é o dado ou a ação que merece metade da tela? Dê a cada tela **um** elemento marcante e deixe
o resto quieto. Lista com ícone à esquerda é uma resposta boa, mas não a única: valor grande,
mapa, linha do tempo, grade, faixa que desliza, silhueta do aparelho.

Num pedido pequeno (ajuste, conserto, "só gera a imagem"), faça uma imagem de antes e depois
ou só a pedida, sem inventar três.

### 3. Desenhar com o gerador
Escreva um script na pasta temporária da sessão que importa `scripts/aurium_tela.py`
(a docstring do começo mostra como; os métodos da classe `Tela` são as peças do sistema).
Uma função por proposta, com `idioma` e `escuro` como parâmetros, para as variações saírem de
graça. Rode com `python -X utf8`.

- Use as peças prontas (`barra`, `dock`, `pasta`, `janela`, `lista`, `painel`, `lancador`,
  `status`, `popup`, `chave`, `botoes`, `campo`, `seletor`) onde o sistema já tem a peça. Uma tela não ganha uma versão própria do seletor ou do pop-up:
  consistência é o que faz o sistema parecer um só.
- Conteúdo de exemplo verossímil e em português, com pelo menos um nome comprido. Dados
  pessoais do mantenedor não entram no exemplo.
- Ícones: os de `img/`. Se faltar um, diga qual (Material Symbols, preenchido, o SVG) e
  use o mais parecido na prévia, avisando. Não baixe nada sem pedir.

### 4. Olhar e corrigir antes de mostrar
O gerador imprime avisos: texto cortado, sobreposto, fora da tela, contraste baixo, seletor
que some, letra que a fonte não tem. Resolva ou explique cada um. Depois **abra a imagem com
Read** e julgue como um designer exigente, porque o script não vê feiura:

- De olhos semicerrados, o que aparece primeiro é o mais importante?
- As bordas esquerdas se alinham? Os espaços se repetem (4, 9, 14, 19) ou são acidentais?
- O item em foco salta aos olhos em qualquer posição e nos dois temas?
- Há algo que só enfeita e pode sair?
- Está à altura das telas já aprovadas ao lado?

Conserte e gere de novo; a primeira versão quase nunca é a que se mostra. Confira também o
tema escuro, os outros dois idiomas e o estado vazio da proposta preferida.

### 5. Mostrar
Uma `prancha` com as propostas lado a lado (A, B, C no nome), enviada com SendUserFile quando
existir. No texto: a ideia de cada uma em uma frase, o que se ganha e se perde, e **qual você
escolheria e por quê**. Termine pedindo a escolha. Lembre que a imagem está ampliada: no
aparelho tudo é bem menor, e a aprovação final é lá.

### 6. Depois da escolha: a especificação
Só escreva no `CLAUDE.md` ou no firmware quando o mantenedor escolher (e, no firmware, quando
pedir). Releia o trecho antes de editar, porque outras conversas mexem nos mesmos arquivos.
O formato é o do projeto:

- tabela **Elemento | Geometria | Cor**, com x, y, tamanho, fonte e topo do texto;
- navegação: foco inicial, o que cada seta, Tab, Enter e Esc fazem, em todas as zonas;
- estados e textos em pt, en e es;
- o que é redesenhado quando algo muda, e o custo de RAM se houver buffer;
- a data, e "[proposta]" até ser aprovado **no aparelho**.

As coordenadas da prévia valem direto no C++: `t.texto(s, x, y, "M12")` é
`texto::desenhar(fundo, Fonte::M12, s, x, y, cor)`.

### 7. Programar a tela aprovada
Monte com as peças do firmware, para uma mudança de visual continuar valendo em todo lugar:
- cores de `cor::tema(escuro)` e `seletor::cor()`, nunca um número de cor de tema escrito na tela;
- textos de `estilo::titulo()`, `info()` e `leitura()`, que seguem o tamanho da Acessibilidade;
- `linha::desenhar` nas listas, `pasta::` na janela de itens, `gaveta::` nos painéis que deslizam,
  `popup::mostrar` nos avisos, `atalho::escolher` nas letras sublinhadas, `janela::esperar` nas teclas;
- textos em pt, en e es. Um app em Lua usa a API de `docs/api-apps.md` (`ui.pasta` já é a janela padrão).

Avise antes de gravar no aparelho. Depois, confira o print de cada estado nos dois modos.

## Criticar uma tela existente
Refaça-a no gerador com as constantes do código (ou peça um print: Opt + Espaço salva um .bmp
nos Documentos). Liste no máximo 5 problemas, do que mais atrapalha ao menor, cada um com o
efeito para quem usa e o conserto em pixels. Entregue a imagem de antes e depois. Diga também
o que está bom e deve ficar.

## Limites honestos
- A prévia copia as letras, os ícones e as cores RGB565, mas não o brilho, o ângulo nem a
  nitidez do painel. Cantos redondos podem diferir em 1 px.
- Animação: mostre 3 ou 4 quadros e descreva o tempo em ms.
- Quebrar uma regra do CLAUDE.md é permitido **como proposta**, dizendo qual regra e por quê.

## Manter esta skill em dia
Quando o mantenedor aprovar algo que muda o padrão (cor, peça, medida, tecla), atualize na mesma
tarefa o `CLAUDE.md`, o `references/padroes.md` e a peça do gerador. Senão a próxima conversa
desenha o visual antigo.

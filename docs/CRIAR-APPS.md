# Criar apps para o Aurium

[Início](../README.md) · [Instalar](INSTALAR.md) · [Usar](USAR.md) · **Criar apps**

Um app do Aurium é uma pasta com um arquivo de código e uma ficha. Ele abre numa janela, com Minimizar e Fechar, e não mexe no resto do aparelho: se der errado, só ele para.

## Qual caminho escolher

| Você quer | Use |
|---|---|
| Fazer um app ou jogo do Aurium | [Lua](#lua) |
| Pedir para uma IA fazer | [Lua com uma IA](#com-uma-ia-vibe-coding) |
| Montar com blocos, ou aproveitar um projeto do UIFlow2 | [Python](#python-uiflow2) |
| Mudar o sistema (telas, Wi-Fi, drivers) | [C++](#c-o-próprio-sistema) |

**C++ não serve para fazer apps:** um programa em C++ do Cardputer é gravado no lugar do sistema inteiro.

## Preparar o aparelho

Ligue o **modo desenvolvedor** em Configurações → Personalizar, com uma conta de administrador. Ele deixa o seu aparelho abrir apps que não vieram da loja. Desligado, esses apps somem da lista e voltam quando você liga de novo.

No computador, você precisa do Python 3, do código do Aurium e de uma biblioteca:

```powershell
git clone https://github.com/roothubsoftwares/Aurium.git
cd Aurium
pip install pyserial
```

## Lua

### 1. Crie a pasta

Em `exemplos`, crie `contador` com dois arquivos.

`manifest.json`, a ficha do app:

```json
{
  "id": "contador",
  "nome": { "pt": "Contador", "en": "Counter", "es": "Contador" },
  "versao": "1.0.0",
  "autor": "Seu nome",
  "permissoes": [],
  "idiomas": ["pt", "en", "es"],
  "memoria_kb": 30,
  "cor": "#379DF1"
}
```

`main.lua`, o código:

```lua
local n = 0

function on_draw()
  ui.limpar()
  ui.texto(120, 35, tostring(n), { tamanho = 40, alinha = "centro" })
  ui.texto(120, 90, "Enter soma, Del zera", { alinha = "centro" })
end

function on_key(t)
  if t.tecla == "enter" then n = n + 1
  elseif t.tecla == "del" then n = 0
  else return end
  on_draw()
end

function on_suspend()        -- a pessoa minimizou
  return { n = n }, "Em " .. n
end

function on_resume(estado)   -- a pessoa voltou
  n = estado.n or 0
end
```

### 2. Mande para o Cardputer

Com o cabo USB conectado e uma conta aberta (troque `COM3` pela sua porta):

```powershell
python firmware/tools/aurium_push.py exemplos/contador COM3
```

O app aparece no **Lançador → Apps**. Se não aparecer, saia da conta e entre de novo. Mudou o código? Rode o comando outra vez e reabra o app.

### 3. Siga em frente

- [API completa](api-apps.md): desenho, teclado, som, arquivos, infravermelho, janela pronta.
- [`exemplos/dado`](../exemplos/dado): textos por idioma, animação e ajuda.
- [`exemplos/pasta`](../exemplos/pasta): a janela de arquivos do sistema dentro do seu app.
- [Jogos da Aurium Store](https://github.com/roothubsoftwares/AuriumStore/tree/main/oficiais): código completo, com licença MIT.

**Limites:** a área do app tem 240×120 pontos, e tudo o que ele guarda na memória precisa caber em 120 KB. Apps ainda não acessam a internet.

## Com uma IA (vibe coding)

Copie o texto abaixo no Claude, no ChatGPT ou em outra IA e troque a última linha pela sua ideia. Se ela não abrir links, anexe o arquivo [`api-apps.md`](api-apps.md).

```text
Quero um app em Lua 5.4 para o Aurium OS, o sistema do M5Stack Cardputer.

Leia antes:
- API: https://raw.githubusercontent.com/roothubsoftwares/Aurium/main/docs/api-apps.md
- Exemplo: https://raw.githubusercontent.com/roothubsoftwares/Aurium/main/exemplos/dado/main.lua
- Ficha do exemplo: https://raw.githubusercontent.com/roothubsoftwares/Aurium/main/exemplos/dado/manifest.json

Regras:
- Use só as funções da API. Não existem io, os, require, load nem internet.
- A área é de 240x120 pontos, numa tela de 25 mm de largura. Texto de 12 ou maior, pouca coisa por tela.
- Só há teclado: sem mouse e sem toque. Mostre sempre o que está selecionado.
- As setas chegam em on_key como "cima", "baixo", "esquerda" e "direita". Se usar "cima", devolva true.
- Não use a tecla Opt: ela é do sistema.
- O app inteiro cabe em 120 KB de memória. Não crie tabelas grandes nem junte textos a cada quadro.
- Nada de laço infinito: use on_tick para animar.
- Guarde o estado em on_suspend e recupere em on_resume.
- Use as cores de ui.cores, para funcionar no tema claro e no escuro.

Entregue os arquivos manifest.json e main.lua completos.

O app: um cronômetro de estudo que toca um som a cada 25 minutos.
```

Depois, salve os dois arquivos numa pasta com o mesmo nome do `id` e [mande para o Cardputer](#2-mande-para-o-cardputer). Quando der erro, o aparelho mostra a linha e o motivo: copie a mensagem para a IA e peça a correção.

Leia o código antes de instalar. O sistema impede o app de sair da área dele, mas não garante que ele faça o que você pediu.

Quem usa o **Claude Code** pode abrir a pasta do projeto direto: o [`CLAUDE.md`](../CLAUDE.md) já traz as regras, e ele consegue mandar o app pelo cabo.

## Python (UIFlow2)

O Aurium abre projetos simples feitos no [UIFlow2](https://uiflow2.m5stack.com), o site de blocos e Python da M5Stack.

1. No site, abra a aba **Python** (`</>`) e copie o código.
2. Cole no Bloco de Notas e salve com o nome do app, como `Contador.py`.
3. Ponha o arquivo na pasta `instalar` do cartão SD.
4. No Cardputer, abra o **Instalador de pacotes** e escolha o arquivo.

Funcionam textos, desenhos, som e teclado. Wi-Fi, sensores, porta Grove, imagens e arquivos ainda não; o Instalador avisa antes. O arquivo `.m5f2` do site não serve, porque só guarda os blocos. A lista completa está em [Projetos do UIFlow2](apps-uiflow.md).

## C++: o próprio sistema

O sistema fica em `firmware/src` e compila com o PlatformIO, como em [Instalar](INSTALAR.md).

```
firmware/src/hal/    tela, teclado, cartão, som
firmware/src/core/   contas, Wi-Fi, Bluetooth, loja, atualização
firmware/src/ui/     telas e apps do sistema
firmware/src/app/    motores de Lua e de Python
```

O recurso mais disputado é a memória: são 512 KB, sem expansão, e não há cópia da tela na RAM. As regras de memória e o desenho de cada tela estão no [`CLAUDE.md`](../CLAUDE.md). O sistema é GPLv3: quem distribui uma versão modificada precisa abrir o código e usar outro nome.

## Compartilhar o seu app

- **Com alguém:** gere um pacote `.aup` com a [ferramenta da Aurium Store](https://github.com/roothubsoftwares/AuriumStore#criar-um-pacote). A pessoa copia o arquivo para a pasta `instalar` do cartão. Sem a assinatura da loja, o Instalador pergunta se ela quer ligar o modo desenvolvedor e continua (só numa conta de administrador).
- **Na loja:** apps de outras pessoas [ainda não estão abertos](https://github.com/roothubsoftwares/AuriumStore/blob/main/terceiros/README.md).
- **Licença:** um app só em Lua pode ter a licença que você quiser ([exceção](licenca/EXCECAO-APPS.md)).

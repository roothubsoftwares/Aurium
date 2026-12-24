<p align="center"><img src="docs/imagens/capa.png" alt="aurium: um sistema operacional para o M5Stack Cardputer" width="100%"></p>

<p align="center">
  <b>Português</b> · <a href="README.en.md">English</a><br><br>
  <a href="docs/INSTALAR.md">Instalar</a> ·
  <a href="docs/USAR.md">Usar</a> ·
  <a href="docs/CRIAR-APPS.md">Criar apps</a> ·
  <a href="https://github.com/roothubsoftwares/AuriumStore">Aurium Store</a> ·
  <a href="https://github.com/roothubsoftwares/AuriumRemote">Aurium Remote</a>
</p>

# Aurium OS

Um sistema operacional para o **M5Stack Cardputer**, o computador de bolso com teclado, tela e Wi-Fi.

Quem compra um Cardputer costuma gravar um programa por vez nele: um jogo, uma ferramenta, um teste. O Aurium fica no aparelho e abre os programas como um celular faz, com área de trabalho, contas, configurações e uma loja de apps. Ele serve para duas coisas:

- **Usar.** O Cardputer vira útil no dia em que chega: teclado e mouse do computador, controle remoto de TV e ar-condicionado, mensagens do celular, arquivos, jogos.
- **Criar.** É uma base para testar suas ideias. Você escreve um app em **Lua** ou **Python** (ou pede para uma IA escrever), manda para o aparelho e ele abre numa janela, sem apagar o resto.

> **Fase de testes (0.0.13).** O sistema é desenvolvido e testado no Cardputer clássico. Ainda não há um arquivo pronto para baixar: por enquanto a instalação é [compilando o código](docs/INSTALAR.md). O Cardputer-Adv está previsto, mas ainda não foi testado.

## Como ele é

| | |
|:---:|:---:|
| ![Área de trabalho](docs/imagens/area-de-trabalho.png) | ![Lançador](docs/imagens/lancador.png) |
| **Área de trabalho**, com os apps que você escolher | **Lançador**, com um toque no Opt |
| ![Aurium Remote](docs/imagens/aurium-remote.png) | ![Mensagens](docs/imagens/mensagens.png) |
| **Aurium Remote**, para usar com o computador | **Mensagens** do celular, com resposta pelo teclado |
| ![Arquivos](docs/imagens/arquivos.png) | ![Status](docs/imagens/status.png) |
| **Arquivos**, na memória interna e no cartão SD | **Status**, com Wi-Fi, volume e brilho |

<sub>Prévias feitas no computador com os desenhos e as fontes do sistema, ampliadas 3 vezes. A tela tem 240×135 pontos.</sub>

## O que dá para fazer

- **Teclado e mouse do computador**, pelo cabo USB (nada para instalar no PC) ou pela internet.
- **Ver a tela do PC no Cardputer, e o Cardputer no PC**, com o [Aurium Remote](https://github.com/roothubsoftwares/AuriumRemote).
- **Cartão SD como pendrive**, sem tirar o cartão.
- **Baixar apps** da [Aurium Store](https://github.com/roothubsoftwares/AuriumStore): controle remoto universal e jogos, por enquanto.
- **Receber as notificações do celular** Android e responder às mensagens (com o app gratuito Gadgetbridge).
- **Várias contas**, cada uma com senha, documentos e aparência próprios.
- **Terminal** com comandos no estilo do Linux.
- Tudo em **português, inglês e espanhol**, e o básico funciona sem internet e sem cartão.

### Em que pé está

| Situação | O quê |
|---|---|
| Testado no Cardputer clássico | instalação, contas e bloqueio, área de trabalho, configurações, arquivos, Terminal, loja, apps em Lua e Python, acesso remoto pela internet, notificações do Android |
| Programado, com testes em andamento | respostas às mensagens, teclado, mouse e pendrive pelo cabo, controle remoto com aparelhos reais, atualização do sistema pelo cartão |
| Ainda não existe | versão pronta para baixar, Cardputer-Adv testado, iPhone, editor de texto e gravador, apps com acesso à internet |

O detalhe, com medições e pendências, está em [`docs/ANDAMENTO.md`](docs/ANDAMENTO.md).

## Instalar

Você precisa de um computador com Windows, um cabo USB-C **de dados** e alguns minutos. Instalar substitui o programa que está no Cardputer.

```powershell
pip install platformio
git clone https://github.com/roothubsoftwares/Aurium.git
cd Aurium\firmware
python -m platformio run -e recuperacao
python -m platformio run -e cardputer -t upload --upload-port COM3
```

Troque `COM3` pela porta do seu aparelho. O passo a passo, com o que fazer se algo der errado, como voltar ao programa original e como será a instalação pelo navegador, está em **[Instalar](docs/INSTALAR.md)**.

## Criar um app

| Linguagem | Serve para | Como chega ao aparelho |
|---|---|---|
| **Lua** | apps e jogos do Aurium, com acesso à janela, ao teclado, ao som, aos arquivos do app e ao infravermelho | pelo cabo USB ou num pacote `.aup` |
| **Python** (MicroPython) | projetos do [UIFlow2](https://uiflow2.m5stack.com), o site da M5Stack | um arquivo `.py` no cartão SD |
| **C++** | mudar o próprio sistema | compilando e gravando o firmware |

Um app inteiro em Lua cabe nisto:

```lua
local n = 0

function on_draw()
  ui.limpar()
  ui.texto(120, 45, "Enter: " .. n, { tamanho = 18, alinha = "centro" })
end

function on_key(t)
  if t.tecla == "enter" then n = n + 1; on_draw() end
end
```

Não sabe programar? O guia **[Criar apps](docs/CRIAR-APPS.md)** traz um texto pronto para você colar numa IA, com as regras do Aurium, e mostra como pôr o resultado no Cardputer.

## Os três projetos

| Repositório | O que é |
|---|---|
| **Aurium** (este) | o sistema que roda no Cardputer |
| [**AuriumStore**](https://github.com/roothubsoftwares/AuriumStore) | a loja: código dos apps oficiais, catálogo e ferramenta de empacotar |
| [**AuriumRemote**](https://github.com/roothubsoftwares/AuriumRemote) | o programa do Windows e o servidor do acesso remoto |

## Pastas deste repositório

```
firmware/     o sistema em C++ (PlatformIO), com os motores de Lua e de MicroPython
exemplos/     apps de exemplo em Lua e Python
docs/         guias, API dos apps e textos de licença
img/          imagens de origem
pacotes/      idiomas e papéis de parede que o aparelho baixa
poc/          testes que decidiram o desenho do sistema
```

As decisões do projeto, tela por tela, estão no [`CLAUDE.md`](CLAUDE.md), que também orienta o Claude Code, usado no desenvolvimento.

## Segurança

- Apps rodam isolados: sem acesso aos arquivos de outros apps, com limite de memória, e só os assinados abrem fora do modo desenvolvedor.
- Todo acesso remoto pede um **Sim** na tela do Cardputer, a não ser de um computador que você marcou como seguro.
- O acesso remoto **não tem criptografia de ponta a ponta**: o servidor intermediário consegue ver a tela e as teclas. Não o use para senhas ou dados sigilosos.
- O cartão SD não é criptografado, e a memória do aparelho pode ser lida por quem o tiver na mão com um cabo.
- Nesta fase os pacotes são assinados com uma **chave de teste**.

## Licença

- **Sistema:** [GNU GPL versão 3 ou posterior](LICENSE).
- **Exceção para apps:** apps escritos só em Lua, que usam apenas a API pública, podem ter a licença que o autor quiser, inclusive fechada. Ver [`EXCEPTION-APPS.md`](docs/licenca/EXCEPTION-APPS.md) (referência, em inglês) e a [tradução](docs/licenca/EXCECAO-APPS.md). Não vale para módulos em C ou C++.
- **Exemplos** (`exemplos/`): MIT.
- **De terceiros:** Lua 5.4.7 ([MIT](firmware/lib/lua/LICENSE)); MicroPython 1.26.1 (MIT); fontes Roboto e Poppins ([OFL](firmware/fontes/OFL.txt), [OFL](firmware/fontes/OFL-Poppins.txt)) e Ubuntu Mono ([UFL](firmware/fontes/UFL.txt)); M5Cardputer e ArduinoJson (MIT) e NimBLE-Arduino (Apache 2.0), baixadas pelo PlatformIO.

"Aurium OS" é uma marca do projeto. Versões modificadas devem usar outro nome. O Aurium é independente e não é um produto da M5Stack.

## Contribuir

Achou um erro ou teve uma ideia? Abra uma [issue](https://github.com/roothubsoftwares/Aurium/issues). Código chega por fork e pull request, com o acordo de contribuição ([CLA](docs/licenca/CLA.md), [tradução](docs/licenca/CLA-pt.md)).

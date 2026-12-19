# Aurium OS

Sistema operacional para o **M5Stack Cardputer**, com apps em Lua instaláveis e assinados digitalmente.

O Cardputer normalmente roda um firmware de cada vez. O Aurium faz dele uma plataforma: qualquer pessoa pode escrever apps seguindo a documentação pública. O foco são apps que **complementam o celular**, aproveitando o que o Cardputer faz melhor: teclado físico, USB HID, infravermelho, porta Grove, uso offline e ficar fixo num lugar.

> **Estado: pré-alfa (0.0.6).** Ainda em desenvolvimento e sem versão para o público. Ainda faltam a assinatura dos pacotes, a loja, o Bluetooth e os apps nativos de arquivos, texto e gravação.

## Aparelhos

| Modelo | Situação |
|---|---|
| Cardputer clássico (v1.1, StampS3) | é o aparelho dos testes |
| Cardputer-Adv | previsto; as diferenças entre os dois ficam isoladas na camada de hardware |

ESP32-S3, 512 KB de SRAM (sem PSRAM), 8 MB de flash, tela de 240×135 e microSD.

## O que já funciona

- Tela de carregamento, login com várias contas (senha opcional, guardada como hash com salt na NVS), tela de bloqueio e menu de energia (Dormir e Desligar).
- Primeira inicialização: idioma, Wi-Fi, conta, senha, fuso horário (sugerido pela rede), nome do aparelho e download de pacotes conferidos por SHA-256.
- Área de trabalho em grade de ícones, barra superior com apps abertos e status, e a grade com todos os apps.
- Configurações.
- Português, inglês e espanhol, e pacotes de idioma extras no SD.
- Apps em Lua 5.4 numa sandbox:
  - limite de memória por app, com uma tela azul quando ele passa do limite;
  - suspensão do estado em JSON;
  - Visão de tarefas (Opt + Espaço) e Alt + Tab;
  - ajuda de cada app (Opt + I).
- Aurium Remote: acesso ao aparelho pela internet (e do aparelho a um PC), sempre com aprovação no aparelho.
- Um shell pela serial USB, para enviar apps durante o desenvolvimento.

O andamento detalhado, com medições e pendências, está em [`docs/ANDAMENTO.md`](docs/ANDAMENTO.md).

## Como compilar e gravar

São necessários o Python 3 e o [PlatformIO](https://platformio.org/).

```powershell
cd firmware
python -m platformio run -t upload
```

A porta configurada em `firmware/platformio.ini` é a `COM5`. Se o aparelho não entrar em modo de gravação, segure o botão **G0** ao ligar o cabo USB.

### Enviar um app de exemplo

Ligue o modo desenvolvedor no aparelho, em Configurações → Sistema, e rode:

```powershell
python firmware/tools/aurium_push.py exemplos/dado COM5
```

A API dos apps está documentada em [`docs/api-apps.md`](docs/api-apps.md).

## Pastas

```
firmware/   núcleo em C++ (PlatformIO); src/, lib/ (Lua), fontes/, tools/
exemplos/   apps de exemplo em Lua
docs/       documentação da API e textos de licença
img/        imagens de origem (wallpapers e ícones do setup)
poc/        provas de conceito (medição de RAM do Bluetooth, notificações)
```

O documento de projeto, com as decisões tomadas e as que ainda estão em aberto, é o [`CLAUDE.md`](CLAUDE.md).

## Licença

- **Sistema:** [GNU GPL versão 3 ou posterior](LICENSE).
- **Exceção para apps:** apps escritos só em Lua, que usam apenas a API pública, podem ter a licença que o autor quiser, inclusive fechada. Ver [`docs/licenca/EXCEPTION-APPS.md`](docs/licenca/EXCEPTION-APPS.md) (texto de referência, em inglês) e a [tradução](docs/licenca/EXCECAO-APPS.md). A exceção não vale para módulos nativos em C ou C++.
- **Exemplos e modelos de app** (`exemplos/`): MIT.
- **Componentes de terceiros:**
  - Lua 5.4.7: MIT, em [`firmware/lib/lua/LICENSE`](firmware/lib/lua/LICENSE);
  - fontes Roboto e Poppins: SIL Open Font License, em [`firmware/fontes/OFL.txt`](firmware/fontes/OFL.txt) e [`OFL-Poppins.txt`](firmware/fontes/OFL-Poppins.txt);
  - bibliotecas M5Cardputer e ArduinoJson: MIT, baixadas pelo PlatformIO.

## Marca

"Aurium OS" é uma marca do projeto. Forks e versões modificadas devem usar outro nome.

## Contribuir

Contribuições chegam por fork e pull request. Para aceitar uma contribuição, é preciso assinar o acordo de licença do contribuidor (CLA): [`docs/licenca/CLA.md`](docs/licenca/CLA.md), com uma [tradução](docs/licenca/CLA-pt.md).

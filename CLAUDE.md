# CLAUDE.md — Aurium OS (rascunho v0.8)

> Documento-guia para o Claude Code. Rascunho em evolução: as seções marcadas **[ABERTO]** ainda não foram decididas.

## 1. Visão

**Aurium OS**: sistema operacional embarcado para o M5Stack Cardputer, com apps instaláveis de uma loja online e assinados digitalmente.
O foco são apps que **complementam o celular**: coisas que o Cardputer faz melhor (teclado físico, USB HID, IR, porta Grove, uso offline, ficar fixo num lugar) e não uma cópia do celular.

Objetivo de plataforma ("a Apple do M5"): hoje cada Cardputer roda um firmware só. O Aurium transforma o aparelho numa plataforma onde **qualquer pessoa escreve apps** seguindo uma documentação pública, e o sistema, as regras, as ferramentas e a loja oficial são do projeto.

## 2. Hardware alvo (não mudar sem confirmar)

- Suportar **Cardputer clássico (v1.1, StampS3)** e **Cardputer-Adv** desde o início, com as diferenças isoladas na HAL. O aparelho do desenvolvedor é o **clássico**; o clássico está saindo de linha e o Adv é o que vende hoje.
- Specs abaixo são do clássico (confirmar as do Adv antes de usar recursos dele):
- MCU: ESP32-S3, **512 KB de SRAM, sem PSRAM**, 8 MB de flash.
- Tela: 240×135, controlador ST7789 (tem GRAM própria).
- Armazenamento: microSD de 16 GB (FAT32).
- Rádios nativos: só Wi-Fi e Bluetooth. LoRa só com módulo externo na porta Grove (Unit LoRaWAN 915, futuro).
- Teclado físico com Fn, Shift, Ctrl, Opt, Alt e Tab.

## 3. Fluxo de trabalho do Claude Code

- Toolchain: **PlatformIO** (já configurado pelo usuário). Não usar UIFlow2.
- O Cardputer fica plugado por USB no PC durante o desenvolvimento.
- Loop autônomo: compilar → gravar → ler o log da serial → corrigir → repetir.
- O Claude Code **não enxerga a tela nem aperta teclas**. Quando o resultado depender disso, pedir ao usuário para olhar e descrever, com uma pergunta objetiva.
- Todo build deve imprimir na serial: heap livre, maior bloco livre e a menor marca de heap (ver seção 6).
- **Andamento:** o que já existe, as medições e as pendências ficam em `docs/ANDAMENTO.md`. Atualizar esse arquivo ao terminar uma etapa.
- **Aurium Remote: acesso ao aparelho pela internet, estilo AnyDesk** (2026-12-19; antes chamado M5Remote, nome que ficou só no repositório `roothubsoftwares/AuriumRemote` e no código do firmware (`m5remote.*`); substitui o espelho da rede local, que saiu). Cada instalação tem um **ID de 9 dígitos** (NVS `remote`, com um segredo que prende o ID ao aparelho; o `fabrica` apaga). O app nativo **Aurium Remote** mostra o ID e só fica conectado ao servidor enquanto está aberto ou com uma sessão ativa (o TLS custa ~45 KB). Todo pedido de acesso passa por um **pop-up de Decisão** no aparelho. O servidor é um Cloudflare Worker com um Durable Object (`servidor/` do repositório M5Remote, fora do Aurium); a ligação é `wss://`, com as raízes GTS R1/R4 e ISRG X1/X2 gravadas no firmware (`firmware/src/core/m5remote.cpp`). A tela vai em faixas de 8 linhas que mudaram (crua ou RLE), uma mensagem WebSocket fragmentada por volta; as teclas do PC entram na matriz (`teclado::remota`), com o mesmo mapa de antes (setas = Fn + ; . , /, Esc = Fn + `, F1 = Fn, Alt esquerdo ou F2 = Opt, F3 = Alt). No PC: `python aurium_remote.py` (repositório `roothubsoftwares/AuriumRemote`; `firmware/tools/m5remote/` fica no `.gitignore`). Serial (modo desenvolvedor): `remote on|off|aceitar|recusar|fim` e `remote servidor <host:porta> ws` (teste com o `wrangler dev`; `padrao` volta). Servidor: `https://aurium-remote.roothubsoftwares.workers.dev` (conta Cloudflare do projeto, plano grátis). **O M5 acessando o PC** (2026-12-19): "Acessar um PC" no app pede o ID do PC; o PC aceita numa janela dele, mostra um aviso vermelho "Controlado por…" com Encerrar e manda a tela em JPEG de 240x135 (~5 KB; um quadro por vez, o próximo só depois do "desenhei" do M5; buffer de 32 KB só na sessão). No M5, tela cheia; toque no Opt troca mouse/teclado; no mouse, `; . , /` movem o ponteiro (acelera segurando), Enter clica, segurar Enter = botão direito, Espaço = duplo clique, G segura o botão, W/S rolam, = e - dão zoom (1x a 8x em volta do ponteiro); Opt + Q encerra, Opt + I mostra os controles. **Na mesma rede e no cabo** (2026-12-20): com o app aberto e pronto, o aparelho manda a cada 2 s um broadcast UDP (porta 41930, só envio, nada escuta) com o ID e o nome; o PC da mesma rede mostra "Na sua rede" e pergunta se quer conectar (o pedido segue pelo servidor e pelo pop-up de Decisão). Os PCs que já se conectaram (nos dois sentidos, até 5, NVS `remote`/`pcs`) aparecem embaixo da caixa em "Acessar um PC"; Del tira da lista. Um Cardputer no cabo USB que não responde ao shell mas responde à ROM (modo de gravar) faz o PC perguntar "Deseja ligar o M5?" e resetar pelo esptool. **Minimiza sozinho** (2026-12-21): quando um PC começa a acessar o M5, o app se minimiza (fica nos abertos, com "Acessado por…"); quando o M5 acessa o PC, a janela do Aurium Remote no PC se minimiza e só o aviso vermelho fica. O app ganhou Minimizar e Fechar na barra (Tab passa por eles; Opt + H e Opt + Q). **O M5 como teclado e mouse do PC** (2026-12-21; `ui/remote_controle.cpp`): depois de escolher o PC, o app pergunta "Acessar a tela do PC" (como acima) ou "Controlar mouse e teclado". Neste, o PC não manda a tela nem troca de resolução. Um desenho (`img/keyboard.svg` 70x51 em x 85, y 50; `img/mouse.svg` 44x63 em x 98, y 44) mostra o que está apertado: qualquer tecla acende uma teclinha qualquer, só o Espaço acende a barra; no mouse, os botões, a rodinha e setas de direção (o eixo menor só conta acima de 20% do movimento). Cor: a de destaque; o apertado é a mesma cor 27% mais perto do branco em HSL (`#008EB5` vira `#0FCBFF`), ou mais escura se não der contraste; cor que some no fundo vira `#505050` (escuro: `#808080`). Embaixo, a conexão pela ida e volta a cada 2 s: estável (verde, até 500 ms), instável (amarelo, até 1 s), ruim ou sem resposta (vermelho); pelo servidor, uma rede boa dá ~300 a 360 ms. Toque no Opt troca teclado/mouse; no mouse, `; . , /` movem (duas juntas = diagonal), A ou Enter = esquerdo, D = direito, E = rodinha (segurar a tecla segura o botão), W/S rolam, Espaço = duplo clique, G prende o esquerdo; Opt + H minimiza sem encerrar. Ao acessar a tela do PC, ele passa para 1280x720 (temporário, `CDS_FULLSCREEN`), o zoom começa em 4x com o ponteiro no meio, e a tela volta no fim, na queda ou após 1 min sem resposta. **Central no PC, estilo iTunes** (2026-12-22): com um Cardputer no cabo ou na mesma rede, o programa abre no **Início** (aparelho, versão, bateria, espaço do C: e do D:) com a **Loja de apps**, a **Atualização** e o **Acesso remoto** (a tela de antes, que continua sendo a primeira quando não há nenhum por perto). No aparelho é o *modo central* (`core/central.*`): a mesma ligação local e a mesma chave do Remote, sem tela nem teclas. **Toda instalação pede o Sim num pop-up de Decisão no aparelho**, com uma conta de administrador aberta e desbloqueada, e passa por `aup` e `ota` como as outras. O sistema novo passa pelo cartão SD e é gravado pela recuperação (9.11); sem o cartão, com ele como pendrive ou com menos de 5 MB livres, o aparelho recusa logo no pedido. O PC também confere as assinaturas e recusa um catálogo de série menor. **Registros** (2026-12-24) [falta aprovar]: com o modo desenvolvedor ligado no aparelho, o menu do programa do PC ganha a guia Registros, que lê o registro de uso e de travamentos (9.12) pelo cabo ou pela mesma rede (`{"t":"log"}` em `core/central.h`; `pc/registros.py`): lista do mais novo para o mais antigo, problemas em vermelho e laranja, Só problemas, busca, linha inteira embaixo e Salvar para o Excel. Lê sozinha a cada 15 s com a guia aberta, só o que é novo. Com o modo desligado, o aparelho recusa. **Computadores seguros** (2026-12-23): depois do Sim, um segundo pop-up pergunta se o PC é seguro; só então ele recebe a chave e passa a entrar sem perguntar, pela rede local, pelo cabo ou **pela internet**, mesmo com o app fechado. Com um PC seguro na lista, o aparelho fica **sempre ligado ao servidor** quando há Wi-Fi (~45 KB de RAM; decisão do mantenedor, sabendo que um app grande pode não abrir). Pela internet, o PC prova a chave num desafio ('N' e 'H', em `m5remote.h`) antes de ver a tela. Um PC que não é seguro só é ouvido com o app aberto. A Loja, o clima e a atualização soltam essa ligação quando falta RAM (`m5remote::liberarMemoria`), e abrir um app com a RAM apertada também (`soltarParada`); ela volta sozinha. [ABERTO: publicar as versões assinadas do sistema; o PC procura `sistema/aurium.bin.sig` no AuriumStore e o `aurium.bin` no Release `sistema-<versão>`.] [ABERTO: trocar pelo `aurium.roothub.com.br`; criptografia de ponta a ponta (hoje o servidor vê a tela e as teclas).]

### Telas do Aurium Remote e o cabo USB (2026-12-23) [proposta B escolhida pelo mantenedor; falta aprovar no aparelho]

Vale por cima do que o parágrafo do Aurium Remote acima diz sobre as telas do app. Desenhos: `docs/propostas/remote_telas.py`. Código: `ui/app_remote.cpp`, `ui/remote_controle.cpp`, `ui/usb_pendrive.cpp`, `core/usb_modo.*`.

**Tela inicial** (barra com Minimizar e Fechar, sem cabeçalho)

| Elemento | Geometria | Cor |
|---|---|---|
| "Seu ID" ("Your ID", "Tu ID") | Roboto 12, centro em x = 120, topo em y = 19 | apagado |
| O ID | Roboto 22, centro em x = 120, topo em y = 31 | destaque |
| Situação | bolinha de 5 px (centro em y = 64) e Roboto 12, topo em y = 57, os dois centrados | bolinha verde `#33CC33`, amarela ou vermelha; texto do tema |
| Linha | x 12 a 227, y = 76 | linha do tema |
| Três ações | ícones de 24, 26 e 24 px, centros em x 60, 120 e 180, y = 94 | em foco, destaque com a seta antes; indisponível, cor do trilho |
| Nome da ação em foco | Roboto Medium 12, centro em x = 120, topo em y = 112 | texto do tema |

- **As ações:** Ver a tela de um PC; Teclado e mouse; Cartão como pendrive. **Teclado e mouse usa o cabo** se ele estiver num computador; senão, a internet. O nome diz qual ("· pelo cabo", "· pela internet") ou o que falta ("Ligue o cabo USB num computador", "Conecte o Wi-Fi primeiro").
- **Teclas:** ← / → e Tab andam; ↑ vai ao Minimizar e ao Fechar; Enter abre; Esc e Del fecham. O foco começa em Teclado e mouse com o cabo ligado, e em Ver a tela sem ele.
- **Com um PC acessando** ("Acessado por") ou **esperando o PC aceitar:** o texto pequeno em y = 32, o nome do PC em Roboto 22 em y = 45 e um botão (Encerrar ou Cancelar) em y = 88, tudo centrado.
- **Escolher o PC:** cabeçalho com o nome da ação (linha em y = 30) e 4 linhas de 20 px a partir de y = 35: "Digitar um ID" e os PCs que já se conectaram, com um cadeado nos seguros e o ID à direita. Digitar um número já abre a caixa do ID. Del esquece.

**Teclado e mouse** (pela internet ou pelo cabo): duas abas, Teclado e Mouse, em Roboto 12 (a que vale em Roboto Medium 12), centros em x 60 e 180, topo em y = 16, com um traço de 120×2 em y = 31. Desenho do teclado em y = 48 e do mouse em y = 43. Rodapé em y = 117: a conexão à esquerda e "Opt + I: ajuda" à direita.

**Teclado e mouse pelo cabo USB**
- O aparelho vira um teclado e um mouse comuns: nada para instalar no computador. **Opt + M** troca, **Opt + X** sai, e minimizar também desliga o modo.
- O computador recebe a posição da tecla, então os símbolos dependem do idioma de teclado que está nele. O rodapé mostra o idioma usado ("Cabo USB · Português") e **Opt + K** troca entre Português (ABNT2), English (US) e Español. Começa no idioma do sistema e a escolha fica na conta (`teclado_pc`). Só saem caracteres sem acento.

**Cartão como pendrive** (também em Configurações → Armazenamento → Armazenamento USB)
- **Só administrador**, sempre com o pop-up de Decisão "O computador vai poder ver e apagar tudo o que está no cartão, de todas as contas", com o Não em vermelho.
- A tela diz se está esperando, em uso ou se já pode tirar o cabo (o computador usou Ejetar). **Terminar** sem ejetar pergunta antes. Enquanto o computador usa o cartão, a tela não apaga nem bloqueia; o Opt + L devolve o cartão e depois bloqueia.
- O sistema fica sem o cartão até o fim (`hal::sdMontado()` falso).

**Como funciona:** o ESP32-S3 divide o USB entre a serial e o TinyUSB. Ligar um destes modos **tira a COM do computador** (sem gravar o firmware, sem shell, sem Aurium Remote pelo cabo) e desligar devolve, sem reiniciar. O computador vê só o teclado ou só o disco, nunca os dois. Se o aparelho travar num deles, o boot seguinte devolve a serial (`usb_modo::aoIniciar`). [ABERTO: pedir números de USB próprios à Espressif antes de uma versão pública; os de hoje são os dos exemplos dela.]

### Aurium Remote no celular (Android) (2026-12-24) [layout escolhido pelo mantenedor em imagem; programado e testado no mesmo dia com o Cardputer clássico pela internet, em pé e deitado; falta testar pela mesma rede Wi-Fi e a aprovação do mantenedor]

App próprio para Android: o celular vê e controla o Cardputer, com o mesmo protocolo do PC. Desenhos: `docs/propostas/celular_*` (`celular_telas.py`, em dp, tela de 407x904). O código fica no repositório AuriumRemote, em `android/`. Java puro, sem bibliotecas, para Android 10 ou mais novo; `compilar.py` gera o `.apk` (ferramentas em `D:\AndroidFerramentas`) e `teste/` tem o Cardputer simulado.

- **Controle novo** (2026-12-24, pedido pelo mantenedor no lugar do "Aparelho inteiro", que ele não gostou) [falta aprovar no celular]. A roda de setas e o teclado valem em pé e deitado; **abrir o teclado nunca gira o celular**. Virar o celular troca o layout sem cair a sessão.

| Tela | Elemento | Geometria (dp) | Cor |
|---|---|---|---|
| Em pé | nome do aparelho e **Encerrar** | faixa de 52 em cima | bolinha `#5ED16C`; Encerrar `#FF8A8A` |
| Em pé | tela do Cardputer | largura toda (407x229), embaixo da faixa | — |
| Em pé | setas e **OK** | roda de raio até 140, no meio do espaço livre; OK com 41% do raio | `#2F343A`; OK `#1F7FD1` |
| Em pé | Voltar, Lançador, Tarefas; **Teclado** | três de 76 de altura; Teclado na largura toda, 60 de altura, embaixo | `#2F343A` |
| Em pé, teclado | Voltar, Lançador, Tarefas, Fechar; as teclas | botões de 60 de altura; 6 linhas de 58 (10 colunas) no lugar da roda | teclas `#2F343A` |
| Deitado | tela do Cardputer | altura toda, centrada, fundo preto, sem as barras do Android | — |
| Deitado | roda de setas | à esquerda, raio 104, por cima da tela | transparente (44%), contorno branco fino |
| Deitado | Encerrar, Voltar, Lançador, Tarefas, Teclado | coluna de 58x58 à direita | transparente |
| Deitado, teclado | tela | encolhe para o espaço em cima do teclado, com os botões dos dois lados | — |
| Deitado, teclado | teclas | 4 linhas de 14, na ordem do Cardputer, 52% da altura | teclas `#2F343A` |

- O teclado sobe em 220 ms. O gesto de voltar fecha o teclado; sem ele, pergunta antes de encerrar.
- **Teclas:** OK = Enter (segurar vale segurar); setas = Fn + `; . , /`; Voltar = Esc; Lançador = Opt; Tarefas = Opt + Tab. No teclado, tocar em Aa, Ctrl, Opt ou Alt prende (laranja) até a tecla seguinte, ou até outro toque. Cada tecla mostra em cima o que sai com o Aa.
- **Ver sem um Cardputer:** `am start -n br.com.roothub.auriumremote/.MainActivity --ez exemplo true`.
- **Conectar:** Início com o Cardputer da mesma rede (broadcast 41930) e o botão Conectar, Outros aparelhos e Digitar um ID; depois, "Aperte Sim no Cardputer". Fundo claro `#F7F7F7`.
- **Para o Cardputer, o celular é mais um computador** (`tipo` = `pc`): aparece na lista dele, vale o "Computador seguro?" e a mesma chave. O firmware não muda. A chave fica só na área privada do app.
- Só as teclas do Cardputer, sem acentos. O Cardputer não controla o celular, e o app não recebe as mensagens do WhatsApp (isso continua com o Gadgetbridge, 9.1).

## 4. Arquitetura

- **Núcleo em C++** sobre o FreeRTOS (que já vem no ESP-IDF/Arduino): HAL de tela, teclado, áudio, SD, Wi-Fi, BT, hora (NTP) e bateria.
- **Apps em Lua** rodando em sandbox. O núcleo expõe uma API (tela, teclado, som, arquivos, rede, notificações) e faz o trabalho pesado em C++ (decodificar áudio, gravar do mic, desenhar).
- **Apps em Python (projetos do UIFlow2)** (2026-12-22; testado no aparelho): um app com `main.py` no lugar do `main.lua` roda no **MicroPython 1.26.1** gravado no firmware, com a mesma janela (Minimizar e Fechar), assinatura e limite de 120 KB. O Lua continua sendo o motor principal da plataforma. **Tab** vai para a barra; minimizar fecha o programa, que **recomeça ao voltar**. O programa roda numa tarefa própria que se reveza com o sistema. O que funciona e o que falta: `docs/apps-uiflow.md`. **Instalar:** o Instalador, as pastas e o `install` abrem um `.py` com o código da aba Python do site (o nome do arquivo vira o nome do app; não assinado, então só no modo desenvolvedor); o `.m5f2` só tem os blocos e mostra um aviso. [ABERTO: converter os blocos do `.m5f2`; `.aup` com `main.py` na ferramenta da loja; Wi-Fi, sensores e Grove com permissão.]
- Cada app declara permissões no manifesto (`net`, `sd`, `docs`, `audio`, `mic`, `bt`, `ir`...). O sistema bloqueia o que não foi declarado.
- **Serviços do sistema** (barra superior, notificações, rede) não podem ser encerrados pelo usuário.

## 5. Interface do sistema

### Barra superior (estilo Android/iPhone) (layout novo de 2026-12-19, aprovado no aparelho)
- Faixa de **240×15** em cima, na **cor da barra** da conta: por padrão a **cor padrão** `#008EB5` (9.3; antes era branca). Texto e ícones (Wi-Fi, download, hora, Fn, Aa, Minimizar e Fechar) ficam em **branco ou preto, o que tiver mais contraste (WCAG)** com a cor da barra (2026-12-21). O contorno da bateria fica na cor da carga, ou na cor do texto se ela sumir na barra.
- Da esquerda para a direita:

  | Elemento | Geometria | Observação |
  |---|---|---|
  | **Launcher** | `img/Icon/launcher11.png` (11×11) em x 3, y 2 | Enter abre a grade de todos os apps |
  | **Apps abertos** | a partir de x = 20, 6 px entre eles; ícones pequenos de `img/Icon/` (`...9.png`, 9 a 13 px), centrados na altura | o app que está na tela tem uma **bolinha de 2×2** embaixo (y = 12). App sem ícone pequeno: quadrado 9×9 na cor dele |
  | Fn, Aa | Roboto 12, à esquerda da caixa de status | só quando ativos |
  | **Caixa de status** | da esquerda para a direita: bolinha verde, download, volume, Wi-Fi; 4 px entre eles | só os ativos (abaixo); o volume, sempre |
  | **Bateria** | corpo 24×11 em y = 2 com pino 2×5 à direita; contorno e carga na cor da faixa; dentro, branco | 0 a 20% `#FF3B3B`, até 50% `#FFC107`, acima `#39FF02` |
  | Porcentagem | **dentro** da bateria, Roboto Medium 8, preta | 9.3: desligada, só o desenho |
  | **Hora** | Roboto Medium 12, termina em x = 236, centrada na altura | segue 9.5 (24 h / 12 h, rede ou manual) |

- **Caixa de status:**
  - **Bolinha verde** `#99FF00` (5×5): aparece quando chega uma notificação; some quando as notificações são lidas ou limpas.
  - **Download** (`img/Icon/download.svg`, 11×11): só com atualização do sistema (9.11). Enter abre o **Aurium Update**. Substitui a bolinha amarela de antes.
  - **Volume** (`img/volume.svg`, 11×11; 2026-12-22): sempre aparece, à esquerda do Wi-Fi. Enter abre a tela **Volume** das Configurações.
  - **Wi-Fi** (`img/Icon/wifiBar.svg`, 11×11): só com o Wi-Fi conectado. Enter abre a tela **Wi-Fi** das Configurações.
  - Os SVGs viram máscaras de cobertura e são pintados na cor do texto da barra.
- **Foco:** o Launcher, os apps abertos e os itens da caixa de status **não usam o seletor ▶**: o item em foco ganha um **contorno de 1 px** na cor do texto da barra.
- Os ícones de `img/Icon/` têm transparência: a CLI grava RGB565 + alfa e o núcleo mistura com a cor da barra (ou o wallpaper) na hora.
- **Ícone de pause (⏸)** quando a música em segundo plano está pausada por falta de memória (ver 7, "Áudio em segundo plano"). Some quando a música volta. [ABERTO: lugar dele na barra nova.]
- **Teste:** `barra notif on|off` e `barra update on|off` no shell da serial ligam a bolinha e o download (as notificações e a procura de atualização ainda não existem).
- Tem um buffer próprio pequeno (só a faixa da barra).

### Teclado e navegação (sem mouse)
- **Não há suporte a mouse.** Todo o sistema é navegável pelo teclado.
- **Navegação por foco**: não há cursor de mouse. Sempre há um item destacado por uma **borda de seleção** (fina por padrão, grossa com acessibilidade; ver 9.7); as setas movem o destaque. Em campos de texto existe só o cursor de digitação.
- O teclado tem **um só comportamento**, sem troca automática de modo:
  - **Normal:** as teclas digitam o que está impresso nelas.
  - **Fn fixado:** um toque no Fn trava (como o Caps Lock); outro toque destrava. Ninguém precisa segurar o Fn. Com ele fixado, valem as funções do Fn, incluindo as setas: `;` cima, `.` baixo, `,` esquerda, `/` direita.
  - O estado do Fn **persiste ao trocar de tela e de app**: fixa uma vez para navegar e destrava para escrever.
  - **Exceção:** no setup, fora das caixas de texto, as setas, o Esc e o Del funcionam sem o Fn (seção 10, "Layout das telas do setup"). Na tela de bloqueio pós-login, `;` (ou `:`) funciona como ▲ mesmo sem o Fn (seção 5).
- **Caps Lock**: alterna maiúsculas/minúsculas; com ele ligado a barra mostra **Aa**.
- **Enter**: clique. **Segurar Enter (~0,6 s)** ou tecla **Opt**: "botão direito" (menu de opções do item). **Esc / Backspace**: voltar ou fechar menu. **Alt+Tab**: trocar de app.
- **Atalhos do sistema** (refeitos em 2026-12-22; **valem por cima de qualquer atalho antigo citado neste documento**: Opt + H, Opt + E e Opt + Esc **saíram**, e o Opt + Espaço mudou de função; em 2026-12-24 o Opt + Q voltou e o Opt + `,` saiu). Código: `firmware/src/ui/navegar.cpp`, um filtro só para o sistema inteiro.

  | Atalho | Ação |
  |---|---|
  | **Alt + Tab** | Alterna entre as janelas abertas |
  | **Opt** (toque) | Abre o **Lançador** (o menu da barra), em qualquer app |
  | **Opt + ▼** (`.`) | **Minimiza** o app. Numa caixa de texto, só com o Fn (Opt + Fn + `.`) |
  | **Opt + Q** | **Fecha** o app que está na tela, como o X da barra e sem perguntar, também numa caixa de texto. Na área de trabalho e na Visão de tarefas não faz nada |
  | **Opt + Tab** | **Visão de tarefas** |
  | **Opt + L** | Bloqueia a tela |
  | **Opt + S** | Configurações |
  | **Opt + I** | Ajuda |
  | **Opt + Del** | Gerenciador de tarefas (seção 8) |
  | **Opt + Espaço** | **Print da tela**: `prints/print-<data>-<hora>.bmp` nos Documentos da conta; a luz pisca |
  | **Opt + T** | Terminal |
  | **Opt + N** | Notificações (seção 5); com o aviso de uma mensagem na tela, ou até 6 s depois, a conversa (seção 11) |
  | **Opt + V**, **Opt + W**, **Opt + B** | Volume, Wi-Fi, Bluetooth |
  | **Ctrl + C, X, V** | Copiar, recortar, colar (caixas de texto, pastas, Terminal) |
  | **Ctrl + Z, Y** | Desfazer, refazer |
  | **Ctrl + A** | Selecionar tudo |

  - Nenhum vale na tela de bloqueio nem no login. Com um pop-up aberto, só o Opt + L e o print.
  - O Volume, o Wi-Fi e o Bluetooth abertos por atalho voltam para o app de origem ao fechar.
  - **Ctrl:** o texto copiado é um só para todo o sistema (até 127 bytes) e some ao sair da conta. **De uma senha não se copia nem se recorta.** Nas pastas, o Ctrl + Z desfaz até 8 operações enquanto a janela não for fechada; o que foi criado vai para a Lixeira, e "Excluir definitivo" não tem volta. No Terminal, o Ctrl + C sem seleção cancela a linha.
  - Letras valem em maiúscula ou minúscula.
  - O "botão direito" (menu de opções do item) agora é só **segurar o Enter**.
  - **Opt + qualquer tecla é reservado ao sistema**: os apps não recebem.
  - No Aurium Remote, **Opt + M** troca mouse e teclado e **Opt + X** encerra o acesso.
- **Barra superior dentro dos apps** (2026-12-22): ← / → e Tab andam pela barra inteira, como uma fila só (Lançador → apps abertos → Volume, Wi-Fi → Minimizar → Fechar), e o Enter abre o item.
- **Ajuda (Opt + I)** (decidido em 2026-12-17):
  - **Quem mostra é o sistema**, num visor de ajuda próprio, igual para todos os apps. O app não precisa programar nada, só trazer o texto.
  - O texto vem no pacote, em `ajuda/<idioma>.txt` (ver 12.2). Segue o idioma do app, cai para o inglês se faltar (9.6).
  - Abre **por cima do app**, sem suspendê-lo. O texto é lido do SD aos poucos, uma tela por vez: as setas rolam e **Esc / Del** volta ao app.
  - App sem arquivo de ajuda: o visor mostra nome, versão, autor e permissões (do manifesto) e o aviso "Este app não tem manual".
  - Fora de um app (área de trabalho), Opt + I mostra a **ajuda do sistema**, com a lista de atalhos.
  - **Layout** [proposta de 2026-12-19; ajustar se vier um protótipo]: no estilo da tela "Informação" das Configurações (9), com as cores do tema da conta e a barra superior. Título (o nome do app, ou "Ajuda do sistema") em Roboto 18, x = 10, topo em y = 20, cortado com "…". Texto em Roboto 12, x = 10, largura de 214 px, **6 linhas** de 14 px a partir de y = 46, quebrado por palavra. Barra de rolagem de 3 px em x = 230 (trilho `#C0C0C0` no tema claro, `#505050` no escuro; alça na cor do texto), só quando o texto não cabe numa tela.
  - **Teclas:** ↑ / ↓ rolam uma linha; ← / → (e Espaço) rolam uma tela; **Esc**, **Del** ou **Opt + I** de novo fecham. Outro atalho com Opt (ex.: Opt + H) fecha a ajuda e vale na hora.
  - **Leitura aos poucos:** ao abrir, o sistema passa pelo arquivo uma vez e guarda só onde cada linha começa (4 bytes por linha, até 1.500 linhas); cada tela relê do SD só as 6 linhas que aparecem.
  - O manual usa só os caracteres da fonte do aparelho: setas como `←` não existem na Roboto gravada (ASCII e Latin-1, mais • … −).
  - A ajuda do sistema lista também os atalhos que ainda não existem, marcados "(em breve)".
- **Visão de tarefas (Opt + Tab)**, inspirada no Win + Tab, mas com layout próprio para 240×135 (aprovado em 2026-12-17):
  - **Sem miniatura da tela dos apps:** não há framebuffer (seção 6), então o sistema não tem uma "foto" da tela de cada app. Cada app aparece como um **cartão** com:
    - o **ícone**;
    - o **nome**;
    - **uma linha de resumo** que o próprio app devolve no `on_suspend()` (ex.: "Editando notas.txt", "Rádio: Jovem Pan").
  - Cartões em fila horizontal, o mais recente primeiro. As setas movem o foco (borda de seleção, 9.7).
  - **Enter** abre o app escolhido; **Del** fecha o app selecionado; **Esc** volta.
  - Serviços em segundo plano (ex.: música tocando) aparecem numa linha no rodapé, sem cartão.
  - **Alt+Tab** continua como **troca rápida**: segura o Alt e cada Tab passa para o próximo app; ao soltar o Alt, abre o escolhido. A Visão de tarefas fica aberta até a pessoa escolher.
  - Testar no aparelho se o teclado lê bem as combinações com Opt. (Testado em 2026-12-18: Opt + Espaço e Alt + Tab funcionam.)
  - **Layout** [proposta de 2026-12-18; ajustar se vier um protótipo]: sobre o wallpaper da área de trabalho, com a barra superior. **3 cartões por tela**, 72×90, 5 px entre eles e 7 px das bordas, topo em y = 22 (cartões em x 7, 84 e 161). Sem fundo no cartão: o foco é a borda de seleção (9.7). Dentro do cartão: ícone 42×42 centralizado (y + 5), nome em Roboto 12 branco (y + 50) e o resumo em até **2 linhas** de Roboto 12, `#E6E6E6` (y + 64 e y + 77), quebrado por palavra e cortado com "…". Com mais de 3 apps, a fila rola. Rodapé (Roboto 12, topo em y = 120): a dica "Enter abre · Opt+Q fecha · Esc volta"; na troca rápida, "Solte o Alt para abrir". Sem nenhum app aberto: "Nenhum app aberto" (Roboto 14) no meio.
  - O **resumo** é o segundo valor devolvido pelo `on_suspend()`: `return estado, "Editando notas.txt"`. A ordem dos apps e os resumos ficam em `/tmp/tarefas.json` da conta.
  - Na troca rápida chamada de dentro de um app, o foco começa no app seguinte ao de agora. Esc na Visão de tarefas volta para onde estava (o app de origem ou a área de trabalho); **Opt + H** vai para a área de trabalho.
  - **Provisório:** o Opt + Q na Visão de tarefas apaga o estado do app sem rodar o `on_close()` dele e ainda sem a pergunta "Deseja salvar?". Só os apps em Lua aparecem: as Configurações, nativas, não ficam suspensas.
- Área de trabalho com uma **grade de ícones** (4 × 2, mais o "+") e o foco no seletor padrão: ver "Área de trabalho (dashboard)" abaixo.
- Esse comportamento vem **pronto na API**: os apps recebem navegação por foco sem reimplementar.

### Caixas de texto e senhas (decidido em 2026-12-19)
- **A borda de toda caixa de texto usa a cor padrão** (`#008EB5`, a mesma do seletor). Quando a conta trocar a cor de destaque, todas as bordas mudam junto.
- **Todas as senhas funcionam igual** (Wi-Fi, login, desbloqueio, criar e alterar senha): o último caractere digitado aparece por **2 s ou até a próxima tecla** e depois vira `•`. Isso substitui a regra antiga de que a senha da conta aparecia sempre como `•`. A senha nunca vai para a serial nem para os logs.
- Código: `firmware/src/ui/campo.h` (setup e Configurações) e o campo da tela de senha do login.

### Seletor (decidido em 2026-12-19)
- **Um só seletor em todo o sistema** para marcar o item em foco nas listas (setup, Configurações e as próximas telas): um **triângulo apontando para a direita, 5 px de largura e 6 px de altura** (linhas de 1, 3, 5, 5, 3 e 1 px).
- Fica **4 px antes do texto** e centrado na altura das maiúsculas dele.
- **Cor padrão `#008EB5` → `0x0476`** (a "cor padrão" do sistema), nos temas claro e escuro, até a conta trocar a **cor em destaque** em Personalizar → Cores (9.3; 2026-12-21). A barra superior usa a cor escolhida; o seletor, as caixas, as chaves, os botões e a borda do pop-up também, a não ser que ela tenha menos de 1,5:1 de contraste com o branco (ex.: o branco da paleta): aí eles ficam em `#808080` (`seletor::cor()`).
- Código: `firmware/src/ui/seletor.h`. As grades de ícones e os botões continuam com a borda de seleção (9.7).

### Teclado e mouse USB no Cardputer (2026-12-23) [programado e testado pela serial; o mouse e o teclado sem fio de verdade, pelo mantenedor]

Um conjunto sem fio (uma pecinha só), ou um teclado ou mouse com fio, ligado por um adaptador na porta USB. É a mesma porta do cabo do computador: um de cada vez. Código: `core/receptor.*` (a porta e o idioma do teclado), `core/hid_mouse.h` (os dados do mouse), `ui/ponteiro.*` (a seta e o que é clicável).

- **A seta** é a opção E, escolhida pelo mantenedor: branca, curta, com contorno escuro (`docs/propostas/mouse_seta.png`). **Sem um mouse, ela nunca aparece**: só surge quando um mouse conectado se mexe ou é apertado, e some ao digitar e ao tirar a pecinha.
- **Botões:** esquerdo = abrir; direito = as opções do item (o mesmo que segurar o Enter) ou, num lugar vazio, voltar. Clicar no caminho, no alto da janela, também volta. A **rodinha** rola as listas; no dock, na Visão de tarefas e numa pasta com uma fileira só de blocos, anda para os lados. O mouse fica no modo completo do USB, porque no modo simples a maioria não manda a rodinha; se o descritor dele não der para ler, fica no simples.
- **Terminal:** arrastar com o esquerdo seleciona; o direito copia a seleção ou, sem ela, cola.
- **Aurium Remote:** controlando um PC, o mouse USB move o ponteiro dele.
- **O mouse do PC no Cardputer** (2026-12-24, aprovado no aparelho): com o PC acessando o aparelho, passar o mouse por cima da tela dele na janela do Aurium Remote vale como um mouse USB: o mesmo clique, botão direito e rodinha, no ponto exato (`ponteiro::apontar`; mensagem `'U'` em `core/m5remote.h`). A seta aparece no aparelho; no PC só se vê o ponteiro do Windows, porque a imagem mandada vem sem ela. Fora da tela, a roda continua mudando o tamanho da janela.
- **Sem mouse:** a instalação, os jogos e os projetos do UIFlow2. Na Ajuda, só a rodinha. Um app em Lua só mostra a seta depois de registrar um alvo (`ui.alvo`, `docs/api-apps.md`); o Controle remoto usa.
- **Teclado:** Português (ABNT2, com Ç), English (US) e Español, com os acentos. Começa no idioma do sistema. **A tecla Windows vale o Opt**; os atalhos são os da seção 5.
- **Configurações → Teclado e mouse** (depois de Volume): Usar pela porta USB (chave), Conectado, Idioma do teclado e Velocidade do ponteiro (5 passos).
- **Tela nova:** `linha::desenhar`, `seletor`, `atalho`, `campo`, `popup` e a janela padrão já registram o que é clicável. O que for desenhado à mão registra com `alvo::item` (ou `letra`, `tecla`, `valor`, `caixa`) **depois** de desenhar, porque desenhar por cima tira o alvo.
- **Testar sem mouse** (serial, modo desenvolvedor): `mouse em X Y | clique [d] | roda N | onde | some` e `hid 1|2 <bytes>`.

### Notificações
- API para apps publicarem notificações (pensado para apps de conversa no futuro).
- Aparecem na barra (a bolinha verde) e numa lista que se abre com **Opt + N**, pelo Lançador ou pela bolinha.
- **Como está** (2026-12-23; `core/notificacoes.*`, `ui/tela_notificacoes.*`): só as do celular e as do sistema (bateria). As **12 últimas ficam na RAM** (nada vai para o cartão nem para o registro) e somem ao sair da conta ou desligar. Lista de 3 por tela, do mais novo para o mais antigo: título e app em Informação, a primeira linha do texto em Leitura e a hora à direita. **Enter** abre o texto inteiro, **Del** apaga e **L** limpa tudo. Emoji vira "(emoji)", porque a fonte não os tem. [ABERTO: a API para os apps publicarem.]

### Aparência
- Modo claro e modo escuro.
- Pelo menos **5 wallpapers**, guardados no SD.
- Barra superior mostra o Bluetooth em dois estados: pareado e conectado.

#### Textos e fontes (decidido em 2026-12-17)
- **Nenhum texto tem caixa de fundo**: rótulos, nomes e botões ("Selecionar", "Entrar") são desenhados direto sobre o wallpaper ou a barra. Botões e itens com foco são marcados pela borda de seleção (9.7), não por um fundo.
- O texto suavizado (antialias) é montado num **buffer pequeno do tamanho do texto**: o sistema lê do SD o pedaço do wallpaper daquela área, desenha o texto por cima e manda para a tela. É o mesmo caminho dos dirty rectangles (seção 6) e custa poucos KB, liberados logo em seguida.
- **Tamanhos de fonte:** o firmware não tem o limite do UIFlow2 (mínimo de 12). A fonte (Roboto) é convertida no PC para os tamanhos que forem usados e gravada no firmware.
  - **O menor texto é Roboto 12** (decidido em 2026-12-19: o de 10 px era pequeno demais). Todo texto que era Roboto 10 (barra superior, nomes de apps, Visão de tarefas, lista de redes, dicas) passou a 12, e os botões (Ok, Não, Cancelar, Pular, Voltar) são **Roboto Medium 12**. As fontes de 10 px e a Medium 8 saíram do firmware.
  - A tela devolve os pixels pela SPI (testado em 2026-12-19; seção 5, "Pop-up"), mas o texto continua montado com o fundo vindo do SD ou da cor lisa.
  - O tamanho do texto da acessibilidade (9.7) aumenta todos esses valores.

### Tela de carregamento (boot) (definida em 2026-12-17)
- Aparece ao ligar, do início do boot até o sistema estar pronto (depois vem a tela de bloqueio, abaixo, ou o setup, seção 10).
- **Tempo mínimo de 3 s:** se o sistema carregar em menos de 3 s, a tela fica até completar 3 s. Se demorar mais, fica até o sistema ficar pronto.
- **O que o sistema já faz durante esta tela** (2026-12-19; o boot não espera por nada disso):
  - **Wi-Fi:** se ficou ligado da última vez (9.2), começa a buscar e a conectar na rede salva ao alcance. Os 3 s mínimos servem para a conexão ir andando; medido: busca durante a tela, conectado ~1 s depois dela.
  - **Aurium Update (9.11):** uma tarefa à parte espera o Wi-Fi (até 2 min) e procura **uma vez** se há versão nova. Não abre nenhuma tela: se houver, só liga o **ícone de download** da barra, que já aparece na área de trabalho. No setup (sem contas) não roda, porque o passo 7 cuida disso.
  - **Bluetooth com o celular:** liga ao entrar na conta (não antes: os celulares são de cada conta), se ficou ligado e "Receber mensagens do celular" está ligada.
  - **Memória limpa** (2026-12-23; `memoria::limparNoBoot`): a primeira coisa do boot é testar e zerar toda a RAM livre (261 KB em 14 ms), porque um reinício não apaga o que estava nela. Depois, as pastas `/tmp` e as sobras de uma queda de energia (`*.part`, `.tela*`) são apagadas.
- **Cores** (2026-12-23): o fundo segue o modo claro ou escuro da última conta que entrou (NVS `boot`/`escuro`); sem conta, claro.
- **Layout** (revisto em 2026-12-19, a partir de uma imagem de referência; aprovado no aparelho). Coordenadas na tela 240×135:

  | Elemento | Geometria | Cor (RGB888 → RGB565) |
  |---|---|---|
  | Fundo | tela inteira | `#F6F6F7` → `0xF7BE` |
  | Logo (o "a" grande com "aurium" embaixo) | imagem 74×73 em x 83, y 22 (centralizada em x = 120) | `#008EB5` → `0x0476` |
  | 4 pontos | raio 3, centros em x 107, 116, 125 e 134 (9 px entre eles), y = 113 | cinza `#B3B3B3` → `0xB596`; o ativo em `#008EB5` |

- **Logo:** vem de `img/Login_Aurium.svg` (CorelDRAW). A CLI (`firmware/tools/gerar_recursos.py`) lê os caminhos do SVG, rasteriza com suavização e grava uma **máscara** no firmware (`logo_boot`, 5,4 KB de flash), pintada na cor padrão (`cor::DESTAQUE`) ao desenhar. Não depende do SD.
- **Pontos animados:** o ponto azul anda um ponto para a direita a cada ~300 ms e, do último, volta ao primeiro. Só os 4 pontos são redesenhados; o logo e o fundo ficam parados.
- Desenhada direto na GRAM, sem framebuffer: custa quase nada de RAM (seção 6).
- **Desligar e Dormir ainda usam o desenho antigo** (fundo `#008EB5` e o "a" branco desenhado com círculos: anel de raio 24 e miolo de raio 16 com centro em (120, 65), haste x 138, y 59, 5×30), porque as mensagens delas ficam onde agora está o "aurium". [ABERTO: passar essas telas para o visual novo.]

### Tela de bloqueio e tela de senha (definidas em 2026-12-17)

> **Layout novo de 2026-12-20 (aprovado no aparelho; vale por cima das tabelas 1 e 2 abaixo):**
> - **Ao ligar e depois do "Sair"** aparece sempre a **escolha de conta**, mesmo com uma conta só. Foto **redonda de 38×38** (os desenhos de `ui/avatar`, recortados no círculo com a borda suave) com centro em (120, 57); nome em Roboto Medium 12, centralizado, topo em y = 83; setas pequenas (triângulos de 4×7 em x 11 e 225, y = 67) **só com outras contas**. Enter escolhe (conta sem senha entra direto). Sem caixa de texto, as setas valem com ou sem o Fn.
> - **Tela de senha** (no boot e no desbloqueio): foto em (120, 41), nome com o topo em y = 68, caixa x 70, y 89, **100×18**, fundo branco e **borda de 1 px na cor de destaque da conta**; **Ok** (Roboto Medium 12, x = 179, topo em y = 91) à direita; **Sair** (Roboto Medium 12, x = 7, topo em y = 118) embaixo à esquerda. **Tab:** caixa → Ok → Sair → ⏻. As setas com o Fn também andam. Esc volta (no boot, para a escolha; no desbloqueio, para a tela de bloqueio).
> - **Sair** no desbloqueio (também **Opt + Esc**): pop-up de Alerta "Todos os programas serão fechados e o que não foi salvo será perdido." Sim fecha os apps da conta (apaga o `/usuarios/<conta>/tmp`) e abre a escolha de conta. No boot, volta direto para a escolha.
> - **Botão ⏻** (`img/power.svg`, 12×12, x 221, y 118) nas duas telas e na grade de apps: abre o **painel de energia** à direita (x 136 a 239, a tela de trás escurecida 40%), com **Desligar, Reiniciar e Dormir** (e **Bloquear** no fim, com a conta aberta). Cada item tem um ícone de 10 px em x = 150 (`power`, `refresh`, `bedtime` e `lock` de `img/`, na cor do texto) e o texto em Roboto 12 (o em foco em Roboto Medium 12) em x = 164, topos em y 6, 25, 44 e 63, com o seletor padrão antes do ícone; fundo branco (tema escuro: `#333333`). **Trocar de conta** (`account_circle.svg`, 2026-12-22) é o último item, no menu do Launcher, na grade e na tela de senha: vai para a escolha de conta **sem fechar os programas** (o Sair fecha), que voltam quando a conta entrar de novo. Só não aparece na própria escolha de conta. O painel da direita cresce para a esquerda para o texto caber.
>   - Com uma conta aberta, **Desligar e Reiniciar** mostram o mesmo aviso do Sair antes. Sem conta aberta (antes do login), vão direto.
>   - **Desligar:** fade-out da tela atual (12 passos, ~0,5 s) até o fundo `#333333`, e aparecem o letreiro **"aurium"** (Poppins Medium 20, 72×16, centralizado, y = 59) e **"Você já pode desligar esse equipamento"** (Roboto 12, centralizado, topo em y = 116), os dois em `#999999`. Fica nessa tela até a chave física.
>   - **Dormir:** a mesma tela, com "Para ligar de novo, aperte o botão G0", por 3 s, e o sono profundo.
>   - **Reiniciar:** fecha o SD e reinicia.

Aparecem **depois da tela de carregamento**, para entrar numa conta (login). Regras de contas em 9.13.

- **Bloqueio com a conta já aberta é outra tela** (decidido em 2026-12-17): ao bloquear (Opt + L ou tempo sem uso, 9.9) aparece a **tela de bloqueio pós-login**, descrita mais abaixo, com **hora e data**. As duas telas desta subseção são só as do login.

- **Wallpaper de bloqueio:** por padrão `img/locked.png` (tábuas de madeira com "aurium", desde 2026-12-19), convertido pela CLI para `/system/wallpapers/locked.raw` (RGB565, 240×135; a imagem original tem 239×135 e é esticada 1 px na conversão).
  - Vem **embutido no firmware**, junto com o wallpaper padrão (seção 10), porque a tela de bloqueio aparece antes de qualquer download.
  - **Cada conta tem o próprio wallpaper de bloqueio** (decidido em 2026-12-17), escolhido em Personalizar (9.3). Conta nova começa com o `locked.raw`. A escolha fica nas preferências da conta (`/usuarios/<usuario>/config/`), que o sistema lê antes do login só para isso.
  - **Ao passar de uma conta para outra** na tela de escolha, o wallpaper muda para o de bloqueio daquela conta: a tela inteira é redesenhada do SD, em faixas (seção 6).
  - A tela de senha usa o wallpaper da conta escolhida. Entre a escolha e a senha o wallpaper não muda, e só as áreas que mudam são redesenhadas (dirty rectangles, seção 6).
  - Se o arquivo da conta faltar ou falhar na verificação, usa o `locked.raw` do firmware.
  - **No boot, o sistema compara o conteúdo** dos wallpapers padrão do SD com os embutidos e regrava os que mudaram (antes conferia só o tamanho, e um firmware com wallpaper novo continuava mostrando o antigo).
- **Sem barra superior** (decidido em 2026-12-17): as duas telas usam a tela inteira, sem hora, bateria nem ícones.
- Coordenadas na tela 240×135; círculos dados pelo centro e raio; triângulos pelos 3 vértices.

**1. Tela de bloqueio (escolher a conta)**

| Elemento | Geometria | Cor |
|---|---|---|
| Foto da conta | círculo, centro (120, 44), raio 33 | foto recortada no círculo; conta nova recebe um **desenho padrão sorteado** (abaixo) |
| Seta esquerda | triângulo (5, 44), (19, 31), (19, 57) | branco |
| Seta direita | triângulo (235, 44), (221, 31), (221, 57) | branco |
| Nome da conta | texto centralizado em x = 120, topo em y = 86, Roboto 18 | branco, sem fundo |
| "Selecionar" | canto inferior direito, a 5 px da borda direita e da de baixo (canto em 235, 130), Roboto 14 | branco, sem fundo |

- As setas e o círculo ficam **alinhados na horizontal** (mesmo centro: y = 44). As setas ficam a 5 px das bordas laterais.
- O círculo e o nome ficam **centralizados na vertical** (mesmo eixo: x = 120).
- **Setas ← / →** (Fn + `,` / `/`): passam para a conta anterior ou a próxima, em círculo (da última volta para a primeira). Troca o wallpaper pelo de bloqueio da conta e redesenha foto, nome, setas e "Selecionar" por cima.
- **Enter (OK):** escolhe a conta mostrada e abre a tela de senha dela. **Conta sem senha** (9.9): entra direto na área de trabalho.
- Com **uma conta só**, esta tela é pulada e vai direto para a senha (9.13). Se essa conta não tem senha, o boot vai direto para a área de trabalho.

**Desenhos padrão da foto da conta** (animais de montanha, 2026-12-23; no lugar das pessoas e dos robôs do DiceBear, que não combinavam com quem criava a conta, porque o desenho é sorteado)
- **5 animais**, no traço dos ícones do sistema: cabra-montesa, águia, urso, raposa e leopardo-das-neves, cada um em **2 fundos** lisos: 10 fotos de 40×40 (os números 0 a 4 são os animais no primeiro fundo; 5 a 9, no segundo).
- Desenhados por código em `firmware/tools/gerar_avatares.py`, que grava `img/avatares/<animal>.png` (512×512) e `src/recursos/gerado/avatares.cpp` (RGB565, 31,2 KB de flash). Embutidos no firmware, porque a primeira conta é criada antes de qualquer download.
- O círculo da foto é pintado na cor do fundo, e o desenho vai da flash para a tela, linha a linha, sem buffer.
- **Sorteio:** primeiro um animal que nenhuma conta tem; depois os mesmos no outro fundo. A NVS da conta guarda só o número (0 a 9).

**2. Tela de senha**

| Elemento | Geometria | Cor |
|---|---|---|
| Foto da conta | igual à tela de bloqueio: centro (120, 44), raio 33 | igual |
| Seta de voltar | triângulo (5, 13), (13, 5), (13, 21), no canto superior esquerdo, a 5 px das bordas | branco |
| Campo de senha | retângulo x 38, y 85, 164×20 (centralizado em x = 120) | fundo branco, pontos `•` em `#222222` |
| Botão "Entrar" | logo abaixo do campo, no canto inferior direito, mesma posição e estilo do "Selecionar" | branco, sem fundo |

- A foto **fica no mesmo lugar** da tela anterior: ao entrar, só o nome, as setas e o "Selecionar" são trocados pelo campo, pela seta de voltar e pelo "Entrar".
- O campo abre já com o cursor de digitação. Cada tecla vira um `•`, mostrando antes o último caractere por 2 s (regra das senhas, abaixo). A senha nunca aparece na serial.
- **Enter:** confere a senha (o mesmo que o botão "Entrar"). Certa: abre o launcher da conta. Errada: limpa o campo e aplica a espera crescente (9.9).
- **Seta ← (Fn + `,`):** volta para a tela de bloqueio, na mesma conta. **Esc** faz o mesmo. **Del** apaga o último caractere.
- Com uma conta só não há para onde voltar: a seta de voltar não aparece.

**3. Tela de bloqueio pós-login** (definida em 2026-12-18)
- **Bloqueio no lugar** (2026-12-20): a tela de bloqueio abre **por cima da tela em que a pessoa está** (Configurações, pastas, apps, Visão de tarefas, área de trabalho) e, ao desbloquear, essa tela volta como estava. A tela de antes vai para o SD (`/cache/.tela.raw`, em faixas de 8 linhas, apagado logo depois). Só a troca de perfil fecha as telas. O Aurium Remote continua encerrando a sessão antes de bloquear.
- Aparece ao bloquear com uma conta aberta (Opt + L ou tempo sem uso, 9.9). Os apps da conta continuam suspensos (seção 7).
- **Wallpaper de bloqueio da conta** aberta, ou o `locked.raw` padrão. **Sem barra superior.**
- Layout (protótipo de 2026-12-20, aprovado no aparelho; textos brancos, sem fundo):

  | Elemento | Geometria |
  |---|---|
  | Gradiente | nas últimas **110 linhas** (y 25 a 134), por cima do wallpaper e por baixo dos textos: de 0% (em cima) a **80% de preto** (embaixo), o mesmo `Fundo::gradiente` da área de trabalho, com `gradAltura` e `gradMax` |
  | Temperatura ("28°C") | Roboto 14, x = 9, topo em y = 62 |
  | Ícone do tempo | 14×14 (Material Symbols de `img/clima/`, máscara pintada de branco), 4 px depois da temperatura, y = 64 |
  | Hora ("10:15") | **Roboto Medium 34** (só algarismos, ":" e "-"), x = 9, topo em y = 75 |
  | Data ("Dom, 20 de dez de 2026") | Roboto 14, x = 9, topo em y = 112 |
  | Seta ▲ (dica de desbloqueio) | triângulo (227, 117), (224, 123), (230, 123), branco: 7×7, a 10 px da borda direita |

  - **Wallpaper padrão** novo (2026-12-20): madeira com "aurium" no canto (`img/locked.png`, 240×135).
  - No formato 12 h (9.5), a hora vai de 1 a 12.
  - **Data** no formato longo do idioma da conta: "Dom, 20 de dez de 2026" (pt), "Sun, Dec 20, 2026" (en), "Dom, 20 de dic de 2026" (es). Com a hora não acertada (9.5), a data não aparece.
  - **Ícones do tempo** (códigos WMO do Open-Meteo): limpo `sunny` (de noite `clear_night`), poucas nuvens `partly_cloudy_day` / `partly_cloudy_night`, nublado `cloud`, neblina `foggy`, chuva e garoa `rainy`, neve `weather_snowy`, tempestade `thunderstorm`. Sem leitura, só "--°C", sem ícone.
  - **Redesenho:** a cada minuto, só a hora; a temperatura quando chega uma leitura nova (dirty rectangles, seção 6).
- **Temperatura: só pela internet** (decidido em 2026-12-18). O celular não é usado para isso.
  - Pede a temperatura a um serviço de clima pela **cidade do fuso horário** (9.5), para não mandar a localização da pessoa. **Serviço: Open-Meteo** (decidido em 2026-12-18; grátis, sem chave nem cadastro). A tabela de fusos do firmware guarda a latitude e a longitude de cada cidade, então não é preciso um pedido a mais para achar a cidade. O plano grátis do Open-Meteo é para uso não comercial: rever se o Aurium passar a ser vendido.
  - Pede **só enquanto a tela de bloqueio está aberta** (uma tarefa à parte que some no fim, `core/clima.cpp`): quando ela abre e depois a cada **30 min**, guardando o último valor; uma falha tenta de novo em 2 min. O `api.open-meteo.com` usa Let's Encrypt (raiz ISRG Root X1). Medido: a leitura chega em poucos segundos e o maior bloco livre cai de 140 para 128 KB. É um pedido HTTPS pequeno: segue a regra de memória do TLS (seção 6) e, sem RAM livre, espera a próxima vez.
  - **Sem Wi-Fi conectado**, mostra **`--°C`**.
- **Desbloquear: qualquer tecla** (2026-12-21; antes só o ▲, que continua como dica na tela). O **bloco da hora sobe** e sai pelo alto em **0,6 s**, devagar no começo (de y 58 até o fim, lido de volta da tela, 37 KB só durante a animação, `subirBloco`), deixando o wallpaper sem o gradiente, e a tela de senha (ou, sem senha, a tela de antes) aparece. Sem RAM para o bloco, faz um fade pela luz da tela (`sistema::esmaecer`). Depois da senha certa (e ao entrar na conta no boot), a área de trabalho ou a tela de antes entra com um **fade-in de 0,5 s** pela luz da tela (`sistema::apagarParaEntrar` / `acenderSePendente`).
  - **Conta sem senha:** vai direto para a área de trabalho.
  - **Conta com senha:** abre a **tela de senha** (item 2 acima: wallpaper de bloqueio da conta, foto, campo de senha e "Entrar").
    - **Senha certa:** abre a área de trabalho, com os apps suspensos como estavam.
    - **Senha errada:** mostra o **pop-up de erro** "Senha incorreta" (seção 5, "Pop-up do sistema") e aplica a espera crescente (9.9).
    - **Nada digitado até a tela apagar** (tempo de 9.9): volta para esta tela de bloqueio. A seta de voltar e o Esc também voltam para cá.
- **O Opt + Esc saiu em 2026-12-22**: a troca de conta é por **Trocar de conta** no painel de energia ou pelo **Sair** da tela de senha. O texto abaixo é o histórico.
- **Trocar de perfil: Opt + Esc** (decidido em 2026-12-18). Esc é a tecla `esc` / `` ` `` do canto superior esquerdo.
  - Na **tela de senha do desbloqueio**, embaixo do campo, aparece o texto **"Trocar de perfil [Opt + Esc]"** ("Switch profile", "Cambiar de perfil"): Roboto 12, branco, sem fundo, alinhado à esquerda com o campo (x = 38), topo em y = 110. Fica à esquerda do "Entrar", sem encostar nele.
  - **Antes de trocar, o sistema avisa** (decidido em 2026-12-18): "Tudo o que estiver aberto será salvo." **Enter** continua; **Esc** cancela e fica onde estava. O aviso é um pop-up de alerta (seção 5, "Pop-up do sistema"). Se a conta não tem nenhum app aberto, o aviso não aparece.
  - Depois do aviso, abre a **tela de escolha de conta** (item 1 acima). Escolhida outra conta e digitada a senha dela, a troca segue a regra de 9.13: os apps da conta anterior ficam minimizados e voltam quando ela entrar de novo.
  - Também funciona direto nesta tela de bloqueio, para contas sem senha (que não passam pela tela de senha).
  - Com **uma conta só**, o texto não aparece e o atalho não faz nada.
  - Esse texto só existe no desbloqueio. Na tela de senha do boot, a seta de voltar e o Esc já levam à escolha de conta.

### Área de trabalho (dashboard) (layout novo de 2026-12-19, aprovado no aparelho)

> **Visual novo: área de trabalho, Status e janela** [desenhada pelo mantenedor em 2026-12-22, refeita em 240×135 e **programada e testada no clássico** no mesmo dia; falta a aprovação do mantenedor. **Vale por cima** do que esta seção diz abaixo sobre a barra superior, a área de trabalho e o seletor, e da seção 11 sobre a janela de pastas. Substitui a proposta "Relógio e dock".]
>
> **Tema: Aurium Mountain** (decidido pelo mantenedor em 2026-12-22): o visual do sistema é de montanha. São **6 papéis de parede próprios**, desenhados por código em `firmware/tools/gerar_montanhas.py` (nada de fotos nem de bancos de imagens) e gravados em `img/wallpaper/mountain/`, 240×135, já arredondados para RGB565 com pontilhado:
>
> | Arquivo | Cena | Barra | Dock e nome |
> |---|---|---|---|
> | `alvorada.png` (padrão proposto) | pico nevado rosa ao amanhecer | escura | escuro |
> | `dia.png` | neve, céu azul e campos | clara | claro |
> | `dourado.png` | pôr do sol | escura | escuro |
> | `noite.png` | lua e estrelas | escura | escuro |
> | `nevoa.png` | pinheiros na neblina | clara | escuro |
> | `aurora.png` | aurora boreal e lago | escura | escuro |
>
> - Entram no lugar dos 6 atuais (as duas madeiras, `blocs`, `night`, `sun` e `sugar`), com o mesmo gasto de flash. Padrões: `alvorada` na área de trabalho e `noite` no bloqueio. As imagens antigas continuam em `img/`. [ABERTO: o mantenedor confirmar os dois padrões.]
>
> **Texto padrão** (pedido do mantenedor; vale para todas as telas novas):
>
> | Estilo | Fonte | Uso |
> |---|---|---|
> | **Título** | Roboto Medium 14 (nova no firmware) | nome do app em foco, "Notificações", títulos |
> | **Informação** | Roboto Medium 12 | hora da barra, data, caminho, nome do item, valores |
> | **Leitura** | Roboto 12 | listas, mensagens, ajuda |
>
> Exceções, só números: a hora grande do Status (Roboto Medium 26, nova, só algarismos e ":") e a porcentagem dentro da bateria (Roboto Medium 8).
>
> **Tamanho do texto** (Acessibilidade, 9.7; pedido do mantenedor em 2026-12-22): o texto define a altura do layout. As coordenadas das tabelas abaixo são as do **Pequeno**, que é o padrão.
>
> | | Pequeno | Médio | Grande |
> |---|---|---|---|
> | Título | Medium 14 | Medium 16 | Medium 18 |
> | Informação | Medium 12 | Medium 14 | Medium 16 |
> | Leitura | Roboto 12 | Roboto 14 | Roboto 16 |
> | **B** = altura da linha de Informação | 15 | 17 | 19 |
> | **T** = altura da linha de Título | 17 | 19 | 22 |
> | Itens na lista | 5 | 4 | 4 |
>
> - **Contas:** barra superior = B; cabeçalho da janela = B, com a linha em 2B; rodapé dos blocos = B + 3; 3 linhas de blocos dividem o que sobra; linha da lista = B + 5; faixa "Notificações" = T + 3; nome no dock com o topo em 102 − T. Os textos de uma linha ficam centrados na altura dela.
> - Ícones, dock, bateria e hora grande não mudam de tamanho.
> - Fontes novas: Medium 14 e 16, Roboto 16 e Medium 26 (só algarismos): 75 KB de flash, com ~455 KB livres na partição (build de 2026-12-22).
> - A preferência é `texto` (0 pequeno, 1 médio, 2 grande). A antiga `tamanho_texto` guardava 1 sem nenhuma tela usar e é ignorada.
>
> **Cores dos modos** (escolhidas pelo mantenedor em 2026-12-22; valem por cima dos `#FFFFFF`, `#E6E6E6` e `#333333` citados como fundo neste documento): **claro `#F7F7F7`** com texto `#333333`; **escuro `#292D32`** com texto `#E6E6E6`. **A barra superior não depende do modo**: segue só a cor de destaque. O setup continua branco.
> - **Um lugar só:** `cor::CLARO`, `cor::ESCURO` e `cor::DESTAQUE`, em `firmware/src/ui/cores.h`, escritos em `#RRGGBB`. As telas usam `cor::tema(escuro).fundo` (`texto`, `apagado`, `linha`, `trilho`, `faixa`). **Tela nova nunca escreve uma cor de tema direto.** Trocar o valor ali e compilar muda o sistema inteiro, inclusive a logo.
> - **Cor padrão: `#379DF1`** (azul da marca; escolhida em 2026-12-22, no lugar do `#008EB5` citado no resto do documento; o `#4F1149` foi testado e ficou apagado no escuro). A barra usa a cor pura, com texto branco quando o contraste é de pelo menos 2,8:1. As telas usam **`seletor::cor()`**, que a ajusta ao modo da conta: no escuro, uma cor escura clareia até 4,5:1 de contraste com o fundo; no claro, uma cor clara escurece até 3:1. A logo é só uma máscara, pintada na cor padrão na hora.
> - A cor padrão não é gravada na conta: quem não escolheu outra em Personalizar → Cores acompanha a mudança.
>
> **Linha de lista padrão** (pedido do mantenedor em 2026-12-22; `ui/linha.h`; vale por cima das medidas de ícone, texto e espaço das listas citadas neste documento): a mesma no Lançador, no painel de energia, nas Configurações (menu, submenus, Personalizar, Bateria, Wi-Fi) e no menu ⋮ das pastas. Ícone de **12 px** a 14 px do começo do painel ou da tela, texto a 30 px (14 sem ícone), **16 px** entre as linhas, Roboto 12, com Roboto Medium 12 **só no item em foco**. O painel ⋮ das pastas começa em x 113 e mostra 7 itens. Toda lista nova usa `linha::desenhar`.
>
> **Ícones do sistema** (2026-12-22): formas simples, **sem degradê e com no máximo 4 cores**, legíveis com 10 px. São desenhados por `firmware/tools/desenhar_icones.py` (512×512, em `img/Icon/sistema/`), menos o Aurium Remote e o Editar, que são os de `img/Icon/new Icons/`; os originais do mantenedor continuam nessa pasta. Os jogos ficam com os ícones próprios. Na barra, o Remote e as Configurações viram silhueta na cor do texto quando têm pouco contraste com a cor dela.
>
> **Seta de seleção:** 4×8 (linhas de 1, 2, 3, 4, 4, 3, 2 e 1 px), **branca** no tema escuro e `#333333` no claro. Deixa de usar a cor de destaque.
>
> **Barra superior** (15 px):
>
> | Elemento | Geometria |
> |---|---|
> | "a" do Launcher | 8×8 em x 4, y 4 |
> | Apps abertos | ícones pequenos, um a cada 15 px a partir de x = 17; o que está na frente tem um traço verde `#39FF02` de 10×1 em y = 13 |
> | Hora | Informação, topo em y = 0; termina em x = 235 (na janela, em x = 208) |
> | Bateria (só na área de trabalho) | corpo 24×10, y = 3, 4 px antes da hora, pino 2×4 à esquerda; não recebe foco |
> | Minimizar e Fechar (só na janela) | traço 8×2 em x 213, y 10; X de 8×8 em x 228, y 4 |
>
> - Na área de trabalho o fundo é a foto com preto a 30% (70% transparente); na janela, a cor de destaque, com o texto em branco se o contraste for de pelo menos 3:1, senão preto.
> - Foco: contorno de 1 px, como hoje. Enter no "a" abre o Launcher; **Enter na hora abre o Status**, em qualquer tela. Wi-Fi e Volume saem da barra (estão no Status). Bolinha de notificação, download, Fn e Aa continuam, à esquerda da bateria ou da hora, só quando ativos.
>
> **1. Área de trabalho**
>
> | Elemento | Geometria |
> |---|---|
> | Dock | y 105, altura 24, raio 4, largura 15 + 20 × n (n = itens; 195 com 9), centrado em x = 120; preto a 30% |
> | Itens | caixas de 20 px encostadas, a primeira 5 px depois do começo; ícone com o lado maior de 16 px, centro em y = 117 |
> | Item em foco | caixa de 25 px, ícone com o lado maior de 20 px, centro em y = 112; os vizinhos não se mexem |
> | Separador | 1×20, `#999999`, y = 107, 47 px depois do começo; os itens depois dele andam 5 px |
> | Nome do item em foco | Título, centrado em x = 120, topo em y = 85, branco com sombra preta de 1 px |
>
> - **Fixos:** Meu M5 e Lixeira (antes do separador) e **Editar** (o último). Entre eles, até **8** apps que a pessoa escolhe. Conta nova: Configurações, Aurium Remote, Loja, Terminal e Arquivos.
> - **Foto clara:** dock e barra em branco a 30% e textos em `#333333`, sem sombra. O sistema mede a foto ao escolher o fundo, **a faixa da barra e a do dock em separado** (uma foto pode ser clara em cima e escura embaixo): em cada uma vale o que der mais contraste.
> - ← / → andam no dock e dão a volta; ↑ vai à barra; ↓, Esc ou Del voltam. Sem a seta: o foco é o tamanho e o nome.
>
> **2. Status** (nome provisório; refeito em 2026-12-22, porque estava entulhado): painel de x 123 a 239, na altura toda, por cima de qualquer tela, que fica escurecida 50%. Medidas a partir do começo do painel; iguais nos três tamanhos de texto.
>
> | Elemento | Geometria |
> |---|---|
> | Hora | Medium 26, x = 14, algarismos a partir de y = 12 |
> | Bateria | corpo de 24 px terminando a 8 px da borda, y = 17 (não recebe foco) |
> | Data ("Ter, 22 dez"; "Tue, Dec 22"; "Mar, 22 dic") | Informação, x = 14, topo em y = 36. Ao mudar o volume ou o brilho, mostra "Volume 40%" por 1,5 s |
> | Wi-Fi, Bluetooth, Mensagens do celular, Aurium Remote (`hub.svg`) | ícones de 12 px, espalhados de x 14 até 8 px da borda, centros em y = 70. Ligado: cor de destaque; desligado: `#999999` |
> | Volume e brilho | ícone de 10 px em x = 14, centros em y 96 e 117; barra de 77×4 em x = 32 |
>
> - ↑ / ↓ trocam de linha; ← / → andam nos ícones ou mudam o valor em 10%; Enter liga e desliga; Esc ou Del fecham.
> - **Cada coisa num lugar só:** as notificações ficam no Lançador; o volume e o brilho, no Status. O X, o ▼ e a faixa "Notificações" saíram.
> - **Animação** (pedido do mantenedor, 2026-12-22): entra deslizando da direita em **0,5 s** e, com Esc, Del ou o X, volta pelo mesmo caminho em 0,5 s. Se um atalho ou o bloqueio abrem outra tela, não há animação de volta. A mesma gaveta (`ui/gaveta.*`) serve o Lançador; custa ~32 KB com o painel aberto (o dobro durante a animação) e, sem essa RAM, abre e fecha na hora.
>
> **3. Janela** (o padrão onde tudo se abre; começa pela de pastas)
>
> | Elemento | Geometria |
> |---|---|
> | Caminho ("/int/Usuários/Ana") | Informação, x = 4, topo em y = 15 |
> | Lista ou blocos, busca, editar (⋮) | 15 px em x 195, y 15; 13 px em x 211 e 225, y 16; linha em y = 30 |
> | Blocos | 7 × 3; ícones com o lado maior de 20 px; centros em x 22 + 31 × coluna e y 46 + 28 × linha; a seta 17 px antes do centro |
> | Nome do item (só em blocos) | linha em y = 117; Informação, centrado em x = 120, topo em y = 119 |
> | Lista | 5 itens, 20 px entre eles, centros a partir de y = 42; ícone de 16 px com centro em x = 22; nome em Leitura, x = 36; seta em x = 6 |
> | Rolagem | 3 px, pontas redondas, x = 233, a partir de y = 34 (80 px em blocos, 97 em lista) |
>
> - O botão mostra o modo para onde vai: ícone de lista em blocos, e de blocos na lista.
> - **Pilha de janelas:** um app aberto por cima de outro fica na frente; **ao minimizar ou fechar, volta o que estava embaixo**, e a área de trabalho só aparece quando não há mais nenhum maximizado. O de baixo fica suspenso (seção 7) e é redesenhado do estado salvo.
> - Os discos se chamam **/int** (memória interna) e **/sd** (cartão) em todas as telas, inclusive no Terminal, no lugar de C: e D: (o resto deste documento ainda usa os nomes antigos).
> - [ABERTO: o que entra no quinto ícone do Status.]
>
> **Como está no firmware** (`firmware/src/ui/`):
>
> - `estilo.*`: os três estilos de texto e os tamanhos. **Toda tela nova usa `estilo::titulo()`, `info()` e `leitura()`**, nunca uma fonte fixa. Por enquanto seguem o tamanho do texto a área de trabalho, o Status e a janela padrão; as outras telas têm a barra fixa de 15 px.
> - `pasta.*`: a **janela padrão**, uma peça só, usada pelo Meu M5, Arquivos, Lixeira e Editar o dock. Quem usa diz quantos itens há, o nome e o ícone de cada um; as setas, os blocos, a lista, a rolagem e o tamanho do texto são da janela. Em blocos, ← e → andam e Esc volta; na lista, → abre e ← volta. O modo escolhido fica na conta.
> - **Apps em Lua** abrem a mesma janela com `ui.pasta{}` (`docs/api-apps.md`, exemplo em `exemplos/pasta`): dão os itens, ou uma função que desenha o conteúdo na área livre.
> - `status.*` (2026-12-23): hora e data **centralizadas** no painel; ao passar por um ícone, o nome dele fica 1,5 s no lugar da data. Enter liga e desliga o Wi-Fi, o Bluetooth e as Mensagens; segurar abre as configurações. O ícone do **Aurium Remote fica aceso sempre que há um computador seguro** na lista. O Status abre por cima de qualquer app.
> - `tela_area.cpp`: o dock e a **pilha de janelas**. **Editar** abre a lista de apps: Enter põe ou tira, ← / → mudam o lugar.

Abre depois do login e ao minimizar um app. Tem **três faixas**: a barra superior (15 px, acima), a **área dos ícones** (100 px, y 15 a 114) e a **faixa do nome** (20 px, y 115 a 134).

- **Wallpaper:** o padrão, `img/dashboard.png` (madeira com "aurium", desde 2026-12-19), convertido pela CLI para `/system/wallpapers/dashboard.raw` (RGB565, 240×135; a imagem original tem 239×135 e é esticada 1 px na conversão).
  - É o **wallpaper embutido no firmware** (seção 10) e o padrão de toda **conta nova**. Se a conta escolheu outro fundo (9.3), a área de trabalho usa o dela.
  - **Gradiente:** nas últimas **25 linhas** (y 110 a 134), por cima do wallpaper e por baixo do nome, um escurecimento que vai de **0% (em cima) a 20% de preto (embaixo)**. Ele é aplicado na leitura do fundo (`Fundo::gradiente`), então tudo o que é desenhado e apagado ali já sai com ele.
- **Área dos ícones** (2026-12-20, aprovada no aparelho): grade de **4 colunas × 2 linhas**, centros das colunas em x 35, 84, 133 e 182 e das linhas em y 45 e 91. O seletor fica 4 px antes do quadro de 36 px do ícone.
  - Os apps ficam **de cima para baixo, coluna por coluna**. Conta nova: Meu M5, Lixeira, Arquivos (1ª coluna) e Terminal (2ª).
  - Os ícones são os de **36 px** de `img/Icon/` (MyPC, TrashClean, folderfull, Terminal, AuriumRemote, settings e shop, para as Configurações e a Loja), com transparência sobre o wallpaper. App sem ícone ali: o ícone provisório de 24 px.
  - **O "+" é o nono ícone**, fora da grade, embaixo à direita (centro em x 214, y 91; `MoreAppDashboard.png`). Enter nele abre a **grade de todos os apps**, e o Enter num app ali **o põe na área de trabalho** (na próxima casa livre) em vez de abrir. **Cabem 8 apps** (mais o "+"): numa conta que tinha mais, os que passam de 8 não aparecem.
  - A lista fica nas preferências da conta (`area_trabalho` em `/usuarios/<usuario>/config/`).
- **Faixa do nome:** o nome do item em foco (app, "Adicionar app", "Lançador", "Notificações", "Atualização do sistema", "Wi-Fi: <rede>"), Roboto Medium 12, branco, centralizado em x = 120, topo em y = 119.
- **Navegação** (sem caixa de texto na tela, então **as setas funcionam com ou sem o Fn**: `;` ↑, `.` ↓, `,` ←, `/` →):
  - **Toda vez que se chega na área de trabalho, o foco está nos ícones**, com o **seletor padrão** (▶, seção 5) 4 px antes do ícone. Sobre o wallpaper o ▶ é desenhado sem o quadro de fundo (`seletor::triangulo`) e apagado relendo o fundo. As setas passam por todos os apps (vão para a casa ocupada mais perto naquela direção). **Enter** abre o app.
  - **Tab** passa pelos grupos: ícones → **Launcher** → **apps abertos** → **caixa de status** → ícones. Grupos vazios são pulados. **▲ na linha de cima** dos ícones vai para o **Launcher** (2026-12-20). Na barra, **← / →** andam por ela inteira como uma fila só (Launcher → apps abertos → caixa de status), passando de um grupo para o outro; **Enter** abre (Launcher: grade de todos os apps; app aberto: volta para ele, maximizado; download e Wi-Fi: as telas acima); **Esc**, **Del** ou **↓** voltam aos ícones.
  - **Segurar Enter (~0,6 s)** abre o menu de opções do app [ainda não existe].
  - O carrossel de 3 ícones de 2026-12-17 saiu.
- **Menu do Launcher** (protótipo de 2026-12-20, aprovado no aparelho): **Enter no Launcher da barra** abre um painel à esquerda (x 0 a 119, abaixo da barra; fundo branco, tema escuro `#333333`), com o resto da área escurecido 40%. Itens com ícone de 12 px (Material Symbols preenchidos de `img/launcher/`, x = 14) e texto em Roboto 12 (o em foco em Roboto Medium 12, x = 30): **Apps** (a lista de todos os apps no mesmo painel, em ordem alfabética: ícone de **20 px** em x 16, reduzido dos de 36 px de `img/Icon/`, e o nome em Roboto 12 em x = 46, **4 por tela** com 24 px entre elas e o ▼ em x 60, y 120; Enter abre o app, Esc volta ao menu; apps sem desenho ainda usam o quadrado provisório de 24 px), **Notificações** ("Em breve" por enquanto), **Brilho** (abre Tela e bloqueio), **Volume** (a barra de volume) e **Configurações** (o Wi-Fi/Bluetooth saiu em 2026-12-22: o Wi-Fi abre pela barra e pelas Configurações). Os 5 cabem na tela (topos em y 22, 39, 56, 73 e 89); com mais, a lista rola e um **▼** (6×5, x 57, y 111) avisa. O **⏻** (12×12, x 104, y 119) troca o painel pelo **de energia, no mesmo lugar** (Desligar, Reiniciar, Dormir, Bloquear, Trocar de conta); Esc nele volta ao menu. ↑ / ↓ (ou Tab) andam, → vai ao ⏻, Enter escolhe, Esc, Del ou ← fecham. O toque no Opt continua abrindo direto a grade.
  - **Menu mais leve** (2026-12-22; vale por cima dos itens e das medidas acima e abaixo): Pesquisar e quatro itens, **Apps, Notificações, Configurações e Energia**, com 22 px entre eles (`linha::PASSO_MENU`), topos em y 46, 68, 90 e 112. Brilho e Volume ficam só no Status, e o ⏻ do canto virou o item Energia. O painel de energia usa o mesmo espaço entre as linhas.
  - **Gaveta e Pesquisar** (2026-12-22; vale por cima das medidas acima): o painel **entra pela esquerda em 0,5 s** (pedido do mantenedor, 2026-12-23; antes descia da barra), como o Status faz pela direita, e, com Esc, Del, ← ou o Opt de novo, volta pelo mesmo caminho em 0,5 s; ao escolher um item, não há volta. Acima de **Apps** ficam a lupa (13 px, x 13) e a caixa **Pesquisar** (84×17, x 30, y 19); os itens começam em y 39, com 16 px entre eles, e o foco começa em Apps.
    - **Busca:** Enter na caixa (↑ a partir de Apps) ou **digitar uma letra** no menu ou na lista de apps. A lista filtra a cada letra, sem diferenciar maiúsculas nem acentos, primeiro os nomes com uma palavra começando pelo texto. `;` e `.` andam na lista sem o Fn, Enter abre o app, Esc (ou Del com a caixa vazia) volta ao menu.
- **Launcher = todos os apps** (decidido em 2026-12-17): abre a lista com **todos os apps instalados**. Na área de trabalho ela abre com:
  - **Enter no Launcher** da barra (ou no "+", para adicionar);
  - **um toque no Opt** (apertar e soltar sem outra tecla).
  - **Exceção à regra do Opt:** em todo o sistema o toque no Opt é o "botão direito" (menu de opções do item). **Só na área de trabalho** ele abre a lista de apps, e o menu de opções do app fica só no **segurar Enter**.
  - A lista é uma **grade de ícones** (decidido em 2026-12-17). As setas andam por linha e coluna, com a borda de seleção (9.7) no app em foco. **Enter** abre o app; **segurar Enter** abre o menu de opções dele; **Esc / Del** volta para a área de trabalho. Se não couber numa tela, a grade rola por linha.
  - **Grade de 3 colunas × 3 linhas** (9 apps por tela) sobre o wallpaper da área de trabalho, com a barra superior em cima. **Só o app em foco mostra o nome** (decidido em 2026-12-17).

    | Elemento | Geometria |
    |---|---|
    | **Botão de energia ⏻** (decidido em 2026-12-18) | ícone 14×14, centralizado acima da grade: x 113, y 18 |
    | Ícones dos apps | **24×24**; colunas em x 48, 108 e 168 (centros em 60, 120 e 180); linhas em y 36, 65 e 94 (5 px entre linhas) |
    | Nome do app em foco | linha fixa embaixo da grade: texto centralizado em x = 120, topo em y = 119, Roboto 12, branco, sem fundo |

    - Os ícones da grade caíram de 30 para **24 px** para o botão de energia caber em cima sem tirar o nome do app embaixo.
    - A grade e o botão ficam centralizados na tela (x = 120). A borda de seleção (9.7), fina ou grossa, cabe nos 4 a 5 px entre os itens.
    - **↑** na primeira linha leva o foco ao botão ⏻ (com mais de 9 apps, antes sobe a grade até o começo). **↓** no botão volta para o app do meio da primeira linha.
    - Com mais de 9 apps, ao passar da última linha a grade sobe uma linha (e desce ao voltar da primeira).
  - **Menu de energia** (decidido em 2026-12-18): **Enter no ⏻** faz os ícones e o nome sumirem e, no lugar deles, aparece a lista:

    | Item | O que faz |
    |---|---|
    | **Trocar de conta** | aviso "Tudo o que estiver aberto será salvo" e depois a escolha de conta (como o Opt + Esc, acima). Não aparece com uma conta só |
    | **Dormir** | ver "Desligar e Dormir" abaixo |
    | **Desligar** | ver "Desligar e Dormir" abaixo |
    | **Voltar** | volta para a grade de apps (o mesmo que **Esc**) |

    - Itens em Roboto 14, brancos, sem fundo, centralizados em x = 120, topos em y 36, 56, 76 e 96 (ajustado em 2026-12-18: com o primeiro em y 30, a borda de seleção cruzava o ⏻, que vai até y 31). O item em foco tem a borda de seleção (9.7); o ⏻ continua no alto.
    - **↑ / ↓** andam pela lista, **Enter** escolhe, **Esc / Del** volta para a grade.
    - [Medidas propostas; ajustar se vier um protótipo.]
- **Ordem dos apps** (decidido em 2026-12-17): **alfabética** pelo nome que aparece na tela, no idioma da conta (9.6), sem diferenciar maiúsculas nem acentos ("Árvore" fica junto de "Arquivos"). Vale para a grade de todos os apps. App instalado entra direto na posição dele. Na área de trabalho, a ordem é a que a pessoa montou.
- **Ícones:** o pacote traz `icon.png` (12.2); o `aurium package` gera junto as versões de ~25 px (área de trabalho) e ~11 px (barra) em RGB565 + alfa, e a de 24×24 (grade de todos os apps), que entram no pacote assinado. [ABERTO: o `aurium package` ainda não existe; hoje só os ícones de `img/Icon/` estão no firmware.]

### Desligar e Dormir (decidido em 2026-12-18)
O Cardputer tem uma **chave física** que corta a bateria. O sistema oferece duas opções no menu de energia (acima):

**Desligar** (como o "já pode desligar" do Windows 95)
1. Aviso "Tudo o que estiver aberto será salvo" (pop-up do sistema; Enter continua, Esc cancela). Sem nada aberto, não aparece.
2. Os apps abertos são suspensos e guardados em `/usuarios/<usuario>/sessao/` (como na troca de conta, 9.13), o que estava sendo gravado no SD é fechado, e o Wi-Fi e o Bluetooth desligam.
3. Aparece a tela **"Você já pode desligar o seu equipamento."** ("You can now turn off your device.", "Ya puedes apagar tu equipo."), que fica parada até a pessoa usar a chave. O teclado não faz mais nada.
4. Ao ligar de novo pela chave, começa tudo do zero (tela de carregamento, login), e os apps guardados voltam quando a conta entrar.
- Se a pessoa desligar direto pela chave, sem passar por aqui: paciência. Ao ligar, começa tudo de novo; o que não estava salvo se perde e a hora fica não acertada (9.5).

**Dormir** (sono profundo do ESP32-S3)
1. Mesmo aviso e mesma gravação dos passos 1 e 2 acima.
2. Aparece a tela **"Para ligar novamente, aperte o botão G0."** ("To turn on again, press the G0 button.", "Para encender de nuevo, pulsa el botón G0.") por **3 s**.
3. A tela e a luz de fundo apagam e o chip entra em sono profundo.
4. Apertar o **botão G0** (o físico, na lateral) acorda o aparelho. Ele começa como um boot normal (tela de carregamento, login), e os apps guardados voltam quando a conta entrar.
- O teclado **não acorda** o aparelho: ele é lido por varredura, e com o chip dormindo ninguém está lendo as teclas.
- **O relógio continua contando** durante o sono (relógio interno do chip), então a hora não se perde. Ela atrasa um pouco com o tempo; a internet corrige.
- Dormindo, o aparelho **ainda gasta um pouco de bateria**. Se ficar dias assim, a bateria pode acabar. [ABERTO: medir o consumo no sono no Cardputer clássico e confirmar como o Cardputer-Adv dorme e acorda.]

**Layout das duas telas** [proposta; ajustar se vier um protótipo]
- Iguais à tela de carregamento (seção 5): fundo `#008EB5` e o logo "a" no mesmo lugar.
- No lugar dos 3 pontos, a mensagem em **duas linhas**, Roboto 14, branca, sem fundo, centralizada em x = 120, topos em y 100 e 117 (ex.: "Você já pode desligar" / "o seu equipamento.").

### Pop-up do sistema (definido em 2026-12-18; redesenhado em 2026-12-19, aprovado no aparelho)
Um só desenho para todos os avisos do sistema e dos apps. O app (ou o sistema) escolhe só **a categoria, o título e a mensagem** (e se o "Não" é o caminho indicado); o ícone, o × e os botões vêm da categoria, sem como mudar.

**API:** `ui.popup{ categoria = "alerta", titulo = "Atenção", mensagem = "...", nao_vermelho = false }` devolve a escolha: `"sim"`, `"nao"`, `"cancelar"` ou `"ok"`. Categorias em Lua: `alerta`, `decisao`, `erro`, `bloqueio`, `sucesso`, `info`.

**Categorias**

| Categoria | Ícone (`img/`) | × no canto | Botões (da esquerda para a direita) |
|---|---|---|---|
| **Alerta** (atenção) | `warning.svg` | sim | Cancelar · Não · Sim |
| **Decisão** (condição) | `warning.svg` (o mesmo do Alerta) | **não** (não dá para sair sem escolher, nem com Esc) | Não · Sim |
| **Erro** | `cancel.svg` (círculo com X) | sim | Ok |
| **Bloqueio** (não permitido, ex.: sem permissão de administrador) | `block.svg` (círculo cortado) | sim | Ok |
| **Sucesso** | `priority.svg` (quadrado com ✓) | sim | Ok |
| **Informação** (ajuda de uma tela) | `info.svg` (círculo com "i") | sim | Ok |

- **A primeira letra de cada botão é o atalho e aparece sublinhada**: S = Sim, N = Não, C = Cancelar, O = Ok. Em inglês: Yes, No, Cancel, Ok (Y, N, C, O); em espanhol: Sí, No, Cancelar, Ok.
- **Esc** e a tecla **X** fazem o mesmo que o ×: no Alerta, valem "Cancelar"; nos de Ok, valem "Ok". Na Decisão não fazem nada. **Opt + I** também fecha a Informação.
- **Mensagem longa:** mostra **5 linhas**; o **▼** (na cor padrão, 9×8, embaixo à direita do texto) leva à tela seguinte. No fim do texto ele vira **▲**, que volta ao começo. **↓ / ↑** (ou `.`, `>` e `;`, `:`, **sem o Fn**) descem e sobem uma tela; sem mais texto para descer, ↓ leva aos botões, e ↑ nos botões volta ao ▼ / ▲. Até 48 linhas (o resto é cortado, com aviso no log). Aceita `\n` para começar um parágrafo.
- **Foco:** o seletor padrão (seção 5) antes do ▼ / ▲, do × ou do botão em foco. **Tab** passa, nesta ordem: ▼ / ▲ (se a mensagem não couber), o botão principal (Sim ou Ok), os outros botões da direita para a esquerda (Não, Cancelar) e o ×. **Com o Não em vermelho, ele vem antes do Sim.** O foco começa no primeiro da ordem. **← / →** (ou `,` e `/`) andam pelos botões; **Enter** aperta o item em foco.
- Enquanto o pop-up está aberto, só as teclas dele funcionam (os atalhos com Opt continuam valendo, seção 5).

**Layout** (protótipo de 2026-12-19)

| Elemento | Geometria | Cor (tema claro) |
|---|---|---|
| Fundo atrás do pop-up | a tela de trás **escurecida 50%** (cada canal pela metade, puxado para o preto) | — |
| Caixa | x 5, y 5, 230×125 (5 px das bordas), **raio de 3 px**, borda de 1 px | fundo `#FFFFFF`; borda na **cor padrão** |
| Título | **Roboto Medium 12**, x = 11, topo em y = 8; termina antes de x = 205 (corta com "…") | `#333333` → `0x3186` |
| × | `close_small.svg` em 14×14 (o X fica com ~6 px, como na referência), x 217, y 8 | `#333333` |
| Ícone | 32×32 (o de informação, 33×33) em x 12, y 34 | ver abaixo |
| Mensagem | **Roboto 12**, x = 54, largura de 152 px, **5 linhas** de 14 px a partir de y = 26, quebra por palavra | `#333333` |
| ▼ / ▲ | triângulo 9×8 em x 216, y 85 | cor padrão |
| Linha | x 13 a 226, y = 102, 1 px | cor padrão |
| Botões | **Roboto Medium 12**, topo em y = 109, **alinhados à direita** (o último termina em x = 221), 14 px entre eles; a primeira letra sublinhada | Cancelar e Não `#333333`; Sim e Ok na cor padrão; Não em vermelho quando indicado (`nao_vermelho`) |

- A borda, a linha, o ▼ e os botões principais **seguem a cor padrão**: quando a conta trocar a cor de destaque, mudam junto.
- Na referência o raio pedido era de 30 px, mas o canto dela mede ~3 px no aparelho e 30 px cortaria o título e o ×: ficou 3 px (decidido em 2026-12-19).
- Na referência o × de 10 px ficava com ~4 px de traço e sumia: o quadro passou a 14 px.

**Ícones** (decidido em 2026-12-19): vêm dos SVGs de `img/` (Material Symbols). A CLI rasteriza cada um como **máscara de cobertura** (1 byte por pixel, ~1 KB cada, embutida no firmware) e o núcleo pinta na cor do tema na hora, sobre o fundo liso da caixa.

| Ícone | Tema claro | Tema escuro |
|---|---|---|
| Alerta e Decisão | `#F9A454` → `0xFD2A` | `#FDDABA` → `0xFED7` |
| Erro e Bloqueio | `#BA0000` → `0xB800` | `#FF7D7D` → `0xFBEF` |
| Sucesso | `#33CC33` → `0x3666` | `#ADEBAD` → `0xAF55` |
| Informação | cor padrão `#008EB5` | a cor padrão clareada |

- As cores escuras são as claras com **a mesma subida de claridade do vermelho** (`#BA0000` → `#FF7D7D`: ~60% do caminho até o branco, em HSL). A da Informação é calculada na hora, porque a cor padrão pode mudar.

**Desenho na tela**
- **A tela do Cardputer devolve os pixels pela SPI** (testado em 2026-12-19: o que se escreve é lido igual). O pop-up lê a tela em faixas de 8 linhas (~3,8 KB, liberados em seguida), escurece e devolve. Sem RAM para a faixa, usa um cinza escuro liso.
- Ao fechar, quem chamou **redesenha a tela de baixo** (a área da caixa se perdeu).
- O fundo da caixa é liso, então o texto suavizado é montado sobre a cor da caixa, sem ler nada do SD.
- **Tema escuro:** caixa `#333333`, título, mensagem, Cancelar e Não em `#E6E6E6`; borda, linha, ▼ e Sim/Ok na cor padrão. [ABERTO: a cor do × no tema escuro; por enquanto `#E6E6E6`.]
- **Teste sem apagar nada:** `popup alerta|decisao|nao|erro|bloqueio|sucesso|info` no shell da serial mostra o pop-up por cima da tela atual (`nao` = Decisão com o Não em vermelho). A tela de baixo não é redesenhada ao fechar.

**Usos já definidos**
- **Senha errada** (login e desbloqueio): Erro, "Senha incorreta", com a mensagem "A senha digitada não confere." e, quando houver, a espera crescente (9.9). Antes do login, o pop-up já usa o tema da conta mostrada na tela de senha.
- **"Tudo o que estiver aberto será salvo"** (trocar de conta, desligar, dormir): Alerta. Sim continua; Não, Cancelar, Esc ou × ficam onde estavam.
- **"Deseja salvar?"** ao fechar um app (seção 7): Decisão, com Sim e Não.
- **"Continuar sem senha?"** no setup (seção 10): Decisão.

### Letras de atalho e caixas de texto (2026-12-23; vale por cima do que as outras seções dizem sobre sublinhados)
- **Todo botão e item de menu tem uma letra sublinhada**, e apertá-la vale como o Enter nele. Uma função só escolhe: `atalho::escolher` (`firmware/src/ui/atalho.h`). Na ordem da lista: a primeira letra; ocupada, a primeira de outra palavra; sem nenhuma, uma letra seguinte. Ficam sem letra os valores, os nomes de redes e de contas e a lista de fusos (lá a letra pula para o país).
- **Caixa de texto:** a tela abre com o ▶ apontando para a caixa, sem digitar ("Enter: digitar"); as letras de atalho funcionam. **Enter** começa a digitar, Enter de novo confirma e **Esc** para de digitar. As senhas de entrar e de desbloquear digitam direto.
- No Lançador e na lista de apps, digitar uma letra não começa mais a busca: ela abre o item.
- **Status:** sem bateria. Enter no Wi-Fi liga ou desliga de verdade; **segurar o Enter** abre as configurações dele. O Bluetooth abre a tela dele e o Aurium Remote abre o app.
- **Setup:** o título da tela de idioma segue o idioma em foco; o nome do aparelho vazio vira o modelo ("M5 Cardputer").

## 6. Orçamento de RAM (regra fixa)

- Considerar **~200–300 KB livres** para SO + apps depois de Wi-Fi, BT e sistema.
- **Nada de framebuffer da tela inteira** (custaria ~65 KB).
- **Desenho direto**: a imagem vai do SD para a GRAM da tela em faixas e a memória é liberada. O wallpaper é desenhado uma vez e fica na tela.
- **Dirty rectangles**: quando algo muda sobre o wallpaper, reler do SD só o pedaço do fundo daquela área e redesenhar só ela.
- Bluetooth com **NimBLE**. Desligar o BT devolve a memória de verdade.
- Regras do Bluetooth (detalhes em 9.1):
  - começa desligado;
  - com **"Receber mensagens do celular"** ligada, fica ligado direto (~50–55 KB de RAM ocupados enquanto isso);
  - sem essa opção, desliga sozinho após 5 min de uso + 2 min sem tráfego, devolvendo a RAM.
- **Medido com a pilha de verdade** (2026-12-23, NimBLE 2.5): ligado custa **49 KB**, devolvidos ao desligar; desligado, ~7 KB fixos. O bloco fixo reservado não foi preciso.
- **Um app que não cabe junto com o Bluetooth o pausa** (`bluetooth::pausar`): ele sai antes de o app abrir e volta quando o app fecha (o celular reconecta sozinho). Vale quando a RAM livre é menor que o `memoria_kb` do app + 60 KB. Na prática, os jogos. Downloads continuam com os dois rádios ligados.
- **Wallpapers em RGB565 cru** (`.raw`, 240×135×2 ≈ 65 KB cada no SD), nunca PNG/JPEG no aparelho: assim os dirty rectangles leem só as linhas/colunas necessárias, gastando poucas centenas de bytes de RAM. A CLI `aurium` converte imagens comuns para esse formato no PC.
- **HTTPS/TLS custa ~40–50 KB por handshake (mbedTLS).** Regras:
  - **Downloads grandes** (Loja, Aurium Update, pacotes pós-setup, Recuperação) **suspendem o app em primeiro plano** e mostram uma tela de progresso.
  - **Um rádio nunca desliga o outro** (decisão do mantenedor, 2026-12-17): download grande pelo Wi-Fi não desliga o Bluetooth, e transferência pelo Bluetooth não desliga o Wi-Fi. A memória do TLS vem do app suspenso.
  - Pedidos HTTPS pequenos de apps só são liberados se houver RAM livre suficiente para o TLS; senão a API devolve erro de memória (o app não trava).
- **Limite de memória por app** no runtime Lua. App que estourar o limite é encerrado, e o sistema segue de pé.
  - **Faixa provisória: 120–150 KB por app** (2026-12-17). Vem de ~206 KB livres com Wi-Fi + BT conectados (9.1), menos uma estimativa de 50–80 KB para o próprio sistema.
  - O valor exato é **fixado quando o núcleo existir** e o consumo real do sistema for medido. Até lá, apps de exemplo e a documentação devem caber em **120 KB**.
  - **O limite vale para o pico na RAM**, o que o app segura ao mesmo tempo, e **não para o tamanho do app no SD**. Um app pode ter vários MB de imagens e dados no cartão.
  - Para isso, a API oferece funções que **leem do SD aos poucos**, sem passar o arquivo inteiro pela memória do app:
    - desenhar uma imagem do SD direto na tela, em faixas;
    - ler só as linhas N a M de um arquivo, para listas paginadas.

    Carregar um arquivo grande inteiro (ex.: um JSON com milhares de itens) estoura o limite. O guia de design ensina a soltar referências para o coletor de lixo do Lua liberar a memória.
  - O manifesto declara o **pico de memória estimado** do app (`memoria_kb`), medido no simulador. O sistema usa esse valor para saber se precisa liberar memória antes de abrir o app (ver 7).
  - **Tela azul** (refeita em 2026-12-23; `ui/tela_azul.*`; no lugar do `:'(`): aparece quando um app passa do limite e, no reinício seguinte, quando o próprio sistema travou (erro ou laço sem fim). **O aparelho fica preso nela**: nenhuma tecla funciona, e só sai desligando e ligando pela chave.
    - Fundo `#1C5FA8`. À esquerda, uma chave em pé (32×62 em x 24, y 34) que desce do On ao Off e volta. À direita (x = 80): "O Aurium parou" ou "<App> parou" (Roboto 18; nome comprido, Medium 14), três linhas de instrução em Roboto 12, "Tire antes o cabo USB." quando há cabo (ele também alimenta o aparelho) e, em y = 117, o detalhe (memória usada, ou o endereço do erro).
    - A memória do app e o Bluetooth são soltos antes de desenhar. O shell da serial continua atendendo.
    - **Testar:** `travar memoria`, `travar sistema` ou `travar laco` no app Terminal (sempre) ou na serial (modo desenvolvedor).
  - **O código do app é lido do disco aos poucos** (2026-12-23, 0.0.9): o texto inteiro na memória não deixava um app de 34 KB abrir. Um app grande se divide em vários `.lua` e abre a parte em uso com `pacote.codigo()`. Com um app grande aberto, ou um pacote sendo baixado, a ligação parada do Aurium Remote não volta (`m5remote::Segurar`).
  - **O lixo do Lua é limpo antes de faltar RAM ao aparelho** (0.0.10): com menos de 36 KB livres, o alocador recusa uma vez e o Lua limpa na hora; os últimos 14 KB nunca são do app. (0.0.11) Os objetos de até 128 bytes ficam juntos em páginas de 512 bytes (eram de 1 KB até a 0.0.14), porque cada `malloc` gasta uns 16 bytes a mais; e cada parte do app, depois de compilada, vai para a flash e volta compacta (`/lua<n>.part` no C:, só com o app aberto). Um app com `memoria_kb` de 100 ou mais usa uma faixa menor no `ui.quadro`. (0.0.12) A `resizebox` do `lib/lua/src/lauxlib.c` foi mudada para também limpar e pedir de novo: sem isso, juntar textos (`..`, `table.concat`) com pouca RAM dava tela azul. Manter a mudança ao atualizar o Lua. A cada novo mínimo de RAM livre, uma linha `[app:<id>] usa ...` sai na serial.
  - **App que não cabe junto com o acesso remoto** (2026-12-24) [falta testar no aparelho]: com alguém acessando o aparelho, uma Decisão pergunta se encerra o acesso e abre o app. O Sim solta a ligação (~45 KB) e o sistema mede de novo: se ainda faltar RAM, avisa e não abre.
  - O ocorrido é gravado em `/logs/`.
  - Vale igual no aparelho e no simulador (12.5).
- O SD **não** é usado como memória virtual (lento e se desgasta). Ele serve para arquivos, cache e estados salvos.

## 6.1 Segurança de rede e USB (aplicada em 2026-12-19)

Objetivo: o aparelho não pode ser invadido pela rede nem servir de ponte para a rede local ou para o PC ligado nele.

- **Nada escuta na rede**, com uma exceção: depois que um PC foi marcado como **computador seguro** no aparelho, o Aurium Remote atende na porta TCP 41931, só para a mesma sub-rede e só para PCs que provem ter a chave recebida no aceite (HMAC-SHA256). O modo central (seção 3) usa a mesma porta e a mesma chave. [ABERTO: a sessão na rede local ainda não é criptografada, a chave passa pelo servidor na primeira vez, e pelo cabo USB o primeiro acesso também pede o pop-up; rever antes de uma versão pública.] O Aurium Remote (seção 3) é uma ligação que **sai** do aparelho para o servidor (`wss://`, com as raízes gravadas no firmware), só com o app aberto ou numa sessão, e **todo acesso passa pelo pop-up de Decisão** no aparelho. O Wi-Fi fica só em modo estação (sem ponto de acesso), e não há mDNS, UPnP nem servidor HTTP. [ABERTO: o servidor vê a tela e as teclas (falta criptografia de ponta a ponta); a ligação do Remote ainda não passa por `rede::conferirDestino`, porque o modo de teste (`remote servidor ... ws`) fala com o `wrangler dev` na rede local.]
- **Pedidos que saem só vão para a internet** (`firmware/src/core/rede.h`): depois de conectar, o sistema confere o IP de verdade da conexão e derruba se for da rede local (privado, loopback, link-local, CGNAT, multicast, reservado). Isso barra também o "DNS rebinding" (um nome público que resolve para o roteador ou o PC). **Toda API de rede futura (a permissão `net` dos apps) tem que passar por aí.** Acesso à rede local, se um dia existir, será uma permissão separada.
- **Respostas de servidores têm tamanho limitado:** linhas de cabeçalho de até 256 bytes, até 48 linhas, corpo com o máximo do item (`pacotes.cpp`) ou 256 bytes (ip-api). Um servidor ou alguém no meio do caminho não consegue encher a RAM.
- **Downloads:** HTTPS só com a raiz ISRG Root X1, hostname conferido pelo TLS, SHA-256 gravado no firmware, sem seguir redirecionamentos. O **ip-api** é HTTP sem TLS: a resposta é só uma sugestão, e o fuso tem que estar na tabela do firmware (caracteres e deslocamento conferidos).
- **NTP** não é autenticado: alguém na rede pode atrasar ou adiantar a hora. Nada de segurança depende da hora por enquanto (licenças e certificados com validade terão de levar isso em conta).
- **Shell pela USB:** quem está do outro lado do cabo pode ser qualquer PC, ou um programa malicioso nele. **Fora do modo desenvolvedor**, só `help`, `ver`, `free`, `uptime`, `df` e `reboot`. Arquivos, contas, `fabrica`, `previa`, `popup`, `barra`, `data`, `registro`, `tecla`, `arq-ler`, `travar` e `m5remote` exigem o modo desenvolvedor, que só um administrador liga no próprio aparelho. O `conta-testar` (que conferia senhas pela serial e permitia tentar sem limite) **saiu**.
- **O aparelho não ataca o PC pela USB:** o normal é só a serial. O teclado, o mouse e o pendrive (seção 3, 2026-12-23) só são ligados por uma ação da pessoa no aparelho, um de cada vez, com a tela deles aberta; nenhum comando da serial, da rede ou de um app os liga. No sentido contrário, um teclado USB ligado no aparelho (seção 5) faz o mesmo que o teclado dele, e nada além disso; a tela de bloqueio e a senha continuam valendo. O cofre de senhas e o deck de atalhos (seção 13) seguem a mesma regra.
- **Apps em Lua** não têm rede, arquivos (`io`, `os`), `require`, `debug`, `load`, `dofile`, `loadfile` nem `string.dump`.
- **Limites honestos:**
  - A porta USB também dá acesso **JTAG** (ler a flash e a RAM, inclusive a NVS com os hashes de senha e as redes Wi-Fi). Isso exige ter o aparelho na mão. A proteção seria a **criptografia da flash + Secure Boot** do ESP32-S3, que queimam eFuses e não têm volta: **decidido em 2026-12-20 não usar** (o aparelho continua aberto para outros firmwares). O que protege as senhas é o hash lento (9.9).
  - O SD continua legível em outro computador (7.1).

## 7. Multitarefa: suspensão em JSON (ilusão de vários apps abertos)

- Só o app em primeiro plano fica na RAM.
- Ao trocar de app, o sistema chama `on_suspend()`. O app devolve uma tabela com o seu estado (tela atual, textos, cursor, posição de rolagem), que é salva como JSON em `/tmp/<app_id>/state.json`, e o app é descarregado da RAM.
- Ao voltar, o sistema limpa a tela, carrega o app, chama `on_resume(state)` e o app redesenha a partir do JSON.
- **Alt+Tab** abre a lista de apps suspensos para alternar.
- Gravar o estado **só na troca de app** (e não a cada tecla), para poupar o SD.
- Exceção: o que precisa continuar rodando de verdade (rádio tocando, download, gravação) vira **serviço em segundo plano** e ocupa RAM enquanto estiver ativo.

### Áudio em segundo plano (decidido em 2026-12-17)
- A música **continua tocando de fundo** ao trocar de app. Quem toca é um **serviço de áudio do núcleo em C++** (transmissão + decodificador, estimado em 40–80 KB, a medir). Essa memória é **cobrada do sistema, não do limite do app**.
- **Falta de memória ao abrir um app:**
  1. Se o app a abrir (pelo `memoria_kb` do manifesto) não cabe junto com o áudio, o sistema **grava o estado da música em JSON** (`/tmp/<app_id>/state.json`: o que tocava, posição, volume), **para o áudio**, libera a memória e abre o app.
  2. Depois que o app terminou de carregar, o sistema lê o JSON e **retoma a música em segundo plano**, se houver memória livre. Se não houver, ela fica pausada até liberar (o app fechar ou ser suspenso).
  3. Enquanto a música estiver pausada por falta de memória, a barra superior mostra um **ícone de pause (⏸)**. Ele some quando a música volta a tocar.
  - Rádio ao vivo não tem "posição": ao retomar, a transmissão recomeça do ponto atual. Arquivos do SD retomam de onde pararam.
- **Só um app de música toca por vez.** Ao dar play num, o outro grava o estado em JSON, para a música e **espera o usuário dar play de novo**: não retoma sozinho.

### Pasta temporária
- `/tmp/` guarda os estados e rascunhos não salvos enquanto o aparelho está ligado.
- É **apagada no boot**: desligou sem salvar, perdeu.
- Ao fechar um app com dados não salvos: perguntar **"Deseja salvar? Sim / Não"**.
  - Não → apaga o `/tmp/<app_id>/`.
  - Sim → salva em `/documentos/` (ou subpasta escolhida pelo usuário).

## 7.1 Estrutura de pastas no SD (estilo Linux)

> **Dois discos (2026-12-21; plano em `docs/PLANO_ARMAZENAMENTO.md`):** o sistema fica todo na flash e funciona **sem o cartão**.
> - **C: (memória interna):** a parte `spiffs` da flash (2,6 MB desde a 0.0.13), formatada como LittleFS. Guarda `/config`, `/system/lang` e, de cada conta, `config/`, `tmp/`, `sessao/` e os **Documentos do C:**. Código: `firmware/src/core/drives.h` (a rota é pelo caminho).
> - **D: (cartão SD, opcional):** documentos, gravações, dados dos apps, a Lixeira, `/cache`, `/logs` e `/instalar`.
> - **Apps** podem ficar em `/apps` de qualquer um dos dois (5.ª etapa do plano); sem o cartão, os do D: não aparecem.
> - **Tabela própria desde 2026-12-23** (`firmware/particoes.csv`): sistema 4,5 MB (uma cópia só), recuperação 768 KB, C: 2,6 MB, NVS. A reserva do sistema fica no cartão (9.11).
> - A árvore abaixo continua valendo para o cartão; o que é do C: está marcado.

Tudo fica no microSD, com a raiz `/` sendo a raiz do cartão.

```
/
├── system/        arquivos do sistema: wallpapers, fontes, ícones, sons
│   └── lang/      pacotes de idioma do sistema (pt.json, en.json, es.json)
├── config/        configurações do aparelho todo (settings.json: hora, fuso, nome do equipamento...)
├── apps/          apps instalados (código assinado, somente leitura)
│   └── <app_id>/  ex.: /apps/controle_remoto/ → manifest.json, main.lua, icon, assets, lang/, assinatura
├── usuarios/      uma pasta por conta (ver 9.13)
│   └── <usuario>/
│       ├── config/       preferências da conta (tema, fundo, cor da barra, idioma)
│       ├── data/         dados que cada app grava para esta conta
│       │   └── <app_id>/ ex.: data/controle_remoto/ → códigos IR aprendidos
│       ├── documentos/   "Meus Documentos" da conta
│       │   ├── textos/
│       │   └── gravacoes/
│       ├── tmp/          estados suspensos e rascunhos não salvos (apagada no boot)
│       └── sessao/       apps guardados ao trocar de conta, desligar ou dormir (não é apagada no boot; ver 9.13)
├── instalar/      pacotes .aup copiados pelo usuário; o sistema oferece instalar ao detectar
├── cache/         catálogo da loja e downloads em andamento
└── logs/          logs do sistema
```

Regras:
- **Caminhos vistos pelos apps:** neste documento e na API, `/data/<app_id>/`, `/documentos/` e `/tmp/<app_id>/` são **sempre da conta que está usando o aparelho**. O sistema traduz para `/usuarios/<usuario>/...`, e o app nunca vê nem escolhe a conta. Um app instalado é o mesmo para todos, mas cada conta tem os próprios dados nele.
- `/config/` guarda só o que vale para o aparelho todo (hora, fuso, nome do equipamento). As preferências de cada conta ficam em `/usuarios/<usuario>/config/`. Redes Wi-Fi, senhas e pareamentos continuam na NVS (ver abaixo).
- `<usuario>` é um identificador interno sem espaço nem acento, gerado ao criar a conta; o nome que aparece na tela pode ter acento e ser trocado.
- `app_id` sem espaço nem acento, em minúsculas (`controle_remoto`, `gravador`).
- **Código e dados separados:** o app nunca grava em `/apps/<app_id>/`, só em `/data/<app_id>/`. Assim, uma atualização troca o código sem apagar os dados, e a assinatura do pacote continua válida.
- Desinstalar remove `/apps/<app_id>/` e pergunta se deve apagar `/data/<app_id>/` também.
- A sandbox só deixa o app ler/gravar em `/data/<app_id>/`, `/tmp/<app_id>/` e, com a permissão `docs`, em `/documentos/`.

Segurança (o SD sai do aparelho e pode ser alterado em outro computador):
- A **chave pública da loja fica gravada no firmware (flash)**, nunca no SD. Se ficasse no SD, bastaria trocá-la para aceitar apps falsos.
- **Verificação de integridade em camadas** (para pegar arquivos alterados no SD depois de instalados sem deixar a abertura lenta):
  - **Na instalação:** confere a assinatura do pacote inteiro e grava o **hash SHA-256 de cada arquivo** numa lista protegida (dentro do pacote assinado).
  - **Em toda abertura:** confere o hash do `manifest.json` e do `main.lua`.
  - **Assets:** cada um é conferido **no momento em que é carregado** (hash calculado durante a leitura). Arquivo divergente = erro e o app é bloqueado.
- **Redes Wi-Fi salvas (com senha), hash da senha do usuário e chaves de pareamento Bluetooth ficam na NVS (flash)**, nunca no SD, para não ficarem legíveis por quem tirar o cartão.

## 8. Gerenciador de tarefas (nativo)

> **Layout "Mapa"** [proposta B, escolhida pelo mantenedor em imagem e programada em 2026-12-23 (`ui/app_tarefas.*`); falta testar e aprovar no aparelho]. Imagens e script: `docs/propostas/gerenciador_*`. Vale por cima da regra antiga de que nenhum serviço podia ser encerrado.

- Abre com **Opt + Del**, pelo Lançador e por Configurações → Armazenamento. É uma janela: Minimizar e Fechar na barra.
- **Um app minimizado não ocupa RAM** (seção 7): aparece como "Pausado". Quem ocupa são os serviços e o sistema.
- **Itens, nesta ordem:** os apps abertos da conta (o mais recente primeiro, até 12), Aurium Remote, Bluetooth, Wi-Fi e Sistema. Um serviço desligado não aparece.

| Elemento | Geometria (tamanho Pequeno) | Cor |
|---|---|---|
| KB livres | Medium 26, x = 10, topo em y = 15 | texto |
| "KB livres" | Leitura, 5 px depois do número, topo em y = 26 | texto |
| Mapa | 20 × 4 quadrados de 9×8, x 10 + 11 × coluna, y 47 + 10 × linha | ver abaixo |
| Nome do item em foco | Informação, x = 10, topo em y = 89 | texto |
| KB dele, ou "Pausado" | Leitura, 8 px depois do nome, mesmo topo | apagado |
| Ação | Informação, termina em x = 228, topo em y = 89, primeira letra sublinhada | `seletor::cor()` |
| Ícones | 7 por tela, centros em x 24 + 31 × posição, y = 120; apps com 16 px (20 em foco), serviços em SVG com 14 px (18 em foco) | os SVGs na cor do texto |
| Seta de seleção | a padrão, começa 17 px antes do centro do ícone | a padrão |

- **Mapa:** cada quadrado vale 1/80 da RAM que o sistema administra (~4 KB). Enche a partir do Sistema, depois Wi-Fi, Bluetooth e Remote; o resto é livre. Em uso: cheio na cor do trilho. Do item em foco: cheio em `seletor::cor()`. Livre: só o contorno, na cor do trilho. Um app pausado não acende nenhum.
- **Ícones dos serviços:** `hub.svg`, `bluetooth.svg`, `launcher/wifi.svg` e `deployed_code.svg` (Sistema).
- **Teclas:** o foco começa no primeiro item. ← / → andam pelos ícones; com mais de 7, a fila rola de um em um. **Enter**, a letra sublinhada ou **Del** fazem a ação. ↑ ou Tab vão para a barra e ↓ volta. **Esc** fecha.
- **Ações:** nos apps, **Encerrar** ("Close", "Cerrar"), com uma Decisão (Não em vermelho) avisando que o que não foi salvo será perdido; as janelas do sistema fecham sem perguntar, porque só guardam o lugar em que estavam. Nos serviços, **Desligar** ("Turn off", "Apagar"), igual à chave de cada um nas Configurações. **O Aurium Remote** fica desligado até a pessoa abrir o app ou reiniciar (`m5remote::pararAteAbrir`), também para os computadores seguros (com um deles na lista, pergunta antes); o acesso pelo cabo USB continua. O **Sistema** (barra, notificações, núcleo) não tem ação. Depois da ação, o foco vai para o item seguinte.
- **Textos:** "KB livres" ("KB free", "KB libres"), "Pausado" ("Paused", "En pausa"), "Sistema" ("System", "Sistema").
- **Redesenho:** ao mudar o foco, só os quadrados do item de antes e do novo, a linha do nome e os dois ícones. A RAM livre é relida a cada 2 s, e o número e o mapa só mudam se o valor mudou. Fundo liso, sem buffer.
- **Números:** a RAM livre é medida. O gasto de cada serviço é uma **estimativa** (Bluetooth 49 KB, Remote 45 KB, Wi-Fi 36 KB); o Sistema é o que sobra da conta.
- [ABERTO: conferir o gasto do Wi-Fi (os 36 KB vêm do que sobrou ao desligá-lo, em 2026-12-23; a serial mostra quanto ele devolve); e a pergunta "Deseja salvar?", porque fechar um app suspenso ainda não roda o `on_close()` dele.]

### As quatro páginas (2026-12-23) [escolhidas pelo mantenedor em imagem e programadas; falta testar e aprovar no aparelho]
O que está acima é a primeira página, **Tarefas**. Desenhos: `docs/propostas/gerenciador2_*`. Código: `ui/app_tarefas.cpp` (moldura e abas), `ui/tarefas_paginas.*`, `core/desempenho.*`, `core/inicio.*` e `core/dispositivos.*`.

| Abas | Geometria | Cor |
|---|---|---|
| Ícones (Tarefas `apps.svg`, Desempenho 4 barras por código, Ao ligar `power.svg`, Dispositivos `settings_input.svg`) | 13×13, x 163 + 18 × posição, y = 17; com 3 abas, encostam na direita | a atual em `seletor::cor()`; as outras, apagado |
| Traço da atual | 13×2 em y = 32 | `seletor::cor()` |
| Foco | contorno 17×15, raio 2, em x − 2, y 16 | texto |

- **Teclas** (valem por cima das de cima): ↑ no primeiro item, ou Tab, sobem para as abas; nelas ← / → trocam a página na hora, ↓ ou Enter descem, ↑ ou Tab vão para Minimizar e Fechar. Esc fecha. Minimizar guarda a página.
- **Desempenho:** número em Medium 26 (x 10, y 15) com a legenda; gráfico do último minuto em x 10, y 47, 218×48 (linha em `seletor::cor()`, área a 30%, pontilhado nos quartos); embaixo (y 96) o período e o detalhe; em y 116, CPU, Memória e Wi-Fi (x 24, 88 e 172), trocados com ← / →. Uma amostra por segundo, sempre, mesmo com a janela fechada (menos de 1 KB de RAM).
  - **CPU:** medida pelo tempo em que os dois núcleos ficam ociosos, conferido a cada ms. Não dá para dizer de qual app é. **Wi-Fi:** os bytes que passam pela rede; o topo do gráfico se ajusta ao pico (mínimo de 10 KB/s) e está escrito embaixo.
- **Ao ligar:** só com o **modo desenvolvedor** ligado e numa conta de **administrador**; senão, a aba não aparece. Lista (5 linhas, centros em y 53 + 17 × linha) com Wi-Fi, Bluetooth, Aurium Remote (só se houver um computador seguro) e os apps, cada um com os KB e uma chave; Enter troca.
  - Os apps são da conta (`config/inicio.json`, até 12) e os serviços, do aparelho (`inicio_wifi`, `inicio_bluetooth`, `inicio_remote`; sem escolha, voltam como estavam). **Só o último app ligado abre na tela**; os outros ficam minimizados, sem ocupar RAM.
  - O número do alto é a previsão da RAM livre. Se sobrarem menos de 40 KB, a chave não liga e um pop-up de Bloqueio diz quantos KB faltam e o que desligar. É uma **estimativa**.
  - Se o aparelho desligar até 30 s depois de abrir os apps, na próxima vez eles não abrem e um aviso explica: um app que trava não prende o aparelho.
- **Dispositivos:** 11 peças (Cartão SD, Wi-Fi, Bluetooth, Tela, Bateria, Alto-falante, Teclado, Memória interna, Infravermelho, Microfone, USB), 6 por tela (centros em y 44 + 16 × linha), as com erro primeiro. À direita: OK, Desligado, Sem cartão, Testar ou **Com erro** (vermelho, com `warning.svg`). Enter abre a ficha: ícone de 20 px em (12, 19), nome em Título, dados a partir de y = 44 (17 px entre eles) e os botões em y = 121.
  - **Todas têm Reconectar**, sem reiniciar o aparelho (`dispositivos::reconectar`): desliga e liga de novo a parte do sistema que cuida da peça. O cartão é solto, a comunicação é religada e ele é montado outra vez; a energia dele não dá para cortar por programa, então um cartão travado de vez ainda pode pedir que se tire e coloque. A memória interna é remontada e **nunca** formatada.
  - **Testar** no Alto-falante e no Infravermelho faz e pergunta à pessoa; no Microfone, escuta. O cartão, a tela, a memória interna e a bateria são lidos de verdade ao abrir a página.
  - Wi-Fi e Bluetooth usam o mesmo chip e a mesma antena, e o programa deles vem no Aurium: a linha Atualização fala da versão do sistema.
- **Erros** (2026-12-24; uma linha por erro, escolhida pelo mantenedor em imagem; programada, falta testar e aprovar no aparelho): a quinta aba (`warning.svg`, 14×14), só com o **modo desenvolvedor** numa conta de **administrador**, como a Ao ligar. Com 5 abas, elas começam em x = 145. Desenhos: `docs/propostas/logs_*`. Código: `core/erros.*` e `ui/tarefas_paginas.*`.
  - **Lista:** título "Erros" em Informação (x 4, y 16); 6 por tela, centros em y 44 + 16 × linha: quem (x 14), o que houve (x 102; vermelho nos graves, apagado em lentidão e pouca memória) e a hora até x 228 ("ontem" ou o dia, se não foi hoje). Vêm do registro (9.12), do mais novo para o mais antigo, até 24. Avisos iguais seguidos viram um só, com a conta na ficha.
  - **Ficha** (Enter): ícone, nome em Título e a hora; embaixo, a partir de y = 42, 15 px entre as linhas: o que houve, onde (nos do sistema), memória livre na hora do erro, detalhe, as últimas teclas de comando e a versão. A mensagem de erro de um app fica por último, em até 3 linhas. ↑ / ↓ passam para o erro ao lado; Enter, ← , Esc ou Del voltam.
  - Sem erros: "Nenhum erro guardado". A lista só ocupa RAM (~7 KB) com a página aberta.
- **Botão G0 (lateral):** com o aparelho ligado, um toque **religa o teclado** e solta teclas presas, o Fn e o Aa, em qualquer tela; um bip confirma. É a saída quando o teclado trava. Não ajuda se o sistema inteiro travou.

## 9. Configurações (app nativo, coração do sistema)

### Layout e controles (definidos em 2026-12-18)
Protótipos de 2026-12-18. Tudo é navegado com o marcador de triângulo, como no setup.

**Cores** (seguem o tema da conta, 9.3; as mesmas do pop-up, seção 5):

| | Tema claro | Tema escuro |
|---|---|---|
| Fundo | `#E6E6E6` → `0xE73C` | `#333333` → `0x3186` |
| Textos e marcador | `#333333` → `0x3186` | `#E6E6E6` → `0xE73C` |
| Valor atual de um item (ex.: "3 min") | `#827E7E` → `0x83EF` | `#A1A1A1` → `0xA514` |

- Com a **barra superior** normal em cima (seção 5). O retângulo preto do protótipo era só o lugar dela.

**Menu principal**
- Os 13 itens (9.1 a 9.13), **4 por tela**, em Roboto 18, alinhados à esquerda em x = 24, topos em y 22, 48, 74 e 100 (26 px entre linhas). Com mais itens, a lista rola de um em um.
- **Marcador:** o **seletor padrão** (seção 5, "Seletor"), 4 px antes do texto (x 15 a 19).
- **Layout de janela** (protótipos de 2026-12-20, aprovados no aparelho; vale por cima das medidas desta subseção): fundo branco (tema escuro `#333333`), no estilo da janela de pastas (seção 11). A barra superior tem **Minimizar** e **Fechar** (`barra::definirJanela`). Embaixo dela, o **caminho** (breadcrumb) em Roboto 12, x = 5, topo em y = 15 ("Configurações/Wi-Fi", com "…/" no começo se não couber), a **busca** (`search.svg`, 14×14, depois de um separador em x = 225; Enter mostra "Em breve") e uma linha em y = 29 (`#999999`, escuro `#7B7D7B`).
  - **Menu principal:** na linha de lista padrão (seção 5): ícone de 12 px em x = 14 (Material Symbols de `img/`, na cor do texto), texto em x = 30, 16 px entre linhas, 6 itens por tela.
  - **Teclas da janela:** Tab passa lista → busca → Minimizar → Fechar; ↑ no primeiro item vai à busca, e da busca ao Minimizar. **Opt + H** minimiza (grava o item aberto em `/tmp/configuracoes/state.json` da conta e põe as Configurações nos abertos, com o resumo "Em <item>"; abrir de novo volta para ele) e **Opt + Q** fecha.
  - **Chaves** de 16×8 na **cor de destaque da conta** (`seletor::cor()`), como o ✓ e a barra de valor.
  - **Wi-Fi:** uma tela só: a chave "Wi-Fi" (com o ícone do Wi-Fi) e, com ele ligado, a seção "Redes disponíveis" com as redes em Roboto 12 (12 px entre linhas), cada uma com a **força do sinal** (`signal_1/2/3.svg`, 9×9, x = 20: 3 barras a partir de -60 dBm, 2 a partir de -75, senão 1) e o nome em x = 33; a conectada mostra "Conectada". As **redes salvas não aparecem** (ficam só para o sistema conectar sozinho).
  - **Menu principal:** depois de Personalizar vem **Bateria** (`battery.svg`): a carga, "Porcentagem na barra" (chave) e "Saúde da bateria" (chave; só administrador muda, os avisos ainda não existem).
  - **Bateria** (2026-12-21; `core/bateria.cpp`): uma página por vez, trocada com ↑ / ↓ (topo com a carga, o Ativo e a legenda; o gráfico; a previsão; as opções), com um ▼ (6×5, x 222, y 127) nas que têm mais embaixo. **Na carga, a página da previsão não aparece** (o ↓ vai do gráfico direto às opções); ela volta ao tirar da carga. Carga (ícone `battery_charging_50`), **Ativo** (tempo na bateria desde a última vez que saiu da carga acima de 90%), o **gráfico da carga** (desde a descarga antes da última carga: área clara e linha na cor de destaque, 0/50/100 à direita, horas em cima, plugue na ligação na carga e linha pontilhada nos 100%) e a **previsão** (fundo cinza arredondado: desde que saiu da carga até agora, cheio na cor de destaque, e até acabar, com 60% de transparência; a previsão é a queda média desde que saiu da carga, com pelo menos 10 min e 1%). Depois: **Consumo da bateria** (`electrical_services`), Porcentagem na barra (`width_full`) e Saúde da bateria (`health_and_safety`; ligada, mostra o aviso de 20% e 80%).
    - **Consumo da bateria:** "Consumo do dispositivo" (Tela, Wi-Fi, Bluetooth, Processador) e "Consumo por apps" (o app na tela leva a tela e o processador), cada um com a barra e a porcentagem; abaixo de 0,01% não aparece. **É uma estimativa**: o aparelho não mede a corrente de cada parte. Gasto típico em mW: tela 8 + 95 × brilho, Wi-Fi conectado 80, procurando 230, Bluetooth 35, processador 110, somados pelo tempo **sem carregar**.
    - Vale para o aparelho todo e fica no C: (`/config/bateria.json` e `/config/bateria.bin`, uma amostra a cada 2 min ligados, até 720), então continua depois de desligar. O consumo é zerado quando a carga chega a 100%.
    - **Carregando:** o clássico não tem esse sinal; o sistema conclui pelo cabo USB num computador (`HWCDC::isPlugged`) ou pela tensão subindo 50 mV em 2 min, e que saiu pela tensão caindo 50 mV. [ABERTO: num carregador de parede com a bateria cheia, a tensão não muda e a carga pode não ser notada.]
  - **Personalizar** (protótipos de 2026-12-20, aprovados no aparelho): Tela de fundo, Cores, Brilho, Tela de bloqueio e Modo desenvolvedor (só administrador), cada um com um ícone de 9 px.
    - **Tela de fundo** e **Tela de bloqueio** usam a mesma tela: a linha "Imagem de fundo" (ou "Cor sólida") com um ▼ depois do texto; Enter nela abre um painel à direita (x 113, a tela de trás escurecida 40%) com Imagem e Cor sólida; ▶ ou ▲ vão para a 🔍. Embaixo, a grade e o **Escolher** (`image_search.svg`).
    - **Imagem:** 6 miniaturas de 44×25 (3 × 2, x 37 + 47 por coluna, y 49 e 80): as duas madeiras (`dashboard.png`, padrão da área de trabalho; `wallpaper/locked.png`, padrão do bloqueio), `blocs`, `night`, `sun` e `sugar` de `img/wallpaper/`, todas embutidas no firmware e copiadas para `/system/wallpapers/`. Em foco: contorno de 2 px na cor de destaque; a que vale: 1 px na cor do texto. Enter aplica e salva na hora. **Escolher** abre a janela de pastas nos Documentos, só com pastas e imagens (.jpg, .png, .bmp), 3 itens por tela e o botão Escolher embaixo; a imagem é desenhada cobrindo a tela (sem distorcer), lida de volta da tela em faixas e gravada em `/usuarios/<conta>/config/fundo_area.raw` (ou `fundo_bloqueio.raw`).
    - **Cor sólida:** 18 cores (6 × 3, quadrados de 12 px, o seletor antes da cor em foco). **Escolher** abre **Escolha a cor** (aprovada): prévia de 110×65, caixa do código `#RRGGBB`, barra de matiz e barra da cor até o preto, e o botão Escolher.
    - Preferência `fundo_area` / `fundo_bloqueio`: -1 padrão, 0 a 0xFFFF cor sólida, -10 - i o wallpaper i do sistema, -100 a imagem própria (`fundo::daConta`).
  - **Cores** (protótipo de 2026-12-21): Tema escuro (ícone `contrast.svg`, chave), **Cor em destaque** com as 18 cores (6 × 3, as mesmas da Cor sólida; a que vale tem contorno na cor do texto) e **Escolher** (abre Escolha a cor). A cor vale na hora para a barra e para tudo o que usa a cor padrão; a antiga "Cor da barra superior" saiu.
  - **Brilho e Volume** (o item se chamava Som até 2026-12-22; protótipo de 2026-12-21): uma linha só com o ícone, o nome e a barra à direita (x 103, 122×4, cheia na cor de destaque, o resto `#A1A1A1`) e a porcentagem em Roboto Medium 12 centrada embaixo dela (topo em y = 46). ◀ / ▶ mudam 10%.
  - **Modo desenvolvedor** (2026-12-21): só aparece para administrador. Ligar abre um Alerta ("Isso pode danificar o sistema. Ao continuar, você concorda com os riscos.") com **Cancelar · Ok**; o Ok fica cinza e não vale por **10 s**, com o contador "Aguarde N s para continuar" embaixo do texto (`popup::mostrarComEspera`). Cancelar, Esc ou × não ligam. Desligar não pergunta.
  - **Apps** (protótipo de 2026-12-21, aprovado no aparelho; antes "Aplicativos"): ícone de 20 px em x 16 e o nome em Roboto 12 em x 46, 4 por tela com 24 px entre elas, o seletor antes do ícone.
  - **Aplicativos** (2026-12-21): a linha Armazenamento diz em que disco o app está ("(C:)" ou "(D:)"); Enter nela (administrador, com os dois discos) move o app para o outro disco.
  - **Aplicativos:** cada app abre uma tela com o ícone de 20 px, o nome, a versão, Armazenamento, Uso de rede e a chave Notificações (guardada em `/usuarios/<conta>/config/apps.json`; as notificações ainda não existem). Embaixo, uma ação por linha (protótipo de 2026-12-21): **Buscar atualização** ("Em breve"), **Adicionar à tela inicial** (ou Remover, se já estiver lá) e **Desinstalar** em vermelho (só administrador e só apps em Lua; pop-up de Decisão, depois a pergunta se apaga os dados; sai para todas as contas). Com o foco nas ações, o conteúdo sobe 32 px.
- **Setas sem o Fn** (2026-12-20): fora das caixas de texto, `;` `.` `,` `/` são as setas nas Configurações, com ou sem o Fn.
- No protótipo os itens estavam em x 30 e 32 e as linhas com espaços diferentes (24 px e 27 px); aqui ficam alinhados e com o mesmo espaço.
- **↑ / ↓** movem o marcador, **Enter** entra no item, **Esc / Del** fecha as Configurações.

**Tela de um item (submenu)**
- **Título** (o nome do item, ex.: "Bluetooth") em Roboto 18, x = 10, topo em y = 20.
- **Opções** em Roboto 14, x = 24, topos em y 45, 64, 83 e 102 (19 px entre linhas), **4 por tela**, rolando de uma em uma. Marcador: o seletor padrão, como no menu.
- O **controle ou o valor atual** fica à direita da opção, terminando em x = 230.
- **Esc / Del** volta para a tela anterior.
- Opções que dependem de outra (ex.: "Receber mensagens do celular" só existe com o Bluetooth ligado) **só aparecem quando fazem sentido**.

**Tudo é salvo na hora** (decidido em 2026-12-18): não existe botão "Salvar". Cada mudança vale e é gravada assim que é feita.

**Tipos de controle**

| Tipo | Desenho | Teclas |
|---|---|---|
| **Chave** (liga/desliga) | à direita da opção: retângulo arredondado 22×12 (raio 6), x 208 a 230, centrado na linha. Ligada: fundo `#008EB5` → `0x0476`, bolinha branca (raio 4) à direita. Desligada: fundo `#A1A1A1` → `0xA514`, bolinha à esquerda | **Enter** alterna |
| **Escolha** (uma entre várias) | o valor atual aparece à direita da opção; Enter abre uma tela com a lista. O item escolhido tem um ✓ à direita (duas linhas de 2 px, `#008EB5`) | **Enter** escolhe e grava; **Esc** volta |
| **Barra** (volume, brilho) | tela própria com uma linha: ícone, nome e a barra (x 103, 122×4; cheia na cor de destaque, o resto `#A1A1A1`), com a porcentagem embaixo (2026-12-21) | **→** aumenta e **←** diminui 10%; o efeito é na hora |
| **Tela própria** | uma tela nova (lista, informação ou passos) | **Enter** abre; **Esc** volta |
| **Informação** | texto em Roboto 12, uma linha embaixo da outra, como no Android | **↑ / ↓** rolam |
| **Passos** | uma pergunta por tela, como no setup (seção 10), porque a tela é pequena | **Enter** avança; **Esc** volta um passo |

**O que tem em cada item**

| Item | Opções (tipo) |
|---|---|
| **Bluetooth** | Bluetooth (chave). Com ele ligado: Receber mensagens do celular (chave), Dispositivos lembrados (tela: lista; Enter no aparelho → Esquecer, pop-up de Decisão), Buscar dispositivos (tela) |
| **Wi-Fi** | Wi-Fi (chave). Com ele ligado: Redes disponíveis (tela: lista → senha, como no setup), Redes salvas (tela: lista; Enter na rede → Esquecer, Subir, Descer) |
| **Personalizar** | Fundo da área de trabalho (tela: wallpapers ou cor sólida), Wallpaper da tela de bloqueio (a mesma tela), Porcentagem da bateria (chave), Tema escuro (chave), Cor da barra superior [ABERTO: desenho da paleta] |
| **Aplicativos** | lista dos apps instalados (em ordem alfabética); Enter no app → tela com Buscar atualização, Desinstalar e Idioma do app (escolha) |
| **Data e hora** | Hora automática (chave). Com ela desligada: Acertar data e hora (tela com data e hora; o passo 5b do setup pede só a hora). Fuso horário (escolha, a lista do setup). Formato 24 h (chave; desligada = 12 h) |
| **Região e idioma** | a própria lista de idiomas (escolha). Ao escolher, as Configurações já se redesenham no idioma novo |
| **Acessibilidade** | Tamanho do texto (escolha: pequeno, médio, grande), Borda de seleção grossa (chave) |
| **Volume** | abre direto a barra de volume |
| **Tela e bloqueio** | Brilho (barra; mínimo de 10%, para a tela não sumir), Apagar a tela (escolha), Bloquear após (escolha), Criar senha ou Alterar senha e Remover senha (passos) |
| **Armazenamento** | tela própria com o gráfico (abaixo), Gerenciador de tarefas (abre o app, seção 8), Armazenamento USB (tela) |
| **Aurium Update** | ver 9.11 |
| **Sistema** | Sobre o dispositivo (informação, com Renomear no fim), Sobre o Aurium (informação), Saúde da bateria (chave, 9.12; só administrador), Modo desenvolvedor (chave, com pop-up de Alerta ao ligar; só administrador), Recuperação (passos, 9.12) |
| **Usuários** | [ABERTO: layout fica para depois] |

**Armazenamento** [proposta; ajustar se vier um protótipo]
- Título "Armazenamento"; embaixo, uma **barra de 200×12** (x 20, y 44) dividida em retângulos, um por categoria, com a largura proporcional ao espaço: Sistema `#008EB5`, Apps `#FFC107`, Documentos `#43A047`, Outros `#A1A1A1`, Livre branco (tema escuro: `#505050`).
- Abaixo, a legenda em Roboto 12 (um quadradinho 8×8 da cor + nome e tamanho), em duas colunas, topos em y 62 e 77, e a linha "Livre: 11,6 GB de 14,8 GB".
- Depois, as opções Gerenciador de tarefas e Armazenamento USB, com o marcador.
- **Armazenamento USB:** abre uma tela "Conectado ao computador como pendrive". Enquanto ela está aberta, o sistema não usa o SD. **Esc** desconecta com segurança e volta.

Menu principal, nesta ordem:

### 9.1 Bluetooth

> **Como está no firmware** (2026-12-23; testado com um Android; `core/bluetooth.*`, `core/gadgetbridge.*`, `ui/aviso_bluetooth.*`):
> - **Tela:** a chave, Receber mensagens do celular, Como parear um celular e Celulares pareados (Enter → Esquecer).
> - **Parear:** o Gadgetbridge procura "Bangle.js Aurium"; os dois mostram **o mesmo código de 6 números** e a pessoa confirma nos dois. Um celular novo **só é aceito com esta tela aberta** e o aparelho desbloqueado; o que chega de quem não pareou é ignorado, e a ligação cai em 45 s.
> - Os celulares são de cada conta; até 6 chaves na NVS (`nimble_bond`), e excluir a conta as apaga.
> - Do celular chegam notificações, chamadas e a hora. O que ele manda é só lido como dados, nunca executado. O registro guarda só o app de origem, nunca o texto.
> - **Responder** (2026-12-23): `responderMensagem` manda `{"t":"notify","id":…,"n":"REPLY","msg":"…"}` ao Gadgetbridge, que usa o "Responder" da notificação. Só as que chegam com `"reply":true`. Telas: app Mensagens (seção 11). [ABERTO: testar com o WhatsApp e o Instagram de verdade.]
> - [ABERTO: iPhone (ANCS), controle de música e arquivos.]

- Botão **ligar/desligar**. O BT começa **desligado** e só liga quando o usuário liga.
- Opção **Receber mensagens do celular** (liga/desliga): repassa as notificações do celular para o Cardputer.
- **Dispositivos lembrados**: lista dos aparelhos já pareados (inclusive o celular), com estado (conectado / pareado em espera) e opção **Esquecer**.
- **Buscar dispositivos** para parear um novo.
- Pareamento (*bonding*): chaves na NVS. Pareado ≠ conectado: o aparelho continua pareado com o rádio desligado.
- **Regra de desligamento automático** (decidida em 2026-12-17; o BT desligado devolve a RAM):
  - **"Receber mensagens do celular" ligada + BT ligado:** o BT **não desliga sozinho**. Fica conectado direto, com a conexão aberta econômica (abaixo).
  - **"Receber mensagens do celular" desligada:** o BT serve para uso pontual (compartilhar algo).
    1. O usuário liga o BT e pareia ou conecta o aparelho.
    2. A partir da conexão, o BT fica ligado por pelo menos **5 min**, o tempo para compartilhar.
    3. Passados os 5 min, o BT desliga depois de **2 min sem tráfego**. Qualquer tráfego zera a contagem dos 2 min.
    - Se nada conectar, o BT desliga **5 min** depois de ligado, o mesmo tempo, para dar tempo de parear.
  - O usuário pode desligar o BT a qualquer momento pelo botão.
- **Estratégia de sincronização com o celular:**
  - **Decidido (medido em 2026-12-17): conexão BLE aberta em modo econômico**, com a pilha NimBLE carregada no bloco fixo de RAM. Parâmetros: intervalo de 400–500 ms, latência 4, supervisão de 6 s, pedidos só depois da descoberta de serviços (≥ 15 s conectado e ≥ 3 s sem tráfego).
  - **Duty cycling descartado** (ligar o BT a cada 15 s, reconectar, trocar dados, desligar): a conexão aberta passou no critério com folga, e o duty cycling fragmenta a RAM.
  - **Medição feita no aparelho** (prova de conceito):
    - **Quando:** logo no início, como **prova de conceito** (firmware de teste isolado), antes da base do sistema, porque o resultado pode mudar o desenho da RAM.
    - **Com o quê:** um celular **Android**. A medição de RAM usou o **nRF Connect** (Play Store), porque o Gadgetbridge não instalou pela Play Store (ver "Lado do celular"). Sem medidor de corrente USB: a comparação é **só de RAM** (heap livre, maior bloco, menor marca) lida pela serial.
    - **Critério:** fica a **conexão aberta** se, com Wi-Fi + BT ligados, sobrarem **≥ 150 KB livres** e o **maior bloco for ≥ 50 KB**. Abaixo disso, adota-se o duty cycling.
    - Firmware e script da prova: `poc/ble_medicao/` (`medir.py COM5 5`).
    - **Resultado (2026-12-17, Cardputer clássico, NimBLE-Arduino 1.4, celular Android com nRF Connect):**

      | Situação | Livre | Maior bloco |
      |---|---|---|
      | Wi-Fi conectado, sem BT | 264 KB | 248 KB |
      | **Wi-Fi conectado + conexão BLE aberta econômica (5 min)** | **menor: 206 KB** | **menor: 196 KB** |
      | Sem Wi-Fi conectado + conexão BLE aberta (5 min) | menor: 210,6 KB | menor: 200 KB |
      | Depois de ligar/desligar o BT | ~264 KB | ~196–205 KB |

      - **Critério (≥ 150 KB e ≥ 50 KB): PASSA com folga**, ~56 KB acima do mínimo.
      - **Ressalva:** o Wi-Fi estava conectado mas parado, sem HTTPS. Um handshake TLS (~40–50 KB, seção 6) com o BT conectado deixaria ~156–166 KB, ainda dentro do critério, mas com pouca margem. Como um rádio não desliga o outro (seção 6), é a suspensão do app durante downloads grandes que garante essa folga.
      - O **BT custa ~50–55 KB**. O Wi-Fi conectado, parado, custa só ~2 KB a mais que o Wi-Fi ligado sem conexão.
      - O Android **aceitou o modo econômico**: intervalo de 500 ms, latência 4, supervisão de 6 s. A conexão ficou estável por 5 min.
      - **O modo econômico só pode ser pedido depois da descoberta de serviços.** Pedido logo na conexão, o celular desiste e desconecta. Hoje a prova pede depois de 15 s conectado e de 3 s sem tráfego.
      - **Liga/desliga do BT fragmenta a RAM:** o primeiro ciclo tira ~53 KB do maior bloco, e eles não voltam. Os ciclos seguintes não pioram. Isso reforça o **bloco fixo de RAM para o BT** (seção 6).
      - **O NimBLE-Arduino 1.4 não apaga os callbacks de característica no `deinit`:** usar objetos estáticos, senão vaza ~20 bytes por ciclo.
      - **Não medido:**
        - a reconexão no duty cycling: o nRF Connect não reconecta sozinho, e com a decisão acima não é mais necessária;
        - o consumo de bateria: **não é prioridade** (decisão do mantenedor, 2026-12-17). O aparelho é carregado com frequência e o uso não é contínuo. **O recurso escasso é a RAM**, e ele decide entre as estratégias. Firmware para estimar pela tensão guardado em `poc/bateria_notif/`, se um dia precisar.
      - Logs: `poc/ble_medicao/logs/` (rodada decisiva: `medicao-20261217-124959.log`).
    - **Teste com o Gadgetbridge (2026-12-17, Android, Gadgetbridge da F-Droid, firmware `poc/bateria_notif/` modo 2):**
      - O Cardputer se anuncia como **"Bangle.js Aurium"** (Nordic UART) e o Gadgetbridge o aceita como Bangle.js. **Funcionou sem app próprio.**
      - **Hora:** sincronizada logo ao conectar (`setTime(...)`).
      - **Notificação:** chegou e apareceu na tela (`{"t":"notify",...}`, com origem, título e texto). Testada com o envio de teste do Gadgetbridge (Depuração → Enviar notificação).
      - **Reconexão:** depois de regravar o firmware, o Gadgetbridge reconectou sozinho em ~5 s. O modo econômico foi aceito.
      - O Gadgetbridge também manda pedidos que o aparelho pode ignorar (`is_gps_active`, `actfetch` de atividade física).
      - **RAM:** ~218–223 KB livres e maior bloco ~209 KB com o BT conectado e sem Wi-Fi. Cada mensagem tem poucas centenas de bytes.
      - **Precisa, no celular:** liberar o **acesso às notificações** do Gadgetbridge no Android. Sem isso ele conecta e acerta a hora, mas não repassa nada.
      - **Controle de música (parcial):** os comandos do Cardputer chegam ao celular e ele obedece. Confirmados pela serial e no celular: faixa anterior, próxima e volume +/-. Formato: `{"t":"music","n":"previous"}` (também `next`, `playpause`, `volumeup`, `volumedown`), mandado em pedaços do tamanho do MTU (o Android negociou 255).
        - **A conferir:** o play/pause (tecla P) não apareceu na serial. O usuário viu o nome da música na tela, mas a serial não registrou nenhum `musicinfo`/`musicstate` vindo do celular; repetir com o log ligado.
      - **Ainda não testado:** responder mensagens e envio de arquivos pelo protocolo do Gadgetbridge.
      - Log: `poc/bateria_notif/logs/` (`notificacoes-*.log`; só a origem, nunca o conteúdo).
- Barra superior mostra **pareado** (em espera) e **conectado** (transmitindo).
- Lado do celular:
  - **iPhone:** serviços nativos da Apple, sem app: **ANCS** (notificações), **AMS** (controle de música) e **CTS** (hora).
  - **Android (v1): compatível com o Gadgetbridge** (app gratuito e de código aberto), falando o protocolo que ele já suporta (o do Bangle.js: JSON sobre serial BLE). Não haverá app Aurium próprio para Android na v1.
    - **Atenção (visto em 2026-12-17):** o Gadgetbridge não está na Play Store. A versão "Bangle.js Gadgetbridge" que está lá não instala em Android recente ("criado para uma versão anterior"). Hoje o usuário de Android precisa instalar pela **F-Droid** ou pelo APK, o que é uma barreira para o público comum. Pesar isso ao decidir sobre o app companheiro próprio.
- **O que o celular e o Cardputer trocam:** notificações, **sincronizar a hora**, **controlar música**, **responder mensagens** e **enviar arquivos**.
  - Confirmar na prova de conceito o que cada lado cobre. O que se espera hoje:
    - No **iPhone** sem app, responder mensagens com texto e enviar arquivos não são possíveis (o ANCS só oferece ações simples, como "dispensar").
    - No **Android**, conferir quais desses o protocolo do Gadgetbridge já cobre.
  - O que nenhum lado cobrir fica para um **app companheiro próprio** no futuro.
  - Envio de arquivos por BLE é lento: serve para arquivos pequenos (textos, configurações).
- Atraso de alguns segundos nas notificações é aceitável.

### 9.2 Wi-Fi
- Botão **ligar/desligar**.
- **Redes disponíveis**: busca as redes em volta, escolher e digitar a senha.
- **Redes salvas**: toda rede conectada é lembrada (nome + senha na NVS). Ao ligar o Wi-Fi, conecta sozinho na que estiver ao alcance. Opções **Esquecer rede** e **ordem de prioridade**.

### 9.3 Personalizar
- **Fundo**: escolher entre **cor sólida** ou **papel de parede** (5+ wallpapers no SD). Padrão de conta nova: `dashboard.raw` (seção 5, "Área de trabalho").
- **Porcentagem da bateria** (chave; revisto em 2026-12-18): ligada, a barra mostra o desenho com a **porcentagem dentro** (2026-12-19); desligada, **só o desenho**. Padrão: ligada. (A opção "só a porcentagem" saiu.)
- **Wallpaper da tela de bloqueio**: o que aparece quando esta conta é escolhida no login e no bloqueio pós-login (seção 5). Padrão: `locked.raw`.
- **Tema**: claro ou escuro.
- **Cor da barra superior**: paleta de cores pré-definidas. Padrão: a cor padrão `#008EB5` (2026-12-19; a preferência passou a se chamar `barra_cor`, e a antiga `cor_barra`, que guardava o branco, é ignorada).

### 9.4 Aplicativos
- **Aplicativos instalados**: lista dos apps no sistema.
- Ao selecionar um app: **Buscar atualização**, **Desinstalar** (pergunta se apaga também `/data/<app_id>/`) e **idioma do app** (segue o sistema por padrão; ver 9.6).

### 9.5 Data e hora
- Hora automática pela internet (NTP) ou manual.
- Fuso horário; formato 24 h / 12 h.
- **Hora não acertada** (decidido em 2026-12-17): o Cardputer clássico perde a hora ao desligar pela chave (no **Dormir**, seção 5, a hora continua contando). Num boot sem Wi-Fi nem celular conectado, o sistema **não pede a hora de novo**:
  - o relógio **começa em 00:00 e vai contando minuto a minuto** a partir do boot (como um relógio zerado). Se a hora foi digitada no setup sem Wi-Fi (seção 10, passo 5b), ela fica no relógio do sistema, sem data, e continua contando no Dormir. A barra superior e a tela de bloqueio pós-login mostram essa hora; a data não aparece, porque não se sabe o dia;
  - assim que a hora chega (NTP pelo Wi-Fi, ou o celular pelo Bluetooth, 9.1), a hora aparece sozinha;
  - a pessoa pode acertar à mão aqui, em Data e hora, a qualquer momento;
  - a API avisa os apps que a hora não está acertada, para eles não confiarem nela (ex.: data de um arquivo salvo).

### 9.6 Região e idioma
- Idiomas da v1: **português, inglês e espanhol**, já instalados em `/system/lang/` (poucos KB cada; não depende de internet).
- Idiomas novos no futuro: baixados como pacote **assinado**.
  - **Pacote de idioma** (2026-12-19): `/system/lang/<código>.json` com `formato`, `codigo`, `nome` (no próprio idioma), `versao` e `textos` (as chaves são os nomes do enum `idioma::T`, ex.: `"Voltar": "Retour"`). O sistema lê os pacotes no boot e os mostra no fim da lista de idiomas (setup e 9.6). **O que faltar no pacote cai para o inglês**, e também os textos que ainda não estão na tabela (ajudas, Configurações, apps sem o idioma).
  - **Teste: o francês (Français)**, em `pacotes/lang/fr.json` do repositório, baixado no passo 7 do setup. Traduz só os textos da tabela; o resto fica em inglês.
- Apps trazem textos em `/apps/<app_id>/lang/<idioma>.json`; o manifesto lista os idiomas. Por padrão o app **segue o idioma do sistema**; pode ser forçado por app (9.4). Sem o idioma escolhido, cai para o **inglês**.

### 9.7 Acessibilidade
- **Tamanho do texto** (ex.: pequeno, médio, grande).
- **Efeitos visuais de seleção**: o padrão é uma **borda fina** em volta do item selecionado (cor a definir; precisa ter contraste nos temas claro e escuro, então branca no escuro e escura no claro). Com o efeito de acessibilidade ligado, a borda fica **mais grossa**.

### 9.8 Volume (antes Som)
- **Volume** do alto-falante.

### 9.9 Tela e bloqueio
> **Saiu do menu em 2026-12-24** (pedido do mantenedor, aprovado no aparelho). O brilho já estava em Personalizar e a senha em Usuários → Minha conta. **Apagar a tela** e **Bloquear após** passaram para Personalizar, depois de Tela de bloqueio. As regras abaixo continuam valendo.

- **Brilho** da tela.
- **Apagar a tela** após: 1 min, 3 min, 5 min ou **nunca**.
- **Bloquear com senha** após: **ao apagar a tela**, 30 s, 1 min, 2 min, 3 min ou 5 min. Conta o tempo sem nenhuma tecla, mesmo com a tela acesa.
- **A senha da conta é opcional** (decidido em 2026-12-17): recomendada no setup (seção 10), mas a pessoa pode seguir sem ela.
  - **Criar senha:** aparece quando a conta não tem senha.
  - **Alterar senha** e **Remover senha:** aparecem quando a conta tem senha; as duas pedem a senha atual. Remover pede também a confirmação "Sim / Não", com o aviso de que qualquer pessoa poderá usar a conta.
- Com senha, ela é pedida em **toda inicialização** (chave física ou reset) e ao desbloquear. Guardada só como **hash com salt** na NVS. Tentativas erradas geram **espera crescente**.
  - **Hash** (2026-12-20): PBKDF2-HMAC-SHA256 com **20.000 repetições** (~0,95 s para conferir no clássico), para deixar lenta a quebra no PC de quem copiar a flash. O número de repetições fica na NVS junto do hash (chave `c<n>it`); um hash antigo, de 4.096, é refeito com salt novo no próximo login certo. Sem eFuses (decisão de 2026-12-20), a NVS pode ser lida por quem tiver o aparelho e o cabo: é essa lentidão que protege as senhas.
- **Conta sem senha:** no login, o Enter na conta entra direto, sem a tela de senha (seção 5). No bloqueio, a seta ▲ desbloqueia direto (seção 5, "Tela de bloqueio pós-login"). O "Bloquear com senha após" vira só "Bloquear após".

### 9.10 Armazenamento
- **Três opções** (2026-12-24, pedido do mantenedor, aprovado no aparelho): **Apps** (abre a mesma lista de Configurações → Apps; ao voltar, o espaço é recalculado), Gerenciador de tarefas e Armazenamento USB, com topos em y 87, 103 e 119. Para caber, a barra ficou com 200×8 em y = 35, a legenda em y 45 e 59 e a linha do espaço livre em y = 73.
- **Dois discos (2026-12-21):** o gráfico mostra a memória interna (C:) ou o cartão (D:); **← / →** trocam. Sobre o dispositivo mostra o tamanho dos dois.
- Espaço total, usado e **livre** no SD (com divisão por categoria: apps, documentos, sistema).
- Botão **Gerenciador de tarefas**: abre o gerenciador (seção 8) para encerrar ou abrir apps.
- **Armazenamento USB**: expõe o SD ao PC como pendrive (USB MSC); enquanto ativo, o sistema não acessa o SD. Feito em 2026-12-23 (seção 3, "Cartão como pendrive").

### 9.11 Aurium Update
- **Não procura atualização ao entrar nesta tela** (revisto em 2026-12-18). A procura é feita **uma vez a cada boot**, assim que o Wi-Fi conecta: um pedido pequeno ao índice assinado (12.1), sem baixar nada.
  - **Como está hoje** (provisório, 2026-12-19; `firmware/src/core/atualizacao.cpp`): HTTPS com a raiz ISRG Root X1 para `pacotes/versao.json` do repositório (`{"formato":1,"versao":"0.0.6","notas":{...}}`, até 1 KB), comparado com a `AURIUM_VERSAO` do firmware. Sem RAM para o TLS (maior bloco < 60 KB) fica para o próximo boot. Com o repositório **público** (desde 2026-12-22) o pedido funciona; enquanto esteve privado a resposta era 404 e o ícone não aparecia. [ABERTO: trocar pelo índice assinado (Ed25519) do `aurium.roothub.com.br`.]
  - **Medido:** depois da procura, o maior bloco livre caiu de ~192 KB para ~144 KB (o TLS deixa a RAM fragmentada) e ficou assim. Ainda cabe o limite dos apps (120–150 KB), mas é pouca folga. [ABERTO: reservar a memória do TLS num bloco fixo, como o do Bluetooth (seção 6).]
  - Se houver versão nova, aparece o **ícone de download** na caixa de status da barra superior (seção 5); Enter nele abre esta tela. Ele some depois de instalar.
  - Opção **Procurar atualizações ao ligar** (chave; padrão: ligada). Desligada, só procura quando a pessoa pede.
  - **Buscar agora**: procura na hora.
  - Com versão nova, aparece **Baixar e instalar**, com a versão e as notas; o download segue a regra de memória dos downloads grandes (seção 6).
- Baixa e instala a atualização do sistema (OTA, pacote assinado, com **rollback**: se a gravação falhar, volta para a versão anterior).
- **Uma cópia só do sistema e a reserva no cartão** (2026-12-23, no lugar das partes A e B; `core/ota.*`, `core/ota_comum.h`, `firmware/recuperacao/`):
  - 20 s depois do login, com o aparelho parado, o sistema copia a si mesmo para `/sistema/reserva.bin` do cartão. Só um aparelho com o mesmo segredo (NVS `ota`) aceita essa cópia.
  - **Atualizar** precisa do cartão: o sistema confere a assinatura, reinicia no **programa de recuperação**, que confere o arquivo inteiro antes de apagar e então grava. Se a energia cair no meio, ele recomeça. A versão de antes fica em `/sistema/anterior.bin` ("Voltar para a 0.0.x", só administrador).
  - **Manutenção do Aurium** (sempre no azul da tela de travamento, `cor::AZUL`, com textos brancos, a pedido do mantenedor; imagens em `docs/propostas/manutencao_telas.png`) [falta a aprovação no aparelho]: abre sozinha quando o sistema está estragado, quando trava 3 vezes seguidas ou quando a versão nova não chega ao login em 3 tentativas; ou segurando **Del** ao ligar. Opções: Tentar abrir de novo, Restaurar o sistema, Detalhes e Apagar tudo (código de 4 caracteres; o cartão fica). Sem cartão, só pelo computador.
  - **Gravar pelo cabo:** compilar antes a recuperação (`pio run -e recuperacao`) e depois o sistema; o upload leva os dois. O instalador da web precisa incluir a recuperação em 0x490000.
  - Mudar a tabela de partições apaga o C:, mas não a NVS (contas, senhas, Wi-Fi).
- **Histórico de atualizações** (tela própria): lista das versões instaladas, com a data; Enter numa versão mostra as notas dela.

### 9.12 Sistema
- **Sobre o dispositivo**: especificações do aparelho (modelo, chip, RAM, flash, SD, bateria) e **renomear o dispositivo**.
- **Saúde da bateria** (chave; decidido em 2026-12-18; padrão: **desligada**). Vale para o aparelho todo (`/config/`), não por conta.
  - **Só administrador liga e desliga** (decidido em 2026-12-18). O usuário comum vê a chave e o estado dela, mas não consegue mudar; os avisos aparecem para todas as contas.
  - Ligada, o sistema avisa:
  - **Em 20% ou menos** (sem carregar): "Para manter a saúde da bateria, carregue o dispositivo." ("To keep your battery healthy, charge your device." / "Para cuidar de la batería, carga tu dispositivo.")
  - **Em 80% ou mais, carregando:** "Para manter a saúde da bateria, desconecte o carregador." ("To keep your battery healthy, unplug the charger." / "Para cuidar de la batería, desconecta el cargador.")
  - **Como está (2026-12-21, `ui/aviso_bateria.cpp`):** um **pop-up de Informação** ("Saúde da bateria", Ok) por cima da tela que estiver aberta; a tela de baixo é guardada (no cartão, ou no C: sem ele) e volta igual depois do Ok, sem fechar o app. Só aparece com a conta aberta, fora do bloqueio e da senha, sem outro pop-up na tela e sem sessão do Aurium Remote; até lá, espera. Teste: `aviso-bateria 20|80` no shell (modo desenvolvedor).
  - O aviso aparece **também** nas Notificações (2026-12-23).
  - Com o cabo no PC o aparelho conta como carregando: o aviso de 80% aparece uma vez a cada boot, depois do login.
  - **Cada aviso aparece uma vez** ao cruzar o limite, e não a cada leitura. O de 20% volta a valer depois que a bateria passa de 25% (ou o carregador é ligado); o de 80%, depois que o carregador é desligado.
  - **O sistema só avisa, não corta a carga.** No Cardputer clássico o carregador da placa funciona sozinho e não tem ligação com o ESP32-S3: o firmware só lê a tensão. [ABERTO: confirmar no esquema do Cardputer-Adv se o carregador dele pode ser controlado; se puder, oferecer "Parar de carregar em 80%".]
  - A porcentagem vem da tensão e, carregando, a tensão fica mais alta que a carga real: usar uma tabela própria para "carregando", senão o aviso de 80% sai cedo. [ABERTO: como o clássico detecta que está carregando (tensão subindo ou leitura do USB); medir.]
- **Sobre o Aurium**: versão do sistema, data do build, RAM livre, licença.
- **Salvar registro de uso** (2026-12-22; só administrador; `core/registro.cpp`): grava `registro-<data>-<hora>.csv` nos Documentos, que abre direto no Excel (UTF-16 com TAB), do mais novo para o mais antigo: data, hora, usuário, onde, o que aconteceu, RAM livre e tempo ligado.
  - Existe em **todos os aparelhos** e fica no **C:** (`/logs/reg-<n>.tsv`, 4 partes, no máximo 1/16 da memória interna, ~96 KB); cheio, apaga a parte mais antiga.
  - Registra apps, telas, pastas e operações, avisos e respostas, bloqueio, Wi-Fi, instalações e as teclas de comando (setas, Esc, Del, OK, Tab e combinações: "FN ↑", "; ↑"). **Nunca o que é digitado**: letras, senhas e a linha do Terminal ficam de fora.
  - Para os travamentos: o motivo de cada reinício, a tarefa e o endereço do erro com o firmware exato, as últimas teclas (numa RAM que sobrevive ao reset), as voltas lentas do sistema (1,5 s ou mais) e a memória baixa. Para traduzir os endereços, guardar o `firmware.elf` de cada versão gravada, fora do git.
  - [ABERTO: um jeito de enviar o registro.]
- **Modo desenvolvedor** (ver 12.3). Só aparece para **administrador** (9.13).
- **Recuperação** (2026-12-23; `core/recuperacao.*`; vale por cima do resto deste item), só para **administrador**, com duas opções:
  - **Restaurar só o sistema:** pop-up de Decisão e a senha uma vez. Confere o sistema gravado na flash, volta as configurações e as preferências das contas ao padrão, limpa `/cache`, `/system` e `/tmp` e baixa os pacotes de novo se houver Wi-Fi. **Ficam** as contas, senhas, apps, documentos, redes, idioma, fuso e nome do aparelho. [ABERTO: baixar o sistema assinado, quando houver versões publicadas.]
  - **Apagar tudo e restaurar:** Alerta, a senha duas vezes e o código de 4 caracteres. Apaga a NVS, a memória interna inteira e as pastas do Aurium no cartão (os outros arquivos do cartão ficam), e volta ao setup.
  - Conta sem senha pula a senha. As duas mostram o progresso e reiniciam.
  - **Vigia:** formatar o C: passa dos 5 s do watchdog; `drives::formatarC` tira a tarefa dele enquanto formata.
  - Como era antes:
  - **Confirmação em passos** (decidido em 2026-12-18), para ninguém apagar tudo sem querer:
    1. pop-up de Alerta explicando que tudo será apagado;
    2. a senha da conta;
    3. a senha de novo;
    4. um **código de 4 caracteres** (letras e números) sorteado e mostrado na tela, que a pessoa digita. Enter com o código certo começa a Recuperação.
    - Conta sem senha: pula os passos 2 e 3.
    - O código não usa caracteres fáceis de confundir (0 e O, 1, I e L).
  - Apaga **tudo**: `/apps`, `/usuarios` (todas as contas), `/config`, `/cache`, `/logs` e, na NVS, redes Wi-Fi, contas e senhas, pareamentos e nome do dispositivo.
  - Com internet: baixa o **pacote oficial do sistema** (assinado), confere e reinstala `/system`.
  - Sem internet: mantém os arquivos de `/system` que passarem na verificação de hash e apaga só os dados do usuário.
  - Termina reiniciando na **primeira inicialização** (seção 10).
  - Local oficial do pacote: o mesmo servidor do Aurium Update e do catálogo (ver 12.1).

### 9.13 Usuários (decidido em 2026-12-17)
- O aparelho aceita **várias contas**: no máximo **30** (a do setup + 29; eram 10 até 2026-12-23). Na NVS, cada conta é um registro só, de até 6 das ~500 entradas (30 contas com senha: ~180), para sobrar lugar para as redes Wi-Fi. No C:, só a conta em uso tem todas as pastas; as vazias das outras são apagadas (`contas::enxugar`), porque cada pasta ocupa 8 KB.
- Dois tipos de conta: **administrador** e **usuário**.
- **A conta criada no setup (seção 10) é administrador.**
- **Só um administrador cria contas**, de qualquer um dos dois tipos.
- **Excluir um administrador:** só **outro administrador** pode. Consequências:
  - ninguém exclui a própria conta de administrador;
  - **sempre sobra pelo menos um administrador**: o último não pode ser excluído.
- Cada conta tem a **própria senha**, **opcional** (9.9), guardada como **hash com salt** na NVS.
  - **Administrador sem senha:** onde o sistema pede a senha de um administrador (instalar app numa conta comum, `sudo`, Recuperação), pede só a confirmação "Sim / Não". Ao criar uma conta comum num aparelho com administrador sem senha, o sistema avisa que ela poderá fazer tudo o que um administrador faz e entrar na conta dele. Nomes e tipos das contas também ficam na NVS, nunca no SD.
- **Cada conta tem só para si** (pastas em 7.1):
  - **documentos**;
  - **dados dos apps** (notas, códigos IR, rascunhos);
  - **aparência e idioma** (tema, fundo, cor da barra, idioma);
  - **pareamentos Bluetooth**, com a opção "Receber mensagens do celular": o celular de uma conta não entrega mensagens enquanto outra conta está usando o aparelho. As chaves ficam na NVS, separadas por conta.
- Valem para o aparelho todo: os **apps instalados**, as **redes Wi-Fi salvas**, a hora e o fuso, o nome do equipamento.
- **Acesso aos arquivos:** um usuário comum só vê os próprios arquivos. **Só um administrador acessa os arquivos das outras contas**, inclusive das de outros administradores (no app Arquivos e no Terminal).
- **O que o usuário comum não faz sozinho:**
  - **instalar, desinstalar e atualizar apps**, e **atualizar o sistema** (Aurium Update): pode pedir, e o sistema pede a **senha de um administrador** na hora, como o "Executar como administrador" do Windows. Vale só para aquela ação;
  - **modo desenvolvedor:** a opção **nem aparece** na conta de usuário comum;
  - **`sudo` no Terminal:** só numa conta de administrador;
  - **Saúde da bateria** (9.12): vê a chave, mas não liga nem desliga;
  - **Recuperação** (9.12) e **criar ou excluir contas:** só administrador.
  - Wi-Fi e Bluetooth o usuário comum usa e configura normalmente.
- **Entrar:** a tela de bloqueio e a de inicialização mostram a **lista de contas**. As setas escolhem e depois vem a senha (conta sem senha entra direto). Com uma conta só, vai direto para a senha. Layout e teclas das duas telas na seção 5 ("Tela de bloqueio e tela de senha").
- **Trocar de conta sem desligar:** pela tela de bloqueio (Opt + L e depois **Opt + Esc**, seção 5) ou pelo **menu de energia** da grade de apps (seção 5, "Área de trabalho"). Só uma conta fica ativa por vez. A música em segundo plano também para.
  - **Os apps da conta anterior ficam como minimizados** (decidido em 2026-12-18): não são fechados e ninguém pergunta "Deseja salvar?". Antes da troca, o sistema avisa que "tudo o que estiver aberto será salvo".
  - Cada app aberto é suspenso (`on_suspend()`, seção 7), com o estado e os rascunhos não salvos em JSON, e sai da RAM.
  - Esses estados vão para `/usuarios/<usuario>/sessao/`, que **não é apagada no boot** (ao contrário de `/tmp/`), porque o aviso promete que nada se perde. Quando a conta entrar de novo, mesmo depois de desligar o aparelho, os apps voltam do jeito que estavam (na Visão de tarefas) e a pasta é esvaziada.
- **Excluir uma conta** apaga `/usuarios/<usuario>/` e os pareamentos dela, com confirmação.
- **Item "Usuários" no menu de Configurações** (decidido em 2026-12-18): é o **último item** do menu, depois de Sistema.
  - **Minha conta** (todas as contas):
    - **Nome** que aparece na tela (o `<usuario>` interno não muda);
    - **Foto da conta**: escolher um dos 10 desenhos padrão (5 animais em 2 fundos) [ABERTO: usar uma foto própria];
    - atalho para a senha da conta (Criar, Alterar ou Remover senha, 9.9).
  - **Contas do aparelho** (só administrador):
    - lista das contas, com o tipo (administrador ou usuário);
    - **Criar conta** (até 30 no total): nome, tipo e senha opcional, com as mesmas telas do setup (seção 10), e o desenho padrão sorteado;
    - em cada conta: **trocar o tipo** e **Excluir** (pop-up de Decisão, seção 5). Seguem as regras acima: ninguém exclui a própria conta de administrador e o último administrador não pode ser excluído nem virar usuário.
  - Para um usuário comum, a parte "Contas do aparelho" não aparece.
- **Limite honesto:** a separação vale **dentro do aparelho**. O SD pode ser lido em outro computador (7.1), e quem tirar o cartão vê os arquivos de todas as contas. Criptografar os arquivos de cada conta fica para depois.

## 10. Primeira inicialização (setup)

> **Telas refeitas em 2026-12-23** (testadas no clássico; **valem por cima** da ordem, das cores e dos ícones descritos abaixo; as teclas e as regras de cada tela continuam). Código: `ui/tela_setup.cpp`.
> - **Ordem:** Idioma → boas-vindas → Restaurar (só se houver dados de antes) → **Aparência** → **Cor do sistema** → Wi-Fi → Nome → Senha → Fuso ou hora → Dispositivo → Atualização → área de trabalho.
> - **Visual:** fundo e textos nas cores do modo escolhido; ícones coloridos `su_*` de `tools/desenhar_icones.py` (48 px; o do aparelho, 56) à esquerda; títulos em Roboto Medium 14; listas na linha padrão (seção 5); embaixo do ícone, **8 pontos** de progresso na cor de destaque.
> - **Restaurar:** aparece quando o aparelho ou o cartão ainda têm apps ou contas de antes. **Manter arquivos** (o sistema é novo, documentos e apps ficam; a conta com o mesmo nome reencontra os documentos dela) ou **Apagar tudo** (Decisão com o Não em vermelho).
> - **Aparência:** dois cartões, Claro e Escuro, com uma janela em miniatura; a tela inteira muda com a escolha. **Cor do sistema:** as 18 cores de Personalizar (`cor::PALETA`), com a janela em miniatura na cor escolhida; vale para a barra, os botões e o que está marcado. As duas abrem com o padrão marcado (claro, `#379DF1`): Enter segue com ele. **Sem botão Pular nem Continuar** (decidido pelo mantenedor em 2026-12-23).
> - **Testar:** `previa idioma|aparencia|cor|restaurar|wifi|nome|senha|fuso|aparelho|atualizacao`. O `tela-ler` manda pela serial o que está na tela. Os dois pedem o modo desenvolvedor; antes de existir uma conta, só num firmware de teste compilado com `AURIUM_TESTE_SERIAL` (nunca nos publicados).

1. **Idioma** (as telas seguintes já aparecem no idioma escolhido; layout abaixo)
   - depois dele, a **tela de boas-vindas** (layout abaixo)
2. **Wi-Fi**, com opção **Pular** (o setup funciona offline; layout abaixo)
3. **Nome do usuário** (esta primeira conta é **administrador**; ver 9.13)
4. **Criar a senha** (**opcional**, recomendada; digitada duas vezes; layout abaixo)
5. **Fuso horário** (com Wi-Fi, a lista de fusos e a hora pela internet; **sem Wi-Fi, a pessoa digita só a hora atual**, revisto em 2026-12-19)
6. **Nome do equipamento**: é o **último passo em que a pessoa digita algo** (decidido em 2026-12-17)
7. **Atualização**: tela com barra de progresso antes de abrir o sistema, **só na primeira instalação**; baixa os demais wallpapers, atualizações e pacotes (por enquanto, só o francês como teste). Mostra o que está acontecendo embaixo da barra. **Pulada sem Wi-Fi** (fica para quando houver conexão), **retoma de onde parou** se a conexão cair, e **tudo é assinado e conferido**.
8. Pronto: abre **pela primeira vez a área de trabalho** (seção 5), já na conta criada, sem pedir a senha

Notas:
- O firmware traz embutido o mínimo para funcionar offline: os 3 idiomas, **1 wallpaper** (o da área de trabalho, `dashboard.raw`) e o **wallpaper da tela de bloqueio** (`locked.raw`; ambos na seção 5). No primeiro boot ele cria a estrutura de pastas no SD e copia esses arquivos.
- No setup o aparelho gera um **par de chaves próprio** (identidade do aparelho), guardado na NVS. Serve para licenças de apps pagos no futuro.

### Layout das telas do setup (definido em 2026-12-17)
Regras comuns:
- **Fundo branco** liso (`0xFFFF`), sem wallpaper e **sem barra superior**. Textos em `#222222` → `0x2104`, sem caixa de fundo (seção 5, "Textos e fontes").
- **Ícone da tela:** 30×30, centralizado no alto (x 105, y 17). Os ícones vêm de `img/` e são convertidos pela CLI para RGB565 30×30, **achatados sobre o branco** (a transparência do PNG vira branco), e ficam **embutidos no firmware**, porque o setup roda antes de qualquer download.
- **Lista com marcador:** até 3 itens por tela, em Roboto 18, alinhados à esquerda entre si. O item em foco é marcado por um **triângulo** à esquerda dele (no lugar da borda de seleção de 9.7).
  - Topo dos textos em y = 59, 82 e 105 (23 px entre linhas).
  - O marcador é o **seletor padrão** (seção 5, "Seletor"), 4 px antes do texto.
  - O bloco (triângulo + textos) fica **centralizado em x = 120**, calculado pela largura do maior texto da lista.
  - **↑ / ↓** movem o triângulo. Com mais de 3 itens, a lista rola de um em um.
  - **Exceção à regra do Fn** (decidido em 2026-12-17, ampliado em 2026-12-19): **no setup, as setas, o Esc e o Del funcionam com ou sem o Fn** (`;` ↑, `.` ↓, `,` ←, `/` →, `` ` `` Esc). No primeiro boot a pessoa ainda não conhece o Fn. **Só nas caixas de texto o Fn faz diferença**, porque lá essas teclas digitam.
- **Não há botão "OK" na tela:** o **Enter** confirma o item em foco e passa para a próxima tela.

**Tela 1: Idioma** (layout revisto em 2026-12-19, aprovado no aparelho; é diferente das outras listas do setup)
- Ícone: `img/language.png` (512×512, "文A" num quadrado azul arredondado), reduzido para **50×50**, à esquerda: x 17, y 43.
- Itens em **Roboto 14**, cor `#333333` → `0x3186`, alinhados à esquerda em x = 101, topos em y 28, 44 e 60, com o seletor padrão antes do item em foco.
- **Teste sem apagar nada:** o comando `previa idioma` no shell da serial reinicia e mostra esta tela antes do login; Enter sai sem gravar.
- Itens, cada um escrito no próprio idioma: **English**, **Português**, **Español** (espanhol da Espanha, `es-ES`).
- Abre com o foco em **English**. O idioma pode ser trocado depois em Configurações (9.6).

**Boas-vindas (depois do idioma)** (decidida em 2026-12-19, aprovada no aparelho)
- Fundo branco, sem ícone e sem barra. Dois textos centralizados em x = 120, no idioma escolhido:
  - **"Bem-Vindo"** ("Welcome", "Bienvenido") em **Roboto Regular 22**, na cor padrão `#008EB5`, topo em y = 47;
  - **"auriumOS"** (igual nos 3 idiomas) em **Poppins Medium 12**, `#999999` → `0x9CD3`, topo em y = 70.
- **Fade-in de 0,8 s**, fica **3 s** parada e **fade-out de 0,8 s**; depois vem a tela do Wi-Fi. Sem framebuffer, o fade redesenha os textos 16 vezes com a cor indo do branco até a final (a cada 50 ms).
- As teclas apertadas durante a animação são descartadas. O Esc no Wi-Fi volta para o idioma, e escolher o idioma de novo mostra as boas-vindas outra vez.
- A **Poppins** (OFL, `firmware/fontes/OFL-Poppins.txt`) entra no firmware só no tamanho 12; a Roboto ganha o tamanho 22.

**Telas 2 e 3: Wi-Fi** (layout revisto em 2026-12-19, aprovado no aparelho; imagens de referência)
- **Partes comuns às duas telas:**

  | Elemento | Geometria | Cor |
  |---|---|---|
  | Ícone | `img/WiFi.svg` (CorelDRAW) convertido pela CLI para **50×39** (achatado sobre o branco), em x 16, y 48 | `#379DF1` |
  | Título "Rede Wi-Fi" ("Wi-Fi network", "Red Wi-Fi") | **Roboto Medium 12**, x = 92, topo em y = 27 | `#000000` |
  | Botão (Pular na lista, Voltar na senha) | **Roboto Medium 12**, alinhado à direita em x = 230, linha de base em y = 125 (**10 px das margens**) | cor padrão |
  | Botão de informação "i" (2026-12-19) | `img/i.svg` (Material Symbols) convertido para **12×12** (círculo com contorno e o "i"), x 218, y 10: canto superior direito, a 10 px das margens | `#333333` (a cor do SVG) |

  - O botão em foco ganha o **seletor padrão** antes dele (seção 5, "Seletor").
  - **Ajuda:** Enter no "i" ou **Opt + I** a qualquer momento abrem o pop-up **Informação** "Como conectar" ("How to connect", "Cómo conectarse"). Ele explica: escolher a rede com `;` e `.` e Enter, digitar a senha e apertar Enter (ou ir ao Ok), o que o Tab faz em cada tela, o **Fn** (um toque trava as funções do Fn, como as setas; outro destrava; nas caixas de texto as setas pedem o Fn), o **Aa** (segurar junto com a letra para escrever em maiúscula) e o próprio Opt + I.
  - **Tab** (2026-12-19) passa pelos botões, para ninguém precisar do Fn + seta: na lista, **lista → Pular → i → lista**; na senha, **caixa → Ok → Voltar → i → caixa**.
- **Tela 2 (escolher a rede):**
  - Ao abrir, busca as redes em volta. A lista mostra os nomes da mais forte para a mais fraca, em **Roboto 12**, `#333333`, a partir de x = 101, **4 linhas** com topos em y 46, 60, 74 e 88. Nomes compridos são cortados com "…". Durante a busca, "Buscando redes…" aparece em cinza como último item.
  - **Pular** (revisto em 2026-12-19) deixou de ser um item da lista: é o **botão** no canto. A primeira letra dele (Pular, Skip, Omitir) fica **sublinhada** e é o atalho: na lista não se digita nada. O Voltar fica sem sublinhado (o Esc já volta). **Tab**, **→**, **`/`** ou **`?`** levam o foco ao Pular; **←** ou **↑** voltam para a lista. **Enter** no Pular segue o setup sem Wi-Fi (o passo 7 fica para quando houver conexão).
  - Sem nenhuma rede para escolher, o foco começa no Pular. Quando a busca acha redes, o foco vai para a primeira.
  - **Enter** numa rede: com senha, vai para a tela de senha; aberta, conecta direto. **Esc**, **Del** ou **←** (na lista) voltam para o idioma.
- **Tela 3 (senha):**
  - O título fica igual. Embaixo, o **nome da rede** em Roboto 12, `#333333`, x = 101, topo em y = 46.
  - **Caixa de senha:** x 101, y 65, **99×22**, fundo branco, **borda de 1 px na cor padrão** e texto em Roboto 12. A caixa da imagem de referência (117×16) ficou baixa no aparelho; ela tem 22 px de altura e termina em x 199 para dar lugar ao Ok.
  - **Botão Ok** (2026-12-19): Roboto Medium 12, cor padrão, à direita da caixa (x = 210, centrado na altura dela), com o seletor entre a caixa e o Ok quando em foco. **Sem sublinhado** (2026-12-19): com uma caixa de texto na tela as letras vão para a caixa, então o botão não tem atalho de letra. Vale para toda tela com caixa de texto.
  - O último caractere digitado fica visível por 2 s (regra das senhas, seção 5).
  - **Enter** na caixa ou no **Ok** conecta (com a caixa vazia, não faz nada), mostrando "Conectando…" embaixo da caixa. Certo: grava a rede (nome + senha na NVS, 9.2) e segue para o nome do usuário. Errado: pop-up de erro e a caixa limpa.
  - **Voltar:** pelo **Tab** ou por **Fn + ←**; **Enter** nele volta para a lista. Com o foco num botão, qualquer tecla de digitação devolve o foco à caixa. **Esc** volta direto para a lista. **Del** apaga o último caractere.
  - **Molde de formulário** (2026-12-19): esta tela é o molde das telas com uma caixa (nome do usuário, criar a senha, nome do equipamento; código: `editarFormulario` em `tela_setup.cpp`).
    - **Setas com o Fn** andam pela tela: na caixa, → vai ao Ok, ↑ ao "i", ↓ e ← ao botão do canto; no Ok, ← volta à caixa, ↑ vai ao "i", ↓ ao botão do canto; no botão do canto, ↑ e ← voltam à caixa; no "i", ↓ e ← voltam à caixa.
    - **Indicador "Fn":** enquanto o Fn está travado, aparece "Fn" à esquerda do "i", em **Roboto Medium 8** (6 px de altura), `#333333`, centrado na altura do "i" e terminando em x = 206 (3 px antes do lugar do seletor do "i", para o seletor não cobrir o Fn). É só um aviso; some quando o Fn destrava.
- **Teste sem apagar nada:** `previa wifi` no shell da serial abre estas telas antes do login, sem gravar nenhuma rede; no fim, o aparelho volta a usar as redes salvas.

**Tela 4: Nome do usuário** (decidida em 2026-12-17; layout revisto em 2026-12-19, aprovado no aparelho)
- **O molde da tela de senha do Wi-Fi** (telas 2 e 3), com o mesmo "i", o Ok e o Voltar. A única diferença é que o texto da caixa **não é senha**:

  | Elemento | Geometria | Cor |
  |---|---|---|
  | Ícone | `img/account_circle.svg` (Material Symbols) convertido para **50×50**, centrado em (41, 67): x 16, y 42 | `#6666CC` |
  | Título **"Nome"** ("Name", "Nombre") | Roboto Medium 12, x = 92, topo em y = 27 | `#000000` |
  | **"Perfil administrador"** ("Administrator profile", "Perfil de administrador") | Roboto 12, x = 101, topo em y = 46 (no lugar do nome da rede): esta primeira conta é administrador (9.13) | `#333333` |
  | Caixa, Ok, Voltar e "i" | iguais aos da senha do Wi-Fi (caixa 99×22 em x 101, y 65) | cor padrão |

- O nome **aparece como é digitado** (não vira `•`), com cursor de digitação. Aceita acentos e espaço, **até 20 caracteres**. Se não couber na caixa, o texto rola para a esquerda e mostra o fim.
- **Teclas iguais às da senha do Wi-Fi:** Tab passa **caixa → Ok → Voltar → i → caixa**; **Enter** na caixa ou no Ok confirma e segue para a criação da senha (com a caixa vazia, não faz nada); Enter no Voltar, **Esc** ou Fn + ← e Enter voltam para o Wi-Fi; Enter no "i" ou **Opt + I** abrem a ajuda **"Nome da conta"** ("Account name", "Nombre de la cuenta"). **Del** apaga o último caractere. O Ok não tem sublinhado (seção 10, telas 2 e 3).
- A ajuda explica: digitar o nome e apertar Enter; que ele aparece na tela de bloqueio; que esta conta é de administrador (só ela instala apps e cria contas); o Tab; o Fn; o Aa e o Opt + I.
- Esse nome é o que aparece na tela de bloqueio (seção 5). O identificador interno da conta (`<usuario>`, 7.1) é gerado a partir dele, sem espaço nem acento.
- **Teste sem apagar nada:** `previa nome` no shell da serial abre esta tela antes do login, sem gravar o nome.

**Criar a senha (passo 4)** (decidida em 2026-12-17; layout revisto em 2026-12-19, aprovado no aparelho)
- **O molde da tela de senha do Wi-Fi** (o mesmo do nome do usuário, tela 4), com caixa de senha:

  | Elemento | Geometria | Cor |
  |---|---|---|
  | Ícone | `img/key.svg` (Material Symbols) convertido para **48×48**, centrado em (41, 67) | `#F19E39` |
  | Título **"Senha"** ("Password", "Contraseña"); na segunda vez, **"Repetir"** ("Repeat", "Repetir") | Roboto Medium 12, x = 92, topo em y = 27 | `#000000` |
  | **"Perfil administrador"** | Roboto 12, x = 101, topo em y = 46 | `#333333` |
  | Caixa de senha, Ok, Voltar e "i" | iguais aos da senha do Wi-Fi | cor padrão |

- A caixa segue a regra das senhas (seção 5): o último caractere aparece por 2 s e depois vira `•`.
- **A senha é opcional, mas recomendada.** A linha de aviso embaixo da caixa saiu (não cabe no molde); o aviso está na ajuda e no pop-up da caixa vazia.
- **A senha é digitada duas vezes** (decidido em 2026-12-17), na mesma tela:
  1. Enter (na caixa ou no Ok) com a senha digitada: a caixa limpa e o título vira **"Repetir"**.
  2. Enter de novo: se as duas conferem, grava a senha da conta (hash com salt na NVS, 9.9) e segue. Se não conferem, avisa "As senhas não conferem", limpa e volta para a primeira vez.
  - **Esc** ou o **Voltar** na segunda vez voltam para a primeira, com a caixa vazia. Na primeira vez, voltam para o nome do usuário.
- **Enter com a caixa vazia:** pergunta "Continuar sem senha? Qualquer pessoa poderá usar o aparelho." (Decisão, Sim / Não). Sim segue sem senha; Não volta à caixa.
- **Teclas iguais às da senha do Wi-Fi:** Tab passa caixa → Ok → Voltar → i; Fn + ← vai ao Voltar; **Del** apaga o último caractere. Enter no "i" ou **Opt + I** abrem a ajuda **"Senha da conta"** ("Account password", "Contraseña de la cuenta"): para que serve a senha, as duas vezes, que é opcional (caixa vazia + Enter), os 2 s de cada letra, o Tab, o Fn, o Aa e o Opt + I.
- Criar ou alterar a senha depois, em Configurações (9.9), ainda usa a tela antiga. A senha pode ser criada, trocada ou removida lá.
- **Teste sem apagar nada:** `previa senha` no shell da serial abre esta tela antes do login; a senha digitada é apagada e não é gravada.

**Fuso horário (passo 5)** (decidida em 2026-12-17; layout revisto em 2026-12-19, aprovado no aparelho)
- **O molde de formulário** (telas 2 e 3), com o ícone `img/globe.svg` (globo com pino, `#0FCBFF`) em **50×50**, centrado em (41, 67), o título **"Fuso horário"** ("Time zone", "Zona horaria") em Roboto Medium 12 (x = 92, topo em y = 27), o "i", o indicador Fn e o **Voltar** no canto.
- **Com Wi-Fi conectado: a lista de fusos**, no layout da lista de redes (Roboto 12, `#333333`, x = 101, 4 linhas com topos em y 46, 60, 74 e 88, rolando de uma em uma).
  - Cada item mostra **o país e o deslocamento**, no idioma escolhido: "UTC - Brasil −03:00", "UTC - Espanha +01:00". Nomes compridos são cortados com "…". A lista vai do menor deslocamento para o maior; país + deslocamento não se repetem.
  - Cada item guarda o **fuso de verdade** (ex.: `America/Sao_Paulo`) e a cidade (para o clima, seção 5), para o horário de verão mudar sozinho onde existir.
  - **O fuso da rede já vem marcado** (decidido em 2026-12-19): o seletor fica nele, mas ele só vale com o Enter. O aparelho pergunta ao **ip-api.com** (grátis, sem chave, HTTP simples, porque é só uma sugestão) qual é o fuso do IP da rede; o serviço vê o IP e o aparelho não manda mais nada. Se o fuso não estiver na tabela, vale o primeiro com o mesmo deslocamento. Sem resposta em ~3 s, vale o do idioma: Português → Brasil, Español → Espanha, English → Reino Unido. O plano grátis do ip-api é para uso não comercial: rever se o Aurium passar a ser vendido.
  - **↑ / ↓** (ou `;` / `.`, sem Fn) andam pela lista. **Digitar uma letra** pula para o primeiro país com ela. **Enter** escolhe o fuso e segue para o nome do equipamento; a hora vem da internet (NTP) e a **hora automática** (9.5) fica ligada.
  - **Tab:** lista → Voltar → i → lista. **→** (ou `/`) leva ao Voltar; **←** ou **↑** voltam. **Esc**, **Del** ou **←** na lista voltam para a senha.
  - Ajuda (Enter no "i" ou **Opt + I**): **"Fuso horário"**.
- **Sem Wi-Fi (pulado ou sem conexão): a hora atual** (passo 5b, abaixo). O fuso não faz diferença e fica o do idioma.
- Pode ser trocado depois em Configurações → Data e hora (9.5).
- **Teste sem apagar nada:** `previa fuso` no shell da serial espera o Wi-Fi conectar (até 10 s) e abre a lista; sem Wi-Fi, abre a hora atual. Nada é gravado.

**Hora atual (passo 5b, só sem Wi-Fi)** (decidida em 2026-12-17; revista em 2026-12-19, aprovada no aparelho)
- **Substitui a antiga tela de data e hora:** sem Wi-Fi, a pessoa digita **só a hora e o minuto**. O dia fica desconhecido, então a data não aparece (9.5).
- Mesmo molde e mesmo título "Fuso horário"; embaixo dele, **"Hora atual"** ("Current time", "Hora actual") em Roboto 12, x = 101, topo em y = 46.
- **Duas caixas** de 38×22 (borda na cor padrão, Roboto 12), em x 101 e x 153, y = 65, com **":"** entre elas. O **seletor padrão** fica antes da primeira caixa enquanto o foco está numa das duas. O **Ok** fica à direita (x = 210), como nas outras telas.
- As caixas **aceitam só números**, 2 cada, e começam vazias. Depois de duas casas na hora, o cursor passa sozinho para o minuto; **Del** no minuto vazio volta para a hora.
- **Enter** na hora vai para o minuto; no minuto ou no **Ok** confere (hora de 00 a 23, minuto de 00 a 59). Com uma caixa vazia, não faz nada. Valor errado: pop-up de erro "Hora inválida" e o foco vai para a caixa errada.
- **Certo:** acerta o relógio e mostra o pop-up **Informação** "Sobre a hora": "Se o aparelho for desligado pela chave, a hora será perdida. Ela só continua contando enquanto o aparelho estiver em Dormir. Conectado ao Wi-Fi, ela é acertada sozinha." Depois segue para o nome do equipamento.
- A **hora automática** (9.5) fica **desligada**. [ABERTO: o que fazer quando a pessoa conectar no Wi-Fi depois; ver nas Configurações.]
- **Tab:** hora → minuto → Ok → Voltar → i. Setas com o Fn: na hora, → minuto, ↑ i, ↓ e ← Voltar; no minuto, ← hora, → Ok, ↑ i, ↓ Voltar; no Ok, ← minuto, ↑ i, ↓ Voltar; no Voltar, ↑ e ← minuto; no "i", ↓ e ← hora. **Esc** volta para a senha.
- Ajuda: **"Hora atual"**.
- **Como a hora fica guardada:** o relógio do sistema vai para 2000-01-01 + a hora digitada (sem fuso). Isso fica abaixo do limite de "hora acertada", então a data não aparece, e o relógio do chip continua contando no Dormir.

**Nome do equipamento (passo 6)** (decidida em 2026-12-17; layout revisto em 2026-12-19, aprovado no aparelho)
- **O molde da tela de nome do usuário** (tela 4), com caixa de texto comum (não é senha):

  | Elemento | Geometria | Cor |
  |---|---|---|
  | Ícone | `img/M5 Cardputer.png` (desenho do aparelho, **51×33**, achatado sobre o branco), centrado em (41, 67) | colorido |
  | Título **"Dispositivo"** ("Device", "Dispositivo") | Roboto Medium 12, x = 92, topo em y = 27 | `#000000` |
  | **Modelo do aparelho** ("M5 Cardputer") | Roboto 12, x = 101, topo em y = 46 | `#333333` |
  | Caixa, Ok e "i" | iguais aos da senha do Wi-Fi | cor padrão |
  | Botões do canto: **"Concluir"** ("Finish", "Finalizar") termina em x = 230 e o **Voltar** fica 14 px à esquerda dele (como os botões do pop-up) | Roboto Medium 12, topo em y = 113, sem sublinhado | cor padrão |

- **O modelo vem da HAL** (`hal::nomeModelo()`: "M5 Cardputer" ou "M5 Cardputer-Adv"), não é fixo: o mesmo firmware se adapta a cada aparelho, como os iPods que sabem a própria geração. Por enquanto só existe o desenho do clássico; o do Adv entra quando houver a imagem.
- O nome aparece como é digitado, com cursor. **Até 20 caracteres**, para caber nas telas. No Bluetooth o aparelho continua se anunciando como "Bangle.js Aurium", porque o Gadgetbridge só o reconhece com esse começo (9.1).
- **Enter** na caixa, no Ok ou no **Concluir** confirma e segue para os downloads (passo 7) ou, sem Wi-Fi, abre o sistema. Com a caixa vazia, não faz nada. Tab passa **caixa → Ok → Concluir → Voltar → i → caixa**. As setas e o indicador Fn são os do molde (telas 2 e 3); ↓ na caixa ou no Ok vai ao Concluir, ← no Concluir vai ao Voltar e → no Voltar volta ao Concluir.
- **Voltar** (Enter nele) ou **Esc** voltam para o fuso horário (ou para a hora atual, sem Wi-Fi). **Del** apaga o último caractere.
- Enter no "i" ou **Opt + I** abrem a ajuda **"Nome do dispositivo"** ("Device name", "Nombre del dispositivo").
- Pode ser trocado depois em Configurações → Sistema → Sobre o dispositivo (9.12).
- **Teste sem apagar nada:** `previa aparelho` no shell da serial abre esta tela antes do login, sem gravar o nome.

**Atualização (passo 7)** (decidida em 2026-12-17; layout revisto em 2026-12-19, aprovado no aparelho)
- **Só aparece na primeira instalação**, depois do nome do equipamento e com Wi-Fi conectado. Sem Wi-Fi, o setup vai direto para a área de trabalho.
- Fundo branco, sem barra superior:

  | Elemento | Geometria | Cor |
  |---|---|---|
  | Logo | `img/logo_a.png` (o "a" do Aurium, **36×36**, achatado sobre o branco), x 102, y 21 | cor padrão |
  | **"Atualizando"** ("Updating", "Actualizando") | Roboto Medium 12 (a fonte dos títulos das outras telas), centralizado em x = 120, topo em y = 69 | `#000000` |
  | Trilho da barra | x 30, y 92, **180×8**, cantos redondos (raio 4) | `#E6E6E6` |
  | Carga | dentro do trilho, da esquerda, largura = 180 × progresso | cor padrão |
  | Status | Roboto 12, centralizado em x = 120, topo em y = 106 | `#333333` |

- A barra mostra o **progresso total** (todos os itens) e só cresce. Cada item ocupa uma parte igual: o download vale 90% da parte dele (pelos bytes), a conferência e a instalação o resto.
- **Status:** "Conectando…", "Baixando Français", "Conferindo Français", "Instalando Français". Se um item falhar: "Não foi possível baixar Français" por 2 s, e segue para o próximo. [ABERTO: tentar de novo depois os itens que falharam.]
- **No fim:** "Tudo pronto" ("All set", "Todo listo") por **2 s** e **fade-out de 0,8 s** até o branco (16 passos marcados pelo relógio, não por um atraso fixo: a logo, o título, a barra e o texto vão para o branco; medido 807 ms), e abre pela primeira vez a área de trabalho (passo 8).
- **Como baixa** (provisório, 2026-12-19): HTTPS direto do repositório público do projeto (`raw.githubusercontent.com/roothubsoftwares/Aurium/main/pacotes/...`). O firmware só confia na raiz **ISRG Root X1** (Let's Encrypt; a mesma do GitHub Pages, 12.1) e confere o **SHA-256** de cada arquivo, gravado no firmware (`firmware/src/core/pacotes.cpp`). Arquivo diferente ou incompleto é apagado. O arquivo baixa em `/cache/pacote.part` e só vai para o destino depois de conferido. [ABERTO: trocar pelo índice assinado (Ed25519) do `aurium.roothub.com.br`.]
  - Mudar um pacote exige mudar o hash no firmware. O `.gitattributes` impede o git de trocar as quebras de linha em `pacotes/`.
  - O TLS custa ~45 KB: medido 165 KB livres durante o download.
  - O `raw.githubusercontent.com` só serve repositórios públicos. Com o repositório **público** (desde 2026-12-22) o download funciona; enquanto esteve privado a tela mostrava "Não foi possível baixar Français" e seguia.
- **Teste:** `previa atualizacao` no shell da serial espera o Wi-Fi das redes salvas e roda esta tela de novo (baixa e reinstala os itens).

## 11. Apps nativos da versão 1

1. **Launcher** (tela inicial com ícones)
2. **Configurações** (seção 9)
3. **Microfone / gravador**: grava em WAV no SD e toca (app da Loja, 13.1)
4. **Editor de texto (.txt)** (app da Loja, 13.1)
5. **Loja**
6. **Gerenciador de tarefas** (seção 8)
7. **Arquivos** (gerenciador de arquivos, estilo Explorer do Windows)
8. **Instalador de Pacotes** (abre arquivos `.aup`; ver 12.2)
9. **Terminal** (shell de linha de comando)
10. **Mensagens** (responder às mensagens do celular)

### App Terminal
- Shell de texto com comandos **estilo Linux**:
  - Arquivos: `ls`, `cd`, `pwd`, `cat`, `mkdir`, `cp`, `mv`, `rm`, `touch`
  - Sistema: `free` (RAM), `df` (SD), `ps` (apps e serviços), `kill <app>`, `uptime`, `reboot`, `log` (ver `/logs`)
  - Rede: `wifi` (status/conectar/listar), `bt` (status/ligar/desligar), `ping`
  - Apps: `install <arquivo.aup>`, `uninstall <app_id>`, `apps` (listar)
  - `lua`: REPL para testar código Lua no aparelho
  - `help`, `clear`, `echo`, `history`
- **Aliases do Windows**, por diversão e familiaridade: `dir` → `ls`, `cls` → `clear`, `type` → `cat`, `copy` → `cp`, `move` → `mv`, `del` → `rm`, `Get-Process` → `ps`, `Stop-Process` → `kill`. Não é PowerShell de verdade (o .NET não roda no ESP32).
- Scripts simples executáveis (`.sh` com os comandos do shell, ou Lua).
- **O mesmo shell atende pela serial USB**: plugado no PC, dá para digitar comandos no Cardputer a partir do computador. O Claude Code deve usar isso para consultar RAM, logs, processos e arquivos durante o desenvolvimento.
- **Permissões**: comandos que alteram o sistema (mexer em `/system`, `/apps`, `/config`; instalar app não assinado) exigem **modo desenvolvedor** ou `sudo` com a senha do usuário. O `sudo` só existe numa conta de **administrador** (9.13).
- Custo de RAM baixo (só texto); segue as regras da seção 6.
- **Como está (2026-12-21, aprovado no aparelho; `firmware/src/ui/app_terminal.cpp`):**
  - Barra superior com **Minimizar** e **Fechar**; fundo preto `#000000`; **Ubuntu Mono 12** (normal e negrito, licença UFL em `firmware/fontes/UFL.txt`), 39 colunas, cursor de bloco piscando.
  - Prompt `<conta>@<aparelho>:<pasta>$ `: conta e nome do aparelho de verdade (espaços viram "-"), em verde `#8AE234` negrito; a pasta em `#0FCBFF` negrito; o resto nas cores do terminal do Ubuntu.
  - Caminhos: `~` = Documentos da conta; `/c` (C:) e `/d` (D:), também como `C:\` e `D:/`. Valem as regras de visibilidade e escrita da janela de pastas (`app_pastas::caminhos`); raízes, `/usuarios`, pastas das contas e as raízes dos Documentos não podem ser apagadas nem movidas.
  - Os comandos do shell da serial ficam em `core/shell.cpp` e servem os dois lados; os que só fazem sentido na serial (`arq-*`, `remote`) ficam em `shell_serial.cpp`.
  - Teclas: Enter executa, Tab completa, Fn + ← / → movem o cursor, **Fn + ▲ / ▼** andam pelo histórico (16 comandos) e, passando do mais antigo, sobem ao **_** e ao **X** da barra; **Fn + →** com a linha vazia vai direto ao **_** (← / → trocam, Enter aperta, ▼, Esc ou digitar voltam); Shift ou Ctrl + Fn + ▲ / ▼ rolam a tela; Ctrl + A, C, X, V, Z, Y (seção 5), L, E e U; minimizar guarda a pasta e o histórico em `/tmp/terminal/state.json` da conta; Opt + I mostra a ajuda.
  - Ainda "em breve": `sudo`, `wifi`, `bt`, `ping`, `uninstall`, `lua`, scripts.

### App Arquivos
- Navega pelas pastas do SD; abre em `/documentos/` por padrão.
- **Dois discos (2026-12-21):** o Meu M5 mostra **Memória interna** (C:) e **Cartão SD** (D:), e o caminho começa com "C:/" ou "D:/". Colar, Mover e Restaurar funcionam entre os dois (copiam e apagam a origem). A Lixeira fica no cartão: sem ele, Excluir apaga de vez (com o pop-up de Decisão), e o Arquivos abre nos Documentos do C:.
- Operações: abrir, copiar, mover, renomear, excluir (com confirmação), nova pasta, propriedades (tamanho, data).
- Abre cada tipo no app associado: `.txt` → Editor, `.wav` → Gravador, `.aup` → Instalador.
- Pastas do sistema (`/system`, `/apps`, `/config`) ficam **ocultas ou somente leitura** para o usuário comum; aparecem no modo desenvolvedor. A NVS nunca aparece.

### Instalador de Pacotes (2026-12-21; testado no aparelho, layout proposto, falta a aprovação)
- Código: `core/aup.cpp` (conferir, instalar, recuperar) e `ui/app_instalador.cpp` (telas). Abre de três jeitos: o app Instalador (lista os `.aup` de `/instalar` do cartão), **abrir um `.aup` ou `.py`** nas pastas (Enter ou clique), que já começa a instalação, e `install <arquivo>` no Terminal.
- **Confirmação:** ícone de 36 px, nome, versão (e a instalada), autor, origem (verde "Assinado", vermelho "Não assinado"), as permissões, e os botões Cancelar e Instalar (ou Atualizar, Reinstalar, Voltar versão). Depois do Instalar, uma tela pergunta o disco (C: ou D:, ver App Loja); com um disco só, ou numa atualização, a confirmação já diz qual é. Os resultados saem em pop-ups.
- **Janela:** Minimizar e Fechar na barra; ↑ no primeiro item (ou Tab) sobe para eles. Minimizar guarda o pacote em foco; aberto pelos Arquivos ou pelo Terminal, a janela de trás se minimiza junto.
- **Só administrador instala.** [ABERTO: pedir a senha de um administrador ao usuário comum; perguntar sozinho quando aparecer um `.aup` em `/instalar`.]
- **Sem assinatura**, só com o modo desenvolvedor ligado. Com ele desligado, o Instalador oferece ligá-lo ali mesmo (2026-12-24; o mesmo Alerta com espera de 10 s das Configurações) e a instalação continua; ele fica ligado depois. Não vale para o que vem da Loja nem do PC [falta testar no aparelho]. Com o modo desligado, esses apps também somem da lista e não abrem. Um app assinado tem a assinatura conferida ao montar a lista e o `main.lua` ao abrir. [ABERTO: conferir os textos e as imagens ao carregar.]
- A instalação extrai para `/apps/.<id>.novo`, confere de novo e só então troca; se cair no meio, o boot termina de arrumar (`aup::recuperar`).
- **Pilha:** conferir o Ed25519 com a FAT gasta uns 6 KB e estourava a tarefa principal (o aparelho reiniciava). Roda numa tarefa própria de 12 KB, só enquanto dura, e a principal passou de 8 para **10 KB** (`SET_LOOP_TASK_STACK_SIZE`).
- Teste (modo desenvolvedor): `aup conferir|instalar <arquivo do cartão> [c]` no shell da serial.

### Janela dos apps instalados (pedido do mantenedor em 2026-12-21)
- **Todo app instalado tem Minimizar e Fechar na barra**, postos pelo sistema: o app não programa nada nem pode tirá-los. ↑ e Tab levam até eles, a não ser que o `on_key()` do app devolva `true` ("usei esta tecla"). ← / → trocam, Enter aperta, ↓, Esc ou Del voltam ao app.
- **As setas funcionam com ou sem o Fn** nos apps. Numa caixa de texto, o app chama `ui.digitar(true)` e `; . , /` voltam a escrever.

### Janela de pastas: Meu M5 e Arquivos (2026-12-19; lista nova de 2026-12-20, aprovada no aparelho)
> **Desde 2026-12-22 a janela é a padrão da seção 5 ("Visual novo"), em blocos ou em lista** (`ui/pasta.*`). Valem dali o layout e as teclas; daqui, o que cada menu faz.

- **Espaço de cada disco** (2026-12-23) [falta aprovar no aparelho]: no Meu M5, em blocos, o rodapé mostra "Cartão SD · 11,60 GB livres de 14,80 GB"; em lista, "11,60 GB livres" à direita, na cor apagada. Detalhes mostra Livre, Usado e Total com uma barra (`popup::comBarra`). Um cartão mudo aparece como "não responde". Qualquer janela padrão pode ter esse dado (`pasta::Janela::nota`).
- **Uma janela só** para os dois apps: o **Meu M5** começa no aparelho (o cartão SD aparece como um disco) e o **Arquivos** (também **Opt + E**) começa nos **Documentos** da conta. Código: `firmware/src/ui/app_pastas.cpp`.
- **Layout** (protótipo de 2026-12-20), fundo branco, linhas `#999999` → `0x9CD3`, textos `#333333`. Sem barra de título nem lateral:

  | Elemento | Geometria |
  |---|---|
  | Barra superior | a normal (seção 5), com **Minimizar** (`img/minimize.svg`) e **Fechar** (`img/close_small.svg`) no fim, depois da hora; a bateria e a hora vão 32 px para a esquerda (`barra::definirJanela`) |
  | Caminho | **Roboto 12**, x 5 a 205, topo em y 16, no estilo Linux com os nomes da tela: "/Usuário/Enrique/Documentos/"; no aparelho, "Meu M5". Se não couber, o começo vira "…/" |
  | Busca e menu ⋮ | `img/search.svg` e `img/more_vert.svg` (14×14) entre separadores verticais em x 210 e 225; linha embaixo em y = 29 |
  | Lista | **4 itens por tela**, centros em y 46, 72, 98 e 124; ícone de 26 px começando em x 15 (pasta com algo dentro `folderfull`, vazia `folderEmpty`, arquivo `archive`, disco `disk`, reduzidos de 36 px) e o nome em Roboto 12 em x = 45, cortado com "…". Pastas primeiro, em ordem alfabética. Rola de um em um. Sem itens: "Pasta vazia" |

- **Nomes de gente:** `/usuarios` aparece como "Usuário", cada conta pelo nome dela e `documentos` como "Documentos".
- **Tema escuro** (aprovado em 2026-12-20): fundo `#333333`, textos `#E6E6E6`, linhas ~`#7B7D7B`, "Pasta vazia" `#A1A1A1`.
- **Foco:** o **seletor padrão** antes do ícone; a busca e o ⋮ ganham um contorno na cor padrão; o Minimizar e o Fechar, um contorno na cor do texto da barra.
- **Teclas** (sem caixa de texto, então **as setas funcionam com ou sem o Fn**): **↑ / ↓** andam pela lista (↑ no primeiro vai à busca); **Enter** ou **→** abrem o disco ou a pasta; **←**, **Del** ou **Esc** voltam uma pasta (no aparelho, Del e Esc fecham). **Tab** passa lista → busca → ⋮ → Minimizar → Fechar. Na busca e no ⋮, ↑ sobe para o Minimizar e o Fechar e ↓ volta à lista. **Opt + H** = Minimizar, **Opt + Q** = Fechar.
- **Minimizar** grava a janela (pasta aberta, item em foco, rolagem) em `/tmp/<app_id>/state.json` da conta e põe o app nos **abertos** (barra e Visão de tarefas, com o resumo "Em <pasta>"). Abrir de novo, por qualquer caminho, volta para lá. O bloqueio também guarda. **Fechar** descarta.
  - O caminho salvo é conferido ao voltar (só pastas que a conta vê, sem `..`); se não valer, a janela começa do início.
- **O que o usuário comum não vê** (fora do modo desenvolvedor): na raiz do SD, `system`, `apps`, `config`, `cache` e `logs`; em `/usuarios`, as outras contas (um administrador vê todas); dentro de uma conta, só `documentos`. Arquivos que começam com "." e o "System Volume Information" nunca aparecem.
- Até **96 itens** por pasta (o resto não aparece; aviso no log). A memória da lista (~6,5 KB) só existe com a janela aberta.
- **Menu ⋮** (protótipo de 2026-12-20, aprovado no aparelho): abre com Enter no ⋮ ou com um toque no Opt (ou segurando o Enter) num item. Painel à direita (x 136 a 239) na cor do fundo, com a janela atrás **escurecida 40%**; cada item com um ícone de 10 px em x = 150 (Material Symbols de `img/` e `img/menu/`, na cor do texto) e o texto em Roboto 12 (o em foco em Roboto Medium 12) em x = 164, 19 px entre eles, **6 por tela**, rolando, com o seletor padrão antes do ícone. ↑ / ↓ (ou Tab) andam, Enter escolhe, Esc, Del ou ← fecham. Itens que não valem ali aparecem apagados e o foco pula eles.
  - **Colar** (só depois de Copiar, Recortar ou Mover, no topo), **Nova pasta**, **Selecionar** (vira "Sair da seleção"), **Selecionar tudo**, **Mover**, **Excluir**, **Recortar**, **Copiar**, **Renomear**, **Adicionar à tela inicial** e **Detalhes**.
  - **Recortar** guarda os itens como o Ctrl + X, sem aviso; **Mover** faz o mesmo e mostra onde colar. **Selecionar tudo** entra na seleção com todos marcados.
  - **Onde se muda algo:** só dentro dos Documentos de uma conta que se vê (a própria; o administrador, todas); no modo desenvolvedor, em qualquer pasta. Copiar pode sair de qualquer lugar.
  - **Nova pasta e Renomear:** caixa de texto num quadro no meio da janela (Enter confirma, Esc cancela). O nome não pode ter `/ \ : * ? " < > |`, começar com "." ou espaço, nem terminar em "." ou espaço, e tem até 63 bytes.
  - **Selecionar:** Enter (ou Espaço) marca e desmarca o item, com uma caixinha à direita; o caminho vira "N selecionados"; ← , Esc ou Del saem. Mover, Copiar e Excluir valem para os marcados.
  - **Copiar e Mover** guardam os itens (só com a janela aberta); na pasta de destino, **Colar** copia (pastas com tudo dentro) ou move. Nome repetido vira "nome (2).ext". Uma pasta não vai para dentro dela mesma.
  - **Excluir:** manda para a **Lixeira** da conta, sem perguntar (dá para restaurar).
  - **Detalhes:** pop-up de Informação com tipo, tamanho (pastas: somado, até 2.000 itens, com o número de itens), data de modificação ("desconhecida" se a hora não estava acertada) e local. No cartão SD, o espaço usado e o total.
  - **Adicionar à tela inicial:** por enquanto mostra "Em breve" (a área de trabalho só guarda apps). [ABERTO: atalhos de pasta e arquivo na área de trabalho.]
- **Lixeira** (protótipo de 2026-12-20, aprovada no aparelho): a mesma janela, com "Lixeira" no lugar do caminho e "Lixeira vazia" sem itens. Fica em `/usuarios/<conta>/lixeira/` (cada conta tem a sua; o administrador que exclui algo de outra conta manda para a própria), e cada item tem ao lado um arquivo oculto `.<nome>.orig` com a pasta de onde veio. O ícone da área de trabalho e da barra fica **cheio** (`TrashFull`) quando há algo dentro.
  - Não se entra nas pastas da Lixeira: **Enter** (ou um toque no Opt) num item abre o menu curto **Excluir definitivo, Restaurar, Mover**; o **⋮** abre o completo **Excluir definitivo, Selecionar, Selecionar tudo, Restaurar, Mover**. Com a Lixeira vazia, todos ficam apagados.
  - **Excluir definitivo** apaga de vez (pop-up de Decisão "Não dá para desfazer", Não em vermelho). **Restaurar** devolve à pasta de origem (nome repetido vira "nome (2)"); se ela não existe mais, vai para os Documentos, com um aviso. **Mover** guarda o item, e o **Colar** é feito nos Arquivos (a área de transferência continua depois de fechar a janela, só para a mesma conta).
- [ABERTO: busca, abrir arquivos (os apps que abrem cada tipo ainda não existem; hoje um pop-up avisa), ]

### App Mensagens (2026-12-23; layout "Conversas" escolhido pelo mantenedor em imagem; programado, falta testar e aprovar no aparelho)
- Código: `core/mensagens.*` (as conversas), `ui/app_mensagens.*` (lista e conversa) e `ui/aviso_mensagem.*` (o aviso). Imagens e script: `docs/propostas/mensagens_*`.
- **De onde vêm:** as notificações do Gadgetbridge que aceitam resposta. A conversa é o par aplicativo + nome. **Só na RAM**: até 8 conversas e 40 mensagens, que somem ao sair da conta ou desligar. Nada do conteúdo vai para o disco, a serial ou o registro.
- As medidas são do texto Pequeno; a janela segue o tamanho do texto da conta.

| Tela | Elemento | Geometria | Cor |
|---|---|---|---|
| Aviso | faixa por cima da tela, logo abaixo da barra | 240×38, linha de 1 px embaixo | `faixa` do tema; linha no destaque |
| Aviso | nome, "Opt + N" e a mensagem | M12 em x 32 (topo + 3); M12 terminando em x 234; R12 em x 32 (topo + 18), 200 px | texto |
| Todas | disco com a inicial | raio 9, letra M12 branca | a do aplicativo (WhatsApp `#128C7E`, Instagram `#C13584`, outros `#546E7A`) |
| Lista | 3 conversas, 33 px entre elas | disco em x 25; nome M12 em x 42; hora R12 até x 228; última mensagem R12 na linha de baixo | a não lida na cor do texto; a lida, apagada |
| Lista | "Celular conectado" / "Sem o celular" no cabeçalho | R12 até x 234, bolinha de raio 2 | verde ou cinza |
| Conversa | balões | recebida a partir de x 8, enviada até x 228; texto de até 190 px, margem de 6, raio 4 | `faixa` (escuro `#3D434A`); destaque |
| Conversa | caixa e "Enviar" | caixa em x 14, y 112, altura 19; Enviar em M12 até x 230 | destaque |

- **Aviso:** fica 4 s e só aparece depois de 1,2 s sem teclas. Qualquer tecla o tira e segue para a tela de baixo, que volta igual (a faixa é guardada em 18 KB de RAM; sem ela, fica só a bolinha). Não aparece no bloqueio, com a tela apagada, por cima de um pop-up nem controlando um PC.
- **Lista:** ↑ / ↓ andam, Enter ou → abre, **Del** tira a conversa do aparelho (não do celular), Esc ou ← fecha. ↑ na primeira ou Tab vão para a barra.
- **Conversa:** abre **já digitando** (exceção à regra do Enter para digitar). **Enter envia**; Fn + ↑ / ↓ rolam; Tab ou Fn + → vão ao Enviar, e mais um Tab à barra; Esc volta à lista. A resposta tem até 160 bytes. O que estava escrito fica guardado (só na RAM) ao minimizar.
- Depois de enviar: "Enviada ao celular" ("Sent to phone", "Enviado al móvil"). O Gadgetbridge **não confirma** que o aplicativo enviou. Sem conexão: "Não enviada: sem o celular", em vermelho, e o texto continua na caixa.
- Nas **Notificações**, o Enter numa mensagem que dá para responder abre a conversa.
- **Limites:** só responde, não começa conversas; sem emojis, fotos nem áudios. [ABERTO: digitar acentos, que o teclado do aparelho não tem.]

### App Loja (2026-12-21; layout aprovado, com os ajustes pedidos no mesmo dia)
- Código: `core/loja.*` (catálogo, downloads) e `ui/app_loja.*` (telas); o que é comum às janelas simples ficou em `ui/janela.*`.
- **Tela principal com abas e banner** (2026-12-23; layout A escolhido pelo mantenedor em imagem, `docs/propostas/loja_abas_propostas.png`; programada e gravada) [falta testar e aprovar no aparelho]. No lugar da grade de 5 × 2 com degradê. Fundo liso do tema.

  | Elemento | Geometria | Cor |
  |---|---|---|
  | Abas Aplicativos, Jogos, Papéis de parede | textos a partir de x = 12, topo em y = 16; a que vale em Roboto Medium 12, as outras em Roboto 12 | texto; as outras, apagado |
  | Linha das abas | y = 32, com um traço de 2 px (y 31) embaixo da que vale | linha do tema; destaque |
  | Banner (Aplicativos e Jogos) | 216×36 em x 12, y 37; um quadradinho de 4×4 por banner em y = 66 | a imagem da internet |
  | Apps | uma fileira de 5 ícones de 36 px, centros em x 32, 78, 124, 170 e 216, topo em y = 78 | seletor padrão |
  | Nome | Roboto Medium 12, centrado em x = 120, topo em y = 117 (papéis: 120); ▼ em x 228 e ▲ em x 217 se houver mais apps | texto |
  | Papéis de parede | 3 × 2 miniaturas de 68×38, x 10 + 76 × coluna, y 37 + 42 × linha; "1/6" terminando em x = 234 | foco: contorno de 2 px no destaque |

  - **Abre em Jogos.** Apps do **mais baixado para o menos** (contagem do GitHub, somando as versões, atualizada só quando o catálogo é gerado de novo).
  - **Banner:** troca a cada 5 s e para com o foco nele; ← / → trocam à mão e Enter abre a página do app. As imagens ficam só na internet (`destaques/` do AuriumStore) e no cache do cartão.
  - **Papéis de parede:** um **tema por tela**, com até 6 imagens (Nuvens, Mar, Montanhas, Floresta, Deserto e Espaço); passar da beirada abre o tema seguinte. Só o tema da tela fica na RAM. **Enter baixa (64 KB) e já põe na área de trabalho.** Os do sistema que já estão no aparelho usam o arquivo dele; os outros viram a imagem própria da conta, no C:, e funcionam sem o cartão. São desenhados por código em `firmware/tools/gerar_papeis.py`. Para pôr mais, basta publicar no AuriumStore (`papeis/`), sem mexer no firmware: até 16 temas.
  - **Teclas:** o foco começa no primeiro app. ↑ vai ao banner, às abas e à barra; Tab passa abas → banner → itens → barra. Nas abas, ← / → trocam na hora. Esc ou Del fecham.
- **Página do app** (Enter), em três partes trocadas com ↑ / ↓: o topo (ícone, nome, autor, categoria, tamanho, o botão **Instalar / Atualizar / Abrir** e os prints de 96×54; Enter num print o mostra na tela inteira), **Sobre** e **Informações** (versão, última atualização, categoria, tamanho, "Disponível para" e permissões).
- **Desinstalar** (vermelho, embaixo do Abrir ou Atualizar) aparece com o app instalado; as perguntas são as mesmas das Configurações.
- **Só o que está na tela fica na RAM** (regra do mantenedor, 2026-12-23; vale para o sistema todo): ao abrir outro app, o de antes grava o estado em JSON (no C:) e sai da memória, e volta de onde estava. A Loja faz o mesmo antes de baixar e instalar, e ao abrir um app pela página dele. **Depois de um PNG, chamar `releasePngMemory()`**: a biblioteca segura ~44 KB.
- **Instalar** pergunta **"Onde você quer instalar?"**: Memória interna (C:) ou Cartão SD (D:), com o espaço livre de cada um e as permissões do app (Enter instala, Esc cancela), e então baixa e instala. A mesma tela aparece no Instalador, depois da confirmação. Uma atualização fica no disco onde o app está. Só administrador. Um app que não foi feito para o aparelho mostra "Indisponível".
- **Catálogo:** `catalogo/` do repositório AuriumStore, pelo `raw.githubusercontent.com`; pacotes pelo GitHub Releases (o firmware segue o redirecionamento, só para o GitHub). A assinatura é conferida na chegada e a cada abertura, e uma série menor que a última vista é recusada (`/config/loja.json`, no C:). As imagens têm o SHA-256 no nome. Fica em `/cache/loja`; sem internet, a Loja mostra o catálogo guardado. [ABERTO: trocar pelo `aurium.roothub.com.br`; hoje só existe a chave de teste.]
- Limites: 60 apps na lista, 256 KB de catálogo.
- **Ícone dos apps instalados:** a ferramenta da loja põe no pacote `icones/36.bin`, `20.bin` e `10.bin`; o sistema usa em todas as listas, na barra e na Visão de tarefas. App sem eles (feito antes disso) continua com o quadrado na cor dele.
- **Conexões TLS usam sempre `ClienteTls` (`core/cliente_tls.h`)**, nunca o `WiFiClientSecure`: a biblioteca, ao fechar a conexão, podia fechar junto o primeiro arquivo aberto do sistema, de qualquer tarefa.

### App Rádio Mundo (2026-12-25; navegação por país, estado, cidade e rádio pedida pelo mantenedor, sem globo) [1.0.0 publicado na Loja, catálogo série 10; testado no clássico pela serial; falta o mantenedor ouvir e aprovar]
- App da Loja em Lua (`oficiais/radio_mundo` do AuriumStore), inspirado no Radio Garden, mas sem usar nada dele. As rádios vêm do **Radio Browser** e as cidades do **Natural Earth**, os dois de domínio público. `ferramentas/radios.py` baixa, testa uma a uma e gera as listas: 160 países, 1.427 cidades, 5.613 rádios. Pede o Aurium **0.0.14**.
- **Quem toca é o sistema** (`core/radio.*`, API `radio` em `docs/api-apps.md`): só MP3 por `http://`, até 192 kbps, decodificado pelo minimp3 (CC0, `firmware/lib/minimp3`, mudado para gastar menos: os dois canais viram um antes da síntese, que trabalha dentro do próprio estado; conferido com outro decodificador: o erro fica de 34 a 95 dB abaixo do som). Confere `rede::publico` antes de ligar.
- **RAM medida:** ~45 KB com o alto-falante (25 do decodificador, 5,5 da tarefa, 8 a 24 de som guardado). Com o app aberto sobram ~26 KB; minimizado, ~85 KB. Processador: 8%. **Limite:** a janela do TCP (5,7 KB) não dá conta de 192 kbps vindos de muito longe (Japão), e a música falha.
- **Voltar ao app com a música de fundo** a para por 1 a 2 s: abrir o app gasta mais RAM por um instante. `texto::reservarPapel` guarda 7 KB para a barra e os textos enquanto um app de rádio está aberto.
- **Wi-Fi** (`core/wifi.cpp`, vale para o sistema todo): cada pacote recebido é copiado para um bloco do tamanho dele (`__wrap_wlanif_input`), porque o da biblioteca tem 1,7 KB. São no máximo 10 desses. **Não baixar esse número sem a cópia:** com 6, o Wi-Fi travou.
- **Áudio em segundo plano (seção 7):** minimizado, continua; fechado, para. Um app que não cabe junto pausa a rádio, e ela volta quando ele fecha; a Loja também, por 1 min. Para também ao trocar de conta e ao desligar. No Gerenciador de tarefas é o item **Rádio**, com Desligar.

| Elemento | Geometria (na tela inteira) | Cor |
|---|---|---|
| Caminho ("Países", "Brasil", "Brasil/Bahia", "Brasil/Bahia/Salvador"; se não couber, "…/Salvador") | Medium 12, x = 4, topo em y = 15; linha em y = 30 | texto; linha |
| Lista | 5 por tela, topos em y 35 + 16 × linha, x = 14; em foco, Medium 12 e a seta padrão | texto |
| Cidades ou rádios de cada item | Roboto 12, termina em x = 226 | apagado |
| Favorita e tocando | coração de 9×8 e 4 barras de som de 11×9, até x = 226 | destaque |
| Faixa de baixo | y 117 a 134: barras de som e a música, um aviso ou a dica | faixa do tema; erro em vermelho |
| Tela grande | nome (Roboto 18 ou, comprido, Medium 14) em x = 14, y = 16; cidade em y = 38; música em até 2 linhas em y 55 e 69; 24 barras de 6 px com o pé em y = 113; dica e volume em y = 117 | barras no destaque |

- **Teclas:** ↑ / ↓ andam; Enter ou → entram; Esc, Del ou ← voltam. Nas listas de países e de cidades, digitar pula para o nome (junta as letras por 1,5 s). Nas rádios: Enter ouve, de novo (ou T) abre a tela grande; F guarda nas favoritas (até 60), que ficam no alto dos países. Espaço para e volta a tocar; `-` e `=` mudam o volume. O foco começa no país do idioma.
- Esc nos países, com a rádio ligada, pergunta antes de fechar e lembra do Opt + ponto.
- **Estados:** só nos países com 25 cidades ou mais (Alemanha, Argentina, Brasil, Canadá, Espanha, Estados Unidos e México); nos outros, do país vai direto às cidades. A lista inteira nunca fica na RAM: só a parte da tela.
- "Outras rádios", no fim de um país, reúne as que não dizem a cidade.

## 12. Loja, pacotes e plataforma de desenvolvedores

### 12.1 Assinatura de código (code signing)
- Catálogo: um JSON estático com nome, versão, hash e URL de cada app.
- **Hospedagem (catálogo, Aurium Update e pacote de Recuperação), num só lugar:**
  - **Na v1:** os arquivos ficam no **GitHub Releases** (grátis). Bucket na GCP só quando vier a loja paga (12.6).
  - **Endereço gravado no firmware: `https://aurium.roothub.com.br/`**, um subdomínio do domínio que o mantenedor já tem (`roothub.com.br`). Trocar de hospedagem depois não exige atualizar os aparelhos.
  - Como funciona:
    - O subdomínio aponta (registro **CNAME** no DNS do `roothub.com.br`) para o **GitHub Pages** do projeto. O Pages aceita domínio próprio com HTTPS grátis.
    - O Pages serve só os arquivos pequenos: o **índice assinado** (`index.json`) e o **catálogo**.
    - O índice diz qual pacote baixar para cada modelo (clássico ou Adv). Os pacotes grandes (Update, Recuperação, apps) ficam no **GitHub Releases**, com o endereço listado no índice.
    - O firmware precisa **seguir redirecionamentos HTTP**, porque o GitHub Releases redireciona os downloads.
  - O firmware guarda também um **endereço reserva** (o `github.io` do projeto, sem o domínio próprio), usado se o domínio falhar.
  - Como o índice é assinado, quem controlar o DNS consegue no máximo tirar o serviço do ar, nunca entregar um pacote falso.
- Cada pacote é assinado com **Ed25519**. O SO traz só a **chave pública** e recusa qualquer pacote com assinatura inválida, porque basta mudar um byte para a assinatura deixar de valer.
- A **chave privada nunca entra no repositório nem no aparelho**. Fica offline (de preferência numa chave física, tipo YubiKey).
- Fora do modo desenvolvedor, o sistema **só executa código assinado**.

- **Repositório da loja: `roothubsoftwares/AuriumStore`, público** (2026-12-21; no PC, `D:\AuriumStore`). `oficiais/` tem o código dos apps do projeto; `terceiros/`, só uma ficha por app (repositório + commit exato; ainda não aberto). Os `.aup` vão para os Releases e o catálogo assinado para `catalogo/` (primeiro publicado: o Dado 1.0.1, em 2026-12-21). `ferramentas/loja.py` confere, empacota e assina; por enquanto só com a **chave de teste**.

### 12.2 Pacote `.aup` (Aurium Package) e Instalador
> **Formato fechado em 2026-12-21** (`docs/FORMATO.md` do AuriumStore; vale por cima do desenho abaixo): zip **sem compressão**, nesta ordem: `SIGNATURE`, `ARQUIVOS` (SHA-256, tamanho e caminho de cada arquivo), `manifest.json` e o resto. A `SIGNATURE` usa as duas linhas do `.sig` do sistema (`core/assinatura.h`), com `tipo` `"app"`, e assina o `ARQUIVOS`. O `icon.png` tem 144×144. O manifesto ganhou `descricao`, `aurium_min`, `categoria` e `aparelhos`; o texto e os prints da Loja ficam na pasta `loja/` do app, fora do pacote. O instalador só aceita pacote sem `SIGNATURE` com o modo desenvolvedor ligado.

Um `.aup` é um zip com extensão própria (como o APK):
```
controle_remoto.aup
├── manifest.json    nome, id, versão, autor, permissões, idiomas, versão mínima do SO
├── main.lua
├── icon.png
├── lang/            pt.json, en.json, es.json
├── ajuda/           pt.txt, en.txt, es.txt (opcional; aberto com Opt + I)
├── assets/
└── SIGNATURE        assinatura Ed25519 de todo o resto
```
Fluxo do Instalador de Pacotes:
1. O usuário copia o `.aup` para o SD (ex.: `/instalar/`) ou baixa pela Loja. Ao detectar um `.aup` em `/instalar/`, o sistema pergunta se quer instalar.
2. Tela de confirmação: nome, versão, autor, **permissões pedidas** ("Este app quer usar: Wi-Fi, Microfone") e **origem**:
   - **Oficial** (assinado pela loja): instala direto.
   - **Developer ID** (assinado por desenvolvedor certificado, ver 12.4): instala com aviso informativo.
   - **Não assinado**: só com o modo desenvolvedor ligado, com aviso em vermelho.
3. Descompacta em `/apps/<app_id>/`; o ícone aparece no launcher.
4. Se o app já existe, a tela vira **"Atualizar"** e os dados em `/data/<app_id>/` são mantidos.

### 12.3 Modo desenvolvedor
- Ligado em Configurações, com aviso. Permite instalar e rodar apps não assinados **naquele aparelho**.
- Mostra as pastas do sistema no app Arquivos e logs extras.
- Aparelhos comuns continuam aceitando só apps assinados.

### 12.4 Developer ID
- O mantenedor assina a **chave pública de um desenvolvedor confiável**, gerando um certificado.
- Apps assinados com a chave desse desenvolvedor + certificado válido instalam em qualquer aparelho, mesmo fora da loja.
- O sistema deve suportar **revogar** um certificado (lista de revogação baixada com o catálogo).

### 12.5 Ferramentas e documentação para desenvolvedores
- CLI `aurium` no PC, escrita em **Python**, **só para Windows** por enquanto:
  - `aurium new` → cria um app de modelo
  - `aurium run` → roda no **simulador** no PC
  - `aurium push` → manda o app para o Cardputer pela **serial USB** (o mesmo canal do Terminal; requer modo desenvolvedor)
  - `aurium package` → gera o `.aup`
  - `aurium publish` → envia para revisão da loja (fluxo abaixo, em "Publicação")
  - `aurium keygen` → gera o par de chaves Ed25519 do desenvolvedor (Developer ID, ver 12.4)
  - `aurium sign` → assina um `.aup` com a chave do desenvolvedor + certificado
- **Simulador:** o **núcleo C++ compilado para o PC** (HAL "desktop" com SDL2), rodando o mesmo código do aparelho. Não haverá simulador só de Lua nem versão web por enquanto.
  - Imita o **limite real de RAM** do aparelho (~200–300 KB para SO + apps).
  - App que estourar o limite mostra a mesma **tela azul** do aparelho (seção 6).
- Documentação pública: primeiros passos, estrutura do app, referência do manifesto, referência da API (tela, teclado, arquivos, rede, notificações, idiomas), ciclo de vida (`on_start`, `on_suspend`, `on_resume`, `on_close`), permissões e **guia de design**.
- **Publicação** (entrar na loja = ter um pull request aceito no repositório de catálogo):
  - **Padrão: `aurium publish` automático.**
    1. Valida o app: manifesto, permissões e tamanho.
    2. Faz login no GitHub pelo **fluxo de dispositivo** (OAuth device flow): mostra um código, o desenvolvedor o digita em `github.com/login/device`. A CLI nunca pede a senha. O token fica guardado no Gerenciador de Credenciais do Windows e o login vale para as próximas vezes.
    3. Cria o fork do catálogo, grava a ficha do app e abre o pull request sozinha.
  - **Alternativa (se o login ou a API do GitHub falhar): semiautomático.** A CLI valida, gera a ficha (`<app_id>.json`) e abre no navegador a página de criar o pull request; o desenvolvedor só confere e confirma.
  - O pull request leva o **link do código-fonte** (repositório do desenvolvedor + commit exato), **nunca o `.aup` pronto**. Assim o que o mantenedor revisa é exatamente o que vai para a loja.
  - Depois do pull request:
    1. Um **robô do catálogo** (GitHub Actions) baixa o código naquele commit, gera o `.aup` e o testa (manifesto, permissões coerentes, tamanho, abre no simulador).
    2. O **mantenedor revisa** o código e aprova.
    3. O mantenedor **assina com a chave da loja**, que fica offline (12.1), e o app é publicado no catálogo.

### 12.6 Monetização
- **v1:** apps gratuitos + doações (GitHub Sponsors / Apoia.se / Pix na tela Sobre).
- **Futuro – loja paga:**
  - A Loja mostra um **QR code**; o pagamento é feito no celular (Pix ou cartão via Mercado Pago/Stripe).
  - Backend próprio (GCP) confirma o pagamento e emite uma **licença assinada** ligando `app_id` à identidade do aparelho.
  - Apps pagos ficam num bucket privado; o download só é liberado com licença.
  - O SO confere a licença ao instalar e ao abrir. Conta do usuário para recuperar compras após troca de aparelho ou reset.
  - Modelo freemium possível (app grátis + pacote pago).
  - Limite honesto: num SO aberto, pirataria não é 100% evitável; o objetivo é tornar comprar mais fácil que piratear.
  - Receita entra no CNPJ do mantenedor.

### 12.7 Distribuição e instalação do sistema
- Repositório **público** no GitHub (público de vez em 2026-12-22, para os testes de atualização; antes privado, aberto só para o teste do passo 7 em 2026-12-19 e fechado de novo no mesmo dia); só o mantenedor faz push. Contribuições por fork + pull request. Branch `main` protegida.
- Primeira instalação, sem programa da M5:
  - **ESP Web Tools**: página no GitHub Pages com botão "Instalar Aurium OS" (Chrome/Edge no computador, via Web Serial).
  - **M5Burner**: publicar lá também, o que faz o Aurium aparecer no catálogo do Launcher (bmorcelli).
  - **esptool**: para usuários técnicos.
- Se o aparelho não entrar em modo de gravação: segurar o botão **G0** ao plugar o USB.

### 12.8 Licença e marca
- Sistema: **GPLv3 ou posterior**, com **exceção para apps** (apps que só usam a API do Aurium podem ter qualquer licença).
  - A exceção vale **só para apps em Lua** que usam a API pública. Módulos nativos em C++ não estão cobertos.
  - Texto aprovado pelo mantenedor: `docs/licenca/EXCEPTION-APPS.md` (inglês, versão de referência) e `docs/licenca/EXCECAO-APPS.md` (tradução).
- **Titular do copyright:** o mantenedor, como **pessoa física**.
- SDK, exemplos e modelos de app: **MIT**.
- "Aurium OS" como **marca**; o README diz que forks devem usar outro nome.
- `CONTRIBUTING.md` com as regras de contribuição.
- Contribuições exigem um **CLA** (acordo de licença do contribuidor): quem contribui permite que o mantenedor relicencie o código, inclusive com licença comercial no futuro. Usar um robô de CLA no GitHub (ex.: CLA Assistant) para coletar a assinatura no pull request. Texto: `docs/licenca/CLA.md` (inglês, referência) e `docs/licenca/CLA-pt.md` (tradução).
- Os textos de licença ainda têm campos a preencher: `<NOME DO TITULAR>` / `<COPYRIGHT HOLDER NAME>`, o ano e a cidade do foro no CLA.

## 13. Roadmap (depois da v1)

- Cofre de senhas offline que digita a senha via USB HID (com todos os rádios desligados enquanto o cofre está aberto)
- Deck de atalhos para o PC (USB HID)
- Controle remoto IR universal: **programado em 2026-12-23** e publicado na Loja (1.0.3, com o mouse USB, catálogo série 9; pede o Aurium 0.0.10) [proposta: falta testar com aparelhos de verdade e aprovar as telas]. App em Lua no AuriumStore (`oficiais/controle_remoto`), com a API `ir` e `pacote` (`docs/api-apps.md`, `core/ir.*`). Início em lista com o Adicionar no fim (opção A, escolhida pelo mantenedor). Os códigos vêm do Flipper-IRDB (CC0) e do SmartIR (MIT), gerados por `ferramentas/codigos_ir.py`. No controle, V é Voltar e Esc sai
- Comunicador LoRa / Meshtastic (Unit LoRaWAN 915)
- Apps de conversa com notificações
- Loja paga com QR code e licenças (ver 12.6)
- Acesso remoto ao terminal pela rede (estilo SSH), com autenticação forte — só depois de uma revisão de segurança
- **Criar apps sem programar** (ideia inspirada no UIFlow2; caminho a escolher):
  - **Editor de blocos próprio:** site do Aurium feito com o **Blockly**, que já gera Lua. Inclui o simulador web e um botão "Baixar app" que entrega um `.aup`.
  - **Conversor de projetos do UIFlow2:** `aurium import` traduz os blocos para Lua e gera o `.aup`. Cobre só o básico e depende do formato de arquivo da M5.
  - **Rodar projetos do UIFlow2 no aparelho:** já existe (seção 4, "Apps em Python"). A ideia tinha sido descartada pela RAM; a medição de 2026-12-22 mostrou 24 KB num projeto simples.
  - Apps feitos assim saem **sem assinatura**: instalam só no modo desenvolvedor ou depois de passar pelo `aurium publish`.

## 13.1 Versão Lite: o que fica no firmware (decidido e programado em 2026-12-23; instalação limpa testada no clássico)

Vale por cima do que as outras seções dizem sobre papéis de parede, idiomas e apps que vêm no sistema.

- **O que se baixa do Git e se instala é a Lite**, que usa só a memória interna. **Com um cartão SD**, o aparelho baixa o resto sozinho, e a pessoa não percebe a diferença.
- **Apps que vêm no sistema:** Meu M5, Arquivos, Lixeira, Configurações, Gerenciador de tarefas, Terminal, Loja, Instalador, Aurium Remote e Mensagens. São em C++ e não rodam do cartão.
- **Gravador e Editor de texto não vêm no sistema:** serão **apps da Loja**, que a pessoa baixa, como os jogos (ainda não existem). O dock de uma conta nova tem Configurações, Aurium Remote, Loja, Terminal e Arquivos.
- **Conexões sempre presentes:** Bluetooth, Wi-Fi, infravermelho e USB. A porta Grove ainda não tem uma API para os apps.
- **Papéis de parede:** só o padrão, `alvorada`, não pode ser apagado; os outros aparecem em Personalizar (todos os que estão no cartão, inclusive os baixados na Loja) e saem com **Del** ou com um clique em "Del: apagar", para todas as contas. Um apagado não volta sozinho (fica a marca `<nome>.raw.apagado`), só pela Loja. O `alvorada` fica na flash e, sem o cartão, serve para a área de trabalho **e para o bloqueio**. Os outros 5 (`noite`, `dia`, `dourado`, `nevoa`, `aurora`; na flash, só as miniaturas) ficam em `pacotes/wallpapers/*.raw` e baixam para `/system/wallpapers` do cartão. Com o `noite` baixado, ele é o padrão do bloqueio. Mudar uma imagem muda o SHA-256 em `core/pacotes.cpp` (o `gerar_recursos.py` mostra).
- **Idiomas:** português, inglês e espanhol no firmware, os únicos na primeira tela. Os outros (hoje, o francês) só baixam com um cartão presente; o arquivo fica no C:.
- **Quando baixa** (`core/pacotes.*`):
  - no fim da instalação, com Wi-Fi e cartão. **Sem cartão (ou sem Wi-Fi), vai direto para a área de trabalho**;
  - **depois, sozinho**, se faltar algo: com a conta aberta, Wi-Fi, cartão, 20 s sem teclas e nenhum app da Loja na tela. Um item por vez; uma tecla interrompe, e o item que falha 2 vezes fica para o próximo boot, sem segurar os outros;
  - quando a pessoa escolhe um papel que falta.

- **O backup do sistema saiu da flash** (2026-12-23): uma cópia só na memória interna e a de reserva no cartão SD (9.11).

## 14. Em aberto

- Criar no DNS do `roothub.com.br` o **CNAME `aurium` → GitHub Pages** do projeto, quando o repositório público existir (ver 12.1)
- Preencher nome do titular, ano e cidade do foro nos textos de `docs/licenca/`
- **Saúde da bateria** (9.12): confirmar se o carregador do Cardputer-Adv pode ser controlado pelo firmware (no clássico não pode) e medir como o clássico detecta que está carregando.
- Tela de bloqueio (seção 5): **foto da conta**. Os desenhos padrão (5 animais de montanha em 2 fundos) estão no firmware (2026-12-23). Falta: a tela de escolher o desenho em Configurações → Usuários → Minha conta (9.13), que ainda mostra "em construção", e se a pessoa pode usar uma foto própria (e como ela chega ao aparelho).
- **Dormir** (seção 5): medir quanto de bateria o Cardputer clássico gasta dormindo e confirmar como o Cardputer-Adv dorme e acorda.
- Confirmar se o **Cardputer-Adv tem relógio com bateria** (9.5). Se tiver, a "hora não acertada" só acontece no clássico.
- **`img/perfil.png`** (os 9 animais com a marca-d'água do Dreamstime) saiu do uso em 2026-12-20, trocado por outros desenhos (hoje, os animais). Não pôr a imagem no repositório nem no firmware.
- Testar pelo Gadgetbridge o play/pause e a chegada do nome da música, a resposta a mensagens e o envio de arquivos (as notificações, a hora e os comandos de música já funcionam; ver 9.1).

## 15. Estado do desenvolvimento (levantado em 2026-12-19)

Resumo do que já existe no firmware, montado a partir das conversas "Desenvolvimento M5" (firmware), "Descrição do projeto" (especificação) e "M5Remote" (acesso remoto), do git e do código. **Atualizar esta seção a cada marco.**

- **Versão:** 0.0.14 (`AURIUM_VERSAO` no `platformio.ini`), testada no Cardputer clássico (COM5). Cerca de 10.700 linhas de C++ em `firmware/src/` (`hal/`, `core/`, `ui/`, `app/`).
- **Repositório:** `roothubsoftwares/Aurium` no GitHub, público (2026-12-22; 12.7). O programa do PC e o servidor do Aurium Remote ficam no repositório à parte `roothubsoftwares/AuriumRemote` (também público desde 2026-12-22).
- **Quem faz o quê:** a conversa "Descrição do projeto" define as regras neste arquivo, a "Desenvolvimento M5" implementa e testa no aparelho, e a "M5Remote" cuida do acesso remoto. As três editam este arquivo: reler antes de mudar.

### Histórico de commits (2026-12-19)

| Commit | O que entrou |
|---|---|
| `b366918` | Aurium OS 0.0.6: primeiro commit (núcleo, login, setup, Configurações, motor Lua, Visão de tarefas, ajuda) |
| `baa234f` | Licença GPLv3 e README |
| `75e9dc3` | Tela de carregamento, setup e pop-up redesenhados |
| `6938c42` | Setup Wi-Fi: atalho sublinhado no Pular (e não no Ok) |
| `87b212c` | Pacote de idioma francês (teste do passo 7 do setup) |
| `ea3af98` | Setup: nome, senha, fuso, dispositivo e atualização no molde de formulário |
| `cc87faf` | Área de trabalho nova, barra superior nova e M5Remote do aparelho |
| `40f1a34` | Segurança de rede e USB (6.1); Wi-Fi e procura de atualização durante o boot |
| `6443d37` | Aurium Remote pela internet, com aprovação no aparelho |
| `6ceabd8` | Endereço publicado do servidor do Aurium Remote |
| `4390eb2` | Ícones do Aurium Remote na área de trabalho e na barra |

### Pronto (aprovado no aparelho)
- **Boot:** tela de carregamento com os 4 pontos animados e o mínimo de 3 s; Wi-Fi e procura de atualização começam durante ela.
- **Setup completo (seção 10):** idioma, boas-vindas, Wi-Fi, nome, senha (duas vezes), fuso pela rede ou hora atual sem Wi-Fi, nome do dispositivo e atualização (passo 7, com o francês de teste). Comandos `previa ...` para testar cada tela.
- **Login e bloqueio:** escolha de conta, tela de senha com a espera crescente, bloqueio pós-login com hora, data e temperatura (Open-Meteo), Opt + Esc para trocar de perfil.
- **Área de trabalho e barra superior** no layout novo (grade 4 × 2, "+", Tab entre grupos, caixa de status, bateria, hora), com a grade de todos os apps e o menu de energia (Trocar de conta, Dormir, Desligar).
- **Pop-up do sistema** com as 6 categorias, o **seletor** padrão, as **caixas de texto** e a regra das senhas.
- **Configurações (seção 9):** os 13 itens existem, com tudo salvo na hora. Wi-Fi, Personalizar, Data e hora, Região e idioma, Acessibilidade, Som, Tela e bloqueio, Armazenamento (gráfico), Aurium Update, Sistema (inclusive Recuperação em passos) e Usuários (criar, trocar o tipo e excluir contas) funcionam.
- **Contas:** várias contas, administrador e usuário, com senha opcional em hash na NVS.
- **Motor de apps Lua:** sandbox, limite de **120 KB** por app (`LIMITE_KB` em `app/lua_app.h`, provisório), tela azul `:'(`, textos em `lang/` e a API `ui`, `sys`, `dados` e `json` (descrita em `docs/api-apps.md`). Apps de exemplo em `exemplos/` (`dado`, `teste_memoria`). Para jogos (0.0.7): `ui.quadro`, `ui.pixels`, `sys.ritmo`, `sys.apertada` e `sys.tom`; o primeiro é o Raptor, no AuriumStore.
- **Multitarefa:** suspensão em JSON, Visão de tarefas (Opt + Espaço), Alt + Tab, ajuda do app e do sistema (Opt + I).
- **Desligar e Dormir** (sono profundo, acordando pelo G0).
- **Idiomas:** português, inglês e espanhol embutidos e pacotes de idioma do SD (francês de teste).
- **Segurança (6.1):** nada escuta na rede, filtro `rede::conferirDestino` contra destinos da rede local, shell da serial limitado fora do modo desenvolvedor.
- **Aurium Remote:** ID de 9 dígitos e acesso ao M5 pelo PC pela internet (Cloudflare Worker), sempre com o pop-up de Decisão no aparelho (seção 3).

### Feito em 2026-12-21, testado pela serial (falta ver na tela)
- **Sistema sem o cartão:** drive C: (LittleFS na flash) com as configurações e as preferências das contas; o aparelho sobe igual sem o cartão.
- **Dois discos** no Meu M5, no Arquivos e no Armazenamento (C: e D:).
- **Atualização com assinatura Ed25519** (chave de teste) e "Voltar para a versão anterior"; desde a 0.0.13 pelo cartão e pela recuperação (9.11).
- **Apps em Lua no C: ou no D:**, com Mover nas Configurações → Aplicativos.
- Detalhes e medições em `docs/PLANO_ARMAZENAMENTO.md`.

### Provisório ou incompleto
- **Fotos das contas:** os 5 animais de montanha já aparecem (2026-12-23), mas a escolha em Usuários → Minha conta ainda mostra "em construção".
- **Configurações:** em Aplicativos, Buscar atualização e Idioma do app ainda não fazem nada.
- **Aurium Update e downloads do setup:** HTTPS direto do GitHub com o SHA-256 gravado no firmware. Com o repositório agora público (2026-12-22) os dois voltam a funcionar; falta o índice assinado do `aurium.roothub.com.br`.
- **Área de trabalho:** o menu de opções do app (segurar Enter) não existe; o ícone de download só é testado pelo comando `barra`.
- **Visão de tarefas:** o Opt + Q ainda não roda o `on_close()` nem pergunta "Deseja salvar?".
- **Gerenciador de tarefas com quatro páginas** (seção 8): programado em 2026-12-23; falta testar no aparelho.

### Em andamento (2026-12-19, ainda sem commit)
- **Janela de pastas** (conversa "Desenvolvimento M5"): uma só janela para o **Meu M5** (começa no aparelho, com o cartão SD) e o **Arquivos** (começa nos Documentos da conta), com os ícones novos de arquivo, disco e pasta vazia e os botões da janela (buscar, fechar, mais, minimizar). Ver `ui/app_pastas.h`; o layout vai entrar na seção 11.
- **O M5 acessando o PC** (conversa "M5Remote"): tela do PC em JPEG e controle de mouse e teclado pelo Cardputer (seção 3).

### Ainda só no papel
- **Gravador e Editor de texto**, que serão apps da Loja (13.1).
- **Bluetooth com iPhone** e controle de música (as mensagens do Android funcionam desde 2026-12-23; a resposta está programada, falta testar com o celular).
- **API de notificações para os apps** e **ícone de pause** (o áudio em segundo plano existe desde a 0.0.14, para as rádios).
- **Developer ID** e a **CLI `aurium`** com o simulador (seção 12).
- **Integridade dos apps no SD** (hashes por arquivo, 7.1), as permissões do manifesto e a permissão `net` dos apps.
- **Criptografia da flash e Secure Boot** (6.1), que dependem de decisão do mantenedor.


# Andamento do Aurium OS

Resumo do que já foi feito, medido e decidido, montado a partir de todas as conversas de desenvolvimento (17 a 19/12/2026). As regras e o desenho de cada tela estão no [`CLAUDE.md`](../CLAUDE.md); este arquivo conta **o que existe hoje** e **o que falta**.

Última atualização: 2026-12-25.

## Em uma frase

O Aurium já liga, faz o setup completo, entra em contas com senha, tem área de trabalho, Configurações, apps em Lua numa sandbox com suspensão e multitarefa, e acesso remoto pela internet. O Bluetooth já recebe as mensagens de um Android. Ainda faltam a chave de assinatura definitiva e os apps de texto e gravação, que serão da Loja.

## Linha do tempo

| Data | O que aconteceu |
|---|---|
| 17/12 manhã | Revisão do rascunho do CLAUDE.md (v0.7 → v0.8). Decididos a CLI `aurium` (Python, Windows), o simulador (núcleo C++ com SDL2), a tela azul `:'(`, o `aurium publish` automático, a licença (GPLv3+ com exceção para apps em Lua e CLA) e a hospedagem (`aurium.roothub.com.br` → GitHub Pages + Releases). Textos de licença em `docs/licenca/`. |
| 17/12 | **Prova de conceito de Bluetooth** (`poc/ble_medicao/`): mediu a RAM com Wi-Fi + BLE e decidiu pela conexão BLE aberta em modo econômico. Teste com o **Gadgetbridge** (`poc/bateria_notif/`): hora, notificações e comandos de música funcionando. |
| 17/12 tarde | Atalhos com Opt, Visão de tarefas, ajuda (Opt + I), áudio em segundo plano, limite de RAM por app, contas de usuário. |
| 17–18/12 | Especificação de todas as telas a partir dos protótipos: boot, login, bloqueio, área de trabalho, setup, desligar/dormir, pop-up, Configurações. |
| 18/12 | **Começo do firmware** (`firmware/`), versões 0.0.1 a 0.0.6: HAL, teclado, SD, shell serial, fontes Roboto, contas com senha, pop-up, barra, bloqueio, área de trabalho, setup, Configurações e o motor Lua. |
| 18–19/12 | Visão de tarefas, Alt + Tab, ajuda Opt + I. Achado e corrigido o reinício sozinho com a USB parada. |
| 19/12 | Repositório no GitHub (privado), LICENSE e README. Redesenho do boot, do setup inteiro e do pop-up. Pacote de idioma francês e tela de atualização do setup. Área de trabalho nova (grade 6×3) e barra superior nova. Segurança de rede e USB. Wi-Fi e procura de atualização no boot. **Aurium Remote** (acesso pela internet, nos dois sentidos). Janela de pastas (Meu M5 e Arquivos) com Minimizar. |
| 20/12 | Janela de pastas em **lista** (caminho no estilo Linux, Minimizar e Fechar na barra superior). Área de trabalho em **4 × 2** com ícones de 36 px e o "+" à parte. Menu ⋮ com Nova pasta, Selecionar, Mover, Copiar/Colar, Excluir, Renomear e Detalhes; tema escuro da janela aprovado. **Lixeira** (Excluir manda para ela; Restaurar, Mover, Excluir de vez). Pop-up de senha errada com texto e no tema da conta. Tela de bloqueio nova: wallpaper, temperatura e ícone do tempo pelo Open-Meteo, hora em Roboto Medium 34, data com o ano e gradiente de 110 px. Login novo: escolha de conta sempre ao ligar, tela de senha com Ok, Sair e ⏻, foto redonda de 38 px, painel de energia (Desligar, Reiniciar, Dormir, Bloquear) e tela de desligar com fade. Menu do Launcher (Apps, Notificações, Brilho, Volume, Wi-Fi/Bluetooth, Configurações e ⏻) com o painel de energia no mesmo lugar. Configurações no estilo de janela (caminho, busca, Minimizar e Fechar, ícones de 9 px, setas sem o Fn, chave na cor de destaque) e Wi-Fi numa tela só, com a força do sinal de cada rede. **Bloqueio no lugar:** ao desbloquear, volta a tela de antes (salva em `/cache/.tela.raw`); isso também acabou com o travamento ao bloquear dentro das Configurações. Personalizar novo (6 wallpapers com miniaturas, cores sólidas, Escolha a cor, imagem própria dos Documentos), item Bateria e tela de cada app com Desinstalar. Correções: lista lendo `g_l[-1]` (travava na Bateria), Minimizar das Configurações sem a pasta `tmp` e cartão SD preso depois de um reinício (o boot agora tenta destravar). **Plano de armazenamento** (`docs/PLANO_ARMAZENAMENTO.md`, depois de pensar num lançador que exigia o cartão): o sistema inteiro na flash e funcionando sem o cartão, drive C: (LittleFS na parte de 1,5 MB da flash que estava sem uso) e drive D: (cartão, opcional, também para apps), atualização pelas partes A e B; sem eFuses. Senhas com PBKDF2 de 20.000 repetições. Sem o cartão, o bloqueio guarda a tela na RAM. **Etapa 1:** assinatura Ed25519 (`aurium_sign.py` e `core/assinatura`) testada com chave de teste. |
| 21/12 | **Etapas 2 a 5 do plano de armazenamento.** Drive **C:** (LittleFS na parte `spiffs` de 1,5 MB, `core/drives`): configurações, idioma baixado e as preferências, `tmp` e `sessao` das contas saem do cartão (cópia no 1.º boot, 4 arquivos em 558 ms); **o aparelho sobe igual sem o cartão** (testado com um firmware de teste). Meu M5 e Arquivos com **Memória interna (C:)** e **Cartão SD (D:)**, Colar/Mover/Restaurar entre os dois, Armazenamento com os dois discos. **Atualização pelas partes A e B** (`core/ota`): instalar um sistema assinado do cartão, volta automática depois de 3 boots sem login, Voltar para a versão anterior. **Apps em Lua no C: ou no D:**, com Mover nas Configurações. `tools/aurium_enviar.py` manda arquivos grandes pela serial com repetição. **Terminal** no aparelho (Opt + T), com a fonte Ubuntu Mono, comandos estilo Linux e os aliases do Windows; o shell foi separado em `core/shell` para a serial e o Terminal usarem os mesmos comandos. **Bateria** com o tempo na bateria, o gráfico da carga, a previsão de quando acaba e o Consumo da bateria (partes e apps, estimado pelo tempo de cada parte; `core/bateria`, no C:). Avisos da Saúde da bateria (20% e 80%) como pop-up por cima da tela, uma vez por cruzamento; falta a notificação. **Aurium Remote:** o app se minimiza quando começa um acesso (no M5 e no PC) e o M5 pode ser só o teclado e o mouse do PC, com o desenho do que está apertado e a qualidade da conexão (medido pelo servidor: ~300 a 360 ms de ida e volta). |
| 22/12 | **Volume:** no menu do Launcher, Volume e Brilho abriam o item errado das Configurações (índices fixos, trocados quando a Bateria entrou no menu); agora usam nomes conferidos na compilação. Som virou **Volume**. Ícone de volume na barra, à esquerda do Wi-Fi. O Wi-Fi/Bluetooth saiu do menu do Launcher. |
| 22/12 | **Atalhos novos** (um filtro só, `ui/navegar`), barra inteira com ← / → dentro dos apps, **Ctrl + C, X, V, Z, Y, A** nas caixas de texto, pastas e Terminal, **print da tela** (Opt + Espaço, 0,3 s) e **registro de uso** no C: (`core/registro`, até ~96 KB, sai como `.csv` em Configurações → Sistema). Pilha principal de 10 para **12 KB** (a ajuda com o bloqueio por cima deixava 2,7 KB). Corrigido: no Terminal, `cat` e `cp` diziam "não existe" para qualquer arquivo. Para testar pela serial: `tecla <combinação>`, `arq-ler` (baixa um print), `registro [n]` e `travar [laco]`. **Trocar de conta** no painel de energia (compilado; falta testar no aparelho). |
| 22/12 | **Central no PC (estilo iTunes):** o Aurium Remote do Windows ganhou Início, Loja de apps e Atualização antes do Acesso remoto. No aparelho, o modo central (`core/central`), pela ligação local do Remote (cabo ou rede), com Sim num pop-up para instalar. Medido: ler o aparelho leva ~0,3 s pelo cabo e ~0,45 s pela rede. Testado: leitura pelos dois caminhos, chave errada, sem conta aberta, arquivo do sistema alterado e sem assinatura. **Falta testar com a conta aberta:** instalar um app e atualizar o sistema. |
| 22/12 | **Projetos do UIFlow2 (MicroPython) no aparelho:** prova de conceito (`poc/micropython/`) e, aprovada, a entrada no firmware (`app/py/`, `lib/mpy/`). Um app com `main.py` abre numa janela com Minimizar e Fechar. Testado no clássico, com Wi-Fi ligado. Uso e limites em `docs/apps-uiflow.md`. O **Instalador** abre o `.py` copiado do site e o transforma em app (C: ou cartão). |
| 22/12 | **Visual novo (Aurium Mountain), gravado e testado no clássico pela serial (teclas simuladas e prints), falta a aprovação do mantenedor:** barra superior nova, dock no lugar da grade, painel de Status, janela padrão em blocos ou lista (`ui/pasta`), três estilos de texto em três tamanhos (`ui/estilo`), pilha de janelas, 6 papéis de parede de montanha no lugar dos antigos, e `ui.pasta` na API dos apps em Lua (`exemplos/pasta`: pico de 24 KB). Conferidos os três tamanhos de texto, foto clara e escura, o Status por cima de um app e a volta do app de baixo. Não testados: ligar e desligar o Wi-Fi e o Remote pelo Status. Firmware: 2,98 MB dos 3,34 MB da partição. Discos com os nomes **/int** e **/sd**. |
| 22/12 | **Animações e busca no Lançador:** o Status entra pela direita e o Lançador desce da barra, 0,5 s para abrir e para fechar (`ui/gaveta`). Medido: 88 a 96 quadros em 0,5 s; com um app em Lua aberto, 125 KB livres com o Status na tela. Caixa Pesquisar acima de Apps, filtrando pelo nome. Testado no clássico pela serial. |
| 22/12 | **Padrão de lista e ícones novos:** uma linha só (`ui/linha.h`: ícone de 12 px, Roboto 12, 16 px entre linhas) no Lançador, energia, Configurações e menu das pastas; ícones do sistema redesenhados com poucas cores (`tools/desenhar_icones.py`), inclusive Instalador, Gerenciador de tarefas e Gravador, que não tinham. Gravado e testado no clássico pela serial (prints, tema claro e parte do escuro). Fundos escolhidos e aplicados: claro `#F7F7F7`, escuro `#292D32`, com as cores dos temas num lugar só (`ui/cores.h`). Cor padrão nova: `#379DF1` (`cor::DESTAQUE`), na barra, nos destaques e na logo; ajustada sozinha ao modo claro e ao escuro. Lançador (4 itens, 22 px entre eles) e Status refeitos com menos coisas. |
| 23/12 | **Instalação refeita**, do logo à atualização: ícones coloridos novos, pontos de progresso, escolha do modo claro ou escuro e da cor, e a pergunta Manter arquivos ou Apagar tudo quando há dados de antes. **Recuperação** com duas opções (só o sistema, ou apagar tudo). **Fotos das contas:** 5 animais de montanha. Corrigido: a limpeza total passava dos 5 s do vigia e o aparelho reiniciava no meio. Também corrigido: com a memória interna vazia, a pasta `/system/lang` não era criada e o pacote de idioma não seria instalado (falta conferir o download num aparelho recém-apagado, com Wi-Fi). **Até 30 contas** (eram 10): testado com 30 contas com senha e nomes longos: 326 de 630 entradas da NVS em uso, entrar numa conta custa ~40 ms a mais, e o C: não cresce com contas sem nada guardado. Excluir uma conta agora apaga também os Documentos dela no C: (antes ficavam). As contas do formato antigo são convertidas no boot (não testado: o aparelho já estava vazio). Testado no clássico pela serial: instalação completa sem Wi-Fi no modo escuro, a tela de atualização com o download, as duas recuperações e as duas respostas do Restaurar. |
| 23/12 | **Letras de atalho, caixas de texto com Enter, Status e computadores seguros do Remote (testado no clássico pela serial, com um PC de teste pela internet):** uma letra sublinhada em cada botão e item (`ui/atalho`); as caixas só digitam depois do Enter, menos as senhas de entrar e desbloquear; Status sem bateria, com o Wi-Fi desligando de verdade e o Enter segurado abrindo as configurações; PC marcado como seguro entra sem perguntar, também pela internet e com o app fechado. Medido com a ligação sempre aberta: ~135 KB livres, maior bloco 104 KB na área de trabalho. A procura de atualização vai antes da ligação (as duas juntas deixavam 40 KB e a RAM em pedaços); ao abrir um app com menos de 125 KB livres ou bloco menor que 60 KB, a ligação parada sai e volta sozinha (~1 min depois, quando couber): sem isso o Raptor não reabria. Com chave errada, sem chave ou PC desconhecido com o app fechado, nenhum quadro sai. Não testado: a janela nova do programa do PC (só a parte de rede) e a entrada pela rede local e pelo cabo depois da mudança. O lado do PC está em `D:/M5Remote/pc`, sem commit. |
| 23/12 | **0.0.13: uma cópia só do sistema na flash, reserva no cartão e programa de recuperação** (`particoes.csv`, `recuperacao/`). Sistema em 65,1% de 4,5 MB (com quatro papéis de parede baixados para o cartão em vez de gravados; falta testar o download no aparelho); recuperação 748 de 768 KB; C: 2,6 MB. Testado: a manutenção abre sozinha com o sistema estragado (cabeçalho apagado de propósito), as telas, e contas e C: preservados. Reserva depois do login: 3,25 MB em 3,3 s; com 1 MB do sistema apagado, restaurou pelo cartão em 20 s; uma cópia com 1 byte trocado foi recusada sem tocar na flash. **Falta testar:** atualizar e voltar de versão pelo cartão, 3 travamentos, sem cartão, Del ao ligar, Apagar tudo. |
| 23/12 | **Controle remoto universal (app da loja), 1.0.2 publicado na Loja; os testes foram no PC:** TV 122 marcas, ar 193, ventilador 85, box 64, projetor 55 e DVD 26. Precisa do cartão SD (2 MB) e do Aurium **0.0.9** (gravado no clássico, com `core/ir`). A 1.0.0 dava tela azul ao abrir: o sistema guardava o texto do programa (34 KB) enquanto o compilava, e a RAM acabou com o app em 96 KB. Na 0.0.9 o texto é lido aos poucos, e o app foi dividido em partes. As telas azuis seguintes foram, pelos números do registro (30 KB de base + 71 KB do programa = pico de 109 KB), com a 1.0.0 ainda instalada: o aparelho não tinha atualizado o app. A 0.0.10 limpa o lixo do Lua antes de faltar RAM, e na 1.0.2 só o passo atual fica carregado (falta testar no aparelho). **0.0.11:** a tela do Instalador segurava 44 KB depois de desenhar o ícone PNG (era a falta de memória depois de atualizar pela Loja), e o Lua desperdiçava ~36%. Um teste automático no aparelho, com o infravermelho simulado, fez TV → Samsung → ligada → salvar → usar sem erro; o menor valor de RAM livre foi 18,9 KB. **0.0.12:** o mantenedor ainda teve tela azul na 0.0.11 com 36 KB livres: juntar textos não pedia a memória de novo depois da limpeza. Reproduzido no aparelho (caía na 4.ª volta de 1.500) e corrigido (fez as 1.500). Falta: testar o infravermelho com aparelhos de verdade e medir a memória do app no aparelho. |
| 23/12 | **Aurium Remote no visual novo e o cabo USB como teclado, mouse e pendrive (gravado no clássico, liga sem erros; falta testar o USB e as telas):** a tela inicial B, a escolha do PC em lista e as abas Teclado e Mouse (CLAUDE.md, seção 3). O USB troca de papel sem reiniciar (`core/usb_modo`); Opt + K escolhe o idioma do teclado do computador. O DFU, o MIDI e o vídeo do TinyUSB saíram (`core/usb_enxuto.cpp`; 4 KB de RAM e ~7 KB de flash). **Flash da 0.0.11 em 99,6%, com 12 KB livres**: os 6 papéis de parede somam 389 KB, e o Aurium Remote inteiro, uns 95 KB. |
| 23/12 | **Lançador entra pela esquerda** (`ui/gaveta`), espelho do Status; antes descia da barra. Compilado; falta gravar e ver no aparelho. |
| 23/12 | **Versão Lite** (CLAUDE.md 13.1): saíram do sistema o Gravador, o Editor e o papel `noite`; o que falta baixa para o cartão na instalação ou depois, com o aparelho parado (`pacotes::tick`). Sem cartão, a instalação pula a tela de download. Um disco cheio no meio de um download agora é percebido. O gerenciador de tarefas mostrava 52 KB para o Wi-Fi, um valor fixo antigo; passou a 36. Firmware: 2.993.968 bytes (63,4%), 77 KB a menos. **Falta:** gravar e testar no aparelho; publicar o `noite.raw` no `main`. |
| 23/12 | **Loja com abas, banner e papéis de parede (gravada no clássico; falta testar e aprovar as telas):** Aplicativos, Jogos e Papéis de parede; banners do Fórmula GT e do Pipoca vindos da internet; apps do mais baixado para o menos; 30 papéis de parede novos em 5 temas, mais os 6 de montanha. Catálogo série 6 e Dado 1.0.2 (ícone novo) publicados no AuriumStore. |
| 23/12 | **Gerenciador de tarefas com quatro páginas** (CLAUDE.md, seção 8): Tarefas, Desempenho, Ao ligar e Dispositivos, com o Reconectar em todas as 11 peças e o botão G0 religando o teclado; espaço de cada disco no Meu M5. Compila junto com o resto (3.040.277 bytes, 64,4%). **Falta tudo no aparelho:** ver as telas, tirar e recolocar o cartão, medir se a CPU mostrada faz sentido, os apps ao ligar e o limite do microfone (`SOM_MINIMO`, um palpite). |
| 24/12 | **Teclado e mouse USB no Cardputer** (`core/receptor`, `core/hid_mouse.h`, `ui/ponteiro`; CLAUDE.md, seção 5) e **papéis de parede que dá para apagar**. O mantenedor usou o conjunto sem fio de verdade e pediu duas mudanças: a seta só com um mouse conectado, e a rodinha, que não funcionava porque o mouse estava no modo simples do USB. Testado pela serial: cliques no Lançador, Status, energia, pastas, Configurações, Terminal, Gerenciador, bloqueio, login, pop-ups, aviso de mensagem e Controle remoto; teclado ABNT2 com acentos e a tecla Windows; três formatos de mouse; apagar um papel. **Falta:** a rodinha com o mouse de verdade depois da correção, a Loja com o mouse e instalar um papel pela Loja (sem Wi-Fi no teste), e o mouse movendo o ponteiro de um PC. Controle remoto 1.0.3, com o mouse, pronto no AuriumStore e ainda não publicado na Loja. |
| 24/12 | **Revisão de erros do firmware inteiro** (leitura de todo o código, correções e teste no clássico pela serial). **Corrigido:** o Wi-Fi que caía ou não achava a rede não tentava de novo (agora, de 30 s a 5 min); gravações incompletas eram aceitas nas configurações, nas contas, nas cópias entre discos e no estado dos apps; um app em Lua com pouca RAM ao abrir ou voltar derrubava o sistema; a chave de um computador seguro podia se perder com a lista cheia; nomes compridos ao copiar; o `locate` do Terminal podia estourar a pilha; um comando da serial durante um pop-up travava o aparelho; a barra cortava o painel Imagem / Cor sólida; textos sobrepostos no Armazenamento; o foco errado depois de uma hora inválida. **Testado:** instalação sem Wi-Fi, login, bloqueio por cima de várias telas, senha errada, Terminal, pastas, as 15 telas das Configurações, Bluetooth liga e desliga, Controle remoto (abrir, minimizar, voltar) e os travamentos de propósito. Menor folga de pilha vista ao bloquear: 2,7 KB. **Só corrigido pela leitura, sem reproduzir:** a volta do Wi-Fi, o disco cheio, a falta de RAM ao retomar um app e a chave do Remote. **Falta:** tudo o que usa Wi-Fi (instalação com download, Loja, Remote), um mouse e um celular de verdade. |
| 24/12 | **Guia Registros no Aurium Remote do PC:** com o modo desenvolvedor ligado, o PC lê o registro de uso e de travamentos pelo cabo ou pela mesma rede (`core/central`, `registro::listarPartes` e `ler`; no PC, `pc/registros.py`). Testado no PC com um Cardputer simulado (16 verificações, com pacote perdido). **Falta testar com o aparelho de verdade.** |
| 24/12 | **Guia Erros no Gerenciador de tarefas** (`core/erros`; CLAUDE.md, seção 8), só no modo desenvolvedor: telas azuis, travamentos, erros de apps, lentidão e pouca memória, lidos do registro. O registro passou a guardar os erros dos apps e a RAM livre na hora da falha. **Tela azul no Fórmula GT com o celular conectado:** a ligação do Remote (~45 KB) continuava aberta depois do Sim; agora é solta, e o app não abre se ainda faltar RAM. Falta testar os dois no aparelho. |
| 24/12 | **Atalhos:** o Gerenciador de tarefas abria com dois; ficou só o Opt + Del (saíram o Opt + `,` e o Windows + ← do teclado USB). **Opt + Q** fecha o app que está na tela, pelo mesmo caminho do X da barra com o mouse. Gravado e testado no clássico pelo mantenedor. A ajuda do Dado (1.0.3) e do Encaixe (1.0.1), que citava o Opt + H, foi corrigida e publicada na Loja (catálogo série 8). O Controle remoto 1.0.3, que funciona com o mouse USB, também foi publicado (série 9). |
| 24/12 | **O mouse do PC na tela do Cardputer** (Aurium Remote; `ponteiro::apontar`, mensagem `'U'`): por cima da tela, o mouse do computador clica, abre as opções e rola as listas do aparelho. Gravado, testado no Cardputer e aprovado pelo mantenedor. |
| 24/12 | **Configurações:** Armazenamento ganhou a opção Apps; "Tela e bloqueio" saiu do menu, e Apagar a tela e Bloquear após foram para Personalizar. Aprovado no aparelho. |
| 25/12 | **0.0.14 e Rádio Mundo 1.0.0, publicado na Loja (série 10):** 5.613 rádios de 160 países, por país, estado e cidade. O sistema ganhou o som em segundo plano (`core/radio`, API `radio`). Testado no clássico pela serial: rádios do Brasil, Alemanha e Japão, 2 min 30 s sem falhas, tela bloqueada, minimizar e voltar, Loja por cima, sem Wi-Fi e instalação pela Loja. **RAM:** a tela azul vinha dos pacotes do Wi-Fi, de 1,7 KB cada um; copiados no tamanho certo, sobram ~26 KB em vez de 10. As páginas de memória do Lua passaram a 512 bytes. A busca de redes com o Wi-Fi conectado voltava vazia (faltava tempo): corrigida. Falta: ouvir no aparelho, Bluetooth ligado junto, tema escuro no aparelho e o Cardputer-Adv. Visto uma vez: num boot, o Wi-Fi não conectou em ~50 s; os três seguintes conectaram. |

## O que já funciona no aparelho

**Bluetooth, notificações, tela azul e memória no boot (23/12, testado no clássico)**
- Pareamento por código e mensagens com um Android pelo Gadgetbridge; reconecta sozinho depois de reiniciar. Os textos das mensagens foram testados pela serial (acentos, texto comprido, chamada, dados inválidos).
- Bluetooth ligado: 49 KB. Com ele e o Remote, sobram ~75 KB na área de trabalho; a Loja baixa e instala com o celular conectado. Os jogos pausam o Bluetooth.
- Tela azul nova pelos quatro caminhos: app sem memória, `travar memoria`, `travar sistema` e `travar laco`.
- **Flash: 97% da parte do sistema** (~96 KB livres). A próxima função grande precisa liberar espaço antes.
- Depois de um jogo em Lua, o maior bloco livre fica em ~44 KB até reiniciar, com ou sem Bluetooth; não piora nas vezes seguintes.
- Falta testar: recusa de quem escreve sem parear, com outro aparelho.

Testado no Cardputer clássico (COM5), salvo onde está escrito o contrário.

**Sistema e núcleo**
- Boot em ~3,5 s com a tela nova (logo do SVG, 4 pontos), mínimo de 3 s. Durante o boot, o Wi-Fi já conecta na rede salva e uma tarefa procura atualização uma vez.
- Teclado com Fn fixado, Opt + tecla reservado ao sistema, Opt sozinho ao soltar, Enter longo (0,6 s).
- SD com a estrutura de pastas da seção 7.1; wallpapers padrão regravados quando mudam no firmware.
- Watchdog de 5 s e registro de uso e de travamentos no C: (`core/registro`; o antigo `/logs/sistema.log` saiu).
- Shell pela serial USB. Fora do modo desenvolvedor só aceita `help`, `ver`, `free`, `uptime`, `df` e `reboot`.
- Comandos de teste sem apagar nada: `previa idioma|wifi|nome|senha|fuso|aparelho|atualizacao`, `popup <categoria>`, `barra notif|update on|off`, `data`, `fabrica sim`.

**Contas e bloqueio**
- Até 30 contas na NVS, senha opcional em PBKDF2-SHA256 com sal, **20.000 repetições** desde 2026-12-20 (medido: 946 ms para conferir; antes 4.096 em 372 ms). O PBKDF2 foi reescrito com os estados do HMAC calculados uma vez (`pbkdf2Rapido` em `core/contas.cpp`, 2 vezes mais rápido que o do mbedtls e com o mesmo resultado). Hashes antigos são refeitos no próximo login certo (testado: 194 ms no login antigo, 946 ms depois).
- Escolha de conta, tela de senha, bloqueio pós-login (hora 40 px, data, `--°C`, ▲), apagar a tela e bloquear por inatividade.
- Menu de energia: Trocar de conta, **Dormir** (G0 acorda, a hora continua) e Desligar.

**Setup (primeira inicialização), todo no layout novo e aprovado**
- Idioma → boas-vindas com fade → Wi-Fi (lista, senha, Pular, "i" com ajuda, Tab) → nome → senha (duas vezes) → fuso (sugerido pelo IP via ip-api; sem Wi-Fi, só a hora atual) → nome do dispositivo (modelo vindo da HAL) → atualização (baixa o pacote francês por HTTPS, confere o SHA-256) → área de trabalho.

**Interface**
- Seletor único (▶ 5×6, `#008EB5`), caixas de texto com borda na cor padrão, senhas mostrando o último caractere por 2 s.
- Pop-up do sistema com 6 categorias, fundo escurecido de verdade (a tela devolve os pixels pela SPI), ícones dos SVGs, texto longo com ▼/▲ e atalhos sublinhados.
- Barra superior nova: cor `#008EB5`, Launcher, apps abertos, caixa de status (notificação, download, Wi-Fi), bateria colorida com a porcentagem dentro, hora.
- Área de trabalho em grade 4×2 (ícones de 36 px) com o "+" à parte, gradiente embaixo, Tab entre ícones e barra. Grade de todos os apps 3×3 com o ⏻.
- Configurações: Wi-Fi, Personalizar, Data e hora, Idioma, Acessibilidade, Som, Tela e bloqueio, Armazenamento, Sistema (com Recuperação: só o sistema, ou apagar tudo) e Usuários. Tudo é gravado na hora.
- Português, inglês e espanhol embutidos; pacotes de idioma do SD (`/system/lang/<código>.json`) aparecem no fim da lista (teste: francês).

**Apps em Lua**
- Lua 5.4.7 em sandbox (sem `io`, `os`, `require`, `load`, `debug`), 120 KB por app, até 5 s sem devolver o controle.
- Suspensão em JSON (`on_suspend` / `on_resume`), tela azul ao estourar a memória, logs em `/logs/apps.log`.
- Visão de tarefas (Opt + Espaço), Alt + Tab, ajuda do app (Opt + I, lida do SD aos poucos).
- `firmware/tools/aurium_push.py` manda um app pela serial (com o modo desenvolvedor). Exemplos: `exemplos/dado` e `exemplos/teste_memoria`. API em [`api-apps.md`](api-apps.md).

**Terminal (Opt + T), aprovado no aparelho em 2026-12-21**
- Fundo preto `#000000`, fonte Ubuntu Mono 12 (normal e negrito, 39 colunas), prompt `<conta>@<aparelho>:<pasta>$` com a conta e o nome do aparelho de verdade, cores do terminal do Ubuntu (pasta em `#0FCBFF`).
- Caminhos: `~` = Documentos da conta, `/c` e `/d` (ou `C:\`, `D:/`) para os dois discos; segue as mesmas regras de visibilidade e escrita da janela de pastas.
- Comandos: `ls` (`-l`), `cd`, `pwd`, `cat`, `mkdir` (`-p`), `touch`, `rm` (`-r`), `rmdir`, `cp`, `mv`, `echo` com `>`/`>>`, `locate`/`find` (`-i`, nos dois discos), `clear`, `history`, `ps`, `kill`, `apps`, `whoami`, `hostname`, `uname`, `exit`, mais os do shell da serial. Aliases `dir`, `cls`, `type`, `copy`, `move`, `del`, `Get-Process`, `Stop-Process`.
- Tab completa comandos e caminhos; Fn + ▲/▼ andam pelo histórico e, depois do mais antigo, sobem para o _ e o X da barra (Fn + → com a linha vazia vai direto); Ctrl + C/L/A/E/U; Opt + H minimiza (guarda a pasta e o histórico), Opt + Q fecha.
- Ainda "em breve": `sudo`, `wifi`, `bt`, `ping`, `install`, `uninstall`, `lua`.

**Aurium Remote (acesso pela internet, estilo AnyDesk)**
- ID de 9 dígitos por instalação, servidor em Cloudflare Workers (`aurium-remote.roothubsoftwares.workers.dev`), ligação `wss://` só com as raízes gravadas no firmware.
- PC acessando o Cardputer: tela em faixas que mudaram, teclas do PC entram na matriz do teclado; todo pedido passa por um pop-up de Decisão no aparelho.
- Cardputer acessando o PC: tela do PC em JPEG 240×135, mouse e teclado pelo teclado do M5, zoom de 1x a 8x.
- O programa do PC e o servidor ficam no repositório separado **AuriumRemote** (público desde 22/12); no Aurium fica só o lado do aparelho.

- **Ajustes da Loja (21/12):** fundo do tema, nome do app na cor do texto, "Onde você quer instalar?" (C: ou D:) na Loja e no Instalador, Desinstalar embaixo do Abrir, e a tela do app em Configurações → Apps com as ações uma por linha. Visto por fotos da tela; Instalar e Desinstalar pelos botões ainda não foram testados com a conta aberta.
- **API para jogos (0.0.7, 21/12):** `ui.quadro` (redesenha sem piscar, numa faixa de 30 linhas), `ui.pixels`, `sys.ritmo`, `sys.apertada` e `sys.tom`. O coletor de lixo do Lua ficou mais apertado (ciclo com +30%).
- **Raptor (21/12):** jogo próprio, em `oficiais/raptor` do AuriumStore. Medido no clássico: 28 quadros por segundo, ~19 ms por quadro, 51 KB ao abrir e até 70 KB jogando; sobram pelo menos 73 KB no sistema.
- **Fórmula GT (21/12):** corrida em falsa perspectiva, jogo próprio, em `oficiais/formula_gt` do AuriumStore. Medido no clássico: 27 quadros por segundo, ~25 ms por quadro, até 68 KB. O `aurium_push.py` ficou bem mais rápido (30 KB em 6 s).
- **Encaixe (21/12):** peças que caem num campo em pé de 11 × 16, jogo próprio, em `oficiais/encaixe`. Medido no clássico: 31 quadros por segundo, até 58 KB.
- **Faxina (21/12):** robô aspirador num labirinto com gatos, casa sorteada a cada fase, jogo próprio, em `oficiais/faxina`. 25 quadros por segundo, até 81 KB. 300 casas conferidas no PC: nenhum beco nem poeira fora de alcance.
- **Pipoca (21/12):** cozinheiro com panelas que estouram em cruz, jogo próprio, em `oficiais/pipoca`. 27 quadros por segundo, até 64 KB. No PC, um piloto automático cai entre as fases 4 e 10.
- Os cinco jogos estão no git local do AuriumStore, ainda **fora do catálogo publicado** da Loja.

## Medições que guiam as decisões

| O quê | Resultado |
|---|---|
| RAM depois do boot (sem rádios) | 325 KB livres, maior bloco 288 KB |
| RAM depois do login | 316 KB livres |
| Wi-Fi conectado, sem BT | 264 KB livres, maior bloco ~248 KB |
| **Wi-Fi + BLE aberto em modo econômico (5 min)** | **menor: 206 KB livres, maior bloco 196 KB** (critério ≥ 150 / ≥ 50: passa) |
| Custo do Bluetooth | ~50–55 KB; o 1º liga/desliga tira ~53 KB do maior bloco para sempre |
| Download por HTTPS (TLS) | ~45 KB; 165 KB livres durante o download |
| Depois da procura de atualização | maior bloco caiu de ~192 KB para ~144 KB (fragmentação do TLS) |
| Depois de rodar apps Lua | maior bloco caiu de 212 KB para 164 KB |
| Flash usada pelo firmware | ~54% (o HTTPClient foi trocado por um GET simples: ele custava ~5% da flash) |
| Fade das telas | 807 ms medidos para 0,8 s |
| Conferir senha (PBKDF2) | 946 ms com 20.000 repetições (antes: 4.096 em 372 ms) |
| Conferir assinatura Ed25519 + SHA-256 de um arquivo pequeno | 27–38 ms |
| C: (LittleFS, 1,5 MB) | 60 KB usados com 1 conta; 84 KB com os Documentos do C: |
| Boot sem o cartão | 225 KB livres no "pronto" (198 KB com o cartão); pronto em 3,65 s nos dois |
| Firmware com a assinatura e a atualização | 2,48 MB (74% da parte de 3,2 MB) |
| Instalar um sistema de 2,4 MB do cartão (conferir + gravar) | 9,6–13,5 s |
| Conferir a imagem inteira da outra parte da flash | 206 ms |
| Mandar 2,4 MB pela serial (`aurium_enviar.py`, blocos de 192 B) | 84–99 s (~25 KB/s) |
| **MicroPython no firmware** | +192 KB de flash (2,87 MB, 86%; sobram 461 KB) |
| App em Python simples aberto, com Wi-Fi | 37 KB (24 do programa + 13 da pilha); 183 → 146 KB livres. Volta tudo ao fechar (8 aberturas seguidas iguais) |
| App em Python pedindo RAM sem parar | para em 120 KB com a tela azul; menor marca de heap 46 KB |
| Fechar um app em Python | 0–1 ms; preso numa conta do motor, 407 ms (a tarefa é morta) |
| Python: 200 mil voltas de conta | 2,15 s dentro do Aurium (1,58 s sozinho na prova de conceito) |

## Ferramentas e ambiente

- PlatformIO chamado por `python -m platformio` (não está no PATH). Porta COM5. `upload_flags = --after=watchdog_reset` (o reset padrão deixava o chip no bootloader).
- `firmware/tools/gerar_recursos.py` converte fontes, wallpapers, ícones PNG/SVG (inclusive com alfa e máscaras) em recursos dentro do firmware.
- `firmware/tools/serial_log.py` para ler a serial; `aurium_push.py` para mandar apps.
- Repositórios: `roothubsoftwares/Aurium` (público desde 22/12; antes privado, aberto só para o teste do passo 7 em 19/12) e `roothubsoftwares/AuriumRemote` (público desde 22/12). Push por HTTPS com o login do `gh`.
- **Loja** (21/12): `roothubsoftwares/AuriumStore`, **público**, em `D:\AuriumStore`. `ferramentas/loja.py` confere os apps, gera o `.aup` e o catálogo e assina (só com a chave de teste). Primeiro app: o `dado` (12 KB). 13 testes, com pacotes adulterados; um clone limpo gera o mesmo pacote, byte a byte. O `dado` de `exemplos/` é uma cópia: a versão da loja é a que vale.

## Lições aprendidas (bugs que já custaram tempo)

- **A USB do aparelho (HWCDC) perde bytes** quando o PC manda mais que o buffer de recepção (256 bytes) de uma vez: o envio binário usa blocos de 192 bytes com confirmação (21/12). O envio antigo, em linhas de base64, ficava cada vez mais lento e travava.
- **Gravar o firmware pelo cabo e logo depois resetar de novo** (esptool chip_id) pega o cartão no meio de uma leitura e ele não monta: o upload já reinicia sozinho (21/12).
- **Reinício no meio de uma leitura do SD** deixa o cartão preso (f_mount 3) até desligar pela chave: o boot manda pulsos de relógio com o CS alto e tenta de novo, mais devagar (20/12; a 2ª tentativa já montou).
- **`SD.mkdir` só cria o último nível:** usar `arquivos::criarPastas` para os estados em `tmp/` (o Minimizar falhava calado).
- `Serial.setTxTimeoutMs(0)` trava o driver USB quando o PC fecha a porta e o watchdog reinicia o chip: usar 10 ms.
- O celular derruba a conexão se o modo econômico do BLE for pedido logo na conexão: pedir depois de 15 s conectado e 3 s sem tráfego.
- NimBLE-Arduino 1.4 não apaga os callbacks no `deinit`: usar objetos estáticos.
- Ícones com cor errada vinham da ordem dos bytes do RGB565.
- Os wallpapers do SD não eram atualizados porque o boot comparava só o tamanho: agora compara o conteúdo.
- Um `git stash` com um arquivo `.cdr` aberto apagou imagens não rastreadas de `img/` (recuperadas do stash, que continua lá como `stash@{0}`).
- O Gadgetbridge só repassa notificações depois de liberar o "Acesso a notificações" no Android; a versão da Play Store não instala em Android recente (usar a F-Droid).
- **Ed25519 na tarefa principal estoura a pilha** (2026-12-21): o aparelho reiniciava ao conferir um `.aup`. Conferências pesadas vão para uma tarefa própria (`emTarefa`, `core/aup.cpp`); a tarefa principal passou a ter 10 KB.
- **Instalador de Pacotes** testado no aparelho com 18 pacotes (bons, adulterados, cortados, de outra chave): 14 a 57 ms para conferir, 0,4 s para instalar no cartão e 1,6 s no C:.
- **App Loja** (21/12), testado no aparelho com o catálogo publicado (Dado 1.0.1): abre em ~1 s com a rede ligada (TLS 0,6 s), baixa o pacote do GitHub Releases em ~2,5 s. Catálogo ou imagem adulterados no cartão são recusados e baixados de novo; sem Wi-Fi, mostra o catálogo guardado. Pilha da tarefa principal: 3,3 KB livres no pior momento; menor marca de heap ~102 KB. **Falta testar:** Instalar/Atualizar pelo botão, com a conta de um administrador aberta, e minimizar a Loja.
- **Defeito da biblioteca TLS achado e contornado** (21/12, `core/cliente_tls.h`): o segundo `stop()` do `WiFiClientSecure` fechava o descritor 0, o primeiro arquivo aberto do sistema ("Bad file number" no meio de uma gravação). Vale para todas as conexões do firmware.

## O que ainda não existe

**Núcleo**
- Bluetooth no firmware principal (só existe nas provas de `poc/`), notificações e a lista do Opt + N, áudio e o serviço de música.
- Chave de assinatura definitiva, índice assinado, Aurium Update de verdade (hoje só procura e mostra o ícone).
- "Deseja salvar?" ao fechar um app, segurar Enter (menu de opções), serviços em segundo plano na Visão de tarefas.
- Bloco fixo de RAM para o TLS e para o Bluetooth.

**Apps nativos (seção 11)**
- Arquivos e Meu M5 completos (a janela de pastas com Minimizar já existe; faltam as operações com arquivos), Lixeira. O Editor de texto e o Gravador serão apps da Loja.

**Configurações**
- Opções por app, Buscar agora, foto da conta, Tamanho do texto (a escolha é salva, mas não muda a tela).

**Ferramentas**
- Loja: apps de terceiros, a chave definitiva e o endereço `aurium.roothub.com.br`.
- CLI `aurium` completa (`new`, `run`, `package`, `publish`, `keygen`, `sign`) e o simulador.

## Pendências e riscos abertos

- **Abrir .aup e .py (2026-12-24):** com o modo desenvolvedor desligado, o Instalador agora oferece ligá-lo e continua a instalação, em vez de só avisar. Gravado no clássico às 15:28; falta testar as telas (pastas, clique do mouse, Cancelar e conta sem administrador).

- **Repositório público (22/12):** o download do francês e o ícone de atualização voltam a funcionar; antes, com o repositório privado, só funcionavam com o `aurium.roothub.com.br` (falta o CNAME no DNS).
- **Aurium Remote:** falta criptografia de ponta a ponta (o servidor vê a tela e as teclas) e passar a ligação por `rede::conferirDestino`; trocar o `workers.dev` pelo domínio próprio.
- **Segurança física:** decidido em 20/12 não usar criptografia da flash nem Secure Boot (queimam eFuses); o que protege as senhas é o PBKDF2 lento.
- **Precisa ser visto na tela** (feito em 21/12 sem olhar): Meu M5 com os dois discos, Colar entre C: e D:, Armazenamento com ← / →, Aurium Update com "Instalar do cartão SD" e "Voltar para a…", e a linha Armazenamento do app com "(C:)"/"(D:)" e o Mover.
- **Chaves de verdade** da assinatura (duas, em pendrives, com frase-senha): falta a aprovação do mantenedor; hoje só a de teste está no firmware.
- **Licenças:** preencher titular, ano e foro em `docs/licenca/`; `img/perfil.png` (marca-d'água do Dreamstime) saiu: as fotos das contas agora são os 5 animais de montanha, desenhados pelo projeto (`gerar_avatares.py`); ícones do Icons8 não podem ser redistribuídos sem licença; `device.png` parece arte oficial da M5Stack.
- **App Mensagens** (23/12): programado; falta gravar no aparelho, responder pelo WhatsApp e pelo Instagram de verdade e ver como chegam os nomes dos grupos. **Flash em 99,7%** com ele: sobram ~8 KB na parte de 3,2 MB, e o próximo recurso já não cabe sem liberar espaço.
- **Gadgetbridge:** confirmar play/pause, nome da música e envio de arquivos.
- **Hardware:** medir o consumo no Dormir, como o clássico detecta que está carregando, se o Cardputer-Adv tem relógio com bateria e se o carregador dele pode ser controlado.
- **Memória:** medir o peso real do sistema para fixar o limite de 120–150 KB por app.
- Telas de Desligar e Dormir ainda no visual antigo; lugar do ⏸ na barra nova; cor do × no tema escuro.
- Um reinício sem explicação por volta das 18:15 de 18/12, não reproduzido.
- `stash@{0}` ("espelho fora do commit") pode ser apagado quando não for mais preciso.

## Ideias discutidas e deixadas de lado

- **Duty cycling do Bluetooth** (ligar a cada 15 s): fragmenta a RAM e o celular não reconecta nesse ritmo.
- **Teste de bateria por descarga:** parado, porque bateria não é prioridade (a RAM é); o firmware fica em `poc/bateria_notif/`.
- **Simulador só em Lua ou na web:** divergiria do aparelho; a web fica como extra futuro.
- **Emuladores:** SNES e GBA não cabem (RAM e flash); NES, Game Boy e Game Boy Color caberiam. Deixado para depois, sem registro no roadmap.
- **HTTPClient:** pesado demais na flash.
- **Espelho só na rede local:** substituído pelo Aurium Remote pela internet.
- **Carrossel de 3 ícones** na área de trabalho: substituído pela grade 6×3, e esta pela 4×2 (20/12).

## Perguntas respondidas sem decisão registrada

- Fade, bordas arredondadas e transparência: possíveis, com cálculo de cor e sem framebuffer (detalhes na conversa de 19/12). Não viraram regra no CLAUDE.md.
- **Relatório de erros dos usuários:** pelo Git sozinho não dá com segurança (um token no firmware seria extraído). Opções: QR code com uma issue pré-preenchida, copiar o log do SD, ou um endpoint mínimo (Cloudflare Worker) que guarda o token. Sugestão para a v1: QR code + arquivo, só com consentimento e sem dados pessoais. Falta a decisão do mantenedor.

## Documentação para o GitHub (2026-12-23)

- `README.md` (e `README.en.md`), `docs/INSTALAR.md`, `docs/USAR.md` e `docs/CRIAR-APPS.md`: os guias públicos. Descrevem a 0.0.13: subir junto com o código dela.
- `docs/index.html`: a página de apresentação, pronta para o GitHub Pages (pasta `/docs`).
- `docs/imagens/`: prévias geradas por `gerar_imagens.py`, que usa a skill `aurium-layout` e os scripts `mensagens_telas.py` e `remote_telas.py` de `docs/propostas/`.
- Os READMEs do AuriumStore e do AuriumRemote apontam para estes guias.
- Falta: um Release com o firmware pronto, a instalação pelo navegador e ligar o GitHub Pages. Ao mudar atalho, tela ou passo de instalação, mudar também o guia.

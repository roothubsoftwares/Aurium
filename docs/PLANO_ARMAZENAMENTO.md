# Plano: sistema na flash, drive C: (flash) e drive D: (cartão SD)

> **2026-12-23:** a divisão mudou. As partes A e B saíram: o sistema tem uma cópia só na flash e a reserva fica no cartão (CLAUDE.md, 9.11; `firmware/particoes.csv`). O que segue é o histórico.

> Rascunho de 2026-12-20. Ainda não aprovado para implementar.
> Substitui o plano do lançador (que exigia o cartão para o sistema abrir).
> Entre parênteses, de onde vem cada coisa: **flash** (o chip de 8 MB ao lado do processador ESP32-S3), **NVS** (parte da flash que o upload não apaga), **C:** (sistema de arquivos na flash) ou **D:** (cartão SD).

## Ideia

- **O sistema inteiro fica na flash**: programa, fontes, imagens, ícones, desenhos das contas e traduções. Ele abre e funciona **com ou sem o cartão**.
- **O processador só executa o que está na flash** (o cartão nunca roda código). Por isso o sistema não pode morar no cartão.
- **C:** é um sistema de arquivos na flash (LittleFS), pequeno, que nunca sai do aparelho.
- **D:** é o cartão SD, opcional, como um segundo disco do Windows. Sem ele, some só o que estava nele.
- Ao salvar um arquivo ou instalar um app, a pessoa escolhe C: ou D:.

## A flash (8 MB): a tabela de hoje já serve

A tabela de partições que o firmware usa hoje (`default_8MB.csv` do Arduino) já tem esse desenho. **Não é preciso mudar a tabela**, e a NVS não corre risco:

| Parte | Endereço | Tamanho | O que guarda |
|---|---|---|---|
| NVS | 0x9000 | 20 KB | contas, hashes das senhas, Wi-Fi, Remote (NVS) |
| otadata | 0xE000 | 8 KB | qual das partes A ou B está em uso |
| Sistema A | 0x10000 | 3,2 MB | o Aurium em uso, ou a versão anterior (flash) |
| Sistema B | 0x340000 | 3,2 MB | a outra das duas (flash) |
| **C:** | 0x670000 | **1,5 MB** | hoje chamada `spiffs`, sem uso; vira o C: (LittleFS) |
| coredump | 0x7F0000 | 64 KB | registro de travamentos |

- O sistema tem hoje 2,3 MB (~640 KB de recursos: wallpapers 393 KB, fontes 164 KB, ícones ~49 KB, desenhos 31 KB). Sobram ~0,9 MB em cada parte.
- **Se o C: precisar crescer:** dá para diminuir A e B para 3,0 MB cada e o C: passa a ~1,9 MB. Isso muda a tabela, mas não o endereço da NVS. [ABERTO: decidir se vale.]

## O que fica em cada lugar

### Flash (sistema)
- O programa, as fontes, os 6 wallpapers e as miniaturas, os ícones, os 10 desenhos das contas, os 3 idiomas, a tabela de fusos (flash).
- A **chave pública** da assinatura e as **raízes dos certificados HTTPS** (flash): nunca soltas num drive, onde poderiam ser trocadas.

### NVS
- Contas: nome, tipo, desenho da foto e **hash com salt da senha** (NVS) (decidido: o hash fica na NVS).
- Redes Wi-Fi salvas, com senha; ID, segredo e PCs recentes do Aurium Remote (NVS).

### C: (flash, 1,5 MB)
- `/config/settings.json`: configurações do aparelho (idioma, fuso, nome, brilho, modo desenvolvedor...) (C:).
- `/usuarios/<conta>/config/`: preferências das contas e a imagem de fundo própria (C:).
- `/usuarios/<conta>/tmp/` e `/sessao/`: os apps minimizados e a lista dos abertos (C:).
- `/usuarios/<conta>/documentos/` e `/lixeira/` **do C:**: textos e arquivos pequenos (C:).
- Apps instalados no C:, e os dados deles (C:).
- Os pacotes de idioma baixados (poucos KB) (C:).
- A tela guardada durante o bloqueio vai para a RAM quando couber; senão para o C: (C:).

### D: (cartão SD, opcional)
- `/usuarios/<conta>/documentos/` e `/lixeira/` **do D:**: documentos, gravações, imagens (D:).
- **Apps instalados no D:**, e os dados deles (D:).
- `/cache/`: downloads em andamento (D:, ou C: se não houver cartão e o download couber).
- `/system/reserva/aurium.bin`: cópia assinada do sistema, para reinstalar pelo cartão (D:).
- `/logs/` e `/instalar/` (D:).

## Apps no C: ou no D:

- Os apps em Lua são arquivos (`main.lua`, ícone, imagens), carregados na RAM ao abrir; podem ficar em qualquer um dos dois.
- Na instalação, a pessoa escolhe C: ou D:. Padrão: D: quando houver cartão (o C: é pequeno).
- Os dados do app ficam no mesmo drive dele.
- **Sem o cartão**, os apps do D: aparecem apagados, com o aviso "Insira o cartão", e não abrem. Os do C: funcionam normalmente.
- **Segurança:** o D: pode ser alterado num PC. Na instalação o sistema grava o hash de cada arquivo, e confere o `manifest.json` e o `main.lua` a cada abertura e cada imagem ao carregar (CLAUDE.md, 7.1). App alterado é bloqueado.
- Depois: **Mover para C: / D:** em Configurações → Aplicativos.

## Atualização e volta para a versão anterior (sem lançador)

O lançador separado deixa de ser necessário: o ESP32-S3 já sabe trocar entre as partes A e B.

1. O sistema recebe a versão nova (baixada pelo Aurium Update, ou copiada do D:) e **confere a assinatura**.
2. Grava na parte livre (A ou B), com barra de progresso. A parte em uso não é tocada; se a gravação for interrompida, nada muda.
3. Reinicia na versão nova. Ela só é dada como boa depois de chegar ao login.
4. **Se a versão nova travar antes disso**, o boot volta sozinho para a anterior, na outra parte (recurso de rollback do ESP-IDF).
5. Em Configurações → Aurium Update: **Voltar para a versão anterior** (troca de parte, sem baixar nada).
6. **Reinstalar pelo cartão:** com o sistema muito danificado, `/system/reserva/aurium.bin` do D: grava por cima, depois de conferir a assinatura. Sem cartão e sem as duas partes, só pelo cabo (esptool ou a página do ESP Web Tools).

## Etapas

### Etapa 1: assinatura dos pacotes

**Andamento (2026-12-20):** feito com uma **chave de teste** (`firmware/tools/chaves_teste/`, fora do git); faltam as chaves de verdade.
- `firmware/tools/aurium_sign.py`: `keygen` (chave protegida por frase-senha; `--teste` sem frase), `publica`, `sign` e `verify`.
- Formato `<arquivo>.sig`: uma linha com o manifesto em JSON (formato, tipo, nome, versão, tamanho, SHA-256) e outra com a assinatura Ed25519 dele em hexadecimal. O aparelho confere a assinatura antes de ler o manifesto e depois o SHA-256 do arquivo, em blocos de 4 KB.
- Firmware: `core/assinatura.h/.cpp` (libsodium do próprio núcleo do Arduino) e as chaves em `core/chaves_publicas.h`.
- Testado no aparelho: arquivo certo aceito (38 ms); alterado depois de assinado recusado (hash diferente, 38 ms); assinado com outra chave recusado (assinatura inválida, 27 ms).
- Conferência de um sistema inteiro (2,4 MB): medida na etapa 4, junto da gravação (9,6–13,5 s).
- A libsodium só entra no programa quando é usada: com a conferência ligada, o firmware cresce ~114 KB.

### Etapa 2: o drive C:

1. Formatar a parte `spiffs` como **LittleFS** no primeiro boot (se ainda não estiver) (C:).
2. Uma camada de arquivos com os dois drives: caminhos `C:/...` e `D:/...` por baixo, e o resto do sistema sem saber de onde vem (flash).
3. Mover para o C:, na primeira vez, o que hoje está no cartão e é do sistema: `settings.json`, as preferências das contas, `tmp/`, `sessao/` (D: → C:).
4. Sem cartão: o sistema abre normalmente, com tudo o que está no C:.
5. Medir: quanto do C: sobra com 1 conta e com 10, e a velocidade de leitura e gravação.

**Andamento (2026-12-21): feito e testado pela serial.**
- `core/drives.h/.cpp`: o C: é a parte `spiffs` (1,5 MB) formatada como LittleFS no primeiro boot. A rota é pelo caminho: `/config`, `/system/lang` e `/usuarios/<conta>/{config,tmp,sessao}` vão para o C:; o resto vai para o cartão. `drives::existe()` confere sem o aviso que o LittleFS imprime quando o arquivo não existe.
- No primeiro boot com o C:, o que já estava no cartão é **copiado** (o cartão não é apagado) e fica a marca `/config/.migrado`. Medido: 4 arquivos em 558 ms.
- Os wallpapers do sistema são lidos direto da flash; as cópias deles no cartão não são mais usadas.
- A Recuperação e o `fabrica` formatam o C: também.
- **Testado sem o cartão** (firmware de teste com `-DAURIUM_TESTE_SEM_SD`): o boot sobe em português, com o fuso e o nome do aparelho; a RAM livre sobe de 198 para 225 KB (sem o cartão montado).
- **Medido:** 60 KB usados no C: com 1 conta (84 KB depois dos Documentos do C:). Com 30 contas (2026-12-23): 104 KB, porque só a conta em uso tem as pastas.

### Etapa 3: os dois drives para a pessoa

1. Arquivos e Meu M5 mostram **C: (Memória interna)** e **D: (Cartão SD)**, com o espaço de cada um.
2. Salvar, Copiar, Mover e a Lixeira funcionando entre C: e D:.
3. Cartão tirado com o aparelho ligado: o D: some da janela e os apps do D: ficam apagados, sem travar.
4. Armazenamento (9.10): o gráfico de cada drive.

**Andamento (2026-12-21): feito; a tela precisa ser vista no aparelho.**
- Meu M5 mostra **Memória interna** (C:) e **Cartão SD** (D:); o caminho começa com "C:/" ou "D:/". Dentro da janela, os caminhos do C: levam "/.c" na frente (no cartão, um nome com "." nunca aparece).
- No C:, o usuário comum só vê `Usuário/<conta>/Documentos`, como no cartão. Cada conta ganhou os Documentos no C: (criados no boot).
- Colar, Mover e Restaurar entre os dois discos copiam e apagam a origem. A Lixeira continua no cartão; **sem o cartão, Excluir apaga de vez** (com o pop-up de Decisão). Sem o cartão, o Arquivos abre nos Documentos do C:.
- Detalhes de um disco mostra o usado e o total de cada um. Armazenamento (9.10) tem o gráfico dos dois: ← / → trocam entre C: e D:. Sobre o dispositivo mostra a memória interna.
- A imagem de fundo própria pode vir de qualquer um dos discos.
- [Falta: o cartão tirado com a janela aberta: hoje a lista só muda ao abrir de novo.]

### Etapa 4: atualização pelas partes A e B

1. Gravar um sistema assinado na parte livre e trocar de parte (flash, NVS).
2. Confirmar a versão nova só depois do login; volta automática se travar antes (flash).
3. Aurium Update: baixar, conferir, gravar; Voltar para a versão anterior (flash).
4. Reserva no cartão: `/system/reserva/aurium.bin`, e a reinstalação a partir dela (D: → flash).
5. Medir o tempo de conferir e gravar um sistema de 2,4 MB.

**Andamento (2026-12-21):** `core/ota.h/.cpp`.
- **Instalar:** o pacote vai para `/instalar/aurium.bin` com o `aurium.bin.sig` (tipo `sistema`). Aurium Update → **Instalar do cartão SD** (só administrador) ou `sistema instalar <arquivo>` na serial (modo desenvolvedor). O manifesto assinado é conferido antes; o SHA-256 é calculado **na mesma passada que grava a flash**, e a parte nova só vira a de boot se ele bater (trocar o arquivo no meio não adianta).
- **Volta automática:** a versão nova fica "em teste"; cada boot conta uma tentativa e entrar numa conta confirma. **Três boots sem confirmar** voltam para a outra parte. O bootloader da Arduino não traz a volta automática do ESP-IDF, então é o próprio Aurium que faz: um defeito que trave antes do `setup()` não é pego (aí, só pelo cabo).
- **Voltar para a versão anterior:** Aurium Update → "Voltar para a 0.0.x", ou `sistema anterior` na serial. O histórico mostra as duas versões e a parte (app0/app1).
- Uma gravação pelo cabo (PlatformIO) volta para a app0 e cancela uma versão em teste da outra parte.
- `tools/aurium_enviar.py`: manda um arquivo grande para o cartão pela serial (modo binário `arq-bin`: blocos de 192 bytes com a posição e o CRC-32, cada um confirmado; a USB do aparelho perde o que passa do buffer de recepção de 256 bytes). 2,4 MB em 84–99 s.
- **Testado no aparelho (2026-12-21, chave de teste):**
  - instalar 2,4 MB do cartão na app1: **9,6–13,5 s** (conferir e gravar na mesma passada);
  - 3 boots sem entrar numa conta: o 4.º voltou sozinho para a app0;
  - "sistema anterior" troca de parte nos dois sentidos;
  - imagem com um byte trocado depois de assinada: **recusada** ("hash diferente"), o aparelho fica onde estava; a gravação interrompida estraga a cópia que estava na outra parte, e o sistema passa a dizer "vazia" (a imagem da outra parte é conferida inteira uma vez por boot: 206 ms).
- **Instalar uma versão nova substitui a anterior** que estava na outra parte: só há duas.
- Ficou no cartão `/instalar/aurium.bin` (+ `.sig`, chave de teste) para testar pela tela: Aurium Update → Instalar do cartão SD.
- [Deixado de lado: a reserva `/system/reserva/aurium.bin` no cartão. A outra parte da flash já guarda a versão anterior; a reserva só ajudaria se as duas estragassem.]

### Etapa 5: apps no C: ou no D:

1. Escolha do drive na instalação; apps do D: apagados sem o cartão.
2. Hash de cada arquivo do app conferido como diz a seção 7.1.
3. Mover para C: / D: em Configurações → Aplicativos.

**Andamento (2026-12-21):**
- Os apps em Lua são procurados em `/apps` dos dois discos (`apps::App::noC`); um id nos dois vale o do C:. Sem o cartão, os do D: não aparecem.
- `apps::abrir(id, rel)` abre `main.lua`, `lang/`, `ajuda/` e o manifesto no disco do app. Os dados do app (`/usuarios/<conta>/data/<app>`) continuam no cartão.
- Configurações → Aplicativos → o app: a linha Armazenamento mostra "(C:)" ou "(D:)"; Enter nela (administrador, com os dois discos) **move o app** para o outro disco, com o pop-up de Decisão. Desinstalar apaga do disco certo.
- [Falta: a escolha do disco na instalação (o Instalador de pacotes ainda não existe) e o hash de cada arquivo do app (7.1, ainda não existe para nenhum disco).]

### Etapa 6: documentação

- CLAUDE.md: seção sobre os drives e a tabela de partições; atualizar 7.1 (estrutura de pastas), 9.10 (Armazenamento), 9.11 (Aurium Update) e 11 (Arquivos).
- `docs/ANDAMENTO.md`: as medições.

## Pontos para decidir

- **A chave privada** [ABERTO]. Proposta:
  - duas chaves no firmware, uma principal e uma reserva, para trocar se uma vazar ou se perder;
  - cada chave privada num arquivo criptografado com frase-senha, com duas cópias em pendrives guardados em lugares diferentes;
  - só o mantenedor assina, no PC, pelo `aurium sign`, nunca no GitHub Actions;
  - YubiKey, se vier, só depois.
- **Criptografia da flash e Secure Boot: não usar** (decidido em 2026-12-20). Nenhum eFuse é queimado.
  - **Limite aceito:** quem tiver o aparelho em mãos pode ler a flash (inclusive o C: e a NVS) e gravar outro firmware pelo cabo.
  - A assinatura protege contra um sistema ou app **alterado no cartão**, não contra o cabo.
  - Um aparelho sem eFuses continua aceitando outros firmwares (Bruce, M5Launcher), como hoje.
  - O que protege as senhas é o hash lento: PBKDF2 com 20.000 repetições (feito em 2026-12-20).
- **O hash das senhas continua na NVS** (decidido em 2026-12-20).
- **Tamanho do C:** 1,5 MB (sem mudar a tabela) ou ~1,9 MB (A e B com 3,0 MB). [ABERTO]

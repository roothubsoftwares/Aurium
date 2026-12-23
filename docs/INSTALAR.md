# Instalar o Aurium OS

[Início](../README.md) · **Instalar** · [Usar](USAR.md) · [Criar apps](CRIAR-APPS.md)

> **Atenção: este guia vale para a próxima versão, a 0.0.13, que ainda não foi publicada.** O código desta página ainda é o da 0.0.7: o comando `run -e recuperacao` do passo 3 dá erro, e as telas são diferentes. Espere a 0.0.13 para instalar.

> **Hoje a instalação é compilando o código**, com os passos abaixo. A versão pronta, que se instala pelo navegador, [ainda vai sair](#como-será-a-instalação-pronta).

## Antes de começar

- **Um M5Stack Cardputer clássico** (o v1.1, com StampS3). O Cardputer-Adv ainda não foi testado.
- **Um cabo USB-C de dados.** Muitos cabos de carregador só carregam, e o computador não vê o aparelho.
- **Um computador com Windows.** O [Python 3](https://www.python.org/downloads/) e o [Git](https://git-scm.com/downloads) precisam estar instalados. Ao instalar o Python, marque **Add python.exe to PATH**.
- **Um cartão microSD em FAT32** (opcional). Sem ele o sistema funciona, mas há menos espaço, menos papéis de parede e não dá para atualizar o sistema pelo aparelho.

**Instalar substitui o programa que está no Cardputer.** Dá para [voltar ao original](#voltar-ao-programa-original) depois. Os arquivos do cartão SD não são apagados; o Aurium cria as pastas dele ao lado.

## Passo a passo

### 1. Baixe o código

Abra o PowerShell e rode:

```powershell
pip install platformio
git clone https://github.com/roothubsoftwares/Aurium.git
cd Aurium\firmware
```

Sem o Git: na página do projeto, clique em **Code → Download ZIP**, extraia e abra o PowerShell na pasta `firmware`.

### 2. Descubra a porta do aparelho

Ligue o Cardputer na chave lateral, conecte o cabo e rode:

```powershell
python -m platformio device list
```

Procure a linha com `VID:PID=303A:1001`. O nome antes dela, como `COM3`, é a porta. Use a sua no lugar de `COM3` daqui em diante.

### 3. Compile e grave

São dois programas: o de recuperação, que conserta o sistema se algo der errado, e o sistema. Rode nesta ordem:

```powershell
python -m platformio run -e recuperacao
python -m platformio run -e cardputer -t upload --upload-port COM3
```

Na primeira vez o PlatformIO baixa as ferramentas, e isso pode demorar vários minutos. O segundo comando grava os dois. Quando aparecer `SUCCESS`, o aparelho reinicia sozinho.

### 4. Configure no Cardputer

Aparece a logo do Aurium e depois a configuração: idioma, claro ou escuro, cor, Wi-Fi, seu nome, senha (opcional), fuso horário e nome do aparelho. As setas são as teclas `;` `.` `,` `/` e o **Enter** confirma. O Wi-Fi pode ser pulado.

A primeira conta é a de **administrador**, a única que instala apps.

Pronto. O próximo passo é o guia [Usar](USAR.md).

## Se algo der errado

| O que acontece | O que fazer |
|---|---|
| Nenhuma porta aparece | Troque o cabo por um de dados e tente outra entrada USB |
| `Failed to connect` ou a porta some | Entre no **modo de gravação**: tire o cabo, segure o botão **G0**, conecte o cabo e solte o G0. A tela fica apagada, e isso é normal. Rode o comando de novo |
| `Access is denied` na porta | Outro programa está usando a porta: feche o monitor serial, o M5Burner ou o Aurium Remote |
| `python` ou `pip` não é reconhecido | Reinstale o Python com **Add python.exe to PATH** marcado e abra outro PowerShell |
| `AVISO: sem o programa de recuperacao` | Faltou o primeiro comando do passo 3. Rode os dois de novo |
| A tela continua apagada depois de gravar | Desligue e ligue pela chave lateral |
| Abre uma tela azul chamada **Manutenção do Aurium** | O sistema não conseguiu abrir. Escolha **Tentar abrir de novo** ou, com um cartão que já tenha a cópia de reserva, **Restaurar o sistema** |

Se nada resolver, abra uma [issue](https://github.com/roothubsoftwares/Aurium/issues) com o modelo do aparelho e a mensagem que apareceu.

## Atualizar

Na pasta `Aurium\firmware`:

```powershell
git pull
python -m platformio run -e recuperacao
python -m platformio run -e cardputer -t upload --upload-port COM3
```

As contas, as senhas e as redes Wi-Fi ficam. Se a versão nova mudar a divisão da memória, a parte interna é apagada; o que está no cartão SD fica. Antes de atualizar, copie para o cartão o que você guardou em `/int`.

## Voltar ao programa original

Use o [M5Burner](https://docs.m5stack.com/en/uiflow/m5burner/intro), da M5Stack: escolha o Cardputer, baixe o firmware de fábrica e grave. O modo de gravação do botão G0 funciona sempre, então o aparelho não fica preso ao Aurium.

## Como será a instalação pronta

> Ainda **não está disponível**. Esta parte mostra o plano.

1. Abrir a página do Aurium no Chrome ou no Edge, no computador.
2. Conectar o Cardputer pelo cabo USB.
3. Clicar em **Instalar Aurium** e escolher a porta. O navegador baixa e grava tudo.

Quem preferir baixar o arquivo vai encontrá-lo na página de [Releases](https://github.com/roothubsoftwares/Aurium/releases), para gravar com o esptool. O Aurium também deve entrar no catálogo do M5Burner. Depois da primeira vez, as atualizações serão feitas no próprio aparelho, com um cartão SD, em **Configurações → Aurium Update**.

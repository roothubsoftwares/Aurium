# Usar o Aurium OS

[Início](../README.md) · [Instalar](INSTALAR.md) · **Usar** · [Criar apps](CRIAR-APPS.md)

O Cardputer não tem mouse nem tela de toque: tudo se faz pelo teclado. Com cinco teclas você já usa o sistema inteiro.

## O básico

| Tecla | O que faz |
|---|---|
| `;` `.` `,` `/` | setas: cima, baixo, esquerda, direita |
| **Enter** | abre ou confirma. Segurar abre as opções do item |
| **Esc** ou **Del** | volta |
| **Tab** | passa para a próxima parte da tela |
| **Opt** (um toque) | abre o Lançador, com todos os apps e a busca |

- **Letra sublinhada** num botão ou menu é um atalho: aperte a letra.
- **Escrever:** numa caixa de texto, Enter começa a digitar, Enter de novo confirma e Esc para. Ali o `;` escreve um ponto e vírgula; para andar com as setas, dê um toque no **Fn** (outro toque destrava).
- **Fechar e minimizar** ficam no canto de cima de cada app. Tab chega até eles.

## Atalhos

| Atalho | Abre ou faz |
|---|---|
| **Alt + Tab** | troca de app |
| **Opt + Tab** | mostra os apps abertos |
| **Opt + .** | minimiza o app (numa caixa de texto, com o Fn) |
| **Opt + Q** | fecha o app que está na tela (o que não foi salvo se perde) |
| **Opt + I** | ajuda da tela ou do app |
| **Opt + S** | Configurações |
| **Opt + W**, **Opt + B**, **Opt + V** | Wi-Fi, Bluetooth, volume |
| **Opt + N** | Notificações |
| **Opt + T** | Terminal |
| **Opt + L** | bloqueia a tela |
| **Opt + Del** | Gerenciador de tarefas |
| **Opt + Espaço** | tira uma foto da tela (vai para Documentos, na pasta `prints`) |
| **Ctrl + C, X, V, Z, Y, A** | copiar, recortar, colar, desfazer, refazer, selecionar tudo |

## Fazer as coisas mais comuns

### Baixar um app

1. Conecte o Wi-Fi (**Opt + W**).
2. Abra a **Loja** e escolha o app.
3. Aperte **Instalar** e escolha onde: `/int` é a memória interna e `/sd` é o cartão.

Só uma conta de administrador instala. O que há na loja está em [Aurium Store](https://github.com/roothubsoftwares/AuriumStore).

### Usar como teclado e mouse do computador

1. Ligue o Cardputer ao computador pelo cabo USB. Não é preciso instalar nada nele.
2. Abra o **Aurium Remote** e escolha **Teclado e mouse**.
3. **Opt + M** troca entre teclado e mouse, e **Opt + X** sai.

Se os símbolos saírem trocados, **Opt + K** escolhe o idioma de teclado que está no computador. Sem o cabo, o mesmo item funciona pela internet com o [Aurium Remote](https://github.com/roothubsoftwares/AuriumRemote) aberto no PC.

### Usar um teclado e um mouse no Cardputer

1. Ligue a pecinha do conjunto sem fio (ou o cabo) na porta USB do Cardputer, com um adaptador.
2. Mexa o mouse: a seta aparece. Clique com o esquerdo para abrir e com o direito para ver as opções ou voltar.
3. O idioma do teclado e a velocidade da seta ficam em **Configurações → Teclado e mouse**.

A tecla Windows faz o papel do **Opt**. Nos jogos, só o teclado funciona.

### Usar o cartão como pendrive

No **Aurium Remote**, escolha **Cartão como pendrive** e confirme. O computador passa a ver tudo o que está no cartão, de todas as contas. No fim, use **Ejetar** no computador e **Terminar** no Cardputer.

### Receber as mensagens do celular (Android)

1. No celular, instale o [Gadgetbridge pela F-Droid](https://f-droid.org/packages/nodomain.freeyourgadget.gadgetbridge/). É gratuito e de código aberto.
2. No Cardputer, abra **Bluetooth** (Opt + B), ligue e deixe essa tela aberta.
3. No Gadgetbridge, procure um aparelho novo e escolha **Bangle.js Aurium**. É assim que o Cardputer se apresenta ao Gadgetbridge.
4. Confira se os dois mostram o mesmo código e confirme nos dois.
5. No Android, libere o **acesso às notificações** para o Gadgetbridge. Sem isso ele conecta, mas nada chega.

As mensagens ficam só na memória e somem ao desligar. O iPhone ainda não funciona.

### Desligar

No Lançador, abra **Energia**. **Dormir** gasta pouca bateria e volta com o botão **G0**. **Desligar** prepara o aparelho para você usar a chave lateral. Desligado pela chave, o Cardputer perde a hora e a acerta de novo quando o Wi-Fi conecta.

## Se algo der errado

- **Um app travou:** Opt + Del abre o Gerenciador de tarefas. Se nada responder, desligue e ligue pela chave.
- **O teclado parou:** aperte uma vez o botão G0, na lateral. O teclado é religado e o aparelho faz um bip.
- **O cartão, o som ou outra peça parou:** no Gerenciador de tarefas, abra **Dispositivos**, escolha a peça e use **Reconectar**.
- **Tela azul:** algum programa passou da memória ou o sistema travou. Tire o cabo USB e desligue pela chave. A tela diz quem parou.
- **O app não aparece na lista:** apps sem assinatura só aparecem com o **modo desenvolvedor** ligado, em Configurações → Personalizar.
- **Esqueceu a senha:** não dá para recuperar. Outro administrador pode excluir a conta; sem outro, é preciso apagar o aparelho. Segure **Del** ao ligar, abra a Manutenção e escolha **Apagar tudo**. O cartão não é apagado.

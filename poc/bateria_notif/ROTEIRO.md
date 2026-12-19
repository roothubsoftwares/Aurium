# Roteiro: medir bateria e notificações no Cardputer

São 3 descargas, uma por modo, de **3 horas cada**. Pode ser uma por dia.

## Antes (uma vez só): Gadgetbridge no celular

1. No navegador do Android, abra **f-droid.org** e baixe a F-Droid. Libere "instalar apps desconhecidos" quando o Android pedir.
2. Na F-Droid, instale o **Gadgetbridge**.
3. Abra o Gadgetbridge e libere as permissões, principalmente **acesso às notificações**.
4. Nas configurações de Bluetooth do Android, se aparecer "Bangle.js Aurium", toque em **Esquecer**.

## Cada descarga

1. **Carregue o Cardputer até o fim** (plugado no USB, ~2 h ou a noite toda).
2. **Tire o cabo USB.**
3. **Desligue e ligue a chave** do Cardputer. Aparece o menu.
4. Aperte o número do modo:
   - **1**: base (sem Wi-Fi e sem Bluetooth). Não precisa do celular.
   - **2**: Bluetooth conectado ao celular.
   - **3**: Bluetooth + Wi-Fi.
5. Nos modos 2 e 3: no Gadgetbridge, toque em **+**, escolha **"Bangle.js Aurium"** e conecte (só na primeira vez; depois ele reconecta sozinho). Deixe o celular perto, com uso normal: as notificações que chegarem entram na conta.
6. A tela apaga sozinha em 10 s. **Evite apertar teclas** durante a descarga: cada toque acende a tela e gasta bateria. Pode apertar uma vez no começo para conferir "BLE: conectado".
7. Depois de **3 horas**, plugue o USB e avise. Eu leio os dados pelo cabo com `python analisar.py COM5`.

Ordem sugerida: 1, 2 e 3. Antes de cada nova descarga, carregue de novo até o fim.

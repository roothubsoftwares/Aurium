"""Teste de notificações reais: põe o Cardputer no modo 2 e acompanha a serial.

Uso:  python notificacoes.py COM5 [minutos]

Grava tudo em logs/notificacoes-<data>.log e imprime as linhas de conexão e de
notificação. O conteúdo das mensagens não é impresso: só a origem (o app).
"""
import sys
import time
from datetime import datetime
from pathlib import Path

import serial


def main():
    porta = sys.argv[1]
    minutos = float(sys.argv[2]) if len(sys.argv) > 2 else 15
    pasta = Path(__file__).parent / "logs"
    pasta.mkdir(exist_ok=True)
    caminho = pasta / f"notificacoes-{datetime.now():%Y%m%d-%H%M%S}.log"
    s = serial.Serial(porta, 115200, timeout=0.5)
    time.sleep(1)
    s.write(b"2")
    fim = time.time() + minutos * 60
    with open(caminho, "w", encoding="utf-8") as log:
        while time.time() < fim:
            bruto = s.readline()
            if not bruto:
                continue
            t = bruto.decode("utf-8", "replace").rstrip()
            log.write(f"{datetime.now():%H:%M:%S} {t}\n")
            log.flush()
            if t.startswith(("MODO", "BLE", "NOTIF", "AURIUM", "RXTIPO", "MUSICA")):
                print(f"{datetime.now():%H:%M:%S} {t}", flush=True)
    s.close()
    print(f"Log: {caminho}")


if __name__ == "__main__":
    main()

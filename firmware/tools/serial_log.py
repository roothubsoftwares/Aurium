"""Lê a serial do Cardputer e manda comandos ao shell do Aurium.

Uso: python tools/serial_log.py [porta] [segundos] [comando ...]
  ex.: python tools/serial_log.py COM5 15 ver free "ls /"
Abre a porta sem mexer no DTR/RTS (senão o ESP32-S3 pode reiniciar no bootloader) e
reabre sozinho se o USB cair (ex.: logo depois de gravar). Os comandos vão 3 s depois
de abrir a porta.
"""
import sys
import time

import serial


def abrir(porta):
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = porta, 115200, 0.2
    s.dtr = False
    s.rts = False
    s.open()
    return s


def main():
    porta = sys.argv[1] if len(sys.argv) > 1 else "COM5"
    segundos = float(sys.argv[2]) if len(sys.argv) > 2 else 15
    comandos = sys.argv[3:]
    inicio = time.time()
    s, aberta_em, enviados = None, 0.0, False
    while time.time() - inicio < segundos:
        if s is None:
            try:
                s, aberta_em = abrir(porta), time.time()
            except serial.SerialException:
                time.sleep(0.1)
                continue
        try:
            dados = s.read(512)
            if dados:
                sys.stdout.write(dados.decode("utf-8", "replace"))
                sys.stdout.flush()
            if comandos and not enviados and time.time() - aberta_em > 3:
                for c in comandos:
                    s.write((c + "\n").encode())
                    time.sleep(0.3)
                enviados = True
        except serial.SerialException:
            s = None
    if s:
        s.close()


if __name__ == "__main__":
    main()

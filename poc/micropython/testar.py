"""Roda os programas no aparelho pela serial e guarda o log. Uso: python testar.py [porta]"""
import pathlib
import sys
import time

import serial

porta = sys.argv[1] if len(sys.argv) > 1 else "COM5"
s = serial.Serial()
s.port, s.baudrate, s.timeout, s.dtr, s.rts = porta, 115200, 0.05, False, False
s.open()
log = []


def ler(seg, ate=None):
    fim, t = time.time() + seg, ""
    while time.time() < fim:
        t += s.read(1024).decode("utf-8", "replace")
        if ate and ate in t:
            t += s.read(1024).decode("utf-8", "replace")
            break
    log.append(t)
    print(t, end="", flush=True)
    return t


# (programa, segundos rodando antes do X, teclas); None = termina sozinho
PLANO = [(1, 3, "oi m5"), (1, 1, ""), (2, 3, ""), (3, 1, ""), (4, 1, ""), (5, None, ""), (6, None, ""), (7, None, ""), (1, 1, "")]
ler(2)
s.write(b"m")
ler(0.5)
for n, seg, teclas in PLANO:
    s.write(b"r%d" % n)
    if seg:
        ler(1)
        for t in teclas:
            s.write(b"k" + t.encode())
            time.sleep(0.12)
        ler(seg)
        s.write(b"x")
    ler(15, "depois")
    ler(0.3)
pathlib.Path(__file__).with_name("logs").joinpath(time.strftime("teste-%Y%m%d-%H%M%S.log")).write_text("".join(log), encoding="utf-8")

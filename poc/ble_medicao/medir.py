"""Roda a medição da prova do Bluetooth e resume o resultado.

Uso:  python medir.py COM5 [minutos_por_modo]

Sequência: modo ABERTA por N minutos, depois DUTY por N minutos, depois para.
Grava o log bruto em logs/ e imprime, por modo, o menor heap livre e o menor
"maior bloco", comparando com o critério da seção 9.1 do CLAUDE.md.
"""
import re
import sys
import time
from datetime import datetime
from pathlib import Path

import serial

CRITERIO_LIVRE = 150 * 1024
CRITERIO_MAIOR = 50 * 1024

RE_HEAP = re.compile(r"HEAP fase=(\S+) modo=(\S+) livre=(\d+) maior=(\d+) minimo_boot=(\d+) "
                     r"min_livre_modo=(\d+) min_maior_modo=(\d+) wifi=(\d) ble=(\d) conectado=(\d)")
RE_DUTY = re.compile(r"DUTY ciclo=(\d+) conectou=(\d) tempo_conexao_ms=(\d+) linhas=(\d+) livre=(\d+) maior=(\d+)")


def abrir(porta):
    s = serial.Serial()
    s.port = porta
    s.baudrate = 115200
    s.timeout = 0.2
    s.dtr = False  # não reiniciar o ESP32-S3 ao abrir a porta
    s.rts = False
    s.open()
    return s


def enviar(s, cmd):
    for _ in range(5):
        try:
            s.write(cmd)
            return
        except serial.SerialException:
            time.sleep(1)
    raise RuntimeError(f"nao consegui enviar {cmd!r} ao Cardputer")


def rodar(s, log, segundos, linhas, parar_em=None):
    fim = time.time() + segundos
    while time.time() < fim:
        bruto = s.readline()
        if not bruto:
            continue
        texto = bruto.decode("utf-8", "replace").rstrip()
        log.write(texto + "\n")
        log.flush()
        linhas.append(texto)
        if texto.startswith(("HEAP", "DUTY", "BLE", "CONN", "WIFI", "TRAFEGO", "PRONTO")):
            print(texto, flush=True)
        if parar_em and texto.startswith(parar_em):
            return True
    return False


def kb(v):
    return f"{v / 1024:.1f} KB"


def resumir(linhas):
    por_modo = {}
    for t in linhas:
        m = RE_HEAP.search(t)
        if not m:
            continue
        modo = m.group(2)
        if modo == "parado":
            continue
        livre, maior = int(m.group(3)), int(m.group(4))
        min_livre_modo, min_maior_modo = int(m.group(6)), int(m.group(7))
        r = por_modo.setdefault(modo, {"min_livre": 1 << 30, "min_maior": 1 << 30, "wifi": False, "conectado": False})
        r["min_livre"] = min(r["min_livre"], livre, min_livre_modo)
        r["min_maior"] = min(r["min_maior"], maior, min_maior_modo)
        r["wifi"] |= m.group(8) == "1"
        r["conectado"] |= m.group(10) == "1"

    ciclos = [RE_DUTY.search(t) for t in linhas]
    ciclos = [c for c in ciclos if c]

    print("\n===== RESUMO =====")
    for modo, r in por_modo.items():
        ok = r["min_livre"] >= CRITERIO_LIVRE and r["min_maior"] >= CRITERIO_MAIOR
        print(f"[{modo}] menor livre={kb(r['min_livre'])}  menor maior bloco={kb(r['min_maior'])}  "
              f"wifi={'sim' if r['wifi'] else 'NAO'}  chegou a conectar={'sim' if r['conectado'] else 'NAO'}  "
              f"criterio(>=150 KB e >=50 KB)={'PASSA' if ok else 'NAO PASSA'}")
    if ciclos:
        conectados = [c for c in ciclos if c.group(2) == "1"]
        tempos = [int(c.group(3)) for c in conectados]
        maiores = [int(c.group(6)) for c in ciclos]
        print(f"[duty] ciclos={len(ciclos)} reconectou={len(conectados)}/{len(ciclos)}"
              + (f" tempo de reconexao: medio={sum(tempos) / len(tempos):.0f} ms max={max(tempos)} ms" if tempos else ""))
        print(f"[duty] maior bloco apos deinit: primeiro ciclo={kb(maiores[0])} ultimo ciclo={kb(maiores[-1])} "
              f"menor={kb(min(maiores))} (queda ao longo dos ciclos = fragmentacao)")


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    porta = sys.argv[1]
    minutos = float(sys.argv[2]) if len(sys.argv) > 2 else 5
    pasta = Path(__file__).parent / "logs"
    pasta.mkdir(exist_ok=True)
    caminho = pasta / f"medicao-{datetime.now():%Y%m%d-%H%M%S}.log"
    linhas = []
    with abrir(porta) as s, open(caminho, "w", encoding="utf-8") as log:
        time.sleep(0.5)
        enviar(s, b"p")
        rodar(s, log, 2, linhas)
        if not any(RE_HEAP.search(t) and RE_HEAP.search(t).group(8) == "1" for t in linhas):
            print("AVISO: o Wi-Fi nao esta conectado; a medicao nao vale para o criterio.", flush=True)
        enviar(s, b"a")
        print("--- modo ABERTA: aguardando o Gadgetbridge conectar (ate 10 min) ---", flush=True)
        if not rodar(s, log, 600, linhas, parar_em="BLE conectado"):
            print("O celular nao conectou em 10 min; medindo assim mesmo.", flush=True)
        print(f"--- modo ABERTA por {minutos} min ---", flush=True)
        rodar(s, log, minutos * 60, linhas)
        print(f"--- modo DUTY por {minutos} min ---", flush=True)
        enviar(s, b"d")
        rodar(s, log, minutos * 60, linhas)
        enviar(s, b"p")
        rodar(s, log, 3, linhas)
    print(f"\nLog bruto: {caminho}")
    resumir(linhas)


if __name__ == "__main__":
    main()

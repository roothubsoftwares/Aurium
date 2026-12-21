"""Manda um arquivo para o cartão SD do Cardputer pela serial, com repetição (2026-12-21).

Uso: python tools/aurium_enviar.py <arquivo> <destino no aparelho> [porta]
  ex.: python tools/aurium_enviar.py .pio/build/cardputer/firmware.bin /instalar/aurium.bin COM5

O aparelho precisa estar com o modo desenvolvedor ligado. O destino tem de estar em /apps/
ou /instalar/. Cada pedaço vai com a posição dele ("arq-b64 @<posição> ..."): um pedaço sem
resposta é mandado de novo, e o aparelho não grava duas vezes o que já gravou.

Arquivos com mais de 8 KB vão no modo binário ("arq-bin"): blocos de 192 bytes com CRC-32, cada um
confirmado pelo aparelho (bem mais rápido que as linhas de base64).
"""
import base64
import struct
import sys
import zlib
import time
from pathlib import Path

import serial

PEDACO = 78  # "arq-b64 @2500000 " + 104 de base64 cabe na linha de 128 do shell
TENTATIVAS = 6
BLOCO = 192  # cabe (com a posição e o CRC) no buffer de recepção de 256 bytes da USB do aparelho


def abrir(porta: str) -> serial.Serial:
    s = serial.Serial()
    s.port = porta
    s.baudrate = 115200
    s.timeout = 0.05
    s.dtr = False  # sem DTR/RTS: não reinicia nem põe o ESP32-S3 no bootloader
    s.rts = False
    s.open()
    return s


def comando(s: serial.Serial, linha: str, espera: float = 3.0) -> str | None:
    s.write((linha + "\n").encode("ascii"))
    fim = time.time() + espera
    buf = b""
    while time.time() < fim:
        buf += s.read(256)
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            t = l.decode("utf-8", "replace").strip()
            if t.startswith("ok") or t.startswith("erro"):
                return t
    return None


def repetir(s: serial.Serial, linha: str) -> str:
    for _ in range(TENTATIVAS):
        r = comando(s, linha)
        if r is not None:
            return r
        time.sleep(0.3)
        s.reset_input_buffer()
    raise TimeoutError(f"sem resposta depois de {TENTATIVAS} tentativas: {linha[:30]}")


def ler_linha(s: serial.Serial, espera: float) -> str | None:
    fim = time.time() + espera
    buf = b""
    while time.time() < fim:
        buf += s.read(max(1, s.in_waiting))  # sem esperar o timeout de 50 ms a cada leitura
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            t = l.decode("utf-8", "replace").strip()
            if t.startswith("ok") or t.startswith("erro"):
                return t
    return None


def binario(s: serial.Serial, dados: bytes, destino: str, t0: float) -> int:
    r = repetir(s, f"arq-bin {len(dados)} {BLOCO}")
    if r != "ok":
        print(f"{destino}: {r}")
        return 2
    feito = 0
    ultimo = 0.0
    while feito < len(dados):
        bloco = struct.pack("<I", feito) + dados[feito:feito + BLOCO]
        n = len(bloco) - 4
        for tentativa in range(TENTATIVAS):
            s.write(bloco + struct.pack("<I", zlib.crc32(bloco) & 0xFFFFFFFF))
            r = ler_linha(s, 3.0)
            if r == f"ok {feito + n}":
                break
            if r is not None and r.startswith("erro: "):
                print(f"\n{destino}: {r} em {feito}")
                return 2
            time.sleep(1.2)  # o aparelho descarta um bloco parado no meio depois de 1 s
            s.reset_input_buffer()
        else:
            print(f"\n{destino}: o bloco em {feito} não passou depois de {TENTATIVAS} tentativas")
            return 2
        feito += n
        if time.time() - ultimo > 2:
            ultimo = time.time()
            print(f"\r  {feito * 100 // len(dados)}% ({feito // 1024} KB)", end="", flush=True)
    r = repetir(s, "arq-fechar")
    s.close()
    if r != f"ok {len(dados)}":
        print(f"\n{destino}: tamanho não confere ({r}, esperado {len(dados)})")
        return 2
    print(f"\r{destino}: {len(dados)} bytes em {time.time() - t0:.0f} s")
    return 0


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 1
    dados = Path(sys.argv[1]).read_bytes()
    destino = sys.argv[2]
    porta = sys.argv[3] if len(sys.argv) > 3 else "COM5"
    s = abrir(porta)
    time.sleep(0.5)
    s.reset_input_buffer()
    r = repetir(s, f"arq-abrir {destino}")
    if not r.startswith("ok"):
        print(f"{destino}: {r}")
        return 2
    t0 = time.time()
    ultimo = 0.0
    if len(dados) > 8192:
        return binario(s, dados, destino, t0)
    for i in range(0, len(dados), PEDACO):
        r = repetir(s, f"arq-b64 @{i} " + base64.b64encode(dados[i:i + PEDACO]).decode("ascii"))
        if not r.startswith("ok"):
            print(f"\n{destino}: {r}")
            return 2
        if time.time() - ultimo > 2:
            ultimo = time.time()
            print(f"\r  {i * 100 // len(dados)}% ({i // 1024} KB)", end="", flush=True)
    r = repetir(s, "arq-fechar")
    s.close()
    if r != f"ok {len(dados)}":
        print(f"\n{destino}: tamanho não confere ({r}, esperado {len(dados)})")
        return 2
    print(f"\r{destino}: {len(dados)} bytes em {time.time() - t0:.0f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main())

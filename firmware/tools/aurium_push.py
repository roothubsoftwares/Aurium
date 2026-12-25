"""aurium push (protótipo, seção 12.5): manda a pasta de um app para o Cardputer pela serial.

Uso: python tools/aurium_push.py <pasta_do_app> [porta]   (padrão: COM5)

O aparelho precisa estar com o modo desenvolvedor ligado (Configurações → Sistema).
Os arquivos vão para /apps/<id>/ (o id vem do manifest.json). A pasta antiga é apagada antes.
"""
import base64
import json
import sys
import time
from pathlib import Path

import serial

PEDACO = 81  # bytes por linha: "arq-b64 @<posição> " + 108 de base64 cabe na linha de 128 do shell


def abrir(porta: str) -> serial.Serial:
    s = serial.Serial()
    s.port = porta
    s.baudrate = 115200
    s.timeout = 0.005
    s.dtr = False  # sem DTR/RTS: não reinicia nem põe o ESP32-S3 no bootloader
    s.rts = False
    s.open()
    return s


def comando(s: serial.Serial, linha: str, espera: float = 5.0) -> str:
    s.write((linha + "\n").encode("utf-8"))
    fim = time.time() + espera
    buf = b""
    vistos = []
    while time.time() < fim:
        buf += s.read(256)
        while b"\n" in buf:
            l, buf = buf.split(b"\n", 1)
            t = l.decode("utf-8", "replace").strip()
            if t.startswith("ok") or t.startswith("erro"):
                return t
            vistos.append(t)
    raise TimeoutError(f"sem resposta para: {linha.split(' ')[0]} (linhas: {vistos[-4:]!r}, resto: {buf[-120:]!r})")


def pedaco(s: serial.Serial, pos: int, dados: bytes) -> str:
    """Com a posição, o aparelho aceita o mesmo pedaço de novo: a USB às vezes perde uma linha."""
    linha = f"arq-b64 @{pos} " + base64.b64encode(dados).decode("ascii")
    for tentativa in range(5):
        try:
            r = comando(s, linha, 1.5)
            if r.startswith("ok"):
                return r
        except TimeoutError as e:
            r = str(e)
        s.write(b"\n")  # termina a linha que chegou pela metade
        time.sleep(0.2)
        s.reset_input_buffer()
    return r


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    pasta = Path(sys.argv[1])
    porta = sys.argv[2] if len(sys.argv) > 2 else "COM5"
    manifesto = json.loads((pasta / "manifest.json").read_text(encoding="utf-8"))
    app_id = manifesto["id"]
    arquivos = [p for p in sorted(pasta.rglob("*")) if p.is_file()]

    s = abrir(porta)
    time.sleep(0.5)
    s.reset_input_buffer()
    try:
        comando(s, f"rm /apps/{app_id}")  # pode não existir ainda
    except TimeoutError:
        pass
    total = 0
    for arq in arquivos:
        rel = arq.relative_to(pasta).as_posix()
        dados = arq.read_bytes()
        r = comando(s, f"arq-abrir /apps/{app_id}/{rel}")
        if not r.startswith("ok"):
            print(f"{rel}: {r}")
            return 2
        for i in range(0, len(dados), PEDACO):
            r = pedaco(s, i, dados[i:i + PEDACO])
            if not r.startswith("ok"):
                print(f"{rel}: {r}")
                return 2
        r = comando(s, "arq-fechar")
        if r != f"ok {len(dados)}":
            print(f"{rel}: tamanho não confere ({r}, esperado {len(dados)})")
            return 2
        total += len(dados)
        print(f"  {rel} ({len(dados)} bytes)")
    print(f"{app_id}: {len(arquivos)} arquivo(s), {total} bytes enviados")
    s.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())

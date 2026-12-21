"""Assinatura dos pacotes do Aurium (Ed25519). Etapa 1 do docs/PLANO_ARMAZENAMENTO.md.

Formato do arquivo de assinatura (<arquivo>.sig), texto com duas linhas:
  1. o manifesto, um JSON numa linha só (estes bytes são os assinados):
     {"formato":1,"tipo":"sistema","nome":"aurium.bin","versao":"0.0.6","tamanho":123,"sha256":"..."}
  2. a assinatura Ed25519 do manifesto, em hexadecimal (128 caracteres).

O aparelho confere a assinatura do manifesto com as chaves públicas gravadas no firmware
(firmware/src/core/chaves_publicas.h) e depois calcula o SHA-256 do arquivo, lido aos poucos.

Uso:
  python tools/aurium_sign.py keygen <chave.pem>            chave nova, protegida por frase-senha
  python tools/aurium_sign.py keygen --teste <chave.pem>    chave de TESTE, sem frase-senha
  python tools/aurium_sign.py publica <chave.pem>           mostra a chave pública (C e hex)
  python tools/aurium_sign.py sign <chave.pem> <arquivo> --versao 0.0.7 [--tipo sistema]
  python tools/aurium_sign.py verify <arquivo> <publica_hex>

A chave privada nunca vai para o repositório nem para a nuvem (CLAUDE.md, 12.1).
"""

import argparse
import getpass
import hashlib
import json
import os
import sys

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey

FORMATO = 1
FRASE_MINIMA = 12


def pedir_frase(confirmar):
    frase = getpass.getpass("Frase-senha da chave: ")
    if confirmar:
        if len(frase) < FRASE_MINIMA:
            sys.exit(f"erro: a frase-senha precisa de pelo menos {FRASE_MINIMA} caracteres")
        if getpass.getpass("Repita a frase-senha: ") != frase:
            sys.exit("erro: as frases não conferem")
    return frase.encode("utf-8")


def carregar_privada(caminho):
    with open(caminho, "rb") as f:
        dados = f.read()
    try:
        return serialization.load_pem_private_key(dados, password=None)
    except TypeError:  # protegida por frase-senha
        pass
    try:
        return serialization.load_pem_private_key(dados, password=pedir_frase(False))
    except ValueError:
        sys.exit("erro: frase-senha errada")


def publica_bytes(chave):
    return chave.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)


def mostrar_publica(pub):
    print("chave pública (hex):", pub.hex())
    print("para o firmware:")
    print("    {" + ", ".join(f"0x{b:02x}" for b in pub) + "},")


def cmd_keygen(a):
    if os.path.exists(a.chave):
        sys.exit(f"erro: {a.chave} já existe (não sobrescrevo uma chave)")
    chave = Ed25519PrivateKey.generate()
    if a.teste:
        cifra = serialization.NoEncryption()
    else:
        cifra = serialization.BestAvailableEncryption(pedir_frase(True))
    pem = chave.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, cifra)
    os.makedirs(os.path.dirname(os.path.abspath(a.chave)), exist_ok=True)
    with open(a.chave, "wb") as f:
        f.write(pem)
    print(f"chave {'de TESTE ' if a.teste else ''}gravada em {a.chave}")
    mostrar_publica(publica_bytes(chave))


def cmd_publica(a):
    mostrar_publica(publica_bytes(carregar_privada(a.chave)))


def sha256_arquivo(caminho):
    h = hashlib.sha256()
    with open(caminho, "rb") as f:
        for bloco in iter(lambda: f.read(65536), b""):
            h.update(bloco)
    return h.hexdigest()


def cmd_sign(a):
    chave = carregar_privada(a.chave)
    manifesto = {
        "formato": FORMATO,
        "tipo": a.tipo,
        "nome": a.nome or os.path.basename(a.arquivo),
        "versao": a.versao,
        "tamanho": os.path.getsize(a.arquivo),
        "sha256": sha256_arquivo(a.arquivo),
    }
    linha = json.dumps(manifesto, separators=(",", ":"), ensure_ascii=True).encode("ascii")
    if len(linha) > 480:
        sys.exit("erro: manifesto grande demais (máximo 480 bytes)")
    assinatura = chave.sign(linha)
    saida = a.saida or a.arquivo + ".sig"
    with open(saida, "wb") as f:
        f.write(linha + b"\n" + assinatura.hex().encode("ascii") + b"\n")
    print(f"assinado: {saida}")
    print(linha.decode("ascii"))


def cmd_verify(a):
    sig = a.sig or a.arquivo + ".sig"
    with open(sig, "rb") as f:
        linhas = f.read().split(b"\n")
    linha, assinatura = linhas[0], bytes.fromhex(linhas[1].decode("ascii"))
    try:
        Ed25519PublicKey.from_public_bytes(bytes.fromhex(a.publica)).verify(assinatura, linha)
    except Exception:
        sys.exit("ASSINATURA INVÁLIDA")
    m = json.loads(linha)
    if os.path.getsize(a.arquivo) != m["tamanho"] or sha256_arquivo(a.arquivo) != m["sha256"]:
        sys.exit("assinatura válida, mas o ARQUIVO NÃO CONFERE")
    print("ok:", linha.decode("ascii"))


def main():
    p = argparse.ArgumentParser(description="Assinatura dos pacotes do Aurium (Ed25519)")
    s = p.add_subparsers(dest="cmd", required=True)
    k = s.add_parser("keygen")
    k.add_argument("chave")
    k.add_argument("--teste", action="store_true", help="chave de teste, sem frase-senha")
    k.set_defaults(f=cmd_keygen)
    pb = s.add_parser("publica")
    pb.add_argument("chave")
    pb.set_defaults(f=cmd_publica)
    g = s.add_parser("sign")
    g.add_argument("chave")
    g.add_argument("arquivo")
    g.add_argument("--versao", required=True)
    g.add_argument("--tipo", default="sistema")
    g.add_argument("--nome")
    g.add_argument("--saida")
    g.set_defaults(f=cmd_sign)
    v = s.add_parser("verify")
    v.add_argument("arquivo")
    v.add_argument("publica")
    v.add_argument("--sig")
    v.set_defaults(f=cmd_verify)
    a = p.parse_args()
    a.f(a)


if __name__ == "__main__":
    main()

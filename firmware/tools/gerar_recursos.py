"""Gera os recursos embutidos no firmware do Aurium (CLAUDE.md, seções 5 e 10).

Uso (na pasta firmware/):  python tools/gerar_recursos.py

Saída em src/recursos/gerado/ (não editar à mão; rodar de novo depois de mudar algo):
  - fontes Roboto em VLW (o formato de fonte suavizada da M5GFX): 10, 12, 14, 18 e 40 px
  - wallpapers 240x135 em RGB565 big-endian (a ordem de bytes da tela), os mesmos bytes
    dos arquivos .raw do SD: locked.raw (bloqueio) e dashboard.raw (área de trabalho)

Depois vira parte da CLI `aurium` (seção 12.5).
"""
from __future__ import annotations

import struct
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

RAIZ = Path(__file__).resolve().parents[1]          # firmware/
PROJETO = RAIZ.parent                               # raiz do Aurium
FONTE_TTF = RAIZ / "fontes" / "Roboto-variavel.ttf"
SAIDA = RAIZ / "src" / "recursos" / "gerado"

# Caracteres das fontes de texto: ASCII, Latin-1 (acentos de pt e es, °, ¿, ¡) e alguns extras.
TEXTO = [c for c in range(0x20, 0x7F)] + [c for c in range(0xA0, 0x100)] + [0x2022, 0x2026, 0x2212]  # •, …, − (UTC−03:00)
DIGITOS = [ord(c) for c in "0123456789:-"]

# nome, tamanho em px, peso, caracteres
FONTES = [
    ("roboto_10", 10, b"Regular", TEXTO),
    ("roboto_12", 12, b"Regular", TEXTO),
    ("roboto_14", 14, b"Regular", TEXTO),
    ("roboto_18", 18, b"Medium", TEXTO),
    ("roboto_40", 40, b"Medium", DIGITOS),  # só a hora da tela de bloqueio
]

WALLPAPERS = [
    ("wallpaper_locked", PROJETO / "img" / "locked.png"),
    ("wallpaper_dashboard", PROJETO / "img" / "dashboard.png"),
]

LARGURA, ALTURA = 240, 135

# Ícones do setup (seção 10): RGB565 achatados sobre o branco (a transparência vira
# branco). nome, arquivo, (largura, altura), cortar a margem branca antes de reduzir.
ICONES = [
    ("icone_idioma", "language.png", (30, 30), False),
    ("icone_wifi", "wifi.png", (30, 30), True),   # a imagem tem muita margem branca
    ("icone_usuario", "user.png", (30, 30), False),
    ("icone_chave", "key.png", (30, 30), False),
    ("icone_planeta", "planet.png", (30, 30), False),
    ("icone_aparelho", "device.png", (30, 19), False),  # 683x440, mantém a proporção
]


def gerar_vlw(tamanho: int, peso: bytes, codigos: list[int]) -> bytes:
    """Monta um arquivo VLW (formato do Processing, lido por VLWfont::loadFont)."""
    fonte = ImageFont.truetype(str(FONTE_TTF), tamanho)
    fonte.set_variation_by_name(peso)
    ascent, descent = fonte.getmetrics()

    glifos = []
    for cp in sorted(set(codigos)):
        ch = chr(cp)
        avanco = round(fonte.getlength(ch))
        x0, y0, x1, y1 = fonte.getbbox(ch, anchor="ls")  # relativo à linha de base
        w, h = x1 - x0, y1 - y0
        if cp == 0x20 or w <= 0 or h <= 0:
            glifos.append((cp, 0, 0, avanco, 0, 0, b""))
            continue
        img = Image.new("L", (w, h), 0)
        ImageDraw.Draw(img).text((-x0, -y0), ch, font=fonte, fill=255, anchor="ls")
        glifos.append((cp, h, w, avanco, -y0, x0, img.tobytes()))

    out = bytearray()
    out += struct.pack(">6i", len(glifos), 11, tamanho, 0, ascent, descent)
    for cp, h, w, avanco, dy, dx, _ in glifos:
        out += struct.pack(">7i", cp, h, w, avanco, dy, dx, 0)
    for *_, bitmap in glifos:
        out += bitmap
    return bytes(out)


def para_rgb565(img: Image.Image) -> bytes:
    out = bytearray()
    px = img.tobytes()
    for i in range(0, len(px), 3):
        r, g, b = px[i], px[i + 1], px[i + 2]
        v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        out += struct.pack(">H", v)
    return bytes(out)


def gerar_rgb565(caminho: Path) -> bytes:
    img = Image.open(caminho).convert("RGB")
    if img.size != (LARGURA, ALTURA):  # a imagem original tem 239x135: estica 1 px
        img = img.resize((LARGURA, ALTURA), Image.LANCZOS)
    return para_rgb565(img)


def gerar_icone(caminho: Path, tamanho: tuple[int, int], cortar: bool) -> bytes:
    rgba = Image.open(caminho).convert("RGBA")
    fundo = Image.new("RGBA", rgba.size, (255, 255, 255, 255))
    img = Image.alpha_composite(fundo, rgba).convert("RGB")
    if cortar:
        caixa = ImageChops.difference(img, Image.new("RGB", img.size, (255, 255, 255))).getbbox()
        if caixa:
            img = img.crop(caixa)
        # Completa com branco até ficar na proporção pedida, centralizado.
        w, h = img.size
        alvo = tamanho[0] / tamanho[1]
        nw, nh = (max(w, round(h * alvo)), h) if w / h < alvo else (w, max(h, round(w / alvo)))
        quadro = Image.new("RGB", (nw, nh), (255, 255, 255))
        quadro.paste(img, ((nw - w) // 2, (nh - h) // 2))
        img = quadro
    img = img.resize(tamanho, Image.LANCZOS)
    return para_rgb565(img)


def escrever_cpp(nome: str, dados: bytes, origem: str) -> None:
    linhas = [
        f"// Gerado por tools/gerar_recursos.py a partir de {origem}. Não editar.",
        "#include <stddef.h>",
        "#include <stdint.h>",
        f"extern const uint8_t {nome}[];",
        f"extern const size_t {nome}_tam;",
        f"const uint8_t {nome}[] = {{",
    ]
    for i in range(0, len(dados), 24):
        linhas.append("  " + ",".join(f"0x{b:02x}" for b in dados[i:i + 24]) + ",")
    linhas.append("};")
    linhas.append(f"const size_t {nome}_tam = sizeof({nome});")
    (SAIDA / f"{nome}.cpp").write_text("\n".join(linhas) + "\n", encoding="utf-8")


def main() -> None:
    SAIDA.mkdir(parents=True, exist_ok=True)
    nomes = []
    for nome, tamanho, peso, codigos in FONTES:
        dados = gerar_vlw(tamanho, peso, codigos)
        escrever_cpp(f"fonte_{nome}", dados, f"Roboto {peso.decode()} {tamanho} px")
        nomes.append(f"fonte_{nome}")
        print(f"fonte_{nome}: {len(codigos)} glifos, {len(dados) / 1024:.1f} KB")
    for nome, caminho in WALLPAPERS:
        dados = gerar_rgb565(caminho)
        escrever_cpp(nome, dados, f"img/{caminho.name}")
        nomes.append(nome)
        print(f"{nome}: {len(dados) / 1024:.1f} KB")

    for nome, arquivo, tamanho, cortar in ICONES:
        dados = gerar_icone(PROJETO / "img" / arquivo, tamanho, cortar)
        escrever_cpp(nome, dados, f"img/{arquivo} ({tamanho[0]}x{tamanho[1]})")
        nomes.append(nome)
        print(f"{nome}: {tamanho[0]}x{tamanho[1]}")

    cab = ["// Gerado por tools/gerar_recursos.py. Não editar.", "#pragma once",
           "#include <stddef.h>", "#include <stdint.h>", ""]
    for n in nomes:
        cab.append(f"extern const uint8_t {n}[];")
        cab.append(f"extern const size_t {n}_tam;")
    (SAIDA / "recursos.h").write_text("\n".join(cab) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

"""Fotos padrão das contas (2026-12-23): 5 animais de montanha, desenhados por código no mesmo
traço dos ícones do sistema (tools/desenhar_icones.py), cada um com dois fundos: 10 fotos.

Grava os desenhos em img/avatares/<animal>.png (512x512, sem fundo) e
src/recursos/gerado/avatares.cpp: 10 x 40x40 em RGB565 big-endian, primeiro os 5 animais no
primeiro fundo, depois os 5 no segundo. O fundo é liso (o pixel 0,0 dá a cor do círculo em volta).
"""
import struct
from pathlib import Path

from PIL import Image

from desenhar_icones import BRANCO, Desenho

RAIZ = Path(__file__).resolve().parents[1]
IMAGENS = RAIZ.parent / "img" / "avatares"
SAIDA = RAIZ / "src" / "recursos" / "gerado"
TAM = 40
OLHO = "#263238"


def espelho(pontos):
    return [(512 - x, y) for x, y in pontos]


def par(d, pontos, cor):  # o mesmo polígono dos dois lados do rosto
    d.poli(pontos, cor)
    d.poli(espelho(pontos), cor)


def olhos(d, x, y, r=24):
    for cx in (x, 512 - x):
        d.bola(cx, y, r, OLHO)
        d.bola(cx + r * 0.3, y - r * 0.35, r * 0.36, BRANCO)


def elipse(d, x, y, rx, ry, cor):
    k = d.img.width // 512
    d.d.ellipse([(x - rx) * k, (y - ry) * k, (x + rx) * k, (y + ry) * k], fill=cor)


def cabra(d):  # cabra-montesa: os chifres grandes e a barbicha
    chifre, risco, pelo, claro = "#6D5A4B", "#8D7763", "#C49A6C", "#EBD9BF"
    for lado in (lambda p: p, espelho):
        d.traco(lado([(214, 190), (188, 110), (132, 62), (76, 72), (50, 124)]), 58, chifre)
        for a in ([(180, 128), (218, 108)], [(136, 88), (154, 48)], [(80, 98), (66, 60)]):
            d.traco(lado(a), 12, risco)
        d.poli(lado([(170, 220), (62, 214), (96, 270), (176, 276)]), pelo)
    elipse(d, 256, 440, 40, 66, claro)
    d.poli([(158, 190), (354, 190), (326, 400), (186, 400)], pelo)
    elipse(d, 256, 204, 98, 60, pelo)
    elipse(d, 256, 380, 76, 66, claro)
    olhos(d, 196, 268)
    elipse(d, 256, 362, 34, 20, OLHO)


def aguia(d):  # a cabeça branca e o bico amarelo
    corpo, bico, sombra = "#5D4037", "#FFC928", "#F2A31B"
    elipse(d, 256, 520, 220, 170, corpo)
    par(d, [(120, 330), (92, 420), (150, 400), (168, 452), (214, 410), (256, 470), (256, 300)], BRANCO)
    elipse(d, 256, 232, 156, 166, BRANCO)
    d.poli([(196, 246), (316, 246), (296, 350), (256, 408), (216, 350)], bico)
    d.poli([(202, 290), (310, 290), (296, 350), (256, 408), (216, 350)], sombra)
    olhos(d, 172, 224, 26)
    par(d, [(118, 172), (128, 148), (228, 206), (222, 230)], corpo)


def urso(d):
    pelo, claro = "#8D6E63", "#D7B99E"
    for x in (122, 390):
        d.bola(x, 142, 66, pelo)
        d.bola(x, 142, 34, claro)
    elipse(d, 256, 280, 190, 178, pelo)
    elipse(d, 256, 346, 92, 78, claro)
    olhos(d, 172, 244)
    elipse(d, 256, 314, 42, 28, OLHO)
    d.traco([(256, 330), (256, 366)], 12, OLHO)
    d.traco([(222, 378), (256, 366), (290, 378)], 12, OLHO)


def raposa(d):
    pelo, escuro = "#F07F2E", "#5D4037"
    par(d, [(76, 40), (232, 160), (92, 262)], pelo)
    par(d, [(100, 88), (176, 148), (112, 196)], escuro)
    d.poli([(66, 250), (160, 142), (352, 142), (446, 250), (256, 462)], pelo)
    par(d, [(66, 250), (200, 270), (256, 380), (256, 462)], BRANCO)
    olhos(d, 180, 256)
    elipse(d, 256, 436, 36, 28, OLHO)


def leopardo(d):  # leopardo-das-neves
    pelo, mancha, rosa = "#DDE3E8", "#78909C", "#E88C9A"
    for x in (116, 396):
        d.bola(x, 150, 58, mancha)
        d.bola(x, 154, 30, pelo)
    elipse(d, 256, 278, 194, 176, pelo)
    for x, y, r in ((256, 134, 20), (206, 164, 18), (306, 164, 18), (256, 190, 16), (96, 266, 18), (416, 266, 18),
                    (110, 330, 18), (402, 330, 18), (150, 384, 16), (362, 384, 16)):
        d.bola(x, y, r, mancha)
    elipse(d, 212, 346, 60, 50, BRANCO)
    elipse(d, 300, 346, 60, 50, BRANCO)
    elipse(d, 256, 392, 46, 36, BRANCO)
    olhos(d, 176, 256, 26)
    d.poli([(220, 298), (292, 298), (256, 338)], rosa)
    d.traco([(256, 334), (256, 364)], 10, OLHO)
    d.traco([(222, 378), (256, 364), (290, 378)], 10, OLHO)


# Cada animal e os seus dois fundos.
ANIMAIS = [(cabra, "#8FD3C7", "#B9A7E0"), (aguia, "#7FC4F2", "#F7B267"), (urso, "#FFD97A", "#9CCC9C"),
           (raposa, "#8FC7E8", "#C5DE8E"), (leopardo, "#5B8DB8", "#EFA3A3")]


def main() -> None:
    IMAGENS.mkdir(parents=True, exist_ok=True)
    desenhos = []
    for f, *fundos in ANIMAIS:
        d = Desenho()
        f(d)
        img = d.img.resize((512, 512), Image.LANCZOS)
        img.save(IMAGENS / f"{f.__name__}.png")
        desenhos.append((f.__name__, img, fundos))
    dados = bytearray()
    for k in range(2):
        for nome, img, fundos in desenhos:
            quadro = Image.new("RGBA", (512, 512), fundos[k])
            m = img.resize((440, 440), Image.LANCZOS)  # folga para o recorte redondo
            quadro.alpha_composite(m, (36, 72 if nome == "aguia" else 42))  # o corpo da águia vai até a borda
            px = quadro.convert("RGB").resize((TAM, TAM), Image.LANCZOS).tobytes()
            for i in range(0, len(px), 3):
                r, g, b = px[i:i + 3]
                dados += struct.pack(">H", (r >> 3) << 11 | (g >> 2) << 5 | b >> 3)
    linhas = ["// Gerado por tools/gerar_avatares.py. Não editar.", "#include <stddef.h>", "#include <stdint.h>",
              "extern const uint8_t avatares[];", "extern const size_t avatares_tam;", "const uint8_t avatares[] = {"]
    linhas += ["  " + ",".join(f"0x{b:02x}" for b in dados[i:i + 24]) + "," for i in range(0, len(dados), 24)]
    linhas += ["};", "const size_t avatares_tam = sizeof(avatares);"]
    (SAIDA / "avatares.cpp").write_text("\n".join(linhas) + "\n", encoding="utf-8")
    print(f"avatares: {2 * len(ANIMAIS)} x {TAM}x{TAM}, {len(dados) / 1024:.1f} KB")


if __name__ == "__main__":
    main()

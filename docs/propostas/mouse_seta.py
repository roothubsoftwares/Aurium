"""Modelos da seta do mouse (2026-12-23). Gera mouse_seta.png: cada modelo sobre o modo claro, o
escuro e dois papéis de parede, ampliado 6x, e no tamanho real numa tela inteira do aparelho."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

AQUI = Path(__file__).parent
RAIZ = AQUI.parent.parent
Z = 6
AZUL, AZUL_ESC, BRANCO, PRETO = "#379DF1", "#1C6FB8", "#FFFFFF", "#1E2226"
CLASSICA = [(0, 0), (0, 12), (3, 9.3), (5, 13.6), (7.2, 12.6), (5.2, 8.6), (8.8, 8.6)]
LISA = [(0, 0), (3.6, 11.5), (5.6, 6.6), (10.4, 4.6)]
CURTA = [(0, 0), (0, 9.6), (2.8, 7.2), (6.8, 7.2)]


def seta(pontos, dentro, borda, larg=1.0, pico=None):
    """A figura com contorno, no tamanho do aparelho, com a borda suave. O alvo do clique é a ponta."""
    S, M = 16, 2
    im = Image.new("RGBA", (16 * S, 18 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    p = [((x + M) * S, (y + M) * S) for x, y in pontos]
    r = larg * S
    for a, b in zip(p, p[1:] + p[:1]):
        d.line([a, b], fill=borda, width=int(2 * r))
        d.ellipse([a[0] - r, a[1] - r, a[0] + r, a[1] + r], fill=borda)
    d.polygon(p, fill=dentro)
    if pico:  # a neve: o que está perto da ponta
        cor, ate = pico
        m = Image.new("L", im.size, 0)
        ImageDraw.Draw(m).polygon(p, fill=255)
        n = Image.new("L", im.size, 0)
        ImageDraw.Draw(n).polygon([(v[0] * S, v[1] * S) for v in ate], fill=255)
        im.paste(Image.new("RGBA", im.size, cor), (0, 0), Image.composite(m, Image.new("L", im.size, 0), n))
    return im.resize((16, 18), Image.BOX)


def ponto():
    S = 16
    im = Image.new("RGBA", (16 * S, 18 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.ellipse([1 * S, 1 * S, 11 * S, 11 * S], fill=PRETO)
    d.ellipse([2 * S, 2 * S, 10 * S, 10 * S], fill=BRANCO)
    d.ellipse([3.5 * S, 3.5 * S, 8.5 * S, 8.5 * S], fill=AZUL)
    return im.resize((16, 18), Image.BOX)


MODELOS = [
    ("A", "Clássica branca", seta(CLASSICA, BRANCO, PRETO)),
    ("B", "Clássica preta", seta(CLASSICA, PRETO, BRANCO)),
    ("C", "Moderna azul", seta(LISA, AZUL, BRANCO)),
    ("D", "Montanha: ponta de neve", seta(LISA, AZUL, PRETO, 0.9,
                                 (BRANCO, [(0, 0), (4.0, 8.4), (5.2, 6.4), (6.6, 7.0), (7.2, 5.0), (9.4, 4.2)]))),
    ("E", "Curta branca", seta(CURTA, BRANCO, PRETO)),
    ("F", "Ponto azul", ponto()),
]


def papel(nome):
    return Image.open(RAIZ / f"img/wallpaper/mountain/{nome}.png").convert("RGB").resize((240, 135))


def fundo(i, w, h):
    if i < 2:
        im = Image.new("RGB", (w, h), ["#F7F7F7", "#292D32"][i])
        d = ImageDraw.Draw(im)
        d.rectangle([0, 0, w, 5], fill=AZUL)
        return im
    return papel(["alvorada", "dia"][i - 2]).crop((96, 40, 96 + w, 40 + h))


if __name__ == "__main__":
    pasta = Path("C:/Windows/Fonts")
    f = ImageFont.truetype(str(pasta / "segoeuib.ttf"), 26)
    f2 = ImageFont.truetype(str(pasta / "segoeui.ttf"), 20)
    W, H, ESP, X0, Y0 = 30, 26, 14, 330, 60
    larg = X0 + 4 * (W * Z + ESP) + 10
    alto = Y0 + len(MODELOS) * (H * Z + ESP) + 20
    tela = Image.new("RGB", (larg, alto + 2 * 135 + 90), "#FFFFFF")
    d = ImageDraw.Draw(tela)
    for i, t in enumerate(["Claro", "Escuro", "Alvorada", "Dia"]):
        d.text((X0 + i * (W * Z + ESP), 22), t, fill="#333333", font=f2)
    for k, (letra, nome, im) in enumerate(MODELOS):
        y = Y0 + k * (H * Z + ESP)
        d.text((20, y + 40), letra, fill=AZUL, font=ImageFont.truetype(str(pasta / "segoeuib.ttf"), 44))
        d.text((66, y + 50), nome, fill="#333333", font=f2)
        for i in range(4):
            b = fundo(i, W, H).convert("RGBA")
            b.alpha_composite(im, (8, 6))
            tela.paste(b.convert("RGB").resize((W * Z, H * Z), Image.NEAREST), (X0 + i * (W * Z + ESP), y))
    d.text((20, alto + 6), "Todas na tela do aparelho (ampliada 2x), de A a F", fill="#333333", font=f)
    for q, base in enumerate([papel("alvorada"), Image.new("RGB", (240, 135), "#F7F7F7")]):
        b = base.convert("RGBA")
        for k, (_, _, im) in enumerate(MODELOS):
            b.alpha_composite(im, (18 + 36 * k, 55))
        tela.paste(b.convert("RGB").resize((480, 270), Image.NEAREST), (20 + q * 500, alto + 50))
    tela.save(AQUI / "mouse_seta.png")
    print(tela.size)

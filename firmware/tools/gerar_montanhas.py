"""Os 6 papéis de parede do tema Aurium Mountain, desenhados por código (240x135).

    python tools/gerar_montanhas.py [pasta de saída]      (padrão: img/wallpaper/mountain)

São obra do projeto: nada vem de fotos nem de bancos de imagens. A mesma semente dá sempre o
mesmo desenho. A área do dock e a da barra ficam calmas de propósito, para os ícones e textos
aparecerem. No fim há um pontilhado leve, para o degradê não virar faixas no RGB565 da tela.
"""
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

K = 4                       # desenha 4x maior e reduz
L, A = 240 * K, 135 * K
X, Y = np.meshgrid(np.arange(L) / K, np.arange(A) / K)   # em pixels da tela


def cor(h):
    return np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)], float)


def ruido1(x, escala, semente, oitavas=5, queda=.5):
    r, soma, amp = np.random.default_rng(semente), 0, 1
    for _ in range(oitavas):
        t = r.random(4096) * 2 - 1
        p = x / escala + 1000
        i = np.floor(p).astype(int)
        soma = soma + amp * (t[i % 4096] + (t[(i + 1) % 4096] - t[i % 4096]) * (p - i))
        escala, amp = escala / 2, amp * queda
    return soma


def ruido2(x, y, escala, semente, oitavas=4):
    r, soma, amp, tot = np.random.default_rng(semente), 0, 1, 0
    for _ in range(oitavas):
        t = r.random((256, 256)) * 2 - 1
        px, py = x / escala + 500, y / escala + 500
        i, j = np.floor(px).astype(int), np.floor(py).astype(int)
        u, v = px - i, py - j
        u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
        a, b = t[j % 256, i % 256], t[j % 256, (i + 1) % 256]
        c, d = t[(j + 1) % 256, i % 256], t[(j + 1) % 256, (i + 1) % 256]
        soma = soma + amp * ((a + (b - a) * u) * (1 - v) + (c + (d - c) * u) * v)
        tot, escala, amp = tot + amp, escala / 2, amp / 2
    return soma / tot


def ceu(*paradas):
    """paradas: (y, '#cor') de cima para baixo."""
    ys = [p[0] for p in paradas]
    return np.stack([np.interp(Y, ys, [cor(p[1])[i] for p in paradas]) for i in range(3)], -1)


def pintar(img, mascara, c):
    m = np.clip(mascara, 0, 1)[..., None]
    c = cor(c) if isinstance(c, str) else c
    return img * (1 - m) + c * m


def brilho(img, x, y, raio, c, forca):
    d = np.hypot(X - x, Y - y)
    return pintar(img, np.exp(-(d / raio) ** 2) * forca, c)


def astro(img, x, y, raio, c):
    return pintar(img, (raio - np.hypot(X - x, Y - y)) * K + .5, c)


def estrelas(img, n, ate, semente):
    r = np.random.default_rng(semente)
    for _ in range(n):
        x, y = r.integers(2, 238), r.integers(2, ate)
        f = r.choice([.35, .55, 1], p=[.5, .35, .15]) * (1 - y / ate * .6)
        img = pintar(img, ((X >= x) & (X < x + 1) & (Y >= y) & (Y < y + 1)) * f, "#FFFFFF")
    return img


def serra(img, base, altura, escala, semente, c, neblina=None, forca=0):
    """Camada distante: só a silhueta, com neblina subindo do pé."""
    topo = base - altura * (.5 + .5 * ruido1(X[0], escala, semente))
    m = Y >= topo
    img = pintar(img, m, c)
    if neblina:
        img = pintar(img, m * np.clip((Y - topo) / (altura * 1.5), 0, 1) * forca, neblina)
    return img


def montanha(img, picos, semente, neve_luz, neve_sombra, rocha_luz, rocha_sombra, linha_neve,
             neblina=None, pe=112, forca=.8, sol=-1):
    """Picos (x, y, inclinação) com um lado na luz e outro na sombra. sol: -1 à esquerda, 1 à direita."""
    # Do último pico para o primeiro: cada um cobre o de trás, sem emenda reta entre eles.
    x, tudo = X[0], np.zeros_like(X, bool)
    corte = linha_neve + ruido2(X, Y * .5, 10, semente + 60, 4) * 26 + ruido1(X, 5, semente + 70, 3) * 3
    neve = np.clip((corte - Y) * 1.2 + .5, 0, 1)[..., None]
    for i, (px, py, inc) in reversed(list(enumerate(picos))):
        r = ruido1(x, 16, semente + i, 5) * 2.6
        topo = py + inc * np.abs(x - px) + r * (1 - np.exp(-((x - px) / 5) ** 2))   # a ponta fica limpa
        m, d = Y >= topo, Y - py
        espinha = px + ruido1(Y[:, 0], 13, semente + 10 + i, 4)[:, None] * np.clip(d / 7, 0, 4.5)
        # contrafortes: cristas que descem em diagonal dos dois lados da espinha
        s = np.sign(X - espinha)
        u = np.abs(X - espinha) - d * .42 / max(inc, .3)
        crista = ruido2(u, d * .35 + s * 90, 9, semente + 30 + i, 3)
        luz = np.where(s == sol, .82, .12) + crista * 1.15 * np.clip(d / 14, 0, 1)
        luz = np.clip((luz - .5) * 5 + .5, 0, 1)[..., None]
        c = (cor(neve_luz) * luz + cor(neve_sombra) * (1 - luz)) * neve + \
            (cor(rocha_luz) * luz + cor(rocha_sombra) * (1 - luz)) * (1 - neve)
        img, tudo = pintar(img, m, c), tudo | m
    m = tudo
    if neblina:
        img = pintar(img, m * np.clip((Y - (pe - 42)) / 42, 0, 1) ** 1.5 * forca, neblina)
    return img


def pinheiros(img, base, alt, passo, semente, c, onda=5):
    r = np.random.default_rng(semente)
    chao = base + ruido1(X[0], 60, semente, 3) * onda
    m = Y >= chao
    x = -4.0
    while x < 244:
        h = alt * r.uniform(.55, 1.15)
        y0 = chao[int(np.clip(x * K, 0, L - 1))] + 1 - h
        d = Y - y0
        dente = (d / h * 4) % 1                       # 4 andares de galhos
        larg = h * .24 * (d / h) * (.72 + .45 * dente) + .25
        m |= (d >= 0) & (d <= h + 3) & (np.abs(X - x) <= larg)
        x += passo * r.uniform(.6, 1.5)
    return pintar(img, m, c)


def faixa_neblina(img, y, alt, c, forca, semente):
    n = .6 + .5 * ruido2(X * .35, Y * 1.6, 16, semente, 3)
    return pintar(img, np.exp(-((Y - y) / alt) ** 2) * forca * n, c)


def lago(img, y0, tinta, forca, semente):
    """Espelha o que está acima de y0, com ondinhas, e puxa para a cor da água."""
    j0, saida = int(y0 * K), img.copy()
    for j in range(j0, A):
        d = j - j0
        o = int(j0 - 1 - d * 1.25)
        onda = int(round(np.sin(d / K * 2.4 + np.sin(d / K * .7) * 2) * min(d / K / 9, 1.6) * K * .8))
        saida[j] = np.roll(img[max(o, 0)], onda, 0)
    f = np.clip((Y - y0) / 45, 0, 1) * .35 + forca
    saida = pintar(saida, (Y >= y0) * f, tinta)
    return pintar(saida, ((Y >= y0) & (Y < y0 + 1)) * .3, "#7FD0C8")


# --- os seis ---------------------------------------------------------------------------
def alvorada():
    i = ceu((0, "#2B3A63"), (35, "#6F5F8C"), (62, "#D98A97"), (85, "#F6C2A0"))
    i = faixa_neblina(i, 30, 5, "#E79AA6", .5, 5)
    i = faixa_neblina(i, 46, 4, "#FFC9B0", .5, 8)
    i = serra(i, 84, 20, 40, 3, "#8C7396", "#D69AA2", .6)
    i = montanha(i, [(128, 33, .78), (64, 58, .7), (196, 55, .62), (18, 70, .5), (236, 68, .6)], 4,
                 "#FFC2B5", "#7F6C98", "#A5606A", "#43385C", 92, "#5A4A70", 118, .7)
    i = pinheiros(i, 112, 15, 5, 7, "#2A2742")
    return pinheiros(i, 124, 20, 7, 9, "#1A1A2E")


def dia():
    i = ceu((0, "#7CC4EA"), (45, "#B9E2F5"), (90, "#EAF7FC"))
    for x, y, r in ((40, 30, 10), (52, 27, 12), (66, 31, 9), (186, 40, 8), (197, 38, 10), (209, 41, 7)):
        i = pintar(i, np.clip((r - np.hypot((X - x) * .8, (Y - y) * 1.7)) / 3, 0, 1) * (Y < y + 4) * .85, "#FFFFFF")
    i = serra(i, 88, 24, 46, 12, "#A9CFE3", "#E2F2F9", .8)
    i = montanha(i, [(92, 36, .72), (158, 50, .7), (30, 62, .6), (218, 60, .6)], 21,
                 "#FFFFFF", "#A5C6DF", "#8FA9BC", "#5F7F99", 88, "#D5EAF2", 112, .85)
    i = serra(i, 116, 16, 70, 31, "#8CC08C", "#A9D3A0", .6)
    return serra(i, 134, 20, 90, 35, "#6FAE78", "#8CC28A", .7)


def dourado():
    i = ceu((0, "#5B2A4E"), (28, "#B5424C"), (55, "#F0803C"), (80, "#FFC65C"))
    i = brilho(i, 150, 62, 46, "#FFE9A0", .8)
    i = astro(i, 150, 60, 11, "#FFF6D2")
    i = serra(i, 82, 20, 52, 41, "#DD7A44", "#F6A95A", .5)
    i = montanha(i, [(74, 41, .7), (118, 60, .62), (24, 61, .55), (214, 58, .5)], 46,
                 "#F9A85A", "#8E3B45", "#E07A45", "#7A3040", 78, "#C85F42", 112, .55, sol=1)
    i = serra(i, 113, 22, 40, 43, "#7C3142", "#A8483F", .5)
    i = serra(i, 124, 22, 46, 44, "#4C2038", "#6A2A3C", .4)
    return pinheiros(i, 128, 16, 6, 45, "#260F22")


def noite():
    i = ceu((0, "#050B1F"), (50, "#10234A"), (90, "#27497A"))
    via = np.exp(-((Y - 52 + (X - 60) * .32) / 13) ** 2) * (.45 + .6 * ruido2(X, Y, 22, 51))
    i = pintar(i, via * .55, "#6C86C6")
    i = estrelas(i, 130, 82, 52)
    i = brilho(i, 48, 36, 24, "#9DB9E8", .45)
    i = astro(i, 48, 36, 8, "#F4F1DE")
    for x, y, r in ((45, 34, 1.8), (51, 38, 1.4), (47, 40, 1)):
        i = pintar(i, np.clip(r - np.hypot(X - x, Y - y) + .3, 0, 1) * .5, "#CFCBB4")
    i = serra(i, 92, 20, 40, 53, "#1B3560", "#2F548A", .5)
    i = montanha(i, [(164, 40, .74), (108, 60, .66), (224, 57, .6), (40, 70, .5)], 54,
                 "#C3D5F2", "#3E5C92", "#33507F", "#142849", 90, "#1A3158", 116, .75)
    i = pinheiros(i, 114, 14, 5, 55, "#0C1A33")
    return pinheiros(i, 126, 18, 7, 56, "#060E1F")


def nevoa():
    i = ceu((0, "#8FB8B4"), (40, "#BFD8CF"), (80, "#E4EDE2"))
    i = brilho(i, 70, 34, 34, "#FFF8E0", .7)
    i = serra(i, 70, 28, 44, 61, "#93B8B2", "#DCE9DF", .8)
    i = serra(i, 88, 32, 50, 68, "#5F9490", "#D3E3D9", .9)
    i = faixa_neblina(i, 76, 6, "#EEF4EC", .8, 63)
    i = pinheiros(i, 87, 15, 4.5, 64, "#34696A", 5)
    i = faixa_neblina(i, 101, 5, "#6F9E9A", .5, 65)
    i = pinheiros(i, 113, 18, 6, 66, "#1F4E50", 6)
    i = faixa_neblina(i, 118, 5, "#8FB3AC", .45, 67)
    return pinheiros(i, 128, 22, 8, 69, "#0E2F33", 4)


def aurora():
    i = ceu((0, "#07132B"), (45, "#0D2C48"), (80, "#175064"))
    i = estrelas(i, 80, 60, 71)
    for dy, c, f, s in ((30, "#2FE0A0", .95, 72), (20, "#0FCBFF", .55, 73), (41, "#7CF2B0", .6, 74)):
        borda = dy + 10 * np.sin(X / 34 + s) + ruido1(X, 30, s, 3) * 5
        d = borda - Y
        raios = .65 + .5 * ruido1(X, 5, s + 9, 3)
        i = pintar(i, np.where(d > 0, np.exp(-d / 13), np.exp(d / 2.2)) * raios * f, c)
    i = serra(i, 84, 18, 42, 75, "#12384E", "#1F6070", .5)
    i = montanha(i, [(84, 41, .72), (150, 53, .66), (22, 62, .55), (212, 56, .62)], 78,
                 "#BFEBE2", "#2F6A80", "#2A5B6C", "#0E2C40", 84, "#134052", 100, .5)
    i = pinheiros(i, 96, 7, 3.2, 77, "#08202E", 1.2)
    return lago(i, 99, "#0A2B3D", .3, 78)


CENAS = [("alvorada", alvorada), ("dia", dia), ("dourado", dourado), ("noite", noite), ("nevoa", nevoa), ("aurora", aurora)]


def finalizar(img):
    """Reduz para 240x135 e arredonda para RGB565 com pontilhado ordenado (Bayer 4x4)."""
    v = np.clip(img, 0, 255).reshape(135, K, 240, K, 3).mean((1, 3))
    bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 - .47
    t = np.tile(bayer, (34, 60))[:135, :240, None]
    passo = np.array([255 / 31, 255 / 63, 255 / 31])
    v = np.clip(np.round(v / passo + t * .8), 0, [31, 63, 31]) * passo
    return Image.fromarray(np.round(v).astype(np.uint8))


def gerar(nome, pasta):
    arq = pasta / f"{nome}.png"
    finalizar(dict(CENAS)[nome]()).save(arq)
    return arq


def main():
    pasta = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / "img/wallpaper/mountain"
    pasta.mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor() as ex:
        for arq in ex.map(gerar, [n for n, _ in CENAS], [pasta] * len(CENAS)):
            print(arq)


if __name__ == "__main__":
    main()

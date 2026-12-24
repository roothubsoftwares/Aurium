"""Os papéis de parede da Loja, por tema, desenhados por código (240x135): nuvens, mar, floresta,
deserto e espaço, 6 de cada. As montanhas ficam em gerar_montanhas.py, de onde vêm as peças.

    python tools/gerar_papeis.py <pasta de saída> [id ...]      ex.: D:/AuriumStore/papeis

São obra do projeto: nada vem de fotos nem de bancos de imagens. Vão só para o catálogo da Loja,
nunca para o firmware. A barra (em cima) e o dock (embaixo) ficam em áreas calmas.
"""
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from gerar_montanhas import (A, K, L, X, Y, astro, brilho, ceu, cor, estrelas, faixa_neblina, finalizar, lago, montanha,
                             pinheiros, pintar, ruido1, ruido2, serra)


# --- peças ------------------------------------------------------------------------------
def poligono(img, pontos, c, f=1):
    from PIL import Image, ImageDraw
    m = Image.new("L", (L, A), 0)
    ImageDraw.Draw(m).polygon([(x * K, y * K) for x, y in pontos], fill=255)
    return pintar(img, np.asarray(m) / 255 * f, c)


def elipse(img, x, y, rx, ry, c, f=1):
    d = np.hypot((X - x) / rx, (Y - y) / ry)
    return pintar(img, ((1 - d) * min(rx, ry) * K + .5).clip(0, 1) * f, c)


def tufos(img, lista, luz, sombra, sol=(-.45, -.8), borda=.9, todo=None):
    """Bolas de nuvem (x, y, raio), da primeira para a última, com a luz vindo de 'sol'.
    todo: (x, y, meia largura, meia altura) da nuvem inteira; a luz é mais dela que de cada bola."""
    luz, sombra = cor(luz), cor(sombra)
    for x, y, r in lista:
        x0, x1, y0, y1 = (int(np.clip(v * K, 0, m)) for v, m in ((x - r - 1, L), (x + r + 1, L), (y - r - 1, A), (y + r + 1, A)))
        if x1 <= x0 or y1 <= y0:
            continue
        j = np.s_[y0:y1, x0:x1]
        dx, dy = (X[j] - x) / r, (Y[j] - y) / r
        d = np.hypot(dx, dy)
        t = .52 + .62 * (dx * sol[0] + dy * sol[1])
        if todo:
            g = .5 + .5 * ((X[j] - todo[0]) / todo[2] * sol[0] + (Y[j] - todo[1]) / todo[3] * sol[1])
            t = g * .8 + (dx * sol[0] + dy * sol[1]) * .2 + .08
        t = np.clip(t, 0, 1)[..., None]
        m = (np.clip((1 - d) * r * borda, 0, 1))[..., None]
        img[j] = img[j] * (1 - m) + (sombra + (luz - sombra) * t) * m
    return img


def cumulo(img, cx, base, larg, alt, semente, luz, sombra, sol=(-.45, -.8)):
    """Uma nuvem de base reta e topo em bolas."""
    r = np.random.default_rng(semente)
    lista = []
    for _ in range(int(larg * 1.5)):
        u = r.normal(0, .36)
        if abs(u) > 1:
            continue
        teto = alt * (1 - u * u) ** 1.1
        h = r.uniform(0, 1) ** .7 * teto
        q = max(2, (alt * .34) * (1 - .55 * h / alt) * r.uniform(.6, 1.1))
        lista.append((cx + u * larg / 2, base - h, q))
    lista.sort(key=lambda p: p[1])
    antes = img.copy()
    img = tufos(img, lista, luz, sombra, sol, 1.4, (cx, base - alt * .5, larg * .5, alt * .62))
    corte = np.clip((Y - base - ruido1(X, 9, semente, 3) * 1.2) / 2.5, 0, 1)
    return pintar(img, corte, antes)


def tapete(img, y, passo, raio, semente, luz, sombra, sol=(-.45, -.8), onda=3):
    """Uma camada de nuvens vista de cima: enche tudo de y para baixo."""
    r = np.random.default_rng(semente)
    chao = y + ruido1(X[0], 45, semente, 3) * onda
    img = pintar(img, Y > chao[None] + raio * .3, sombra)
    lista = []
    x = -raio
    while x < 240 + raio:
        q = raio * r.uniform(.55, 1.25)
        lista.append((x, chao[int(np.clip(x * K, 0, L - 1))] + r.uniform(-.2, .35) * raio, q))
        x += passo * r.uniform(.6, 1.3)
    r.shuffle(lista)
    img = tufos(img, lista, luz, sombra, sol, .6, (120, y + raio * .1, 400, raio * 1.1))
    return pintar(img, np.clip((Y - chao[None] - raio * .3) / (raio * 1.2), 0, 1), sombra)


def mar(img, y0, longe, perto, semente, reflexo=None, x=120, larg=16, cor_onda="#FFFFFF", forca=.25):
    p = np.clip((Y - y0) / (135 - y0), 0, 1)
    agua = cor(longe) * (1 - p[..., None]) + cor(perto) * p[..., None]
    v = np.log1p(np.maximum(Y - y0, 0) / 5) * 9     # as ondas crescem para perto, sem entortar
    n = ruido2(X / 11, v * 1.5, 1.1, semente, 3)
    m = Y >= y0
    img = pintar(img, m, agua)
    img = pintar(img, m * np.clip(n * 2.4 - .55, 0, 1) * forca, cor_onda)
    if reflexo:
        faixa = np.exp(-((X - x) / (larg * (.45 + p * 1.5))) ** 2)
        n = ruido2(X / 13, v * 2, 1, semente + 5, 2)
        img = pintar(img, m * faixa * np.clip(n * 3 + .55, 0, 1) * .9, reflexo)
    return img


def dunas(img, base, alt, escala, semente, luz, sombra, sol=-1):
    """Uma duna com as cristas marcadas: um lado na luz, o outro na sombra, com a divisa ondulada."""
    g = np.exp(-np.linspace(-2.2, 2.2, int(escala * K * .45)) ** 2)
    x = np.arange(-120, 360, 1 / K)
    f = np.convolve(ruido1(x, escala, semente, 1), g / g.sum(), "same")
    crista = (np.sin(Y / 9 + semente) * 5 + np.sin(Y / 21 + semente * 2) * 9) * np.clip((Y - base + alt) / 30, 0, 1)
    topo = base - alt * np.interp(X[0], x, f)
    t = np.clip(.5 + np.interp(X + crista, x, np.gradient(f) * K) * alt * 5 * -sol, 0, 1)[..., None]
    rug = ruido2(X * .25, Y * 1.6, 2.2, semente + 9, 2) * .05
    c = cor(sombra) * (1 - t) + cor(luz) * t
    return pintar(img, (Y - topo[None]) * 1.5, np.clip(c * (1 + rug[..., None]), 0, 255))


def tronco(img, x, larg, c, semente, luz=None, y0=0, y1=135):
    e = x + ruido1(Y, 40, semente, 3) * larg * .18
    m = ((larg / 2 - np.abs(X - e)) * 2).clip(0, 1) * (Y >= y0) * (Y <= y1)
    img = pintar(img, m, c)
    if luz:
        img = pintar(img, m * np.clip((e - X) / larg * 2, 0, 1) * .8, luz)
    return img


def copa(img, x, y, r, semente, luz, sombra, n=40, sol=(-.45, -.8)):
    g = np.random.default_rng(semente)
    pts = []
    for _ in range(n):
        a, d = g.uniform(0, 6.28), g.uniform(0, 1) ** .6 * r
        pts.append((x + np.cos(a) * d, y + np.sin(a) * d * .75, r * g.uniform(.2, .36)))
    pts.sort(key=lambda p: -p[1])
    return tufos(img, pts, luz, sombra, sol, 2)


def palmeira(img, x, y, h, inclina, c, folha, raio=17):
    t = np.clip((y - Y) / h, 0, 1)
    e = x + inclina * t ** 1.7
    img = pintar(img, ((1.6 - .7 * t - np.abs(X - e)) * 3).clip(0, 1) * (Y <= y) * (Y >= y - h), c)
    cx, cy = x + inclina, y - h
    for ang, q in ((-2.95, 1), (-2.5, .95), (-2.0, .8), (-1.2, .8), (-.7, .95), (-.2, 1), (.25, .75), (2.85, .75)):
        a, b = [], []
        for s in np.linspace(0, 1, 14):
            px, py = cx + np.cos(ang) * raio * q * s, cy + np.sin(ang) * raio * q * s * .75 + 11 * s * s
            g = 2.9 * np.sin(np.pi * min(s * .92 + .08, 1)) ** .7
            a.append((px, py - g * .35)); b.append((px, py + g))
        img = poligono(img, a + b[::-1], folha)
    return img


def passaros(img, pts, c):
    for x, y, s in pts:
        for q in (-1, 1):
            img = poligono(img, [(x, y), (x + q * s, y - s * .55), (x + q * s * 1.9, y - s * .1), (x + q * s, y - s * .28), (x, y + s * .22)], c)
    return img


# --- nuvens -----------------------------------------------------------------------------
def algodao():
    i = ceu((0, "#3F9BE0"), (70, "#8CCBF2"), (135, "#D8F0FB"))
    i = cumulo(i, 200, 48, 60, 18, 3, "#FFFFFF", "#B9D9EE")
    i = cumulo(i, 30, 66, 74, 24, 5, "#FFFFFF", "#AFD2EA")
    i = cumulo(i, 134, 92, 130, 48, 8, "#FFFFFF", "#9FC6E4")
    return tapete(i, 126, 10, 13, 11, "#FFFFFF", "#BBD9EC")


def rosado():
    i = ceu((0, "#4A3B7C"), (45, "#B65F93"), (85, "#F59B87"), (135, "#FFD9A0"))
    i = cumulo(i, 44, 58, 90, 26, 14, "#FFC3B0", "#8A4A86", (.6, .55))
    i = cumulo(i, 176, 88, 140, 52, 16, "#FFD2B0", "#A5548A", (-.6, .4))
    return tapete(i, 124, 11, 14, 18, "#FFB79A", "#8C4C86", (0, -1))


def mar_de_nuvens():
    i = ceu((0, "#3C6FB4"), (40, "#8FB4DA"), (66, "#FFE2B0"), (80, "#FFF0D0"))
    i = brilho(i, 74, 62, 40, "#FFF6D8", .9)
    i = astro(i, 74, 60, 7, "#FFFFFF")
    i = montanha(i, [(178, 48, .8), (152, 62, .8)], 33, "#FFE9D8", "#8E9CC4", "#A58CA0", "#54608C", 76, "#E8D4D8", 92, .6)
    for y, p, r, s, a, b in ((78, 5, 5, 21, "#FFF1DC", "#D9BCC8"), (88, 7, 8, 22, "#FFECDC", "#C5AEC8"),
                             (102, 10, 12, 23, "#FFE6DA", "#A79CC4"), (122, 14, 17, 24, "#F6DCDD", "#8288B8")):
        i = tapete(i, y, p, r, s, a, b, (-.5, -.8))
    return i


def tempestade():
    i = ceu((0, "#141A2B"), (60, "#33405C"), (100, "#6A7690"), (135, "#20283A"))
    i = brilho(i, 150, 62, 46, "#C9D6FF", .55)
    raio = [(150, 46), (143, 62), (149, 63), (139, 82), (146, 83), (134, 106), (155, 78), (148, 77), (158, 60), (152, 59), (158, 46)]
    i = poligono(i, raio, "#F6F4FF")
    i = tufos(i, [(x, 30 + 8 * np.sin(x / 19) + (x * 7 % 11), 15 + x % 7) for x in range(-10, 260, 7)], "#59647F", "#1D2436", (.2, .8))
    i = tufos(i, [(x, 10 + (x * 5 % 9), 18) for x in range(-10, 260, 9)], "#333E57", "#161C2C", (.1, .9))
    i = serra(i, 112, 8, 40, 41, "#141B2A")
    chuva = (np.sin((X * 1.0 + Y * .35) * 2.1 + ruido1(X, 7, 4) * 5) > .93) * (Y > 44) * .16
    i = pintar(i, chuva, "#C9D6FF")
    return serra(i, 126, 10, 60, 43, "#0B101B")


def luar():
    i = ceu((0, "#070D24"), (70, "#1B2E5E"), (135, "#3A5690"))
    i = estrelas(i, 110, 90, 31)
    i = brilho(i, 164, 44, 44, "#A9C2F2", .6)
    i = astro(i, 164, 44, 15, "#F7F3DC")
    for x, y, r in ((159, 40, 3.4), (170, 48, 2.6), (167, 37, 1.8), (158, 50, 1.6)):
        i = elipse(i, x, y, r, r, "#DDD8BE", .6)
    i = cumulo(i, 190, 66, 84, 16, 34, "#C6D5F5", "#3A5088", (-.3, -.8))
    i = cumulo(i, 54, 84, 110, 30, 35, "#8FA8DC", "#24386E", (.7, -.6))
    i = tapete(i, 106, 9, 12, 36, "#8AA2D6", "#2A3F78", (.3, -.9))
    return tapete(i, 125, 12, 15, 37, "#5F79B4", "#1A2A58", (.3, -.9))


def baloes():
    i = ceu((0, "#5AA7DE"), (60, "#B5DDF0"), (100, "#FFE6C4"))
    i = cumulo(i, 60, 74, 90, 20, 51, "#FFFFFF", "#C9DCEB")
    i = cumulo(i, 206, 92, 90, 22, 52, "#FFFFFF", "#D3DCE4")

    def balao(img, x, y, r, a, b):
        for q in (-1, 1):
            img = poligono(img, [(x + q * r * .42, y + r * .9), (x + q * r * .42 + .5, y + r * .9), (x + q * r * .2 + .3, y + r * 1.55), (x + q * r * .2 - .2, y + r * 1.55)], "#5A4634")
        d = np.hypot(X - x, (Y - y) * np.where(Y > y, .82, 1))
        m = ((r - d) * K + .5).clip(0, 1) * (Y < y + r * 1.02)
        u = np.arcsin(np.clip((X - x) / np.maximum(np.sqrt(np.maximum(r * r - ((Y - y) * np.where(Y > y, .82, 1)) ** 2, .1)), .1), -1, 1))
        gomo = (np.floor((u + 1.571) / 3.1416 * 7).astype(int) % 2)[..., None]
        c = cor(a) * gomo + cor(b) * (1 - gomo)
        c = c * np.clip(1.08 - .42 * ((X - x) / r + .3), .55, 1.12)[..., None]
        img = pintar(img, m, np.clip(c, 0, 255))
        return poligono(img, [(x - r * .24, y + r * 1.5), (x + r * .24, y + r * 1.5), (x + r * .2, y + r * 1.85), (x - r * .2, y + r * 1.85)], "#7A4E2C")
    i = balao(i, 184, 42, 7, "#F4A93B", "#C94F3D")
    i = balao(i, 34, 40, 9, "#4FB0A8", "#F7E3B0")
    i = balao(i, 112, 45, 19, "#E3463F", "#FFD166")
    i = serra(i, 116, 14, 60, 54, "#9CC49A", "#D9E6C8", .7)
    return serra(i, 130, 14, 70, 56, "#6FA67A", "#8FBE8C", .6)


# --- mar --------------------------------------------------------------------------------
def praia():
    i = ceu((0, "#39A7E0"), (60, "#BDE8F6"))
    i = cumulo(i, 176, 52, 70, 15, 61, "#FFFFFF", "#CFE6F2")
    i = cumulo(i, 96, 57, 40, 9, 62, "#FFFFFF", "#D6EAF4")
    i = mar(i, 60, "#1F8FC4", "#54D6CC", 63)
    borda = 101 + (240 - X) * .09 + ruido1(X, 40, 65, 3) * 2.5 - np.clip(80 - X, 0, 80) * .12
    i = pintar(i, np.clip((Y - borda + 9) / 9, 0, 1) * .55, "#A8F0E0")
    i = pintar(i, (Y - borda) * 1.4, "#FFFFFF")
    i = pintar(i, (Y - borda - 2.6) * .8, "#D9BE8C")
    i = pintar(i, (Y - borda - 5) * .4, "#F3DDAE")
    i = palmeira(i, 22, 122, 66, 22, "#7A5636", "#1F7A4A", 25)
    return palmeira(i, 10, 126, 46, 12, "#6B4A2E", "#2B9158", 20)


def poente():
    i = ceu((0, "#3A2A5C"), (28, "#94406E"), (52, "#EE7A4C"), (72, "#FFD07A"))
    for y, s in ((22, 71), (34, 72), (47, 73)):
        i = faixa_neblina(i, y, 2.5, "#FFB38A", .75, s)
    i = brilho(i, 120, 68, 42, "#FFEFB0", .8)
    i = astro(i, 120, 64, 13, "#FFF7D6")
    i = mar(i, 72, "#D9704E", "#3A2350", 74, "#FFE3A0", 120, 15, "#FFB98A", .3)
    i = passaros(i, ((62, 40, 5), (76, 34, 4), (50, 32, 3.4)), "#3A2142")
    return i


def farol():
    i = ceu((0, "#0A1433"), (50, "#22396E"), (84, "#5A6FA4"))
    i = estrelas(i, 90, 70, 81)
    dx, dy = X - 176, Y - 37
    for a, ab in ((np.pi - .06, .12), (.1, .12)):
        d = np.abs(np.angle(np.exp(1j * (np.arctan2(dy, dx) - a))))
        i = pintar(i, np.clip(1 - d / ab, 0, 1) * np.clip(1 - np.hypot(dx, dy) / 190, 0, 1) * .75, "#FFEFB0")
    i = mar(i, 84, "#2F4B86", "#0A1433", 82, "#FFE9A8", 150, 12, "#8FA8DC", .25)
    topo = 134 - 44 * np.exp(-((X - 186) / 40) ** 2) + ruido1(X, 9, 83, 4) * 2.4
    i = pintar(i, (Y - topo) * 2, "#141A30")
    i = pintar(i, np.clip(1 - (Y - topo) / 5, 0, 1) * (Y > topo) * (X < 184) * .5, "#4A5784")
    for k in range(5):
        y0, y1 = 44 + k * 10, 54 + k * 10
        w = lambda y: 4.2 + (y - 44) * .055
        i = poligono(i, [(176 - w(y0), y0), (176 + w(y0), y0), (176 + w(y1), y1), (176 - w(y1), y1)], ("#F2EFE6", "#D2433E")[k % 2])
        i = poligono(i, [(177.5, y0), (176 + w(y0), y0), (176 + w(y1), y1), (177.5, y1)], "#1A2040", .3)
    i = poligono(i, [(170, 42), (182, 42), (182, 44.5), (170, 44.5)], "#2A3050")
    i = poligono(i, [(172.5, 33), (179.5, 33), (179.5, 42), (172.5, 42)], "#FFF3B8")
    i = poligono(i, [(171, 33), (176, 27), (181, 33)], "#B5332F")
    return brilho(i, 176, 37, 11, "#FFF6C8", .7)


def veleiro():
    i = ceu((0, "#6FBFE6"), (45, "#CDEBF3"), (70, "#FFF1D2"))
    i = cumulo(i, 60, 58, 80, 14, 91, "#FFFFFF", "#D6E6EC")
    i = serra(i, 72, 12, 34, 92, "#8FB9C8", "#D6E8EA", .5)
    i = mar(i, 72, "#4AA3C4", "#1D5F8E", 93, "#FFFFFF", 152, 9, "#E6FAFF", .32)
    i = poligono(i, [(151, 22), (151, 82), (124, 82)], "#FFFFFF")
    i = poligono(i, [(151, 22), (151, 82), (142, 82)], "#D8E4EC")
    i = poligono(i, [(154, 28), (154, 82), (178, 82)], "#F0654A")
    i = poligono(i, [(154, 28), (154, 82), (161, 82)], "#C94A38")
    i = poligono(i, [(152, 18), (153.4, 18), (153.4, 86), (152, 86)], "#5A4030")
    i = poligono(i, [(122, 85), (184, 85), (174, 95), (131, 95)], "#7C3F2A")
    i = poligono(i, [(122, 85), (184, 85), (182, 87.5), (124.5, 87.5)], "#F6E7C8")
    i = elipse(i, 152, 96, 30, 2.2, "#FFFFFF", .7)
    return passaros(i, ((58, 34, 5), (76, 28, 3.6)), "#4B6B7C")


def onda():
    i = ceu((0, "#F6D9A8"), (70, "#FBEBCB"))
    i = astro(i, 190, 40, 14, "#E8604A")
    i = mar(i, 88, "#2F7FA6", "#174E7C", 101, None, 0, 0, "#CFEFF4", .3)
    ang = np.linspace(0, 1, 60)
    costa = [(-10 + 150 * t, 112 - 92 * np.sin(np.pi * .5 * t) ** 1.6) for t in ang]
    labio = [(140, 20), (152, 23), (163, 31), (169, 43), (164, 45), (158, 38), (148, 36), (136, 41)]
    dentro = [(136 - 34 * np.sin(np.pi * t * .52) + 34 * t * t, 41 + 66 * t) for t in np.linspace(0, 1, 30)]
    forma = costa + labio + dentro + [(150, 135), (-10, 135)]
    i = poligono(i, forma, "#1F6E9C")
    for k, c in ((.12, "#2F8DB8"), (.26, "#1A5C8C"), (.4, "#3FA3C6"), (.55, "#174E7C"), (.7, "#2F8DB8")):
        a = [(x + k * 34 * (y / 60), y + k * 58 + 3) for x, y in costa if x > -5]
        b = [(x, y + 5.5 * (1 - k * .5)) for x, y in a]
        m = poligono(np.zeros_like(i), forma, "#FFFFFF")[..., 0] / 255
        i = pintar(i, m * (poligono(np.zeros_like(i), a + b[::-1], "#FFFFFF")[..., 0] / 255), c)
    r = np.random.default_rng(103)
    espuma = [(x + r.normal(0, 1.5), y + r.normal(0, 1.5), r.uniform(1.8, 4.6)) for x, y in (costa[34:] + labio[:5]) for _ in range(2)]
    i = tufos(i, espuma, "#FFFFFF", "#BFE3EC", (-.3, -.9), 2)
    i = tufos(i, [(166 + r.normal(0, 9), 50 + abs(r.normal(0, 13)), r.uniform(.5, 1.5)) for _ in range(34)], "#FFFFFF", "#DDF1F4", (0, -1), 3)
    i = tufos(i, [(x, 112 + r.normal(0, 2.5), r.uniform(2, 5)) for x in np.arange(118, 200, 3)], "#FFFFFF", "#BFE3EC", (0, -1), 2)
    return pintar(i, np.clip((Y - 112) / 16, 0, 1) * .9, "#174E7C")


def fundo_do_mar():
    i = ceu((0, "#4FD0DA"), (45, "#1E8DB4"), (135, "#0A3560"))
    for x, w, s in ((40, 9, .35), (78, 14, .3), (118, 7, .22), (152, 16, .16), (200, 10, .05)):
        i = pintar(i, np.clip(1 - np.abs(X - x - (Y * s)) / (w * (.5 + Y / 110)), 0, 1) * np.clip(1 - Y / 105, 0, 1) * .4, "#D8FFF6")
    i = serra(i, 124, 30, 40, 111, "#12507E")
    i = serra(i, 132, 22, 30, 112, "#0C3C66")
    def peixe(img, x, y, s, c, lista, q=1):
        img = poligono(img, [(x - q * s * .8, y), (x - q * s * 1.7, y - s * .6), (x - q * s * 1.45, y), (x - q * s * 1.7, y + s * .6)], c)
        img = poligono(img, [(x - q * s * .3, y - s * .4), (x + q * s * .1, y - s * .95), (x + q * s * .45, y - s * .4)], c)
        img = elipse(img, x, y, s, s * .58, c)
        m = (np.abs(X - x - q * s * .15) < s * .13) * (np.hypot((X - x) / s, (Y - y) / (s * .58)) < 1)
        img = pintar(img, m, lista)
        img = elipse(img, x + q * s * .6, y - s * .12, s * .15, s * .15, "#FFFFFF")
        return elipse(img, x + q * s * .64, y - s * .12, s * .08, s * .08, "#10202C")
    for x, y in ((56, 40), (68, 46), (52, 52), (78, 38), (66, 57)):
        i = peixe(i, x, y, 4, "#BDEBF0", "#7CC6D6")
    i = peixe(i, 158, 52, 13, "#FF9A3C", "#FFFFFF", -1)
    i = peixe(i, 112, 78, 9, "#FFD84D", "#3C5AA8")
    r = np.random.default_rng(114)
    for x0, c, n in ((16, "#E2557A", 5), (206, "#F2784B", 6), (226, "#C2489A", 4), (34, "#8A5AC8", 3)):
        for k in range(n):
            h, d = r.uniform(18, 34), (k - n / 2) * 4.2
            e = x0 + d * np.clip((132 - Y) / h, 0, 1.2) + np.sin(Y / 4 + k) * .8
            i = pintar(i, ((1.7 - np.abs(X - e)) * 2).clip(0, 1) * (Y > 132 - h), c)
            i = elipse(i, x0 + d + np.sin((132 - h) / 4 + k) * .8, 132 - h, 2.3, 2.3, c)
    for _ in range(18):
        x, y, q = r.uniform(130, 200), r.uniform(8, 100), r.uniform(.7, 1.9)
        i = elipse(i, x, y, q, q, "#E8FFFF", .5)
    return pintar(i, (Y - 128 - ruido1(X, 40, 115, 3) * 2) * 1.2, "#C9B98A")


# --- floresta ---------------------------------------------------------------------------
def raios_de_sol():
    i = ceu((0, "#E9F2B8"), (60, "#BBD98A"), (135, "#4F7A3E"))
    i = brilho(i, 150, 22, 60, "#FFFDE0", .95)
    for c, n, w, s in (("#A3C07A", 13, 4, 1), ("#6E9455", 9, 7, 2), ("#3F6338", 6, 11, 3)):
        r = np.random.default_rng(120 + s)
        for k in range(n):
            i = tronco(i, (k + r.uniform(.15, .85)) * 240 / n, w * r.uniform(.7, 1.2), c, 121 + k * s)
        i = pinheiros(i, 104 + s * 7, 6 + s * 2, 4, 130 + s, c, 4)
    ang = np.arctan2(Y + 14, X - 156)
    f = np.clip(np.sin(ang * 23 + 1) * .7 + np.sin(ang * 41) * .5 - .1, 0, 1) * np.clip(1 - np.hypot(X - 156, Y + 14) / 170, 0, 1)
    i = pintar(i, f * .6, "#FFFBD0")
    for x, w in ((14, 19), (226, 22)):
        i = tronco(i, x, w, "#1E3524", 140 + x)
    return pinheiros(i, 125, 9, 3.4, 134, "#17301F", 4)


def outono():
    i = ceu((0, "#F9E3B4"), (90, "#F3C27A"))
    i = serra(i, 80, 26, 50, 141, "#E0A060", "#F6D49A", .6)
    r = np.random.default_rng(142)
    PAL = (("#F7B23B", "#B5601E"), ("#EE7A32", "#9A3A1C"), ("#D9452F", "#7C2420"), ("#FFD35A", "#C27A24"))
    for x in np.arange(-6, 250, 15):
        i = tronco(i, x, 1.8, "#7A4A2C", int(x + 20), None, 70, 100)
        i = copa(i, x + r.uniform(-3, 3), 68 + r.uniform(-6, 6), 13, int(x + 300), *PAL[r.integers(4)], 26)
    i = pintar(i, (Y - 97 - ruido1(X, 40, 143, 3) * 2), "#C9762E")
    for x, y, t, k in ((36, 48, 25, 0), (206, 44, 28, 1), (112, 60, 17, 2)):
        i = tronco(i, x, t * .22, "#5A3422", 150 + x, "#8A5A38", y, 112)
        i = copa(i, x, y, t, 160 + x, *PAL[(k + 1) % 4], 75)
    i = pintar(i, (Y - 110 - ruido1(X, 50, 144, 3) * 3), "#A3521F")
    for _ in range(150):
        x, y = r.uniform(0, 240), r.uniform(108, 135)
        i[int(y * K) % A:int(y * K + 4), int(x * K):int(x * K + 7)] = cor(PAL[r.integers(4)][0])
    for _ in range(22):
        x, y = r.uniform(0, 240), r.uniform(24, 104)
        i[int(y * K):int(y * K + 5), int(x * K):int(x * K + 6)] = cor(PAL[r.integers(4)][0])
    return i


def vaga_lumes():
    i = ceu((0, "#081A2B"), (70, "#12403F"), (135, "#061418"))
    i = estrelas(i, 60, 44, 151)
    i = brilho(i, 120, 84, 60, "#4FA08A", .55)
    i = pinheiros(i, 92, 38, 8, 152, "#0F3438", 4)
    i = faixa_neblina(i, 92, 7, "#5FB09A", .5, 153)
    i = pinheiros(i, 112, 50, 15, 154, "#0A2429", 4)
    i = pinheiros(i, 128, 16, 5, 155, "#04110F", 4)
    r = np.random.default_rng(156)
    for _ in range(30):
        x, y, q = r.uniform(8, 232), r.uniform(48, 112), r.uniform(.6, 1.2)
        i = brilho(i, x, y, 4.5 * q, "#D8F25A", .7)
        i = astro(i, x, y, .9 * q, "#FBFFC8")
    return i


def lago_da_mata():
    i = ceu((0, "#7FB6D8"), (45, "#CFE6E6"), (80, "#F6E9C9"))
    i = serra(i, 70, 30, 44, 161, "#7FA6B4", "#D9E6DF", .7)
    i = pinheiros(i, 80, 22, 5, 162, "#4C7F78", 3)
    i = faixa_neblina(i, 80, 4, "#E9F0E2", .7, 163)
    i = pinheiros(i, 87, 28, 7, 164, "#22534F", 1.5)
    i = lago(i, 89, "#2D6672", .25, 165)
    i = poligono(i, [(96, 109), (142, 109), (136, 115), (102, 115)], "#A9512F")
    i = poligono(i, [(96, 109), (142, 109), (141, 110.5), (97.5, 110.5)], "#E9B070")
    i = elipse(i, 119, 116, 24, 1.2, "#D8ECE8", .5)
    return i


def neve():
    i = ceu((0, "#9DB7D6"), (60, "#D5E1EE"), (110, "#F6F3F2"))
    i = brilho(i, 176, 44, 30, "#FFF6E4", .8)
    i = serra(i, 90, 26, 50, 171, "#B3C6DC", "#EDF2F6", .7)
    i = pinheiros(i, 98, 24, 6, 172, "#8AA4C0", 3)
    i = pintar(i, (Y - 98 - ruido1(X, 50, 173, 3) * 3), "#EAF0F6")
    def pinheiro(img, x, y, h):
        img = poligono(img, [(x - 1.5, y - 4), (x + 1.5, y - 4), (x + 1.5, y + 3), (x - 1.5, y + 3)], "#5A4438")
        for k in range(5):
            t, w = y - h + k * h * .17, h * (.1 + k * .058)
            b = t + h * .27
            img = poligono(img, [(x, t), (x + w, b), (x - w, b)], "#2E5A5C")
            img = poligono(img, [(x, t), (x + w, b), (x + w * .1, b - h * .05)], "#1F4448")
            img = poligono(img, [(x, t), (x + w * .62, t + h * .165), (x + w * .2, t + h * .13), (x - w * .15, t + h * .18), (x - w * .72, t + h * .19)], "#FFFFFF")
        return img
    for x, y, h in ((70, 103, 34), (152, 104, 30), (108, 107, 44), (212, 110, 56), (26, 112, 64)):
        i = pinheiro(i, x, y, h)
    i = pintar(i, (Y - 110 - ruido1(X, 60, 174, 3) * 3), "#FBFCFE")
    i = pintar(i, np.clip((Y - 114) / 26, 0, 1) * .5, "#C2D2E6")
    r = np.random.default_rng(175)
    for _ in range(110):
        i = elipse(i, r.uniform(0, 240), r.uniform(0, 118), *([r.choice([.55, .8, 1.2])] * 2), "#FFFFFF", .9)
    return i


def bambuzal():
    i = ceu((0, "#EAF6C6"), (70, "#B8DD8E"), (135, "#5C9A56"))
    i = brilho(i, 110, 40, 55, "#FFFFE6", .8)
    r = np.random.default_rng(181)
    for n, w, c, luz in ((22, 2.4, "#A5CD80", "#C6E3A0"), (13, 4.4, "#6FAE5A", "#A0D27C"), (7, 7.5, "#3B8446", "#7CBF62")):
        for k in range(n):
            x, inc = (k + r.uniform(.1, .9)) * 240 / n, r.normal(0, .03)
            e = x + (Y - 67) * inc
            m = ((w / 2 - np.abs(X - e)) * 3).clip(0, 1)
            i = pintar(i, m, c)
            i = pintar(i, m * np.clip((e - X) / w * 2.4, 0, 1), luz)
            no = (Y + r.uniform(0, 30)) % (w * 4.5 + 9)
            i = pintar(i, m * (no < .9), "#2B6338" if w > 3 else "#7FAE66")
            i = pintar(i, m * (no >= .9) * (no < 1.8), "#D8F0B0")
        for _ in range(n * 2):
            x, y, s, q = r.uniform(0, 240), r.uniform(0, 100), w * r.uniform(1.8, 3), r.choice([-1, 1])
            for a in (.15, .6, 1.05):
                dx, dy = q * np.cos(a) * s, np.sin(a) * s
                i = poligono(i, [(x, y), (x + dx * .5 - dy * .13, y + dy * .5 + dx * .13), (x + dx, y + dy), (x + dx * .5 + dy * .13, y + dy * .5 - dx * .13)], c)
    return i


# --- deserto ----------------------------------------------------------------------------
def dunas_douradas():
    i = ceu((0, "#5FA8D6"), (50, "#BFE0E6"), (80, "#FBE6BC"))
    i = astro(i, 60, 32, 8, "#FFF8DC")
    i = brilho(i, 60, 32, 26, "#FFF8DC", .5)
    for b, a, e, s, l, d in ((78, 9, 60, 191, "#F2CB8C", "#D9A468"), (92, 13, 70, 196, "#F0BB6C", "#C2813F"),
                             (112, 16, 90, 198, "#EDAE58", "#AE6A30"), (132, 12, 110, 203, "#E39F4A", "#9A5826")):
        i = dunas(i, b, a, e, s, l, d)
    return i


def canion():
    i = ceu((0, "#4A8FCB"), (60, "#BFE0EC"), (90, "#FBE3C4"))
    i = cumulo(i, 124, 36, 60, 9, 211, "#FFFFFF", "#DCE8EE")
    def mesa(img, x, y, w, base, s, luz, som):
        borda = ruido1(Y, 9, s, 3) * 2.2
        incl = np.clip((Y - y - (base - y) * .62) / (base - y), 0, 1) * w * .9
        d = w / 2 + incl - np.abs(X - x + borda)
        topo = y + ruido1(X, 12, s + 1, 3) * 1.2
        m = (d * 2).clip(0, 1) * ((Y - topo) * 2).clip(0, 1)
        t = np.clip((x - X) / w * 2.4 + .55 + ruido1(X, 5, s + 2, 3) * .35, 0, 1)[..., None]
        c = cor(som) * (1 - t) + cor(luz) * t
        c = c * (1 + .13 * np.sign(np.sin(Y * .75 + ruido1(X, 30, s, 2) * 1.2)))[..., None]
        return pintar(img, m, np.clip(c, 0, 255))
    i = mesa(i, 126, 62, 40, 98, 212, "#E3A07A", "#B57468")
    i = pintar(i, (Y - 92), "#E0A070")
    i = mesa(i, 56, 40, 46, 112, 214, "#E8824C", "#9A4632")
    i = mesa(i, 196, 34, 34, 114, 216, "#E8824C", "#93402F")
    i = mesa(i, 166, 56, 9, 112, 218, "#DE7844", "#93402F")
    i = pintar(i, (Y - 106 - ruido1(X, 40, 219, 3) * 2), "#D2703C")
    return pintar(i, (Y - 118 - ruido1(X, 50, 220, 3) * 3), "#A84C2C")


def cactos():
    i = ceu((0, "#3E2A66"), (40, "#B34A78"), (70, "#F98A5C"), (96, "#FFD58A"))
    i = brilho(i, 126, 82, 46, "#FFF0B8", .7)
    i = astro(i, 126, 78, 17, "#FFF4CC")
    i = serra(i, 98, 16, 30, 221, "#A14A64", "#E88468", .4)
    i = pintar(i, (Y - 100 - ruido1(X, 50, 222, 3) * 2), "#6E2F4C")
    def cacto(img, x, y, h, c="#2A1B3C"):
        w = h * .075
        def seg(img, x0, y0, x1, y1, r):
            t = np.clip(((X - x0) * (x1 - x0) + (Y - y0) * (y1 - y0)) / max((x1 - x0) ** 2 + (y1 - y0) ** 2, .01), 0, 1)
            return pintar(img, ((r - np.hypot(X - x0 - t * (x1 - x0), Y - y0 - t * (y1 - y0))) * K).clip(0, 1), c)
        img = seg(img, x, y, x, y - h, w)
        for q, a, b in ((-1, .38, .72), (1, .5, .88)):
            img = seg(img, x, y - h * a, x + q * h * .22, y - h * a, w * .75)
            img = seg(img, x + q * h * .22, y - h * a, x + q * h * .22, y - h * b, w * .75)
        return img
    i = cacto(i, 92, 104, 22, "#4C2448")
    i = cacto(i, 158, 105, 18, "#4C2448")
    i = cacto(i, 42, 116, 66)
    i = cacto(i, 206, 118, 52)
    return pintar(i, (Y - 114 - ruido1(X, 60, 223, 3) * 3), "#2A1B3C")


def oasis():
    i = ceu((0, "#4FA3D8"), (50, "#C6E6EC"), (76, "#FFEFCB"))
    i = dunas(i, 74, 10, 50, 231, "#F4D092", "#D6A364")
    i = dunas(i, 84, 7, 70, 236, "#F1C680", "#CE9450")
    i = pintar(i, (Y - 88), "#EFC27A")
    d = np.hypot((X - 128) / 78, (Y - 104) / 12) + ruido1(np.arctan2(Y - 104, X - 128) * 20, 9, 233, 3) * .05
    i = pintar(i, ((1.1 - d) * 26).clip(0, 1), "#7FA84E")
    p = np.clip((Y - 92) / 24, 0, 1)[..., None]
    i = pintar(i, ((1 - d) * 40).clip(0, 1), cor("#8FDCE0") * (1 - p) + cor("#2A93AE") * p)
    i = pintar(i, (d < .95) * np.clip(ruido2(X / 7, Y * 1.1, 1.6, 234, 2) * 3 - .9, 0, 1) * .6, "#FFFFFF")
    for x, y, h, q, r in ((62, 99, 44, -7, 17), (74, 97, 56, 8, 20), (190, 98, 50, -9, 19), (206, 101, 38, 7, 16)):
        i = palmeira(i, x, y, h, q, "#8A5E38", "#2F8A4A" if h > 45 else "#3FA056", r)
    r = np.random.default_rng(235)
    for _ in range(60):
        a = r.uniform(0, 6.28)
        x, y = 128 + np.cos(a) * 84, 104 + np.sin(a) * 13
        i = poligono(i, [(x - 1.6, y + 1), (x + r.uniform(-2, 2), y - r.uniform(3, 7)), (x + 1.6, y + 1)], "#4F8A3C")
    return i


def caravana():
    i = ceu((0, "#0B1030"), (55, "#2B2A66"), (90, "#8A4E86"))
    i = estrelas(i, 150, 84, 241)
    i = brilho(i, 188, 34, 26, "#C6C2F2", .45)
    i = pintar(astro(i, 188, 34, 10, "#F6EFD6"), (9.5 - np.hypot(X - 193, Y - 31)) * K + .5, i)
    i = dunas(i, 92, 9, 60, 242, "#7A4A84", "#43306A")
    chao = 104 + 5 * np.sin(X[0] / 38)
    i = pintar(i, (Y - chao[None]) * 2, "#241A4A")
    def camelo(img, x, s=1.0, c="#150F30"):
        y = chao[int(x * K)] - 11 * s
        img = elipse(img, x, y, 7.5 * s, 3.6 * s, c)
        img = elipse(img, x - .5 * s, y - 3.6 * s, 3.2 * s, 3.6 * s, c)
        for dx in (-5.5, -3.5, 3.6, 5.6):
            img = poligono(img, [(x + dx * s - .9 * s, y), (x + dx * s + .9 * s, y), (x + dx * s * 1.05 + .5 * s, y + 12 * s), (x + dx * s * 1.05 - .5 * s, y + 12 * s)], c)
        img = poligono(img, [(x - 6 * s, y - 1.5 * s), (x - 11.4 * s, y - 8 * s), (x - 9.8 * s, y - 8.6 * s), (x - 5 * s, y + 2.4 * s)], c)
        img = elipse(img, x - 12 * s, y - 8.4 * s, 2.6 * s, 1.4 * s, c)
        return poligono(img, [(x + 7 * s, y - 1 * s), (x + 9 * s, y + 5 * s), (x + 8 * s, y + 5 * s), (x + 6 * s, y + 1 * s)], c)
    for x in (66, 100, 134, 168):
        i = camelo(i, x, 1.05)
    return pintar(i, (Y - 116 - 6 * np.sin(X / 52 + 2)) * 2, "#150F30")


def lua_vermelha():
    i = ceu((0, "#2A0F24"), (50, "#7C2A34"), (95, "#E0733E"))
    i = estrelas(i, 50, 44, 251)
    i = brilho(i, 150, 56, 62, "#FFB060", .5)
    i = astro(i, 150, 56, 28, "#F7C27A")
    for x, y, r in ((140, 48, 6), (160, 62, 4.5), (155, 43, 3), (143, 66, 3.5), (165, 50, 2.4)):
        i = elipse(i, x, y, r, r * .9, "#E09A58", .6)
    for y, s in ((60, 252), (72, 253)):
        i = faixa_neblina(i, y, 2, "#C2503C", .7, s)
    i = dunas(i, 94, 10, 60, 254, "#C9582F", "#7A2C2C")
    i = dunas(i, 110, 12, 80, 255, "#9A3C2A", "#4C1C28")
    return dunas(i, 130, 10, 100, 256, "#5F2428", "#2C1020")


# --- espaço -----------------------------------------------------------------------------
def esfera(img, x, y, r, textura, luz=(-.6, -.5), ar=None):
    """Planeta: textura(u, v) devolve a cor; u e v seguem a curva da bola."""
    dx, dy = (X - x) / r, (Y - y) / r
    d2 = dx * dx + dy * dy
    z = np.sqrt(np.clip(1 - d2, 0, 1))
    if ar:
        d = np.sqrt(d2)
        img = pintar(img, np.where(d > .97, np.exp(-(d - .97) * r / 3.2), 0) * np.clip(.35 - dx * luz[0] * -1 + .4, .1, 1) * .8, ar)
    c = textura(np.arctan2(dx, z + .001) * r, np.arcsin(np.clip(dy, -1, 1)) * r)
    t = np.clip(dx * luz[0] + dy * luz[1] + z * .62, 0, 1) ** .8
    return pintar(img, ((1 - np.sqrt(d2)) * r * K + .5).clip(0, 1), np.clip(c * (.07 + 1.02 * t[..., None]), 0, 255))


def planeta_anel():
    i = ceu((0, "#0A0A24"), (135, "#23184A"))
    i = estrelas(i, 150, 300, 261)
    i = pintar(i, np.clip(ruido2(X, Y, 50, 262) - .05, 0, 1) * .55, "#7A3C96")
    def anel(img, frente):
        a = np.deg2rad(-17)
        u, v = (X - 134) * np.cos(a) + (Y - 60) * np.sin(a), -(X - 134) * np.sin(a) + (Y - 60) * np.cos(a)
        d = np.hypot(u, v / .26)
        m = ((d > 45) & (d < 78) & ~((d > 63) & (d < 66))) * ((v > 0) if frente else (v <= 0))
        t = (.75 + .25 * np.sin(d * 1.3))[..., None]
        return pintar(img, m * .9, cor("#F2D3A0") * t)
    def faixas(u, v):
        n = v * .97 - u * .26 + ruido2(u * .3, v, 9, 263, 3) * 3
        t = (.5 + .5 * np.sin(n * .42))[..., None]
        return cor("#F4C07E") * t + cor("#C9764E") * (1 - t)
    i = anel(i, False)
    i = esfera(i, 134, 60, 34, faixas)
    i = anel(i, True)
    return esfera(i, 40, 34, 8, lambda u, v: cor("#A8B4D8") * (1 + .25 * ruido2(u, v, 3, 264)[..., None]))


def nebulosa():
    i = ceu((0, "#070618"), (135, "#0E0B2A"))
    w = ruido2(X, Y, 60, 271, 3) * 40
    n1, n2 = ruido2(X + w, Y - w, 46, 272, 6), ruido2(X - w, Y + w, 38, 273, 6)
    c = np.exp(-(((X - 128) / 100) ** 2 + ((Y - 62) / 54) ** 2))
    i = pintar(i, np.clip(n1 * 1.6 + .55, 0, 1) * c * .95, "#8A2C8E")
    i = pintar(i, np.clip(n2 * 2 + .3, 0, 1) * c * .85, "#2B7FC4")
    i = pintar(i, np.clip(n1 * 2.4 - n2 - .1, 0, 1) * c * .85, "#F2688C")
    i = pintar(i, np.clip(n1 + n2 * 1.5 - .25, 0, 1) * c, "#FFD9B8")
    i = pintar(i, np.clip(-n1 * 2 - n2 - .35, 0, 1) * c * .8, "#0A0820")
    i = estrelas(i, 190, 300, 274)
    for x, y, r in ((92, 46, 2.4), (168, 72, 2), (140, 34, 1.5), (52, 84, 1.4), (206, 38, 1.7)):
        i = brilho(i, x, y, r * 3, "#DCEBFF", .8)
        for a, b in ((X - x, Y - y), (Y - y, X - x)):
            i = pintar(i, np.exp(-np.abs(a) * 2.6) * np.exp(-np.abs(b) / (r * 2.2)), "#FFFFFF")
    return i


def terra():
    i = ceu((0, "#020410"), (135, "#050A1E"))
    i = estrelas(i, 130, 300, 281)
    i = esfera(i, 40, 34, 9, lambda u, v: cor("#D6D3C8") * (1 + .3 * ruido2(u, v, 4, 282)[..., None]))
    def chao(u, v):
        n = ruido2(u + 70, v * 1.1, 40, 288, 6)[..., None]
        verde = (.5 + .5 * ruido2(u, v, 16, 284, 3))[..., None]
        c = np.where(n > .06, cor("#4E9A52") * verde + cor("#B79A5E") * (1 - verde), cor("#1C62B4") + (cor("#2F8FD0") - cor("#1C62B4")) * np.clip(n * 7 + 1, 0, 1))
        nuv = np.clip(ruido2(u * .7 + ruido2(u, v, 25, 285, 2) * 18, v * 1.6, 17, 286, 5) * 3.2 - .35, 0, 1)[..., None]
        return c * (1 - nuv) + 255 * nuv
    return esfera(i, 142, 172, 122, chao, (-.35, -.8), "#6FC0FF")


def crateras(u, v, r, n, semente, menor, maior):
    """Relevo de crateras numa bola de raio r: -1 a 1, claro de um lado da borda e escuro do outro."""
    g, h = np.random.default_rng(semente), np.zeros_like(u)
    for _ in range(n):
        q = menor * (maior / menor) ** (g.random() ** 2.2)
        cu, cv = g.uniform(-1.3, 1.3) * r, g.uniform(-1.3, 1.3) * r
        dx, dy = (u - cu) * np.cos(cv / r), v - cv
        d = np.hypot(dx, dy) / q
        lado = (dx * .75 + dy * .65) / (q * np.maximum(d, .2))   # a luz vem do alto, à esquerda
        h += lado * np.exp(-((d - .82) / .2) ** 2) * .8 - lado * np.exp(-((d - 1.12) / .16) ** 2) * .5 - (d < .75) * .16
    return np.clip(h, -1, 1)[..., None]


def marte():
    i = ceu((0, "#0A0710"), (135, "#1C0F1A"))
    i = estrelas(i, 150, 300, 291)
    def chao(u, v):
        w = ruido2(u, v, 30, 292, 3) * 14
        n = ruido2(u + w, v * 1.3 + w * .5, 26, 293, 6)[..., None]
        c = cor("#C9683C") + (cor("#EBA56E") - cor("#C9683C")) * np.clip(n * 2.2 + .35, 0, 1)
        c = c + (cor("#7A3A2A") - c) * np.clip(-n * 3.2 - .25, 0, 1) * .85
        # O grande cânion, quase no equador.
        m = np.exp(-((v - 4 - ruido1(u, 14, 294, 4) * 3.5) / (1.9 + .8 * ruido1(u, 6, 295, 2))) ** 2) * np.clip((34 - np.abs(u - 2)) / 12, 0, 1)
        c = c + (cor("#5C261E") - c) * m[..., None] * .85
        c = c * (1 + crateras(u, v, 50, 34, 296, 1.2, 5) * .28)
        polo = np.clip((-v - 58 + ruido1(u, 9, 297, 3) * 3) / 2.5, 0, 1)[..., None]
        return c + (cor("#FBF3EC") - c) * polo
    i = esfera(i, 126, 62, 46, chao, (-.62, -.5), "#F2A272")
    fobos = lambda u, v: cor("#B7A595") * (1 + .35 * ruido2(u, v, 2.4, 298)[..., None])
    return esfera(esfera(i, 206, 34, 5, fobos), 34, 78, 3, fobos)


def lua():
    i = ceu((0, "#04060F"), (135, "#0E1424"))
    i = estrelas(i, 170, 300, 311)
    i = brilho(i, 122, 62, 68, "#8FA6D6", .28)
    def chao(u, v):
        w = ruido2(u, v, 26, 312, 3) * 10
        n = ruido2(u + w + 40, v + w, 30, 317, 5)[..., None]
        c = cor("#DAD8D0") * (1 + .07 * ruido2(u, v, 5, 314, 4)[..., None])
        c = c + (cor("#8B8E98") - c) * np.clip(n * 4 - .1, 0, 1) * .8       # os mares
        c = c * (1 + crateras(u, v, 50, 95, 315, 1, 6) * .3)
        # Uma cratera nova, com os raios claros em volta.
        du, dv = u + 8, v - 36
        d, a = np.hypot(du, dv), np.arctan2(dv, du)
        raio = np.exp(-d / 17) * np.clip(ruido1(a * 12, 1.6, 316, 2) * 1.2 + .25, 0, 1) * (d > 3) + np.exp(-((d - 3) / 1.1) ** 2) * .8
        return c + (cor("#FFFFFF") - c) * np.clip(raio, 0, 1)[..., None] * .8
    return esfera(i, 122, 62, 47, chao, (-.5, -.45))


def galaxia():
    i = ceu((0, "#05061A"), (135, "#0B0A24"))
    a = np.deg2rad(-24)
    u, v = (X - 122) * np.cos(a) + (Y - 60) * np.sin(a), (-(X - 122) * np.sin(a) + (Y - 60) * np.cos(a)) / .42
    d, t = np.hypot(u, v), np.arctan2(v, u)
    braco = (.5 + .5 * np.cos(2 * (t - 3.1 * np.log(d + 4)))) ** 2.2
    n = ruido2(u, v, 9, 301, 5)
    queda = np.exp(-(d / 60) ** 2)
    i = pintar(i, queda * .5, "#3A3C92")
    i = pintar(i, np.clip(braco * (1 + n * 1.3) * queda, 0, 1), "#8FA8F6")
    i = pintar(i, np.clip(braco * (n * 3 - .4), 0, 1) * queda, "#F08CC8")
    i = pintar(i, np.exp(-(d / 17) ** 2), "#FFE6B8")
    i = pintar(i, np.exp(-(d / 7) ** 2), "#FFFFFF")
    r = np.random.default_rng(302)
    g = (r.random((135, 240)) > .955).repeat(K, 0).repeat(K, 1)
    i = pintar(i, g * braco * queda * .9, "#FFFFFF")
    return estrelas(i, 150, 300, 303)


TEMAS = {
    "nuvens": (algodao, rosado, mar_de_nuvens, luar, tempestade, baloes),
    "mar": (praia, poente, veleiro, onda, farol, fundo_do_mar),
    "floresta": (raios_de_sol, outono, lago_da_mata, neve, bambuzal, vaga_lumes),
    "deserto": (dunas_douradas, canion, cactos, oasis, caravana, lua_vermelha),
    "espaco": (planeta_anel, nebulosa, terra, lua, marte, galaxia),
}


def gerar(tema, k, pasta):
    f = TEMAS[tema][k]
    (pasta / tema).mkdir(parents=True, exist_ok=True)
    finalizar(f()).save(pasta / tema / f"{f.__name__}.png")
    return f.__name__


def main():
    pasta, so = Path(sys.argv[1]), sys.argv[2:]
    lista = [(t, k, pasta) for t, fs in TEMAS.items() for k, f in enumerate(fs) if not so or f.__name__ in so or t in so]
    with ProcessPoolExecutor(6) as ex:
        print(*ex.map(gerar, *zip(*lista)))


if __name__ == "__main__":
    main()

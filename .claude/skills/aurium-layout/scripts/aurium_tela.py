"""Prévias das telas do Aurium OS (240x135) no PC, sem o aparelho.

Usa as fontes, os ícones e os wallpapers do próprio projeto e copia as contas do firmware
(texto letra a letra como na VLWfont da M5GFX, seletor, barra superior, pop-up), para que uma
coordenada aprovada aqui valha igual no C++. Precisa só do Pillow.

    import sys; sys.path.insert(0, r"<raiz>/.claude/skills/aurium-layout/scripts")
    from aurium_tela import Tela, prancha

    def minha_tela(idioma="pt", escuro=False):
        t = Tela(escuro=escuro, idioma=idioma, nome=f"A {idioma}")
        t.janela("Configurações/Wi-Fi", apps=["config"], na_tela=0)
        t.lista([("launcher/wifi.svg", t.tr("Wi-Fi", "Wi-Fi", "Wi-Fi"), True)], foco=0)
        return t

    prancha([minha_tela(), minha_tela(escuro=True)], "saida.png")

Rodar este arquivo sozinho desenha as telas que já existem, para comparar com o aparelho:
    python aurium_tela.py saida.png
"""
from __future__ import annotations

import importlib.util
import re
import sys
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.dont_write_bytecode = True
if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8")

L, A = 240, 135
BARRA = 15


def _achar_raiz() -> Path:
    for p in Path(__file__).resolve().parents:
        if (p / "firmware" / "tools" / "gerar_recursos.py").exists():
            return p
    raise SystemExit("Não achei firmware/tools/gerar_recursos.py: a skill tem de estar dentro do projeto Aurium.")


RAIZ = _achar_raiz()
IMG = RAIZ / "img"
FONTES = RAIZ / "firmware" / "fontes"

# O conversor de SVG do firmware: o ícone da prévia sai com os mesmos pixels do aparelho.
_spec = importlib.util.spec_from_file_location("gerar_recursos", RAIZ / "firmware/tools/gerar_recursos.py")
_gr = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_gr)

# As fontes gravadas no firmware (texto::Fonte). Outra fonte ou tamanho custa flash.
_FONTE = {
    "R12": (12, "Regular"), "R14": (14, "Regular"), "R18": (18, "Medium"), "R22": (22, "Regular"),
    "R40": (40, "Medium"), "M12": (12, "Medium"), "M8": (8, "Medium"), "M34": (34, "Medium"),
    # Texto padrão nos três tamanhos (ui/estilo.h): título M14/M16/R18, informação M12/M14/M16, leitura R12/R14/R16.
    "M14": (14, "Medium"), "M16": (16, "Medium"), "R16": (16, "Regular"), "M26": (26, "Medium"),
    "P12": (12, "Poppins-Medium.ttf"), "U12": (12, "UbuntuMono-Regular.ttf"), "UB12": (12, "UbuntuMono-Bold.ttf"),
}
_SO_ALGARISMOS = {"R40", "M34", "M26"}
_CAPITAIS = {"R12": (3, 9), "R14": (3, 10), "R18": (4, 13), "R22": (5, 16), "M12": (3, 9),
             "M14": (3, 10), "M16": (4, 11), "R16": (4, 11)}  # seletor.cpp


def rgb(c) -> tuple[int, int, int]:
    """'#RRGGBB' ou tupla, já arredondada para o RGB565 da tela."""
    if isinstance(c, str):
        c = c.lstrip("#")
        c = tuple(int(c[i:i + 2], 16) for i in (0, 2, 4))
    r, g, b = c[0] >> 3, c[1] >> 2, c[2] >> 3
    return (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)


def rgb565(c) -> str:
    r, g, b = rgb(c)
    return f"0x{(r >> 3) << 11 | (g >> 2) << 5 | b >> 3:04X}"


def _lum(c) -> float:
    def f(v):
        v /= 255
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    return 0.2126 * f(c[0]) + 0.7152 * f(c[1]) + 0.0722 * f(c[2])


def contraste(a, b) -> float:
    x, y = sorted((_lum(rgb(a)), _lum(rgb(b))), reverse=True)
    return (x + 0.05) / (y + 0.05)


def _cores_do_firmware() -> tuple[dict, str, list[str]]:
    """Os temas, a cor padrão e a paleta, lidos de ui/cores.h: lá é o único lugar onde mudam."""
    c = (RAIZ / "firmware/src/ui/cores.h").read_text(encoding="utf-8")
    hexas = lambda t: ["#" + h for h in re.findall(r"0x([0-9A-Fa-f]{6})\b", t)]
    temas = {n: dict(zip(("fundo", "texto", "apagado", "linha", "trilho", "faixa"),
                         hexas(re.search(rf"Tema {n}\s*=\s*\{{(.*?)\}};", c)[1]))) for n in ("CLARO", "ESCURO")}
    return temas, hexas(re.search(r"DESTAQUE\s*=(.*?);", c)[1])[0], hexas(re.search(r"PALETA\[18\]\s*=\s*\{(.*?)\};", c, re.S)[1])


TEMAS, DESTAQUE, PALETA = _cores_do_firmware()


def legivel(c, escuro: bool) -> tuple[int, int, int]:
    """seletor::cor(): a cor de destaque com a mesma matiz, clareada no escuro até 4,5:1 com o
    fundo e escurecida no claro até 3:1."""
    fundo = _lum(rgb(TEMAS["ESCURO" if escuro else "CLARO"]["fundo"])) + 0.05
    v = [x / 255 for x in rgb(c)]
    l0 = (max(v) + min(v)) / 2
    meia, o, l = 1 - abs(2 * l0 - 1), v[:], l0

    def falta():
        lum = _lum([x * 255 for x in o]) + 0.05
        return lum / fundo < 4.5 if escuro else fundo / lum < 3

    while falta() and 0 < l < 1:
        l += 0.01 if escuro else -0.01
        k = (1 - abs(2 * l - 1)) / meia * (1 - abs(l - l0) * 0.9) if meia > 0.02 else 0
        o = [min(1, max(0, l + (x - l0) * k)) for x in v]
    r, g, b = int(o[0] * 31 + .5), int(o[1] * 63 + .5), int(o[2] * 31 + .5)
    return (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)


def _claro(c) -> bool:
    """estilo::claro: sobre esta cor o texto e a seta ficam escuros."""
    return _lum(rgb(c)) > 0.245


class _Fonte:
    """Métricas de gerar_vlw + VLWfont::loadFont: avanço inteiro por letra e sem kerning."""

    def __init__(self, nome: str):
        tam, estilo = _FONTE[nome]
        if estilo.endswith(".ttf"):
            self.f = ImageFont.truetype(str(FONTES / estilo), tam)
        else:
            self.f = ImageFont.truetype(str(FONTES / "Roboto-variavel.ttf"), tam)
            self.f.set_variation_by_name(estilo)
        self.subida, self.descida = self.f.getmetrics()
        if nome in _SO_ALGARISMOS:
            self.chars = {ord(c) for c in "0123456789:- "}
        elif nome == "M8":
            self.chars = {ord(c) for c in "Fn0123456789%-"}
        else:
            self.chars = set(_gr.TEXTO)
        for cp in self.chars:
            if cp > 0xFF or 0x20 < cp < 0x7F:
                _, y0, _, y1 = self.f.getbbox(chr(cp), anchor="ls")
                self.subida, self.descida = max(self.subida, -y0), max(self.descida, y1)
        self.altura = self.subida + self.descida

    def avanco(self, ch: str) -> int:
        return round(self.f.getlength(ch))

    def largura(self, s: str) -> int:
        return sum(self.avanco(c) for c in s)


@lru_cache(None)
def fonte(nome: str) -> _Fonte:
    if nome not in _FONTE:
        raise ValueError(f"Fonte {nome!r} não existe no firmware. Use: {', '.join(_FONTE)}")
    return _Fonte(nome)


@lru_cache(None)
def _mascara(arq: str, w: int, h: int) -> Image.Image:
    p = IMG / arq
    if not p.exists():
        raise FileNotFoundError(f"{p} não existe. Veja os ícones com: ls img img/menu img/launcher img/clima")
    return Image.frombytes("L", (w, h), _gr.gerar_logo(p, (w, h), (0, 0, 0), mascara=True))


@lru_cache(None)
def _png(arq: str, w: int | None) -> Image.Image:
    im = Image.open(IMG / arq).convert("RGBA")
    if w and im.width != w:
        im = im.convert("RGBa").resize((w, round(im.height * w / im.width)), Image.LANCZOS).convert("RGBA")
    return im


# Os apps do sistema e o desenho de cada um (gerar_recursos.py, ICONES_ALFA). Os jogos e apps da
# Loja têm ícone próprio: passe o caminho do PNG dentro de img/.
ICONES_APPS = {
    "meu_m5": "computador", "lixeira": "lixeira_vazia", "lixeira_cheia": "lixeira_cheia", "arquivos": "pasta_cheia",
    "remote": "Aurium Remote", "config": "engrenagem", "loja": "loja", "terminal": "terminal", "editor": "editor",
    "instalador": "instalador", "tarefas": "tarefas", "gravador": "gravador",
    "pasta": "pasta_cheia", "vazia": "pasta_vazia", "arquivo": "arquivo", "texto": "texto", "disco": "disco",
}
DOCK = ("meu_m5", "lixeira", "config", "remote", "loja", "terminal", "editor", "arquivos", "editar")


@lru_cache(None)
def icone_app(nome: str, lado: int) -> Image.Image:
    """O ícone colorido sem a margem, com o lado maior em 'lado' (gerar_icone_alfa)."""
    arq = nome if nome.endswith(".png") else "Icon/" + _gr.icone_grande(ICONES_APPS.get(nome, nome))
    im = Image.open(IMG / arq).convert("RGBA")
    im = im.crop(im.getbbox())
    k = lado / max(im.size)
    return im.convert("RGBa").resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS).convert("RGBA")


class Tela:
    def __init__(self, escuro=False, destaque=None, idioma="pt", nome="", wallpaper=None, gradiente=None):
        """wallpaper: caminho dentro de img/ (ex.: 'wallpaper/mountain/alvorada.png'); sem ele, o
        fundo do tema. gradiente: (linhas, força) do escurecimento de baixo, só no bloqueio (110, 0.8)."""
        self.escuro, self.idioma, self.nome = escuro, idioma, nome
        tema = TEMAS["ESCURO" if escuro else "CLARO"]
        self.barra_cor = rgb(destaque or DESTAQUE)              # a barra usa a cor pura da conta
        self.destaque = legivel(destaque or DESTAQUE, escuro)   # o resto, ajustada ao modo
        self.fundo, self.cor_texto, self.valor = rgb(tema["fundo"]), rgb(tema["texto"]), rgb(tema["apagado"])
        self.linha, self.trilho, self.faixa = rgb(tema["linha"]), rgb(tema["trilho"]), rgb(tema["faixa"])
        self.cinza = rgb("#A1A1A1")
        self.vermelho = rgb("#FF7D7D" if escuro else "#BA0000")
        self.verde = rgb("#ADEBAD" if escuro else "#33CC33")
        self.img = Image.new("RGB", (L, A), self.fundo)
        self.d = ImageDraw.Draw(self.img)
        self._textos: list[tuple[tuple[int, int, int, int], str]] = []
        self.avisos: list[str] = []
        self.foto = bool(wallpaper)
        if wallpaper:
            self.img.paste(Image.open(IMG / wallpaper).convert("RGB").resize((L, A), Image.LANCZOS))
            if gradiente:
                alt, forca = gradiente
                for i in range(alt):
                    self.escurecer(forca * i / (alt - 1), (0, A - alt + i, L, A - alt + i + 1))

    # --- textos ------------------------------------------------------------------------
    def tr(self, pt, en=None, es=None) -> str:
        return {"pt": pt, "en": en or pt, "es": es or pt}[self.idioma]

    def cortar(self, s: str, f: str, larg: int) -> str:
        if fonte(f).largura(s) <= larg:
            return s
        while s and fonte(f).largura(s + "…") > larg:
            s = s[:-1]
        return s + "…"

    def texto(self, s, x, y, f="R12", cor=None, alinha="e", foco=False, max_larg=None,
              sublinhar=None, conferir=True, traco=None):
        """Topo da linha em y, como texto::desenhar. alinha: 'e', 'c' (x = centro) ou 'd' (x = fim).
        max_larg corta com '…' (e avisa). foco desenha a seta antes.
        sublinhar: a posição da letra de atalho (traco: a altura do traço). Devolve (x0, y0, x1, y1)."""
        fo = fonte(f)
        cor = rgb(cor) if cor is not None else self.cor_texto
        if max_larg and fo.largura(s) > max_larg:
            corte = self.cortar(s, f, max_larg)
            self.avisos.append(f"cortado: {s!r} tem {fo.largura(s)} px e cabem {max_larg}: vira {corte!r}")
            s = corte
        w = fo.largura(s)
        x0 = x - w // 2 if alinha == "c" else x - w if alinha == "d" else x
        for ch in s:
            if ord(ch) not in fo.chars:
                self.avisos.append(f"a fonte {f} do aparelho não tem o caractere {ch!r} (em {s!r})")
        # Só a altura das maiúsculas: a linha inteira tem espaço vazio em cima e embaixo.
        topo, alt = _CAPITAIS.get(f, (max(0, fo.subida - round(fo.subida * .72)), round(fo.subida * .72)))
        cx = (x0, y + topo, x0 + w, y + topo + alt)
        if conferir and w:
            self._conferir_texto(s, cx, cor)
        px = x0
        for ch in s:
            self.d.text((px, y + fo.subida), ch, font=fo.f, fill=cor, anchor="ls")
            px += fo.avanco(ch)
        if sublinhar is not None and sublinhar < len(s.rstrip("…")):
            a = x0 + fo.largura(s[:sublinhar])
            b = y + (traco or fo.altura - 1)
            self.d.line((a, b, a + fo.avanco(s[sublinhar]) - 1, b), fill=cor)
        if foco:
            self.seletor(x0, y + topo + (alt - 7) // 2 + 4)
        return x0, y, x0 + w, y + fo.altura

    def paragrafo(self, s, x, y, larg, f="R12", passo=14, max_linhas=None, cor=None):
        """Quebra por palavra. Devolve (linhas desenhadas, linhas no total)."""
        linhas = []
        for par in s.split("\n"):
            atual = ""
            for p in par.split(" "):
                tenta = f"{atual} {p}" if atual else p
                if atual and fonte(f).largura(tenta) > larg:
                    linhas.append(atual)
                    atual = p
                else:
                    atual = tenta
            linhas.append(atual)
        vis = linhas[:max_linhas]
        for i, li in enumerate(vis):
            self.texto(li, x, y + i * passo, f, cor)
        return len(vis), len(linhas)

    # --- peças do sistema --------------------------------------------------------------
    def seletor(self, x_objeto, cy):
        """A seta de 4x8, 4 px antes do objeto e centrada em cy: branca, ou #333333 em fundo claro."""
        x = x_objeto - 8
        fundo = self.img.getpixel((max(0, x), min(A - 1, max(0, cy - 4))))
        cor = rgb("#333333") if _claro(fundo) else (255, 255, 255)
        c = self._pior_contraste((max(0, x), cy - 4, x + 4, cy + 4), cor)
        if c < 3:
            self.avisos.append(f"a seta em x {x}, y {cy} quase some no fundo ({c:.1f}:1)")
        for i, w in enumerate((1, 2, 3, 4, 4, 3, 2, 1)):
            self.d.line((x, cy - 4 + i, x + w - 1, cy - 4 + i), fill=cor)

    def app(self, nome, cx, cy, lado=20):
        """Ícone colorido de um app (ICONES_APPS ou o caminho de um PNG em img/), centrado em (cx, cy)."""
        im = icone_app(nome, lado)
        self.img.paste(im, (cx - im.width // 2, cy - im.height // 2), im)

    def icone(self, arq, x, y, tam=10, cor=None):
        """SVG de img/ como máscara, pintado na cor do texto. x, y = canto."""
        w, h = tam if isinstance(tam, tuple) else (tam, tam)
        self.img.paste(rgb(cor) if cor is not None else self.cor_texto, (x, y), _mascara(arq, w, h))

    def figura(self, arq, x, y, larg=None):
        """PNG com transparência de img/ (ex.: 'M5 Cardputer.png')."""
        im = _png(arq, larg)
        self.img.paste(im, (x, y), im)

    def ret(self, x, y, w, h, cor, raio=0, borda=None):
        cor = rgb(cor) if cor is not None else None
        borda = rgb(borda) if borda is not None else None
        cx = (x, y, x + w - 1, y + h - 1)
        if raio:
            self.d.rounded_rectangle(cx, raio, fill=cor, outline=borda)
        else:
            self.d.rectangle(cx, fill=cor, outline=borda)

    def hlinha(self, y, x0=0, x1=L - 1, cor=None):
        self.d.line((x0, y, x1, y), fill=rgb(cor) if cor is not None else self.linha)

    def escurecer(self, quanto=0.4, caixa=(0, BARRA, L, A)):
        x0, y0, x1, y1 = caixa
        reg = self.img.crop(caixa)
        self.img.paste(Image.blend(reg, Image.new("RGB", reg.size), quanto), (x0, y0))
        self._textos = [t for t in self._textos if not (x0 <= t[0][0] and t[0][3] <= y1 and y0 <= t[0][1])]

    def chave(self, cy, ligada, fim=228):
        self.ret(fim - 16, cy - 4, 16, 8, self.destaque if ligada else self.cinza, 4)
        c = fim - 5 if ligada else fim - 12
        self.d.ellipse((c - 2, cy - 2, c + 2, cy + 2), fill=(255, 255, 255))

    def valor_barra(self, x, cy, w, pct, h=4):
        self.ret(x, cy - h // 2, w, h, self.cinza, h // 2)
        if pct:
            self.ret(x, cy - h // 2, max(h, round(w * pct / 100)), h, self.destaque, h // 2)

    def campo(self, x, y, w, h=22, s="", foco=True, senha=False):
        self.ret(x, y, w, h, "#FFFFFF", borda=self.destaque)
        if senha:
            s = "•" * len(s)
        while s and fonte("R12").largura(s) > w - 12:
            s = s[1:]
        ty = y + (h - fonte("R12").altura) // 2
        fim = self.texto(s, x + 5, ty, "R12", "#222222")[2] if s else x + 5
        if foco:
            self.d.line((fim + 1, y + 4, fim + 1, y + h - 5), fill=rgb("#222222"))

    def botoes(self, rotulos, y=116, fim=230, foco=None, espaco=14, sublinhar=True, cores=None, traco=None):
        """Roboto Medium 12 alinhado à direita; o último é o principal, na cor de destaque."""
        letras = atalhos(rotulos) if sublinhar else [None] * len(rotulos)
        x = fim
        for i in range(len(rotulos) - 1, -1, -1):
            cor = (cores or {}).get(i) or (self.destaque if i == len(rotulos) - 1 else self.cor_texto)
            x -= fonte("M12").largura(rotulos[i])
            self.texto(rotulos[i], x, y, "M12", cor, foco=foco == i, sublinhar=letras[i], traco=traco)
            x -= espaco

    def rolagem(self, y, h, total, visiveis, topo, x=233):
        """Trilho de 3 px com pontas redondas."""
        if total <= visiveis:
            return
        self.ret(x, y, 3, h, self.trilho, 1)
        alca = max(10, h * visiveis // total)
        self.ret(x, y + (h - alca) * topo // max(1, total - visiveis), 3, alca, self.cor_texto, 1)

    def seta(self, x, y, baixo=True, cor=None):
        """▼ ou ▲ de 6x5: há mais conteúdo naquela direção."""
        p = [(x, y), (x + 5, y), (x + 2, y + 4)] if baixo else [(x + 2, y), (x, y + 4), (x + 5, y + 4)]
        self.d.polygon(p, fill=rgb(cor) if cor is not None else self.cor_texto)

    def barra(self, janela=False, apps=(), na_tela=None, hora="10:15", bateria=80,
              notif=False, download=False, fn=False, caps=False, foco=None):
        """Barra superior (ui/barra.cpp). apps: nomes de ICONES_APPS ou PNGs. Sobre foto e sem
        janela, é a da área de trabalho (transparente, com a bateria). foco: 'launcher', o índice
        de um app, 'hora', 'notif', 'download', 'minimizar' ou 'fechar'."""
        mesa = self.foto and not janela
        if mesa:
            clara = self._faixa_clara(0, BARRA)
            self._placa((0, 0, L, BARRA), clara)
            t = rgb("#333333") if clara else (255, 255, 255)
        else:
            c = self.barra_cor
            t = (255, 255, 255) if contraste("#FFFFFF", c) >= 2.8 else (0, 0, 0)
            self.ret(0, 0, L, BARRA, c)

        def contorno(nome, x, w):
            if foco == nome and foco is not None:
                self.ret(x, 1, w, BARRA - 2, None, 2, t)

        def direita(s, f, fim):
            w = fonte(f).largura(s)
            self.texto(s, fim - w, 0, f, t, conferir=False)
            return fim - w

        self.img.paste(t, (4, 4), _letra_a())
        contorno("launcher", 1, 14)
        x = 17
        for i, a in enumerate(apps):
            im = icone_app(a, 10)
            pos = (x + (12 - im.width) // 2, 2 + (10 - im.height) // 2)
            # Um ícone de uma cor só com pouco contraste na barra vira silhueta.
            if a in ("remote", "config") and self._contraste_icone(im, self.img.getpixel((x + 5, 7))) < 2:
                self.img.paste(t, pos, im.getchannel("A"))
            else:
                self.img.paste(im, pos, im)
            if na_tela == i:
                self.ret(x + 1, 13, 10, 1, "#39FF02")
            contorno(i, x - 1, 14)
            x += 15
        apps_fim = x
        if janela:
            self.ret(213, 10, 8, 2, t)
            for i in range(8):
                a, b = (i + 1, 6 - i) if i < 7 else (7, 0)
                for dx in (i, a, 7 - i, b):
                    self.img.putpixel((228 + dx, 4 + i), t)
            contorno("minimizar", 211, 12)
            contorno("fechar", 226, 12)
        fim = 208 if janela else 235
        x = direita(hora, "M12", fim)
        contorno("hora", x - 3, fim - x + 6)
        x -= 4
        if mesa:
            x -= 24
            self.bateria(x, 3, bateria, t)
            x -= 6
        if download:
            x -= 11
            self.icone("Icon/download.svg", x, 2, 11, t)
            contorno("download", x - 1, 13)
            x -= 4
        if notif:
            x -= 5
            self.d.ellipse((x, 5, x + 4, 9), fill=rgb("#99FF00"))
            contorno("notif", x - 2, 9)
            x -= 4
        if caps:
            x = direita("Aa", "R12", x) - 4
        if fn:
            x = direita("Fn", "R12", x) - 4
        if apps_fim > x:
            self.avisos.append("barra superior: os apps abertos encostam na hora")

    def bateria(self, x, y, pct, cor):
        self.ret(x - 2, y + 3, 2, 4, cor)
        self.ret(x, y, 24, 10, "#FFFFFF", borda=cor)
        self.ret(x + 1, y + 1, max(1, (22 * pct + 50) // 100), 8,
                 "#FF3B3B" if pct <= 20 else "#FFC107" if pct <= 50 else "#39FF02")
        s, f = f"{pct}%", fonte("M8")
        self.texto(s, x + (24 - f.largura(s)) // 2, y + (10 - f.altura) // 2, "M8", "#000000", conferir=False)

    def dock(self, itens=DOCK, foco=0, nome=None):
        """Área de trabalho: o dock e o nome do item em foco (foco=None: o foco está na barra)."""
        w = 15 + 20 * len(itens)
        x0 = (L - w) // 2
        claro = self._faixa_clara(85, 129)
        cor = rgb("#333333") if claro else (255, 255, 255)
        self._placa((x0, 105, x0 + w, 129), claro, 4)
        self.d.line((x0 + 47, 107, x0 + 47, 126), fill=rgb("#999999"))
        for i, it in enumerate(itens):
            cx, cy = x0 + 15 + 20 * i + (5 if i >= 2 else 0), 112 if i == foco else 117
            if it == "editar":
                im = icone_app("Icon/new Icons/more.png", 19 if i == foco else 15)
                m = 23 if i == foco else 18
                self.img.paste(cor, (cx - m // 2 + (m - im.width) // 2, cy - m // 2 + (m - im.height) // 2), im.getchannel("A"))
            else:
                self.app(it, cx, cy, 20 if i == foco else 16)
        if nome:
            nome = self.cortar(nome, "M14", 232)
            x = (L - fonte("M14").largura(nome)) // 2
            if not claro:
                self.texto(nome, x + 1, 86, "M14", "#000000", conferir=False)
            self.texto(nome, x, 85, "M14", cor, conferir=False)

    def janela(self, caminho, foco=None, **barra):
        """Janela das Configurações: barra com Minimizar e Fechar, caminho, busca e linha em
        y = 29. O conteúdo começa em y = 30. foco='buscar' contorna a lupa. Para pastas e
        grades de itens, use pasta()."""
        self.barra(janela=True, **barra)
        self.texto(caminho, 5, 15, max_larg=217)
        self.d.line((225, BARRA, 225, 29), fill=self.linha)
        self.icone("search.svg", 226, 15, 14)
        if foco == "buscar":
            self.ret(226, 15, 13, 14, None, borda=self.destaque)
        self.hlinha(29)

    def lista(self, itens, foco=0, y=34, x0=0, passo=16, fim=228, letras=True):
        """A linha de lista padrão (ui/linha.h). itens: (ícone SVG ou None, rótulo, valor), com
        valor True/False = chave, texto = valor à direita, '✓' = marcado. Uma seção é ('#', título); um
        nome de rede, conta ou celular, que não tem letra de atalho, é ('=', rótulo, valor)."""
        nomes = [None if it[0] in ("#", "=") else it[1] for it in itens]
        marcas = atalhos(nomes) if letras else [None] * len(itens)
        for i, it in enumerate(itens):
            ic, rot, val = (*it, None)[:3]
            yy = y + i * passo
            if ic == "#":
                self.texto(rot, x0 + 8, yy, "M12")
                continue
            ic = None if ic == "=" else ic
            if ic:
                self.icone(ic, x0 + 14, yy + 1, 12)
            larg = fim - (x0 + (30 if ic else 14)) - (22 if isinstance(val, bool) else 14 if val == "✓" else 0)
            if val and not isinstance(val, bool) and val != "✓":
                larg = min(larg, 150 - (30 if ic else 14))
            self.texto(rot, x0 + (30 if ic else 14), yy, "M12" if i == foco else "R12", max_larg=larg, sublinhar=marcas[i])
            if i == foco:
                self.seletor(x0 + 14, yy + 3 + 1 + 4)
            if isinstance(val, bool):
                self.chave(yy + 7, val, fim)
            elif val == "✓":
                cy = yy + 7
                for k in (0, 1):
                    self.d.line((fim - 10, cy + k, fim - 7, cy + 3 + k), fill=self.destaque)
                    self.d.line((fim - 7, cy + 3 + k, fim, cy - 4 + k), fill=self.destaque)
            elif val:
                self.texto(val, fim, yy, "R12", self.valor, "d")

    def pasta(self, caminho, itens, foco=0, topo=0, lista=False, vazio="Pasta vazia",
              botoes=("modo", "buscar", "mais"), **barra):
        """A janela padrão (ui/pasta): itens = (ícone de ICONES_APPS, nome). Blocos 7x3 ou lista de 5."""
        self.barra(janela=True, **barra)
        x = 238
        for b, arq, w in (("mais", "more_vert.svg", 13), ("buscar", "search.svg", 13),
                          ("modo", "apps.svg" if lista else "list_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", 15)):
            if b in botoes:
                x -= w
                self.icone(arq, x, 22 - w // 2, w)
                x -= 1
        self.texto(self.cortar(caminho, "M12", x - 9), 4, 15, "M12")
        self.hlinha(30)
        vis = 5 if lista else 21
        if not lista:
            self.hlinha(117)
        if not itens:
            self.texto(vazio, 120, 75 if lista else 66, "R12", self.valor, "c")
            return
        for k, (ic, nome) in enumerate(itens[topo:topo + vis]):
            i = topo + k
            cx, cy = (22, 42 + 20 * k) if lista else (22 + k % 7 * 31, 45 + 87 * (k // 7) // 3)
            self.app(ic, cx, cy, 16 if lista else 20)
            if lista:
                self.texto(nome, 36, cy - 7, "R12", max_larg=190)
            if i == foco:
                self.seletor(14 if lista else cx - 9, cy)
        if not lista:
            nome = self.cortar(itens[foco][1], "M12", 232)
            self.texto(nome, (L - fonte("M12").largura(nome)) // 2, 119, "M12")
        self.rolagem(34, 97 if lista else 79, len(itens), vis, topo)

    def painel(self, itens, foco=0, lado="d", w=None, y0=22, passo=16, apagados=()):
        """Painel lateral com a linha de lista padrão: escurece o resto 40%. lado='d' é o menu ⋮
        (x 113); lado='e', o Lançador (120 px). Devolve o x do começo."""
        self.escurecer(0.4)
        precisa = 30 + max(fonte("M12").largura(r) for _, r in itens) + 6
        w = max(w or (127 if lado == "d" else 120), precisa)
        x = L - w if lado == "d" else 0
        self.ret(x, BARRA, w, A - BARRA, self.fundo)
        marcas = atalhos([r for _, r in itens])
        for i, (ic, r) in enumerate(itens):
            y = y0 + i * passo
            cor = self.cinza if i in apagados else self.cor_texto
            if ic:
                self.icone(ic, x + 14, y + 1, 12, cor)
            self.texto(r, x + (30 if ic else 14), y, "M12" if i == foco else "R12", cor, sublinhar=marcas[i],
                       conferir=i not in apagados)
            if i == foco:
                self.seletor(x + 14, y + 8)
        return x

    def lancador(self, foco=1):
        """O menu do "a" da barra (Opt): Pesquisar e quatro itens."""
        nomes = [self.tr("Pesquisar", "Search", "Buscar"), self.tr("Apps", "Apps", "Apps"),
                 self.tr("Notificações", "Notifications", "Notificaciones"), self.tr("Configurações", "Settings", "Ajustes"),
                 self.tr("Energia", "Power", "Energía")]
        self.painel(list(zip(("launcher/apps.svg", "launcher/chat_bubble.svg", "launcher/settings.svg", "power.svg"), nomes[1:])),
                    foco - 1, "e", y0=46, passo=22)
        self.icone("search.svg", 13, 21, 13)
        self.ret(30, 19, 84, 17, "#FFFFFF", borda=self.destaque)
        self.texto(nomes[0], 35, 20, "R12", "#707070", sublinhar=atalhos(nomes[1:] + nomes[:1])[-1])
        if foco == 0:
            self.seletor(14, 27)

    def status(self, hora="10:15", data=None, ligados=(True, True, True, True), volume=30, brilho=40, linha=0, atalho=0):
        """O Status: painel da direita na altura toda. linha: 0 = ícones, 1 = volume, 2 = brilho."""
        px, pw = 123, 117
        self.escurecer(0.5, (0, 0, L, A))
        self.ret(px, 0, pw, A, self.fundo)
        f = fonte("M26")
        self.texto(hora, px + pw // 2, 12 - 6, "M26", alinha="c")
        self.texto(data or self.tr("Ter, 22 dez", "Tue, Dec 22", "Mar, 22 dic"), px + pw // 2, 36, "M12", alinha="c")
        for i, (arq, on) in enumerate(zip(("launcher/wifi.svg", "bluetooth.svg", "sms.svg", "hub.svg"), ligados)):
            if i == 1 and not on:
                arq = "bluetooth_disabled.svg"
            cx = px + 20 + i * 83 // 3
            self.icone(arq, cx - 6, 64, 12, self.destaque if on else "#999999")
            if linha == 0 and atalho == i:
                self.seletor(cx - 6, 70)
        for k, (arq, v, cy) in enumerate((("launcher/volume_up.svg", volume, 96), ("brightness.svg", brilho, 117)), 1):
            self.icone(arq, px + 14, cy - 5, 10)
            self.ret(px + 32, cy - 2, 77, 4, self.trilho)
            if v:
                self.ret(px + 32, cy - 2, 77 * v // 100, 4, self.destaque)
            if linha == k:
                self.seletor(px + 14, cy)

    def popup(self, categoria, titulo, msg, foco=None, nao_vermelho=False):
        """categoria: alerta, decisao, erro, bloqueio, sucesso ou info. O foco começa no botão
        principal (ou no Não, com nao_vermelho)."""
        arq, cor, tam = {
            "alerta": ("warning.svg", ("#F9A454", "#FDDABA"), 32), "decisao": ("warning.svg", ("#F9A454", "#FDDABA"), 32),
            "erro": ("cancel.svg", ("#BA0000", "#FF7D7D"), 32), "bloqueio": ("block.svg", ("#BA0000", "#FF7D7D"), 32),
            "sucesso": ("priority.svg", ("#33CC33", "#ADEBAD"), 32), "info": ("info.svg", (self.destaque, self.destaque), 33),
        }[categoria]
        self.escurecer(0.5, (0, 0, L, A))
        self.ret(5, 5, 230, 125, self.fundo, 3, self.destaque)
        self.texto(titulo, 11, 8, "M12", max_larg=194)
        if categoria != "decisao":
            self.icone("close_small.svg", 217, 8, 14)
        self.icone(arq, 12, 34, tam, cor[self.escuro])
        vis, total = self.paragrafo(msg, 54, 26, 152, max_linhas=5)
        if total > vis:
            self.d.polygon([(216, 85), (224, 85), (220, 92)], fill=self.destaque)
        self.hlinha(102, 13, 226, self.destaque)
        sim, nao, canc = self.tr("Sim", "Yes", "Sí"), self.tr("Não", "No", "No"), self.tr("Cancelar", "Cancel", "Cancelar")
        rot = {"alerta": [canc, nao, sim], "decisao": [nao, sim]}.get(categoria, ["Ok"])
        i_nao = len(rot) - 2
        if foco is None:
            foco = i_nao if nao_vermelho else len(rot) - 1
        self.botoes(rot, 109, 221, foco, cores={i_nao: self.vermelho} if nao_vermelho else None, traco=13)

    # --- por dentro ---
    def _faixa_clara(self, y0, y1) -> bool:
        """fundo::medirMesa: a média de luminância da faixa decide se a placa é clara ou escura."""
        v = [self._lum_px(x, y) for y in range(y0, y1, 3) for x in range(0, L, 2)]
        return sum(v) / len(v) > 0.245

    def _lum_px(self, x, y) -> float:
        return _lum(self.img.getpixel((x, y)))

    def _placa(self, caixa, clara, raio=0):
        """30% de preto (ou de branco, numa foto clara) por cima da foto."""
        m = Image.new("L", (L * 4, A * 4), 0)
        x0, y0, x1, y1 = (v * 4 for v in caixa)
        ImageDraw.Draw(m).rounded_rectangle((x0, y0, x1 - 1, y1 - 1), raio * 4, fill=77)
        self.img.paste((255,) * 3 if clara else (0,) * 3, (0, 0), m.resize((L, A), Image.BOX))

    @staticmethod
    def _contraste_icone(im, fundo) -> float:
        soma = peso = 0
        for r, g, b, a in zip(*[iter(im.tobytes())] * 4):
            if a >= 64:
                soma += contraste((r, g, b), fundo) * a
                peso += a
        return soma / peso if peso else 21

    # --- conferência -------------------------------------------------------------------
    def _conferir_texto(self, s, cx, cor):
        x0, y0, x1, y1 = cx
        if x0 < 0 or y0 < 0 or x1 > L or y1 > A:
            self.avisos.append(f"fora da tela: {s!r} ocupa x {x0} a {x1 - 1}, y {y0} a {y1 - 1}")
        elif x1 > L - 4 or y1 > A - 2:
            self.avisos.append(f"encosta na borda: {s!r} termina em x {x1 - 1}, y {y1 - 1}")
        for (a0, b0, a1, b1), outro in self._textos:
            if x0 < a1 and a0 < x1 and y0 < b1 and b0 < y1:
                self.avisos.append(f"sobrepostos: {s!r} e {outro!r}")
        self._textos.append((cx, s))
        c = self._pior_contraste(cx, cor)
        if c < 3:
            self.avisos.append(f"contraste baixo ({c:.1f}:1): {s!r}")

    def _pior_contraste(self, cx, cor) -> float:
        """Contraste com o que está de fato atrás: o pior quinto dos pixels, não a média,
        porque numa foto o texto some nos pedaços parecidos com ele."""
        reg = self.img.crop((max(0, cx[0]), max(0, cx[1]), min(L, cx[2]), min(A, cx[3]))).tobytes()
        v = sorted(contraste(tuple(reg[i:i + 3]), cor) for i in range(0, len(reg), 3))
        return v[len(v) // 5] if v else 21.0

    def pronta(self) -> Image.Image:
        return Image.merge("RGB", [ch.point(lambda v, b=b: (v >> (8 - b)) << (8 - b) | (v >> (8 - b)) >> (2 * b - 8))
                                   for ch, b in zip(self.img.split(), (5, 6, 5))])

    def salvar(self, caminho, escala=1):
        self.pronta().resize((L * escala, A * escala), Image.NEAREST).save(caminho)


@lru_cache(None)
def _letra_a() -> Image.Image:
    a = Image.open(IMG / "logo_a.png").convert("RGBA")
    m = a.getchannel("A")
    if m.getextrema()[0] == 255:
        m = a.convert("L").point(lambda v: 255 - v)
    return m.crop(m.getbbox()).resize((8, 8), Image.LANCZOS).point(lambda v: min(255, int(v * 1.15)))


def atalhos(nomes) -> list:
    """A posição da letra de atalho de cada nome (ui/atalho.h): a primeira letra; ocupada, a
    primeira de outra palavra; senão, uma das seguintes. None = sem atalho."""
    import unicodedata
    base = lambda c: unicodedata.normalize("NFD", c)[0].lower()
    usadas, saida = set(), []
    for n in nomes:
        pos = None
        if n:
            inicio = [i for i, c in enumerate(n) if c.isalnum() and (i == 0 or not n[i - 1].isalnum())]
            resto = [i for i, c in enumerate(n) if c.isalnum() and i not in inicio]
            pos = next((i for i in inicio + resto if base(n[i]) not in usadas), None)
            if pos is not None:
                usadas.add(base(n[pos]))
        saida.append(pos)
    return saida


def prancha(telas, caminho, colunas=2, escala=4, titulo=None):
    """Junta as telas ampliadas (sem suavizar), com o nome embaixo, e escreve os avisos."""
    m, rot = 24, 34
    linhas = -(-len(telas) // colunas)
    topo = 60 if titulo else m
    im = Image.new("RGB", (m + colunas * (L * escala + m), topo + linhas * (A * escala + rot + m)), (0x22, 0x24, 0x28))
    d = ImageDraw.Draw(im)
    f = ImageFont.truetype(str(FONTES / "Roboto-variavel.ttf"), 22)
    f.set_variation_by_name("Medium")
    if titulo:
        d.text((m, 18), titulo, font=f, fill=(255, 255, 255))
    for i, t in enumerate(telas):
        x = m + (i % colunas) * (L * escala + m)
        y = topo + (i // colunas) * (A * escala + rot + m)
        im.paste(t.pronta().resize((L * escala, A * escala), Image.NEAREST), (x, y))
        d.text((x, y + A * escala + 6), t.nome, font=f, fill=(210, 212, 216))
    im.save(caminho)
    n = 0
    for t in telas:
        for a in dict.fromkeys(t.avisos):
            print(f"[{t.nome or '-'}] {a}")
            n += 1
    print(f"{caminho}: {len(telas)} tela(s), {n} aviso(s)")


FOTO = "wallpaper/mountain/alvorada.png"


def _exemplos():
    """Telas aprovadas, com as coordenadas do firmware."""
    a = Tela(nome="Área de trabalho", wallpaper=FOTO)
    a.barra(notif=True)
    a.dock(foco=0, nome="Meu M5")

    b = Tela(nome="Área de trabalho, foto clara", wallpaper="wallpaper/mountain/dia.png")
    b.barra(apps=["terminal"])
    b.dock(foco=4, nome="Loja")

    c = Tela(nome="Lançador", wallpaper=FOTO)
    c.barra()
    c.dock(foco=0, nome="Meu M5")
    c.lancador()

    d = Tela(nome="Status, tema escuro", escuro=True, wallpaper=FOTO)
    d.barra()
    d.dock(foco=None)
    d.status(ligados=(True, False, False, True))

    e = Tela(nome="Lista padrão (Configurações)")
    e.janela("Configurações/Bluetooth", apps=["config"], na_tela=0)
    e.lista([("bluetooth.svg", "Bluetooth", True), (None, "Receber mensagens do celular", False),
             (None, "Como parear um celular"), ("#", "Celulares pareados"), ("=", "Celular da Ana", "Conectado")])

    itens = [("pasta", "gravações"), ("pasta", "textos"), ("vazia", "prints"), ("texto", "lista de compras.txt"),
             ("arquivo", "backup.bin"), ("texto", "notas.txt")]
    f = Tela(nome="Janela padrão, blocos")
    f.pasta("/int/Usuários/Ana", itens, foco=1, apps=["arquivos"], na_tela=0)
    g = Tela(nome="Janela padrão, lista, tema escuro", escuro=True)
    g.pasta("/int/Usuários/Ana", itens, foco=3, lista=True, apps=["arquivos"], na_tela=0)

    h = Tela(nome="Menu de opções")
    h.pasta("/int/Usuários/Ana", itens, foco=1, apps=["arquivos"], na_tela=0)
    h.painel([("create_new_folder.svg", "Nova pasta"), ("select.svg", "Selecionar"), ("select_all.svg", "Selecionar tudo"),
              ("drag_pan.svg", "Mover"), ("delete.svg", "Excluir"), ("copy.svg", "Copiar")], foco=1)

    i = Tela(nome="Pop-up", wallpaper=FOTO)
    i.popup("decisao", "Excluir", "Excluir definitivamente \"notas.txt\"? Não dá para desfazer.", nao_vermelho=True)
    return [a, b, c, d, e, f, g, h, i]


if __name__ == "__main__":
    prancha(_exemplos(), sys.argv[1] if len(sys.argv) > 1 else "aurium_exemplos.png")

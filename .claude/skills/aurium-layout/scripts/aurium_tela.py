"""Prévias das telas do Aurium OS (240x135) no PC, sem o aparelho.

Usa as fontes, os ícones e os wallpapers do próprio projeto e copia as contas do firmware
(texto letra a letra como na VLWfont da M5GFX, seletor, barra superior, pop-up), para que uma
coordenada aprovada aqui valha igual no C++. Precisa só do Pillow.

    import sys; sys.path.insert(0, r"<raiz>/.claude/skills/aurium-layout/scripts")
    from aurium_tela import Tela, prancha

    def minha_tela(idioma="pt", escuro=False):
        t = Tela(escuro=escuro, idioma=idioma, nome=f"A {idioma}")
        t.janela("Notas")
        t.texto("Compras", 23, 40, "M12", foco=True)
        return t

    prancha([minha_tela(), minha_tela(escuro=True)], "saida.png")

Rodar este arquivo sozinho desenha três telas que já existem, para comparar com o aparelho:
    python aurium_tela.py saida.png
"""
from __future__ import annotations

import importlib.util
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
    "P12": (12, "Poppins-Medium.ttf"), "U12": (12, "UbuntuMono-Regular.ttf"), "UB12": (12, "UbuntuMono-Bold.ttf"),
}
_SO_ALGARISMOS = {"R40", "M34"}
_CAPITAIS = {"R12": (3, 9), "R14": (3, 10), "R18": (4, 13), "R22": (5, 16), "M12": (3, 9)}  # seletor.cpp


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


class Tela:
    def __init__(self, escuro=False, destaque="#008EB5", idioma="pt", nome="", wallpaper=None,
                 gradiente=(25, 0.20)):
        """wallpaper: caminho dentro de img/ (ex.: 'dashboard.png'); sem ele, o fundo do tema."""
        self.escuro, self.idioma, self.nome = escuro, idioma, nome
        self.barra_cor = rgb(destaque)
        # Um destaque claro demais some no fundo: o sistema troca por #808080 (seletor::cor).
        self.destaque = rgb("#808080") if contraste(destaque, "#FFFFFF") < 1.5 else rgb(destaque)
        self.fundo = rgb("#333333" if escuro else "#FFFFFF")
        self.cor_texto = rgb("#E6E6E6" if escuro else "#333333")
        self.valor = rgb("#A1A1A1" if escuro else "#827E7E")
        self.linha = rgb("#7B7D7B" if escuro else "#999999")
        self.cinza = rgb("#A1A1A1")
        self.trilho = rgb("#505050" if escuro else "#E6E6E6")
        self.vermelho = rgb("#FF7D7D" if escuro else "#BA0000")
        self.verde = rgb("#ADEBAD" if escuro else "#33CC33")
        self.img = Image.new("RGB", (L, A), self.fundo)
        self.d = ImageDraw.Draw(self.img)
        self._textos: list[tuple[tuple[int, int, int, int], str]] = []
        self.avisos: list[str] = []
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
              sublinhar=False, conferir=True):
        """Topo da linha em y, como texto::desenhar. alinha: 'e', 'c' (x = centro) ou 'd' (x = fim).
        max_larg corta com '…' (e avisa). foco desenha o seletor antes. Devolve (x0, y0, x1, y1)."""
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
        if sublinhar and s:
            self.d.line((x0, y + 13, x0 + fo.avanco(s[0]) - 1, y + 13), fill=cor)
        if foco:
            self.seletor(x0, y + topo + (alt - 5) // 2 + 3)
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
        """O triângulo de 5x6, 4 px antes do objeto e centrado em cy (ui/seletor)."""
        x = max(0, x_objeto - 9)
        c = self._pior_contraste((x, cy - 3, x + 5, cy + 3), self.destaque)
        if c < 3:
            self.avisos.append(f"o seletor em x {x}, y {cy} quase some no fundo ({c:.1f}:1)")
        for i, w in enumerate((1, 3, 5, 5, 3, 1)):
            self.d.line((x_objeto - 9, cy - 3 + i, x_objeto - 9 + w - 1, cy - 3 + i), fill=self.destaque)

    def icone(self, arq, x, y, tam=10, cor=None):
        """SVG de img/ como máscara, pintado na cor do texto. x, y = canto."""
        w, h = tam if isinstance(tam, tuple) else (tam, tam)
        self.img.paste(rgb(cor) if cor is not None else self.cor_texto, (x, y), _mascara(arq, w, h))

    def figura(self, arq, x, y, larg=None):
        """PNG com transparência de img/ (ex.: 'Icon/shop.png')."""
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

    def botoes(self, rotulos, y=116, fim=230, foco=None, espaco=14, sublinhar=False, cores=None):
        """Roboto Medium 12 alinhado à direita; o último é o principal, na cor de destaque."""
        x = fim
        for i in range(len(rotulos) - 1, -1, -1):
            cor = (cores or {}).get(i) or (self.destaque if i == len(rotulos) - 1 else self.cor_texto)
            x -= fonte("M12").largura(rotulos[i])
            self.texto(rotulos[i], x, y, "M12", cor, foco=foco == i, sublinhar=sublinhar)
            x -= espaco

    def rolagem(self, y, h, total, visiveis, topo, x=230):
        if total <= visiveis:
            return
        self.ret(x, y, 3, h, "#505050" if self.escuro else "#C0C0C0")
        alca = max(8, h * visiveis // total)
        self.ret(x, y + (h - alca) * topo // max(1, total - visiveis), 3, alca, self.cor_texto)

    def seta(self, x, y, baixo=True, cor=None):
        """▼ ou ▲ de 6x5: há mais conteúdo naquela direção."""
        p = [(x, y), (x + 5, y), (x + 2, y + 4)] if baixo else [(x + 2, y), (x, y + 4), (x + 5, y + 4)]
        self.d.polygon(p, fill=rgb(cor) if cor is not None else self.cor_texto)

    def barra(self, janela=False, apps=(), na_tela=None, hora="10:15", bateria=80, wifi=True,
              notif=False, download=False, fn=False, caps=False, foco=None):
        """Barra superior (ui/barra.cpp). apps: PNGs pequenos de img/Icon/ ('MyPC9.png').
        foco: 'launcher', o índice de um app, 'wifi', 'volume', 'minimizar' ou 'fechar'.
        hora=None tira a hora (hoje o sistema sempre mostra)."""
        c = self.barra_cor
        t = (255, 255, 255) if contraste("#FFFFFF", c) >= contraste("#000000", c) else (0, 0, 0)
        self.ret(0, 0, L, BARRA, c)

        def contorno(x, y, w, h):
            self.ret(x - 2, y - 2, w + 4, min(BARRA, h + 4), None, borda=t)

        def direita(s, f, fim):
            w = fonte(f).largura(s)
            self.texto(s, fim - w, (BARRA - fonte(f).altura) // 2, f, t, conferir=False)
            return fim - w

        self.figura("Icon/launcher11.png", 3, 2)
        if foco == "launcher":
            contorno(3, 2, 11, 11)
        x = 20
        for i, a in enumerate(apps):
            im = _png(f"Icon/{a}", None)
            y = 2 + (10 - im.height) // 2
            self.figura(f"Icon/{a}", x, y)
            if na_tela == i:
                self.ret(x + im.width // 2 - 1, 12, 2, 2, t)
            if foco == i and foco is not False:
                contorno(x, y, im.width, im.height)
            x += im.width + 6
        apps_fim = x
        if janela:
            self.icone("minimize.svg", 206, -9, 20, t)
            self.icone("close_small.svg", 221, -2, 20, t)
            if foco == "minimizar":
                contorno(211, 3, 10, 9)
            if foco == "fechar":
                contorno(226, 3, 10, 10)
        fim = 204 if janela else 236
        bx = (direita(hora, "M12", fim) - 4 if hora else fim) - 2 - 24
        cb = rgb("#FF3B3B" if bateria <= 20 else "#FFC107" if bateria <= 50 else "#39FF02")
        cc = t if contraste(cb, c) < 2 else cb
        self.ret(bx + 24, 5, 2, 5, cc)
        self.ret(bx, 2, 24, 11, "#FFFFFF", borda=cc)
        if bateria:
            self.ret(bx + 2, 4, max(1, (20 * bateria + 50) // 100), 7, cb)
        s = f"{bateria}%"
        self.texto(s, bx + (24 - fonte("M8").largura(s)) // 2, 2 + (11 - fonte("M8").altura) // 2, "M8",
                   "#000000", conferir=False)
        x = bx - 5
        for ok, arq, nome in ((wifi, "Icon/wifiBar.svg", "wifi"), (True, "volume.svg", "volume"),
                              (download, "Icon/download.svg", "download")):
            if ok:
                x -= 11
                self.icone(arq, x, 2, 11, t)
                if foco == nome:
                    contorno(x, 2, 11, 11)
                x -= 4
        if notif:
            x -= 5
            self.d.ellipse((x, 5, x + 4, 9), fill=rgb("#99FF00"))
            x -= 4
        if caps:
            x = direita("Aa", "R12", x) - 4
        if fn:
            x = direita("Fn", "R12", x) - 4
        if apps_fim > x:
            self.avisos.append("barra superior: os apps abertos encostam na caixa de status")

    def janela(self, caminho, icones=("search.svg",), foco=None, **barra):
        """Janela padrão: barra com Minimizar e Fechar, caminho e linha em y = 29. O conteúdo
        começa em y = 30. foco: o índice de um dos ícones do cabeçalho."""
        self.barra(janela=True, **barra)
        fim = 225 - 15 * (len(icones) - 1)
        self.texto(caminho, 5, 15, max_larg=(fim if icones else 235) - 10)
        for i, ic in enumerate(icones):
            sx = fim + 15 * i
            self.d.line((sx, BARRA, sx, 29), fill=self.linha)
            self.icone(ic, sx + 1, 15, 14)
            if foco == i:
                self.ret(sx + 1, 15, 14, 14, None, borda=self.destaque)
        self.hlinha(29)

    def painel(self, itens, foco=0, lado="d", w=None, icone=10, y0=26, passo=19, apagados=()):
        """Painel lateral: escurece a tela 40% e lista (ícone ou None, rótulo). O da direita
        cresce para a esquerda quando o texto não cabe."""
        self.escurecer(0.4)
        recuo = 14 + (icone + 4 if any(i for i, _ in itens) else 0)
        precisa = recuo + max(fonte("M12").largura(r) for _, r in itens) + 6
        w = max(w or (104 if lado == "d" else 120), precisa)
        x = L - w if lado == "d" else 0
        self.ret(x, BARRA, w, A - BARRA, self.fundo)
        for i, (ic, r) in enumerate(itens):
            cy = y0 + i * passo
            cor = self.cinza if i in apagados else self.cor_texto
            if ic:
                self.icone(ic, x + 14, cy - icone // 2, icone, cor)
            self.texto(r, x + recuo, cy - 7, "M12" if i == foco else "R12", cor, conferir=i not in apagados)
            if i == foco:
                self.seletor(x + 14, cy)
        return x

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
        self.botoes(rot, 109, 221, foco, sublinhar=True, cores={i_nao: self.vermelho} if nao_vermelho else None)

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


def _exemplos():
    """Telas aprovadas, com as coordenadas do firmware."""
    a = Tela(nome="Área de trabalho", wallpaper="dashboard.png")
    a.barra(apps=["MyPC9.png"], notif=True)
    for i, ic in enumerate(("MyPC", "TrashClean", "folderfull", "Terminal", "shop")):
        im = _png(f"Icon/{ic}.png", None)
        cx, cy = (35, 84, 133, 182)[i // 2], (45, 91)[i % 2]
        a.figura(f"Icon/{ic}.png", cx - im.width // 2, cy - im.height // 2)
        if i == 0:
            a.seletor(cx - 18, cy)
    a.texto("Meu M5", 120, 119, "M12", "#FFFFFF", "c")

    b = Tela(nome="Configurações")
    b.janela("Configurações", apps=["settings9.png"], na_tela=0)
    for i, (ic, s) in enumerate((("bluetooth.svg", "Bluetooth"), ("launcher/wifi.svg", "Wi-Fi"),
                                 ("palette.svg", "Personalizar"), ("battery.svg", "Bateria"),
                                 ("deployed_code.svg", "Apps"))):
        y = 34 + i * 19
        b.icone(ic, 23, y + 3, 9)
        b.texto(s, 36, y, "M12")
        if i == 0:
            b.seletor(20, y + 7)

    c = Tela(nome="Pop-up", wallpaper="dashboard.png")
    c.popup("decisao", "Excluir", "Excluir definitivamente \"notas.txt\"? Não dá para desfazer.", nao_vermelho=True)

    e = Tela(nome="Painel, tema escuro", escuro=True)
    e.janela("/Usuário/Ana/Documentos/", icones=("search.svg", "more_vert.svg"))
    e.painel([("create_new_folder.svg", "Nova pasta"), ("select.svg", "Selecionar"), ("select_all.svg", "Selecionar tudo"),
              ("drag_pan.svg", "Mover"), ("delete.svg", "Excluir"), ("copy.svg", "Copiar")], foco=1)
    return [a, b, c, e]


if __name__ == "__main__":
    prancha(_exemplos(), sys.argv[1] if len(sys.argv) > 1 else "aurium_exemplos.png")

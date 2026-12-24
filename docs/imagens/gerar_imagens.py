"""Gera as imagens da documentação com os desenhos, as fontes e as cores do próprio sistema.

São prévias feitas no PC (skill aurium-layout), não fotos do aparelho.
Uso, na raiz do projeto: python -X utf8 docs/imagens/gerar_imagens.py
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

RAIZ = Path(__file__).resolve().parents[2]
AQUI = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path[:0] = [str(RAIZ / ".claude/skills/aurium-layout/scripts"), str(RAIZ / "docs/propostas")]
from aurium_tela import FONTES, Tela  # noqa: E402
import mensagens_telas  # noqa: E402
import remote_telas  # noqa: E402

# O teclado do aparelho não digita acentos: a resposta de exemplo também não os tem.
mensagens_telas.resp = lambda t: t.tr("Chego sim, pode reservar!", "Sure, see you there!", "Claro, nos vemos!")

FOTO = "wallpaper/mountain/alvorada.png"


def area(foto=FOTO, foco=0, nome="Meu M5", **k):
    t = Tela(wallpaper=foto, **k)
    t.barra()
    t.dock(foco=foco, nome=nome)
    return t


def lancador():
    t = area()
    t.lancador()
    return t


def status():
    t = area()
    t.status(ligados=(True, True, True, False), volume=40, brilho=70)
    return t


def arquivos():
    t = Tela(escuro=True)
    t.pasta("/sd/Usuários/Ana", [("pasta", "viagem"), ("pasta", "textos"), ("vazia", "prints"),
            ("texto", "lista de compras.txt"), ("arquivo", "backup.bin"), ("texto", "notas.txt")],
            foco=3, lista=True, apps=["arquivos"], na_tela=0)
    return t


def configuracoes():
    t = Tela()
    t.janela("Configurações/Bluetooth", apps=["config"], na_tela=0)
    t.lista([("bluetooth.svg", "Bluetooth", True), (None, "Receber mensagens do celular", True),
             (None, "Como parear um celular"), ("#", "Celulares pareados"), ("=", "Celular da Ana", "Conectado")])
    return t


TELAS = {
    "area-de-trabalho": area(),
    "lancador": lancador(),
    "status": status(),
    "arquivos": arquivos(),
    "configuracoes": configuracoes(),
    "mensagens": mensagens_telas.a_conversa(),
    "aurium-remote": remote_telas.b(foco=1),
    "teclado-e-mouse": remote_telas.mouse(),
}


def capa():
    """Banner do README: 1280x480, com o nome e a área de trabalho."""
    im = Image.new("RGB", (1280, 480), "#14243A")
    fundo = Image.open(RAIZ / "img" / FOTO).convert("RGB").resize((1280, 720), Image.LANCZOS).crop((0, 130, 1280, 610))
    im = Image.blend(im, fundo, 0.28)
    d = ImageDraw.Draw(im)
    f = ImageFont.truetype(str(FONTES / "Poppins-Medium.ttf"), 92)
    d.text((64, 112), "aurium", font=f, fill="#FFFFFF")
    f = ImageFont.truetype(str(FONTES / "Roboto-variavel.ttf"), 28)
    d.text((70, 250), "Um sistema operacional", font=f, fill="#D9E6F5")
    d.text((70, 288), "para o M5Stack Cardputer", font=f, fill="#D9E6F5")

    def por(t, x, y, esc):
        s = t.pronta().resize((240 * esc, 135 * esc), Image.NEAREST)
        d.rounded_rectangle((x - 9, y - 9, x + s.width + 8, y + s.height + 8), 14, fill="#0B0F14")
        im.paste(s, (x, y))
    por(TELAS["area-de-trabalho"], 500, 38, 3)
    return im


if __name__ == "__main__":
    for nome, t in TELAS.items():
        t.pronta().resize((720, 405), Image.NEAREST).save(AQUI / f"{nome}.png", optimize=True)
        for a in dict.fromkeys(t.avisos):
            print(f"[{nome}] {a}")
    capa().save(AQUI / "capa.png", optimize=True)
    print("ok:", len(TELAS) + 1, "imagens")

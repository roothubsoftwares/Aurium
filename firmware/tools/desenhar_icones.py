"""Desenha os ícones do sistema feitos por código (2026-12-22): formas simples, sem degradê e com
no máximo 4 cores, para continuarem legíveis com 10 px. Grava 512x512 em img/Icon/sistema/.
Os originais do mantenedor ficam em img/Icon/new Icons/."""

import math
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

SAIDA = Path(__file__).resolve().parents[2] / "img" / "Icon" / "sistema"
K = 4  # desenha 4x maior e reduz
BRANCO, CLARO, CINZA, ESCURO = "#FFFFFF", "#CFD8DC", "#78909C", "#455A64"
TAMPA, LARANJA = "#546E7A", "#F2A31B"
AZUL, AMARELO, VERDE, VERMELHO = "#1E9BE0", "#FFC928", "#43C04A", "#E5483F"


class Desenho:
    def __init__(self):
        self.img = Image.new("RGBA", (512 * K, 512 * K))
        self.d = ImageDraw.Draw(self.img)

    def ret(self, x0, y0, x1, y1, cor, r=0):
        self.d.rounded_rectangle([v * K for v in (x0, y0, x1, y1)], r * K, fill=cor)

    def bola(self, x, y, r, cor):
        self.d.ellipse([(x - r) * K, (y - r) * K, (x + r) * K, (y + r) * K], fill=cor)

    def poli(self, pontos, cor):
        self.d.polygon([(x * K, y * K) for x, y in pontos], fill=cor)

    def traco(self, pontos, largura, cor):  # pontas e cantos redondos
        self.d.line([(x * K, y * K) for x, y in pontos], fill=cor, width=largura * K, joint="curve")
        for x, y in pontos:
            self.bola(x, y, largura / 2, cor)

    def salvar(self, nome):
        self.img.resize((512, 512), Image.LANCZOS).save(SAIDA / f"{nome}.png")


def cesto(d):
    d.poli([(84, 170), (428, 170), (392, 504), (120, 504)], CINZA)
    for a, b in ((170, 188), (256, 256), (342, 324)):
        d.traco([(a, 236), (b, 436)], 34, CLARO)


def lixeira_vazia(d):
    cesto(d)
    d.ret(196, 14, 316, 110, TAMPA, 24)
    d.ret(232, 50, 280, 110, (0, 0, 0, 0))
    d.ret(48, 78, 464, 154, TAMPA, 24)


def lixeira_cheia(d):  # sem a tampa, com papéis para fora
    d.poli([(100, 190), (74, 96), (170, 40), (236, 110), (250, 190)], CLARO)
    d.poli([(180, 190), (196, 60), (290, 8), (366, 74), (350, 190)], AMARELO)
    d.poli([(300, 190), (330, 84), (420, 72), (440, 140), (412, 190)], CLARO)
    cesto(d)
    d.ret(56, 158, 456, 214, TAMPA, 20)


def disco(d):
    d.ret(24, 40, 488, 472, ESCURO, 56)
    d.bola(256, 206, 132, CLARO)
    d.bola(256, 206, 40, ESCURO)
    d.poli([(24, 368), (488, 368), (488, 416), (24, 416)], CINZA)
    d.ret(24, 368, 488, 472, CINZA, 56)
    d.ret(24, 368, 488, 416, CINZA)
    d.bola(410, 420, 28, VERDE)


def editor(d):
    d.ret(40, 8, 400, 504, AZUL, 44)
    for y, x in ((120, 320), (216, 320), (312, 210)):
        d.traco([(120, y), (x, y)], 40, BRANCO)
    # O lápis, em diagonal, com um contorno branco que o separa da folha.
    d.poli([(196, 500), (222, 380), (420, 182), (510, 272), (312, 470)], BRANCO)
    d.poli([(222, 474), (242, 396), (296, 450)], ESCURO)
    d.poli([(256, 382), (420, 218), (474, 272), (310, 436)], AMARELO)


def engrenagem(d):
    pontos = []
    for i in range(8):
        a = i * math.pi / 4
        for da, r in ((-0.29, 186), (-0.19, 252), (0.19, 252), (0.29, 186)):
            pontos.append((256 + r * math.sin(a + da), 256 - r * math.cos(a + da)))
    d.poli(pontos, CINZA)
    d.bola(256, 256, 192, CINZA)
    d.bola(256, 256, 118, CLARO)
    d.bola(256, 256, 62, (0, 0, 0, 0))  # furo: a silhueta da barra também o mostra


def instalador(d):  # uma caixa com a seta para baixo
    d.ret(28, 150, 484, 500, "#C98B4B", 28)
    d.poli([(96, 60), (416, 60), (484, 190), (28, 190)], "#E0AC6B")
    d.poli([(214, 90), (298, 90), (298, 292), (380, 292), (256, 440), (132, 292), (214, 292)], BRANCO)


def tarefas(d):
    d.ret(16, 48, 496, 464, ESCURO, 56)
    for x, y, cor in ((104, 268, AZUL), (216, 128, VERDE), (328, 204, AMARELO)):
        d.ret(x, y, x + 80, 396, cor, 14)


def gravador(d):
    d.bola(256, 256, 248, VERMELHO)
    d.ret(192, 84, 320, 300, BRANCO, 64)
    d.d.arc([v * K for v in (138, 130, 374, 366)], 0, 180, fill=BRANCO, width=34 * K)
    d.ret(239, 356, 273, 424, BRANCO)
    d.ret(182, 398, 330, 432, BRANCO, 16)


def mensagens(d):  # um balão com as três bolinhas
    d.ret(8, 40, 504, 392, VERDE, 88)
    d.poli([(96, 360), (250, 360), (96, 500)], VERDE)
    for x in (144, 256, 368):
        d.bola(x, 216, 40, BRANCO)


def folha(d):  # a dobra no canto; o cinza aparece no branco e no escuro
    d.ret(72, 8, 440, 504, "#B0BEC5", 40)
    d.poli([(300, 0), (450, 0), (450, 150)], (0, 0, 0, 0))
    d.poli([(300, 8), (300, 148), (440, 148)], CINZA)


def arquivo(d):
    folha(d)


def texto(d):
    folha(d)
    for y, x in ((236, 370), (324, 370), (412, 270)):
        d.traco([(144, y), (x, y)], 38, AZUL)


def pasta_vazia(d):  # fechada
    d.ret(8, 56, 232, 200, LARANJA, 40)
    d.ret(8, 100, 504, 300, LARANJA, 40)
    d.ret(8, 156, 504, 464, AMARELO, 40)


def pasta_cheia(d):  # com as folhas saindo por cima
    d.ret(8, 56, 232, 200, LARANJA, 40)
    d.ret(8, 100, 504, 464, LARANJA, 40)
    d.ret(236, 16, 464, 300, AZUL, 20)
    d.ret(60, 84, 410, 300, CLARO, 20)
    d.ret(8, 212, 504, 472, AMARELO, 40)


def computador(d):
    d.ret(8, 40, 504, 384, ESCURO, 44)
    d.ret(48, 80, 464, 344, AZUL, 12)
    d.poli([(48, 344), (190, 170), (270, 268), (326, 206), (440, 344)], BRANCO)  # a montanha do tema
    d.ret(216, 384, 296, 440, CINZA)
    d.ret(136, 424, 376, 476, CINZA, 20)


def terminal(d):
    d.ret(8, 40, 504, 472, ESCURO, 52)
    d.ret(8, 40, 504, 140, CINZA, 52)
    d.ret(8, 96, 504, 140, CINZA)
    d.traco([(100, 216), (190, 300), (100, 384)], 48, VERDE)
    d.traco([(262, 388), (400, 388)], 48, BRANCO)


def loja(d):  # uma sacola com o "a" do Aurium
    d.d.arc([v * K for v in (156, 10, 356, 250)], 180, 360, fill=CINZA, width=44 * K)
    d.ret(48, 126, 464, 504, AZUL, 48)
    d.bola(244, 316, 116, BRANCO)
    d.ret(306, 206, 360, 432, BRANCO, 12)
    d.bola(244, 316, 62, AZUL)


# --- Ícones da instalação (2026-12-23) -------------------------------------------------------

def su_idioma(d):  # dois balões: "文" atrás e "A" na frente
    d.ret(200, 24, 500, 300, AMARELO, 56)
    d.poli([(400, 280), (470, 280), (470, 366)], AMARELO)
    d.traco([(350, 68), (350, 100)], 28, ESCURO)
    d.traco([(270, 122), (430, 122)], 28, ESCURO)
    d.traco([(398, 126), (296, 240)], 28, ESCURO)
    d.traco([(302, 126), (404, 240)], 28, ESCURO)
    d.ret(12, 176, 330, 454, AZUL, 56)
    d.poli([(50, 430), (130, 430), (50, 508)], AZUL)
    d.traco([(108, 384), (171, 240), (234, 384)], 36, BRANCO)
    d.traco([(132, 334), (210, 334)], 32, BRANCO)


def su_aparencia(d):  # metade dia, metade noite
    d.bola(256, 256, 244, AMARELO)
    d.d.pieslice([v * K for v in (12, 12, 500, 500)], -45, 135, fill=ESCURO)
    d.bola(176, 176, 66, BRANCO)
    d.bola(338, 338, 80, BRANCO)
    d.bola(378, 306, 68, ESCURO)


def su_wifi(d):
    for r, cor in ((236, AZUL), (152, AZUL)):
        d.d.arc([v * K for v in (256 - r, 420 - r, 256 + r, 420 + r)], 222, 318, fill=cor, width=54 * K)
        for a in (222, 318):
            t = math.radians(a)
            d.bola(256 + (r - 27) * math.cos(t), 420 + (r - 27) * math.sin(t), 27, cor)
    d.bola(256, 392, 44, VERDE)


def su_conta(d):
    d.bola(256, 256, 244, AZUL)
    corpo = Desenho()
    corpo.bola(256, 470, 168, BRANCO)
    m = Image.new("L", corpo.img.size, 0)
    ImageDraw.Draw(m).ellipse([v * K for v in (12, 12, 500, 500)], fill=255)
    d.img.paste(corpo.img, (0, 0), ImageChops.multiply(corpo.img.getchannel("A"), m))
    d.bola(256, 200, 84, BRANCO)


def su_senha(d):  # cadeado
    d.d.arc([v * K for v in (136, 12, 376, 252)], 180, 360, fill=CINZA, width=52 * K)
    d.ret(136, 130, 188, 260, CINZA)
    d.ret(324, 130, 376, 260, CINZA)
    d.ret(64, 216, 448, 500, AMARELO, 52)
    d.bola(256, 330, 40, ESCURO)
    d.ret(238, 340, 274, 430, ESCURO, 16)


def su_relogio(d):
    d.bola(256, 256, 244, AZUL)
    d.bola(256, 256, 186, BRANCO)
    d.traco([(256, 256), (256, 142)], 36, ESCURO)
    d.traco([(256, 256), (336, 300)], 36, ESCURO)
    d.bola(256, 256, 30, VERMELHO)


def su_aparelho(d):  # o Cardputer: a tela com a montanha e o teclado
    d.ret(8, 72, 504, 440, CLARO, 44)
    d.ret(40, 100, 330, 262, ESCURO, 20)
    d.poli([(60, 246), (150, 142), (200, 198), (238, 160), (312, 246)], AZUL)
    d.ret(366, 108, 472, 146, LARANJA, 16)
    d.bola(419, 208, 40, ESCURO)
    for l in range(3):
        for c in range(8):
            d.ret(40 + c * 55, 290 + l * 46, 78 + c * 55, 322 + l * 46, ESCURO, 8)


def su_atualizar(d):  # baixar: a seta entrando na bandeja
    d.bola(256, 256, 244, AZUL)
    d.poli([(216, 112), (296, 112), (296, 232), (368, 232), (256, 344), (144, 232), (216, 232)], BRANCO)
    d.ret(144, 372, 368, 412, BRANCO, 20)


def su_restaurar(d):  # a seta que volta em torno do aparelho
    d.d.arc([v * K for v in (24, 24, 488, 488)], -60, 215, fill=VERDE, width=62 * K)
    d.poli([(214, 0), (214, 170), (78, 92)], VERDE)
    d.d.arc([v * K for v in (24, 24, 488, 488)], 262, 300, fill=VERDE, width=62 * K)
    d.ret(150, 186, 362, 330, ESCURO, 24)
    d.ret(174, 210, 338, 306, BRANCO, 8)


if __name__ == "__main__":
    SAIDA.mkdir(parents=True, exist_ok=True)
    for f in (lixeira_vazia, lixeira_cheia, disco, editor, engrenagem, instalador, tarefas, gravador, mensagens, arquivo, texto, pasta_vazia, pasta_cheia,
              computador, terminal, loja, su_idioma, su_aparencia, su_wifi, su_conta, su_senha, su_relogio, su_aparelho,
              su_atualizar, su_restaurar):
        d = Desenho()
        f(d)
        d.salvar(f.__name__)
        print(f.__name__)

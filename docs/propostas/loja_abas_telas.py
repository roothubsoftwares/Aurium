import sys
from loja_abas_arte import *
from aurium_tela import Tela, prancha, IMG
ic = lambda a: Image.open(B+a+"/icon.png").convert("RGBA")
DADO = dado("dois")
NOMES = dict(dado=("Dado","Dice","Dado"), raptor=("Raptor",)*3, encaixe=("Encaixe",)*3, faxina=("Faxina",)*3,
             formula_gt=("Fórmula GT",)*3, pipoca=("Pipoca",)*3, controle_remoto=("Controle remoto","Remote Control","Mando a distancia"))
JOGOS = ["dado","raptor","encaixe","faxina","formula_gt","pipoca"]; APPS = ["controle_remoto"]
def por(t, a, x, y, lado=36):
    i = (DADO if a == "dado" else ic(a)).resize((lado, lado), Image.LANCZOS); t.img.paste(i, (x, y), i)
def abas(t, qual, foco=False):
    t.barra(janela=True, apps=["loja"], na_tela=0)
    n = [t.tr("Aplicativos","Apps","Aplicaciones"), t.tr("Jogos","Games","Juegos"), t.tr("Papéis de parede","Wallpapers","Fondos")]
    w = [fonte("M12").largura(s) for s in n]; vao = min(28, (216-sum(w))//2); x = 12
    t.hlinha(32)
    for i, s in enumerate(n):
        t.texto(s, x, 16, "M12" if i == qual else "R12", None if i == qual else t.valor, foco=foco and i == qual)
        if i == qual: t.ret(x-2, 31, w[i]+4, 2, t.destaque)
        x += w[i]+vao
def moldura(t, x, y, w, h, foco):
    if foco:
        t.ret(x-3, y-3, w+6, h+6, None, borda=t.destaque); t.ret(x-2, y-2, w+4, h+4, None, borda=t.destaque)
def fileira(t, apps, foco, y=77, nome_y=117):
    for i, a in enumerate(apps[:5]):
        x = (32,78,124,170,216)[i]-18; por(t, a, x, y)
        if i == foco: t.seletor(x, y+18)
    if len(apps) > 5: t.seta(228, nome_y+5)
    if foco is not None and foco >= 0:
        a = apps[foco]; s = t.tr(*NOMES[a])
        t.texto(s+(t.tr(" · instalado"," · installed"," · instalada") if a in ("raptor","controle_remoto") else ""), 120, nome_y, "M12", alinha="c")
def A(idioma="pt", escuro=False, foco=0, nome="A: um banner por vez, trocando sozinho"):
    t = Tela(escuro=escuro, idioma=idioma, nome=nome); abas(t, 1)
    t.img.paste(gt_largo(), (12, 37)); moldura(t, 12, 37, 216, 36, foco == "b")
    for i in range(2): t.ret(214+i*7, 66, 4, 4, "#FFFFFF" if i == 0 else "#1E5A22", 1)
    fileira(t, JOGOS, foco if foco != "b" else None, 78); return t
def Bb(idioma="pt", escuro=False, foco=0, aba=1, nome="B: os dois lado a lado", destaque=None):
    t = Tela(escuro=escuro, idioma=idioma, nome=nome, destaque=destaque); abas(t, aba, foco == "aba")
    for i, (im, x) in enumerate(((gt_lado(), 9), (pip_lado(), 123))):
        t.img.paste(im, (x, 37)); moldura(t, x, 37, 108, 36, foco == f"b{i}")
    fileira(t, JOGOS if aba else APPS, foco if isinstance(foco, int) else None, 78)
    if foco in ("b0","b1"): t.texto(("Fórmula GT","Pipoca")[foco == "b1"], 120, 117, "M12", alinha="c")
    return t
def C(idioma="pt", escuro=False, foco=0, nome="C: cartaz grande e os mais baixados em lista"):
    t = Tela(escuro=escuro, idioma=idioma, nome=nome); abas(t, 1)
    t.img.paste(gt_alto(), (9, 37)); moldura(t, 9, 37, 98, 94, foco == "b")
    for i, a in enumerate(JOGOS[:4]):
        y = 35+i*24; por(t, a, 124, y+2, 20)
        t.texto(t.tr(*NOMES[a]), 150, y+5, "M12" if i == foco else "R12")
        if i == foco: t.seletor(124, y+12)
    t.rolagem(36, 95, 6, 4, 0); return t
def P(idioma="pt", escuro=False, foco=1, nome="Aba Papéis de parede"):
    t = Tela(escuro=escuro, idioma=idioma, nome=nome); abas(t, 2)
    for i, a in enumerate(("alvorada","dia","dourado","noite","nevoa","aurora")):
        x, y = 10+i%3*76, 37+i//3*42
        t.img.paste(Image.open(IMG/f"wallpaper/mountain/{a}.png").convert("RGB").resize((68,38), Image.LANCZOS), (x, y))
        moldura(t, x, y, 68, 38, i == foco)
    t.texto(t.tr("Dia · grátis","Day · free","Día · gratis"), 120, 119, "M12", alinha="c"); return t
if __name__ == "__main__":
    prancha([A(), Bb(), C(), P()], "propostas.png")
    prancha([Bb(foco="b0", nome="B: com o banner escolhido"), Bb(foco=0, aba=0, nome="B: aba Aplicativos, como está hoje"),
             Bb(escuro=True, foco=1, nome="B no escuro"), Bb("es", escuro=True, foco="b1", destaque="#FFC107", nome="B em espanhol, outra cor"),
             Bb("en", foco="aba", nome="B em inglês, foco nas abas"), P(escuro=True, nome="Papéis de parede no escuro")], "conferir.png", escala=3)
    f = Image.new("RGB", (1240, 420), rgb("#F7F7F7")); d = ImageDraw.Draw(f); g = fonte("R22").f
    x = 30
    for n, i in (("Hoje", ic("dado")), ("1: um dado, com o nome", dado("um")), ("2: dois dados", DADO)):
        f.paste(i.resize((288,288),0), (x, 60), i.resize((288,288),0)); d.text((x, 20), n, font=g, fill="#333333")
        for t, y in ((36, 60), (20, 230)):
            j = i.resize((t,t), Image.LANCZOS).resize((t*2,t*2) if t==20 else (t*2,t*2), 0); f.paste(j, (x+298, y), j)
        x += 405
    f.save("dado.png")

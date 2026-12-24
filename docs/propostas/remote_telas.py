"""Propostas do Aurium Remote no visual novo, com os modos pelo cabo USB (2026-12-23)."""
import sys
from pathlib import Path
RAIZ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(RAIZ / ".claude/skills/aurium-layout/scripts"))
from aurium_tela import Tela, prancha, fonte, rgb

ID = "123 456 789"


def base(nome, idioma="pt", escuro=False, **k):
    t = Tela(escuro=escuro, idioma=idioma, nome=nome, destaque=k.pop("destaque", None))
    t.barra(janela=True, apps=["remote"], na_tela=0, **k)
    return t


def cabecalho(t, s):
    t.texto(s, 4, 15, "M12")
    t.hlinha(30)


def ponto(t, x, cy, cor):
    t.d.ellipse((x, cy - 2, x + 4, cy + 2), fill=rgb(cor))


# --- A: a lista padrão ------------------------------------------------------------------
def a(idioma="pt", escuro=False, foco=1):
    t = base("A  Lista", idioma, escuro)
    cabecalho(t, "Aurium Remote")
    t.lista([
        ("#", t.tr("Pela internet", "Over the internet", "Por internet")),
        ("hub.svg", t.tr("Seu ID", "Your ID", "Tu ID"), ID),
        ("desktop_windows_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", t.tr("Acessar um PC", "Access a PC", "Acceder a un PC")),
        ("#", t.tr("Pelo cabo USB", "Over the USB cable", "Por el cable USB")),
        ("keyboard.svg", t.tr("Teclado e mouse", "Keyboard and mouse", "Teclado y ratón")),
        ("hard_disk.svg", t.tr("Cartão como pendrive", "Card as a USB drive", "Tarjeta como pendrive")),
    ], foco=foco + 1)
    return t


# --- B: o ID grande e três ações --------------------------------------------------------
ACOES = [("desktop_windows_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", 24, 24), ("keyboard.svg", 26, 26), ("hard_disk.svg", 24, 24)]


def nomes_b(t, cabo=True):
    return [t.tr("Ver a tela de um PC", "See a PC screen", "Ver la pantalla de un PC"),
            t.tr("Teclado e mouse", "Keyboard and mouse", "Teclado y ratón"),
            t.tr("Cartão como pendrive", "Card as a USB drive", "Tarjeta como pendrive")]


def b(idioma="pt", escuro=False, foco=1, cabo=True, estado="pronto", nome="B  ID grande e três ações", **k):
    t = base(nome, idioma, escuro, **k)
    if estado == "sessao":
        t.texto(t.tr("Acessado por", "Accessed by", "Accedido por"), 120, 32, "R12", t.valor, "c")
        t.texto("Notebook da sala", 120, 45, "R22", t.destaque, "c")
        t.botoes([t.tr("Encerrar", "End", "Terminar")], 88, 120 + fonte("M12").largura(t.tr("Encerrar", "End", "Terminar")) // 2, 0)
        return t
    t.texto(t.tr("Seu ID", "Your ID", "Tu ID"), 120, 19, "R12", t.valor, "c")
    t.texto(ID, 120, 31, "R22", t.destaque, "c")
    s, cor = {"pronto": (t.tr("Pronto para conectar", "Ready to connect", "Listo para conectar"), "#33CC33"),
              "semwifi": (t.tr("Sem Wi-Fi", "No Wi-Fi", "Sin Wi-Fi"), t.vermelho)}[estado]
    w = fonte("R12").largura(s)
    x = 120 - (w + 9) // 2
    ponto(t, x, 64, cor)
    t.texto(s, x + 9, 57, "R12")
    t.hlinha(76, 12, 227)
    for i, (arq, w, h) in enumerate(ACOES):
        cx = 60 + 60 * i
        apagada = (i == 0 and estado == "semwifi") or (i == 2 and not cabo)
        t.icone(arq, cx - w // 2, 94 - h // 2, (w, h), t.cinza if apagada else t.destaque if i == foco else t.cor_texto)
        if i == foco:
            t.seletor(cx - w // 2, 94)
    n = nomes_b(t)[foco]
    if foco == 1:
        n += t.tr(" · pelo cabo", " · cable", " · por cable") if cabo else t.tr(" · pela internet", " · internet", " · por internet")
    if foco == 2 and not cabo:
        n = t.tr("Ligue o cabo USB num computador", "Plug the USB cable into a computer", "Conecta el cable USB a un ordenador")
    t.texto(n, 120, 112, "M12", alinha="c")
    return t


# --- C: o caminho até o computador -------------------------------------------------------
def c(idioma="pt", escuro=False, cabo=True, foco=0):
    t = base("C  Cabo ou internet" + ("" if cabo else " (internet)"), idioma, escuro)
    # duas abas, trocadas com < e >
    abas = [t.tr("Cabo USB", "USB cable", "Cable USB"), "Internet"]
    for i, s in enumerate(abas):
        cx = 60 + 120 * i
        on = (i == 0) == cabo
        t.texto(s, cx, 16, "M12" if on else "R12", None if on else t.valor, "c")
        if on:
            t.ret(i * 120, 31, 120, 2, t.destaque)
    t.figura("M5 Cardputer.png", 14, 43, 51)
    cor = t.destaque
    if cabo:
        t.ret(69, 58, 101, 3, cor)
    else:
        for x in range(69, 170, 8):
            t.ret(x, 58, 4, 3, cor)
        t.ret(106, 46, 28, 26, t.fundo)
        t.icone("globe.svg", 108, 47, 24, cor)
    t.icone("desktop_windows_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", 176, 40, 40)
    if cabo:
        t.lista([("keyboard.svg", t.tr("Teclado e mouse", "Keyboard and mouse", "Teclado y ratón")),
                 ("hard_disk.svg", t.tr("Cartão como pendrive", "Card as a USB drive", "Tarjeta como pendrive"))], foco, y=88, passo=20)
    else:
        t.lista([("hub.svg", t.tr("Seu ID", "Your ID", "Tu ID"), ID),
                 ("desktop_windows_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", t.tr("Acessar um PC", "Access a PC", "Acceder a un PC"))], 1, y=88, passo=20)
    return t


# --- As telas de dentro (iguais em qualquer proposta) ------------------------------------
def escolher_pc(idioma="pt", escuro=False):
    t = base("Escolher o PC (pela internet)", idioma, escuro)
    cabecalho(t, t.tr("Teclado e mouse", "Keyboard and mouse", "Teclado y ratón"))
    t.lista([("edit_line.svg", t.tr("Digitar um ID", "Type an ID", "Escribir un ID"))], 9, y=35, passo=20)
    for i, (n, s, idpc) in enumerate((("Computador do escritório", True, "111 222 333"), ("Notebook da sala", False, "444 555 666"),
                                 ("PC do quarto", False, "777 888 999"))):
        y = 55 + 20 * i
        t.icone("desktop_windows_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", 14, y + 1, 12)
        f = "M12" if i == 0 else "R12"
        larg = 156 - 30 - (14 if s else 0)
        n = t.cortar(n, f, larg)
        fim = t.texto(n, 30, y, f)[2]
        if s:
            t.icone("lock.svg", fim + 4, y + 2, 10, t.valor)
        if i == 0:
            t.seletor(14, y + 8)
        t.texto(idpc, 230, y, "R12", t.valor, "d")
    t.texto(t.tr("Enter conecta · Del esquece", "Enter connects · Del forgets", "Enter conecta · Del olvida"), 14, 117, "R12", t.valor)
    return t


def rodape_cabo(t, layout=True):
    ponto(t, 6, 124, "#33CC33")
    t.texto(t.tr("Cabo USB", "USB cable", "Cable USB"), 15, 117, "R12")
    t.texto(t.tr("Opt + I: ajuda", "Opt + I: help", "Opt + I: ayuda"), 230, 117, "R12", t.valor, "d")


def mais_claro(cor, f=.45):
    return tuple(round(v + (255 - v) * f) for v in cor)


def teclado(idioma="pt", escuro=False):
    t = base("Teclado, pelo cabo", idioma, escuro)
    abas(t, 0)
    x, y = 85, 48
    n, on = t.destaque, mais_claro(t.destaque)
    t.ret(x, y, 70, 51, n, 7)
    t.ret(x + 7, y + 7, 56, 37, t.fundo)
    for i in range(8):
        t.ret(x + (13, 25, 38, 50)[i % 4], y + (12 if i < 4 else 23), 7, 7, on if i == 5 else n)
    t.ret(x + 22, y + 34, 26, 7, n)
    rodape_cabo(t)
    return t


def abas(t, qual):
    nomes = [t.tr("Teclado", "Keyboard", "Teclado"), t.tr("Mouse", "Mouse", "Ratón")]
    for i, s in enumerate(nomes):
        cx = 60 + 120 * i
        t.texto(s, cx, 16, "M12" if i == qual else "R12", None if i == qual else t.valor, "c")
    t.ret(120 * qual, 31, 120, 2, t.destaque)


def mouse(idioma="pt", escuro=False):
    t = base("Mouse, pelo cabo", idioma, escuro)
    abas(t, 1)
    x, y = 98, 43
    n, on = t.destaque, mais_claro(t.destaque)
    t.ret(x, y, 44, 63, n, 21)
    t.ret(x + 7, y + 7, 30, 49, t.fundo, 14)
    t.ret(x + 7, y + 22, 30, 7, n)
    t.ret(x + 19, y + 6, 6, 17, n)
    t.d.polygon([(158, 67), (158, 79), (168, 73)], fill=on)
    rodape_cabo(t)
    return t


def pendrive(idioma="pt", escuro=False, livre=False):
    t = base("Pendrive: já pode tirar" if livre else "Pendrive em uso", idioma, escuro)
    cabecalho(t, t.tr("Cartão como pendrive", "Card as a USB drive", "Tarjeta como pendrive"))
    t.icone("hard_disk.svg", 14, 46, 40, t.verde if livre else t.destaque)
    if livre:
        t.texto(t.tr("Pode tirar o cabo", "You can unplug the cable", "Puedes quitar el cable"), 66, 42, "M12")
        t.paragrafo(t.tr("O computador já soltou o cartão.", "The computer has released the card.", "El ordenador ya soltó la tarjeta."), 66, 58, 164)
    else:
        t.texto(t.tr("Em uso no computador", "In use by the computer", "En uso en el ordenador"), 66, 42, "M12")
        t.paragrafo(t.tr("Antes de terminar, use Ejetar no computador.", "Before you finish, use Eject on the computer.",
                         "Antes de terminar, usa Expulsar en el ordenador."), 66, 58, 164)
    t.botoes([t.tr("Terminar", "Finish", "Terminar")], 114, 230, 0)
    return t


def aviso(idioma="pt", escuro=False):
    t = b(idioma, escuro, foco=2)
    t.nome = "Aviso antes do pendrive"
    t.popup("decisao", t.tr("Cartão como pendrive", "Card as a USB drive", "Tarjeta como pendrive"),
            t.tr("O computador vai poder ver e apagar tudo o que está no cartão, de todas as contas. Continuar?",
                 "The computer will be able to see and delete everything on the card, from all accounts. Continue?",
                 "El ordenador podrá ver y borrar todo lo que hay en la tarjeta, de todas las cuentas. ¿Continuar?"), nao_vermelho=True)
    return t


if __name__ == "__main__":
    P = Path(__file__).parent
    prancha([a(), b(), c(), c(cabo=False)], P / "remote_inicio.png", 2, 4, "Aurium Remote: a tela inicial")
    prancha([b(foco=0, nome="B  sem o cabo", cabo=False), b(estado="sessao", nome="B  com um PC acessando"),
             escolher_pc(), aviso(), teclado(), mouse(), pendrive(), pendrive(livre=True)],
            P / "remote_telas.png", 2, 4, "Aurium Remote: as telas de dentro")
    conf = [f(i, e) for f in (a, b, c, escolher_pc, teclado, mouse, pendrive, aviso) for i, e in (("en", True), ("es", True))]
    conf += [b(estado="semwifi", foco=2, cabo=False, nome="B sem wifi nem cabo"), b(destaque="#FFC107", nome="B amarelo"),
             b("es", foco=2, cabo=False, nome="B es sem cabo"), pendrive("es", livre=True)]
    prancha(conf, sys.argv[1] if len(sys.argv) > 1 else P / "_conferir.png", 4, 2)

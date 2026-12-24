"""Propostas do Gerenciador de tarefas (240x135). Rodar: python -X utf8 gerenciador_telas.py <pasta de saida>"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / ".claude/skills/aurium-layout/scripts"))
from aurium_tela import Tela, prancha, fonte

TOTAL = 320  # KB que o sistema administra (exemplo; no aparelho vem do heap)


def itens(t, vazio=False):
    """(icone, nome, KB, tipo). Um app pausado sai da RAM: 0 KB."""
    apps = [] if vazio else [
        ("editor", t.tr("Editor de texto", "Text editor", "Editor de texto"), 0, "app"),
        ("Icon/Raptor.png", "Raptor", 0, "app"),
        ("terminal", "Terminal", 0, "app")]
    return apps + [
        ("hub.svg", "Aurium Remote", 45, "servico"),
        ("bluetooth.svg", "Bluetooth", 49, "servico"),
        ("launcher/wifi.svg", "Wi-Fi", 45, "servico"),
        ("deployed_code.svg", t.tr("Sistema", "System", "Sistema"), 88, "sistema")]


def titulo(t):
    return t.tr("Gerenciador de tarefas", "Task manager", "Administrador de tareas")


def desenho(t, ic, cx, cy, lado):
    if ic.endswith(".svg"):
        m = lado - 2
        t.icone(ic, cx - m // 2, cy - m // 2, m)
    else:
        t.app(ic, cx, cy, lado)


def estado(t, kb):
    return f"{kb} KB" if kb else t.tr("Pausado", "Paused", "En pausa")


def acao(t, tipo):
    return {"app": t.tr("Encerrar", "Close", "Cerrar"), "servico": t.tr("Desligar", "Turn off", "Apagar"),
            "sistema": None}[tipo]


def abertos(vazio):
    return dict(apps=["tarefas"] + ([] if vazio else ["editor", "Icon/Raptor.png", "terminal"]), na_tela=0)


def livre(its):
    return TOTAL - sum(i[2] for i in its)


def lista(nome, foco=0, topo=0, vazio=False, **k):
    t = Tela(nome=nome, **k)
    its = itens(t, vazio)
    t.barra(janela=True, **abertos(vazio))
    t.texto(titulo(t), 4, 15, "M12")
    t.hlinha(30)
    t.texto(t.tr("Memória livre", "Free memory", "Memoria libre"), 14, 34)
    t.texto(f"{livre(its)} KB", 226, 34, "M12", alinha="d")
    t.valor_barra(14, 53, 212, 100 * (TOTAL - livre(its)) // TOTAL)
    for k_, (ic, n, kb, tipo) in enumerate(its[topo:topo + 4]):
        cy, i = 67 + 18 * k_, topo + k_
        desenho(t, ic, 22, cy, 16)
        t.texto(n, 36, cy - 7, "M12" if i == foco else "R12")
        t.texto(estado(t, kb), 226, cy - 7, "R12", t.valor, "d")
        if i == foco:
            t.seletor(14, cy)
    t.rolagem(60, 72, len(its), 4, topo)
    return t


def mapa(nome, foco=0, vazio=False, **k):
    t = Tela(nome=nome, **k)
    its = itens(t, vazio)
    t.barra(janela=True, **abertos(vazio))
    n = str(livre(its))
    t.texto(n, 10, 15, "M26")
    t.texto(t.tr("KB livres", "KB free", "KB libres"), 10 + fonte("M26").largura(n) + 5, 26)
    # Um quadrado = 4 KB; 20 x 4. Primeiro o sistema, no fim o que esta livre.
    dono = [i for i in range(len(its) - 1, -1, -1) for _ in range(round(its[i][2] / 4))]
    for q in range(TOTAL // 4):
        x, y = 10 + q % 20 * 11, 47 + q // 20 * 10
        if q >= len(dono):
            t.ret(x, y, 9, 8, t.fundo, 0, t.trilho)
        else:
            t.ret(x, y, 9, 8, t.destaque if dono[q] == foco else t.trilho)
    ic, nm, kb, tipo = its[foco]
    f = t.texto(nm, 10, 89, "M12")[2]
    t.texto(estado(t, kb), f + 8, 89, "R12", t.valor)
    a = acao(t, tipo)
    if a:
        t.texto(a, 228, 89, "M12", t.destaque, "d", sublinhar=0)
    for i, (ic, *_) in enumerate(its):
        cx = 24 + 31 * i
        desenho(t, ic, cx, 120, 20 if i == foco else 16)
        if i == foco:
            t.seletor(cx - 9, 120)
    return t


def ficha(nome, foco=0, vazio=False, **k):
    t = Tela(nome=nome, **k)
    its = itens(t, vazio)
    t.barra(janela=True, **abertos(vazio))
    t.ret(0, 15, 44, 120, t.faixa)
    topo = max(0, min(foco - 1, len(its) - 4))
    for j, (ic, *_) in enumerate(its[topo:topo + 4]):
        cy = 33 + 28 * j
        desenho(t, ic, 25, cy, 20)
        if topo + j == foco:
            t.seletor(14, cy)
    ic, nm, kb, tipo = its[foco]
    t.texto(nm, 56, 20, "M14")
    if kb:
        x = t.texto(str(kb), 56, 37, "M26")[2]
        t.texto("KB", x + 5, 48)
    else:
        t.texto(estado(t, 0), 56, 40)
        t.texto(t.tr("Não usa memória", "Uses no memory", "No usa memoria"), 56, 54, "R12", t.valor)
    a = acao(t, tipo)
    if a:
        t.texto(a, 56, 76, "M12", t.destaque, sublinhar=0)
    t.hlinha(98, 56, 226)
    t.texto(t.tr("Memória livre", "Free memory", "Memoria libre"), 56, 102)
    t.texto(f"{livre(its)} KB", 226, 102, "M12", alinha="d")
    t.valor_barra(56, 122, 170, 100 * (TOTAL - livre(its)) // TOTAL)
    return t


if __name__ == "__main__":
    s = Path(sys.argv[1])
    prancha([lista("A  Lista: app pausado em foco"), lista("A  Lista: serviço em foco", 3, 2, escuro=True),
             mapa("B  Mapa: app pausado em foco"), mapa("B  Mapa: Bluetooth em foco", 4, escuro=True),
             ficha("C  Ficha: app pausado em foco"), ficha("C  Ficha: Bluetooth em foco", 4, escuro=True)],
            s / "gerenciador_propostas.png", escala=3, titulo="Gerenciador de tarefas: três caminhos")
    prancha([mapa("B  espanhol", 0, idioma="es"), mapa("B  inglês, Remote", 3, idioma="en"),
             mapa("B  nenhum app aberto", 1, vazio=True), mapa("B  Sistema, destaque amarelo", 6, destaque="#FFC107"),
             mapa("B  Sistema, amarelo, escuro", 6, destaque="#FFC107", escuro=True), lista("A  espanhol", idioma="es")],
            s / "gerenciador_variacoes.png", escala=3)

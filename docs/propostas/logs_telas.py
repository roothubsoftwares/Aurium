"""Guia "Erros" do Gerenciador de tarefas, só no modo desenvolvedor (240x135).
Rodar: python -X utf8 logs_telas.py <pasta de saida>"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import gerenciador2_telas as g
from aurium_tela import prancha


def abas(t, foco=False):
    """As quatro de hoje andam 18 px para a esquerda e a dos erros fica no canto."""
    for i in range(5):
        x, cor = 145 + 18 * i, t.destaque if i == 4 else t.valor
        if i == 1: g.grafico_ic(t, x, 17, cor)
        else: t.icone(("apps.svg", "", "power.svg", "settings_input.svg", "warning.svg")[i], x, 17, 13, cor)
        if i == 4: t.ret(x, 32, 13, 2, t.destaque)


def dados(t):
    cheia = t.tr("Memória cheia", "Out of memory", "Memoria llena")
    return [("Fórmula GT", cheia, "11:42", True), ("Fórmula GT", cheia, "10:58", True),
            (t.tr("Sistema", "System", "Sistema"), t.tr("Reiniciou", "Restarted", "Se reinició"), "09:20", True),
            ("Controle remoto", t.tr("Erro no app", "App error", "Error en la app"), t.tr("ontem", "yesterday", "ayer"), False),
            (t.tr("Sistema", "System", "Sistema"), t.tr("Lento por 2,1 s", "Slow for 2.1 s", "Lento 2,1 s"), "22/12", False),
            ("Wi-Fi", t.tr("Pouca memória", "Low memory", "Poca memoria"), "22/12", False)]


def compacta(nome, foco=0, **k):
    t = g.base(nome, **k)
    t.texto(t.tr("Erros", "Errors", "Errores"), 4, 16, "M12")
    abas(t)
    for i, (quem, oque, hora, grave) in enumerate(dados(t)):
        cy = 44 + 16 * i
        t.texto(quem, 14, cy - 7, "M12" if i == foco else "R12", max_larg=84)
        t.texto(oque, 102, cy - 7, "R12", t.vermelho if grave else t.valor, max_larg=88)
        t.texto(hora, 228, cy - 7, "R12", alinha="d")
        if i == foco: t.seletor(14, cy)
    t.rolagem(37, 94, 14, 6, 0)
    return t


def duas(nome, foco=0, **k):
    t = g.base(nome, **k)
    t.texto(t.tr("Erros", "Errors", "Errores"), 4, 16, "M12")
    abas(t)
    for i, (quem, oque, hora, grave) in enumerate(dados(t)[:3]):
        y = 37 + 32 * i
        t.icone("warning.svg", 14, y + 7, 16, t.vermelho if grave else t.valor)
        t.texto(quem, 38, y, "M12", max_larg=140)
        t.texto(hora, 226, y, "R12", t.valor, "d")
        t.texto(oque, 38, y + 14, "R12")
        if i == foco: t.seletor(14, y + 15)
    t.rolagem(37, 94, 14, 3, 0)
    return t


def ficha(nome, **k):
    t = g.base(nome, **k)
    t.icone("warning.svg", 12, 19, 20, t.vermelho)
    t.texto("Fórmula GT", 40, 20, "M14")
    t.texto("11:42", 228, 21, "R12", t.valor, "d")
    for i, (a, b) in enumerate(((t.tr("O que houve", "What happened", "Qué pasó"), t.tr("Memória cheia", "Out of memory", "Memoria llena")),
                                (t.tr("Memória livre", "Free memory", "Memoria libre"), "45 KB"),
                                (t.tr("Detalhe", "Detail", "Detalle"), t.tr("o app usava 22 KB", "the app used 22 KB", "la app usaba 22 KB")),
                                (t.tr("Antes disso", "Before that", "Antes de eso"), "OK, FN ↓, OK".replace("↓", "baixo")),
                                (t.tr("Versão", "Version", "Versión"), "0.0.13"))):
        y = 44 + 16 * i
        t.texto(a, 12, y, "R12", t.valor)
        t.texto(b, 228, y, "R12", alinha="d")
    return t


def vazia(nome, **k):
    t = g.base(nome, **k)
    t.texto(t.tr("Erros", "Errors", "Errores"), 4, 16, "M12")
    abas(t)
    t.texto(t.tr("Nenhum erro guardado", "No errors saved", "Ningún error guardado"), 120, 74, "R12", t.valor, "c")
    return t


if __name__ == "__main__":
    s = Path(sys.argv[1])
    prancha([compacta("A  Uma linha por erro"), duas("B  Duas linhas por erro"),
             compacta("A  escuro", 2, escuro=True), duas("B  escuro", 1, escuro=True),
             ficha("Enter num erro (nas duas)"), vazia("Sem erros (nas duas)")],
            s / "logs_propostas.png", escala=3, titulo="Erros: guia do modo desenvolvedor")
    prancha([duas("es", idioma="es"), duas("en", idioma="en"), compacta("es", idioma="es"), ficha("es", idioma="es", escuro=True)],
            s / "logs_idiomas.png", escala=3)

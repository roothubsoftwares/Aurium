"""Gerenciador de tarefas com quatro páginas, e o espaço dos discos no Meu M5 (240x135).
Rodar: python -X utf8 gerenciador2_telas.py <pasta de saida>"""
import math
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from gerenciador_telas import mapa  # também põe o gerador no caminho
from aurium_tela import Tela, prancha, fonte

CPU = [12, 14, 11, 18, 35, 62, 48, 30, 22, 19, 16, 15, 21, 28, 24, 18, 14, 13, 40, 78, 86, 64, 41, 33, 26, 22, 19, 17,
       16, 20, 25, 31, 27, 22, 18, 16, 15, 17, 24, 23]
MEM = [44, 44, 44, 45, 45, 60, 60, 60, 60, 59, 59, 59, 47, 47, 47, 47, 48, 48, 62, 71, 71, 71, 70, 55, 55, 55, 55, 54,
       54, 54, 54, 56, 56, 56, 56, 55, 55, 55, 55, 55]
REDE = [0, 0, 2, 3, 1, 0, 0, 0, 5, 40, 88, 95, 91, 60, 12, 2, 0, 0, 0, 1, 2, 0, 0, 0, 0, 22, 45, 30, 8, 1, 0, 0, 0, 3,
        2, 0, 0, 14, 20, 12]


def mistura(a, b, k):
    return tuple(round(x + (y - x) * k) for x, y in zip(a, b))


def grafico_ic(t, x, y, cor):
    """monitoring.svg ainda não está em img/: um desenho parecido."""
    for i, h in enumerate((4, 7, 5, 11)):
        t.ret(x + 1 + 3 * i, y + 12 - h, 2, h, cor)


def paginas(t, atual, foco=False):
    """As quatro páginas, no canto direito, sempre no mesmo lugar."""
    for i in range(4):
        x, cor = 163 + 18 * i, t.destaque if i == atual else t.valor
        if i == 0: t.icone("apps.svg", x, 17, 13, cor)
        elif i == 1: grafico_ic(t, x, 17, cor)
        elif i == 2: t.icone("power.svg", x, 17, 13, cor)
        else: t.icone("settings_input.svg", x, 17, 13, cor)
        if i == atual:
            t.ret(x, 32, 13, 2, t.destaque)
            if foco: t.ret(x - 2, 16, 17, 15, None, 2, t.cor_texto)


def base(nome, **k):
    t = Tela(nome=nome, **k)
    t.barra(janela=True, apps=["tarefas", "Icon/Raptor.png", "terminal"], na_tela=0)
    return t


def numero(t, n, legenda, larg=90):
    t.texto(n, 10, 15, "M26")
    t.texto(legenda, 10 + fonte("M26").largura(n) + 5, 26, max_larg=larg)


def area(t, v, x, y, w, h, maximo=100):
    t.ret(x, y, w, h, t.fundo, 0, t.trilho)
    for q in (1, 2, 3):
        for i in range(x + 2, x + w - 1, 4):
            t.ret(i, y + h * q // 4, 1, 1, t.trilho)
    claro = mistura(t.fundo, t.destaque, .3)
    ant = None
    for i in range(w - 2):
        p = i * (len(v) - 1) / (w - 3)
        a = v[int(p)] + (v[min(len(v) - 1, int(p) + 1)] - v[int(p)]) * (p - int(p))
        yy = y + h - 2 - round((h - 4) * min(a, maximo) / maximo)
        t.d.line((x + 1 + i, yy, x + 1 + i, y + h - 2), fill=claro)
        t.d.line((x + 1 + i, yy, x + 1 + i, max(yy, min(y + h - 2, (ant if ant is not None else yy)))), fill=t.destaque)
        if ant is not None and ant < yy:
            t.d.line((x + 1 + i, ant, x + 1 + i, yy), fill=t.destaque)
        ant = yy


def tarefas(nome, **k):
    t = mapa(nome, 3, **k)
    paginas(t, 0)
    return t


def grande(nome, qual=0, **k):
    """A: o mesmo esqueleto da tela aprovada: número, desenho e a escolha embaixo."""
    t = base(nome, **k)
    n, leg, v, det = (
        ("23", t.tr("% da CPU", "% of the CPU", "% de la CPU"), CPU, t.tr("2 núcleos · 240 MHz", "2 cores · 240 MHz", "2 núcleos · 240 MHz")),
        ("55", t.tr("% da memória", "% of memory", "% de la memoria"), MEM, t.tr("143 KB livres de 320", "143 KB free of 320", "143 KB libres de 320")),
        ("12", "KB/s", REDE, t.tr("Sinal bom · Casa", "Good signal · Casa", "Buena señal · Casa")))[qual]
    numero(t, n, leg)
    paginas(t, 1)
    area(t, v, 10, 47, 218, 48)
    t.texto(t.tr("1 minuto", "1 minute", "1 minuto"), 10, 96, "R12", t.valor)
    t.texto(det, 228, 96, "R12", alinha="d")
    for i, r in enumerate(("CPU", t.tr("Memória", "Memory", "Memoria"), "Wi-Fi")):
        t.texto(r, (24, 88, 172)[i], 116, "M12" if i == qual else "R12", foco=i == qual)
    return t


def windows(nome, qual=0, **k):
    """B: como no Windows: as três medidas à esquerda e o gráfico da escolhida à direita."""
    t = base(nome, **k)
    t.texto(t.tr("Desempenho", "Performance", "Rendimiento"), 4, 16, "M12")
    paginas(t, 1)
    for i, (r, val) in enumerate((("CPU", "23%"), (t.tr("Memória", "Memory", "Memoria"), "55%"), ("Wi-Fi", "12 KB/s"))):
        y = 38 + 32 * i
        t.texto(r, 14, y, "M12" if i == qual else "R12", foco=i == qual)
        t.texto(val, 14, y + 13, "R12", t.valor)
    area(t, (CPU, MEM, REDE)[qual], 76, 40, 152, 74)
    t.texto(("2 núcleos · 240 MHz", "143 KB livres de 320", "Sinal bom · Casa")[qual], 76, 116, "R12", t.valor)
    return t


def inicio(nome, foco=2, aviso=False, **k):
    t = base(nome, **k)
    numero(t, "102", t.tr("livres ao ligar", "free at startup", "libres al inicio"))
    paginas(t, 2)
    linhas = [("launcher/wifi.svg", "Wi-Fi", "36 KB", True), ("bluetooth.svg", "Bluetooth", "49 KB", True),
              ("hub.svg", "Aurium Remote", "45 KB", True), ("terminal", "Terminal", t.tr("Abre na tela", "Opens on screen", "Se abre"), True),
              ("Icon/Raptor.png", "Raptor", "110 KB", False)]
    for i, (ic, r, kb, on) in enumerate(linhas):
        cy = 53 + 17 * i
        if ic.endswith(".svg"): t.icone(ic, 14, cy - 6, 12)
        else: t.app(ic, 20, cy, 14)
        t.texto(r, 32, cy - 7, "M12" if i == foco else "R12")
        t.texto(kb, 206, cy - 7, "R12", t.valor, "d")
        t.chave(cy, on, 228)
        if i == foco: t.seletor(14, cy)
    t.rolagem(47, 82, 8, 5, 0)
    if aviso:
        t.popup("bloqueio", "Raptor", t.tr(
            "Não cabe na memória: faltam 22 KB. Desligue antes o Bluetooth (49 KB) ou o Aurium Remote (45 KB).",
            "Not enough memory: 22 KB short. First turn off Bluetooth (49 KB) or Aurium Remote (45 KB).",
            "No cabe en la memoria: faltan 22 KB. Apaga antes Bluetooth (49 KB) o Aurium Remote (45 KB)."))
    return t


def aparelhos(nome, foco=0, erro=True, **k):
    t = base(nome, **k)
    ok, sem = "OK", t.tr("Testar", "Test", "Probar")
    ls = [("hard_disk.svg", t.tr("Cartão SD", "SD card", "Tarjeta SD"), t.tr("Com erro", "Error", "Con error") if erro else ok),
          ("launcher/wifi.svg", "Wi-Fi", ok), ("bluetooth.svg", "Bluetooth", ok),
          ("desktop_windows_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", t.tr("Tela", "Screen", "Pantalla"), ok),
          ("battery.svg", t.tr("Bateria", "Battery", "Batería"), ok),
          ("launcher/volume_up.svg", t.tr("Alto-falante", "Speaker", "Altavoz"), sem)]
    t.texto(t.tr("Dispositivos", "Devices", "Dispositivos"), 4, 16, "M12")
    paginas(t, 3)
    for i, (ic, r, v) in enumerate(ls):
        cy = 44 + 16 * i
        ruim = erro and i == 0
        t.icone(ic, 14, cy - 6, 12)
        t.texto(r, 30, cy - 7, "M12" if i == foco else "R12")
        cor = t.vermelho if ruim else t.destaque if v == sem else t.valor
        x = t.texto(v, 226, cy - 7, "M12" if ruim else "R12", cor, "d")[0]
        if ruim: t.icone("warning.svg", x - 17, cy - 7, 14, t.vermelho)
        if i == foco: t.seletor(14, cy)
    t.rolagem(37, 94, 11, 6, 0)
    return t


def ficha(nome, erro=False, **k):
    t = base(nome, **k)
    if erro:
        t.icone("hard_disk.svg", 12, 19, 20)
        t.texto(t.tr("Cartão SD", "SD card", "Tarjeta SD"), 40, 20, "M14")
        t.icone("warning.svg", 12, 46, 14, t.vermelho)
        t.texto("O cartão parou de responder", 32, 46, "M12", t.vermelho)
        t.paragrafo("Desligue o aparelho, tire o cartão e coloque de novo. Se continuar, teste outro cartão.", 12, 64, 212)
        t.botoes(["Testar de novo"], 114, 228, 0)
        return t
    t.icone("bluetooth.svg", 12, 19, 20)
    t.texto("Bluetooth", 40, 20, "M14")
    t.texto("OK", 228, 21, "M12", t.destaque, "d")
    for i, (a, b) in enumerate(((t.tr("Versão", "Version", "Versión"), "Bluetooth 5 (LE)"), (t.tr("Antena", "Antenna", "Antena"), t.tr("a mesma do Wi-Fi", "shared with Wi-Fi", "la misma del Wi-Fi")),
                                (t.tr("Programa", "Software", "Programa"), t.tr("vem no Aurium 0.0.13", "part of Aurium 0.0.13", "incluido en Aurium 0.0.13")),
                                (t.tr("Atualização", "Update", "Actualización"), t.tr("em dia", "up to date", "al día")))):
        y = 44 + 17 * i
        t.texto(a, 12, y, "R12", t.valor)
        t.texto(b, 228, y, "R12", alinha="d")
    t.botoes([t.tr("Testar", "Test", "Probar")], 114, 228, 0)
    return t


def disco(nome, lista=False, **k):
    t = Tela(nome=nome, **k)
    n = [("disco", t.tr("Memória interna", "Internal storage", "Memoria interna")), ("disco", t.tr("Cartão SD", "SD card", "Tarjeta SD"))]
    li = [t.tr("1,2 MB livres", "1.2 MB free", "1,2 MB libres"), t.tr("11,6 GB livres", "11.6 GB free", "11,6 GB libres")]
    if lista:
        t.pasta(t.tr("Meu M5", "My M5", "Mi M5"), n, 1, lista=True, apps=["meu_m5"], na_tela=0)
        for i, (s, p) in enumerate(zip(li, (54, 22))):
            t.texto(s, 226, 35 + 20 * i, "R12", t.valor, "d")
    else:
        n[1] = (n[1][0], n[1][1] + " · " + t.tr("11,6 GB livres de 14,8", "11.6 GB free of 14.8", "11,6 GB libres de 14,8"))
        t.pasta(t.tr("Meu M5", "My M5", "Mi M5"), n, 1, apps=["meu_m5"], na_tela=0)
    return t


def detalhe(nome, **k):
    t = disco(nome, **k)
    t.popup("info", t.tr("Cartão SD", "SD card", "Tarjeta SD"), "")
    for i, (a, b) in enumerate(((t.tr("Livre", "Free", "Libre"), "11,6 GB"), (t.tr("Usado", "Used", "Usado"), "3,2 GB"), ("Total", "14,8 GB"))):
        t.texto(a, 54, 28 + 16 * i, "R12", t.valor)
        t.texto(b, 206, 28 + 16 * i, "M12", alinha="d")
    t.valor_barra(54, 86, 152, 22, 6)
    return t


if __name__ == "__main__":
    s = Path(sys.argv[1])
    prancha([grande("A  CPU"), windows("B  CPU"), grande("A  Memória, escuro", 1, escuro=True), windows("B  Wi-Fi, escuro", 2, escuro=True)],
            s / "gerenciador2_desempenho.png", escala=3, titulo="Desempenho: dois caminhos")
    prancha([tarefas("1  Tarefas (a de hoje, com as páginas)"), grande("2  Desempenho"),
             inicio("3  Ao ligar"), inicio("3  Quando não cabe", 4, True),
             aparelhos("4  Dispositivos, com um erro"), ficha("4  O cartão com erro", True),
             ficha("4  Bluetooth"), aparelhos("4  Tudo certo, escuro", 1, False, escuro=True)],
            s / "gerenciador2_paginas.png", escala=3, titulo="Gerenciador de tarefas: quatro páginas")
    prancha([disco("Meu M5 em blocos"), disco("Meu M5 em lista", True), detalhe("Detalhes"), detalhe("Detalhes, escuro", escuro=True)],
            s / "gerenciador2_discos.png", escala=3, titulo="Quanto espaço tem em cada disco")
    prancha([grande("es", 0, idioma="es"), grande("en", 1, idioma="en"), inicio("es", idioma="es"), inicio("en amarelo", idioma="en", destaque="#FFC107"),
             inicio("es aviso", 4, True, idioma="es"), aparelhos("es", idioma="es"), ficha("es", idioma="es"), disco("es", idioma="es")],
            s / "gerenciador2_idiomas.png", escala=3)

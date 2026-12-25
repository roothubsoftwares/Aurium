"""Gera os recursos embutidos no firmware do Aurium (CLAUDE.md, seções 5 e 10).

Uso (na pasta firmware/):  python tools/gerar_recursos.py

Saída em src/recursos/gerado/ (não editar à mão; rodar de novo depois de mudar algo):
  - fontes Roboto em VLW (o formato de fonte suavizada da M5GFX): 10, 12, 14, 18 e 40 px
  - wallpapers 240x135 em RGB565 big-endian (a ordem de bytes da tela), os mesmos bytes
    dos arquivos .raw do SD: locked.raw (bloqueio) e dashboard.raw (área de trabalho)

Depois vira parte da CLI `aurium` (seção 12.5).
"""
from __future__ import annotations

import hashlib
import struct
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

RAIZ = Path(__file__).resolve().parents[1]          # firmware/
PROJETO = RAIZ.parent                               # raiz do Aurium
FONTE_TTF = RAIZ / "fontes" / "Roboto-variavel.ttf"
POPPINS_MEDIUM = RAIZ / "fontes" / "Poppins-Medium.ttf"  # OFL (fontes/OFL-Poppins.txt)
SAIDA = RAIZ / "src" / "recursos" / "gerado"

# Caracteres das fontes de texto: ASCII, Latin-1 (acentos de pt e es, °, ¿, ¡) e alguns extras.
TEXTO = [c for c in range(0x20, 0x7F)] + [c for c in range(0xA0, 0x100)] + [0x2022, 0x2026, 0x2212]  # •, …, − (UTC−03:00)
DIGITOS = [ord(c) for c in "0123456789:-"]

# nome, tamanho em px, peso, caracteres
FONTES = [
    ("roboto_12", 12, b"Regular", TEXTO),
    ("roboto_14", 14, b"Regular", TEXTO),
    ("roboto_18", 18, b"Medium", TEXTO),
    ("roboto_40", 40, b"Medium", DIGITOS),  # só a hora da tela de bloqueio
    ("roboto_22", 22, b"Regular", TEXTO),   # boas-vindas do setup (2026-12-19)
    ("poppins_12", 12, None, TEXTO),        # "auriumOS" das boas-vindas (Poppins Medium)
    ("roboto_m12", 12, b"Medium", TEXTO),   # títulos do setup e botões (Ok, Não, Pular...)
    ("roboto_m8", 8, b"Medium", [ord(c) for c in "Fn0123456789%-"]),  # só o indicador "Fn" (6 px de altura)
    ("roboto_34", 34, b"Medium", DIGITOS),  # hora da tela de bloqueio (2026-12-20)
    # Texto padrão (2026-12-22): título, informação e leitura nos três tamanhos (ui/estilo.h).
    ("roboto_m14", 14, b"Medium", TEXTO), ("roboto_16", 16, b"Regular", TEXTO), ("roboto_m16", 16, b"Medium", TEXTO),
    ("roboto_26", 26, b"Medium", DIGITOS),  # a hora do Status
    # Terminal (2026-12-21): Ubuntu Mono, a fonte do terminal do Ubuntu (Ubuntu Font Licence,
    # fontes/UFL.txt). O negrito é o "conta@M5" do prompt e as pastas do ls.
    ("ubuntu_12", 12, RAIZ / "fontes" / "UbuntuMono-Regular.ttf", TEXTO),
    ("ubuntu_b12", 12, RAIZ / "fontes" / "UbuntuMono-Bold.ttf", TEXTO),
]

# Wallpapers do sistema: Aurium Mountain (2026-12-22, tools/gerar_montanhas.py), na ordem da
# tela Personalizar → Tela de fundo. O primeiro é o padrão da área de trabalho e o segundo, o
# do bloqueio (sem ele no cartão, o primeiro serve para os dois).
WALLPAPERS = [(f"wallpaper_{n}", PROJETO / "img" / "wallpaper" / "mountain" / f"{n}.png")
              for n in ("alvorada", "noite", "dia", "dourado", "nevoa", "aurora")]
# Só este fica no firmware (2026-12-23, CLAUDE.md 13.1). Os outros vão para
# pacotes/wallpapers/*.raw e o aparelho os baixa para o cartão (core/pacotes.cpp).
NO_FIRMWARE = ("wallpaper_alvorada",)

LARGURA, ALTURA = 240, 135

# Ícones com transparência da área de trabalho e da barra (img/Icon/, 2026-12-19): 4 bytes
# de cabeçalho (largura, altura, 0, 0) e, por pixel, RGB565 big-endian + alfa (3 bytes). O
# firmware mistura com o wallpaper (ou a cor da barra) na hora. nome, arquivo
def icone_grande(nome: str) -> str:
    pasta = "sistema" if (PROJETO / "img" / "Icon" / "sistema" / f"{nome}.png").exists() else "new Icons"
    return f"{pasta}/{nome}.png"


ICONES_ALFA = [
    # Os ícones do sistema (~512 px, 2026-12-22): os do mantenedor em img/Icon/new Icons/ e os
    # de img/Icon/sistema/, desenhados por tools/desenhar_icones.py (icone_grande). Cada tamanho sai do mesmo
    # desenho. Um número = sem a margem, com o lado maior nesse tamanho; uma tupla (w, h) = o
    # mesmo, centrado num quadro (as listas contam com um quadro de tamanho fixo).
    *[(f"{pre}_{n}{suf}", icone_grande(arq), tam)
      for pre, suf, tam in (("ic", "", (36, 36)), ("ic", "_20", (20, 20)), ("ic", "_p", 10),  # listas e barra
                            ("dk", "", 16), ("dk", "_f", 20))                                 # dock e em foco
      for n, arq in (("meu_m5", "computador"), ("lixeira", "lixeira_vazia"), ("lixeira_cheia", "lixeira_cheia"),
                     ("arquivos", "pasta_cheia"), ("remote", "Aurium Remote"), ("config", "engrenagem"),
                     ("loja", "loja"), ("terminal", "terminal"),
                     ("instalador", "instalador"), ("tarefas", "tarefas"),
                     ("mensagens", "mensagens"))],
    # Janela padrão (ui/pasta.h): blocos (20 px) e lista (16 px)
    *[(f"pt_{n}_{lado}", icone_grande(arq), lado) for lado in (20, 16) for n, arq in (
        ("pasta", "pasta_cheia"), ("vazia", "pasta_vazia"), ("arquivo", "arquivo"), ("texto", "texto"), ("disco", "disco"))],
    # Instalação (2026-12-23): desenhados por tools/desenhar_icones.py
    *[(f"su_{n}", icone_grande(f"su_{n}"), 56 if n == "aparelho" else 48) for n in (
        "idioma", "aparencia", "wifi", "conta", "senha", "relogio", "aparelho", "atualizar", "restaurar")],
]


# Ícones do pop-up (seção 5, 2026-12-19): máscaras de cobertura (1 byte por pixel), pintadas
# pelo firmware na cor da categoria e do tema. nome, arquivo, (largura, altura)
MASCARAS = [
    # A logo é uma máscara: o firmware a pinta em cor::DESTAQUE (ui/cores.h).
    ("logo_boot", "Login_Aurium.svg", (74, 73)),
    ("su_info", "i.svg", (12, 12)),  # botão de ajuda da instalação
    ("pop_alerta", "warning.svg", (32, 32)),
    ("pop_erro", "cancel.svg", (32, 32)),
    ("pop_bloqueio", "block.svg", (32, 32)),
    ("pop_sucesso", "priority.svg", (32, 32)),
    ("pop_info", "info.svg", (33, 33)),
    ("pop_fechar", "close_small.svg", (14, 14)),
    ("ic_download", "Icon/download.svg", (11, 11)),  # barra: atualização disponível
    ("ic_wifi", "Icon/wifiBar.svg", (11, 11)),
    ("ic_volume", "volume.svg", (11, 11)),
    # janela padrão e Status (2026-12-22)
    ("pt_lista", "list_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", (15, 15)), ("pt_blocos", "apps.svg", (15, 15)),
    ("pt_buscar", "search.svg", (13, 13)), ("pt_mais", "more_vert.svg", (13, 13)),
    ("st_wifi", "launcher/wifi.svg", (12, 12)), ("st_bt", "bluetooth.svg", (12, 12)),
    ("st_bt_off", "bluetooth_disabled.svg", (12, 12)), ("st_msg", "sms.svg", (12, 12)),
    ("st_remote", "hub.svg", (12, 12)),
    # Gerenciador de tarefas (2026-12-23): os serviços, fora do foco e em foco
    ("tf_remote", "hub.svg", (14, 14)), ("tf_remote_f", "hub.svg", (18, 18)),
    ("tf_bt", "bluetooth.svg", (14, 14)), ("tf_bt_f", "bluetooth.svg", (18, 18)),
    ("tf_wifi", "launcher/wifi.svg", (14, 14)), ("tf_wifi_f", "launcher/wifi.svg", (18, 18)),
    ("tf_sistema", "deployed_code.svg", (14, 14)), ("tf_sistema_f", "deployed_code.svg", (18, 18)),
    ("tf_radio", "music_note.svg", (14, 14)), ("tf_radio_f", "music_note.svg", (18, 18)),
    # as páginas dele, e os Dispositivos (na lista e na ficha)
    ("tg_tarefas", "apps.svg", (13, 13)), ("tg_ligar", "power.svg", (13, 13)), ("tg_disp", "settings_input.svg", (13, 13)),
    ("dv_alerta", "warning.svg", (14, 14)), ("dv_teclado", "keyboard.svg", (12, 12)),
    ("dv_usb", "settings_input.svg", (12, 12)), ("dv_mic", "music_note.svg", (12, 12)),
    ("dg_disco", "hard_disk.svg", (20, 20)), ("dg_wifi", "launcher/wifi.svg", (20, 20)), ("dg_bt", "bluetooth.svg", (20, 20)),
    ("dg_tela", "desktop_windows_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", (20, 20)), ("dg_bateria", "battery.svg", (20, 20)), ("dg_som", "launcher/volume_up.svg", (20, 20)),
    ("dg_mic", "music_note.svg", (20, 20)), ("dg_ir", "launcher/brightness_5.svg", (20, 20)), ("dg_cpu", "deployed_code.svg", (20, 20)),
    ("dg_teclado", "keyboard.svg", (20, 20)), ("dg_usb", "settings_input.svg", (20, 20)),
    # Aurium Remote (2026-12-23)
    ("rm_pc", "desktop_windows_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", (24, 24)),
    ("rm_teclado", "keyboard.svg", (26, 26)), ("rm_disco", "hard_disk.svg", (24, 24)),
    ("rm_disco_g", "hard_disk.svg", (40, 40)), ("rm_seguro", "lock.svg", (10, 10)),
    ("st_volume", "launcher/volume_up.svg", (10, 10)), ("st_brilho", "brightness.svg", (10, 10)),
    # janela de pastas (2026-12-19): o desenho fica com ~10 px no quadro
    ("jan_minimizar", "minimize.svg", (20, 20)),
    ("jan_fechar", "close_small.svg", (20, 20)),
    ("jan_buscar", "search.svg", (14, 14)),
    ("jan_mais", "more_vert.svg", (14, 14)),
    # Personalizar (2026-12-20)
    ("ps_imagem", "image.svg", (12, 12)), ("ps_cores", "palette.svg", (12, 12)),
    ("ps_brilho", "brightness.svg", (12, 12)), ("ps_dev", "code_xml.svg", (12, 12)),
    ("ps_bloqueio", "desktop_windows_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", (12, 12)),
    ("ps_escolher", "image_search.svg", (12, 12)), ("ps_contraste", "contrast.svg", (12, 12)),
    ("cf_bateria", "battery.svg", (12, 12)),
    # Bateria (2026-12-21)
    ("bt_carga", "battery_charging_50.svg", (12, 12)), ("bt_consumo", "electrical_services.svg", (12, 12)),
    ("bt_barra", "width_full.svg", (12, 12)), ("bt_saude", "health_and_safety.svg", (12, 12)),
    ("bt_plugue", "electrical_services.svg", (10, 10)), ("bt_agora", "battery_charging_50.svg", (10, 10)),
    ("bt_aparelho", "M5Cardputer.svg", (12, 12)),
    # Clima da tela de bloqueio (Material Symbols, 2026-12-20)
    ("clima_sol", "clima/sunny.svg", (14, 14)),
    ("clima_lua", "clima/clear_night.svg", (14, 14)),
    ("clima_poucas_dia", "clima/partly_cloudy_day.svg", (14, 14)),
    ("clima_poucas_noite", "clima/partly_cloudy_night.svg", (14, 14)),
    ("clima_nuvem", "clima/cloud.svg", (14, 14)),
    ("clima_neblina", "clima/foggy.svg", (14, 14)),
    ("clima_chuva", "clima/rainy.svg", (14, 14)),
    ("clima_neve", "clima/weather_snowy.svg", (14, 14)),
    ("clima_tempestade", "clima/thunderstorm.svg", (14, 14)),
    ("ic_energia", "power.svg", (12, 12)),
    # Menu do Launcher (Material Symbols preenchidos, 2026-12-20)
    ("lan_apps", "launcher/apps.svg", (12, 12)),
    # painel de energia (2026-12-20)
    ("en_desligar", "power.svg", (12, 12)), ("en_reiniciar", "refresh.svg", (12, 12)),
    ("en_dormir", "bedtime.svg", (12, 12)), ("en_bloquear", "lock.svg", (12, 12)),
    ("en_conta", "account_circle.svg", (12, 12)),
    # menu ⋮ das pastas e da Lixeira (2026-12-20)
    ("mn_colar", "menu/content_paste.svg", (12, 12)), ("mn_nova_pasta", "create_new_folder.svg", (12, 12)),
    ("mn_selecionar", "select.svg", (12, 12)), ("mn_desselecionar", "menu/deselect.svg", (12, 12)),
    ("mn_selecionar_tudo", "select_all.svg", (12, 12)), ("mn_mover", "drag_pan.svg", (12, 12)),
    ("mn_excluir", "delete.svg", (12, 12)), ("mn_excluir_def", "delete_forever.svg", (12, 12)),
    ("mn_recortar", "content_cut.svg", (12, 12)), ("mn_copiar", "copy.svg", (12, 12)),
    ("mn_renomear", "edit_line.svg", (12, 12)), ("mn_atalho", "menu/add_to_home_screen.svg", (12, 12)),
    ("mn_detalhes", "menu/info_menu.svg", (12, 12)), ("mn_restaurar", "undo.svg", (12, 12)),
    # menu principal das Configurações (2026-12-20), na ordem dos itens
    ("cf_bluetooth", "bluetooth.svg", (12, 12)), ("cf_wifi", "launcher/wifi.svg", (12, 12)),
    ("cf_personalizar", "palette.svg", (12, 12)), ("cf_apps", "deployed_code.svg", (12, 12)),
    ("cf_data", "calendar_clock.svg", (12, 12)), ("cf_idioma", "translate.svg", (12, 12)),
    ("cf_acess", "accessibility_new_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", (12, 12)),
    ("cf_som", "volume.svg", (12, 12)), ("cf_tela", "brightness.svg", (12, 12)),
    ("cf_entradas", "keyboard.svg", (12, 12)),
    ("cf_armaz", "hard_disk.svg", (12, 12)), ("cf_update", "downloadBar.svg", (12, 12)),
    ("cf_sistema", "settings.svg", (12, 12)), ("cf_usuarios", "account_circle.svg", (12, 12)),
    # força do sinal das redes do Wi-Fi (2026-12-20): 1, 2 e 3 barras
    ("wf_sinal1", "signal_1.svg", (12, 12)), ("wf_sinal2", "signal_2.svg", (12, 12)), ("wf_sinal3", "signal_3.svg", (12, 12)),
    ("lan_notificacoes", "launcher/chat_bubble.svg", (12, 12)),
    ("lan_brilho", "launcher/brightness_5.svg", (12, 12)),
    ("lan_volume", "launcher/volume_up.svg", (12, 12)),
    ("lan_wifi", "launcher/wifi.svg", (12, 12)),
    ("lan_config", "launcher/settings.svg", (12, 12)),  # botão de energia das telas de login (2026-12-20)       # barra: Wi-Fi conectado  # o X fica com ~6 px, como na referência
]


def _caminhos_svg(d: str) -> list[list[tuple[float, float]]]:
    """Lê o atributo d de um <path> (M L H V C Z, absolutos e relativos) em polígonos."""
    import re
    tokens = re.findall(r"[MmLlHhVvCcQqTtZz]|-?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?", d)
    i, cmd = 0, None
    x = y = x0 = y0 = 0.0
    qc = None  # último ponto de controle de Q/T (para o T refletir)
    subs: list[list[tuple[float, float]]] = []
    atual: list[tuple[float, float]] = []

    def num() -> float:
        nonlocal i
        v = float(tokens[i]); i += 1
        return v

    while i < len(tokens):
        t = tokens[i]
        if t.isalpha():
            cmd = t; i += 1
            if cmd in "Zz":
                if atual: subs.append(atual)
                atual = []; x, y = x0, y0
                continue
        rel = cmd.islower()
        c = cmd.upper()
        if c == "M":
            nx, ny = num(), num()
            x, y = (x + nx, y + ny) if rel else (nx, ny)
            if atual: subs.append(atual)
            atual = [(x, y)]; x0, y0 = x, y
            cmd = "l" if rel else "L"   # pares seguintes ao M são linhas
        elif c == "L":
            nx, ny = num(), num()
            x, y = (x + nx, y + ny) if rel else (nx, ny)
            atual.append((x, y))
        elif c == "H":
            nx = num(); x = x + nx if rel else nx; atual.append((x, y))
        elif c == "V":
            ny = num(); y = y + ny if rel else ny; atual.append((x, y))
        elif c == "C":
            p = [num() for _ in range(6)]
            if rel:
                p = [p[0] + x, p[1] + y, p[2] + x, p[3] + y, p[4] + x, p[5] + y]
            for k in range(1, 17):  # curva de Bézier cúbica em 16 segmentos
                s = k / 16; m = 1 - s
                atual.append((m**3 * x + 3 * m * m * s * p[0] + 3 * m * s * s * p[2] + s**3 * p[4],
                              m**3 * y + 3 * m * m * s * p[1] + 3 * m * s * s * p[3] + s**3 * p[5]))
            x, y = p[4], p[5]
        elif c in "QT":  # Bézier quadrática (os SVGs do Material Symbols usam q e t)
            if c == "Q":
                p = [num() for _ in range(4)]
                if rel:
                    p = [p[0] + x, p[1] + y, p[2] + x, p[3] + y]
                cx, cy, ex, ey = p
            else:
                ex, ey = num(), num()
                if rel:
                    ex, ey = ex + x, ey + y
                cx, cy = (2 * x - qc[0], 2 * y - qc[1]) if qc else (x, y)
            for k in range(1, 13):
                s = k / 12; m = 1 - s
                atual.append((m * m * x + 2 * m * s * cx + s * s * ex, m * m * y + 2 * m * s * cy + s * s * ey))
            x, y = ex, ey
            qc = (cx, cy)
            continue
        else:
            raise ValueError(f"comando SVG não suportado: {cmd}")
        qc = None
    if atual: subs.append(atual)
    return subs


def gerar_logo(caminho: Path, tamanho: tuple[int, int], fundo: tuple[int, int, int],
               mascara: bool = False) -> bytes:
    """Rasteriza os <path> do SVG (regra par-ímpar) em 8x e reduz, para suavizar as bordas.
    mascara=True devolve só a cobertura (1 byte por pixel, 0 a 255): o firmware pinta na cor
    do tema na hora de desenhar."""
    if mascara:
        img = _rasterizar(caminho, tamanho, (0, 0, 0), (255, 255, 255))
        return img.convert("L").tobytes()
    return para_rgb565(_rasterizar(caminho, tamanho, fundo, None))


def _rasterizar(caminho: Path, tamanho: tuple[int, int], fundo: tuple[int, int, int],
                cor_unica: tuple[int, int, int] | None) -> Image.Image:
    import re
    import xml.etree.ElementTree as ET
    raiz = ET.parse(caminho).getroot()
    vb = [float(v) for v in raiz.get("viewBox").split()]
    estilo = "".join(raiz.itertext())
    # Classes do CorelDRAW: .filN {fill:#...} e .strN {stroke:#...;stroke-width:...}
    cores = {m[0]: m[1] for m in re.findall(r"\.(\w+)\s*\{fill:(#[0-9A-Fa-f]{6})", estilo)}
    tracos = {m[0]: (m[1], float(m[2])) for m in
              re.findall(r"\.(\w+)\s*\{stroke:(#[0-9A-Fa-f]{6});stroke-width:([\d.]+)", estilo)}
    ss = 8
    W, H = tamanho[0] * ss, tamanho[1] * ss
    esc = min(W / vb[2], H / vb[3])
    dx, dy = (W - vb[2] * esc) / 2, (H - vb[3] * esc) / 2
    img = Image.new("RGB", (W, H), fundo)
    for el in raiz.iter():
        if not el.tag.endswith("path"):
            continue
        classes = el.get("class", "").split()
        traco = next((tracos[c] for c in classes if c in tracos), None)
        if traco:  # contorno (fill:none): linha com a largura do stroke-width
            rgb = cor_unica or tuple(int(traco[0][k:k + 2], 16) for k in (1, 3, 5))
            larg = max(1, round(traco[1] * esc))
            m = Image.new("1", (W, H), 0)
            for sub in _caminhos_svg(el.get("d")):
                pts = [((px - vb[0]) * esc + dx, (py - vb[1]) * esc + dy) for px, py in sub]
                ImageDraw.Draw(m).line(pts + pts[:1], fill=1, width=larg, joint="curve")
            img.paste(Image.new("RGB", (W, H), rgb), (0, 0), m.convert("L"))
            continue
        cor = next((cores[c] for c in classes if c in cores), raiz.get("fill") or "#000000")
        if len(cor) == 4:  # #333 → #333333
            cor = "#" + "".join(ch * 2 for ch in cor[1:])
        rgb = cor_unica or tuple(int(cor[k:k + 2], 16) for k in (1, 3, 5))
        mascara = Image.new("1", (W, H), 0)
        for sub in _caminhos_svg(el.get("d")):
            pts = [((px - vb[0]) * esc + dx, (py - vb[1]) * esc + dy) for px, py in sub]
            if len(pts) < 3:
                continue
            m = Image.new("1", (W, H), 0)
            ImageDraw.Draw(m).polygon(pts, fill=1)
            mascara = ImageChops.logical_xor(mascara, m)  # par-ímpar: os furos do "a"
        img.paste(Image.new("RGB", (W, H), rgb), (0, 0), mascara.convert("L"))
    return img.resize(tamanho, Image.BOX)


def gerar_vlw(tamanho: int, peso, codigos: list[int]) -> bytes:
    """Monta um arquivo VLW (formato do Processing, lido por VLWfont::loadFont).
    peso None = Poppins Medium (arquivo estático, sem variações)."""
    if isinstance(peso, Path):  # um arquivo de fonte estático (Ubuntu Mono)
        fonte = ImageFont.truetype(str(peso), tamanho)
    elif peso is None:
        fonte = ImageFont.truetype(str(POPPINS_MEDIUM), tamanho)
    else:
        fonte = ImageFont.truetype(str(FONTE_TTF), tamanho)
        fonte.set_variation_by_name(peso)
    ascent, descent = fonte.getmetrics()

    glifos = []
    for cp in sorted(set(codigos)):
        ch = chr(cp)
        avanco = round(fonte.getlength(ch))
        x0, y0, x1, y1 = fonte.getbbox(ch, anchor="ls")  # relativo à linha de base
        w, h = x1 - x0, y1 - y0
        if cp == 0x20 or w <= 0 or h <= 0:
            glifos.append((cp, 0, 0, avanco, 0, 0, b""))
            continue
        img = Image.new("L", (w, h), 0)
        ImageDraw.Draw(img).text((-x0, -y0), ch, font=fonte, fill=255, anchor="ls")
        glifos.append((cp, h, w, avanco, -y0, x0, img.tobytes()))

    out = bytearray()
    out += struct.pack(">6i", len(glifos), 11, tamanho, 0, ascent, descent)
    for cp, h, w, avanco, dy, dx, _ in glifos:
        out += struct.pack(">7i", cp, h, w, avanco, dy, dx, 0)
    for *_, bitmap in glifos:
        out += bitmap
    return bytes(out)


def para_rgb565(img: Image.Image) -> bytes:
    out = bytearray()
    px = img.tobytes()
    for i in range(0, len(px), 3):
        r, g, b = px[i], px[i + 1], px[i + 2]
        v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        out += struct.pack(">H", v)
    return bytes(out)


def gerar_rgb565(caminho: Path) -> bytes:
    img = Image.open(caminho).convert("RGB")
    if img.size != (LARGURA, ALTURA):  # a imagem original tem 239x135: estica 1 px
        img = img.resize((LARGURA, ALTURA), Image.LANCZOS)
    return para_rgb565(img)


def gerar_icone_alfa(caminho: Path, tamanho: tuple[int, int] | int) -> bytes:
    img = Image.open(caminho).convert("RGBA")
    img = img.crop(img.getbbox())
    lado = tamanho if isinstance(tamanho, int) else max(tamanho)
    k = lado / max(img.size)
    # Reduz com o alfa pré-multiplicado, para a borda não escurecer.
    img = img.convert("RGBa").resize((max(1, round(img.width * k)), max(1, round(img.height * k))), Image.LANCZOS).convert("RGBA")
    if not isinstance(tamanho, int):
        quadro = Image.new("RGBA", tamanho)
        quadro.paste(img, ((tamanho[0] - img.width) // 2, (tamanho[1] - img.height) // 2))
        img = quadro
    w, h = img.size
    saida = bytearray([w, h, 0, 0])
    for r, g, b, a in img.getdata():
        v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        saida += bytes([v >> 8, v & 0xFF, a])
    return bytes(saida)


def gerar_mascara_png(caminho: Path, quadro: int, lado: int) -> bytes:
    """A cobertura de um PNG de uma cor só, com o lado maior em 'lado', no centro do quadro."""
    a = Image.open(caminho).convert("RGBA").getchannel("A")
    a = a.crop(a.getbbox())
    k = lado / max(a.size)
    a = a.resize((round(a.width * k), round(a.height * k)), Image.LANCZOS)
    img = Image.new("L", (quadro, quadro), 0)
    img.paste(a, ((quadro - a.width) // 2, (quadro - a.height) // 2))
    return img.tobytes()


def escrever_cpp(nome: str, dados: bytes, origem: str) -> None:
    linhas = [
        f"// Gerado por tools/gerar_recursos.py a partir de {origem}. Não editar.",
        "#include <stddef.h>",
        "#include <stdint.h>",
        f"extern const uint8_t {nome}[];",
        f"extern const size_t {nome}_tam;",
        f"const uint8_t {nome}[] = {{",
    ]
    for i in range(0, len(dados), 24):
        linhas.append("  " + ",".join(f"0x{b:02x}" for b in dados[i:i + 24]) + ",")
    linhas.append("};")
    linhas.append(f"const size_t {nome}_tam = sizeof({nome});")
    (SAIDA / f"{nome}.cpp").write_text("\n".join(linhas) + "\n", encoding="utf-8")


def main() -> None:
    SAIDA.mkdir(parents=True, exist_ok=True)
    nomes = []
    for nome, tamanho, peso, codigos in FONTES:
        dados = gerar_vlw(tamanho, peso, codigos)
        desc = peso.stem if isinstance(peso, Path) else "Poppins Medium" if peso is None else f"Roboto {peso.decode()}"
        escrever_cpp(f"fonte_{nome}", dados, f"{desc} {tamanho} px")
        nomes.append(f"fonte_{nome}")
        print(f"fonte_{nome}: {len(codigos)} glifos, {len(dados) / 1024:.1f} KB")
    for nome, caminho in WALLPAPERS:
        dados = gerar_rgb565(caminho)
        if nome in NO_FIRMWARE:
            escrever_cpp(nome, dados, f"img/{caminho.name}")
            nomes.append(nome)
            print(f"{nome}: {len(dados) / 1024:.1f} KB")
        else:
            raw = PROJETO / "pacotes" / "wallpapers" / f"{caminho.stem}.raw"
            raw.parent.mkdir(parents=True, exist_ok=True)
            raw.write_bytes(dados)
            (SAIDA / f"{nome}.cpp").unlink(missing_ok=True)
            print(f"{raw.name}: {hashlib.sha256(dados).hexdigest()} (para core/pacotes.cpp)")

    for nome, lado, tam in (("dk_editar", 18, 15), ("dk_editar_f", 23, 19)):  # Editar, no dock
        dados = gerar_mascara_png(PROJETO / "img" / "Icon" / "new Icons" / "more.png", lado, tam)
        escrever_cpp(nome, dados, f"img/Icon/new Icons/more.png ({lado}x{lado}, máscara)")
        nomes.append(nome)

    for nome, arquivo, tam in ICONES_ALFA:
        dados = gerar_icone_alfa(PROJETO / "img" / "Icon" / arquivo, tam)
        escrever_cpp(nome, dados, f"img/Icon/{arquivo} ({dados[0]}x{dados[1]}, com alfa)")
        nomes.append(nome)
        print(f"{nome}: {dados[0]}x{dados[1]} (alfa)")

    for nome, arquivo, tamanho in MASCARAS:
        dados = gerar_logo(PROJETO / "img" / arquivo, tamanho, (0, 0, 0), mascara=True)
        escrever_cpp(nome, dados, f"img/{arquivo} ({tamanho[0]}x{tamanho[1]}, máscara)")
        nomes.append(nome)
        print(f"{nome}: {tamanho[0]}x{tamanho[1]} (máscara)")

    # Letreiro "aurium" da tela de desligar (2026-12-20): Poppins Medium 20, recortado no
    # que tem tinta, como máscara (os 2 primeiros bytes são a largura e a altura).
    fp = ImageFont.truetype(str(RAIZ / "fontes" / "Poppins-Medium.ttf"), 20)
    x0, y0, x1, y1 = fp.getbbox("aurium", anchor="la")
    img = Image.new("L", (x1 - x0, y1 - y0), 0)
    ImageDraw.Draw(img).text((-x0, -y0), "aurium", font=fp, fill=255, anchor="la")
    dados = bytes([img.width, img.height]) + img.tobytes()
    escrever_cpp("letreiro_aurium", dados, f"\"aurium\" em Poppins Medium 20 ({img.width}x{img.height}, máscara)")
    nomes.append("letreiro_aurium")
    print(f"letreiro_aurium: {img.width}x{img.height}")

    # O "a" do Launcher na barra (2026-12-22): 8x8, máscara, do logo.
    a = Image.open(PROJETO / "img" / "logo_a.png").convert("RGBA")
    alfa = a.getchannel("A")
    if alfa.getextrema()[0] == 255:
        alfa = a.convert("L").point(lambda v: 255 - v)
    alfa = alfa.crop(alfa.getbbox()).resize((8, 8), Image.LANCZOS).point(lambda v: min(255, int(v * 1.15)))
    escrever_cpp("ba_launcher", alfa.tobytes(), "img/logo_a.png (8x8, máscara)")
    nomes.append("ba_launcher")

    for velho in SAIDA.glob("*.cpp"):  # o que não é mais gerado
        if velho.stem not in nomes and not velho.stem.startswith("avatar"):
            print("sai:", velho.name)
            velho.unlink()

    cab = ["// Gerado por tools/gerar_recursos.py. Não editar.", "#pragma once",
           "#include <stddef.h>", "#include <stdint.h>", ""]
    for n in nomes:
        cab.append(f"extern const uint8_t {n}[];")
        cab.append(f"extern const size_t {n}_tam;")
    (SAIDA / "recursos.h").write_text("\n".join(cab) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

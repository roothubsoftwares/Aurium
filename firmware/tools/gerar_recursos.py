"""Gera os recursos embutidos no firmware do Aurium (CLAUDE.md, seções 5 e 10).

Uso (na pasta firmware/):  python tools/gerar_recursos.py

Saída em src/recursos/gerado/ (não editar à mão; rodar de novo depois de mudar algo):
  - fontes Roboto em VLW (o formato de fonte suavizada da M5GFX): 10, 12, 14, 18 e 40 px
  - wallpapers 240x135 em RGB565 big-endian (a ordem de bytes da tela), os mesmos bytes
    dos arquivos .raw do SD: locked.raw (bloqueio) e dashboard.raw (área de trabalho)

Depois vira parte da CLI `aurium` (seção 12.5).
"""
from __future__ import annotations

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
    # Terminal (2026-12-21): Ubuntu Mono, a fonte do terminal do Ubuntu (Ubuntu Font Licence,
    # fontes/UFL.txt). O negrito é o "conta@M5" do prompt e as pastas do ls.
    ("ubuntu_12", 12, RAIZ / "fontes" / "UbuntuMono-Regular.ttf", TEXTO),
    ("ubuntu_b12", 12, RAIZ / "fontes" / "UbuntuMono-Bold.ttf", TEXTO),
]

# Wallpapers do sistema (2026-12-20), na ordem da tela Personalizar → Tela de fundo. Os dois
# primeiros são os padrões (área de trabalho e bloqueio). As imagens de img/wallpaper/ têm
# 241x135 ou 241x136 e são esticadas para 240x135.
WALLPAPERS = [
    ("wallpaper_dashboard", PROJETO / "img" / "dashboard.png"),
    ("wallpaper_locked", PROJETO / "img" / "wallpaper" / "locked.png"),
    ("wallpaper_blocs", PROJETO / "img" / "wallpaper" / "blocs.png"),
    ("wallpaper_night", PROJETO / "img" / "wallpaper" / "night.png"),
    ("wallpaper_sun", PROJETO / "img" / "wallpaper" / "sun.png"),
    ("wallpaper_sugar", PROJETO / "img" / "wallpaper" / "sugar.png"),
]
MINIATURA = (44, 25)  # miniaturas da tela de fundo (RGB565 big-endian, sem cabeçalho)

LARGURA, ALTURA = 240, 135

# Ícones do setup (seção 10): RGB565 achatados sobre o branco (a transparência vira
# branco). nome, arquivo, (largura, altura), cortar a margem branca antes de reduzir.
ICONES = [
    ("icone_idioma", "language.png", (50, 50), False),  # tela de idioma (2026-12-19)
    ("icone_aparelho", "M5 Cardputer.png", (51, 33), False),
    ("logo_a", "logo_a.png", (36, 36), False),  # tela de atualização do setup (2026-12-19)  # nome do equipamento (2026-12-19)
]


# Ícones com transparência da área de trabalho e da barra (img/Icon/, 2026-12-19): 4 bytes
# de cabeçalho (largura, altura, 0, 0) e, por pixel, RGB565 big-endian + alfa (3 bytes). O
# firmware mistura com o wallpaper (ou a cor da barra) na hora. nome, arquivo
ICONES_ALFA = [
    ("ic_launcher", "launcher11.png"),
    ("ic_meu_m5", "MyPC.png"), ("ic_meu_m5_p", "MyPC9.png"),
    ("ic_terminal", "Terminal.png"), ("ic_terminal_p", "Terminal9.png"),
    ("ic_lixeira", "TrashClean.png"), ("ic_lixeira_p", "TrashClean9.png"),
    ("ic_lixeira_cheia", "TrashFull.png"), ("ic_lixeira_cheia_p", "TrashFull9.png"),
    ("ic_arquivos", "folderfull.png"), ("ic_arquivos_p", "folder9.png"),
    ("ic_mais_apps", "MoreAppDashboard.png"),
    ("ic_remote", "AuriumRemote.png"), ("ic_remote_p", "AuriumRemote9.png"),
    # janela de pastas (Meu M5 / Arquivos, 2026-12-19)
    ("ic_pasta_vazia", "folderEmpty.png"), ("ic_disco", "disk.png"), ("ic_disco_p", "disk9.png"),
    ("ic_arquivo", "archive.png"), ("ic_arquivo_p", "archive9.png"),
    # lista da janela de pastas (2026-12-20): as pastas de 36 px reduzidas para 26
    ("ic_pasta_lista", "folderfull.png", (26, 26)), ("ic_pasta_lista_vazia", "folderEmpty.png", (26, 26)),
    ("ic_arquivo_lista", "archive.png", (26, 26)), ("ic_disco_lista", "disk.png", (26, 26)),
    # Configurações e Loja (2026-12-20)
    ("ic_config", "settings.png"), ("ic_config_p", "settings9.png"),
    ("ic_loja", "shop.png"), ("ic_loja_p", "shop9.png"),
    ("ic_editor", "TextEditor.png"), ("ic_editor_p", "TextEditor9.png"),  # editor de texto (2026-12-20)
    # lista de apps do menu do Launcher (2026-12-20): os de 36 px reduzidos para 20
    ("ic_meu_m5_20", "MyPC.png", (20, 20)), ("ic_terminal_20", "Terminal.png", (20, 20)),
    ("ic_lixeira_20", "TrashClean.png", (20, 20)), ("ic_lixeira_cheia_20", "TrashFull.png", (20, 20)),
    ("ic_arquivos_20", "folderfull.png", (20, 20)), ("ic_remote_20", "AuriumRemote.png", (20, 20)),
    ("ic_config_20", "settings.png", (20, 20)), ("ic_loja_20", "shop.png", (20, 20)),
    ("ic_editor_20", "TextEditor.png", (20, 20)),
]


# Logos vetoriais (SVG), rasterizados com suavização sobre uma cor de fundo lisa.
# nome, arquivo, (largura, altura), cor do fundo (RGB888)
LOGOS = [
    ("logo_boot", "Login_Aurium.svg", (74, 73), (0xF6, 0xF6, 0xF7)),  # tela de carregamento
    ("icone_wifi", "WiFi.svg", (50, 39), (0xFF, 0xFF, 0xFF)),          # Wi-Fi do setup (2026-12-19)
    ("icone_info", "i.svg", (12, 12), (0xFF, 0xFF, 0xFF)),             # botão de ajuda do setup
    ("icone_conta", "account_circle.svg", (50, 50), (0xFF, 0xFF, 0xFF)),  # nome do usuário no setup
    ("icone_chave", "key.svg", (48, 48), (0xFF, 0xFF, 0xFF)),        # criar a senha no setup
    ("icone_globo", "globe.svg", (50, 50), (0xFF, 0xFF, 0xFF)),       # fuso horário no setup
]

# Ícones do pop-up (seção 5, 2026-12-19): máscaras de cobertura (1 byte por pixel), pintadas
# pelo firmware na cor da categoria e do tema. nome, arquivo, (largura, altura)
MASCARAS = [
    ("pop_alerta", "warning.svg", (32, 32)),
    ("pop_erro", "cancel.svg", (32, 32)),
    ("pop_bloqueio", "block.svg", (32, 32)),
    ("pop_sucesso", "priority.svg", (32, 32)),
    ("pop_info", "info.svg", (33, 33)),
    ("pop_fechar", "close_small.svg", (14, 14)),
    ("ic_download", "Icon/download.svg", (11, 11)),  # barra: atualização disponível
    ("ic_wifi", "Icon/wifiBar.svg", (11, 11)),
    ("ic_volume", "volume.svg", (11, 11)),
    # janela de pastas (2026-12-19): o desenho fica com ~10 px no quadro
    ("jan_minimizar", "minimize.svg", (20, 20)),
    ("jan_fechar", "close_small.svg", (20, 20)),
    ("jan_buscar", "search.svg", (14, 14)),
    ("jan_mais", "more_vert.svg", (14, 14)),
    # Personalizar (2026-12-20)
    ("ps_imagem", "image.svg", (9, 9)), ("ps_cores", "palette.svg", (9, 9)),
    ("ps_brilho", "brightness.svg", (9, 9)), ("ps_dev", "code_xml.svg", (9, 9)),
    ("ps_bloqueio", "desktop_windows_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", (9, 9)),
    ("ps_escolher", "image_search.svg", (9, 9)), ("ps_contraste", "contrast.svg", (9, 9)),
    ("cf_bateria", "battery.svg", (9, 9)),
    # Bateria (2026-12-21)
    ("bt_carga", "battery_charging_50.svg", (9, 9)), ("bt_consumo", "electrical_services.svg", (9, 9)),
    ("bt_barra", "width_full.svg", (9, 9)), ("bt_saude", "health_and_safety.svg", (9, 9)),
    ("bt_plugue", "electrical_services.svg", (10, 10)), ("bt_agora", "battery_charging_50.svg", (10, 10)),
    ("bt_aparelho", "M5Cardputer.svg", (11, 9)),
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
    ("en_desligar", "power.svg", (10, 10)), ("en_reiniciar", "refresh.svg", (10, 10)),
    ("en_dormir", "bedtime.svg", (10, 10)), ("en_bloquear", "lock.svg", (10, 10)),
    ("en_conta", "account_circle.svg", (10, 10)),
    # menu ⋮ das pastas e da Lixeira (2026-12-20)
    ("mn_colar", "menu/content_paste.svg", (10, 10)), ("mn_nova_pasta", "create_new_folder.svg", (10, 10)),
    ("mn_selecionar", "select.svg", (10, 10)), ("mn_desselecionar", "menu/deselect.svg", (10, 10)),
    ("mn_selecionar_tudo", "select_all.svg", (10, 10)), ("mn_mover", "drag_pan.svg", (10, 10)),
    ("mn_excluir", "delete.svg", (10, 10)), ("mn_excluir_def", "delete_forever.svg", (10, 10)),
    ("mn_recortar", "content_cut.svg", (10, 10)), ("mn_copiar", "copy.svg", (10, 10)),
    ("mn_renomear", "edit_line.svg", (10, 10)), ("mn_atalho", "menu/add_to_home_screen.svg", (10, 10)),
    ("mn_detalhes", "menu/info_menu.svg", (10, 10)), ("mn_restaurar", "undo.svg", (10, 10)),
    # menu principal das Configurações (2026-12-20), na ordem dos itens
    ("cf_bluetooth", "bluetooth.svg", (9, 9)), ("cf_wifi", "launcher/wifi.svg", (9, 9)),
    ("cf_personalizar", "palette.svg", (9, 9)), ("cf_apps", "deployed_code.svg", (9, 9)),
    ("cf_data", "calendar_clock.svg", (9, 9)), ("cf_idioma", "translate.svg", (9, 9)),
    ("cf_acess", "accessibility_new_24dp_333_FILL0_wght400_GRAD0_opsz24.svg", (9, 9)),
    ("cf_som", "volume.svg", (9, 9)), ("cf_tela", "brightness.svg", (9, 9)),
    ("cf_armaz", "hard_disk.svg", (9, 9)), ("cf_update", "downloadBar.svg", (9, 9)),
    ("cf_sistema", "settings.svg", (9, 9)), ("cf_usuarios", "account_circle.svg", (9, 9)),
    # força do sinal das redes do Wi-Fi (2026-12-20): 1, 2 e 3 barras
    ("wf_sinal1", "signal_1.svg", (9, 9)), ("wf_sinal2", "signal_2.svg", (9, 9)), ("wf_sinal3", "signal_3.svg", (9, 9)),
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


def gerar_icone(caminho: Path, tamanho: tuple[int, int], cortar: bool) -> bytes:
    rgba = Image.open(caminho).convert("RGBA")
    fundo = Image.new("RGBA", rgba.size, (255, 255, 255, 255))
    img = Image.alpha_composite(fundo, rgba).convert("RGB")
    if cortar:
        caixa = ImageChops.difference(img, Image.new("RGB", img.size, (255, 255, 255))).getbbox()
        if caixa:
            img = img.crop(caixa)
        # Completa com branco até ficar na proporção pedida, centralizado.
        w, h = img.size
        alvo = tamanho[0] / tamanho[1]
        nw, nh = (max(w, round(h * alvo)), h) if w / h < alvo else (w, max(h, round(w / alvo)))
        quadro = Image.new("RGB", (nw, nh), (255, 255, 255))
        quadro.paste(img, ((nw - w) // 2, (nh - h) // 2))
        img = quadro
    img = img.resize(tamanho, Image.LANCZOS)
    return para_rgb565(img)


def gerar_icone_alfa(caminho: Path, tamanho: tuple[int, int] | None = None) -> bytes:
    img = Image.open(caminho).convert("RGBA")
    if tamanho and img.size != tamanho:
        # Reduz com o alfa pré-multiplicado, para a borda não escurecer.
        img = img.convert("RGBa").resize(tamanho, Image.LANCZOS).convert("RGBA")
    w, h = img.size
    saida = bytearray([w, h, 0, 0])
    for r, g, b, a in img.getdata():
        v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        saida += bytes([v >> 8, v & 0xFF, a])
    return bytes(saida)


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
        escrever_cpp(nome, dados, f"img/{caminho.name}")
        nomes.append(nome)
        print(f"{nome}: {len(dados) / 1024:.1f} KB")
        mini = para_rgb565(Image.open(caminho).convert("RGB").resize(MINIATURA, Image.LANCZOS))
        nome_mini = nome.replace("wallpaper_", "mini_")
        escrever_cpp(nome_mini, mini, f"img/{caminho.name} ({MINIATURA[0]}x{MINIATURA[1]})")
        nomes.append(nome_mini)

    for nome, arquivo, tamanho, cortar in ICONES:
        dados = gerar_icone(PROJETO / "img" / arquivo, tamanho, cortar)
        escrever_cpp(nome, dados, f"img/{arquivo} ({tamanho[0]}x{tamanho[1]})")
        nomes.append(nome)
        print(f"{nome}: {tamanho[0]}x{tamanho[1]}")

    for nome, arquivo, *tam in ICONES_ALFA:
        dados = gerar_icone_alfa(PROJETO / "img" / "Icon" / arquivo, tam[0] if tam else None)
        escrever_cpp(nome, dados, f"img/Icon/{arquivo} ({dados[0]}x{dados[1]}, com alfa)")
        nomes.append(nome)
        print(f"{nome}: {dados[0]}x{dados[1]} (alfa)")

    for nome, arquivo, tamanho, fundo in LOGOS:
        dados = gerar_logo(PROJETO / "img" / arquivo, tamanho, fundo)
        escrever_cpp(nome, dados, f"img/{arquivo} ({tamanho[0]}x{tamanho[1]})")
        nomes.append(nome)
        print(f"{nome}: {tamanho[0]}x{tamanho[1]}")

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

    cab = ["// Gerado por tools/gerar_recursos.py. Não editar.", "#pragma once",
           "#include <stddef.h>", "#include <stdint.h>", ""]
    for n in nomes:
        cab.append(f"extern const uint8_t {n}[];")
        cab.append(f"extern const size_t {n}_tam;")
    (SAIDA / "recursos.h").write_text("\n".join(cab) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()

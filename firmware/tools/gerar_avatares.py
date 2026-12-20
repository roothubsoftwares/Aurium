"""Gera src/recursos/gerado/avatares.cpp a partir de img/avatares/avatar0.png ... avatar9.png.

Fotos padrão das contas (2026-12-20): 10 desenhos de 40x40, 3 meninas, 3 meninos e 4 robôs,
gerados no DiceBear (https://www.dicebear.com/). Créditos (só aqui e no código, não aparecem
para quem usa o aparelho):
  - avatar0 a avatar5: estilo "Lorelei" de Lisa Wischofsky
    (https://www.figma.com/community/file/1198749693280469639), licença CC0 1.0
    (https://creativecommons.org/publicdomain/zero/1.0/), via DiceBear.
  - avatar6 a avatar9: estilo "Bottts" de Pablo Stanley (https://bottts.com/),
    "Free for personal and commercial use", via DiceBear.
Os endereços exatos de cada imagem estão em img/avatares/origem.json.

Saída: 10 x 40 x 40 pixels em RGB565 big-endian, um avatar depois do outro. O fundo de cada
um é liso (o pixel 0,0 dá a cor do círculo em volta).
"""
from pathlib import Path

from PIL import Image

RAIZ = Path(__file__).resolve().parents[1]
PROJETO = RAIZ.parent
SAIDA = RAIZ / "src" / "recursos" / "gerado"
N, TAM = 10, 40


def main() -> None:
    dados = bytearray()
    for i in range(N):
        img = Image.open(PROJETO / "img" / "avatares" / f"avatar{i}.png").convert("RGBA")
        if img.size != (TAM, TAM):
            img = img.resize((TAM, TAM), Image.LANCZOS)
        fundo = Image.new("RGBA", img.size, img.getpixel((0, 0))[:3] + (255,))
        img = Image.alpha_composite(fundo, img).convert("RGB")
        for r, g, b in img.getdata():
            v = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            dados += bytes([v >> 8, v & 0xFF])
    linhas = [
        "// Gerado por tools/gerar_avatares.py a partir de img/avatares/ (DiceBear: Lorelei de",
        "// Lisa Wischofsky, CC0 1.0; Bottts de Pablo Stanley, free for personal and commercial use).",
        "// Não editar.",
        "#include <stddef.h>",
        "#include <stdint.h>",
        "extern const uint8_t avatares[];",
        "extern const size_t avatares_tam;",
        "const uint8_t avatares[] = {",
    ]
    for i in range(0, len(dados), 24):
        linhas.append("  " + ",".join(f"0x{b:02x}" for b in dados[i:i + 24]) + ",")
    linhas += ["};", "const size_t avatares_tam = sizeof(avatares);"]
    (SAIDA / "avatares.cpp").write_text("\n".join(linhas) + "\n", encoding="utf-8")
    print(f"avatares: {N} x {TAM}x{TAM}, {len(dados) / 1024:.1f} KB")


if __name__ == "__main__":
    main()

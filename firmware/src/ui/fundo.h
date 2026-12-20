#pragma once
// Wallpapers e dirty rectangles (CLAUDE.md, seção 6).
//
// Um Fundo é um wallpaper 240x135 em RGB565 big-endian (a ordem de bytes da tela):
// um arquivo .raw no SD e, de reserva, uma cópia embutida na flash. Também pode ser uma
// cor sólida. Nada de framebuffer: o fundo vai para a tela em faixas e, quando algo muda
// por cima, só o pedaço daquela área é relido.

#include <stdint.h>

struct Fundo {
    const char* caminhoSD = nullptr;  // ex.: "/system/wallpapers/locked.raw"
    const uint8_t* flash = nullptr;   // reserva embutida (ou nullptr)
    uint16_t corSolida = 0;           // usada se não houver imagem
    bool solido = false;
    // Área de trabalho (2026-12-19): gradiente escuro nas últimas 25 linhas, de 0% (y = 110)
    // a 20% de preto (y = 134), por trás do nome do item em foco. Vale para tudo o que é
    // lido deste fundo (textos, ícones, apagar), então nada precisa saber dele.
    bool gradiente = false;
    // Tamanho e força do gradiente (tela de bloqueio, 2026-12-20: 110 linhas, até 80%).
    uint8_t gradAltura = 25;
    uint8_t gradMax = 51;  // escurecimento na última linha, em 1/256 (51 = 20%)

    static Fundo cor(uint16_t c) {
        Fundo f;
        f.corSolida = c;
        f.solido = true;
        return f;
    }
};

namespace fundo {

constexpr int LARGURA = 240, ALTURA = 135;
constexpr int GRADIENTE_ALTURA = 25, GRADIENTE_Y = ALTURA - GRADIENTE_ALTURA;

// Wallpapers padrão do sistema (SD com reserva na flash).
Fundo bloqueioPadrao();
Fundo areaDeTrabalhoPadrao();

// Copia para o SD os wallpapers embutidos que faltarem (primeiro boot, seção 10).
void instalarPadroes();

// Desenha o fundo na tela inteira, em faixas.
// Preferência da conta (config::COR_PADRAO = o padrão; senão, uma cor sólida RGB565).
inline Fundo dePreferencia(int32_t pref, const Fundo& padrao) {
    return pref < 0 ? padrao : Fundo::cor((uint16_t)pref);
}
void desenhar(const Fundo& f);

// Redesenha só um retângulo do fundo (apaga o que estava por cima).
void restaurar(const Fundo& f, int x, int y, int w, int h);

// Copia um retângulo do fundo para um buffer RGB565 big-endian de w*h pixels.
void ler(const Fundo& f, int x, int y, int w, int h, uint16_t* destino);

}  // namespace fundo

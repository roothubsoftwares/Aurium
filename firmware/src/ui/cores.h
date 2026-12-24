#pragma once
// Cores do sistema em RGB565 (CLAUDE.md, seção 5). Sempre uint16_t: a M5GFX trata um
// uint16_t como RGB565, enquanto um int ou uint32_t seria lido como RGB888.

#include <stdint.h>

namespace cor {

// #RRGGBB para RGB565, para escrever as cores como nos programas de desenho.
constexpr uint16_t rgb(uint32_t c) { return (uint16_t)((c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x001F)); }

// ============================================================================================
// AS CORES DO SISTEMA MUDAM AQUI, e só aqui: todas as telas, os pop-ups e os apps leem daqui.
// A barra superior não depende do modo claro ou escuro: segue a cor de destaque da conta.
// ============================================================================================
struct Tema {
    uint16_t fundo;    // fundo das janelas, menus e pop-ups
    uint16_t texto;    // textos e ícones
    uint16_t apagado;  // valores, dicas e itens que não valem
    uint16_t linha;    // linhas de divisão
    uint16_t trilho;   // trilho das barras de rolagem e de progresso
    uint16_t faixa;    // a faixa "Notificações" do Status
};
constexpr Tema CLARO  = {rgb(0xF7F7F7), rgb(0x333333), rgb(0x827E7E), rgb(0x999999), rgb(0xC0C0C0), rgb(0xE6E6E6)};
constexpr Tema ESCURO = {rgb(0x292D32), rgb(0xE6E6E6), rgb(0xA1A1A1), rgb(0x7B7D7B), rgb(0x525252), rgb(0x1A1A1A)};
// A tela de quando o aparelho trava (ui/tela_azul) e a manutenção (recuperacao/).
constexpr Tema AZUL   = {rgb(0x1C5FA8), rgb(0xFFFFFF), rgb(0xC6D7E9), rgb(0x7EA3CD), rgb(0x174D88), rgb(0x174D88)};
// A cor padrão: barra, chaves, caixas, botões e a logo (que é só a forma, pintada nesta cor na
// hora). Trocar aqui e compilar muda tudo, menos nas contas que escolheram outra cor. As telas usam seletor::cor(), que dá a cor da conta já legível no modo claro e no escuro.
constexpr uint16_t DESTAQUE = rgb(0x379DF1);

// As cores que a pessoa pode escolher (instalação e Personalizar): 6 x 3.
constexpr uint32_t PALETA[18] = {
    0xFF8C00, 0xD13438, 0xC30052, 0xBF0077, 0x4F1149, 0x744DA9,
    0x10893E, 0x107C10, 0x018574, 0x2D7D9A, 0x0099BC, 0x379DF1,
    0x567C73, 0x7E735F, 0x4C4A48, 0x515C6B, 0x000000, 0xF2F2F2,
};

constexpr const Tema& tema(bool escuro) { return escuro ? ESCURO : CLARO; }
static_assert(rgb(0xFF8000) == 0xFC00 && rgb(0x0000FF) == 0x001F, "rgb() errada");

constexpr uint16_t BRANCO = 0xFFFF;
constexpr uint16_t PRETO = 0x0000;

// Fundo de Desligar e Dormir (desenho antigo)
constexpr uint16_t BOOT_FUNDO = DESTAQUE;

// Barra superior
constexpr uint16_t BATERIA_CORPO = 0xA514;  // #A1A1A1
constexpr uint16_t BATERIA_CARGA = 0x3FE0;  // #39FF02
constexpr uint16_t ATUALIZACAO = 0xFE00;    // #FFC107

constexpr uint16_t TEXTO_SETUP = 0x2104;    // #222222

}  // namespace cor

#pragma once
// Cores do sistema em RGB565 (CLAUDE.md, seção 5). Sempre uint16_t: a M5GFX trata um
// uint16_t como RGB565, enquanto um int ou uint32_t seria lido como RGB888.

#include <stdint.h>

namespace cor {

constexpr uint16_t BRANCO = 0xFFFF;
constexpr uint16_t PRETO = 0x0000;

// Tela de carregamento
constexpr uint16_t BOOT_FUNDO = 0x0476;     // #008EB5
constexpr uint16_t BOOT_PONTO_1 = 0x0371;   // #056E8B (escuro)
constexpr uint16_t BOOT_PONTO_2 = 0x055A;   // #07A9D6 (médio)
constexpr uint16_t BOOT_PONTO_3 = 0xAF1D;   // #AFE0ED (claro)
// Tela de carregamento nova (2026-12-19): fundo claro, logo do SVG e 4 pontos.
constexpr uint16_t CARREGA_FUNDO = 0xF7BE;  // #F6F6F7 (o mesmo fundo do logo_boot)
constexpr uint16_t CARREGA_PONTO = 0xB596;  // #B3B3B3
constexpr uint16_t CARREGA_ATIVO = 0x0476;  // #008EB5

// Barra superior
constexpr uint16_t BATERIA_CORPO = 0xA514;  // #A1A1A1
constexpr uint16_t BATERIA_CARGA = 0x3FE0;  // #39FF02
constexpr uint16_t ATUALIZACAO = 0xFE00;    // #FFC107

// Pop-up e Configurações (tema claro / escuro)
constexpr uint16_t CLARO_FUNDO = 0xE73C;    // #E6E6E6
constexpr uint16_t ESCURO_FUNDO = 0x3186;   // #333333
constexpr uint16_t VALOR_CLARO = 0x83EF;    // #827E7E
constexpr uint16_t TEXTO_SETUP = 0x2104;    // #222222

}  // namespace cor

#pragma once
// Tela azul (CLAUDE.md, seção 6; 2026-12-23): algo parou de vez. O aparelho fica nesta tela até
// ser desligado e ligado pela chave On/Off, para a RAM começar limpa. Aparece quando um app passa
// do limite de memória e, no boot seguinte, quando o sistema travou.

namespace tela_azul {

// 'quem' = o app, ou nullptr para o sistema. 'detalhe' = uma linha para quem for consertar.
[[noreturn]] void mostrar(const char* quem, const char* detalhe);

}  // namespace tela_azul

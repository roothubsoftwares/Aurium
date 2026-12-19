#pragma once
// Ajuda (Opt + I), CLAUDE.md, seção 5, "Ajuda (Opt + I)".
//
// Quem mostra é o sistema, num visor igual para todos os apps. O texto do app vem de
// /apps/<app_id>/ajuda/<idioma>.txt (cai para o inglês). Sem o arquivo, o visor mostra a
// ficha do manifesto (nome, versão, autor, permissões) e "Este app não tem manual".
// O arquivo é lido do SD aos poucos: só os começos de linha ficam na RAM, e cada tela relê
// as linhas que aparecem. ↑ / ↓ rolam uma linha, ← / → uma tela; Esc, Del ou Opt + I fecham.

#include "../hal/teclado.h"

namespace ajuda {

// Os dois devolvem true quando o visor foi fechado por outro atalho com Opt (ex.: Opt + H):
// ele vem em `pendente`, para quem chamou tratar como se tivesse chegado agora.
// Quem chamou redesenha a tela depois (não há framebuffer).
bool doApp(const char* appId, const char* nome, teclado::Evento* pendente);
bool doSistema(teclado::Evento* pendente);

}  // namespace ajuda

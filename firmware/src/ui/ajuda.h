#pragma once
// Ajuda (Opt + I), CLAUDE.md, seção 5, "Ajuda (Opt + I)".
//
// Quem mostra é o sistema, num visor igual para todos os apps. O texto do app vem de
// /apps/<app_id>/ajuda/<idioma>.txt (cai para o inglês). Sem o arquivo, o visor mostra a
// ficha do manifesto (nome, versão, autor, permissões) e "Este app não tem manual".
// O arquivo é lido do SD aos poucos: só os começos de linha ficam na RAM, e cada tela relê
// as linhas que aparecem. ↑ / ↓ rolam uma linha, ← / → uma tela; Esc, Del ou Opt + I fecham.

namespace ajuda {

// Quem chama guarda e devolve a tela de baixo (ui/navegar.cpp). Outro atalho com Opt fecha o
// visor e vale na hora.
void doApp(const char* appId, const char* nome);
void doSistema();
// Um texto qualquer no mesmo visor (uma notificação inteira). O texto só precisa existir até voltar.
void doTexto(const char* titulo, const char* texto);

}  // namespace ajuda

#pragma once
// Tela de bloqueio pós-login (CLAUDE.md, seção 5, item 3): hora grande, data,
// temperatura e a seta ▲ para desbloquear. Sem barra superior.

namespace tela_bloqueio {

enum class Saida { Desbloqueou, TrocarPerfil };

// Fica no bloqueio até a conta desbloquear (▲ e, se houver, a senha) ou até a pessoa
// pedir para trocar de perfil (Opt + Esc).
Saida executar(int conta);

// Bloqueio no lugar (para sistema::definirBloqueioNoLugar): guarda a tela atual no SD,
// roda executar() na conta aberta e, ao desbloquear, devolve a tela como estava.
// true se desbloqueou; false se pediu para trocar de perfil.
bool noLugar();

// A última troca de perfil passou pelo "Sair" (os programas da conta foram fechados).
bool fechouProgramas();

}  // namespace tela_bloqueio

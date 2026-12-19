#pragma once
// Tela de bloqueio pós-login (CLAUDE.md, seção 5, item 3): hora grande, data,
// temperatura e a seta ▲ para desbloquear. Sem barra superior.

namespace tela_bloqueio {

enum class Saida { Desbloqueou, TrocarPerfil };

// Fica no bloqueio até a conta desbloquear (▲ e, se houver, a senha) ou até a pessoa
// pedir para trocar de perfil (Opt + Esc).
Saida executar(int conta);

}  // namespace tela_bloqueio

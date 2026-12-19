#pragma once
// Runtime dos apps em Lua (CLAUDE.md, seções 4, 6 e 7).
//
// Ciclo de vida (funções globais que o app pode definir):
//   on_start()          app aberto do zero
//   on_resume(estado)   app voltando da suspensão, com a tabela que on_suspend devolveu
//   on_draw()           o sistema pede para redesenhar tudo (depois de abrir, de um pop-up...)
//   on_key(tecla)       uma tecla; ver a API em docs
//   on_tick(ms)         a cada ~100 ms, se existir
//   on_suspend()        devolve uma tabela com o estado (salva em JSON) e, se quiser, uma
//                       linha de resumo para a Visão de tarefas: return estado, "Editando x"
//   on_close()          o app vai ser fechado de verdade
//
// Opt + qualquer tecla é do sistema: Opt + H suspende, Opt + Q fecha, Opt + L bloqueia,
// Opt + Espaço abre a Visão de tarefas. Alt + Tab (troca rápida) também é do sistema.

namespace lua_app {

enum class Saida {
    Fechou,
    Suspendeu,    // Opt + H
    Bloquear,     // Opt + L ou tempo sem uso
    Erro,
    Tarefas,      // Opt + Espaço: suspenso, abrir a Visão de tarefas
    TrocaRapida,  // Alt + Tab: suspenso, troca rápida
};

constexpr unsigned LIMITE_KB = 120;  // provisório (seção 6): fixar quando o núcleo for medido

Saida executar(const char* id, int conta);

// O app tem estado salvo (está suspenso) para esta conta?
bool suspenso(const char* id, int conta);

// Fecha um app suspenso sem abri-lo (Opt + Q na Visão de tarefas): apaga o estado.
// PROVISÓRIO: o on_close() dele não roda e ainda não há a pergunta "Deseja salvar?".
void fecharSuspenso(const char* id, int conta);

}  // namespace lua_app

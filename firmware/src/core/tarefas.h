#pragma once
// Apps abertos (suspensos) de uma conta, para a Visão de tarefas e o Alt + Tab
// (CLAUDE.md, seções 5 e 7).
//
// Um app está aberto quando tem estado salvo em /usuarios/<conta>/tmp/<app_id>/state.json.
// A ordem (o mais recente primeiro) e a linha de resumo que o app devolve no on_suspend()
// ficam em /usuarios/<conta>/tmp/tarefas.json, que some no boot junto com o /tmp.

namespace tarefas {

constexpr int MAX = 12;

struct Tarefa {
    char id[24];
    char resumo[64];
};

// O app acabou de ser suspenso: vai para o começo da lista.
void registrar(const char* conta, const char* app, const char* resumo);

// O app foi fechado de verdade (ou caiu): sai da lista.
void remover(const char* conta, const char* app);

// Os apps abertos, o mais recente primeiro. Só entram os que ainda têm estado salvo.
int listar(const char* conta, Tarefa* out, int max);

}  // namespace tarefas

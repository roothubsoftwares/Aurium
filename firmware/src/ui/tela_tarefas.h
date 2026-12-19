#pragma once
// Visão de tarefas (Opt + Espaço) e troca rápida (Alt + Tab), CLAUDE.md, seção 5.
//
// Sem miniatura da tela (não há framebuffer): cada app aberto é um cartão com o ícone, o
// nome e a linha de resumo que ele devolveu no on_suspend(). Cartões em fila, o mais
// recente primeiro; as setas movem o foco.
//   Visão de tarefas: Enter abre, Opt + Q fecha o app em foco, Esc / Del volta.
//   Troca rápida: cada Tab (com o Alt segurado) passa para o próximo; soltar o Alt abre.

#include <stddef.h>

namespace tela_tarefas {

enum class Acao {
    Abrir,           // abrir o app escolhido (em idEscolhido)
    Voltar,          // voltar para onde estava (o app de origem ou a área de trabalho)
    AreaDeTrabalho,  // Opt + H
    Bloquear,        // Opt + L ou tempo sem uso
};

// deUmApp: chamada de dentro de um app (que acabou de ser suspenso e é o primeiro da lista).
Acao executar(int conta, bool rapida, bool deUmApp, char* idEscolhido, size_t tam);

}  // namespace tela_tarefas

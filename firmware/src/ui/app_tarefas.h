#pragma once
// Gerenciador de tarefas (CLAUDE.md, seção 8; layout "Mapa", 2026-12-23): a RAM livre, um mapa
// de 80 quadrados com quem a ocupa e, embaixo, os apps abertos e os serviços. ← e → andam;
// o Enter encerra o app ou desliga o serviço em foco.

namespace app_tarefas {

enum class Saida { Fechar, Minimizar, Bloquear };

Saida executar(int conta);  // o índice da conta aberta

}  // namespace app_tarefas

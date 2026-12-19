#pragma once
// Shell mínimo pela serial USB (CLAUDE.md, seção 11, "App Terminal"): o mesmo shell do
// Terminal vai atender aqui. Por enquanto só os comandos de diagnóstico.
// Comandos: help, ver, free, uptime, df, ls [pasta], cat <arquivo>, contas, conta-criar,
// conta-apagar, reboot

namespace shell_serial {

// Lê o que chegou na serial e executa as linhas completas. Chamar no loop.
void atualizar();

}  // namespace shell_serial

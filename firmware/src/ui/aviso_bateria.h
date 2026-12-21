#pragma once
// Avisos da Saúde da bateria (9.12, 2026-12-21): com a chave ligada, um pop-up de Informação
// por cima da tela que estiver aberta, uma vez a cada vez que a carga cruza o limite:
//   - 20% ou menos, fora da carga: carregar o aparelho (volta a valer acima de 25% ou na carga);
//   - 80% ou mais, carregando: tirar da carga (volta a valer ao sair da carga).
// A tela de baixo é guardada (cartão, ou o C: sem ele) e volta igual depois do Ok.
// Só com a conta aberta, fora do bloqueio, sem outro pop-up e sem sessão do Aurium Remote:
// até lá, o aviso espera.
// [ABERTO] Quando existirem as notificações (Opt + N), o aviso também vira uma notificação.

namespace aviso_bateria {

void verificar();             // chamado pelo sistema::tick()
void liberar(bool sim);       // a área de trabalho com a conta aberta
void pausar(bool sim);        // o bloqueio e a senha do desbloqueio
void testar(int limite);      // shell: mostra o aviso de 20 ou de 80 na próxima chance

}  // namespace aviso_bateria

#pragma once
// As notificações (Opt + N, Lançador e a bolinha da barra): as mensagens do celular e os avisos
// do sistema, da mais nova para a mais antiga. Enter abre o texto inteiro, Del tira da lista.
// Quem chama guarda e devolve (ou redesenha) a tela de baixo.

#include <stddef.h>
#include <time.h>

namespace tela_notificacoes {
void abrir();
// A hora de uma mensagem: "10:15" se é de hoje, senão o dia. Vazio se quando = 0.
void hora(time_t quando, char* out, size_t tam);
}

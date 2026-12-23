#pragma once
// As notificações do aparelho (CLAUDE.md, seção 5): as mensagens que o celular manda pelo
// Bluetooth e os avisos do sistema. Ficam só na RAM, no máximo MAX, e são da conta aberta:
// somem ao trocar de conta ou desligar. O conteúdo nunca vai para a serial nem para o registro.
// Só a tarefa principal pode chamar.

#include <stdint.h>
#include <time.h>

namespace notificacoes {

constexpr int MAX = 12;

struct Nota {
    uint32_t id;       // o número que o celular deu (0 = do sistema)
    time_t quando;     // 0 = a hora não estava acertada
    char app[24];
    char titulo[56];
    char texto[400];
};

// Uma nota com o mesmo id (diferente de 0) é trocada pela nova. Liga a bolinha verde.
void adicionar(uint32_t id, const char* app, const char* titulo, const char* texto);
void removerId(uint32_t id);  // o celular tirou a notificação dele
void apagar(int i);
void limpar();
void lidas();                 // apaga a bolinha

int quantidade();
const Nota& nota(int i);      // 0 = a mais nova
uint32_t mudancas();          // cresce a cada mudança da lista

}  // namespace notificacoes

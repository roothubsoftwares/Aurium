#pragma once
// Relatório de RAM na serial (CLAUDE.md, seções 3 e 6): heap livre, maior bloco livre
// e a menor marca de heap desde o boot.

#include <stddef.h>

namespace memoria {

struct Estado {
    size_t livre;        // bytes livres na RAM interna
    size_t maiorBloco;   // maior bloco que dá para alocar de uma vez
    size_t menorMarca;   // menor valor de "livre" desde o boot
};

Estado ler();

// Imprime "[mem] <rotulo> livre=... maior=... menor=..." (valores em KB).
void imprimir(const char* rotulo);

}  // namespace memoria

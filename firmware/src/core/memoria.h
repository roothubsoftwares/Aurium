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

// Cabe mais uma conexão TLS? No pico ela usa ~65 KB, em pedaços de até ~17 KB (os dois
// buffers do mbedTLS): não precisa de um bloco só, então a RAM espalhada também serve.
bool cabeTls();

// Imprime "[mem] <rotulo> livre=... maior=... menor=..." (valores em KB).
void imprimir(const char* rotulo);

// A RAM livre inteira é testada e zerada antes de o sistema subir: um reinício não apaga o que
// estava nela (senhas, chaves, textos). Leva poucos ms.
void limparNoBoot();
void relatarBoot();  // na serial, quando ela já está pronta
bool defeito();      // algum pedaço não guardou o que foi escrito

}  // namespace memoria

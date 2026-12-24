#pragma once
// Os erros que estão no registro (core/registro.h), para a página Erros do Gerenciador de tarefas:
// telas azuis, travamentos, erros de apps, pouca memória e pausas longas. Só lê: quem escreve é o
// registro, que nunca guarda o que é digitado.

#include <stdint.h>

namespace erros {

enum class Tipo : uint8_t { Memoria, NaoAbriu, App, Travou, Preso, Energia, Peca, Ram, Lento, Pouca };

struct Erro {
    Tipo tipo;
    int8_t peca;        // o número do dispositivo, ou -1
    uint8_t vezes;      // o mesmo aviso repetido em seguida vira um só
    uint16_t livre;     // KB
    uint32_t lentoMs;
    char data[11];      // dd/mm/aaaa, ou "?" se a hora não estava acertada
    char hora[6];
    char versao[12];
    char quem[32];      // o app; vazio = o sistema
    char lugar[28];     // onde a pessoa estava
    char detalhe[96];
    char teclas[48];    // as últimas teclas de comando antes dele
};

constexpr int MAX = 24;

// Os últimos erros, do mais novo para o mais antigo. Devolve quantos, ou -1 sem a memória interna
// ou sem RAM. Lê o registro inteiro, aos poucos (menos de 1 s). Só na tarefa principal.
int ler(Erro* out, int max);

inline bool grave(Tipo t) { return t != Tipo::Lento && t != Tipo::Pouca; }

}  // namespace erros

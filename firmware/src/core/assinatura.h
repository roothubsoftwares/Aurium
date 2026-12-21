#pragma once
// Conferência de pacotes assinados (Ed25519), etapa 1 do docs/PLANO_ARMAZENAMENTO.md.
//
// Ao lado do arquivo fica <arquivo>.sig, com duas linhas: o manifesto (JSON numa linha, com
// tipo, nome, versão, tamanho e SHA-256) e a assinatura Ed25519 dele em hexadecimal. Quem assina
// é firmware/tools/aurium_sign.py. O aparelho confere a assinatura do manifesto com as chaves de
// core/chaves_publicas.h e depois o SHA-256 do arquivo, lido do SD aos poucos (4 KB de RAM).

#include <stddef.h>
#include <stdint.h>

namespace assinatura {

struct Manifesto {
    char tipo[16];
    char nome[48];
    char versao[16];
    uint32_t tamanho;
    uint8_t sha256[32];
    int chave;        // índice em CHAVES
    bool chaveTeste;  // assinado com a chave de teste
};

enum class Resultado {
    Ok,
    SemArquivo,
    SemAssinatura,
    FormatoInvalido,
    AssinaturaInvalida,
    TamanhoDiferente,
    HashDiferente,
    ErroLeitura,
};

// Confere <arquivo> com <arquivo>.sig (ou com arqSig, se dado). Preenche m quando não é nulo.
Resultado conferir(const char* arquivo, const char* arqSig = nullptr, Manifesto* m = nullptr);

// Só o manifesto e a assinatura, sem ler o arquivo (para saber a versão sem esperar o hash).
Resultado conferirManifesto(const char* arqSig, Manifesto* m);

// O mesmo, com o conteúdo do .sig já na memória e terminado em 0 (a SIGNATURE de um .aup,
// core/aup.h). O Ed25519 gasta uns 3 KB de pilha: numa tela funda, chamar de outra tarefa.
Resultado conferirTexto(const char* sig, Manifesto* m);

const char* texto(Resultado r);

}  // namespace assinatura

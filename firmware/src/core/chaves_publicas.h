#pragma once
// Chaves públicas Ed25519 que o aparelho aceita nas assinaturas (core/assinatura.h).
// As privadas nunca entram no repositório nem no aparelho (CLAUDE.md, 12.1).
//
// [ABERTO] Por enquanto só existe a chave de TESTE (firmware/tools/chaves_teste/, fora do git).
// Antes da primeira versão pública: trocar pelas duas de verdade (principal e reserva), geradas
// com "python tools/aurium_sign.py keygen", e tirar a de teste (docs/PLANO_ARMAZENAMENTO.md).

#include <stdint.h>

namespace assinatura {

struct ChavePublica {
    const char* nome;
    bool teste;
    uint8_t bytes[32];
};

constexpr ChavePublica CHAVES[] = {
    {"teste", true,
     {0x38, 0x27, 0xcf, 0x75, 0x00, 0x89, 0xa8, 0x32, 0x04, 0x65, 0x32, 0x28, 0x21, 0x76, 0x4f, 0x92,
      0x06, 0x39, 0xbd, 0x56, 0x9b, 0x6d, 0xf2, 0xce, 0x30, 0x46, 0xd8, 0x55, 0xa6, 0x20, 0xc8, 0xfa}},
};

constexpr int N_CHAVES = sizeof(CHAVES) / sizeof(CHAVES[0]);

}  // namespace assinatura

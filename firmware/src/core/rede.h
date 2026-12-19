#pragma once
// Regras de rede do aparelho (segurança, 2026-12-19). O Aurium só fala com a internet:
// nenhum pedido que sai do aparelho pode ir para a rede local (o roteador, o PC, outros
// aparelhos), nem por um endereço que só parece público (DNS que devolve um IP interno,
// o "DNS rebinding"). A exceção é o M5Remote, que só aceita quem está na mesma sub-rede.

#include <IPAddress.h>
#include <stddef.h>

class WiFiClient;

namespace rede {

// O endereço é da internet (não é privado, de loopback, link-local, CGNAT, multicast,
// broadcast nem reservado).
bool publico(const IPAddress& ip);

// O endereço está na mesma sub-rede do aparelho e é privado (para o M5Remote).
bool mesmaSubrede(const IPAddress& ip);

// Depois do connect: confere o IP de verdade da conexão e derruba se não for público.
// Devolve se pode seguir. 'quem' vai para o log (nunca dados da pessoa).
bool conferirDestino(WiFiClient& cli, const char* quem);

// Lê uma linha de no máximo 'max' bytes (sem o \r\n). Devolve false se passar do tamanho
// ou o tempo acabar: respostas de servidores não podem encher a RAM.
bool lerLinha(WiFiClient& cli, char* buf, size_t max);

}  // namespace rede

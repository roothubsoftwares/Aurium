#pragma once

// Atualização e reserva do sistema (2026-12-23, no lugar das partes A e B de 2026-12-21).
//
// A flash tem uma cópia só do sistema (app0) e um programa pequeno de recuperação (recuperacao/,
// na parte "factory"), porque o sistema não consegue se regravar enquanto roda:
//
// - Instalar: o arquivo assinado fica no cartão, o sistema confere e pede a recuperação, que
//   confere de novo, grava na app0 e reinicia. Sem o cartão, só pelo cabo.
// - A reserva: depois que uma versão chega a uma conta, uma cópia dela vai para o cartão, em
//   segundo plano (/sistema/reserva.bin), e a reserva de antes vira /sistema/anterior.bin. Ao lado
//   fica um .mac: versão, tamanho e SHA-256, com um HMAC feito com um segredo do aparelho (NVS).
//   Um cartão mexido em outro computador não passa por ali.
// - A versão nova fica "em teste" até entrar numa conta. Três boots sem chegar lá, ou três
//   travamentos seguidos de uma versão qualquer, abrem a recuperação.
// - Se a imagem da app0 estiver estragada, ou travar antes do setup(), quem abre a recuperação é
//   o próprio bootloader.
//
// O que os dois lados combinam está em ota_comum.h.

#include <stddef.h>
#include <stdint.h>
#include "assinatura.h"

namespace ota {

// No começo do boot, antes de quase tudo: conta as tentativas e, se for o caso, reinicia na recuperação.
void aoIniciar();

// Ao entrar numa conta: a versão deu certo. A reserva é feita um pouco depois.
void confirmar();
void tick();  // a cada volta: começa a reserva quando o aparelho está calmo

bool emTeste();

enum class Resultado { Ok, SemArquivo, AssinaturaInvalida, TipoErrado, Grande, ErroGravacao, ErroLeitura, SemCartao };
const char* texto(Resultado r);

typedef void (*Progresso)(int fase, uint32_t feito, uint32_t total);

// Confere 'arquivo' (no cartão) com 'arquivo.sig' e deixa o pedido para a recuperação. Não
// reinicia: quem chama mostra o fim e chama reiniciar().
Resultado instalar(const char* arquivo, Progresso p = nullptr);

// O mesmo, com a imagem chegando aos pedaços (do PC, core/central.h): ela vai para o cartão.
// O manifesto 'm' já foi conferido; 'sig' é o texto de onde ele saiu.
Resultado fluxoComecar(const assinatura::Manifesto& m, const char* sig);
bool fluxoEscrever(const uint8_t* p, size_t n);
Resultado fluxoTerminar();
void fluxoCancelar();

// A versão anterior guardada no cartão (vazio se não há uma feita por este aparelho).
bool versaoAnterior(char* out, size_t tam);
bool voltarAnterior();

// Há uma cópia da versão que está rodando no cartão?
bool temReserva();
// Interrompe a cópia em andamento (o cartão vai sair, ou o aparelho vai desligar).
void pararCopia();
bool copiando();

const char* parteAtual();
// Confere o SHA-256 da imagem que está rodando (~1 s).
bool imagemIntegra();

void reiniciar();
// O motivo está em ota_comum.h. Só volta se a flash não tiver o programa de recuperação.
void abrirRecuperacao(uint8_t motivo);

}  // namespace ota

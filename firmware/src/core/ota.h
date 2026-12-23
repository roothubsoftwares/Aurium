#pragma once

// Atualização do sistema pelas duas partes da flash (A = app0, B = app1), 2026-12-21.
// Ver docs/PLANO_ARMAZENAMENTO.md, etapa 4.
//
// - O sistema roda de uma parte e a nova versão é gravada na outra. A que está rodando
//   nunca é apagada: se a nova não subir, o aparelho volta para ela.
// - A imagem só é gravada depois de conferida a assinatura Ed25519 (core/assinatura.h),
//   com o tipo "sistema", e o SHA-256 do arquivo inteiro.
// - Volta automática: depois de instalar, a versão nova fica "em teste". Cada boot dela
//   conta uma tentativa; ao entrar numa conta, ela é confirmada. Se três boots seguidos
//   não chegarem lá (travou, reiniciou sozinha), o aparelho volta para a parte anterior.
//   [Limite: um defeito que trave antes do setup() rodar não é pego; o bootloader da
//   Arduino não traz a volta automática do ESP-IDF.]
// - "Voltar para a versão anterior": troca a parte de boot para a outra, se ela tiver uma
//   imagem válida.

#include <stddef.h>
#include <stdint.h>
#include "assinatura.h"

namespace ota {

// No começo do boot: conta a tentativa da versão em teste e volta para a anterior depois
// de três boots sem confirmação.
void aoIniciar();

// Ao entrar numa conta: a versão em teste deu certo.
void confirmar();

bool emTeste();

enum class Resultado { Ok, SemArquivo, AssinaturaInvalida, TipoErrado, Grande, ErroGravacao, ErroLeitura };
const char* texto(Resultado r);

// progresso(feito, total) durante a conferência (fase 0) e a gravação (fase 1).
typedef void (*Progresso)(int fase, uint32_t feito, uint32_t total);

// Confere 'arquivo' (no cartão) com 'arquivo.sig' e grava na outra parte. Não reinicia:
// quem chama mostra o fim e chama reiniciar().
Resultado instalar(const char* arquivo, Progresso p = nullptr);

// O mesmo, com a imagem chegando aos pedaços (do PC, core/central.h), sem passar pelo cartão.
// O manifesto já foi conferido. A parte nova só vira a de boot se o SHA-256 bater no fim.
Resultado fluxoComecar(const assinatura::Manifesto& m);
bool fluxoEscrever(const uint8_t* p, size_t n);
Resultado fluxoTerminar();
void fluxoCancelar();

// A versão que está na outra parte (vazio se não há uma imagem válida lá).
bool versaoAnterior(char* out, size_t tam);
bool voltarAnterior();

// Nome da parte que está rodando ("app0" / "app1").
const char* parteAtual();
// Confere o SHA-256 da imagem que está rodando (~1 s).
bool imagemIntegra();

void reiniciar();

}  // namespace ota

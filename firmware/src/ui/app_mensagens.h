#pragma once
// Mensagens (CLAUDE.md, seção 11; layout "Conversas", 2026-12-23): as conversas que chegaram do
// celular e a resposta pelo teclado, que sai pelo próprio WhatsApp, Instagram... (core/mensagens).

#include <stdint.h>
#include "fundo.h"

namespace app_mensagens {

enum class Saida { Fechar, Minimizar, Bloquear };

Saida executar();

// O círculo de 19 px com a inicial da conversa, na cor do aplicativo (também no aviso).
void disco(const char* app, const char* nome, int cx, int cy);

}  // namespace app_mensagens

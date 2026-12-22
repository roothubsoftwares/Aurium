#pragma once
// Loja (CLAUDE.md, seção 11, "App Loja"): a grade de apps da Aurium Store e a página de cada
// um. O catálogo e os downloads são de core/loja.h; quem instala é o Instalador.

#include <stddef.h>

namespace app_loja {

enum class Saida { Fechar, Minimizar, Bloquear, AbrirApp };

// Em AbrirApp, 'app' recebe o id do app que a pessoa mandou abrir.
Saida executar(char* app, size_t tam);

}  // namespace app_loja

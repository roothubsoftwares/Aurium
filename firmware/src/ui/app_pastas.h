#pragma once
// Janela de pastas (2026-12-19): a mesma janela serve o Meu M5 (começa no aparelho, com o
// cartão SD) e o Arquivos (começa nos Documentos da conta). Layout no CLAUDE.md, seção 11,
// "Janela de pastas".

namespace app_pastas {

enum class Inicio { MeuM5, Documentos };
enum class Saida { Fechar, Minimizar, Bloquear };

Saida executar(Inicio inicio);

}  // namespace app_pastas

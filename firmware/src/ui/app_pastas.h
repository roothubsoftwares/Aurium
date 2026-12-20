#pragma once
// Janela de pastas (2026-12-19): a mesma janela serve o Meu M5 (começa no aparelho, com o
// cartão SD), o Arquivos (começa nos Documentos da conta) e a Lixeira. Layout no CLAUDE.md, seção 11,
// "Janela de pastas".

namespace app_pastas {

enum class Inicio { MeuM5, Documentos, Lixeira };
enum class Saida { Fechar, Minimizar, Bloquear };

Saida executar(Inicio inicio);

// A Lixeira da conta (/usuarios/<conta>/lixeira, 2026-12-20) tem algo? (ícone cheio)
bool lixeiraCheia();

}  // namespace app_pastas

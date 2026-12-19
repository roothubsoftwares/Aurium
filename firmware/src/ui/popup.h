#pragma once
// Pop-up do sistema (CLAUDE.md, seção 5, "Pop-up do sistema").
//
// Quem chama escolhe só a categoria, o título e a mensagem; ícone, × e botões vêm da
// categoria. É modal: mostrar() só volta quando a pessoa escolhe. Ao voltar, quem chamou
// precisa redesenhar a tela de baixo (não há framebuffer guardando o que estava atrás).

namespace popup {

enum class Categoria { Alerta, Decisao, Erro, Sucesso };
enum class Escolha { Sim, Nao, Cancelar, Ok };

Escolha mostrar(Categoria cat, const char* titulo, const char* mensagem);

void temaEscuro(bool escuro);

}  // namespace popup

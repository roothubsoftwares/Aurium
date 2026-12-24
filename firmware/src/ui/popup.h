#pragma once
// Pop-up do sistema (CLAUDE.md, seção 5, "Pop-up do sistema"; redesenhado em 2026-12-19).
//
// Quem chama escolhe só a categoria, o título e a mensagem; ícone, × e botões vêm da
// categoria. É modal: mostrar() só volta quando a pessoa escolhe. A tela de trás fica
// escurecida 50% (lida de volta da tela, em faixas); ao voltar, quem chamou redesenha a
// tela de baixo (a área da caixa se perdeu).
//
// A mensagem pode ser longa: mostra 6 linhas e o ▼ leva às seguintes. Aceita \n para
// começar um parágrafo.

namespace popup {

// Alerta: [C]ancelar · [N]ão · [S]im, com ×. Decisao: [N]ão · [S]im, sem × e sem Esc.
// Erro, Bloqueio, Sucesso e Info: [O]k, com ×. Info também fecha com Opt + I.
enum class Categoria { Alerta, Decisao, Erro, Bloqueio, Sucesso, Info };
enum class Escolha { Sim, Nao, Cancelar, Ok };

// naoVermelho: o "Não" é o caminho indicado (fica vermelho e vem antes do Sim no Tab).
Escolha mostrar(Categoria cat, const char* titulo, const char* mensagem, bool naoVermelho = false);

// Alerta com [C]ancelar · [O]k em que o Ok só vale depois de `segundos` (um contador aparece
// embaixo da mensagem). Para avisos de risco, como o modo desenvolvedor. A mensagem deve
// caber em 4 linhas. Devolve Ok ou Cancelar.
Escolha mostrarComEspera(const char* titulo, const char* mensagem, int segundos);

// O próximo mostrar() ganha uma barra de 0 a 100 embaixo da mensagem (que deve caber em 3 linhas).
void comBarra(int porcento);

// Há um pop-up aberto agora?
bool aberto();

void temaEscuro(bool escuro);

}  // namespace popup

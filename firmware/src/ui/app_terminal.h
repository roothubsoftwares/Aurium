#pragma once
// Terminal (CLAUDE.md, seção 11, "App Terminal"; protótipo de 2026-12-21): shell de texto
// no estilo do Linux, com os apelidos do Windows (dir, cls, type...). Fundo #007394, fonte
// Ubuntu Mono 12 e as cores do terminal do Ubuntu, com o caminho em #0FCBFF.
//
// Os caminhos seguem o Linux: "/" tem os dois discos, "/int" (memória interna) e "/sd"
// (cartão SD); "~" são os Documentos da conta. "C:\..." e "D:\..." ainda são aceitos.
// O que a conta vê e muda é o mesmo da janela de pastas (app_pastas::caminhos).

namespace app_terminal {

enum class Saida { Fechar, Minimizar, Bloquear };

Saida executar();

}  // namespace app_terminal

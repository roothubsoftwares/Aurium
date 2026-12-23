#pragma once
// Energia (CLAUDE.md, seção 5, "Desligar e Dormir"; layout novo de 2026-12-20).
//
// O botão ⏻ (telas de login e grade de apps) abre um painel à direita com Desligar,
// Reiniciar e Dormir, por cima da tela escurecida. Com uma conta aberta, Desligar e
// Reiniciar avisam que os programas serão fechados. Desligar e Dormir passam por um
// fade-out da tela atual até a tela escura com "aurium" e a mensagem.

namespace tela_energia {

enum class Escolha { Nenhuma, Desligar, Reiniciar, Dormir, Bloquear, TrocarConta };

// O painel lateral. Nenhuma = fechou com Esc (quem chamou redesenha a tela). comBloquear:
// com a conta aberta (área de trabalho), o painel tem também Bloquear, no fim.
// comTrocar: também Trocar de conta (2026-12-22), o último; só não aparece onde já se escolhe a conta.
Escolha menu(bool temaEscuro, bool comBloquear = false, bool comTrocar = true);
// O mesmo painel no lugar do menu do Launcher (x 0 a 119, abaixo da barra), sem escurecer
// de novo o resto (o menu do Launcher já escureceu).
Escolha menuEsquerda(bool temaEscuro, bool comBloquear);

// Faz o que foi escolhido. contaAberta: o id da conta em uso (nullptr antes do login).
// Só volta se a pessoa cancelou o aviso ou escolheu Bloquear ou TrocarConta (quem chamou cuida disso).
void executar(Escolha e, const char* contaAberta);

// Escurece um pedaço da tela (lendo os pixels de volta pela SPI).
void escurecerArea(int x, int y, int w, int h, int porcento = 40);

// Fecha de verdade os apps da conta: apaga o estado suspenso deles (/usuarios/<conta>/tmp).
void fecharProgramas(const char* conta);

// "Você já pode desligar esse equipamento". Fica parada até a chave física cortar a
// bateria; o teclado não faz mais nada (o shell da serial continua atendendo).
[[noreturn]] void desligar();

// "Para ligar de novo, aperte o botão G0" por 3 s, apaga a tela e entra em sono profundo.
// O botão G0 acorda o aparelho, que começa como um boot normal.
[[noreturn]] void dormir();

[[noreturn]] void reiniciar();

}  // namespace tela_energia

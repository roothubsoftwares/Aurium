#pragma once
// Desligar e Dormir (CLAUDE.md, seção 5, "Desligar e Dormir").
// As duas funções não voltam.

namespace tela_energia {

// "Você já pode desligar o seu equipamento." Fica parada até a chave física cortar a
// bateria; o teclado não faz mais nada (o shell da serial continua atendendo).
[[noreturn]] void desligar();

// Mostra "Para ligar novamente, aperte o botão G0." por 3 s, apaga a tela e entra em sono
// profundo. O botão G0 acorda o aparelho, que começa como um boot normal.
[[noreturn]] void dormir();

}  // namespace tela_energia

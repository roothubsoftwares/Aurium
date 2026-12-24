#pragma once
// O modo "central" do Aurium Remote (2026-12-22): o programa do PC, no estilo do iTunes, mostra
// este aparelho, instala apps da Loja e atualiza o sistema pelo cabo USB ou pela mesma rede.
//
// Usa a ligação local de core/m5remote.cpp, com a mesma prova de chave (só um PC que a pessoa
// já aceitou no aparelho entra), mas não manda a tela nem recebe teclas. O PC só pede:
// **nada é instalado sem o "Sim" de um pop-up neste aparelho**, com a conta de um administrador
// aberta, e o pacote passa pelas mesmas conferências de sempre (core/aup.h, core/ota.h).
//
// PC -> aparelho (JSON)                     aparelho -> PC
//   {"t":"info"}                              {"t":"info",...}, um {"t":"app",...} por app, {"t":"info_fim"}
//   {"t":"app","tam":N,"c":bool}              {"t":"pode"} ou {"t":"nao","motivo":..}
//   {"t":"sistema","sig":"<as 2 linhas>"}     {"t":"confirme"}, e depois {"t":"pode"} ou {"t":"nao",..}
//   {"t":"log"}                               {"t":"log","partes":[[numero,bytes],...]}
//   {"t":"log","n":N,"pos":P}                 'L' numero(u32 LE) posição(u32 LE) dados (vazio = acabou)
//   'D' posição(u32 LE) dados                 'a' recebido(u32 LE), a cada pedaço
//   {"t":"cancelar"}                          {"t":"confirme"}, {"t":"prog","feito":..,"total":..},
//                                             {"t":"feito","versao":..} ou {"t":"nao","motivo":..}
// O registro (core/registro.h) só vai com o modo desenvolvedor ligado: senão, {"t":"log","impede":"dev"}.
// Um pedaço fora da posição esperada não é gravado: o 'a' diz de onde continuar.

#include <stddef.h>
#include <stdint.h>

namespace central {

// Chamados pela ligação (m5remote.cpp).
void comecar(const char* nomePc);
void texto(const char* json);
void binario(const uint8_t* p, size_t n);
void fim();              // a ligação caiu ou o PC saiu
bool transferindo();     // chegando um arquivo, ou o PC lendo o registro: a ligação merece mais tempo por volta

// No sistema::tick(): os pop-ups e a instalação, por cima da tela atual.
void verificar();

}  // namespace central

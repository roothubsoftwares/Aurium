#pragma once
// O gerenciador de dispositivos (CLAUDE.md, seção 8): como está cada peça do aparelho e o
// Reconectar, que desliga e liga de novo a parte do sistema que cuida dela, sem reiniciar o aparelho.

#include <stdint.h>

namespace dispositivos {

enum class Peca : uint8_t { Cartao, Wifi, Bluetooth, Tela, Bateria, Som, Teclado, Interna, Ir, Microfone, Usb };
constexpr int N = 11;

enum class Estado : uint8_t {
    Ok,
    Desligado,  // Wi-Fi e Bluetooth
    Ausente,    // o cartão nunca respondeu desde que o aparelho ligou: pode não haver um
    Testar,     // só a pessoa sabe dizer se funciona (som e infravermelho), ou ninguém testou ainda
    Erro,
};

void conferir();  // lê o cartão, a tela, a memória interna e a bateria de verdade (até ~1 s com um cartão mudo)
Estado estado(Peca p);
bool semFormato();  // o cartão responde, mas não tem um formato que o Aurium leia
void responder(Peca p, bool funcionou);  // o que a pessoa disse do teste

bool ocupada(Peca p);  // algo está usando a peça agora e se perderia (não dá para reconectar)
// Trava a tela por até uns 5 s. Depois, estado() diz como ficou.
void reconectar(Peca p);
void testar(Peca p);   // Som: um bip; Ir: pisca por 2 s; Microfone: escuta

void atualizar();      // a cada volta: um toque no botão G0 religa o teclado

}  // namespace dispositivos

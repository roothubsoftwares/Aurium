#pragma once
// Bluetooth com o celular (CLAUDE.md, seção 9.1), pela pilha NimBLE.
//
// O aparelho se apresenta como "Bangle.js Aurium" e fala com o Gadgetbridge (Android): recebe
// as notificações e a hora. O celular é pareado com um código de 6 números mostrado nos dois,
// e a chave fica na NVS. Sem parear, nada do que chega é lido. Um celular novo só é aceito com
// a tela do Bluetooth aberta (parear), e cada celular é da conta em que foi pareado.
//
// Ligado com "Receber mensagens do celular", fica conectado direto, em modo econômico. Sem
// ela, desliga sozinho: 5 min depois de ligar e 2 min sem tráfego. Desligado, devolve a RAM.
//
// Só a tarefa principal chama; o que vem da pilha passa por uma fila.

#include <stddef.h>
#include <stdint.h>

namespace bluetooth {

enum class Estado : uint8_t { Desligado, Esperando, Conectado };
Estado estado();
bool ligado();
const char* conectadoA();  // o nome do celular, ou "" (só depois de autenticado)

// A chave do Bluetooth: grava a escolha. Falso se não havia RAM para a pilha.
bool ligar(bool sim);
// "Receber mensagens do celular", da conta. Ligar também liga o Bluetooth.
bool receber(bool sim);

// Responde a uma notificação do celular (ui/app_mensagens): o Gadgetbridge usa o "Responder" dela,
// então sai pelo próprio WhatsApp, Instagram... Falso se não foi para o celular; que ele recebeu
// não quer dizer que o aplicativo enviou.
bool responderMensagem(uint32_t id, const char* texto);

// A conta entrou (liga se estava ligado) ou saiu (nullptr: desliga, sem mudar a escolha).
void entrouConta(const char* id);
void atualizar();  // a cada volta

// Com a tela do Bluetooth aberta, um celular novo pode parear.
void aceitarNovos(bool sim);
// Um celular pediu para parear: o código a conferir nos dois.
bool pedido(uint32_t& codigo);
void responder(bool sim);

// Os celulares pareados com a conta aberta.
constexpr int MAX_APARELHOS = 6;
struct Aparelho {
    uint8_t end[6];
    uint8_t tipo;
    char conta[24];
    char nome[32];
};
int lembrados(Aparelho* out);
void esquecer(const Aparelho& a);
void esquecerConta(const char* id);  // a conta foi excluída

// Desliga por um tempo sem mudar a escolha da pessoa: um app que não cabe na RAM junto com ele.
void pausar(bool sim);

#ifdef AURIUM_TESTE_SERIAL
void testar(const uint8_t* b, size_t n);  // como se o celular tivesse mandado
#endif

}  // namespace bluetooth

#pragma once
// As conversas do celular que dá para responder (WhatsApp, Instagram...), para o app Mensagens
// (CLAUDE.md, seção 11). Vêm das notificações do Gadgetbridge com "reply": true. Ficam só na RAM
// e são da conta aberta: somem ao sair dela ou desligar. O conteúdo nunca vai para a serial, o
// registro nem o disco. Só a tarefa principal pode chamar.

#include <stdint.h>
#include <time.h>

namespace mensagens {

constexpr int MAX_CONVERSAS = 8, MAX_MSGS = 40;  // passando disso, sai a mais antiga
constexpr int MAX_RESPOSTA = 160;                // bytes

struct Conversa {
    uint16_t chave = 0;  // não muda enquanto a conversa existir; 0 = nenhuma
    uint32_t id = 0;     // a última notificação dela: é a que se responde
    time_t quando = 0;   // 0 = a hora não estava acertada
    bool nova = false;   // chegou algo que ainda não foi aberto
    char app[24] = "";
    char nome[56] = "";
};

struct Msg {
    uint16_t chave;
    bool minha;
    char* texto;
};

// Falso se é uma repetição da que já estava aqui.
bool chegou(uint32_t id, const char* app, const char* nome, const char* texto);
// Manda pelo celular; se foi, a resposta entra na conversa.
bool responder(uint16_t chave, const char* texto);

int quantidade();
const Conversa& conversa(int i);  // 0 = a mais recente
int indice(uint16_t chave);       // -1 se não existe mais
uint16_t procurar(const char* app, const char* nome);  // a chave, ou 0
int quantas(uint16_t chave);
const Msg& mensagem(uint16_t chave, int i);  // 0 = a mais antiga

void lida(uint16_t chave);
void apagar(uint16_t chave);
void limpar();
uint32_t mudancas();

// A última que chegou e ainda não foi mostrada no aviso (ui/aviso_mensagem), ou 0.
uint16_t paraAvisar();
void avisada();

// A conversa que o app deve abrir (o aviso e as Notificações pedem; o app toma).
void pedirAbrir(uint16_t chave);
uint16_t tomarPedido();

// O que estava sendo escrito, para o app minimizado. Só um.
void guardarRascunho(uint16_t chave, const char* texto);
const char* rascunho(uint16_t chave);

}  // namespace mensagens

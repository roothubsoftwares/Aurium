#pragma once
// Rádio pela internet (2026-12-24): um fluxo MP3 por http://, decodificado aqui e tocado no
// alto-falante. É do sistema, não do app: continua tocando com o app minimizado (CLAUDE.md, seção 7,
// "Áudio em segundo plano"). Quem usa é a API radio dos apps (app/lua_app.cpp), com as permissões
// "net" e "audio".
//
// Uma tarefa própria, que só existe enquanto toca, lê a rede, decodifica (lib/minimp3) e enche a fila
// do alto-falante. Custa ~40 KB de RAM (mais, até 56, se houver). Só http://: o TLS custaria mais ~45 KB, e o que chega é tratado
// como dado sem confiança de qualquer jeito. O endereço é conferido antes de ligar (rede::publico).
//
// Todas as funções são da tarefa principal, menos ceder().

#include <stdint.h>

namespace radio {

enum class Estado : uint8_t { Parada, Conectando, Tocando, Pausada, Erro };
enum class Falha : uint8_t { Nenhuma, SemWifi, SemMemoria, SemResposta, Formato };

constexpr int KB = 40;
constexpr int MAX_URL = 200;

struct Info {
    Estado estado = Estado::Parada;
    Falha falha = Falha::Nenhuma;
    int kbps = 0;
    int nivel = 0;       // o volume do som agora, de 0 a 100 (para desenhar)
    char titulo[128];    // o que a rádio diz que está tocando (UTF-8), ou ""
};

// Troca de rádio se já estiver tocando outra. Falso se o endereço não serve ou falta RAM.
bool tocar(const char* url, const char* nome, const char* app);
void parar();
Info info();
bool ativa();              // tocando, conectando ou pausada
const char* nome();        // da rádio atual
const char* url();
const char* app();         // o app que a ligou

// Um app que não cabe na RAM junto com ela: sai e volta sozinha.
void pausar(bool sim);
// Solta a RAM por 'ms' (a Loja, que precisa do TLS) e volta sozinha quando couber. De qualquer tarefa.
void ceder(uint32_t ms);
void atualizar();          // a cada volta do sistema

}  // namespace radio

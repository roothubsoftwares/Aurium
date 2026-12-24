#pragma once
// Configurações gravadas no SD (CLAUDE.md, seção 7.1):
//   /config/settings.json                    o que vale para o aparelho todo
//   /usuarios/<id>/config/preferencias.json  as preferências de cada conta (9.13)
// Redes Wi-Fi, senhas e pareamentos ficam na NVS, nunca aqui.
// Tudo é salvo na hora (seção 9): quem muda um valor chama salvar() / salvarConta().

#include "../ui/cores.h"
#include <stdint.h>
#include "idioma.h"

namespace config {

struct Aparelho {
    idioma::Lingua idioma = idioma::Lingua::En;  // usado antes do login (setup, bloqueio)
    char fuso[40] = "Europe/London";
    char nome[24] = "Cardputer";               // nome do equipamento (até 20 caracteres)
    bool horaAutomatica = true;                // 9.5
    bool formato24h = true;
    uint8_t brilho = 30;                       // 9.9, em %, mínimo 10
    uint16_t apagarTelaSeg = 60;               // 0 = nunca
    uint16_t bloquearSeg = 0;                  // 0 = ao apagar a tela
    uint8_t volume = 70;                       // 9.8, em %
    bool wifiLigado = true;                    // 9.2
    bool bluetoothLigado = false;              // 9.1: só volta sozinho com as mensagens ligadas
    bool procurarAtualizacoes = true;          // 9.11
    bool saudeBateria = false;                 // 9.12: avisos em 20% e 80% (só administrador)
    bool modoDesenvolvedor = false;            // 12.3
    bool receptorUsb = true;                   // teclado e mouse na porta USB (core/receptor.h)
    uint8_t mouseVel = 3;                      // velocidade do ponteiro, 1 a 5
    // Sobe ao ligar (core/inicio.h)? -1 = como estava, 0 = não, 1 = sim. Só com o modo desenvolvedor.
    int8_t inicioWifi = -1, inicioBluetooth = -1, inicioRemote = -1;
};

// Preferências de uma conta. COR_PADRAO = usar o wallpaper padrão.
constexpr int32_t COR_PADRAO = -1;
struct Conta {
    idioma::Lingua idioma = idioma::Lingua::En;
    bool temaEscuro = false;
    bool porcentagem = true;                   // 9.3: porcentagem + desenho da bateria
    int32_t fundoArea = COR_PADRAO;            // ou uma cor sólida RGB565
    int32_t fundoBloqueio = COR_PADRAO;
    // De que papel de parede do aparelho veio a imagem própria (ui/fundo.h); "" = de um arquivo.
    char papelArea[24] = "", papelBloqueio[24] = "";
    uint16_t corBarra = cor::DESTAQUE;         // a cor padrão (ui/cores.h)
    bool bordaGrossa = false;                  // 9.7
    uint8_t tamanhoTexto = 0;                  // 0 pequeno, 1 médio, 2 grande (ui/estilo.h)
    bool mensagens = false;                    // 9.1: receber as mensagens do celular
    uint8_t tecladoUsb = 0;                    // idioma do teclado na porta USB, com os mesmos números
    uint8_t tecladoPc = 0;                     // teclado pelo cabo USB: 0 = o do idioma, 1 pt, 2 en, 3 es
    bool pastasEmLista = false;                // a janela de pastas: blocos ou lista
    // Apps escolhidos do dock (2026-12-22), na ordem. O Meu M5, a Lixeira e o Editar são fixos
    // e não entram aqui.
    static constexpr int MAX_AREA = 8;
    char area[MAX_AREA][24] = {"configuracoes", "remote", "loja", "terminal", "arquivos"};
    int nArea = 5;
};

// --- Aparelho ----------------------------------------------------------------------------
void carregar();       // lê o settings.json e aplica fuso, idioma e brilho
void salvar();
Aparelho& aparelho();

// --- Conta que está usando o aparelho -----------------------------------------------------
// Carrega as preferências e aplica idioma e tema. nullptr = nenhuma (telas antes do login).
void entrarNaConta(const char* idConta);
Conta& conta();

// Os apps no dock da conta aberta. Já gravam.
bool fixoNaArea(const char* id);  // Meu M5 e Lixeira: sempre lá
bool naArea(const char* id);
bool porNaArea(const char* id);  // falso se não cabe mais nenhum
void tirarDaArea(const char* id);
const char* idConta();  // "" antes do login
void salvarConta();

// Lê as preferências de outra conta sem trocar a atual (ex.: wallpaper de bloqueio no login).
Conta lerConta(const char* idConta);
// Grava as preferências de uma conta (usado pelo setup, antes de entrar nela).
void gravarConta(const char* idConta, const Conta& c);

const char* codigo(idioma::Lingua l);  // "pt", "en", "es"

}  // namespace config

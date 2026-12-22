#pragma once
// Barra superior (CLAUDE.md, seção 5; layout novo de 2026-12-19): faixa de 240x15 na cor da
// barra (padrão #008EB5) com, da esquerda para a direita, o botão do Launcher, os apps
// abertos, o Fn e o Aa, a caixa de status (notificação, atualização, volume, Wi-Fi), a bateria
// e a hora. Os itens que recebem foco (área de trabalho, Tab) ganham um contorno de 1 px.

#include <stdint.h>

namespace barra {

enum class Item : uint8_t { Nenhum, Launcher, App, Notificacao, Atualizacao, Volume, Wifi, Minimizar, Fechar };

struct Foco {
    Item item = Item::Nenhum;
    int indice = 0;  // qual app aberto (Item::App)
};

// Desenha a barra inteira (relê a lista de apps abertos).
void desenhar();

// Redesenha se algo mudou (minuto, bateria, Fn, Caps, Wi-Fi...). Chamar no loop das telas.
void atualizar();

// Foco da área de trabalho na barra (Nenhum = sem contorno). Redesenha.
void definirFoco(Foco f);
Foco foco();

// Janela de pastas (2026-12-20): Minimizar e Fechar no fim da barra, depois da hora (a
// bateria e a hora vão 32 px para a esquerda). O foco neles vem por definirFoco.
void definirJanela(bool sim);
bool emJanela();

// O app que está na tela agora (com a bolinha embaixo), ou nullptr na área de trabalho.
void definirAppNaTela(const char* id);
const char* appNaTela();  // "" na área de trabalho

// Apps abertos mostrados na barra (o da tela e os suspensos), na ordem da barra.
int quantidadeAbertos();
const char* aberto(int i);

// Caixa de status: a bolinha verde (notificação nova) e o ícone de download (atualização
// do sistema, 9.11) ainda não têm quem os ligue; por enquanto só o shell ("barra notif on").
void definirNotificacao(bool sim);
void definirAtualizacao(bool sim);

// Itens visíveis da caixa de status, da esquerda para a direita. Devolve quantos.
constexpr int MAX_STATUS = 4;
int itensStatus(Item* out, int max);

}  // namespace barra

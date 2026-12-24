#pragma once
// Barra superior (CLAUDE.md, seção 5, "Visual novo"; 2026-12-22). Da esquerda para a direita:
// o "a" do Launcher, os apps abertos (o da frente com um traço verde embaixo), o Fn, o Aa, a
// notificação e a atualização (só quando ativos) e a hora, que abre o Status. Na área de
// trabalho ela é uma placa sobre a foto e mostra a bateria; numa janela tem a cor de destaque
// e, no fim, o Minimizar e o Fechar. Os itens em foco ganham um contorno de 1 px.

#include <stdint.h>

struct Fundo;

namespace barra {

enum class Item : uint8_t { Nenhum, Launcher, App, Notificacao, Atualizacao, Hora, Minimizar, Fechar };

struct Foco {
    Item item = Item::Nenhum;
    int indice = 0;  // qual app aberto (Item::App)
};

// Desenha a barra inteira (relê a lista de apps abertos).
void desenhar();

// Branco ou preto: a cor dos textos e ícones sobre uma barra desta cor.
uint16_t corDoTexto(uint16_t corBarra);

// Redesenha se algo mudou (minuto, bateria, Fn, Caps, Wi-Fi...). Chamar no loop das telas.
void atualizar();

// Foco da área de trabalho na barra (Nenhum = sem contorno). Redesenha.
void definirFoco(Foco f);
Foco foco();

// Uma janela está aberta: Minimizar e Fechar no fim da barra, depois da hora. O foco neles vem
// por definirFoco. textoDaConta: a barra cresce com o tamanho do texto (só as telas que contam
// com isso; as outras têm a barra fixa de 15 px).
void definirJanela(bool sim, bool textoDaConta = false);
bool emJanela();

// Área de trabalho: a barra vira uma placa sobre esta foto (medida por fundo::medirMesa).
// nullptr = a barra na cor de destaque. Guarda uma cópia.
void definirMesa(const Fundo* f);

Foco itemEm(int x);  // o item naquele ponto da barra (o clique do mouse)

int altura();  // 15, 17 ou 19

// O desenho da bateria (24x10, com o pino em x - 2) direto na tela, para o Status.
void bateriaEm(int x, int y, uint16_t cor, uint16_t fundo);

// O app que está na tela agora (com a bolinha embaixo), ou nullptr na área de trabalho.
void definirAppNaTela(const char* id);
const char* appNaTela();  // "" na área de trabalho

// Apps abertos mostrados na barra (o da tela e os suspensos), na ordem da barra.
int quantidadeAbertos();
const char* aberto(int i);

// A bolinha verde (notificação nova) e o ícone de download (atualização
// do sistema, 9.11) ainda não têm quem os ligue; por enquanto só o shell ("barra notif on").
void definirNotificacao(bool sim);
void definirAtualizacao(bool sim);

// O que recebe foco na barra, da esquerda para a direita, sem o Minimizar e o Fechar: Launcher,
// apps abertos, notificação, atualização e hora. Devolve quantos.
constexpr int MAX_ITENS = 10;
int itens(Foco* out);

}  // namespace barra

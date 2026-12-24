#pragma once
// O que abre ao ligar (CLAUDE.md, seção 8, "Ao ligar"). Só vale com o modo desenvolvedor ligado e
// numa conta de administrador. Os serviços são do aparelho (config: inicioWifi...); os apps, da
// conta: /usuarios/<conta>/config/inicio.json.
//
// Só um app cabe na RAM: o último da lista abre na tela, e os outros ficam minimizados, sem RAM.

#include <stddef.h>
#include <stdint.h>

namespace inicio {

// Quanto cada serviço ocupa, em KB. O aparelho não mede cada um: são as medições do projeto
// (docs/ANDAMENTO.md).
constexpr int KB_REMOTE = 45, KB_BLUETOOTH = 49, KB_WIFI = 36;
constexpr int KB_RESERVA = 40;  // o que tem de sobrar para o sistema

bool vale();  // administrador e modo desenvolvedor

constexpr int MAX = 12;
struct Lista {
    char id[MAX][24];
    int n = 0;
    int casa(const char* app) const;  // -1 = não está
};
void ler(Lista& l);
void gravar(const Lista& l);

enum class Servico : uint8_t { Wifi, Bluetooth, Remote };
int kb(Servico s);
bool liga(Servico s);            // sobe ao ligar?
void definir(Servico s, bool sim);
int kbApp(const char* id);       // na tela
int livreAoLigar(const Lista& l);  // a previsão, em KB

void noBoot();  // depois de config::carregar(), antes do Wi-Fi
// A conta entrou: deixa os apps minimizados e diz qual abrir na tela. Uma vez por boot e por conta.
// 'pulou': da última vez o aparelho desligou logo depois de abri-los, e agora nada foi aberto.
bool aoEntrar(int conta, char* app, size_t tam, bool& pulou);
void abriu();    // o app da tela saiu: deu certo
void atualizar();  // ou ficou 30 s aberto

}  // namespace inicio

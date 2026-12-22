#pragma once
// A Aurium Store no aparelho (CLAUDE.md, 12.1; formato em docs/FORMATO.md do AuriumStore).
//
// O catálogo (catalogo.json + .sig) vem do repositório público por HTTPS, tem a assinatura
// Ed25519 conferida e fica guardado em /cache/loja (no cartão ou, sem ele, no C:). Ele é
// conferido de novo a cada abertura, porque o cartão pode ser mudado em outro computador, e
// uma série menor que a última vista é recusada. O nome de cada imagem é o SHA-256 dela, e o
// do pacote está no catálogo: tudo o que baixa é conferido por essa assinatura.
//
// A rede roda numa tarefa própria, para a tela não travar. As funções marcadas [tarefa] são
// para chamar de dentro de rodar(); as outras, da tela, com a tarefa parada (ocupada() falso).

#include <FS.h>
#include <stddef.h>
#include <stdint.h>
#include <functional>

namespace loja {

constexpr int MAX_APPS = 60, MAX_PRINTS = 4, MAX_SOBRE = 600;

enum class Erro { Ok, SemWifi, SemMemoria, SemConexao, Resposta, Assinatura, Disco, Cancelado };

struct Imagem {
    char nome[69] = "";  // <sha256>.bin (ícone) ou .jpg (print)
};

// O que a grade precisa de cada app. A ficha completa é lida do disco quando a página abre.
struct App {
    char id[24];
    char nome[28];     // no idioma atual
    char versao[16];
    uint16_t cor;
    uint32_t posicao;  // onde ele começa no catalogo.json
    Imagem icone;
};

struct Ficha {
    char autor[41];
    char sobre[MAX_SOBRE + 1];
    char atualizado[11];  // AAAA-MM-DD
    char categoria[16];
    char auriumMin[16];
    bool classico, adv;   // aparelhos em que roda
    uint8_t permissoes;   // bit i = aup::PERMISSOES[i]
    uint32_t tamanho;
    char sha256[65];
    char url[200];
    Imagem prints[MAX_PRINTS];
    int nPrints;
};

// --- A tarefa da rede --------------------------------------------------------------------
bool abrir();   // cria a tarefa; falso sem memória
void fechar();  // cancela, fecha a conexão e devolve a memória
void rodar(std::function<void()> trabalho);
bool ocupada();
void cancelar();             // o trabalho atual para assim que der
void parar();                // cancela e espera ele parar (uma conexão em curso leva até 10 s)
void soltarConexao();        // devolve os ~45 KB do TLS (com a tarefa parada)
extern volatile uint32_t feito, total;  // andamento do download atual (total 0 = desconhecido)

// [tarefa] Traz o catálogo novo, se houver. Com erro, o guardado continua valendo.
Erro sincronizar();
// [tarefa] Baixa uma imagem para o cache.
Erro baixarImagem(const Imagem& im);
// [tarefa] Baixa o pacote para arquivoPacote().
Erro baixarPacote(const Ficha& f);

// --- O que está guardado -----------------------------------------------------------------
fs::FS& disco();
const char* arquivoPacote();
void apagarPacote();
// [tarefa: o Ed25519 pede pilha] O catálogo guardado confere?
bool catalogoValido();
// Lê a lista (até max). Devolve quantos, ou -1 se não deu para ler.
int listar(App* out, int max);
bool lerFicha(const App& a, Ficha& f);
bool temImagem(const Imagem& im);
// A imagem inteira na memória (malloc), conferida pelo hash, ou nullptr.
uint8_t* lerImagem(const Imagem& im, size_t& n);

}  // namespace loja

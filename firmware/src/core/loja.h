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
constexpr int MAX_BANNERS = 6, MAX_TEMAS = 16, PAPEIS_TEMA = 6;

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
    bool jogo;         // categoria "jogos"
    uint32_t posicao;  // onde ele começa no catalogo.json
    Imagem icone;
};

// A propaganda do alto e a aba Papéis de parede (2026-12-23). As imagens são cruas: largura,
// altura, 0, 0 e RGB565 com o byte alto primeiro.
struct Banner {
    char app[24];
    Imagem imagem;
};
struct Papel {
    char id[24];     // os do sistema têm o nome do arquivo em /system/wallpapers, sem o .raw
    char nome[28];   // no idioma atual
    Imagem imagem;   // a miniatura
    Imagem arquivo;  // <sha256>.raw: a imagem inteira, 240x135, como em ui/fundo.h
};
// Uma tela da aba Papéis de parede. Só o tema que está na tela fica na memória.
struct Tema {
    char nome[20];
    Papel papeis[PAPEIS_TEMA];
    int n = 0;
};
struct Vitrine {
    Banner banners[MAX_BANNERS];
    uint32_t temas[MAX_TEMAS];  // onde cada um começa no catalogo.json
    int nBanners = 0, nTemas = 0;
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
// [tarefa] Baixa a imagem inteira de um papel de parede para o cache.
Erro baixarPapel(const Papel& p);
// [tarefa] Baixa o pacote para arquivoPacote().
Erro baixarPacote(const char* url, uint32_t tamanho, const char* sha256);

// --- O que está guardado -----------------------------------------------------------------
fs::FS& disco();
const char* arquivoPacote();
void apagarPacote();
// [tarefa: o Ed25519 pede pilha] O catálogo guardado confere?
bool catalogoValido();
// Lê a lista (até max), do mais baixado para o menos, e os banners e papéis de parede. Devolve
// quantos apps, ou -1 se não deu para ler.
int listar(App* out, int max, Vitrine& v);
bool lerFicha(const App& a, Ficha& f);
bool lerTema(const Vitrine& v, int i, Tema& t);
bool temImagem(const Imagem& im);
// Passa o papel do cache para o lugar dele, no cartão ou no C:, conferindo o hash.
bool copiarPapel(const Papel& p, const char* destino);
// O SHA-256 de um arquivo do C:, em hexadecimal; falso se ele não existir.
bool hashDoC(const char* caminho, char hex[65]);
// A imagem inteira na memória (malloc), conferida pelo hash, ou nullptr.
uint8_t* lerImagem(const Imagem& im, size_t& n);

}  // namespace loja

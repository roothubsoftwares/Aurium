#pragma once
// Pacotes de app .aup (CLAUDE.md, 12.2; formato em docs/FORMATO.md do AuriumStore).
//
// Um .aup é um zip sem compressão: SIGNATURE (só nos assinados), ARQUIVOS (SHA-256, tamanho e
// caminho de cada arquivo), manifest.json e o resto. A assinatura Ed25519 cobre o ARQUIVOS, e
// ele cobre todo o resto. O pacote é lido aos poucos (2 KB por vez).
//
// Também instala um projeto do UIFlow2 solto (contador.py, com o código da aba Python do site):
// vira um app não assinado, com o nome do arquivo, e segue o mesmo caminho dos pacotes.
//
// O app instalado guarda o ARQUIVOS e a SIGNATURE dele: é com eles que o sistema sabe, depois,
// que um app em /apps é assinado e que o código não mudou (7.1).

#include <FS.h>
#include <stddef.h>
#include <stdint.h>

namespace aup {

enum class Resultado {
    Ok,
    SemArquivo,
    Danificado,          // zip, lista ou manifesto fora do formato
    AssinaturaInvalida,  // ou assinado para outro app
    Alterado,            // um arquivo não confere com a lista
    NaoAssinado,         // e o modo desenvolvedor está desligado
    IdReservado,         // o id é de um app do sistema
    SistemaAntigo,       // pede um Aurium OS mais novo
    SemEspaco,
    ErroGravacao,
    SemMemoria,
    SoBlocos,            // um .m5f2: guarda os blocos do UIFlow2, não o código Python
};

struct Info {
    char id[24];
    char nome[3][28];       // pt, en, es
    char autor[41];
    char versao[16];
    char auriumMin[16];
    uint8_t permissoes;     // bit i = PERMISSOES[i]
    uint16_t memoriaKb;
    char cor[8];
    uint32_t tamanho;       // soma dos arquivos
    uint32_t noDisco;       // o que ocupa na memória interna (blocos de 4 KB)
    uint16_t arquivos;
    bool assinado, chaveTeste;
    uint32_t iconePos, iconeTam;  // o icon.png dentro do .aup (0 = não tem)
    bool projeto;           // um .py solto
    char faltam[48];        // módulos que ele usa e o Aurium não tem ("unit, m5ui")
    // O que já está no aparelho
    bool instalado, instaladoNoC;
    char versaoInstalada[16];
};

constexpr const char* PERMISSOES[] = {"net", "sd", "docs", "audio", "mic", "bt", "ir"};
constexpr int N_PERMISSOES = 7;

// Um arquivo que o Instalador abre, pelo nome: .aup, .py (ou .py.txt, do Bloco de Notas) e .m5f2.
bool abrivel(const char* nome);

using Progresso = void (*)(uint32_t feito, uint32_t total);

// Confere o pacote inteiro (assinatura e todos os hashes), sem gravar nada.
Resultado conferir(fs::FS& fs, const char* arquivo, Info& info, Progresso p = nullptr);

// Instala no C: ou no cartão. Confere tudo de novo enquanto grava, e recusa se o pacote não é
// mais o que conferir() mostrou. O app antigo só sai depois que o novo está inteiro no disco.
Resultado instalar(fs::FS& fs, const char* arquivo, const Info& mostrado, bool noC, Progresso p = nullptr);

// A versão instalada de um app. Falso se ele não está no aparelho.
bool versaoInstalada(const char* id, char* out, size_t tam);

// Desfaz uma instalação interrompida (queda de energia). Chamar no boot, com os discos montados.
void recuperar();

// O app em /apps/<id> tem uma assinatura que vale, e o manifest.json é o assinado?
bool appAssinado(fs::FS& fs, const char* id);
// O conteúdo lido de /apps/<id>/<rel> é o que a lista do app diz?
// Os programas .lua do app, como a assinatura diz que são: quem os carrega confere o SHA-256
// enquanto lê, sem guardar o arquivo inteiro. Devolve quantos são, ou -1 se a assinatura não vale.
struct Codigo {
    char nome[32];
    uint32_t tam;
    uint8_t sha[32];
};
int codigosAssinados(fs::FS& fs, const char* id, Codigo* out, int max);
bool conteudoConfere(fs::FS& fs, const char* id, const char* rel, const uint8_t* dados, size_t n);

int compararVersoes(const char* a, const char* b);  // <0, 0 ou >0
const char* texto(Resultado r);                      // para a serial

}  // namespace aup

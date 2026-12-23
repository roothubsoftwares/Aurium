#pragma once
// Contas do aparelho (CLAUDE.md, seção 9.13).
//
// Nome, tipo, desenho da foto e senha ficam na NVS (flash), nunca no SD. A senha é
// guardada só como hash PBKDF2-HMAC-SHA256 com salt aleatório. As pastas de cada conta
// ficam em /usuarios/<id>/ (seção 7.1).

#include <stddef.h>
#include <stdint.h>

namespace contas {

constexpr int MAXIMO = 30;

struct Conta {
    char id[24];      // identificador interno, sem espaço nem acento
    char nome[40];    // nome mostrado na tela (UTF-8)
    bool admin;
    uint8_t avatar;   // 0 a 9 (desenhos padrão, ui/avatar.h)
    bool temSenha;
};

// Lê as contas da NVS. Chamar no boot.
void carregar();

// Cria as pastas da conta que faltarem (no C: e no cartão).
void criarPastas(const char* id);
// Tira do C: as pastas vazias das outras contas (nullptr = de todas).
void enxugar(const char* menos);

int quantidade();
const Conta& conta(int i);

// Cria uma conta. A primeira é sempre administrador. senha vazia ou nullptr = sem senha.
// Devolve o índice ou -1 (limite de MAXIMO, sem espaço na NVS, nome vazio ou erro de gravação).
int criar(const char* nome, const char* senha, bool admin);

bool apagar(int i);

// Confere a senha. Respeita a espera crescente: se ainda estiver esperando, devolve false
// sem conferir. Conta sem senha aceita qualquer coisa.
bool conferirSenha(int i, const char* senha);
// Senha nova (vazia ou nullptr = remover a senha). Quem chama confere a atual antes.
bool definirSenha(int i, const char* senha);
bool renomear(int i, const char* nome);  // só o nome mostrado; o id interno não muda
// Trocar o tipo. Recusa tirar o último administrador.
bool definirAdmin(int i, bool admin);
int administradores();

// Milissegundos que ainda faltam para poder tentar de novo (0 = pode tentar).
uint32_t esperaRestanteMs(int i);

// Número de tentativas erradas seguidas.
int falhas(int i);

}  // namespace contas

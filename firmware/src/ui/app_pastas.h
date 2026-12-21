#pragma once
// Janela de pastas (2026-12-19): a mesma janela serve o Meu M5 (começa no aparelho, com o
// cartão SD), o Arquivos (começa nos Documentos da conta) e a Lixeira. Layout no CLAUDE.md, seção 11,
// "Janela de pastas".

#include <stddef.h>
#include <FS.h>

namespace app_pastas {

enum class Inicio { MeuM5, Documentos, Lixeira };
enum class Saida { Fechar, Minimizar, Bloquear };

Saida executar(Inicio inicio);

// Escolhe uma imagem (.jpg, .jpeg, .png ou .bmp), começando nos Documentos da conta
// (Personalizar → Tela de fundo → Escolher, 2026-12-20). true e 'caminho' preenchido se
// escolheu; false com Esc. Desenha por cima da tela; quem chamou redesenha depois.
bool escolherImagem(char* caminho, size_t tam);

// A Lixeira da conta (/usuarios/<conta>/lixeira, 2026-12-20) tem algo? (ícone cheio)
bool lixeiraCheia();

// O caminho que escolherImagem devolve é o da janela: estes dizem em que disco ele está
// (C: ou cartão) e o caminho dentro dele.
fs::FS& disco(const char* caminho);
const char* caminhoNoDisco(const char* caminho);

// Para o Terminal (2026-12-21): as mesmas regras da janela, com os caminhos dela (o cartão
// como sempre, "/usuarios/..."; a memória interna com "/.c" na frente).
namespace caminhos {
void documentos(char* out, size_t tam);                   // os Documentos da conta
bool visivel(const char* pasta, const char* nome);        // a conta vê este item?
bool caminhoVisivel(const char* caminho);                 // cada pasta do caminho é visível?
bool podeMudar(const char* caminho);                      // dá para criar, apagar ou mover aqui?
bool montado(const char* caminho);
bool existe(const char* caminho);
File abrir(const char* caminho, const char* modo);
bool criarPasta(const char* caminho);
bool apagarTudo(const char* caminho);                     // arquivo ou pasta com tudo dentro
bool mover(const char* de, const char* para);
bool copiar(const char* de, const char* para);            // pastas com tudo dentro
bool admin();
}  // namespace caminhos

}  // namespace app_pastas

#pragma once
// Campo de texto com rótulo (layout das telas de digitação do setup, seção 10):
// rótulo em Roboto 18 + 10 px + campo de 138x30, o conjunto centralizado em x = 120.
// Usado pelo setup e pelas Configurações. A borda é sempre da cor padrão (seletor::cor(),
// 2026-12-19), e toda senha mostra o último caractere por 2 s antes de virar •.

#include <stddef.h>
#include <stdint.h>
#include "../hal/teclado.h"
#include "fundo.h"
#include "texto.h"

namespace campo {

constexpr int LARGURA = 138, ALTURA = 30;

struct Campo {
    const char* rotulo = "";
    char buf[164] = "";
    int tam = 0;
    int max = 32;
    bool mascara = false;
    bool revelar = true;      // senha: o último caractere aparece por 2 s (ou até a próxima tecla)
    bool revelando = false;
    uint32_t revelouEm = 0;
    bool soNumeros = false;
    void (*formatar)(const char* in, char* out) = nullptr;  // ex.: "18122026" -> "18/12/2026"
    int y = 69;
    // Sem rótulo e com x fixo (xFixo >= 0): a caixa fica onde a tela mandar (ex.: a senha
    // do Wi-Fi, 117x16 em x 101). Senão, rótulo + caixa centralizados.
    int xFixo = -1;
    int largura = LARGURA, altura = ALTURA;
    texto::Fonte fonte = texto::Fonte::R14;
    uint16_t corTexto = 0x2104;  // #222222
    int larguraRotulo = 0;  // 0 = a do próprio rótulo (para alinhar duas linhas, usar a maior)
    int fx = 0;             // x do campo (calculado)
    bool ativo = true;
    bool cursor = true;
    bool tudo = false;      // Ctrl + A: o texto todo está selecionado
    uint32_t piscou = 0;
    // Fundo da tela atrás do rótulo e a cor do rótulo (o campo em si é sempre branco).
    Fundo fundo = Fundo::cor(0xFFFF);
    uint16_t corRotulo = 0x2104;

    void limpar();
};

void desenharCampo(Campo& c);      // rótulo + caixa + conteúdo
void desenharConteudo(Campo& c);   // só o que está dentro da caixa
// Vazia e sem digitar (ativo = false), a caixa mostra "Enter: digitar" (2026-12-23).
void desenharDica(const Campo& c);
void piscar(Campo& c);             // chamar a cada volta: cursor e o caractere revelado
// Digitação, Del e Ctrl + A, C, X, V, Z e Y; true se usou a tecla. De uma senha não se copia
// nem se recorta, e ela não entra no desfazer.
bool editar(Campo& c, const teclado::Evento& ev);

// Texto copiado (Ctrl + C), o mesmo em todo o sistema. Some ao sair da conta.
constexpr int COPIA_MAX = 164;
void copiar(const char* s);
const char* copiado();

// Desfazer e refazer (Ctrl + Z e Ctrl + Y) de quem está sendo editado agora: só há um por vez.
namespace historico {
void reiniciar(const void* dono);
// Antes de mudar o texto. Letras digitadas em seguida contam como uma mudança só.
void antes(const void* dono, const char* texto, bool digitando = false);
bool desfazer(const void* dono, char* texto, size_t tam);
bool refazer(const void* dono, char* texto, size_t tam);
}  // namespace historico

}  // namespace campo

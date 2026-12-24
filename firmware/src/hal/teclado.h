#pragma once
// Teclado do Aurium (CLAUDE.md, seção 5, "Teclado e navegação").
//
// Lê a matriz crua do Cardputer (posição de cada tecla) e transforma em eventos:
//   - Fn fixado: um toque no Fn trava, outro destrava. Fn segurado junto com outra tecla
//     também vale, sem mudar o estado fixado.
//   - Opt + tecla = atalho do sistema. Opt sozinho (soltar sem outra tecla) = ToqueOpt.
//   - Enter: solto antes de 0,6 s = Enter; segurado 0,6 s = MenuOpcoes ("botão direito").
//   - Caps Lock: Shift apertado com o Fn segurado (proposta; o documento não diz a tecla).
//   - Repetição: segurar uma tecla repete depois de 400 ms, a cada 80 ms (menos o Enter).

#include <stdint.h>

namespace teclado {

enum class Tecla : uint8_t {
    Nenhuma,
    Caractere,  // ver Evento::c
    Enter,
    Del,        // ← / Del (apagar / voltar)
    Tab,
    Espaco,
    Esc,        // tecla ` com o Fn
    Cima,       // Fn + ;
    Baixo,      // Fn + .
    Esquerda,   // Fn + ,
    Direita,    // Fn + /
};

enum class Tipo : uint8_t {
    Tecla,        // uma tecla normal (ou com Fn)
    Atalho,       // Opt + tecla (reservado ao sistema)
    ToqueOpt,     // Opt apertado e solto sozinho
    MenuOpcoes,   // Enter segurado ~0,6 s
};

struct Evento {
    Tipo tipo = Tipo::Tecla;
    Tecla tecla = Tecla::Nenhuma;
    char c2 = 0;         // o 2.º byte de uma letra com acento (UTF-8), só do teclado USB
    char c = 0;          // caractere já com Shift/Caps (para Tecla::Caractere e Atalho)
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
    bool fn = false;     // com o Fn (fixado ou segurado)
    bool repeticao = false;

    // A tecla esc/` vale como Esc nas telas de navegação mesmo sem o Fn.
    bool ehEsc() const { return tecla == Tecla::Esc || (tecla == Tecla::Caractere && c == '`'); }
};

void iniciar();

// Varre o teclado. Chamar a cada volta do loop (a cada ~10 ms).
void atualizar();

// Tira o próximo evento da fila. Devolve false se não houver.
bool proximo(Evento& ev);
// Teclado e mouse USB (core/receptor, ui/ponteiro): um evento pronto, com os modificadores que quem
// chama já preencheu. externa(): a tecla da posição está apertada lá, para quem usa apertada().
void injetar(const Evento& ev);
void externa(int x, int y, bool apertada);
void soltarExternas();
bool posicaoDe(char c, int& x, int& y);  // onde fica um caractere na matriz
void alternarCaps();
bool pendente();  // há um evento esperando? (não o tira)

// Todo evento passa antes pelo filtro (ui/navegar): os atalhos do sistema, a barra e o
// registro de uso. Passar = a tela recebe o evento; Engolir = a tela não vê; Parar = a tela
// não recebe mais nada nesta volta (ela vai sair); o evento já foi usado.
enum class Filtro : uint8_t { Passar, Engolir, Parar };
void definirFiltro(Filtro (*filtro)(Evento& ev), bool (*parado)());

// Uma caixa de texto está em foco: ; . , / são letras, não setas. Quem desenha o cursor
// chama marcarDigitacao() a cada volta; vale por pouco tempo, então ninguém precisa desligar.
void marcarDigitacao();
bool digitando();

// millis() da última vez em que alguma tecla foi apertada, segurada ou solta.
uint32_t ultimaAtividade();
// Conta como uso: a tela não apaga nem bloqueia (uma atualização em andamento).
void marcarAtividade();

// Descarta os eventos pendentes e ignora o teclado até todas as teclas serem soltas
// (usado ao acordar a tela: a tecla que acorda não faz mais nada).
void ignorarAteSoltar();

// Religa a leitura do teclado e solta tudo o que ficou preso: tecla, Fn, Aa e a fila.
void religar();

bool fnFixado();
bool capsLock();

// A tecla da coluna x (0 a 13), linha y (0 a 3) está apertada agora? Para quem precisa da
// tecla segurada (o mouse do Aurium Remote). Falso logo depois de acordar a tela.
bool apertada(int x, int y);

// O Alt está apertado agora? (troca rápida: Alt + Tab abre o app escolhido ao soltar o Alt)
bool altApertado();

// Teclas apertadas pelo PC (Aurium Remote, core/m5remote.cpp): entram na matriz como se fossem
// apertadas no aparelho, então o Fn fixado, o toque no Opt, o Enter segurado e a repetição
// funcionam iguais. x = coluna (0 a 13), y = linha (0 a 3). Uma tecla apertada e solta
// antes de uma varredura ainda é vista uma vez.
void remota(int x, int y, bool apertada);
void soltarRemotas();
// Aperta e solta uma combinação pelo nome (teste, shell da serial): "opt+v", "fn+;", "enter".
bool simular(const char* combinacao);  // o PC desconectou: solta tudo

// Nome curto do evento, para o log da serial.
const char* nomeTecla(Tecla t);

}  // namespace teclado

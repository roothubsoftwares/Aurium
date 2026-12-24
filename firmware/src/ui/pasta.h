#pragma once
// A janela padrão do sistema (CLAUDE.md, seção 5, "Visual novo"; 2026-12-22), a "pasta": a
// barra com Minimizar e Fechar, o caminho, os botões (blocos ou lista, busca e ⋮), os itens em
// blocos ou em lista, o nome do item em foco no rodapé e a barra de rolagem.
//
// Quem usa só diz quantos itens há e como se chama e se desenha cada um: o layout, as setas, a
// rolagem e o tamanho do texto da conta são daqui. Os apps em Lua usam a mesma janela por
// ui.pasta (app/lua_app.cpp, docs/api-apps.md).
//
//     pasta::Janela j;
//     j.n = 12;
//     j.nome = [](int i) { return nomes[i]; };
//     j.icone = [](int, int lado) { return pasta::icone(pasta::Icone::Texto, lado); };
//     barra::definirJanela(true, true);
//     pasta::desenhar(j, "/int/Notas");
//     ... a cada tecla: switch (pasta::tecla(j, t)) { case pasta::Acao::Abrir: ... }

#include <functional>
#include <stdint.h>
#include "../hal/teclado.h"

namespace pasta {

enum class Zona : uint8_t { Itens, Modo, Buscar, Mais, Minimizar, Fechar };

struct Janela {
    int n = 0;            // quantos itens
    int foco = 0;
    int topo = 0;         // o primeiro item na tela
    bool lista = false;   // uma linha por item; senão, blocos de 7 por linha
    Zona zona = Zona::Itens;
    // Os botões do cabeçalho.
    bool botaoModo = true, botaoBuscar = true, botaoMais = true;
    bool livre = false;       // sem itens: quem usa desenha o conteúdo (conteudoY até fim)
    bool marcando = false;    // mostra a caixinha de cada item
    int fim = 135;            // a janela acaba antes desta linha
    const char* vazio = "";   // o que mostrar sem nenhum item
    std::function<const char*(int i)> nome;
    // O ícone (icone_alfa.h), com até 'lado' px (20 em blocos, 16 em lista). nullptr: desenharIcone.
    std::function<const uint8_t*(int i, int lado)> icone;
    std::function<void(int i, int x, int y, int lado)> desenharIcone;
    std::function<bool(int i)> marcado;
    // Um dado curto do item (nullptr = nenhum): à direita na lista; depois do nome no rodapé dos blocos.
    std::function<const char*(int i)> nota;
};

// O que a tecla pediu. Nada: a janela não usou a tecla; Usou: já fez e já redesenhou.
enum class Acao : uint8_t {
    Nada, Usou,
    Abrir,               // Enter no item em foco
    Entrar, Subir,       // → e ← na lista (em blocos elas andam)
    Voltar,              // Esc ou Del nos itens
    Modo,                // trocou entre blocos e lista (já trocou: guardar a escolha)
    Buscar, Menu,        // os botões
    Minimizar, Fechar    // da barra
};
Acao tecla(Janela& j, teclado::Tecla t);

void desenhar(Janela& j, const char* titulo);  // tudo, com a barra
void titulo(const Janela& j, const char* s);   // só o caminho (ou um recado no lugar dele)
void itens(Janela& j);                         // só os itens, o rodapé e a rolagem
void item(const Janela& j, int i);             // um item (mudou o ícone ou a marca)
void marcar(const Janela& j, bool ativo);      // a seta ou o contorno do que está em foco

void ajustar(Janela& j);    // depois de mudar n, foco ou topo por fora
int visiveis(const Janela& j);
int larguraTitulo(const Janela& j);

// A área livre abaixo do cabeçalho, para quem desenha o próprio conteúdo.
int conteudoY(const Janela& j);

// Os ícones do sistema para itens, com 20 ou 16 px.
enum class Icone : uint8_t { Pasta, PastaVazia, Arquivo, Texto, Disco };
const uint8_t* icone(Icone i, int lado);

}  // namespace pasta

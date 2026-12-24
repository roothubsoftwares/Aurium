#include "cores.h"
#include "pasta.h"

#include <Arduino.h>
#include "../hal/hal.h"
#include "../recursos/gerado/recursos.h"
#include "barra.h"
#include "estilo.h"
#include "icone_alfa.h"
#include "janela.h"
#include "ponteiro.h"
#include "seletor.h"
#include "texto.h"

namespace pasta {

namespace {

using janela::corFundo;
using janela::corLinha;
using janela::corTexto;
using teclado::Tecla;
using texto::Alinha;

constexpr int COLUNAS = 7, COL_CX0 = 22, COL_PASSO = 31;  // blocos
constexpr int LISTA_CX = 22, LISTA_TEXTO = 36, CAIXA_X = 216;

// Tudo sai da altura da linha de informação (B): o texto define o layout.
struct Geo {
    int A, B, H, F;     // barra; linha de texto; linha embaixo do cabeçalho; linha do rodapé
    int passo, linhas;  // lista: altura e quantidade de linhas
    int y0;             // centro da primeira linha da lista
};
Geo geo(const Janela& j) {
    Geo g;
    g.A = barra::altura();
    g.B = estilo::altInfo();
    g.H = g.A + g.B;
    g.F = j.fim - g.B - 3;
    g.passo = g.B + 5;
    g.linhas = (j.fim - g.H - 1) / g.passo;
    g.y0 = g.H + 1 + (j.fim - 1 - g.H - g.linhas * g.passo) / 2 + g.passo / 2;
    return g;
}

int colunas(const Janela& j) { return j.lista ? 1 : COLUNAS; }

// O centro do ícone do item na tela.
void centro(const Janela& j, const Geo& g, int i, int& cx, int& cy) {
    const int k = i - j.topo;
    if (j.lista) {
        cx = LISTA_CX;
        cy = g.y0 + k * g.passo;
    } else {
        cx = COL_CX0 + k % COLUNAS * COL_PASSO;
        cy = g.H + 1 + (g.F - g.H) / 6 + (g.F - g.H) * (k / COLUNAS) / 3;
    }
}

// Os botões, da direita para a esquerda, sem buracos. -1 = não tem.
struct Botoes { int modo = -1, buscar = -1, mais = -1, inicio = 238; };
Botoes botoes(const Janela& j) {
    Botoes b;
    if (j.botaoMais) { b.mais = b.inicio - 13; b.inicio = b.mais - 1; }
    if (j.botaoBuscar) { b.buscar = b.inicio - 13; b.inicio = b.buscar - 1; }
    if (j.botaoModo) { b.modo = b.inicio - 15; b.inicio = b.modo - 1; }
    return b;
}

void desenharBotoes(const Janela& j) {
    const Geo g = geo(j);
    const Botoes b = botoes(j);
    const int meio = g.A + g.B / 2;
    hal::tela().fillRect(b.inicio, g.A, 240 - b.inicio, g.B, corFundo());
    // O ícone é o do modo para onde o botão vai.
    if (b.modo >= 0) icone_alfa::mascara(j.lista ? pt_blocos : pt_lista, 15, 15, b.modo, meio - 7, corTexto(), corFundo());
    if (b.buscar >= 0) icone_alfa::mascara(pt_buscar, 13, 13, b.buscar, meio - 6, corTexto(), corFundo());
    if (b.mais >= 0) icone_alfa::mascara(pt_mais, 13, 13, b.mais, meio - 6, corTexto(), corFundo());
    for (const int x : {b.modo, b.buscar, b.mais}) if (x >= 0) alvo::porTab(x - 1, g.A, x == b.modo ? 17 : 15, g.B);
}

void rodape(const Janela& j) {
    if (j.lista) return;
    const Geo g = geo(j);
    char s[80] = "";
    if (j.n && j.nome) {
        const char* nota = j.nota ? j.nota(j.foco) : nullptr;
        char t[128];
        snprintf(t, sizeof(t), nota ? "%s · %s" : "%s", j.nome(j.foco), nota);
        janela::cortar(estilo::info(), t, s, sizeof(s), 232);
    }
    texto::faixa(Fundo::cor(corFundo()), estilo::info(), s, 0, g.F + 2, 240, g.B, corTexto(), Alinha::Centro);
}

void rolagem(const Janela& j) {
    const Geo g = geo(j);
    const int y = g.H + 4, h = (j.lista ? j.fim - 4 : g.F - 4) - y, vis = visiveis(j);
    if (j.n <= vis || h < 8) return;
    auto& t = hal::tela();
    t.fillRect(233, y, 3, h, corFundo());
    t.fillRoundRect(233, y, 3, h, 1, cor::tema(janela::escuro()).trilho);
    const int linhas = (j.n + colunas(j) - 1) / colunas(j), naTela = vis / colunas(j), topo = j.topo / colunas(j);
    int alca = h * naTela / linhas;
    if (alca < 6) alca = 6;
    t.fillRoundRect(233, y + (h - alca) * topo / (linhas - naTela), 3, alca, 1, corTexto());
}

// O que uma tecla mudou: apaga o foco antigo e desenha o novo, sem redesenhar o resto.
void redesenhar(Janela& j, const Janela& antes) {
    if (j.topo != antes.topo) {
        if (antes.zona != Zona::Itens) marcar(antes, false);
        itens(j);
        marcar(j, true);
        return;
    }
    marcar(antes, false);
    if (j.foco != antes.foco) rodape(j);
    marcar(j, true);
}

Zona primeiroBotao(const Janela& j) {
    return j.botaoModo ? Zona::Modo : j.botaoBuscar ? Zona::Buscar : j.botaoMais ? Zona::Mais : Zona::Minimizar;
}
bool temZona(const Janela& j, Zona z) {
    switch (z) {
        case Zona::Itens: return j.n > 0;
        case Zona::Modo: return j.botaoModo;
        case Zona::Buscar: return j.botaoBuscar;
        case Zona::Mais: return j.botaoMais;
        default: return true;
    }
}

}  // namespace

int visiveis(const Janela& j) { return j.lista ? geo(j).linhas : COLUNAS * 3; }
int larguraTitulo(const Janela& j) { return botoes(j).inicio - 9; }
int conteudoY(const Janela& j) { return geo(j).H + 1; }

const uint8_t* icone(Icone i, int lado) {
    static const uint8_t* const G[] = {pt_pasta_20, pt_vazia_20, pt_arquivo_20, pt_texto_20, pt_disco_20};
    static const uint8_t* const P[] = {pt_pasta_16, pt_vazia_16, pt_arquivo_16, pt_texto_16, pt_disco_16};
    return (lado >= 20 ? G : P)[(int)i];
}

void ajustar(Janela& j) {
    if (j.foco >= j.n) j.foco = j.n - 1;
    if (j.foco < 0) j.foco = 0;
    const int c = colunas(j), vis = visiveis(j);
    j.topo -= j.topo % c;
    if (j.foco < j.topo) j.topo = j.foco - j.foco % c;
    if (j.foco >= j.topo + vis) j.topo = j.foco - j.foco % c - vis + c;
    // Sem linhas vazias embaixo enquanto houver itens em cima.
    const int maximo = (j.n + c - 1) / c * c - vis;
    if (j.topo > maximo) j.topo = maximo;
    if (j.topo < 0) j.topo = 0;
}

void titulo(const Janela& j, const char* s) {
    const Geo g = geo(j);
    const int w = larguraTitulo(j);
    char b[200];
    janela::cortar(estilo::info(), s, b, sizeof(b), w);
    texto::faixa(Fundo::cor(corFundo()), estilo::info(), b, 4, g.A, w, g.B, corTexto());
    hal::tela().drawFastHLine(0, g.H, 240, corLinha());
    if (s[0] == '/') alvo::tecla(0, g.A, w, g.B, Tecla::Esc);  // clicar no caminho volta uma pasta
}

void item(const Janela& j, int i) {
    if (i < j.topo || i >= j.topo + visiveis(j) || i >= j.n) return;
    const Geo g = geo(j);
    auto& t = hal::tela();
    const uint16_t fundo = corFundo();
    const Fundo f = Fundo::cor(fundo);
    const int lado = j.lista ? 16 : 20;
    int cx, cy;
    centro(j, g, i, cx, cy);
    if (j.lista) t.fillRect(cx - 8, cy - g.passo / 2 + 1, 232 - cx + 8, g.passo - 2, fundo);
    else t.fillRect(cx - 12, cy - 12, 26, 24, fundo);
    if (const uint8_t* d = j.icone ? j.icone(i, lado) : nullptr)
        icone_alfa::desenhar(d, cx - icone_alfa::largura(d) / 2, cy - icone_alfa::altura(d) / 2, f);
    else if (j.desenharIcone) j.desenharIcone(i, cx - lado / 2, cy - lado / 2, lado);
    if (j.lista) {
        char s[80];
        int fim = (j.marcando ? CAIXA_X : 230) - 4;
        if (const char* nota = j.nota ? j.nota(i) : nullptr)
            fim = texto::desenhar(f, estilo::leitura(), nota, fim, cy - g.B / 2, janela::corValor(), Alinha::Direita).x - 6;
        janela::cortar(estilo::leitura(), j.nome ? j.nome(i) : "", s, sizeof(s), fim - LISTA_TEXTO);
        texto::desenhar(f, estilo::leitura(), s, LISTA_TEXTO, cy - g.B / 2, corTexto());
    }
    if (j.lista) alvo::item(0, cy - g.passo / 2 + 1, 232, g.passo - 2, cx, cy);
    else alvo::item(cx - 17, cy - 13, 31, 27, cx, cy);
    if (!j.marcando) return;
    // A caixinha: à direita na lista, no canto do ícone nos blocos.
    const int x = j.lista ? CAIXA_X : cx + 3, y = j.lista ? cy - 5 : cy + 1;
    if (j.marcado && j.marcado(i)) {
        const uint16_t c = estilo::claro(seletor::cor()) ? 0x3186 : 0xFFFF;
        t.fillRoundRect(x, y, 11, 11, 2, seletor::cor());
        for (int k = 0; k < 2; k++) {
            t.drawLine(x + 2, y + 5 + k, x + 4, y + 7 + k, c);
            t.drawLine(x + 4, y + 7 + k, x + 8, y + 3 + k, c);
        }
    } else {
        t.fillRoundRect(x, y, 11, 11, 2, fundo);
        t.drawRoundRect(x, y, 11, 11, 2, corLinha());
    }
}

void itens(Janela& j) {
    const Geo g = geo(j);
    auto& t = hal::tela();
    t.fillRect(0, g.H + 1, 240, j.fim - g.H - 1, corFundo());
    if (j.livre) return;
    if (!j.lista) t.drawFastHLine(0, g.F, 240, corLinha());
    if (!j.n) {
        const int baixo = j.lista ? j.fim : g.F;
        texto::desenhar(Fundo::cor(corFundo()), estilo::leitura(), j.vazio, 120, (g.H + baixo - g.B) / 2, janela::corValor(),
                        Alinha::Centro);
        return;
    }
    const int fim = min(j.n, j.topo + visiveis(j));
    for (int i = j.topo; i < fim; i++) item(j, i);
    rolagem(j);
    rodape(j);
    // Com uma fileira só de blocos, ↑ e ↓ não teriam para onde ir: a rodinha anda para os lados.
    if (!j.lista && j.n <= colunas(j)) alvo::rodaDeLado(238, g.H + 4);
}

void marcar(const Janela& j, bool ativo) {
    const Geo g = geo(j);
    const Botoes b = botoes(j);
    auto contorno = [&](int x, int w) {
        hal::tela().drawRoundRect(x - 1, g.A, w + 2, g.B, 2, ativo ? estilo::destaque() : corFundo());
        if (ativo) alvo::foco(x + w / 2, g.A + g.B / 2, true);
    };
    switch (j.zona) {
        case Zona::Itens: {
            if (!j.n) break;
            int cx, cy;
            centro(j, g, j.foco, cx, cy);
            seletor::desenharEm((j.lista ? 6 : cx - 17) + seletor::RECUO, cy, ativo, corFundo());
            break;
        }
        case Zona::Modo: contorno(b.modo, 15); break;
        case Zona::Buscar: contorno(b.buscar, 13); break;
        case Zona::Mais: contorno(b.mais, 13); break;
        default: {
            barra::Foco f;
            if (ativo) f.item = j.zona == Zona::Minimizar ? barra::Item::Minimizar : barra::Item::Fechar;
            barra::definirFoco(f);
        }
    }
}

void desenhar(Janela& j, const char* s) {
    ajustar(j);
    barra::desenhar();
    const Geo g = geo(j);
    hal::tela().fillRect(0, g.A, 240, g.B, corFundo());
    titulo(j, s);
    desenharBotoes(j);
    itens(j);
    marcar(j, true);
}

Acao tecla(Janela& j, Tecla t) {
    const Janela antes = j;
    const bool voltar = t == Tecla::Esc || t == Tecla::Del;
    const int c = colunas(j);
    switch (t) {
        case Tecla::Cima: case Tecla::Baixo: case Tecla::Esquerda: case Tecla::Direita:
        case Tecla::Enter: case Tecla::Tab: case Tecla::Esc: case Tecla::Del: break;
        default: return Acao::Nada;
    }
    if (t == Tecla::Tab) {
        int z = (int)j.zona;
        do { z = (z + 1) % 6; } while (!temZona(j, (Zona)z));
        j.zona = (Zona)z;
    } else if (j.zona == Zona::Itens) {
        if (t == Tecla::Enter) return j.n ? Acao::Abrir : Acao::Usou;
        if (voltar) return Acao::Voltar;
        if (j.lista && t == Tecla::Direita) return j.n ? Acao::Entrar : Acao::Usou;
        if (j.lista && t == Tecla::Esquerda) return Acao::Subir;
        if (t == Tecla::Cima) {
            if (j.foco >= c && j.n) j.foco -= c;
            else j.zona = primeiroBotao(j);
        } else if (t == Tecla::Baixo) {
            if (j.foco + c < j.n) j.foco += c;
            else if (j.n && j.foco / c < (j.n - 1) / c) j.foco = j.n - 1;
        } else if (t == Tecla::Esquerda) {
            if (j.foco > 0) j.foco--;
        } else if (j.foco + 1 < j.n) {
            j.foco++;
        }
        ajustar(j);
    } else if (j.zona == Zona::Minimizar || j.zona == Zona::Fechar) {
        if (t == Tecla::Enter) return j.zona == Zona::Fechar ? Acao::Fechar : Acao::Minimizar;
        if (t == Tecla::Esquerda) j.zona = Zona::Minimizar;
        else if (t == Tecla::Direita) j.zona = Zona::Fechar;
        else if (t == Tecla::Baixo || voltar) {
            const Zona p = primeiroBotao(j);
            j.zona = p == Zona::Minimizar ? Zona::Itens : j.zona == Zona::Fechar && j.botaoMais ? Zona::Mais : p;
        }
    } else {
        if (t == Tecla::Enter) {
            if (j.zona == Zona::Buscar) return Acao::Buscar;
            if (j.zona == Zona::Mais) return Acao::Menu;
            j.lista = !j.lista;
            ajustar(j);
            desenharBotoes(j);
            itens(j);
            marcar(j, true);
            return Acao::Modo;
        }
        if (t == Tecla::Cima) j.zona = j.zona == Zona::Mais ? Zona::Fechar : Zona::Minimizar;
        else if (t == Tecla::Baixo || voltar) j.zona = Zona::Itens;
        else {
            const int d = t == Tecla::Direita ? 1 : -1;
            for (int z = (int)j.zona + d; z >= (int)Zona::Modo && z <= (int)Zona::Mais; z += d)
                if (temZona(j, (Zona)z)) { j.zona = (Zona)z; break; }
        }
    }
    if (j.zona != antes.zona || j.foco != antes.foco || j.topo != antes.topo) redesenhar(j, antes);
    return Acao::Usou;
}

}  // namespace pasta

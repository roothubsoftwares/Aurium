#include "tela_area.h"

#include <Arduino.h>
#include "../core/apps.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../app/lua_app.h"
#include "app_configuracoes.h"
#include "barra.h"
#include "cores.h"
#include "fundo.h"
#include "icone.h"
#include "popup.h"
#include "tela_energia.h"
#include "tela_tarefas.h"
#include "ajuda.h"
#include "texto.h"

namespace tela_area {

namespace {

using teclado::Tecla;
using teclado::Tipo;
using texto::Alinha;
using texto::Fonte;

// Borda de seleção fina (9.7): escura no tema claro.
constexpr uint16_t COR_FOCO = 0x3186;  // #333333

// --- Carrossel ---------------------------------------------------------------------------
struct Posicao { int x, y, tam; };
constexpr Posicao ESQ = {23, 47, 42}, MEIO = {94, 42, 52}, DIR = {175, 47, 42};
constexpr int NOME_CARROSSEL_Y = 100;

// --- Grade de todos os apps --------------------------------------------------------------
constexpr int COLS = 3, LINHAS_VISIVEIS = 3, ICONE = 24;
constexpr int COL_X[COLS] = {48, 108, 168};
constexpr int LIN_Y[LINHAS_VISIVEIS] = {36, 65, 94};
constexpr int NOME_GRADE_Y = 121;
constexpr int ENERGIA = -1;  // foco no botão ⏻
constexpr int ENERGIA_X = 113, ENERGIA_Y = 18, ENERGIA_TAM = 14;

// --- Menu de energia ---------------------------------------------------------------------
// Proposta ajustada: o CLAUDE.md sugere topos em 30, 52, 74 e 96, mas a borda do primeiro
// item cruzaria o ⏻ (que vai até y = 31). Aqui: 36, 56, 76 e 96.
constexpr int MENU_Y[4] = {36, 56, 76, 96};
enum class Item { TrocarConta, Dormir, Desligar, Voltar };

enum class Modo { Carrossel, Grade, Energia };

struct Estado {
    int conta = 0;
    Fundo fundo;
    Modo modo = Modo::Carrossel;
    int sel = 0;          // app do meio do carrossel
    int foco = 0;         // app em foco na grade (ou ENERGIA)
    int topo = 0;         // primeira linha visível da grade
    texto::Caixa nome;    // nome mostrado (carrossel ou grade)
    Item itens[4];
    int nItens = 0;
    int focoMenu = 0;
    texto::Caixa cxItens[4];
};

int n() { return apps::quantidade(); }

void borda(int x, int y, int w, int h, bool ligada, const Fundo& f) {
    // 9.7: borda fina (1 px) ou grossa (2 px, para fora) com a acessibilidade.
    const int g = config::conta().bordaGrossa ? 2 : 1;
    x -= g - 1; y -= g - 1; w += 2 * (g - 1); h += 2 * (g - 1);
    if (ligada) {
        for (int i = 0; i < g; i++) hal::tela().drawRect(x + i, y + i, w - 2 * i, h - 2 * i, COR_FOCO);
    } else {
        // Apaga só a moldura, relendo o fundo.
        fundo::restaurar(f, x, y, w, g);
        fundo::restaurar(f, x, y + h - g, w, g);
        fundo::restaurar(f, x, y, g, h);
        fundo::restaurar(f, x + w - g, y, g, h);
    }
}

void apagarNome(Estado& e) {
    if (e.nome.w) fundo::restaurar(e.fundo, e.nome.x, e.nome.y, e.nome.w, e.nome.h);
    e.nome = {};
}

// ---------------------------------------------------------------------------------------
// Carrossel
// ---------------------------------------------------------------------------------------

void posicionar(const Estado& e, int& esq, int& dir) {
    const int total = n();
    esq = dir = -1;
    if (total >= 3) {
        esq = (e.sel - 1 + total) % total;
        dir = (e.sel + 1) % total;
    } else if (total == 2) {
        // Com 2 apps, o outro aparece só do lado em que está na lista.
        if (e.sel == 0) dir = 1;
        else esq = 0;
    }
}

void desenharSlot(const Estado& e, const Posicao& p, int app) {
    if (app >= 0) icone::desenhar(app, p.x, p.y, p.tam);
    else fundo::restaurar(e.fundo, p.x, p.y, p.tam, p.tam);
}

void desenharCarrossel(Estado& e) {
    if (n() == 0) return;
    int esq, dir;
    posicionar(e, esq, dir);
    desenharSlot(e, ESQ, esq);
    desenharSlot(e, MEIO, e.sel);
    desenharSlot(e, DIR, dir);
    e.nome = texto::trocar(e.fundo, e.nome, Fonte::R10, apps::nome(e.sel), 120, NOME_CARROSSEL_Y, cor::BRANCO,
                           Alinha::Centro);
}

// ---------------------------------------------------------------------------------------
// Grade
// ---------------------------------------------------------------------------------------

void desenharEnergiaIcone(const Estado& e) {
    // ⏻ em 14x14: anel de 2 px (dois círculos de 1 px), aberto em cima, com o traço no meio.
    auto& t = hal::tela();
    const int cx = ENERGIA_X + 7, cy = ENERGIA_Y + 7;
    t.drawCircle(cx, cy, 6, cor::BRANCO);
    t.drawCircle(cx, cy, 5, cor::BRANCO);
    fundo::restaurar(e.fundo, cx - 2, ENERGIA_Y, 5, 4);  // abertura em cima
    t.fillRect(cx - 1, ENERGIA_Y, 2, 7, cor::BRANCO);    // traço
}

void caixaFoco(const Estado& e, int foco, int& x, int& y, int& w, int& h) {
    if (foco == ENERGIA) {
        x = ENERGIA_X - 2; y = ENERGIA_Y - 2; w = h = ENERGIA_TAM + 4;
        return;
    }
    int linha = foco / COLS - e.topo, col = foco % COLS;
    x = COL_X[col] - 2; y = LIN_Y[linha] - 2; w = h = ICONE + 4;
}

void mostrarFoco(Estado& e, bool ligado) {
    int x, y, w, h;
    caixaFoco(e, e.foco, x, y, w, h);
    borda(x, y, w, h, ligado, e.fundo);
}

void desenharNomeGrade(Estado& e) {
    if (e.foco == ENERGIA) { apagarNome(e); return; }
    e.nome = texto::trocar(e.fundo, e.nome, Fonte::R10, apps::nome(e.foco), 120, NOME_GRADE_Y, cor::BRANCO,
                           Alinha::Centro);
}

void desenharGrade(Estado& e) {
    fundo::restaurar(e.fundo, 0, 15, 240, 120);  // tudo abaixo da barra
    e.nome = {};
    desenharEnergiaIcone(e);
    for (int l = 0; l < LINHAS_VISIVEIS; l++) {
        for (int c = 0; c < COLS; c++) {
            int app = (e.topo + l) * COLS + c;
            if (app < n()) icone::desenhar(app, COL_X[c], LIN_Y[l], ICONE);
        }
    }
    mostrarFoco(e, true);
    desenharNomeGrade(e);
}

void moverFoco(Estado& e, int novo) {
    if (novo == e.foco) return;
    int topoNovo = e.topo;
    if (novo != ENERGIA) {
        int linha = novo / COLS;
        if (linha < topoNovo) topoNovo = linha;
        if (linha >= topoNovo + LINHAS_VISIVEIS) topoNovo = linha - LINHAS_VISIVEIS + 1;
    }
    if (topoNovo != e.topo) {  // rolou: redesenha a grade
        e.topo = topoNovo;
        e.foco = novo;
        desenharGrade(e);
        return;
    }
    mostrarFoco(e, false);
    e.foco = novo;
    mostrarFoco(e, true);
    desenharNomeGrade(e);
}

void teclaGrade(Estado& e, Tecla t) {
    const int total = n();
    if (e.foco == ENERGIA) {
        if (t == Tecla::Baixo && total > 0) moverFoco(e, total > 1 ? 1 : 0);  // app do meio da 1ª linha
        return;
    }
    const int linha = e.foco / COLS, col = e.foco % COLS;
    switch (t) {
        case Tecla::Esquerda: if (col > 0) moverFoco(e, e.foco - 1); break;
        case Tecla::Direita: if (col < COLS - 1 && e.foco + 1 < total) moverFoco(e, e.foco + 1); break;
        case Tecla::Cima: moverFoco(e, linha == 0 ? ENERGIA : e.foco - COLS); break;
        case Tecla::Baixo: {
            int abaixo = e.foco + COLS;
            int ultimaLinha = (total - 1) / COLS;
            if (linha < ultimaLinha) moverFoco(e, abaixo < total ? abaixo : total - 1);
            break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------------------------------
// Menu de energia
// ---------------------------------------------------------------------------------------

const char* rotulo(Item i) {
    switch (i) {
        case Item::TrocarConta: return idioma::tr(idioma::T::TrocarConta);
        case Item::Dormir: return idioma::tr(idioma::T::Dormir);
        case Item::Desligar: return idioma::tr(idioma::T::Desligar);
        default: return idioma::tr(idioma::T::Voltar);
    }
}

void focoMenu(Estado& e, bool ligado) {
    const auto& c = e.cxItens[e.focoMenu];
    borda(c.x - 4, c.y - 2, c.w + 8, c.h + 3, ligado, e.fundo);
}

void desenharMenu(Estado& e) {
    fundo::restaurar(e.fundo, 0, 15, 240, 120);
    e.nome = {};
    e.nItens = 0;
    if (contas::quantidade() > 1) e.itens[e.nItens++] = Item::TrocarConta;  // some com 1 conta
    e.itens[e.nItens++] = Item::Dormir;
    e.itens[e.nItens++] = Item::Desligar;
    e.itens[e.nItens++] = Item::Voltar;
    for (int i = 0; i < e.nItens; i++)
        e.cxItens[i] = texto::desenhar(e.fundo, Fonte::R14, rotulo(e.itens[i]), 120, MENU_Y[i], cor::BRANCO,
                                       Alinha::Centro);
    desenharEnergiaIcone(e);  // o ⏻ continua no alto
    e.focoMenu = 0;
    focoMenu(e, true);
}

// ---------------------------------------------------------------------------------------

void desenharTudo(Estado& e) {
    fundo::desenhar(e.fundo);
    barra::desenhar();
    e.nome = {};
    switch (e.modo) {
        case Modo::Carrossel: desenharCarrossel(e); break;
        case Modo::Grade: desenharGrade(e); break;
        case Modo::Energia: desenharMenu(e); break;
    }
}

void irPara(Estado& e, Modo m) {
    e.modo = m;
    if (m == Modo::Carrossel) {
        fundo::restaurar(e.fundo, 0, 15, 240, 120);
        e.nome = {};
        desenharCarrossel(e);
    } else if (m == Modo::Grade) {
        desenharGrade(e);
    } else {
        desenharMenu(e);
    }
}

bool g_bloquear = false;  // as Configurações pediram para bloquear (Opt + L ou tempo sem uso)

void abrirConfiguracoes(Estado& e) {
    g_bloquear = configuracoes::executar(e.conta) == configuracoes::Saida::Bloquear;
    apps::recarregar();  // o modo desenvolvedor pode ter mudado
    if (e.sel >= apps::quantidade()) e.sel = 0;
    if (e.foco >= apps::quantidade()) e.foco = 0;
    // O fundo, o tema, a borda e o idioma podem ter mudado.
    e.fundo = fundo::dePreferencia(config::conta().fundoArea, fundo::areaDeTrabalhoPadrao());
    for (int i = 0; i < apps::quantidade(); i++)
        if (!strcmp(apps::app(i).id, "configuracoes") && e.modo == Modo::Carrossel) e.sel = i;
    if (!g_bloquear) desenharTudo(e);
}

// Roda um app em Lua e segue as trocas que ele pedir: Opt + Espaço (Visão de tarefas) e
// Alt + Tab (troca rápida) suspendem o app e podem abrir outro. Volta para a área de
// trabalho quando o app fecha ou é suspenso com Opt + H.
void rodarLua(Estado& e, const char* primeiro) {
    char atual[24];
    strlcpy(atual, primeiro, sizeof(atual));
    for (;;) {
        const lua_app::Saida s = lua_app::executar(atual, e.conta);
        if (s == lua_app::Saida::Bloquear) { g_bloquear = true; return; }
        if (s != lua_app::Saida::Tarefas && s != lua_app::Saida::TrocaRapida) break;
        char escolhido[24] = "";
        const auto a = tela_tarefas::executar(e.conta, s == lua_app::Saida::TrocaRapida, true, escolhido,
                                              sizeof(escolhido));
        if (a == tela_tarefas::Acao::Bloquear) { g_bloquear = true; return; }
        if (a == tela_tarefas::Acao::AreaDeTrabalho) break;
        if (a == tela_tarefas::Acao::Abrir) { strlcpy(atual, escolhido, sizeof(atual)); continue; }
        // Voltar: de volta ao app de origem, se ele não foi fechado na Visão de tarefas.
        if (!lua_app::suspenso(atual, e.conta)) break;
    }
    desenharTudo(e);
}

// Visão de tarefas ou troca rápida chamada da própria área de trabalho.
void abrirTarefas(Estado& e, bool rapida) {
    char escolhido[24] = "";
    const auto a = tela_tarefas::executar(e.conta, rapida, false, escolhido, sizeof(escolhido));
    if (a == tela_tarefas::Acao::Bloquear) { g_bloquear = true; return; }
    if (a == tela_tarefas::Acao::Abrir) { rodarLua(e, escolhido); return; }
    if (a == tela_tarefas::Acao::AreaDeTrabalho && e.modo != Modo::Carrossel) e.modo = Modo::Carrossel;
    desenharTudo(e);
}

void abrirApp(Estado& e, int app) {
    Serial.printf("[area] abrir %s\n", apps::app(app).id);
    if (!strcmp(apps::app(app).id, "configuracoes")) { abrirConfiguracoes(e); return; }
    if (apps::app(app).lua) {
        char id[24];
        strlcpy(id, apps::app(app).id, sizeof(id));
        rodarLua(e, id);
        return;
    }
    // PROVISÓRIO: os outros apps ainda não existem.
    popup::mostrar(popup::Categoria::Erro, apps::nome(app), idioma::tr(idioma::T::AppEmConstrucao));
    desenharTudo(e);
}

}  // namespace

Saida executar(int& conta) {
    Estado e;
    g_bloquear = false;
    apps::recarregar();
    e.conta = conta;
    e.fundo = fundo::dePreferencia(config::conta().fundoArea, fundo::areaDeTrabalhoPadrao());  // 9.3
    desenharTudo(e);

    for (;;) {
        sistema::tick();
        if (sistema::bloqueioPendente()) {
            Serial.println("[sistema] bloqueado (tela apagou)");
            return Saida::Bloquear;
        }
        barra::atualizar();

        conta = e.conta;
        if (g_bloquear) return Saida::Bloquear;
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            // Atalhos do sistema que já existem.
            // Opt + I na área de trabalho: ajuda do sistema, com a lista de atalhos.
            if (ev.tipo == Tipo::Atalho && ev.c == 'i') {
                teclado::Evento outro;
                const bool tem = ajuda::doSistema(&outro);
                desenharTudo(e);
                if (!tem) continue;
                ev = outro;
            }
            if (ev.tipo == Tipo::Atalho) {
                if (ev.c == 'l') {
                    Serial.println("[sistema] bloqueado (Opt + L)");
                    return Saida::Bloquear;
                }
                if (ev.c == 'h' && e.modo != Modo::Carrossel) irPara(e, Modo::Carrossel);
                if (ev.c == 's') abrirConfiguracoes(e);  // Opt + S
                if (ev.tecla == Tecla::Espaco) abrirTarefas(e, false);  // Opt + Espaço
                if (g_bloquear) { conta = e.conta; return Saida::Bloquear; }
                continue;
            }
            if (ev.tipo == Tipo::Tecla && ev.tecla == Tecla::Tab && ev.alt) {  // Alt + Tab
                abrirTarefas(e, true);
                if (g_bloquear) { conta = e.conta; return Saida::Bloquear; }
                continue;
            }
            if (ev.tipo == Tipo::MenuOpcoes) {
                Serial.println("[area] menu de opcoes do app: ainda nao existe");
                continue;
            }

            switch (e.modo) {
                case Modo::Carrossel:
                    // Na área de trabalho, o toque no Opt abre a lista de todos os apps.
                    if (ev.tipo == Tipo::ToqueOpt || ev.tecla == Tecla::Baixo) {
                        e.foco = e.sel;
                        e.topo = 0;
                        if (e.foco / COLS >= LINHAS_VISIVEIS) e.topo = e.foco / COLS - LINHAS_VISIVEIS + 1;
                        irPara(e, Modo::Grade);
                    } else if (n() > 1 && (ev.tecla == Tecla::Esquerda || ev.tecla == Tecla::Direita)) {
                        e.sel = (e.sel + (ev.tecla == Tecla::Direita ? 1 : n() - 1)) % n();
                        desenharCarrossel(e);
                    } else if (ev.tecla == Tecla::Enter && n() > 0) {
                        abrirApp(e, e.sel);
                    }
                    break;

                case Modo::Grade:
                    if (ev.tipo != Tipo::Tecla) break;
                    if (ev.ehEsc() || ev.tecla == Tecla::Del) {
                        if (e.foco != ENERGIA) e.sel = e.foco;
                        irPara(e, Modo::Carrossel);
                    } else if (ev.tecla == Tecla::Enter) {
                        if (e.foco == ENERGIA) irPara(e, Modo::Energia);
                        else abrirApp(e, e.foco);
                    } else {
                        teclaGrade(e, ev.tecla);
                    }
                    break;

                case Modo::Energia:
                    if (ev.tipo != Tipo::Tecla) break;
                    if (ev.ehEsc() || ev.tecla == Tecla::Del) {
                        irPara(e, Modo::Grade);
                    } else if (ev.tecla == Tecla::Cima && e.focoMenu > 0) {
                        focoMenu(e, false); e.focoMenu--; focoMenu(e, true);
                    } else if (ev.tecla == Tecla::Baixo && e.focoMenu < e.nItens - 1) {
                        focoMenu(e, false); e.focoMenu++; focoMenu(e, true);
                    } else if (ev.tecla == Tecla::Enter) {
                        // Sem apps abertos ainda: o aviso "Tudo o que estiver aberto será
                        // salvo" não aparece (seção 5: sem nada aberto, não aparece).
                        switch (e.itens[e.focoMenu]) {
                            case Item::TrocarConta: return Saida::TrocarConta;
                            case Item::Dormir: tela_energia::dormir();
                            case Item::Desligar: tela_energia::desligar();
                            case Item::Voltar: irPara(e, Modo::Grade); break;
                        }
                    }
                    break;
            }
        }
    }
}

}  // namespace tela_area

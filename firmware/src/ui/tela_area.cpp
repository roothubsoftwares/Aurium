#include "tela_area.h"
#include "aviso_bateria.h"

#include <Arduino.h>
#include "../core/apps.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../core/wifi.h"
#include "../recursos/gerado/recursos.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../app/lua_app.h"
#include "app_configuracoes.h"
#include "app_pastas.h"
#include "app_instalador.h"
#include "app_terminal.h"
#include "app_remote.h"
#include "barra.h"
#include "cores.h"
#include "fundo.h"
#include "icone.h"
#include "icone_alfa.h"
#include "icones_apps.h"
#include "seletor.h"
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

// --- Área de trabalho (2026-12-20) --------------------------------------------------------
// Três faixas: a barra (0 a 14), os ícones (15 a 114) e o nome do item em foco (115 a 134),
// com o gradiente escuro nas últimas 25 linhas (fundo.h). Grade de 4 colunas x 2 linhas
// (ícones de 36 px), preenchida de cima para baixo, coluna por coluna; o "+" é o nono
// ícone, fora da grade, embaixo à direita (protótipo de 2026-12-20).
constexpr int AREA_COLS = 4, AREA_LINHAS = 2, CASA_MAIS = AREA_COLS * AREA_LINHAS, AREA_CASAS = CASA_MAIS + 1;
constexpr int AREA_CX[AREA_COLS + 1] = {35, 84, 133, 182, 214};  // o último é o do "+"
constexpr int AREA_CY[AREA_LINHAS] = {45, 91};
constexpr int AREA_ICONE = 36;
constexpr int NOME_AREA_Y = 119;

// --- Grade de todos os apps --------------------------------------------------------------
constexpr int COLS = 3, LINHAS_VISIVEIS = 3, ICONE = 24;
constexpr int COL_X[COLS] = {48, 108, 168};
constexpr int LIN_Y[LINHAS_VISIVEIS] = {36, 65, 94};
constexpr int NOME_GRADE_Y = 119;
constexpr int ENERGIA = -1;  // foco no botão ⏻
constexpr int ENERGIA_X = 113, ENERGIA_Y = 18, ENERGIA_TAM = 14;

// --- Menu de energia ---------------------------------------------------------------------
// Proposta ajustada: o CLAUDE.md sugere topos em 30, 52, 74 e 96, mas a borda do primeiro
// item cruzaria o ⏻ (que vai até y = 31). Aqui: 36, 56, 76 e 96.
constexpr int MENU_Y[4] = {36, 56, 76, 96};
enum class Item { TrocarConta, Dormir, Desligar, Voltar };

enum class Modo { Area, Grade, Energia };

// Onde está o foco na área de trabalho: nos ícones ou num grupo da barra (Tab).
enum class Grupo { Icones, Launcher, Abertos, Status };

struct Estado {
    int conta = 0;
    Fundo fundo;
    Modo modo = Modo::Area;
    // Área de trabalho
    Grupo grupo = Grupo::Icones;
    int casa = 0;          // casa da grade em foco (0 a 8; a 8 é o "+")
    int casas[AREA_CASAS]; // app em cada casa (-1 = vazia; a CASA_MAIS é o "+")
    int idxAberto = 0, idxStatus = 0;
    bool selArea = false;  // o seletor da área está desenhado
    bool adicionar = false;  // a grade de todos os apps foi aberta pelo "+"
    // Grade de todos os apps (Launcher)
    int foco = 0;         // app em foco na grade (ou ENERGIA)
    int topo = 0;         // primeira linha visível da grade
    texto::Caixa nome;    // nome mostrado
    Item itens[4];
    int nItens = 0;
    int focoMenu = 0;
    texto::Caixa cxItens[4];
};

int n() { return apps::quantidade(); }

const char* L3(const char* pt, const char* en, const char* es) {
    const int i = idioma::indice();
    return i == 0 ? pt : i == 2 ? es : en;
}

// Setas sem o Fn (2026-12-19): na área de trabalho não há caixa de texto.
Tecla seta(const teclado::Evento& ev) {
    if (ev.tipo != Tipo::Tecla) return Tecla::Nenhuma;
    if (ev.tecla == Tecla::Caractere) {
        switch (ev.c) {
            case ';': case ':': return Tecla::Cima;
            case '.': case '>': return Tecla::Baixo;
            case ',': case '<': return Tecla::Esquerda;
            case '/': case '?': return Tecla::Direita;
        }
        return Tecla::Nenhuma;
    }
    return ev.tecla;
}
bool ehEsc(const teclado::Evento& ev) {
    return ev.ehEsc() || (ev.tipo == Tipo::Tecla && ev.tecla == Tecla::Caractere && ev.c == '`');
}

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
// Área de trabalho
// ---------------------------------------------------------------------------------------

void montarCasas(Estado& e) {
    for (int& c : e.casas) c = -1;
    const config::Conta& c = config::conta();
    int k = 0;
    for (int i = 0; i < c.nArea && k < CASA_MAIS; i++) {
        const int app = apps::procurar(c.area[i]);
        if (app >= 0) e.casas[k++] = app;
    }
    e.casas[CASA_MAIS] = -2;  // o "+"
    if (e.casas[e.casa] == -1) e.casa = 0;
    if (e.casas[e.casa] == -1) e.casa = CASA_MAIS;
}

bool ocupada(const Estado& e, int casa) { return e.casas[casa] != -1; }
int col(int casa) { return casa == CASA_MAIS ? AREA_COLS : casa / AREA_LINHAS; }
int lin(int casa) { return casa == CASA_MAIS ? AREA_LINHAS - 1 : casa % AREA_LINHAS; }

void desenharCasa(const Estado& e, int casa) {
    const int cx = AREA_CX[col(casa)], cy = AREA_CY[lin(casa)];
    if (casa == CASA_MAIS) {
        icone_alfa::desenhar(ic_mais_apps, cx - icone_alfa::largura(ic_mais_apps) / 2,
                             cy - icone_alfa::altura(ic_mais_apps) / 2, e.fundo);
        return;
    }
    const int app = e.casas[casa];
    if (app < 0) return;
    const uint8_t* d = icones_apps::grande(apps::app(app).id);
    if (d) icone_alfa::desenhar(d, cx - icone_alfa::largura(d) / 2, cy - icone_alfa::altura(d) / 2, e.fundo);
    else icone::desenhar(app, cx - 12, cy - 12, ICONE);  // provisório: sem ícone de img/Icon/
}

// O seletor padrão (seção 5) fica 4 px antes do ícone, centrado na altura dele.
int xIcone(int casa) {
    const int w = casa == CASA_MAIS ? icone_alfa::largura(ic_mais_apps) : AREA_ICONE;
    return AREA_CX[col(casa)] - w / 2;
}

void seletorArea(Estado& e, bool ligado) {
    const int x = xIcone(e.casa), cy = AREA_CY[lin(e.casa)];
    if (ligado) seletor::triangulo(x, cy);
    else fundo::restaurar(e.fundo, x - seletor::RECUO, cy - seletor::ALTURA / 2 - 1, seletor::LARGURA + 1,
                          seletor::ALTURA + 2);
    e.selArea = ligado;
}

const char* nomeStatus(barra::Item it) {
    switch (it) {
        case barra::Item::Notificacao: return L3("Notificações", "Notifications", "Notificaciones");
        case barra::Item::Atualizacao: return L3("Atualização do sistema", "System update", "Actualización del sistema");
        case barra::Item::Wifi: return "Wi-Fi";
        default: return "";
    }
}

int nStatus(barra::Item* it) { return barra::itensStatus(it, 3); }

// Nome do item em foco, na faixa de baixo.
void desenharNomeArea(Estado& e) {
    const char* t = "";
    char buf[48];
    switch (e.grupo) {
        case Grupo::Icones:
            if (e.casa == CASA_MAIS) t = L3("Adicionar app", "Add app", "Añadir app");
            else if (e.casas[e.casa] >= 0) t = apps::nome(e.casas[e.casa]);
            break;
        case Grupo::Launcher: t = L3("Lançador", "Launcher", "Lanzador"); break;
        case Grupo::Abertos: {
            const int app = apps::procurar(barra::aberto(e.idxAberto));
            t = app >= 0 ? apps::nome(app) : barra::aberto(e.idxAberto);
            break;
        }
        case Grupo::Status: {
            barra::Item it[3];
            const int k = nStatus(it);
            if (e.idxStatus < k) {
                t = nomeStatus(it[e.idxStatus]);
                if (it[e.idxStatus] == barra::Item::Wifi && wifi::conectadaEm()) {
                    snprintf(buf, sizeof(buf), "Wi-Fi: %s", wifi::conectadaEm());
                    t = buf;
                }
            }
            break;
        }
    }
    if (!*t) { apagarNome(e); return; }
    e.nome = texto::trocar(e.fundo, e.nome, Fonte::M12, t, 120, NOME_AREA_Y, cor::BRANCO, Alinha::Centro);
}

void focoBarra(const Estado& e) {
    barra::Foco f;
    switch (e.grupo) {
        case Grupo::Launcher: f.item = barra::Item::Launcher; break;
        case Grupo::Abertos: f.item = barra::Item::App; f.indice = e.idxAberto; break;
        case Grupo::Status: {
            barra::Item it[3];
            const int k = nStatus(it);
            if (e.idxStatus < k) f.item = it[e.idxStatus];
            break;
        }
        default: break;
    }
    barra::definirFoco(f);
}

void desenharArea(Estado& e) {
    montarCasas(e);
    fundo::restaurar(e.fundo, 0, 15, 240, 120);
    e.nome = {};
    e.selArea = false;
    for (int c = 0; c < AREA_CASAS; c++) desenharCasa(e, c);
    if (e.grupo == Grupo::Icones) seletorArea(e, true);
    focoBarra(e);
    desenharNomeArea(e);
}

// Próxima casa ocupada na direção (dc, dl): a mais perto, preferindo a mesma linha/coluna.
int vizinha(const Estado& e, int dc, int dl) {
    const int c0 = col(e.casa), l0 = lin(e.casa);
    int melhor = -1, custo = 1 << 30;
    for (int c = 0; c < AREA_CASAS; c++) {
        if (c == e.casa || !ocupada(e, c)) continue;
        const int dcol = col(c) - c0, dlin = lin(c) - l0;
        const int frente = dc ? dcol * dc : dlin * dl;
        const int lado = dc ? abs(dlin) : abs(dcol);
        if (frente <= 0) continue;
        const int k = frente * 4 + lado * 5;
        if (k < custo) { custo = k; melhor = c; }
    }
    return melhor;
}

void moverCasa(Estado& e, int nova) {
    if (nova < 0 || nova == e.casa) return;
    seletorArea(e, false);
    e.casa = nova;
    seletorArea(e, true);
    desenharNomeArea(e);
}

void irGrupo(Estado& e, Grupo g) {
    if (e.grupo == Grupo::Icones && g != Grupo::Icones) seletorArea(e, false);
    e.grupo = g;
    e.idxAberto = e.idxStatus = 0;
    if (g == Grupo::Icones) seletorArea(e, true);
    focoBarra(e);
    desenharNomeArea(e);
}

// Tab: ícones → Launcher → apps abertos → caixa de status → ícones (pula os grupos vazios).
void proximoGrupo(Estado& e) {
    barra::Item it[3];
    Grupo g = e.grupo;
    for (int i = 0; i < 4; i++) {
        g = g == Grupo::Icones ? Grupo::Launcher : g == Grupo::Launcher ? Grupo::Abertos
          : g == Grupo::Abertos ? Grupo::Status : Grupo::Icones;
        if (g == Grupo::Abertos && barra::quantidadeAbertos() == 0) continue;
        if (g == Grupo::Status && nStatus(it) == 0) continue;
        break;
    }
    irGrupo(e, g);
}

// ---------------------------------------------------------------------------------------
// Grade de todos os apps (Launcher)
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
    e.nome = texto::trocar(e.fundo, e.nome, Fonte::R12, apps::nome(e.foco), 120, NOME_GRADE_Y, cor::BRANCO,
                           Alinha::Centro);
}

void desenharGrade(Estado& e) {
    fundo::restaurar(e.fundo, 0, 15, 240, 120);  // tudo abaixo da barra
    e.selArea = false;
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
    e.selArea = false;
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
    if (e.modo != Modo::Area) barra::definirFoco({});
    fundo::desenhar(e.fundo);
    barra::desenhar();
    e.nome = {};
    switch (e.modo) {
        case Modo::Area: desenharArea(e); break;
        case Modo::Grade: desenharGrade(e); break;
        case Modo::Energia: desenharMenu(e); break;
    }
}

void irPara(Estado& e, Modo m) {
    e.modo = m;
    if (m != Modo::Area) barra::definirFoco({});
    if (m == Modo::Area) {
        e.adicionar = false;
        desenharArea(e);
    } else if (m == Modo::Grade) {
        desenharGrade(e);
    } else {
        desenharMenu(e);
    }
}

// Grade de todos os apps (Launcher). Pelo "+", o Enter põe o app na área de trabalho.
void abrirGrade(Estado& e, bool adicionar) {
    e.foco = 0;
    e.topo = 0;
    e.grupo = Grupo::Icones;
    irPara(e, Modo::Grade);
    e.adicionar = adicionar;
}

void adicionarNaArea(Estado& e, int app) {
    config::Conta& c = config::conta();
    const char* id = apps::app(app).id;
    for (int i = 0; i < c.nArea; i++)
        if (!strcmp(c.area[i], id)) { irPara(e, Modo::Area); return; }  // já está
    if (c.nArea >= config::Conta::MAX_AREA || c.nArea >= CASA_MAIS) {
        popup::mostrar(popup::Categoria::Erro, L3("Área de trabalho", "Desktop", "Escritorio"),
                       L3("Não cabe mais nenhum app.", "There is no room for another app.",
                          "No cabe ninguna app más."));
        e.modo = Modo::Area;
        desenharTudo(e);
        return;
    }
    strlcpy(c.area[c.nArea++], id, sizeof(c.area[0]));
    config::salvarConta();
    Serial.printf("[area] %s adicionado a area de trabalho\n", id);
    montarCasas(e);
    for (int k = 0; k < CASA_MAIS; k++)
        if (e.casas[k] == app) e.casa = k;
    irPara(e, Modo::Area);
}

bool g_bloquear = false;  // as Configurações pediram para bloquear (Opt + L ou tempo sem uso)

void abrirConfiguracoes(Estado& e, int direto = -1) {
    barra::definirFoco({});
    barra::definirAppNaTela("configuracoes");
    g_bloquear = configuracoes::executar(e.conta, direto) == configuracoes::Saida::Bloquear;
    barra::definirAppNaTela(nullptr);
    apps::recarregar();  // o modo desenvolvedor pode ter mudado
    if (e.foco >= apps::quantidade()) e.foco = 0;
    // O fundo, o tema, a borda e o idioma podem ter mudado.
    e.fundo = fundo::daConta(config::conta().fundoArea, false, config::idConta());
    e.fundo.gradiente = true;
    if (!g_bloquear) desenharTudo(e);
}

// Roda um app em Lua e segue as trocas que ele pedir: Opt + Espaço (Visão de tarefas) e
void abrirPastas(Estado& e, app_pastas::Inicio inicio);
void abrirTerminal(Estado& e);
void abrirInstalador(Estado& e);
void abrirRemote(Estado& e);
bool ehPastas(const char* id) { return !strcmp(id, "meu_m5") || !strcmp(id, "arquivos") || !strcmp(id, "lixeira"); }
app_pastas::Inicio inicioDe(const char* id) {
    if (!strcmp(id, "meu_m5")) return app_pastas::Inicio::MeuM5;
    if (!strcmp(id, "lixeira")) return app_pastas::Inicio::Lixeira;
    return app_pastas::Inicio::Documentos;
}

// Alt + Tab (troca rápida) suspendem o app e podem abrir outro. Volta para a área de
// trabalho quando o app fecha ou é suspenso com Opt + H.
void rodarLua(Estado& e, const char* primeiro) {
    char atual[24];
    strlcpy(atual, primeiro, sizeof(atual));
    barra::definirFoco({});
    for (;;) {
        barra::definirAppNaTela(atual);
        const lua_app::Saida s = lua_app::executar(atual, e.conta);
        barra::definirAppNaTela(nullptr);
        if (s == lua_app::Saida::Bloquear) { g_bloquear = true; return; }
        if (s != lua_app::Saida::Tarefas && s != lua_app::Saida::TrocaRapida) break;
        char escolhido[24] = "";
        const auto a = tela_tarefas::executar(e.conta, s == lua_app::Saida::TrocaRapida, true, escolhido,
                                              sizeof(escolhido));
        if (a == tela_tarefas::Acao::Bloquear) { g_bloquear = true; return; }
        if (a == tela_tarefas::Acao::AreaDeTrabalho) break;
        if (a == tela_tarefas::Acao::Abrir) {
            if (ehPastas(escolhido)) {
                abrirPastas(e, inicioDe(escolhido));
                return;
            }
            if (!strcmp(escolhido, "configuracoes")) { abrirConfiguracoes(e); return; }
            if (!strcmp(escolhido, "terminal")) { abrirTerminal(e); return; }
            if (!strcmp(escolhido, "instalador")) { abrirInstalador(e); return; }
            if (!strcmp(escolhido, "remote")) { abrirRemote(e); return; }
            strlcpy(atual, escolhido, sizeof(atual));
            continue;
        }
        // Voltar: de volta ao app de origem, se ele não foi fechado na Visão de tarefas.
        if (!lua_app::suspenso(atual, e.conta)) break;
    }
    e.modo = Modo::Area;
    e.grupo = Grupo::Icones;
    desenharTudo(e);
}

// Visão de tarefas ou troca rápida chamada da própria área de trabalho.
void abrirTarefas(Estado& e, bool rapida) {
    barra::definirFoco({});
    char escolhido[24] = "";
    const auto a = tela_tarefas::executar(e.conta, rapida, false, escolhido, sizeof(escolhido));
    if (a == tela_tarefas::Acao::Bloquear) { g_bloquear = true; return; }
    if (a == tela_tarefas::Acao::Abrir) {
        if (ehPastas(escolhido))
            abrirPastas(e, inicioDe(escolhido));
        else if (!strcmp(escolhido, "configuracoes"))
            abrirConfiguracoes(e);
        else if (!strcmp(escolhido, "terminal"))
            abrirTerminal(e);
        else if (!strcmp(escolhido, "instalador"))
            abrirInstalador(e);
        else if (!strcmp(escolhido, "remote"))
            abrirRemote(e);
        else rodarLua(e, escolhido);
        return;
    }
    if (a == tela_tarefas::Acao::AreaDeTrabalho) e.modo = Modo::Area;
    desenharTudo(e);
}

// Terminal (2026-12-21): Minimizar guarda o diretório e o histórico (state.json).
void abrirTerminal(Estado& e) {
    barra::definirFoco({});
    barra::definirAppNaTela("terminal");
    g_bloquear = app_terminal::executar() == app_terminal::Saida::Bloquear;
    barra::definirAppNaTela(nullptr);
    if (!g_bloquear) desenharTudo(e);
}

// Aurium Remote: ele se minimiza sozinho quando um PC começa a acessar o aparelho.
void abrirRemote(Estado& e) {
    barra::definirFoco({});
    barra::definirAppNaTela("remote");
    // O Aurium Remote encerra a sessão antes de bloquear: o bloqueio dele é o de antes.
    sistema::pausarBloqueioNoLugar(true);
    g_bloquear = app_remote::executar() == app_remote::Saida::Bloquear;
    sistema::pausarBloqueioNoLugar(false);
    barra::definirAppNaTela(nullptr);
    if (!g_bloquear) desenharTudo(e);
}

// Meu M5 e Arquivos: a mesma janela de pastas. Minimizar guarda onde ela estava
// (state.json) e o app fica nos abertos; abrir de novo volta para lá.
void abrirPastas(Estado& e, app_pastas::Inicio inicio) {
    barra::definirFoco({});
    barra::definirAppNaTela(inicio == app_pastas::Inicio::MeuM5   ? "meu_m5"
                            : inicio == app_pastas::Inicio::Lixeira ? "lixeira"
                                                                    : "arquivos");
    g_bloquear = app_pastas::executar(inicio) == app_pastas::Saida::Bloquear;
    barra::definirAppNaTela(nullptr);
    if (!g_bloquear) desenharTudo(e);
}

void abrirInstalador(Estado& e) {
    barra::definirFoco({});
    barra::definirAppNaTela("instalador");
    g_bloquear = app_instalador::executar() == app_instalador::Saida::Bloquear;
    barra::definirAppNaTela(nullptr);
    if (!g_bloquear) desenharTudo(e);
}

void abrirApp(Estado& e, int app) {
    Serial.printf("[area] abrir %s\n", apps::app(app).id);
    if (!strcmp(apps::app(app).id, "configuracoes")) { abrirConfiguracoes(e); return; }
    if (!strcmp(apps::app(app).id, "remote")) { abrirRemote(e); return; }
    if (ehPastas(apps::app(app).id)) {
        abrirPastas(e, inicioDe(apps::app(app).id));
        return;
    }
    if (!strcmp(apps::app(app).id, "terminal")) { abrirTerminal(e); return; }
    if (!strcmp(apps::app(app).id, "instalador")) { abrirInstalador(e); return; }
    if (apps::app(app).lua) {
        char id[24];
        strlcpy(id, apps::app(app).id, sizeof(id));
        rodarLua(e, id);
        return;
    }
    // PROVISÓRIO: os outros apps ainda não existem.
    barra::definirFoco({});
    popup::mostrar(popup::Categoria::Erro, apps::nome(app), idioma::tr(idioma::T::AppEmConstrucao));
    desenharTudo(e);
}

// Enter no item da barra em foco.
// ---------------------------------------------------------------------------------------
// Menu do Launcher (protótipo de 2026-12-20): painel à esquerda (x 0 a 119, abaixo da
// barra), o resto da área escurecido 40%. Ícone de 12 px em x 14, texto em x 30, e o ⏻
// embaixo à direita do painel. O ⏻ troca o painel pelo de energia, no mesmo lugar.
// ---------------------------------------------------------------------------------------

enum class ItemLan { Apps, Notificacoes, Brilho, Volume, Wifi, Config, Energia };
constexpr int LAN_N = 6;
constexpr int LAN_VISIVEIS = 5;  // 5 por tela, rolando (o ▼ avisa que há mais embaixo)
constexpr int LAN_Y[LAN_VISIVEIS] = {22, 39, 56, 73, 89};
constexpr int LAN_SETA_X = 57, LAN_SETA_Y = 111;  // ▼ 6x5, centrado no painel
constexpr int LAN_ICONE_X = 14, LAN_TEXTO_X = 30, LAN_W = 120;
constexpr int LAN_ENERGIA_X = 104, LAN_ENERGIA_Y = 119;

void desenharItemLan(int i, int topo, bool foco, uint16_t fundo, uint16_t corTexto) {
    static const uint8_t* const ICONES[LAN_N] = {lan_apps, lan_notificacoes, lan_brilho, lan_volume, lan_wifi, lan_config};
    static const idioma::T TEXTOS[LAN_N] = {idioma::T::LanApps, idioma::T::LanNotificacoes, idioma::T::LanBrilho,
                                            idioma::T::LanVolume, idioma::T::LanWifiBt, idioma::T::LanConfiguracoes};
    auto& t = hal::tela();
    if (i == LAN_N) {  // o ⏻
        seletor::desenharEm(LAN_ENERGIA_X, LAN_ENERGIA_Y + 6, foco, fundo);
        icone_alfa::mascara(ic_energia, 12, 12, LAN_ENERGIA_X, LAN_ENERGIA_Y, corTexto, fundo);
        return;
    }
    if (i < topo || i >= topo + LAN_VISIVEIS) return;
    const int y = LAN_Y[i - topo];
    t.fillRect(LAN_ICONE_X - seletor::RECUO, y, LAN_W - LAN_ICONE_X + seletor::RECUO, 16, fundo);
    icone_alfa::mascara(ICONES[i], 12, 12, LAN_ICONE_X, y + 1, corTexto, fundo);
    texto::desenhar(Fundo::cor(fundo), foco ? Fonte::M12 : Fonte::R12, idioma::tr(TEXTOS[i]), LAN_TEXTO_X, y, corTexto);
    seletor::desenhar(LAN_ICONE_X, y, Fonte::R12, foco, fundo);
}

// Devolve o item escolhido, ou -1 se fechou (Esc, Del, ←).
int escolherLauncher(int& foco) {
    const bool escuro = config::conta().temaEscuro;
    const uint16_t fundo = escuro ? 0x3186 : cor::BRANCO, corTexto = escuro ? 0xE73C : 0x3186;
    int topo = foco >= LAN_VISIVEIS && foco < LAN_N ? foco - LAN_VISIVEIS + 1 : 0;
    auto desenharTudoLan = [&]() {
        auto& t = hal::tela();
        t.fillRect(0, 15, LAN_W, 120, fundo);
        for (int i = 0; i <= LAN_N; i++) desenharItemLan(i, topo, i == foco, fundo, corTexto);
        // ▼ com mais opções embaixo; no fim da lista, ▲ (há opções em cima).
        if (topo + LAN_VISIVEIS < LAN_N)
            t.fillTriangle(LAN_SETA_X, LAN_SETA_Y, LAN_SETA_X + 5, LAN_SETA_Y, LAN_SETA_X + 2, LAN_SETA_Y + 4, corTexto);
        else if (topo > 0)
            t.fillTriangle(LAN_SETA_X + 2, LAN_SETA_Y, LAN_SETA_X, LAN_SETA_Y + 4, LAN_SETA_X + 5, LAN_SETA_Y + 4, corTexto);
    };
    desenharTudoLan();
    for (;;) {
        sistema::tick();
        if (g_bloquear || sistema::bloqueioPendente()) return -1;
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != Tipo::Tecla) continue;
            const Tecla t = seta(ev);
            if (ehEsc(ev) || ev.tecla == Tecla::Del || t == Tecla::Esquerda) return -1;
            if (t == Tecla::Enter) return foco;
            int novo = foco;
            if (t == Tecla::Baixo || ev.tecla == Tecla::Tab) novo = (foco + 1) % (LAN_N + 1);
            else if (t == Tecla::Cima) novo = (foco + LAN_N) % (LAN_N + 1);
            else if (t == Tecla::Direita) novo = LAN_N;
            if (novo != foco) {
                const int topoAntes = topo;
                if (novo < LAN_N) {
                    if (novo < topo) topo = novo;
                    if (novo >= topo + LAN_VISIVEIS) topo = novo - LAN_VISIVEIS + 1;
                }
                if (topo != topoAntes) {
                    foco = novo;
                    desenharTudoLan();
                } else {
                    desenharItemLan(foco, topo, false, fundo, corTexto);
                    foco = novo;
                    desenharItemLan(foco, topo, true, fundo, corTexto);
                }
            }
        }
    }
}

// Corta o texto com "…" para caber em 'largura' (sem quebrar um caractere UTF-8).
void cortar(Fonte f, const char* txt, char* out, size_t tam, int largura) {
    strlcpy(out, txt, tam);
    if (texto::largura(f, out) <= largura) return;
    size_t n = strlen(out);
    while (n > 0) {
        do { n--; } while (n > 0 && ((uint8_t)out[n] & 0xC0) == 0x80);
        char tmp[64];
        snprintf(tmp, sizeof(tmp), "%.*s…", (int)n, out);
        if (texto::largura(f, tmp) <= largura || n == 0) { strlcpy(out, tmp, tam); return; }
    }
}

// "Apps" do menu do Launcher (protótipo de 2026-12-20): todos os apps em lista no mesmo
// painel, ícone de 20 px (x 16) e nome em Roboto 12 (x 46), 4 por tela, com o ▼.
// Devolve o app escolhido, ou -1 (Esc, Del, ←: volta ao menu).
int escolherApp() {
    const bool escuro = config::conta().temaEscuro;
    const uint16_t fundo = escuro ? 0x3186 : cor::BRANCO, corTexto = escuro ? 0xE73C : 0x3186;
    constexpr int VIS = 4, PASSO = 24, ICONE_Y0 = 20, TEXTO_Y0 = 22, ICONE_X = 17, TEXTO_X = 46;
    constexpr int SETA_X = 60, SETA_Y = 120;
    const int total = n();
    if (total == 0) return -1;
    int foco = 0, topo = 0;
    auto& t = hal::tela();
    auto linha = [&](int i, bool emFoco) {
        if (i < topo || i >= topo + VIS) return;
        const int k = i - topo;
        t.fillRect(0, ICONE_Y0 - 3 + k * PASSO, LAN_W, PASSO, fundo);
        const uint8_t* g = icones_apps::lista(apps::app(i).id);  // 20 px
        if (g) icone_alfa::desenhar(g, ICONE_X - 1, ICONE_Y0 - 1 + k * PASSO, Fundo::cor(fundo));
        else icone::desenhar(i, ICONE_X - 3, ICONE_Y0 - 3 + k * PASSO, 24);  // provisório
        char nome[40];
        cortar(emFoco ? Fonte::M12 : Fonte::R12, apps::nome(i), nome, sizeof(nome), LAN_W - TEXTO_X - 2);
        texto::desenhar(Fundo::cor(fundo), emFoco ? Fonte::M12 : Fonte::R12, nome, TEXTO_X, TEXTO_Y0 + k * PASSO, corTexto);
        seletor::desenharEm(ICONE_X - 3, ICONE_Y0 + k * PASSO + 9, emFoco, fundo);
    };
    auto tudo = [&]() {
        t.fillRect(0, 15, LAN_W, 120, fundo);
        for (int i = topo; i < topo + VIS && i < total; i++) linha(i, i == foco);
        if (topo + VIS < total) t.fillTriangle(SETA_X, SETA_Y, SETA_X + 5, SETA_Y, SETA_X + 2, SETA_Y + 4, corTexto);
        else if (topo > 0) t.fillTriangle(SETA_X + 2, SETA_Y, SETA_X, SETA_Y + 4, SETA_X + 5, SETA_Y + 4, corTexto);
    };
    tudo();
    for (;;) {
        sistema::tick();
        if (g_bloquear || sistema::bloqueioPendente()) return -1;
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != Tipo::Tecla) continue;
            const Tecla tc = seta(ev);
            if (ehEsc(ev) || ev.tecla == Tecla::Del || tc == Tecla::Esquerda) return -1;
            if (tc == Tecla::Enter) return foco;
            int novo = foco;
            if (tc == Tecla::Baixo || ev.tecla == Tecla::Tab) novo = (foco + 1) % total;
            else if (tc == Tecla::Cima) novo = (foco + total - 1) % total;
            if (novo == foco) continue;
            const int topoAntes = topo;
            if (novo < topo) topo = novo;
            if (novo >= topo + VIS) topo = novo - VIS + 1;
            if (topo != topoAntes) { foco = novo; tudo(); }
            else { linha(foco, false); foco = novo; linha(foco, true); }
        }
    }
}

void abrirMenuLauncher(Estado& e) {
    int foco = 0;
    tela_energia::escurecerArea(LAN_W, 15, 240 - LAN_W, 120);
    for (;;) {
        const int i = escolherLauncher(foco);
        if (i < 0) { desenharTudo(e); return; }
        switch ((ItemLan)i) {
            case ItemLan::Apps: {
                const int app = escolherApp();
                if (app >= 0) { abrirApp(e, app); return; }
                break;  // Esc: volta ao menu
            }
            case ItemLan::Notificacoes:
                popup::mostrar(popup::Categoria::Info, idioma::tr(idioma::T::LanNotificacoes), idioma::tr(idioma::T::EmBreve));
                desenharTudo(e);
                tela_energia::escurecerArea(LAN_W, 15, 240 - LAN_W, 120);
                break;
            case ItemLan::Brilho: abrirConfiguracoes(e, 8); return;  // Tela e bloqueio (o Brilho é a 1ª opção)
            case ItemLan::Volume: abrirConfiguracoes(e, 7); return;  // Som: a barra de volume
            case ItemLan::Wifi: abrirConfiguracoes(e, configuracoes::ITEM_WIFI); return;
            case ItemLan::Config: abrirConfiguracoes(e); return;
            case ItemLan::Energia: {
                const auto esc = tela_energia::menuEsquerda(config::conta().temaEscuro, true);
                if (esc == tela_energia::Escolha::Bloquear) { desenharTudo(e); sistema::pedirBloqueio(); return; }
                if (esc != tela_energia::Escolha::Nenhuma) {
                    tela_energia::executar(esc, config::idConta());  // só volta se cancelou o aviso
                    desenharTudo(e);
                    tela_energia::escurecerArea(LAN_W, 15, 240 - LAN_W, 120);
                }
                break;  // volta para o menu do Launcher
            }
        }
    }
}

void enterBarra(Estado& e) {
    if (e.grupo == Grupo::Launcher) { abrirMenuLauncher(e); return; }
    if (e.grupo == Grupo::Abertos) {
        const char* id = barra::aberto(e.idxAberto);
        if (!strcmp(id, "configuracoes")) { abrirConfiguracoes(e); return; }
        char copia[24];
        strlcpy(copia, id, sizeof(copia));
        if (ehPastas(copia))
            abrirPastas(e, inicioDe(copia));
        else if (!strcmp(copia, "terminal"))
            abrirTerminal(e);
        else if (!strcmp(copia, "remote"))
            abrirRemote(e);
        else if (!strcmp(copia, "instalador"))
            abrirInstalador(e);
        else if (copia[0]) rodarLua(e, copia);
        return;
    }
    barra::Item it[3];
    const int k = nStatus(it);
    if (e.idxStatus >= k) return;
    switch (it[e.idxStatus]) {
        case barra::Item::Notificacao:
            // PROVISÓRIO: a lista de notificações (Opt + N) ainda não existe; abrir marca
            // todas como lidas e a bolinha some.
            barra::definirNotificacao(false);
            Serial.println("[area] notificacoes lidas (a lista ainda nao existe)");
            e.idxStatus = 0;
            irGrupo(e, nStatus(it) ? Grupo::Status : Grupo::Icones);
            break;
        case barra::Item::Atualizacao: abrirConfiguracoes(e, configuracoes::ITEM_UPDATE); break;
        case barra::Item::Wifi: abrirConfiguracoes(e, configuracoes::ITEM_WIFI); break;
        default: break;
    }
}

void teclaArea(Estado& e, const teclado::Evento& ev) {
    const Tecla t = seta(ev);
    if (ev.tipo == Tipo::Tecla && ev.tecla == Tecla::Tab && !ev.alt) { proximoGrupo(e); return; }
    if (e.grupo == Grupo::Icones) {
        switch (t) {
            case Tecla::Cima: {
                // Na linha de cima não há para onde subir: ▲ vai para o Launcher da barra.
                const int v = vizinha(e, 0, -1);
                if (v < 0) irGrupo(e, Grupo::Launcher);
                else moverCasa(e, v);
                break;
            }
            case Tecla::Baixo: moverCasa(e, vizinha(e, 0, 1)); break;
            case Tecla::Esquerda: moverCasa(e, vizinha(e, -1, 0)); break;
            case Tecla::Direita: moverCasa(e, vizinha(e, 1, 0)); break;
            case Tecla::Enter:
                if (e.casa == CASA_MAIS) abrirGrade(e, true);
                else if (e.casas[e.casa] >= 0) abrirApp(e, e.casas[e.casa]);
                break;
            default: break;
        }
        return;
    }
    if (ehEsc(ev) || (ev.tipo == Tipo::Tecla && ev.tecla == Tecla::Del)) { irGrupo(e, Grupo::Icones); return; }
    if (t == Tecla::Enter) { enterBarra(e); return; }
    if (t == Tecla::Baixo) { irGrupo(e, Grupo::Icones); return; }
    if (t != Tecla::Esquerda && t != Tecla::Direita) return;
    // ◀ / ▶ andam pela barra inteira, como uma fila só (2026-12-20): Launcher → apps abertos
    // → caixa de status, passando de um grupo para o outro.
    const int d = t == Tecla::Direita ? 1 : -1;
    barra::Item it[3];
    const int nA = barra::quantidadeAbertos(), nS = nStatus(it);
    int pos = e.grupo == Grupo::Launcher ? 0 : e.grupo == Grupo::Abertos ? 1 + e.idxAberto : 1 + nA + e.idxStatus;
    const int novo = pos + d;
    if (novo < 0 || novo > nA + nS) return;
    Grupo g;
    if (novo == 0) g = Grupo::Launcher;
    else if (novo <= nA) g = Grupo::Abertos;
    else g = Grupo::Status;
    if (g != e.grupo) irGrupo(e, g);
    e.idxAberto = g == Grupo::Abertos ? novo - 1 : 0;
    e.idxStatus = g == Grupo::Status ? novo - 1 - nA : 0;
    focoBarra(e);
    desenharNomeArea(e);
}

}  // namespace

Saida executar(int& conta) {
    Estado e;
    g_bloquear = false;
    // Os avisos da bateria só aparecem com a conta aberta (não no login nem no setup).
    aviso_bateria::liberar(true);
    struct Fechar { ~Fechar() { aviso_bateria::liberar(false); } } fechar;
    apps::recarregar();
    e.conta = conta;
    e.fundo = fundo::daConta(config::conta().fundoArea, false, config::idConta());  // 9.3
    e.fundo.gradiente = true;
    e.casa = 0;
    desenharTudo(e);
    sistema::acenderSePendente();

    for (;;) {
        sistema::tick();
        if (sistema::bloqueioPendente()) {
            Serial.println("[sistema] bloqueado (tela apagou)");
            barra::definirFoco({});
            return Saida::Bloquear;
        }
        barra::atualizar();
        // O Wi-Fi pode cair (ou a atualização sumir) com o foco na caixa de status.
        if (e.modo == Modo::Area && e.grupo == Grupo::Status) {
            barra::Item it[3];
            if (e.idxStatus >= nStatus(it)) irGrupo(e, Grupo::Icones);
        }

        conta = e.conta;
        if (g_bloquear) { barra::definirFoco({}); return Saida::Bloquear; }
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            // Opt + I na área de trabalho: ajuda do sistema, com a lista de atalhos.
            if (ev.tipo == Tipo::Atalho && ev.c == 'i') {
                barra::definirFoco({});
                teclado::Evento outro;
                const bool tem = ajuda::doSistema(&outro);
                desenharTudo(e);
                if (!tem) continue;
                ev = outro;
            }
            if (ev.tipo == Tipo::Atalho) {
                if (ev.c == 'l') {
                    Serial.println("[sistema] bloqueado (Opt + L)");
                    sistema::pedirBloqueio();  // abre por cima desta tela (sistema::tick)
                    continue;
                }
                if (ev.c == 'h') {
                    e.grupo = Grupo::Icones;
                    irPara(e, Modo::Area);
                }
                if (ev.c == 's') abrirConfiguracoes(e);  // Opt + S
                if (ev.c == 'e') abrirPastas(e, app_pastas::Inicio::Documentos);  // Opt + E
                if (ev.c == 't') abrirTerminal(e);  // Opt + T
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
                case Modo::Area:
                    // Na área de trabalho, o toque no Opt abre a lista de todos os apps.
                    if (ev.tipo == Tipo::ToqueOpt) abrirGrade(e, false);
                    else teclaArea(e, ev);
                    break;

                case Modo::Grade: {
                    if (ev.tipo != Tipo::Tecla) break;
                    const Tecla t = seta(ev);
                    if (ehEsc(ev) || ev.tecla == Tecla::Del) {
                        irPara(e, Modo::Area);
                    } else if (t == Tecla::Enter) {
                        if (e.foco == ENERGIA) {
                            // O painel de energia (2026-12-20): Desligar, Reiniciar, Dormir.
                            const auto esc = tela_energia::menu(config::conta().temaEscuro, true);
                            if (esc == tela_energia::Escolha::Bloquear) {
                                desenharTudo(e);
                                sistema::pedirBloqueio();
                                break;
                            }
                            tela_energia::executar(esc, config::idConta());
                            desenharTudo(e);
                        }
                        else if (e.adicionar) adicionarNaArea(e, e.foco);
                        else abrirApp(e, e.foco);
                    } else if (t != Tecla::Nenhuma) {
                        teclaGrade(e, t);
                    }
                    break;
                }

                case Modo::Energia: {
                    if (ev.tipo != Tipo::Tecla) break;
                    const Tecla t = seta(ev);
                    if (ehEsc(ev) || ev.tecla == Tecla::Del) {
                        irPara(e, Modo::Grade);
                    } else if (t == Tecla::Cima && e.focoMenu > 0) {
                        focoMenu(e, false); e.focoMenu--; focoMenu(e, true);
                    } else if (t == Tecla::Baixo && e.focoMenu < e.nItens - 1) {
                        focoMenu(e, false); e.focoMenu++; focoMenu(e, true);
                    } else if (t == Tecla::Enter) {
                        // Sem apps abertos ainda: o aviso "Tudo o que estiver aberto será
                        // salvo" não aparece (seção 5: sem nada aberto, não aparece).
                        switch (e.itens[e.focoMenu]) {
                            case Item::TrocarConta: barra::definirFoco({}); return Saida::TrocarConta;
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
}

}  // namespace tela_area

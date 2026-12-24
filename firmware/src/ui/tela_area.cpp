#include "tela_area.h"
#include "aviso_bateria.h"

#include <Arduino.h>
#include <vector>
#include "../core/apps.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/inicio.h"
#include "../core/sistema.h"
#include "../recursos/gerado/recursos.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../app/lua_app.h"
#include "app_configuracoes.h"
#include "app_pastas.h"
#include "app_instalador.h"
#include "app_loja.h"
#include "app_mensagens.h"
#include "app_terminal.h"
#include "app_remote.h"
#include "app_tarefas.h"
#include "barra.h"
#include "campo.h"
#include "estilo.h"
#include "gaveta.h"
#include "janela.h"
#include "linha.h"
#include "pasta.h"
#include "status.h"
#include "navegar.h"
#include "cores.h"
#include "fundo.h"
#include "icone.h"
#include "icone_alfa.h"
#include "icones_apps.h"
#include "ponteiro.h"
#include "seletor.h"
#include "popup.h"
#include "tela_energia.h"
#include "tela_notificacoes.h"
#include "tela_tarefas.h"
#include "texto.h"

namespace tela_area {

namespace {

using teclado::Tecla;
using teclado::Tipo;
using texto::Alinha;
using texto::Fonte;

// --- Área de trabalho (2026-12-22) ----------------------------------------------------------
// A foto, a barra por cima dela e o dock embaixo (as placas são do Fundo: fundo::medirMesa).
// O dock tem o Meu M5 e a Lixeira, um separador, os apps que a pessoa escolheu (até 8) e o
// Editar. O item em foco cresce e mostra o nome em cima; os vizinhos não se mexem.
constexpr int CAIXA = 20, FIXOS = 2, MAX_DOCK = FIXOS + config::Conta::MAX_AREA + 1;
constexpr int ITEM_Y = 100, ITEM_CY = 117, FOCO_CY = 112, NOME_BASE = 102;
constexpr uint16_t SEPARADOR = 0x9CD3;  // #999999

struct Estado {
    int conta = 0;
    Fundo fundo;
    char itens[MAX_DOCK][24];  // "" = o Editar
    int n = 0;
    int foco = 0;           // item do dock em foco
    bool naBarra = false;   // o foco está na barra
    int posBarra = 0;
};

const char* L3(const char* pt, const char* en, const char* es) {
    const int i = idioma::indice();
    return i == 0 ? pt : i == 2 ? es : en;
}

// Setas sem o Fn (2026-12-19): na área de trabalho não há caixa de texto.
Tecla seta(const teclado::Evento& ev) { return ev.tipo == Tipo::Tecla ? janela::seta(ev) : Tecla::Nenhuma; }
bool ehEsc(const teclado::Evento& ev) { return seta(ev) == Tecla::Esc; }

int n() { return apps::quantidade(); }

int itemX(const Estado& e, int i) { return e.fundo.dockX + 5 + CAIXA * i + (i >= FIXOS ? 5 : 0); }

void desenharItem(const Estado& e, int i) {
    const bool foco = !e.naBarra && i == e.foco;
    const int x = itemX(e, i), cx = x + CAIXA / 2, cy = foco ? FOCO_CY : ITEM_CY, lado = foco ? 20 : 16;
    fundo::restaurar(e.fundo, x, ITEM_Y, CAIXA, fundo::DOCK_Y + fundo::DOCK_ALTURA - ITEM_Y);
    // Ao sair, com o ícone já desenhado: o que se pinta por cima do ponto tira o alvo.
    struct Mouse {
        int x, cx;
        bool foco;
        ~Mouse() {
            alvo::item(x, ITEM_Y, CAIXA, fundo::DOCK_Y + fundo::DOCK_ALTURA - ITEM_Y, cx, ITEM_CY);
            if (foco) alvo::foco(cx, ITEM_CY);
        }
    } mouse{x, cx, foco};
    const char* id = e.itens[i];
    if (!id[0]) {  // o Editar: uma máscara na cor do texto do dock
        const int m = foco ? 23 : 18;
        // O quadro da máscara é maior que a caixa, mas o desenho cabe nela.
        icone_alfa::mascara(foco ? dk_editar_f : dk_editar, m, m, cx - m / 2, cy - m / 2,
                            e.fundo.dockClaro ? 0x3186 : cor::BRANCO, e.fundo);
        return;
    }
    if (const uint8_t* d = icones_apps::dock(id, foco)) {
        icone_alfa::desenhar(d, cx - icone_alfa::largura(d) / 2, cy - icone_alfa::altura(d) / 2, e.fundo);
        return;
    }
    // Um app instalado traz o ícone de 20 px; o de 16 sai dele.
    if (const uint8_t* d = icones_apps::lista(id)) {
        uint8_t* menor = foco ? nullptr : icone_alfa::reduzir(d, lado);
        if (menor) d = menor;
        icone_alfa::desenhar(d, cx - icone_alfa::largura(d) / 2, cy - icone_alfa::altura(d) / 2, e.fundo);
        free(menor);
        return;
    }
    const int app = apps::procurar(id);
    if (app >= 0) icone::desenhar(app, cx - lado / 2, cy - lado / 2, lado, e.fundo);
}

void desenharNome(const Estado& e) {
    char b[64];
    const char* s = "";
    if (e.naBarra) {
        barra::Foco f[barra::MAX_ITENS];
        const int k = barra::itens(f);
        if (e.posBarra < k) switch (f[e.posBarra].item) {
            case barra::Item::Launcher: s = L3("Lançador", "Launcher", "Lanzador"); break;
            case barra::Item::App: {
                const int app = apps::procurar(barra::aberto(f[e.posBarra].indice));
                s = app >= 0 ? apps::nome(app) : barra::aberto(f[e.posBarra].indice);
                break;
            }
            case barra::Item::Notificacao: s = L3("Notificações", "Notifications", "Notificaciones"); break;
            case barra::Item::Atualizacao: s = L3("Atualização do sistema", "System update", "Actualización del sistema"); break;
            default: s = "Status"; break;
        }
    } else if (!e.itens[e.foco][0]) {
        s = L3("Editar a barra de apps", "Edit the app bar", "Editar la barra de apps");
    } else {
        const int app = apps::procurar(e.itens[e.foco]);
        if (app >= 0) s = apps::nome(app);
    }
    janela::cortar(estilo::titulo(), s, b, sizeof(b), 232);
    const int T = estilo::altTitulo();
    // Sobre a foto, o nome branco leva uma sombra de 1 px.
    texto::faixa(e.fundo, estilo::titulo(), b, 0, NOME_BASE - T, 240, T, e.fundo.dockClaro ? 0x3186 : cor::BRANCO,
                 Alinha::Centro, e.fundo.dockClaro ? -1 : 0);
}

void focoBarra(const Estado& e) {
    barra::Foco f[barra::MAX_ITENS], nada;
    const int k = barra::itens(f);
    barra::definirFoco(e.naBarra && e.posBarra < k ? f[e.posBarra] : nada);
}

void montarDock(Estado& e) {
    const config::Conta& c = config::conta();
    const bool noEditar = e.n && !e.itens[e.foco][0];
    e.n = 0;
    auto por = [&](const char* id) { strlcpy(e.itens[e.n++], id, sizeof(e.itens[0])); };
    por("meu_m5");
    por("lixeira");
    for (int i = 0; i < c.nArea; i++)
        if (apps::procurar(c.area[i]) >= 0) por(c.area[i]);
    por("");
    if (noEditar) e.foco = e.n - 1;  // o dock pode ter mudado de tamanho
    else if (e.foco >= e.n) e.foco = 0;
}

// A área de trabalho inteira. O fundo, o tema, o idioma e os apps podem ter mudado.
void desenharTudo(Estado& e) {
    montarDock(e);
    e.fundo = fundo::daConta(config::conta().fundoArea, false, config::idConta());
    e.fundo.dockL = 15 + CAIXA * e.n;
    e.fundo.dockX = (240 - e.fundo.dockL) / 2;
    fundo::medirMesa(e.fundo, estilo::altInfo());
    barra::definirMesa(&e.fundo);
    fundo::desenhar(e.fundo);
    barra::desenhar();
    focoBarra(e);
    hal::tela().drawFastVLine(e.fundo.dockX + 47, fundo::DOCK_Y + 2, 20, SEPARADOR);
    for (int i = 0; i < e.n; i++) desenharItem(e, i);
    desenharNome(e);
    alvo::rodaDeLado(e.fundo.dockX + 1, fundo::DOCK_Y + 12);
}

void moverDock(Estado& e, int novo) {
    const int antes = e.foco;
    e.foco = (novo + e.n) % e.n;
    desenharItem(e, antes);
    desenharItem(e, e.foco);
    desenharNome(e);
}

void irParaBarra(Estado& e, bool sim) {
    e.naBarra = sim;
    e.posBarra = 0;
    desenharItem(e, e.foco);
    focoBarra(e);
    desenharNome(e);
}

// ---------------------------------------------------------------------------------------
// Pilha de janelas (2026-12-22): um app aberto por cima de outro (pelo Lançador, pela barra,
// por um atalho) deixa o de baixo suspenso e guardado aqui. Ao minimizar ou fechar o de cima,
// volta o que estava embaixo; a área de trabalho só aparece quando não há mais nenhum.
// ---------------------------------------------------------------------------------------

constexpr int MAX_PILHA = 8;
char g_pilha[MAX_PILHA][24];
int g_nPilha = 0;

void tirarDaPilha(const char* id) {
    for (int i = 0; i < g_nPilha; i++)
        if (!strcmp(g_pilha[i], id)) {
            memmove(g_pilha[i], g_pilha[i + 1], (g_nPilha - i - 1) * sizeof(g_pilha[0]));
            g_nPilha--;
            i--;
        }
}

void empilhar(const char* id) {
    tirarDaPilha(id);
    if (g_nPilha == MAX_PILHA) { memmove(g_pilha[0], g_pilha[1], sizeof(g_pilha) - sizeof(g_pilha[0])); g_nPilha--; }
    strlcpy(g_pilha[g_nPilha++], id, sizeof(g_pilha[0]));
}

bool g_trocar = false;    // Trocar de conta, no painel de energia
bool g_bloquear = false;  // a tela saiu para bloquear (Opt + L ou tempo sem uso)
bool g_voltar = false;    // a tela de cima saiu: mostrar o que estava embaixo

// Abre um app por cima de tudo e só volta quando ele sai. É o único lugar que precisa conhecer
// um app nativo novo. direto: o item das Configurações.
void abrir(Estado& e, const char* app, int direto = -1) {
    char id[24], outro[24] = "";
    strlcpy(id, app, sizeof(id));
    const int i = apps::procurar(id);
    const bool lua = i >= 0 && apps::app(i).lua;
    static const char* const NATIVOS[] = {"meu_m5", "arquivos", "lixeira", "configuracoes", "terminal",
                                          "instalador", "remote", "loja", "tarefas", "mensagens"};
    bool nativo = false;
    for (const char* x : NATIVOS) nativo |= !strcmp(x, id);
    barra::definirFoco({});
    if (!nativo && !lua) {  // PROVISÓRIO: os outros apps nativos ainda não existem
        if (i >= 0) popup::mostrar(popup::Categoria::Erro, apps::nome(i), idioma::tr(idioma::T::AppEmConstrucao));
        g_voltar = true;
        return;
    }
    Serial.printf("[area] abrir %s\n", id);
    tirarDaPilha(id);
    e.naBarra = false;
    barra::definirMesa(nullptr);
    barra::definirAppNaTela(id);
    bool bloqueou;
    if (!strcmp(id, "configuracoes")) {
        bloqueou = configuracoes::executar(e.conta, direto) == configuracoes::Saida::Bloquear;
        apps::recarregar();  // o modo desenvolvedor pode ter mudado
    } else if (!strcmp(id, "terminal")) {
        bloqueou = app_terminal::executar() == app_terminal::Saida::Bloquear;
    } else if (!strcmp(id, "instalador")) {
        bloqueou = app_instalador::executar() == app_instalador::Saida::Bloquear;
    } else if (!strcmp(id, "tarefas")) {
        bloqueou = app_tarefas::executar(e.conta) == app_tarefas::Saida::Bloquear;
    } else if (!strcmp(id, "mensagens")) {
        bloqueou = app_mensagens::executar() == app_mensagens::Saida::Bloquear;
    } else if (!strcmp(id, "remote")) {
        // O Aurium Remote encerra a sessão antes de bloquear: o bloqueio dele é o de antes.
        sistema::pausarBloqueioNoLugar(true);
        bloqueou = app_remote::executar() == app_remote::Saida::Bloquear;
        sistema::pausarBloqueioNoLugar(false);
    } else if (!strcmp(id, "loja")) {  // o "Abrir" da página de um app sai dela direto para ele
        const app_loja::Saida s = app_loja::executar(outro, sizeof(outro));
        bloqueou = s == app_loja::Saida::Bloquear;
        if (s != app_loja::Saida::AbrirApp) outro[0] = 0;
        else empilhar(id);  // saiu da memória, com o lugar guardado: volta quando o app sair
    } else if (nativo) {
        const auto inicio = !strcmp(id, "meu_m5")    ? app_pastas::Inicio::MeuM5
                            : !strcmp(id, "lixeira") ? app_pastas::Inicio::Lixeira
                                                     : app_pastas::Inicio::Documentos;
        bloqueou = app_pastas::executar(inicio) == app_pastas::Saida::Bloquear;
    } else {
        bloqueou = lua_app::executar(id, e.conta) == lua_app::Saida::Bloquear;
    }
    barra::definirAppNaTela(nullptr);
    if (navegar::fechando()) lua_app::fecharSuspenso(id, e.conta);  // o Fechar da barra, com o mouse
    if (navegar::pendente()) {
        // Outra tela foi pedida: este app fica embaixo dela, a não ser que tenha sido minimizado.
        if (navegar::destino() != navegar::Destino::Area && lua_app::suspenso(id, e.conta)) empilhar(id);
    } else if (bloqueou) {
        g_bloquear = true;
    } else if (outro[0]) {
        abrir(e, outro);
    } else {
        g_voltar = true;
    }
}

void mostrarDeBaixo(Estado& e) {
    while (g_nPilha) {
        char id[24];
        strlcpy(id, g_pilha[--g_nPilha], sizeof(id));
        if (lua_app::suspenso(id, e.conta)) { abrir(e, id); return; }  // pode ter sido fechado
    }
    desenharTudo(e);
}

// Visão de tarefas ou troca rápida. `origem`: o app que estava na tela ("" = nenhum).
void abrirTarefas(Estado& e, bool rapida, const char* origem) {
    barra::definirMesa(nullptr);
    char escolhido[24] = "";
    const auto a = tela_tarefas::executar(e.conta, rapida, origem[0], escolhido, sizeof(escolhido));
    if (navegar::pendente()) return;
    if (a == tela_tarefas::Acao::Bloquear) g_bloquear = true;
    else if (a == tela_tarefas::Acao::Abrir) abrir(e, escolhido);
    else g_voltar = true;
}

// ---------------------------------------------------------------------------------------
// Editar a barra de apps: a janela padrão (ui/pasta.h) com todos os apps. Os que estão no dock
// vêm primeiro, na ordem dele. Enter põe e tira; ← e → mudam o lugar.
// ---------------------------------------------------------------------------------------

void editarDock(Estado& e) {
    config::Conta& c = config::conta();
    barra::definirMesa(nullptr);
    barra::definirJanela(true, true);
    std::vector<int> ordem;
    auto montar = [&](const char* foco, pasta::Janela& j) {
        ordem.clear();
        for (int i = 0; i < c.nArea; i++)
            if (apps::procurar(c.area[i]) >= 0) ordem.push_back(apps::procurar(c.area[i]));
        for (int i = 0; i < n(); i++)
            if (!config::naArea(apps::app(i).id)) ordem.push_back(i);
        j.n = ordem.size();
        for (int i = 0; i < j.n; i++)
            if (!strcmp(apps::app(ordem[i]).id, foco)) j.foco = i;
        pasta::ajustar(j);
    };
    pasta::Janela j;
    j.lista = j.marcando = true;
    j.botaoModo = j.botaoBuscar = j.botaoMais = false;
    j.fim = 135 - estilo::altInfo() - 3;
    j.nome = [&](int i) { return apps::nome(ordem[i]); };
    j.marcado = [&](int i) { return config::naArea(apps::app(ordem[i]).id); };
    j.desenharIcone = [&](int i, int x, int y, int lado) {
        const char* id = apps::app(ordem[i]).id;
        const Fundo f = Fundo::cor(janela::corFundo());
        const uint8_t* d = icones_apps::dock(id, false);
        uint8_t* menor = nullptr;
        if (!d && (d = icones_apps::lista(id)) && (menor = icone_alfa::reduzir(d, lado))) d = menor;
        if (d) icone_alfa::desenhar(d, x + (lado - icone_alfa::largura(d)) / 2, y + (lado - icone_alfa::altura(d)) / 2, f);
        else icone::desenhar(ordem[i], x, y, lado, f);
        free(menor);
    };
    char tit[64];
    auto titulo = [&]() -> const char* {
        snprintf(tit, sizeof(tit), "%s (%d/%d)", L3("Barra de apps", "App bar", "Barra de apps"), c.nArea, config::Conta::MAX_AREA);
        return tit;
    };
    auto tudo = [&] {
        pasta::desenhar(j, titulo());
        const int B = estilo::altInfo();
        hal::tela().fillRect(0, j.fim, 240, 135 - j.fim, janela::corFundo());
        hal::tela().drawFastHLine(0, j.fim, 240, janela::corLinha());
        char b[64];
        janela::cortar(estilo::leitura(), L3("Enter põe ou tira · < > muda a ordem", "Enter adds or removes · < > moves it",
                                             "Enter pone o quita · < > cambia el orden"), b, sizeof(b), 232);
        texto::faixa(Fundo::cor(janela::corFundo()), estilo::leitura(), b, 0, j.fim + 2, 240, B, janela::corValor(), Alinha::Centro);
    };
    auto refazer = [&](const char* foco) {
        char id[24];
        strlcpy(id, foco, sizeof(id));
        montar(id, j);
        pasta::titulo(j, titulo());
        pasta::itens(j);
        pasta::marcar(j, true);
    };
    montar("", j);
    tudo();
    Tecla k;
    while (janela::esperar(k)) {
        const pasta::Acao a = pasta::tecla(j, k);
        if (a == pasta::Acao::Voltar || a == pasta::Acao::Fechar || a == pasta::Acao::Minimizar) break;
        if (!j.n) continue;
        const char* id = apps::app(ordem[j.foco]).id;
        if (a == pasta::Acao::Abrir) {
            if (config::naArea(id)) config::tirarDaArea(id);
            else if (!config::porNaArea(id)) {
                popup::mostrar(popup::Categoria::Erro, L3("Barra de apps", "App bar", "Barra de apps"),
                               L3("Cabem 8 apps. Tire um para pôr outro.", "It holds 8 apps. Remove one to add another.",
                                  "Caben 8 apps. Quita una para poner otra."));
                tudo();
                continue;
            }
            refazer(id);
        } else if ((a == pasta::Acao::Subir || a == pasta::Acao::Entrar) && config::naArea(id)) {
            int i = 0;
            while (i < c.nArea && strcmp(c.area[i], id)) i++;
            const int o = a == pasta::Acao::Subir ? i - 1 : i + 1;
            if (i >= c.nArea || o < 0 || o >= c.nArea) continue;
            char t[24];
            memcpy(t, c.area[i], sizeof(t));
            memcpy(c.area[i], c.area[o], sizeof(t));
            memcpy(c.area[o], t, sizeof(t));
            config::salvarConta();
            refazer(t);
        }
    }
    barra::definirFoco({});
    barra::definirJanela(false);
    g_voltar = true;
}

// ---------------------------------------------------------------------------------------
// Menu do Lançador (protótipo de 2026-12-20; a gaveta e o Pesquisar são de 2026-12-22): painel
// à esquerda (x 0 a 119) que entra pela esquerda, o resto escurecido 40%. Em cima, a lupa e a caixa
// Pesquisar; embaixo, quatro itens bem espaçados. O brilho e o volume ficam só no Status.
// ---------------------------------------------------------------------------------------

enum ItemLan { LanBuscar, LanApps, LanNotificacoes, LanConfig, LanEnergia, LAN_N };
constexpr int LAN_Y0 = 46, LAN_PASSO = linha::PASSO_MENU;
constexpr int LAN_ICONE_X = linha::ICONE_X, LAN_TEXTO_X = linha::TEXTO_X, LAN_W = 120;
constexpr int BUSCA_W = 84, BUSCA_H = 17;

uint16_t lanFundo() { return cor::tema(config::conta().temaEscuro).fundo; }
uint16_t lanTexto() { return cor::tema(config::conta().temaEscuro).texto; }
// O nome dos itens e as letras de atalho deles (ui/atalho.h); o Pesquisar fica com a que sobrar.
const char* nomeLan(int i) {
    switch (i) {
        case LanBuscar: return L3("Pesquisar", "Search", "Buscar");
        case LanApps: return idioma::tr(idioma::T::LanApps);
        case LanNotificacoes: return idioma::tr(idioma::T::LanNotificacoes);
        case LanConfig: return idioma::tr(idioma::T::LanConfiguracoes);
        default: return L3("Energia", "Power", "Energía");
    }
}
atalho::Marca g_marcasLan[LAN_N];
void letrasLan() {
    const char* nomes[LAN_N];
    atalho::Marca m[LAN_N];
    for (int i = 0; i < LAN_N; i++) nomes[i] = nomeLan((i + 1) % LAN_N);
    atalho::escolher(nomes, LAN_N, m);
    for (int i = 0; i < LAN_N; i++) g_marcasLan[(i + 1) % LAN_N] = m[i];
}

int buscaY() { return min(barra::altura() + 4, 21); }

void limparLan() {
    hal::tela().fillRect(0, barra::altura(), LAN_W, 135 - barra::altura(), lanFundo());
    alvo::painel(0, barra::altura(), LAN_W, 135 - barra::altura(), LAN_W - 1, barra::altura() + 1);
}

void desenharLupa(bool foco) {
    const int cy = buscaY() + BUSCA_H / 2;
    icone_alfa::mascara(pt_buscar, 13, 13, LAN_ICONE_X - 1, cy - 6, lanTexto(), lanFundo());
    seletor::desenharEm(LAN_ICONE_X, cy, foco, lanFundo());
}

void desenharItemLan(int i, bool foco) {
    static const uint8_t* const ICONES[] = {lan_apps, lan_notificacoes, lan_config, ic_energia};
    auto& t = hal::tela();
    const uint16_t fundo = lanFundo(), corTexto = lanTexto();
    if (i == LanBuscar) {
        const int y = buscaY();
        desenharLupa(foco);
        t.fillRect(LAN_TEXTO_X, y, BUSCA_W, BUSCA_H, cor::BRANCO);
        t.drawRect(LAN_TEXTO_X, y, BUSCA_W, BUSCA_H, seletor::cor());
        const int ty = y + (BUSCA_H - texto::altura(Fonte::R12)) / 2;
        texto::desenhar(Fundo::cor(cor::BRANCO), Fonte::R12, nomeLan(i), LAN_TEXTO_X + 5, ty, 0x738E);  // #707070
        atalho::sublinhar(Fonte::R12, nomeLan(i), g_marcasLan[i].pos, LAN_TEXTO_X + 5, ty, 0x738E);
        alvo::item(0, y, LAN_W, BUSCA_H, LAN_W - 8, y + 1);
        return;
    }
    const int y = LAN_Y0 + (i - LanApps) * LAN_PASSO;
    t.fillRect(LAN_ICONE_X - seletor::RECUO, y, LAN_W - LAN_ICONE_X + seletor::RECUO, linha::PASSO, fundo);
    linha::desenhar(ICONES[i - LanApps], nomeLan(i), 0, y, foco, corTexto, fundo, g_marcasLan[i].pos);
}

// Devolve o item escolhido, ou -1 se fechou (Esc, Del, ←).
int escolherLauncher(int& foco) {
    for (;;) {
        sistema::tick();
        if (g_bloquear || sistema::bloqueioPendente()) return -1;
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != Tipo::Tecla) continue;
            const Tecla t = seta(ev);
            if (ehEsc(ev) || ev.tecla == Tecla::Del || t == Tecla::Esquerda) return -1;
            if (t == Tecla::Enter) return foco;
            const int letra = atalho::achar(g_marcasLan, LAN_N, ev);
            if (letra >= 0) return letra;
            int novo = foco;
            if (t == Tecla::Baixo || ev.tecla == Tecla::Tab) novo = (foco + 1) % LAN_N;
            else if (t == Tecla::Cima) novo = (foco + LAN_N - 1) % LAN_N;
            if (novo == foco) continue;
            desenharItemLan(foco, false);
            foco = novo;
            desenharItemLan(foco, true);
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

// "Apps" do Lançador (protótipo de 2026-12-20): todos os apps em lista no mesmo painel, ícone de
// 20 px e nome em Roboto 12, 4 por tela. Com 'buscando' (2026-12-22), a caixa Pesquisar em cima e
// só os apps cujo nome tem o texto. Na lista, a letra sublinhada de um app o abre.
// Devolve o app escolhido, ou -1 (Esc, Del: volta ao menu).
int escolherApp(bool buscando) {
    const uint16_t fundo = lanFundo(), corTexto = lanTexto();
    constexpr int VIS = 4, PASSO = 24, ICONE_X = 14, TEXTO_X = 46, SETA_X = 60, SETA_Y = 120;
    std::vector<int> achados;
    std::vector<atalho::Marca> marcas(n());
    if (!buscando) {
        std::vector<const char*> nomes(n());
        for (int i = 0; i < n(); i++) nomes[i] = apps::nome(i);
        atalho::escolher(nomes.data(), n(), marcas.data());
    }
    int foco = 0, topo = 0;
    auto& t = hal::tela();
    campo::Campo c;
    c.xFixo = LAN_TEXTO_X;
    c.y = buscaY();
    c.largura = BUSCA_W;
    c.altura = BUSCA_H;
    c.fonte = Fonte::R12;
    c.max = 20;
    auto filtrar = [&]() {
        achados.clear();
        // Primeiro os que têm uma palavra começando com o texto.
        for (int nota = 2; nota > 0; nota--)
            for (int i = 0; i < n(); i++)
                if ((buscando && c.tam ? apps::casa(i, c.buf) : 2) == nota) achados.push_back(i);
        foco = topo = 0;
    };
    auto y0 = [&] { return buscando ? 38 : max(17, barra::altura()); };
    auto linha = [&](int k, bool emFoco) {
        if (k < topo || k >= topo + VIS) return;
        const int i = achados[k], y = y0() + (k - topo) * PASSO;
        t.fillRect(0, y, buscando ? 116 : LAN_W, PASSO, fundo);
        const uint8_t* g = icones_apps::lista(apps::app(i).id);  // 20 px
        if (g) icone_alfa::desenhar(g, ICONE_X + 2, y + 2, Fundo::cor(fundo));
        else icone::desenhar(i, ICONE_X, y, 24, Fundo::cor(fundo));  // provisório
        const Fonte f = emFoco ? Fonte::M12 : Fonte::R12;
        char nome[40];
        cortar(f, apps::nome(i), nome, sizeof(nome), (buscando ? 114 : 118) - TEXTO_X);
        texto::desenhar(Fundo::cor(fundo), f, nome, TEXTO_X, y + 5, corTexto);
        atalho::sublinhar(f, apps::nome(i), nome, marcas[i].pos, TEXTO_X, y + 5, corTexto);
        alvo::item(0, y, LAN_W, PASSO, ICONE_X + 12, y + 12);
        seletor::desenharEm(ICONE_X, y + 12, emFoco, fundo);
    };
    auto lista = [&]() {
        const int total = achados.size(), y = y0();
        t.fillRect(0, y, LAN_W, 135 - y, fundo);
        for (int k = topo; k < topo + VIS && k < total; k++) linha(k, k == foco);
        if (buscando) {  // a lista vai até embaixo: uma barra de rolagem no lugar do ▼
            if (!total)
                texto::desenhar(Fundo::cor(fundo), Fonte::R12, L3("Nenhum app", "No apps", "Ninguna app"), LAN_W / 2, 74,
                                corTexto, Alinha::Centro);
            if (total > VIS) {
                const int h = 92, a = h * VIS / total;
                t.fillRect(117, 40, 2, h, 0x9CD3);
                t.fillRect(117, 40 + (h - a) * topo / (total - VIS), 2, a, corTexto);
            }
        } else if (topo + VIS < total) {
            t.fillTriangle(SETA_X, SETA_Y, SETA_X + 5, SETA_Y, SETA_X + 2, SETA_Y + 4, corTexto);
        } else if (topo > 0) {
            t.fillTriangle(SETA_X + 2, SETA_Y, SETA_X, SETA_Y + 4, SETA_X + 5, SETA_Y + 4, corTexto);
        }
    };
    auto digitar = [&](const teclado::Evento& ev) {
        char antes[sizeof(c.buf)];
        strlcpy(antes, c.buf, sizeof(antes));
        campo::editar(c, ev);
        if (strcmp(antes, c.buf)) { filtrar(); lista(); }
    };
    auto tudo = [&]() {
        limparLan();
        if (buscando) { desenharLupa(false); campo::desenharCampo(c); }
        filtrar();
        lista();
    };
    tudo();
    for (;;) {
        sistema::tick();
        if (g_bloquear || sistema::bloqueioPendente()) return -1;
        if (buscando) campo::piscar(c);
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != Tipo::Tecla) continue;
            // Nenhum app tem ; . , / no nome: as setas valem sem o Fn também na busca.
            const Tecla tc = seta(ev);
            if (ehEsc(ev)) return -1;
            if (ev.tecla == Tecla::Del && !(buscando && c.tam)) return -1;
            if (!buscando && tc == Tecla::Esquerda) return -1;
            const int total = achados.size();
            if (tc == Tecla::Enter) {
                if (total) return achados[foco];
                continue;
            }
            const int letra = buscando ? -1 : atalho::achar(marcas.data(), marcas.size(), ev);
            if (letra >= 0) return letra;
            int novo = foco;
            if (tc == Tecla::Baixo || ev.tecla == Tecla::Tab) novo = total ? (foco + 1) % total : 0;
            else if (tc == Tecla::Cima) novo = total ? (foco + total - 1) % total : 0;
            else if (tc == Tecla::Esquerda || tc == Tecla::Direita) continue;
            else if (buscando) { digitar(ev); continue; }
            if (novo == foco) continue;
            const int topoAntes = topo;
            if (novo < topo) topo = novo;
            if (novo >= topo + VIS) topo = novo - VIS + 1;
            if (topo != topoAntes) { foco = novo; lista(); }
            else { linha(foco, false); foco = novo; linha(foco, true); }
        }
    }
}

void abrirMenuLauncher(Estado& e) {
    int foco = LanApps;
    letrasLan();
    const int A = barra::altura();
    auto desenharMenu = [&](int) {
        limparLan();
        for (int i = 0; i < LAN_N; i++) desenharItemLan(i, i == foco);
    };
    tela_energia::escurecerArea(0, A, 240, 135 - A);
    gaveta::Gaveta g(0, A, LAN_W, 135 - A, true);
    g.abrir(desenharMenu);
    for (;;) {
        const int i = escolherLauncher(foco);
        int app = -1;
        if (i == LanBuscar || i == LanApps) {
            foco = i;
            app = escolherApp(i == LanBuscar);
            if (app < 0 && !g_bloquear && !sistema::bloqueioPendente()) { desenharMenu(0); continue; }  // Esc: volta ao menu
        }
        if (i < 0 || (app < 0 && (i == LanBuscar || i == LanApps))) {
            // O Opt de novo só fecha o menu. Outro atalho ou o bloqueio abrem outra tela: sem animação.
            if (navegar::destino() == navegar::Destino::Launcher) navegar::tomar();
            if (navegar::pendente() || g_bloquear || sistema::bloqueioPendente()) return;
            g.fechar();
            g_voltar = true;
            return;
        }
        if (i != LanEnergia) g.soltar();  // vai abrir outra tela: a RAM é dela
        switch (i) {
            case LanBuscar: case LanApps: abrir(e, apps::app(app).id); return;
            case LanNotificacoes:
                tela_notificacoes::abrir();
                g_voltar = true;
                return;
            case LanConfig: abrir(e, "configuracoes"); return;
            default: {
                const auto esc = tela_energia::menuEsquerda(config::conta().temaEscuro, true);
                if (esc == tela_energia::Escolha::Bloquear) { g_voltar = true; sistema::pedirBloqueio(); return; }
                if (esc == tela_energia::Escolha::TrocarConta) { g_trocar = true; return; }
                if (esc != tela_energia::Escolha::Nenhuma) {
                    tela_energia::executar(esc, config::idConta());  // só volta se cancelou o aviso
                    g_voltar = true;
                    return;
                }
                if (!sistema::bloqueioPendente()) desenharMenu(0);  // volta para o menu do Lançador
            }
        }
    }
}

void enterBarra(Estado& e) {
    barra::Foco f[barra::MAX_ITENS];
    if (e.posBarra >= barra::itens(f)) return;
    switch (f[e.posBarra].item) {
        case barra::Item::Launcher: abrirMenuLauncher(e); break;
        case barra::Item::App: abrir(e, barra::aberto(f[e.posBarra].indice)); break;
        case barra::Item::Notificacao:
            tela_notificacoes::abrir();
            e.posBarra = 0;
            if (!navegar::pendente() && !sistema::bloqueioPendente()) desenharTudo(e);
            break;
        case barra::Item::Atualizacao: abrir(e, "configuracoes", configuracoes::ITEM_UPDATE); break;
        case barra::Item::Hora: {
            const status::Saida s = status::abrir();
            // O Opt abre o Lançador por cima da área: ela volta sem o escuro do Status.
            if (navegar::destino() == navegar::Destino::Launcher) desenharTudo(e);
            if (navegar::pendente() || sistema::bloqueioPendente()) break;
            if (s == status::Saida::Wifi) abrir(e, "configuracoes", configuracoes::ITEM_WIFI);
            else if (s == status::Saida::Bluetooth) abrir(e, "configuracoes", configuracoes::ITEM_BLUETOOTH);
            else if (s == status::Saida::Remote) abrir(e, "remote");
            else desenharTudo(e);
            break;
        }
        default: break;
    }
}

void teclaArea(Estado& e, const teclado::Evento& ev) {
    const Tecla t = seta(ev);
    if (!e.naBarra) {
        switch (t) {
            case Tecla::Esquerda: moverDock(e, e.foco - 1); break;
            case Tecla::Direita: moverDock(e, e.foco + 1); break;
            case Tecla::Cima: case Tecla::Tab: irParaBarra(e, true); break;
            case Tecla::Enter:
                if (e.itens[e.foco][0]) abrir(e, e.itens[e.foco]);
                else editarDock(e);
                break;
            default: break;
        }
        return;
    }
    barra::Foco f[barra::MAX_ITENS];
    const int k = barra::itens(f);
    switch (t) {
        case Tecla::Enter: enterBarra(e); return;
        case Tecla::Baixo: case Tecla::Esc: case Tecla::Del: irParaBarra(e, false); return;
        case Tecla::Esquerda: if (e.posBarra > 0) e.posBarra--; break;
        case Tecla::Direita: if (e.posBarra + 1 < k) e.posBarra++; break;
        case Tecla::Tab:  // depois do último, volta ao dock
            if (++e.posBarra >= k) { irParaBarra(e, false); return; }
            break;
        default: return;
    }
    focoBarra(e);
    desenharNome(e);
}

// O que um atalho ou a barra pediram (ui/navegar.h), depois que a tela de antes já saiu.
void cumprir(Estado& e) {
    const navegar::Pedido p = navegar::tomar();
    if (e.naBarra) { e.naBarra = false; e.posBarra = 0; }
    barra::definirFoco({});
    switch (p.destino) {
        case navegar::Destino::Area: g_voltar = true; break;  // minimizou: aparece o de baixo
        case navegar::Destino::Launcher: abrirMenuLauncher(e); break;
        case navegar::Destino::Tarefas: abrirTarefas(e, false, p.origem); break;
        case navegar::Destino::TrocaRapida: abrirTarefas(e, true, p.origem); break;
        case navegar::Destino::App: abrir(e, p.app); break;
        case navegar::Destino::Configuracoes: abrir(e, "configuracoes", p.item); break;
        default: break;
    }
}

}  // namespace

Saida executar(int& conta) {
    Estado e;
    g_bloquear = g_trocar = g_voltar = false;
    g_nPilha = 0;
    // Os avisos da bateria só aparecem com a conta aberta (não no login nem no setup).
    aviso_bateria::liberar(true);
    navegar::liberar(true);  // e os atalhos do sistema
    struct Fechar {
        ~Fechar() {
            aviso_bateria::liberar(false);
            navegar::liberar(false);
            barra::definirFoco({});
            barra::definirMesa(nullptr);
        }
    } fechar;
    apps::recarregar();
    e.conta = conta;
    desenharTudo(e);
    sistema::acenderSePendente();

    char app[24];
    bool pulou;
    if (inicio::aoEntrar(e.conta, app, sizeof(app), pulou)) {
        abrir(e, app);
        inicio::abriu();
    } else if (pulou) {
        popup::mostrar(popup::Categoria::Info, L3("Ao ligar", "At startup", "Al encender"),
                       L3("Da última vez o aparelho desligou logo depois de abrir os apps. Desta vez eles não foram abertos.",
                          "Last time the device turned off right after opening the apps. This time they were not opened.",
                          "La última vez el dispositivo se apagó justo después de abrir las apps. Esta vez no se abrieron."));
        g_voltar = true;
    }

    for (;;) {
        sistema::tick();
        conta = e.conta;
        if (navegar::pendente()) { cumprir(e); continue; }
        if (sistema::bloqueioPendente()) {
            Serial.println("[sistema] bloqueado (tela apagou)");
            return Saida::Bloquear;
        }
        if (g_bloquear) return Saida::Bloquear;
        if (g_trocar) return Saida::TrocarConta;
        if (g_voltar) { g_voltar = false; mostrarDeBaixo(e); continue; }
        barra::atualizar();
        teclado::Evento ev;
        // Uma tecla por volta: o que ela abriu pode ter pedido outra tela.
        if (teclado::proximo(ev) && ev.tipo == Tipo::Tecla) teclaArea(e, ev);
    }
}

}  // namespace tela_area

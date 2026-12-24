#include "tela_tarefas.h"

#include <Arduino.h>
#include <string.h>
#include "../app/lua_app.h"
#include "../core/apps.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../core/tarefas.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "barra.h"
#include "cores.h"
#include "fundo.h"
#include "icone.h"
#include "navegar.h"
#include "ponteiro.h"
#include "../core/registro.h"
#include "texto.h"

namespace tela_tarefas {

namespace {

using teclado::Tecla;
using teclado::Tipo;
using texto::Alinha;
using texto::Fonte;

// Layout (proposta; ajustar se vier um protótipo): 3 cartões de 72x90 por tela, 5 px entre
// eles, centralizados (7 px das bordas). Ícone 42x42 no alto do cartão, nome em 10 px e o
// resumo em até 2 linhas de 10 px. Dica ou aviso numa linha fixa embaixo (topo em y = 121).
constexpr int VISIVEIS = 3, CARTAO_W = 72, CARTAO_H = 90, CARTAO_Y = 22, PASSO = 77, MARGEM = 7;
constexpr int ICONE = 42, NOME_DY = 50, RESUMO_DY = 64, LINHA = 13, RODAPE_Y = 120;
constexpr uint16_t COR_FOCO = 0x3186;    // borda de seleção (9.7)
constexpr uint16_t COR_RESUMO = 0xE73C;  // #E6E6E6

struct Estado {
    char conta[24];
    int indiceConta;
    Fundo fundo;
    tarefas::Tarefa lista[tarefas::MAX];
    int n = 0;
    int foco = 0;
    int primeiro = 0;  // primeiro cartão visível
    bool rapida = false;
};

const char* txt(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

int indiceApp(const char* id) {
    for (int i = 0; i < apps::quantidade(); i++)
        if (!strcmp(apps::app(i).id, id)) return i;
    return -1;
}

// Corta o texto (UTF-8) até caber em `max` px, com "…" no fim quando cortou.
void cortar(char* s, int max) {
    if (texto::largura(Fonte::R12, s) <= max) return;
    char tmp[80];
    size_t n = strlen(s);
    while (n > 0) {
        do { n--; } while (n > 0 && (s[n] & 0xC0) == 0x80);  // volta um caractere inteiro
        snprintf(tmp, sizeof(tmp), "%.*s…", (int)n, s);
        if (texto::largura(Fonte::R12, tmp) <= max) break;
    }
    strlcpy(s, tmp, 80);
}

// Quebra o resumo em até 2 linhas por palavra.
void quebrar(const char* resumo, char* l1, char* l2, int max) {
    l1[0] = l2[0] = 0;
    const char* p = resumo;
    while (*p) {
        const char* fim = strchr(p, ' ');
        size_t tam = fim ? (size_t)(fim - p) : strlen(p);
        char teste[80];
        snprintf(teste, sizeof(teste), "%s%s%.*s", l1, *l1 ? " " : "", (int)tam, p);
        if (*l1 && texto::largura(Fonte::R12, teste) > max) break;
        strlcpy(l1, teste, 80);
        p += tam;
        while (*p == ' ') p++;
    }
    strlcpy(l2, p, 80);
    cortar(l1, max);
    cortar(l2, max);
}

void borda(const Estado& e, int x, int y, int w, int h, bool ligada) {
    const int g = config::conta().bordaGrossa ? 2 : 1;
    x -= g; y -= g; w += 2 * g; h += 2 * g;
    if (ligada) {
        for (int i = 0; i < g; i++) hal::tela().drawRect(x + i, y + i, w - 2 * i, h - 2 * i, COR_FOCO);
    } else {
        fundo::restaurar(e.fundo, x, y, w, g);
        fundo::restaurar(e.fundo, x, y + h - g, w, g);
        fundo::restaurar(e.fundo, x, y, g, h);
        fundo::restaurar(e.fundo, x + w - g, y, g, h);
    }
}

int xCartao(int slot) { return MARGEM + slot * PASSO; }

void desenharCartao(const Estado& e, int slot) {
    const int x = xCartao(slot);
    fundo::restaurar(e.fundo, x - 2, CARTAO_Y - 2, CARTAO_W + 4, CARTAO_H + 4);
    const int i = e.primeiro + slot;
    if (i >= e.n) return;
    const tarefas::Tarefa& t = e.lista[i];
    const int app = indiceApp(t.id);
    if (app >= 0) icone::desenhar(app, x + (CARTAO_W - ICONE) / 2, CARTAO_Y + 5, ICONE, e.fundo);
    else hal::tela().fillRect(x + (CARTAO_W - ICONE) / 2, CARTAO_Y + 5, ICONE, ICONE, 0x8410);

    char nome[80];
    strlcpy(nome, app >= 0 ? apps::nome(app) : t.id, sizeof(nome));
    cortar(nome, CARTAO_W - 4);
    texto::desenhar(e.fundo, Fonte::R12, nome, x + CARTAO_W / 2, CARTAO_Y + NOME_DY, cor::BRANCO, Alinha::Centro);

    char l1[80], l2[80];
    quebrar(t.resumo, l1, l2, CARTAO_W - 4);
    if (*l1) texto::desenhar(e.fundo, Fonte::R12, l1, x + CARTAO_W / 2, CARTAO_Y + RESUMO_DY, COR_RESUMO, Alinha::Centro);
    if (*l2)
        texto::desenhar(e.fundo, Fonte::R12, l2, x + CARTAO_W / 2, CARTAO_Y + RESUMO_DY + LINHA, COR_RESUMO,
                        Alinha::Centro);
    alvo::item(x, CARTAO_Y, CARTAO_W, CARTAO_H, x + CARTAO_W / 2, CARTAO_Y + 26);
    if (i == e.foco) {
        borda(e, x, CARTAO_Y, CARTAO_W, CARTAO_H, true);
        alvo::foco(x + CARTAO_W / 2, CARTAO_Y + 26);
    }
}

void desenharRodape(const Estado& e) {
    fundo::restaurar(e.fundo, 0, RODAPE_Y, 240, 135 - RODAPE_Y);
    const char* dica = e.rapida ? txt("Solte o Alt para abrir", "Release Alt to open", "Suelta Alt para abrir")
                                : txt("Enter abre · Del fecha · Esc volta", "Enter opens · Del closes · Esc back",
                                      "Enter abre · Del cierra · Esc vuelve");
    texto::desenhar(e.fundo, Fonte::R12, dica, 120, RODAPE_Y, cor::BRANCO, Alinha::Centro);
}

void desenharCartoes(Estado& e) {
    if (e.n == 0) {
        fundo::restaurar(e.fundo, 0, 15, 240, RODAPE_Y - 15);
        texto::desenhar(e.fundo, Fonte::R14, txt("Nenhum app aberto", "No open apps", "Ninguna app abierta"), 120, 58,
                        cor::BRANCO, Alinha::Centro);
        return;
    }
    for (int s = 0; s < VISIVEIS; s++) desenharCartao(e, s);
}

void desenharTudo(Estado& e) {
    fundo::desenhar(e.fundo);
    barra::desenhar();
    desenharCartoes(e);
    desenharRodape(e);
    alvo::rodaDeLado(2, 60);
    alvo::tecla(0, 15, 240, 120, Tecla::Esc, 3, 60);  // clicar fora dos cartões volta
}

void recarregar(Estado& e) {
    e.n = tarefas::listar(e.conta, e.lista, tarefas::MAX);
    if (e.foco >= e.n) e.foco = e.n > 0 ? e.n - 1 : 0;
}

// Move o foco; rola a fila quando o foco sai da tela.
void moverFoco(Estado& e, int novo) {
    if (e.n == 0) return;
    novo = (novo % e.n + e.n) % e.n;  // circular, como o carrossel
    const int antigo = e.foco;
    e.foco = novo;
    int prim = e.primeiro;
    if (novo < prim) prim = novo;
    if (novo >= prim + VISIVEIS) prim = novo - VISIVEIS + 1;
    if (prim != e.primeiro) {
        e.primeiro = prim;
        desenharCartoes(e);
        return;
    }
    if (antigo >= e.primeiro && antigo < e.primeiro + VISIVEIS)
        borda(e, xCartao(antigo - e.primeiro), CARTAO_Y, CARTAO_W, CARTAO_H, false);
    borda(e, xCartao(novo - e.primeiro), CARTAO_Y, CARTAO_W, CARTAO_H, true);
    alvo::foco(xCartao(novo - e.primeiro) + CARTAO_W / 2, CARTAO_Y + 26);
}

// Sem caixa de texto: as setas valem com ou sem o Fn.
Tecla seta(const teclado::Evento& ev) {
    if (ev.tecla != Tecla::Caractere) return ev.tecla;
    return ev.c == ',' || ev.c == '<' ? Tecla::Esquerda : ev.c == '/' || ev.c == '?' ? Tecla::Direita : ev.tecla;
}

}  // namespace

Acao executar(int conta, bool rapida, bool deUmApp, char* idEscolhido, size_t tam) {
    navegar::naVisaoDeTarefas(true);
    struct Fim { ~Fim() { navegar::naVisaoDeTarefas(false); } } fim;
    Estado e;
    strlcpy(e.conta, contas::conta(conta).id, sizeof(e.conta));
    e.indiceConta = conta;
    e.rapida = rapida;
    e.fundo = fundo::daConta(config::conta().fundoArea, false, config::idConta());
    recarregar(e);
    Serial.printf("[tarefas] %s: %d app(s) aberto(s)\n", rapida ? "troca rapida" : "visao", e.n);
    if (rapida && e.n == 0) return Acao::Voltar;
    // Na troca rápida, o primeiro Tab já passa para o app seguinte ao de agora.
    e.foco = rapida && deUmApp && e.n > 1 ? 1 : 0;
    if (e.foco >= VISIVEIS) e.primeiro = e.foco - VISIVEIS + 1;
    desenharTudo(e);

    auto abrir = [&](int i) {
        strlcpy(idEscolhido, e.lista[i].id, tam);
        Serial.printf("[tarefas] abrir %s\n", idEscolhido);
        return Acao::Abrir;
    };

    for (;;) {
        sistema::tick();
        barra::atualizar();
        if (sistema::bloqueioPendente()) return Acao::Bloquear;
        if (e.rapida && !teclado::altApertado()) return e.n > 0 ? abrir(e.foco) : Acao::Voltar;

        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo == Tipo::Atalho) {
                if (ev.tecla == Tecla::Tab) return Acao::Voltar;  // Opt + Tab de novo fecha
                continue;
            }
            if (ev.tipo != Tipo::Tecla) continue;
            const Tecla t = seta(ev);
            if (t == Tecla::Tab) {
                moverFoco(e, e.foco + (ev.shift ? -1 : 1));
            } else if (t == Tecla::Direita) {
                moverFoco(e, e.foco + 1);
            } else if (t == Tecla::Esquerda) {
                moverFoco(e, e.foco - 1);
            } else if (ev.tecla == Tecla::Enter && e.n > 0) {
                return abrir(e.foco);
            } else if (ev.tecla == Tecla::Del && e.n > 0 && !e.rapida) {  // Del fecha o app em foco
                registro::evento("Fechou %s pela Visão de tarefas", e.lista[e.foco].id);
                lua_app::fecharSuspenso(e.lista[e.foco].id, e.indiceConta);
                recarregar(e);
                if (e.primeiro > 0 && e.primeiro + VISIVEIS > e.n) e.primeiro = e.n > VISIVEIS ? e.n - VISIVEIS : 0;
                fundo::restaurar(e.fundo, 0, 15, 240, RODAPE_Y - 15);
                barra::desenhar();
                desenharCartoes(e);
            } else if (ev.ehEsc() || ev.tecla == Tecla::Del) {
                return Acao::Voltar;
            }
        }
        delay(5);
    }
}

}  // namespace tela_tarefas

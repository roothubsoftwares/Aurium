#include "app_tarefas.h"

#include <Arduino.h>
#include "../app/lua_app.h"
#include "../core/apps.h"
#include "../core/bluetooth.h"
#include "../core/config.h"
#include "../core/inicio.h"
#include "../core/m5remote.h"
#include "../core/memoria.h"
#include "../core/radio.h"
#include "../core/registro.h"
#include "../core/sistema.h"
#include "../core/tarefas.h"
#include "../core/wifi.h"
#include "../hal/hal.h"
#include "../recursos/gerado/recursos.h"
#include "atalho.h"
#include "barra.h"
#include "cores.h"
#include "estilo.h"
#include "icone.h"
#include "icone_alfa.h"
#include "icones_apps.h"
#include "janela.h"
#include "popup.h"
#include "ponteiro.h"
#include "seletor.h"
#include "tarefas_paginas.h"
#include "texto.h"

namespace app_tarefas {

namespace {

using janela::L;
using teclado::Tecla;
using texto::Fonte;

// Mapa: 20 x 4 quadrados. A linha do nome fica centrada em NOME_CY, nos três tamanhos de texto.
constexpr int X = 10, FIM = 228, COLUNAS = 20, QUADROS = 80, MAPA_Y = 47;
constexpr int NOME_CY = 97, ICONE_CY = 120, ICONE_X = 24, ICONE_PASSO = 31, VISIVEIS = 7;
constexpr uint32_t RELER_MS = 2000;

using inicio::KB_BLUETOOTH;
using inicio::KB_REMOTE;
using inicio::KB_WIFI;

enum class Tipo : uint8_t { App, Remote, Radio, Bluetooth, Wifi, Sistema };
struct Item {
    Tipo tipo;
    int kb;
    char id[24];  // só dos apps
};
constexpr int MAX_ITENS = tarefas::MAX + 5;

struct Tela {
    int conta;
    Item itens[MAX_ITENS];
    int n = 0, foco = 0, topo = 0, livre = 0;
    bool ativo = true;
    uint8_t quadro[QUADROS];  // o que está desenhado em cada um
    atalho::Marca letra;
};

enum : uint8_t { Livre, EmUso, EmFoco, NaoDesenhado = 0xFF };

const char* nome(const Item& it) {
    switch (it.tipo) {
        case Tipo::App: {
            const int i = apps::procurar(it.id);
            return i >= 0 ? apps::nome(i) : it.id;
        }
        case Tipo::Remote: return "Aurium Remote";
        case Tipo::Radio: return L("Rádio", "Radio", "Radio");
        case Tipo::Bluetooth: return "Bluetooth";
        case Tipo::Wifi: return "Wi-Fi";
        default: return L("Sistema", "System", "Sistema");
    }
}

const char* acao(const Item& it) {
    if (it.tipo == Tipo::Sistema) return nullptr;
    return it.tipo == Tipo::App ? L("Encerrar", "Close", "Cerrar") : L("Desligar", "Turn off", "Apagar");
}

bool remoteNoAr() {
    const auto e = m5remote::estado();
    return e != m5remote::Estado::Desligado && e != m5remote::Estado::SemWifi && e != m5remote::Estado::Erro;
}

// Relê a lista e a RAM. true = os itens mudaram (não só os números).
bool ler(Tela& v) {
    Item novos[MAX_ITENS];
    int n = 0;
    const bool remote = remoteNoAr();
    tarefas::Tarefa t[tarefas::MAX];
    const int nt = tarefas::listar(config::idConta(), t, tarefas::MAX);
    for (int i = 0; i < nt; i++) {
        if (!strcmp(t[i].id, "tarefas") || (remote && !strcmp(t[i].id, "remote"))) continue;
        novos[n].tipo = Tipo::App;
        novos[n].kb = 0;
        strlcpy(novos[n++].id, t[i].id, sizeof(novos[0].id));
    }
    auto servico = [&](Tipo tipo, int kb) { novos[n].tipo = tipo; novos[n].kb = kb; novos[n++].id[0] = 0; };
    int servicos = 0;
    if (remote) { servico(Tipo::Remote, KB_REMOTE); servicos += KB_REMOTE; }
    if (radio::ativa() && radio::info().estado != radio::Estado::Pausada) { servico(Tipo::Radio, radio::KB); servicos += radio::KB; }
    if (bluetooth::ligado()) { servico(Tipo::Bluetooth, KB_BLUETOOTH); servicos += KB_BLUETOOTH; }
    if (wifi::estado() != wifi::Estado::Desligado) { servico(Tipo::Wifi, KB_WIFI); servicos += KB_WIFI; }
    v.livre = memoria::ler().livre / 1024;
    servico(Tipo::Sistema, max(1, (int)(ESP.getHeapSize() / 1024) - v.livre - servicos));

    bool mudou = n != v.n;
    for (int i = 0; i < n && !mudou; i++) mudou = novos[i].tipo != v.itens[i].tipo || strcmp(novos[i].id, v.itens[i].id);
    if (mudou && v.n) {  // o foco continua no mesmo item; se ele saiu, fica no que tomou o lugar
        const Item antes = v.itens[v.foco];
        for (int i = 0; i < n; i++)
            if (novos[i].tipo == antes.tipo && !strcmp(novos[i].id, antes.id)) v.foco = i;
    }
    memcpy(v.itens, novos, n * sizeof(Item));
    v.n = n;
    v.foco = constrain(v.foco, 0, n - 1);
    return mudou;
}

void numero(const Tela& v) {
    const Fundo f = Fundo::cor(janela::corFundo());
    char b[12];
    snprintf(b, sizeof(b), "%d", v.livre);
    const int w = texto::largura(Fonte::M26, b);
    texto::faixa(f, Fonte::M26, b, X, 15, w, 31, janela::corTexto());
    const int x = X + w, desce = 11 - (texto::altura(estilo::leitura()) - texto::altura(Fonte::R12));
    texto::faixa(f, estilo::leitura(), L("KB livres", "KB free", "KB libres"), x + 5, 15, tarefas_paginas::antesDasAbas() - 5 - x, 31, janela::corTexto(),
                 texto::Alinha::Esquerda, -1, desce);
    hal::tela().fillRect(x, 15, 5, 31, janela::corFundo());
}

// Do Sistema (no começo) ao Remote; o que sobra é o livre. Só pinta os quadrados que mudaram.
void mapa(Tela& v) {
    int total = v.livre, soma = 0, q = 0;
    for (int i = 0; i < v.n; i++) total += v.itens[i].kb;
    auto pintar = [&](int ate, uint8_t como) {
        for (; q < ate && q < QUADROS; q++) {
            if (v.quadro[q] == como) continue;
            v.quadro[q] = como;
            const int x = X + q % COLUNAS * 11, y = MAPA_Y + q / COLUNAS * 10;
            const uint16_t trilho = cor::tema(janela::escuro()).trilho;
            hal::tela().fillRect(x, y, 9, 8, como == EmFoco ? seletor::cor() : como == EmUso ? trilho : janela::corFundo());
            if (como == Livre) hal::tela().drawRect(x, y, 9, 8, trilho);
        }
    };
    for (int i = v.n - 1; i >= 0; i--) {
        if (!v.itens[i].kb) continue;
        soma += v.itens[i].kb;
        pintar((soma * QUADROS + total / 2) / total, i == v.foco ? EmFoco : EmUso);
    }
    pintar(QUADROS, Livre);
}

void linhaNome(Tela& v) {
    const Item& it = v.itens[v.foco];
    const uint16_t fd = janela::corFundo();
    const Fundo f = Fundo::cor(fd);
    const Fonte fi = estilo::info(), fl = estilo::leitura();
    const int y = NOME_CY - estilo::altInfo() / 2 - 1;
    hal::tela().fillRect(0, 87, 240, 21, fd);
    const char* a = acao(it);
    v.letra = {};
    int fim = FIM;
    if (a) {
        atalho::escolher(&a, 1, &v.letra);
        fim -= texto::largura(fi, a);
        texto::desenhar(f, fi, a, fim, y, seletor::cor());
        atalho::sublinhar(fi, a, v.letra.pos, fim, y, seletor::cor());
        fim -= 8;
    }
    char kb[16], b[64];
    if (it.kb) snprintf(kb, sizeof(kb), "%d KB", it.kb);
    else strlcpy(kb, L("Pausado", "Paused", "En pausa"), sizeof(kb));
    janela::cortar(fi, nome(it), b, sizeof(b), fim - X - 8 - texto::largura(fl, kb));
    const auto c = texto::desenhar(f, fi, b, X, y, janela::corTexto());
    texto::desenhar(f, fl, kb, c.x + c.w + 8, y, janela::corValor());
}

void icone(const Tela& v, int i) {
    if (i < v.topo || i >= v.topo + VISIVEIS) return;
    const int cx = ICONE_X + (i - v.topo) * ICONE_PASSO;
    const uint16_t fd = janela::corFundo();
    hal::tela().fillRect(cx - 17, 109, ICONE_PASSO, 23, fd);
    if (i >= v.n) return;
    const Item& it = v.itens[i];
    const bool foco = i == v.foco;
    if (it.tipo == Tipo::App) {
        const int lado = foco ? 20 : 16;
        const Fundo f = Fundo::cor(fd);
        const uint8_t* d = icones_apps::dock(it.id, foco);
        uint8_t* menor = nullptr;
        if (!d && (d = icones_apps::lista(it.id)) && !foco && (menor = icone_alfa::reduzir(d, lado))) d = menor;
        const int app = apps::procurar(it.id);
        if (d) icone_alfa::desenhar(d, cx - icone_alfa::largura(d) / 2, ICONE_CY - icone_alfa::altura(d) / 2, f);
        else if (app >= 0) icone::desenhar(app, cx - lado / 2, ICONE_CY - lado / 2, lado, f);
        free(menor);
    } else {
        static const uint8_t* const M[5][2] = {{tf_remote, tf_remote_f}, {tf_radio, tf_radio_f}, {tf_bt, tf_bt_f}, {tf_wifi, tf_wifi_f}, {tf_sistema, tf_sistema_f}};
        const int lado = foco ? 18 : 14;
        icone_alfa::mascara(M[(int)it.tipo - 1][foco], lado, lado, cx - lado / 2, ICONE_CY - lado / 2, janela::corTexto(), fd);
    }
    alvo::item(cx - 16, 108, ICONE_PASSO, 24, cx, ICONE_CY);
    if (foco && v.ativo) seletor::desenharEm(cx - 9, ICONE_CY, true, fd);
}

// Põe o item em foco na tela. true = a fila rolou.
bool rolar(Tela& v) {
    const int antes = v.topo;
    if (v.foco < v.topo) v.topo = v.foco;
    if (v.foco >= v.topo + VISIVEIS) v.topo = v.foco - VISIVEIS + 1;
    v.topo = constrain(v.topo, 0, max(0, v.n - VISIVEIS));
    return v.topo != antes;
}

void icones(Tela& v) {
    rolar(v);
    for (int k = 0; k < VISIVEIS; k++) icone(v, v.topo + k);
}

void tudo(Tela& v) {
    memset(v.quadro, NaoDesenhado, sizeof(v.quadro));
    alvo::rodaDeLado(2, 60);
    numero(v);
    mapa(v);
    linhaNome(v);
    icones(v);
}

// Encerra o app ou desliga o serviço em foco. A tela é redesenhada por quem chama.
void agir(Tela& v) {
    const Item it = v.itens[v.foco];
    switch (it.tipo) {
        case Tipo::App: {
            // As janelas do sistema só guardam o lugar em que estavam; os outros podem perder algo.
            const int i = apps::procurar(it.id);
            if (i >= 0 && apps::app(i).lua &&
                popup::mostrar(popup::Categoria::Decisao, nome(it),
                               L("Encerrar este app? O que não foi salvo será perdido.", "Close this app? Anything not saved will be lost.",
                                 "¿Cerrar esta app? Lo que no se haya guardado se perderá."), true) != popup::Escolha::Sim)
                return;
            registro::evento("Encerrou %s", it.id);
            lua_app::fecharSuspenso(it.id, v.conta);
            break;
        }
        case Tipo::Remote:
            if (m5remote::temSeguro() &&
                popup::mostrar(popup::Categoria::Decisao, nome(it),
                               L("Desligar? Os computadores seguros só voltam a entrar quando você abrir o Aurium Remote ou reiniciar o aparelho.",
                                 "Turn it off? Trusted computers can only get in again after you open Aurium Remote or restart the device.",
                                 "¿Apagarlo? Los ordenadores seguros solo volverán a entrar cuando abras Aurium Remote o reinicies el aparato."),
                               true) != popup::Escolha::Sim)
                return;
            registro::evento("Desligou o Aurium Remote");
            m5remote::pararAteAbrir();
            lua_app::fecharSuspenso("remote", v.conta);
            break;
        case Tipo::Radio:
            registro::evento("Desligou a rádio");
            radio::parar();
            break;
        case Tipo::Bluetooth:
            registro::evento("Desligou o Bluetooth");
            bluetooth::ligar(false);
            break;
        case Tipo::Wifi:
            registro::evento("Desligou o Wi-Fi");
            config::aparelho().wifiLigado = false;
            wifi::desligar();
            config::salvar();
            break;
        case Tipo::Sistema: break;
    }
}

// A primeira página: o mapa da RAM.
struct Mapa : tarefas_paginas::Pagina {
    using Depois = tarefas_paginas::Depois;
    Tela v;
    uint32_t lido = millis();
    explicit Mapa(int conta) { v.conta = conta; ler(v); }

    void desenhar() override { tudo(v); letras[0] = v.letra; }
    void foco(bool sim) override { v.ativo = sim; icone(v, v.foco); }

    // A cada 2 s relê a RAM e quem está ligado.
    void reler() override {
        if (millis() - lido < RELER_MS) return;
        lido = millis();
        const int antes = v.livre, kb = v.itens[v.n - 1].kb;
        if (ler(v)) {
            linhaNome(v);
            icones(v);
        } else if (v.itens[v.foco].tipo == Tipo::Sistema && v.itens[v.n - 1].kb != kb) {
            linhaNome(v);
        }
        letras[0] = v.letra;
        if (v.livre != antes) numero(v);
        mapa(v);
    }

    Depois tecla(Tecla k, int) override {
        if (k == Tecla::Esc) return Depois::Fechar;
        if (k == Tecla::Tab || k == Tecla::Cima) return Depois::Abas;
        if (k == Tecla::Enter || k == Tecla::Del) {
            if (v.itens[v.foco].tipo == Tipo::Sistema) return Depois::Nada;
            agir(v);
            ler(v);
            lido = millis();
            return Depois::Redesenhar;
        }
        if (k != Tecla::Esquerda && k != Tecla::Direita) return Depois::Nada;
        const int antes = v.foco;
        v.foco = constrain(v.foco + (k == Tecla::Direita ? 1 : -1), 0, v.n - 1);
        if (v.foco == antes) return Depois::Nada;
        if (rolar(v)) icones(v);
        else { icone(v, antes); icone(v, v.foco); }
        mapa(v);
        linhaNome(v);
        letras[0] = v.letra;
        return Depois::Nada;
    }
};

// --- As abas ----------------------------------------------------------------------------------

enum class Aba : uint8_t { Tarefas, Desempenho, AoLigar, Dispositivos, Erros };

void desenharAbas(const Aba* abas, int n, int atual, bool foco) {
    auto& t = hal::tela();
    const uint16_t fd = janela::corFundo();
    const int x0 = tarefas_paginas::antesDasAbas() + 1;
    t.fillRect(x0, 15, 240 - x0, 20, fd);
    for (int i = 0; i < n; i++) {
        const int x = 163 + 18 * (4 - n + i);
        const uint16_t c = i == atual ? seletor::cor() : janela::corValor();
        if (abas[i] == Aba::Desempenho) {
            static constexpr int H[] = {4, 7, 5, 11};
            for (int k = 0; k < 4; k++) t.fillRect(x + 1 + 3 * k, 29 - H[k], 2, H[k], c);
        } else if (abas[i] == Aba::Erros) {
            icone_alfa::mascara(dv_alerta, 14, 14, x, 16, c, fd);
        } else {
            icone_alfa::mascara(abas[i] == Aba::Tarefas ? tg_tarefas : abas[i] == Aba::AoLigar ? tg_ligar : tg_disp, 13, 13, x, 17, c, fd);
        }
        // As abas são uma fila à parte: o Tab chega nelas, e as setas trocam de página na hora.
        alvo::aba(x - 2, 15, 18, 19);
        if (i != atual) continue;
        t.fillRect(x, 32, 13, 2, c);
        if (foco) {
            t.drawRoundRect(x - 2, 16, 17, 15, 2, janela::corTexto());
            alvo::foco(x + 6, 24, true);
        }
    }
}

}  // namespace

Saida executar(int conta) {
    registro::evento("Abriu o Gerenciador de tarefas");
    using tarefas_paginas::Depois;
    janela::limparPedido();
    const String guardada = janela::retomar("tarefas");  // a página em que estava
    barra::definirJanela(true);

    // "Ao ligar" e "Erros" só existem para o administrador, com o modo desenvolvedor ligado.
    Aba abas[5];
    int n = 0, atual = 0;
    for (Aba a : {Aba::Tarefas, Aba::Desempenho, Aba::AoLigar, Aba::Dispositivos, Aba::Erros})
        if ((a != Aba::AoLigar && a != Aba::Erros) || inicio::vale()) {
            if ((int)a == guardada.toInt()) atual = n;
            abas[n++] = a;
        }

    std::unique_ptr<tarefas_paginas::Pagina> p;
    bool nasAbas = false;
    auto desenhar = [&] {
        janela::limpar();
        p->desenhar();
        if (p->comAbas()) desenharAbas(abas, n, atual, nasAbas);
    };
    auto abrir = [&] {
        p.reset();  // só uma página na RAM
        switch (abas[atual]) {
            case Aba::Tarefas: p.reset(new Mapa(conta)); break;
            case Aba::Desempenho: p = tarefas_paginas::desempenho(); break;
            case Aba::AoLigar: p = tarefas_paginas::aoLigar(); break;
            case Aba::Dispositivos: p = tarefas_paginas::dispositivos(); break;
            case Aba::Erros: p = tarefas_paginas::erros(); break;
        }
        desenhar();
        if (nasAbas) p->foco(false);
    };
    auto focar = [&](bool noConteudo) {
        nasAbas = !noConteudo;
        p->foco(noConteudo);
        if (p->comAbas()) desenharAbas(abas, n, atual, nasAbas);
    };
    abrir();

    auto reler = [&] { p->reler(); return false; };
    // false = Minimizar, Fechar ou o bloqueio.
    auto irBarra = [&] {
        p->foco(false);
        if (p->comAbas()) desenharAbas(abas, n, atual, false);
        if (!janela::naBarra(reler)) return false;
        focar(true);
        return true;
    };
    for (;;) {
        Tecla k;
        int letra;
        {
            const janela::Atalhos letras(p->letras, tarefas_paginas::Pagina::MAX_LETRAS);
            if (!janela::esperar(k, reler)) break;
            letra = janela::letraApertada();
        }
        if (nasAbas && letra < 0) {
            const int antes = atual;
            if (k == Tecla::Esquerda) atual = max(0, atual - 1);
            else if (k == Tecla::Direita) atual = min(n - 1, atual + 1);
            else if (k == Tecla::Esc || k == Tecla::Del) break;
            else if (k == Tecla::Cima || k == Tecla::Tab) { if (!irBarra()) break; }
            else focar(true);
            if (atual != antes) abrir();
            continue;
        }
        if (nasAbas) focar(true);
        const Depois d = p->tecla(k, letra);
        if (sistema::bloqueioPendente() || d == Depois::Fechar) break;
        if (d == Depois::Abas) focar(false);
        else if (d == Depois::Barra) { if (!irBarra()) break; }
        else if (d == Depois::Redesenhar) desenhar();
    }
    barra::definirFoco({});
    barra::definirJanela(false);
    const bool minimizar = janela::pedido() == janela::Pedido::Minimizar;
    if (minimizar || sistema::bloqueioPendente()) {
        char r[32], qual[4];
        snprintf(r, sizeof(r), "%d %s", (int)(memoria::ler().livre / 1024), L("KB livres", "KB free", "KB libres"));
        snprintf(qual, sizeof(qual), "%d", (int)abas[atual]);
        janela::guardar("tarefas", qual, r);
    }
    if (sistema::bloqueioPendente()) return Saida::Bloquear;
    return minimizar ? Saida::Minimizar : Saida::Fechar;
}

}  // namespace app_tarefas

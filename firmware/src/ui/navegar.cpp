#include "navegar.h"

#include <Arduino.h>
#include "../core/apps.h"
#include "../core/idioma.h"
#include "../core/m5remote.h"
#include "../core/usb_modo.h"
#include "../core/registro.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "ajuda.h"
#include "app_configuracoes.h"
#include "aviso_mensagem.h"
#include "barra.h"
#include "captura.h"
#include "popup.h"
#include "status.h"
#include "tela_guardada.h"
#include "tela_notificacoes.h"

namespace navegar {

namespace {

using teclado::Evento;
using teclado::Filtro;
using teclado::Tecla;
using teclado::Tipo;

// O que abre por cima da tela atual, sem sair dela (feito no tick(), fora da tela).
enum class Aviso : uint8_t { Nenhum, Print, Ajuda, Status, Notificacoes };

bool g_liberado = false, g_tarefas = false, g_ocupado = false;
int g_pausado = 0;
Pedido g_pedido;
Aviso g_aviso = Aviso::Nenhum;

// O foco andou do Minimizar ou do Fechar (que são da janela) para o resto da barra (que é
// daqui). A janela continua achando que o foco está em g_zona.
bool g_naBarra = false;
barra::Item g_zona = barra::Item::Nenhum;
int g_pos = 0;

const char* L(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

bool ativo() { return g_liberado && !g_pausado; }

void pedir(Destino d, int item = -1, const char* app = "") {
    g_pedido = {};
    g_pedido.destino = d;
    g_pedido.item = item;
    strlcpy(g_pedido.app, app, sizeof(g_pedido.app));
    strlcpy(g_pedido.origem, barra::appNaTela(), sizeof(g_pedido.origem));
    g_naBarra = false;
    sistema::definirSaida(true);
}

Filtro pedirApp(const char* id) {
    if (!strcmp(barra::appNaTela(), id)) return Filtro::Engolir;  // já está nele
    pedir(Destino::App, -1, id);
    return Filtro::Parar;
}

Filtro pedirItem(int item) {
    pedir(Destino::Configuracoes, item);
    return Filtro::Parar;
}

Filtro avisar(Aviso a) {
    g_aviso = a;
    return Filtro::Engolir;
}

// --- A barra dentro das janelas ---------------------------------------------------------
// Fila: os itens da barra (barra::itens) e, no fim, o Minimizar e o Fechar da janela.

void focar(int pos) {
    barra::Foco f[barra::MAX_ITENS];
    const int n = barra::itens(f);
    g_pos = pos < 0 ? 0 : pos >= n ? n - 1 : pos;
    barra::definirFoco(f[g_pos]);
}

// Devolve o foco à janela, no botão em que ela acha que está.
void devolver() {
    g_naBarra = false;
    barra::Foco f;
    f.item = g_zona;
    barra::definirFoco(f);
}

Filtro abrirItem(const barra::Foco& f) {
    switch (f.item) {
        case barra::Item::Launcher: pedir(Destino::Launcher); return Filtro::Parar;
        case barra::Item::App: {
            char id[24];
            strlcpy(id, barra::aberto(f.indice), sizeof(id));
            if (strcmp(id, barra::appNaTela())) return pedirApp(id);
            devolver();  // o app que já está na tela
            return Filtro::Engolir;
        }
        case barra::Item::Notificacao: devolver(); return avisar(Aviso::Notificacoes);
        case barra::Item::Atualizacao: return pedirItem(configuracoes::ITEM_UPDATE);
        case barra::Item::Hora: devolver(); return avisar(Aviso::Status);
        default: return Filtro::Engolir;
    }
}

Tecla seta(const Evento& ev) {
    if (ev.ehEsc()) return Tecla::Esc;
    if (ev.tecla != Tecla::Caractere) return ev.tecla;
    switch (ev.c) {
        case ';': case ':': return Tecla::Cima;
        case '.': case '>': return Tecla::Baixo;
        case ',': case '<': return Tecla::Esquerda;
        case '/': case '?': return Tecla::Direita;
    }
    return Tecla::Caractere;
}

Filtro filtroBarra(Evento& ev) {
    if (!barra::emJanela() || ev.tipo != Tipo::Tecla) { g_naBarra = false; return Filtro::Passar; }
    const barra::Item agora = barra::foco().item;
    const Tecla t = seta(ev);
    const bool daJanela = agora == barra::Item::Minimizar || agora == barra::Item::Fechar;
    if (!g_naBarra || daJanela || agora == barra::Item::Nenhum) {
        g_naBarra = false;
        if (!daJanela) return Filtro::Passar;
        const bool fechar = agora == barra::Item::Fechar;
        const bool esquerda = !fechar && (t == Tecla::Esquerda || (t == Tecla::Tab && ev.shift));
        const bool direita = fechar && (t == Tecla::Direita || (t == Tecla::Tab && !ev.shift));
        if (!esquerda && !direita) return Filtro::Passar;
        g_zona = agora;
        g_naBarra = true;
        focar(esquerda ? 99 : 0);
        return Filtro::Engolir;
    }
    barra::Foco f[barra::MAX_ITENS];
    const int n = barra::itens(f);
    if (g_pos >= n) g_pos = n - 1;  // um item sumiu com o foco nele
    switch (t) {
        case Tecla::Esquerda: focar(g_pos - 1); return Filtro::Engolir;
        case Tecla::Tab:
            if (ev.shift) {
                if (g_pos > 0) { focar(g_pos - 1); return Filtro::Engolir; }
            } else if (g_pos + 1 < n) {
                focar(g_pos + 1);
                return Filtro::Engolir;
            }
            // Deu a volta: o foco sai da barra, para o conteúdo da janela.
            devolver();
            ev.shift = false;
            ev.tecla = g_zona == barra::Item::Fechar ? Tecla::Tab : Tecla::Baixo;
            return Filtro::Passar;
        case Tecla::Direita:
            if (g_pos + 1 < n) { focar(g_pos + 1); return Filtro::Engolir; }
            devolver();  // depois do último vem o Minimizar da janela
            if (g_zona == barra::Item::Minimizar) return Filtro::Engolir;
            ev.c = 0;
            ev.tecla = Tecla::Esquerda;  // do Fechar para o Minimizar
            return Filtro::Passar;
        case Tecla::Enter: return abrirItem(f[g_pos]);
        case Tecla::Cima: return Filtro::Engolir;
        default: devolver(); return Filtro::Passar;  // ↓, Esc e Del voltam à janela; letras, ao Terminal
    }
}

// --- Atalhos ------------------------------------------------------------------------------

// A tela atual cuida da própria ajuda: o Terminal (na linha de comando) e o controle do PC.
bool controlandoPc() {
    return m5remote::estado() == m5remote::Estado::Vendo || usb_modo::modo() == usb_modo::Modo::Entradas;
}
bool ajudaPropria() {
    return !strcmp(barra::appNaTela(), "terminal") || controlandoPc();
}

Filtro atalho(const Evento& ev) {
    const bool escrevendo = teclado::digitando();
    if (ev.tecla == Tecla::Espaco) return avisar(Aviso::Print);
    if (ev.c == 'l') { sistema::pedirBloqueio(); return Filtro::Engolir; }
    if (popup::aberto()) return Filtro::Passar;  // um pop-up espera a resposta: só o print e o bloqueio
    if (ev.tecla == Tecla::Tab) {
        if (g_tarefas) return Filtro::Passar;
        pedir(Destino::Tarefas);
        return Filtro::Parar;
    }
    if (ev.tecla == Tecla::Del) return pedirApp("tarefas");
    switch (ev.c) {
        case '.': case '>':  // numa caixa de texto, só com o Fn (o ▼)
            if (escrevendo && !ev.fn) return Filtro::Engolir;
            pedir(Destino::Area);
            return Filtro::Parar;
        case 'q':  // fecha o que está na tela, como o X da barra; na área de trabalho não faz nada
            if (!barra::emJanela()) return Filtro::Engolir;
            pedir(Destino::Area);
            g_pedido.fechar = true;
            return Filtro::Parar;
        case 's': return pedirApp("configuracoes");
        case 't': return pedirApp("terminal");
        case 'v': return pedirItem(configuracoes::ITEM_VOLUME);
        case 'w': return pedirItem(configuracoes::ITEM_WIFI);
        case 'b': return pedirItem(configuracoes::ITEM_BLUETOOTH);
        case 'n':  // com o aviso de uma mensagem na tela, vai direto para a conversa
            return aviso_mensagem::abrir() ? pedirApp("mensagens") : avisar(Aviso::Notificacoes);
        case 'i': return ajudaPropria() || g_ocupado ? Filtro::Passar : avisar(Aviso::Ajuda);
        case 'm': case 'x':  // só no controle do PC (ui/remote_controle, ui/app_remote)
            return controlandoPc() ? Filtro::Passar : Filtro::Engolir;
        case 'k':  // o idioma do teclado do PC, pelo cabo
            return usb_modo::modo() == usb_modo::Modo::Entradas ? Filtro::Passar : Filtro::Engolir;
    }
    return Filtro::Engolir;  // Opt + tecla é do sistema: a tela nunca recebe
}

Filtro filtro(Evento& ev) {
    registro::tecla(ev);
    if (!ativo()) return Filtro::Passar;
    if (ev.tipo == Tipo::Atalho) return atalho(ev);
    if (popup::aberto()) return Filtro::Passar;
    if (ev.tipo == Tipo::ToqueOpt) { pedir(Destino::Launcher); return Filtro::Parar; }
    if (ev.tipo == Tipo::Tecla && ev.tecla == Tecla::Tab && ev.alt) {
        if (g_tarefas) return Filtro::Passar;
        pedir(Destino::TrocaRapida);
        return Filtro::Parar;
    }
    return filtroBarra(ev);
}

// Com um pedido feito, a tela não recebe mais teclas. Um pop-up ainda responde (senão ficaria
// preso): a tela sai depois dele.
bool parado() { return g_pedido.destino != Destino::Nenhum && !popup::aberto(); }

void porCima(const char* titulo, const char* msg, popup::Categoria c) {
    if (!tela_guardada::guardar("sistema")) return;
    popup::mostrar(c, titulo, msg);
    tela_guardada::restaurar("sistema");
}

}  // namespace

void iniciar() { teclado::definirFiltro(filtro, parado); }

void liberar(bool sim) {
    g_liberado = sim;
    if (!sim) tomar();
}

void pausar(bool sim) {
    g_pausado += sim ? 1 : -1;
    if (g_pausado < 0) g_pausado = 0;
    if (sim) { tomar(); g_aviso = Aviso::Nenhum; }
}

void irParaApp(const char* id) { pedirApp(id); }

void irParaArea() { pedir(Destino::Area); }

bool pendente() { return g_pedido.destino != Destino::Nenhum; }

Destino destino() { return g_pedido.destino; }

Pedido tomar() {
    const Pedido p = g_pedido;
    g_pedido = {};
    sistema::definirSaida(false);
    return p;
}

bool fechando() { return g_pedido.fechar; }

void cliqueNaBarra(int x) {
    if (!ativo() || popup::aberto() || pendente()) return;
    const barra::Foco f = barra::itemEm(x);
    if (f.item == barra::Item::Nenhum) return;
    if (g_naBarra) devolver();
    if (f.item == barra::Item::Minimizar || f.item == barra::Item::Fechar) {
        if (!barra::emJanela()) return;
        pedir(Destino::Area);
        g_pedido.fechar = f.item == barra::Item::Fechar;
        return;
    }
    g_zona = barra::foco().item;
    g_naBarra = false;
    if (f.item == barra::Item::App && !strcmp(barra::aberto(f.indice), barra::appNaTela())) return;
    if (f.item == barra::Item::Notificacao) avisar(Aviso::Notificacoes);
    else if (f.item == barra::Item::Hora) avisar(Aviso::Status);
    else abrirItem(f);
}

void naVisaoDeTarefas(bool sim) { g_tarefas = sim; }

void verificar() {
    if (!ativo()) return;
    if (g_aviso == Aviso::Nenhum) {
        uint8_t pilha;
        if (!g_ocupado && !g_naBarra && !popup::aberto() && !pendente() && &pilha - pxTaskGetStackStart(nullptr) > 4000)
            aviso_mensagem::verificar();
        return;
    }
    // A ajuda e os avisos rodam por cima do que está aberto, na mesma pilha (a ajuda com o bloqueio
    // gasta uns 5,5 KB). No meio de algo fundo, como copiar pastas, eles esperam acabar.
    uint8_t aqui;
    if (&aqui - pxTaskGetStackStart(nullptr) < 6500) return;
    if (g_aviso == Aviso::Print) {  // vale até com um pop-up na tela
        g_aviso = Aviso::Nenhum;
        char nome[48];
        const bool ok = captura::salvar(nome, sizeof(nome));
        // A luz pisca: foi. Uma mensagem estragaria a tela de quem está usando.
        hal::brilho(0);
        delay(90);
        hal::brilho(sistema::brilho());
        Serial.printf("[print] %s\n", ok ? nome : "nao gravou");
        if (ok) registro::evento("Print da tela: %s", nome);
        else if (!popup::aberto())
            porCima(L("Print da tela", "Screenshot", "Captura de pantalla"),
                    L("Não foi possível gravar o print. Veja se há espaço no disco.",
                      "The screenshot could not be saved. Check the free space.",
                      "No se pudo guardar la captura. Revisa el espacio libre."), popup::Categoria::Erro);
        return;
    }
    if (g_ocupado || popup::aberto() || pendente()) { g_aviso = Aviso::Nenhum; return; }
    const Aviso a = g_aviso;
    g_aviso = Aviso::Nenhum;
    g_ocupado = true;
    if (a == Aviso::Ajuda) {
        if (tela_guardada::guardar("sistema")) {
            const char* id = barra::appNaTela();
            const int i = id[0] ? apps::procurar(id) : -1;
            registro::evento("Abriu a ajuda");
            if (i >= 0 && apps::app(i).lua) ajuda::doApp(id, apps::nome(i));
            else ajuda::doSistema();
            tela_guardada::restaurar("sistema");
        }
    } else if (a == Aviso::Status) {
        if (tela_guardada::guardar("sistema")) {
            const status::Saida s = status::abrir();
            tela_guardada::restaurar("sistema");
            if (s == status::Saida::Wifi) pedirItem(configuracoes::ITEM_WIFI);
            else if (s == status::Saida::Bluetooth) pedirItem(configuracoes::ITEM_BLUETOOTH);
            else if (s == status::Saida::Remote && strcmp(barra::appNaTela(), "remote")) pedirApp("remote");
        }
    } else if (a == Aviso::Notificacoes) {
        if (tela_guardada::guardar("sistema")) {
            tela_notificacoes::abrir();
            tela_guardada::restaurar("sistema");
        }
    }
    g_ocupado = false;
}

}  // namespace navegar

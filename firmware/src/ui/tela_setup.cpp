#include "tela_setup.h"

#include <Arduino.h>
#include <ctype.h>
#include <functional>
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/fusos.h"
#include "../core/idioma.h"
#include "../core/relogio.h"
#include "../core/sistema.h"
#include "../core/wifi.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "seletor.h"
#include "cores.h"
#include "campo.h"
#include "fundo.h"
#include "popup.h"
#include "texto.h"

namespace tela_setup {

namespace {

using idioma::T;
using idioma::tr;
using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

// --- Cores e medidas (seção 10, "Layout das telas do setup") ------------------------------
constexpr uint16_t BRANCO = 0xFFFF;
constexpr uint16_t TEXTO = 0x2104;     // #222222
constexpr uint16_t TEXTO_LISTA = 0x3186;  // #333333 (tela de idioma, 2026-12-19)
constexpr uint16_t BORDA = 0x83EF;     // #827E7E
constexpr uint16_t APAGADO = 0x83EF;   // texto de status ("Buscando redes…")
const Fundo FUNDO = Fundo::cor(BRANCO);

constexpr int LISTA_Y[3] = {59, 82, 105};
// Tela de idioma (imagem de referência de 2026-12-19): ícone 50x50 à esquerda, lista em
// Roboto 14 à direita, a partir de x = 101.
constexpr int LATERAL_X = 101;
constexpr int LATERAL_Y[3] = {28, 44, 60};

enum Resultado { VOLTAR = -1, FICAR = 0, AVANCAR = 1 };

// --- Dados reunidos pelo setup ------------------------------------------------------------
struct Dados {
    idioma::Lingua lingua = idioma::Lingua::En;
    bool wifiOk = false;
    char nome[24] = "";
    char senha[33] = "";
    int fuso = -1;
    char aparelho[24] = "";
};
Dados g;

// ==========================================================================================
// Componentes
// ==========================================================================================

void telaComIcone(const uint8_t* icone, int w, int h) {
    auto& t = hal::tela();
    t.fillScreen(BRANCO);
    // Ícone no espaço de 30x30 em (105, 17); o do aparelho (30x19) fica centrado nele.
    t.pushImage(105, 17 + (30 - h) / 2, w, h, (const lgfx::swap565_t*)icone);
}

bool ehCima(const teclado::Evento& ev) {
    return ev.tecla == Tecla::Cima || (ev.tecla == Tecla::Caractere && ev.c == ';');
}
bool ehBaixo(const teclado::Evento& ev) {
    return ev.tecla == Tecla::Baixo || (ev.tecla == Tecla::Caractere && ev.c == '.');
}
bool ehVoltar(const teclado::Evento& ev) { return ev.ehEsc() || ev.tecla == Tecla::Esquerda; }
// Nas listas do setup as setas, o Esc e o Del valem com ou sem o Fn (2026-12-19); só nas
// caixas de texto o Fn faz diferença.
bool ehEsquerda(const teclado::Evento& ev) {
    return ev.tecla == Tecla::Esquerda || (ev.tecla == Tecla::Caractere && ev.c == ',');
}
bool ehDireita(const teclado::Evento& ev) {
    return ev.tecla == Tecla::Direita || (ev.tecla == Tecla::Caractere && (ev.c == '/' || ev.c == '?'));
}
bool ehVoltarLista(const teclado::Evento& ev) {
    return ev.ehEsc() || ev.tecla == Tecla::Del || ehEsquerda(ev);
}

// Ajuda da tela atual (Opt + I); nullptr onde não houver.
std::function<void()> g_optI;

// Espera a próxima tecla normal, dando tick (e chamando 'enquanto' a cada volta).
template <typename F>
teclado::Evento esperarTecla(F enquanto) {
    for (;;) {
        sistema::tick();
        enquanto();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo == teclado::Tipo::Tecla) return ev;
            // Opt + I: a ajuda da tela, onde houver (telas de Wi-Fi).
            if (ev.tipo == teclado::Tipo::Atalho && (ev.c == 'i' || ev.c == 'I') && g_optI) g_optI();
        }
    }
}

// --- Lista com o triângulo marcador -------------------------------------------------------
constexpr int MAX_ITENS = 40;
struct Lista {
    char itens[MAX_ITENS][44];
    int n = 0;
    int foco = 0;
    int topo = 0;
    int selecionaveis = -1;  // -1 = todos; senão, só os primeiros N (o resto é status)
    bool lateral = false;    // layout da tela de idioma (ícone à esquerda)
    bool wifi = false;       // layout da lista de redes (Roboto 10, 4 linhas)
    bool semFoco = false;    // o foco está num botão (Pular): a lista fica sem seletor

    void limpar() { n = 0; foco = topo = 0; selecionaveis = -1; lateral = wifi = semFoco = false; }
    int linhas() const { return wifi ? 4 : 3; }
    void add(const char* s) {
        if (n < MAX_ITENS) strlcpy(itens[n++], s, sizeof(itens[0]));
    }
    int ultimoSelecionavel() const { return (selecionaveis < 0 ? n : selecionaveis) - 1; }
};
Lista g_lista;

// Corta o texto com "…" para caber em 'larg' px.
void cortarTexto(Fonte f, const char* in, char* out, size_t tam, int larg) {
    strlcpy(out, in, tam);
    if (texto::largura(f, out) <= larg) return;
    size_t n = strlen(out);
    while (n > 0) {
        do { n--; } while (n > 0 && ((uint8_t)out[n] & 0xC0) == 0x80);
        out[n] = 0;
        char tmp[64];
        snprintf(tmp, sizeof(tmp), "%s…", out);
        if (texto::largura(f, tmp) <= larg) { strlcpy(out, tmp, tam); return; }
    }
}

bool g_previa = false;  // prévia de teste: não grava redes

constexpr int WIFI_X = 101;
constexpr int WIFI_Y[4] = {46, 60, 74, 88};  // Roboto 12, 14 px entre as linhas

void desenharLista(Lista& l) {
    if (l.wifi) {
        hal::tela().fillRect(WIFI_X - seletor::RECUO, WIFI_Y[0], 240 - (WIFI_X - seletor::RECUO), 4 * 14 + 2, BRANCO);
        for (int v = 0; v < 4; v++) {
            int i = l.topo + v;
            if (i >= l.n) break;
            bool status = l.selecionaveis >= 0 && i >= l.selecionaveis;
            char buf[48];
            cortarTexto(Fonte::R12, l.itens[i], buf, sizeof(buf), 230 - WIFI_X);
            texto::desenhar(FUNDO, Fonte::R12, buf, WIFI_X, WIFI_Y[v], status ? APAGADO : TEXTO_LISTA);
            if (i == l.foco && !l.semFoco && !status) seletor::desenhar(WIFI_X, WIFI_Y[v], Fonte::R12, true, BRANCO);
        }
        return;
    }
    if (l.lateral) {
        hal::tela().fillRect(LATERAL_X - seletor::RECUO, LATERAL_Y[0], 240 - (LATERAL_X - seletor::RECUO),
                             3 * 16 + 4, BRANCO);
        for (int v = 0; v < 3; v++) {
            int i = l.topo + v;
            if (i >= l.n) break;
            texto::desenhar(FUNDO, Fonte::R14, l.itens[i], LATERAL_X, LATERAL_Y[v], TEXTO_LISTA);
            if (i == l.foco) seletor::desenhar(LATERAL_X, LATERAL_Y[v], Fonte::R14, true, BRANCO);
        }
        return;
    }
    hal::tela().fillRect(0, 50, 240, 85, BRANCO);
    // O bloco (seletor + textos) é centralizado pela largura do maior texto da lista.
    int maior = 0;
    for (int i = 0; i < l.n; i++) {
        int w = texto::largura(Fonte::R18, l.itens[i]);
        if (w > maior) maior = w;
    }
    const int xt = 120 - (seletor::RECUO + maior) / 2 + seletor::RECUO;
    for (int v = 0; v < 3; v++) {
        int i = l.topo + v;
        if (i >= l.n) break;
        int y = LISTA_Y[v];
        bool status = l.selecionaveis >= 0 && i >= l.selecionaveis;
        texto::desenhar(FUNDO, status ? Fonte::R14 : Fonte::R18, l.itens[i], xt, y + (status ? 3 : 0),
                        status ? APAGADO : TEXTO);
        if (i == l.foco) seletor::desenhar(xt, y, Fonte::R18, true, BRANCO);
    }
}

void focar(Lista& l, int novo) {
    if (novo < 0) novo = 0;
    if (novo > l.ultimoSelecionavel()) novo = l.ultimoSelecionavel();
    l.foco = novo;
    if (l.foco < l.topo) l.topo = l.foco;
    if (l.foco >= l.topo + l.linhas()) l.topo = l.foco - (l.linhas() - 1);
    desenharLista(l);
}

// --- Campo de texto com rótulo: ui/campo.h --------------------------------------------
using campo::Campo;
using campo::desenharCampo;
using campo::desenharConteudo;
using campo::editar;
using campo::piscar;

// Texto pequeno centralizado, quebrando em até 2 linhas se não couber.
void desenharDica(const char* txt, int y) {
    hal::tela().fillRect(0, y, 240, 31, BRANCO);
    if (texto::largura(Fonte::R12, txt) <= 230) {
        texto::desenhar(FUNDO, Fonte::R12, txt, 120, y, TEXTO, Alinha::Centro);
        return;
    }
    // Quebra no espaço mais perto do meio.
    char a[96];
    strlcpy(a, txt, sizeof(a));
    int meio = strlen(a) / 2, corte = -1;
    for (int d = 0; d <= meio && corte < 0; d++) {
        if (a[meio + d] == ' ') corte = meio + d;
        else if (meio - d >= 0 && a[meio - d] == ' ') corte = meio - d;
    }
    if (corte < 0) { texto::desenhar(FUNDO, Fonte::R12, a, 120, y, TEXTO, Alinha::Centro); return; }
    a[corte] = 0;
    texto::desenhar(FUNDO, Fonte::R12, a, 120, y, TEXTO, Alinha::Centro);
    texto::desenhar(FUNDO, Fonte::R12, a + corte + 1, 120, y + 15, TEXTO, Alinha::Centro);
}

void status(const char* txt, int y) {
    hal::tela().fillRect(0, y, 240, 16, BRANCO);
    if (txt) texto::desenhar(FUNDO, Fonte::R12, txt, 120, y, APAGADO, Alinha::Centro);
}

// Conecta mostrando "Conectando…" e espera o resultado.
bool conectarComStatus(const char* ssid, const char* senha, int yStatus) {
    status(tr(T::Conectando), yStatus);
    wifi::conectar(ssid, senha);
    while (wifi::estado() == wifi::Estado::Conectando) {
        sistema::tick();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {}
    }
    status(nullptr, yStatus);
    return wifi::estado() == wifi::Estado::Conectado;
}

// ==========================================================================================
// Passos
// ==========================================================================================

// --- 1. Idioma ----------------------------------------------------------------------------
Resultado passoIdioma() {
    auto& t = hal::tela();
    t.fillScreen(BRANCO);
    t.pushImage(17, 43, 50, 50, (const lgfx::swap565_t*)icone_idioma);
    Lista& l = g_lista;
    l.limpar();
    l.lateral = true;
    l.add("English");
    l.add("Português");
    l.add("Español");
    // Mesma ordem do enum Lingua seria Pt, En, Es; a lista mostra English primeiro.
    const idioma::Lingua ordem[3] = {idioma::Lingua::En, idioma::Lingua::Pt, idioma::Lingua::Es};
    for (int i = 0; i < 3; i++) if (ordem[i] == g.lingua) l.foco = i;
    desenharLista(l);
    for (;;) {
        teclado::Evento ev = esperarTecla([] {});
        if (ehCima(ev)) focar(l, l.foco - 1);
        else if (ehBaixo(ev)) focar(l, l.foco + 1);
        else if (ev.tecla == Tecla::Enter) {
            g.lingua = ordem[l.foco];
            idioma::definir(g.lingua);
            return AVANCAR;
        }
    }
}

// --- 1b. Boas-vindas (2026-12-19) ---------------------------------------------------------
// "Bem-Vindo" (Roboto 22, cor padrão #008EB5) e "auriumOS" (Poppins Medium 12, #999999)
// no idioma escolhido, centralizados. Fade-in de 0,8 s, 3 s parada e fade-out de 0,8 s.
// Sem framebuffer, o fade redesenha os textos com a cor indo do branco até a cor final.
uint16_t misturar(uint16_t de, uint16_t para, int k, int n) {
    int r0 = de >> 11, g0 = (de >> 5) & 63, b0 = de & 31;
    int r1 = para >> 11, g1 = (para >> 5) & 63, b1 = para & 31;
    int r = r0 + (r1 - r0) * k / n, g_ = g0 + (g1 - g0) * k / n, b = b0 + (b1 - b0) * k / n;
    return (uint16_t)((r << 11) | (g_ << 5) | b);
}

void esperarMs(uint32_t ms) {
    uint32_t t0 = millis();
    while (millis() - t0 < ms) { sistema::tick(); delay(5); }
}

void boasVindas() {
    constexpr uint16_t COR_TITULO = 0x0476;  // #008EB5
    constexpr uint16_t COR_MARCA = 0x9CD3;   // #999999
    constexpr int PASSOS = 16;               // 16 x 50 ms = 0,8 s
    const char* titulo = idioma::atual() == idioma::Lingua::Pt   ? "Bem-Vindo"
                         : idioma::atual() == idioma::Lingua::Es ? "Bienvenido"
                                                                 : "Welcome";
    hal::tela().fillScreen(BRANCO);
    auto quadro = [&](int k) {
        texto::desenhar(FUNDO, Fonte::R22, titulo, 120, 47, misturar(BRANCO, COR_TITULO, k, PASSOS), Alinha::Centro);
        texto::desenhar(FUNDO, Fonte::P12, "auriumOS", 120, 70, misturar(BRANCO, COR_MARCA, k, PASSOS), Alinha::Centro);
    };
    for (int k = 1; k <= PASSOS; k++) { quadro(k); esperarMs(50); }
    esperarMs(3000);
    for (int k = PASSOS - 1; k >= 0; k--) { quadro(k); esperarMs(50); }
    teclado::Evento ev;
    while (teclado::proximo(ev)) {}  // teclas apertadas durante a animação não valem
}

// --- Wi-Fi: partes comuns das duas telas (imagens de referência de 2026-12-19) ------------
// Ícone do SVG (50x39) à esquerda, título "Rede Wi-Fi" em Roboto Medium 12 (#000), o botão
// de informação (i.svg, 12x12) no canto superior direito e um botão no canto inferior
// direito (Pular ou Voltar) em Roboto Medium 8, na cor padrão, a 10 px das bordas.
// O que está em foco ganha o seletor antes dele. O Tab passa pelos botões.
constexpr int INFO_X = 218, INFO_Y = 10, INFO_TAM = 12;

const char* tituloWifi() {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return "Rede Wi-Fi";
        case idioma::Lingua::Es: return "Red Wi-Fi";
        default: return "Wi-Fi network";
    }
}

void telaWifi() {
    auto& t = hal::tela();
    t.fillScreen(BRANCO);
    t.pushImage(16, 48, 50, 39, (const lgfx::swap565_t*)icone_wifi);
    t.pushImage(INFO_X, INFO_Y, INFO_TAM, INFO_TAM, (const lgfx::swap565_t*)icone_info);
    texto::desenhar(FUNDO, Fonte::M12, tituloWifi(), 92, 27, 0x0000);
}

void focoInfo(bool focado) { seletor::desenharEm(INFO_X, INFO_Y + INFO_TAM / 2, focado, BRANCO); }

// Sublinha a primeira letra de um botão em Roboto Medium 12 (a do atalho, seção 5).
void sublinharInicial(const char* rotulo, int x, int yTopo, uint16_t c) {
    char letra[3] = {rotulo[0], 0, 0};
    if (((uint8_t)letra[0] & 0xE0) == 0xC0) letra[1] = rotulo[1];  // letra acentuada (2 bytes)
    hal::tela().drawFastHLine(x, yTopo + 13, texto::largura(Fonte::M12, letra), c);
}

void botaoWifi(idioma::T rotulo, bool focado) {
    hal::tela().fillRect(140, 108, 100, 27, BRANCO);
    // Topo em y = 113: a linha de base (sem letras com perna) fica em y = 125.
    texto::Caixa cx = texto::desenhar(FUNDO, Fonte::M12, tr(rotulo), 230, 113, seletor::cor(), Alinha::Direita);
    // Só o Pular tem atalho (a letra sublinhada); o Voltar não, como o Esc já volta.
    if (rotulo == idioma::T::Pular) sublinharInicial(tr(rotulo), cx.x, 113, seletor::cor());
    if (focado) seletor::desenhar(cx.x, 113, Fonte::M12, true, BRANCO);
}

// Pop-up de ajuda das telas de Wi-Fi (botão i ou Opt + I).
void ajudaWifi() {
    const char* titulo;
    const char* msg;
    switch (idioma::atual()) {
        case idioma::Lingua::Pt:
            titulo = "Como conectar";
            msg = "Escolha a sua rede: use ; para subir e . para descer, e aperte Enter no nome dela. "
                  "Depois, digite a senha e aperte Enter (ou v\u00e1 at\u00e9 o Ok).\n"
                  "O Tab passa pelos bot\u00f5es. Na lista: Pular, Informa\u00e7\u00e3o e de volta \u00e0 lista. "
                  "Na senha: Ok, Voltar e Informa\u00e7\u00e3o.\n"
                  "Fn: um toque trava as fun\u00e7\u00f5es do Fn, como as setas (Fn + ; , . /); outro toque "
                  "destrava. Nas caixas de texto, use o Fn para as setas.\n"
                  "Aa: segure o Aa junto com a letra para escrever em mai\u00fascula.\n"
                  "Opt + I abre esta ajuda a qualquer momento.";
            break;
        case idioma::Lingua::Es:
            titulo = "C\u00f3mo conectarse";
            msg = "Elige tu red: pulsa ; para subir y . para bajar, y pulsa Enter en su nombre. "
                  "Despu\u00e9s, escribe la contrase\u00f1a y pulsa Enter (o ve hasta Ok).\n"
                  "El Tab pasa por los botones. En la lista: Omitir, Informaci\u00f3n y de vuelta a la lista. "
                  "En la contrase\u00f1a: Ok, Volver e Informaci\u00f3n.\n"
                  "Fn: un toque bloquea las funciones del Fn, como las flechas (Fn + ; , . /); otro toque "
                  "las desbloquea. En los cuadros de texto, usa el Fn para las flechas.\n"
                  "Aa: mant\u00e9n pulsado Aa junto con la letra para escribir en may\u00fascula.\n"
                  "Opt + I abre esta ayuda en cualquier momento.";
            break;
        default:
            titulo = "How to connect";
            msg = "Choose your network: press ; to go up and . to go down, then press Enter on its name. "
                  "Next, type the password and press Enter (or go to Ok).\n"
                  "Tab moves through the buttons. In the list: Skip, Information and back to the list. "
                  "In the password: Ok, Back and Information.\n"
                  "Fn: one tap locks the Fn functions, like the arrows (Fn + ; , . /); another tap "
                  "unlocks them. In text boxes, use Fn for the arrows.\n"
                  "Aa: hold Aa together with a letter to type it in capitals.\n"
                  "Opt + I opens this help at any time.";
            break;
    }
    popup::mostrar(popup::Categoria::Info, titulo, msg);
}

// --- 3. Wi-Fi: senha ----------------------------------------------------------------------
// Nome da rede em Roboto 10 (#333), a caixa 99x22 em x 101, y 65 (borda na cor padrão,
// texto em Roboto 10) e o botão Ok à direita dela. Tab: caixa → Ok → Voltar → i → caixa.
// Enter na caixa ou no Ok conecta; no Voltar, volta; no i, abre a ajuda. Fn + ← leva ao
// Voltar e Esc volta direto para a lista.
Resultado passoSenhaWifi(const char* ssid) {
    enum class Foco { Caixa, Ok, Voltar, Info };
    constexpr int OK_X = 210, OK_Y = 68;  // Ok em Roboto Medium 12, centrado na altura da caixa
    char nome[48];
    cortarTexto(Fonte::R12, ssid, nome, sizeof(nome), 230 - WIFI_X);
    Campo c;
    c.mascara = true;
    c.max = 63;
    c.xFixo = WIFI_X;
    c.y = 65;
    c.largura = 99;   // até x = 199; o seletor do Ok cabe entre a caixa e o Ok
    c.altura = 22;
    c.fonte = Fonte::R12;
    c.corTexto = TEXTO_LISTA;
    Foco foco = Foco::Caixa;
    auto desenharFocos = [&] {
        hal::tela().fillRect(OK_X - seletor::RECUO, OK_Y, 30, 15, BRANCO);
        texto::desenhar(FUNDO, Fonte::M12, tr(T::Ok), OK_X, OK_Y, seletor::cor());
        sublinharInicial(tr(T::Ok), OK_X, OK_Y, seletor::cor());
        if (foco == Foco::Ok) seletor::desenhar(OK_X, OK_Y, Fonte::M12, true, BRANCO);
        botaoWifi(idioma::T::Voltar, foco == Foco::Voltar);
        focoInfo(foco == Foco::Info);
        const bool ativo = foco == Foco::Caixa;
        if (c.ativo != ativo) {
            c.ativo = ativo;
            c.revelando = false;
            desenharConteudo(c);
        }
    };
    auto redesenhar = [&] {
        telaWifi();
        texto::desenhar(FUNDO, Fonte::R12, nome, WIFI_X, 46, TEXTO_LISTA);
        c.ativo = foco == Foco::Caixa;
        desenharCampo(c);
        desenharFocos();
    };
    g_optI = [&] { ajudaWifi(); redesenhar(); };
    redesenhar();
    for (;;) {
        teclado::Evento ev = esperarTecla([&] { piscar(c); });
        if (ev.ehEsc()) { c.limpar(); g_optI = nullptr; return VOLTAR; }
        if (ev.tecla == Tecla::Tab) {
            foco = foco == Foco::Caixa ? Foco::Ok : foco == Foco::Ok ? Foco::Voltar
                 : foco == Foco::Voltar ? Foco::Info : Foco::Caixa;
            desenharFocos();
            continue;
        }
        const bool conectar = ev.tecla == Tecla::Enter && (foco == Foco::Caixa || foco == Foco::Ok);
        if (ev.tecla == Tecla::Enter && foco == Foco::Voltar) { c.limpar(); g_optI = nullptr; return VOLTAR; }
        if (ev.tecla == Tecla::Enter && foco == Foco::Info) { ajudaWifi(); redesenhar(); continue; }
        if (conectar) {
            if (c.tam == 0) continue;
            c.ativo = false;
            c.revelando = false;
            desenharConteudo(c);
            bool ok = conectarComStatus(ssid, c.buf, 93);
            if (ok) {
                if (!g_previa) wifi::salvarRede(ssid, c.buf);
                c.limpar();
                g.wifiOk = true;
                g_optI = nullptr;
                return AVANCAR;
            }
            c.limpar();
            popup::mostrar(popup::Categoria::Erro, tr(T::NaoConectou), tr(T::ConfiraSenhaWifi));
            foco = Foco::Caixa;
            redesenhar();
            continue;
        }
        if (foco != Foco::Caixa) {
            // Num botão: → ou qualquer tecla de digitação volta para a caixa (e vale nela).
            if (ev.tecla == Tecla::Direita || ev.tecla == Tecla::Caractere || ev.tecla == Tecla::Del ||
                ev.tecla == Tecla::Espaco) {
                foco = Foco::Caixa;
                desenharFocos();
                if (ev.tecla != Tecla::Direita) editar(c, ev);
            }
            continue;
        }
        if (ev.tecla == Tecla::Esquerda) {  // Fn + ←: o Voltar
            foco = Foco::Voltar;
            desenharFocos();
            continue;
        }
        editar(c, ev);
    }
}

// --- 2. Wi-Fi: escolher a rede ------------------------------------------------------------
// Lista em Roboto 10 (#333), 4 linhas a partir de x 101. "Pular" é um botão no canto e o
// "i" abre a ajuda. Tab: lista → Pular → i → lista. → (ou / e ?, sem o Fn) leva ao Pular;
// ← ou ↑ voltam para a lista.
void montarListaWifi(bool buscando) {
    Lista& l = g_lista;
    const bool semFoco = l.semFoco;
    l.limpar();
    l.wifi = true;
    for (int i = 0; i < wifi::quantidadeRedes(); i++) l.add(wifi::rede(i).ssid);
    if (buscando) {
        l.selecionaveis = l.n;
        l.add(tr(T::BuscandoRedes));
    }
    l.semFoco = semFoco;
}

Resultado passoWifi() {
    enum class Foco { Lista, Pular, Info };
    Lista& l = g_lista;
    if (wifi::quantidadeRedes() == 0) wifi::iniciarBusca();
    bool buscando = wifi::buscando();
    // Sem nenhuma rede para escolher, o foco começa no Pular.
    Foco foco = wifi::quantidadeRedes() > 0 ? Foco::Lista : Foco::Pular;
    auto mostrarFoco = [&] {
        l.semFoco = foco != Foco::Lista;
        desenharLista(l);
        botaoWifi(idioma::T::Pular, foco == Foco::Pular);
        focoInfo(foco == Foco::Info);
    };
    auto redesenhar = [&] {
        telaWifi();
        mostrarFoco();
    };
    g_optI = [&] { ajudaWifi(); redesenhar(); };
    l.semFoco = false;
    montarListaWifi(buscando);
    redesenhar();
    auto sair = [&](Resultado r) { g_optI = nullptr; return r; };
    for (;;) {
        teclado::Evento ev = esperarTecla([&] {
            if (buscando && !wifi::buscando()) {  // a busca terminou: mostra as redes
                buscando = false;
                montarListaWifi(false);
                if (wifi::quantidadeRedes() > 0 && foco == Foco::Pular) foco = Foco::Lista;  // vai para a primeira
                l.foco = 0;
                l.topo = 0;
                mostrarFoco();
            }
        });
        const bool temRedes = wifi::quantidadeRedes() > 0;
        if (ev.tecla == Tecla::Tab) {
            foco = foco == Foco::Lista ? Foco::Pular : foco == Foco::Pular ? Foco::Info
                 : (temRedes ? Foco::Lista : Foco::Pular);
            mostrarFoco();
            continue;
        }
        // A primeira letra do Pular (P, S de Skip, O de Omitir) pula: aqui não se digita nada.
        if (ev.tecla == Tecla::Caractere && tolower((uint8_t)ev.c) == tolower((uint8_t)tr(T::Pular)[0])) {
            g.wifiOk = false;
            wifi::desligar();
            return sair(AVANCAR);
        }
        if (foco == Foco::Info) {
            if (ev.tecla == Tecla::Enter) { ajudaWifi(); redesenhar(); }
            else if (ev.ehEsc() || ev.tecla == Tecla::Del) return sair(VOLTAR);
            else if (ehEsquerda(ev) || ehBaixo(ev)) { foco = Foco::Pular; mostrarFoco(); }
            continue;
        }
        if (foco == Foco::Pular) {
            if (ev.tecla == Tecla::Enter) {
                g.wifiOk = false;
                wifi::desligar();
                return sair(AVANCAR);
            }
            if ((ehEsquerda(ev) || ehCima(ev)) && temRedes) { foco = Foco::Lista; mostrarFoco(); }
            else if (ev.ehEsc() || ev.tecla == Tecla::Del) return sair(VOLTAR);
            continue;
        }
        if (ehDireita(ev)) { foco = Foco::Pular; mostrarFoco(); continue; }
        if (ehVoltarLista(ev)) return sair(VOLTAR);
        if (ehCima(ev)) focar(l, l.foco - 1);
        else if (ehBaixo(ev)) focar(l, l.foco + 1);
        else if (ev.tecla == Tecla::Enter && temRedes && l.foco < wifi::quantidadeRedes()) {
            const wifi::Rede r = wifi::rede(l.foco);
            const int focoLista = l.foco;
            if (r.aberta) {
                if (conectarComStatus(r.ssid, nullptr, 100)) {
                    if (!g_previa) wifi::salvarRede(r.ssid, "");
                    g.wifiOk = true;
                    return sair(AVANCAR);
                }
                popup::mostrar(popup::Categoria::Erro, tr(T::NaoConectou), r.ssid);
            } else if (passoSenhaWifi(r.ssid) == AVANCAR) {
                return sair(AVANCAR);
            }
            g_optI = [&] { ajudaWifi(); redesenhar(); };  // a tela de senha trocou a ajuda
            buscando = wifi::buscando();
            montarListaWifi(buscando);
            l.foco = focoLista < l.n ? focoLista : 0;
            if (l.foco < l.topo || l.foco >= l.topo + l.linhas()) l.topo = l.foco;
            foco = Foco::Lista;
            redesenhar();
        }
    }
}

// --- Telas de digitação de um campo (nome do usuário, nome do equipamento) ----------------
Resultado passoTexto(const uint8_t* icone, int iw, int ih, char* destino, int max) {
    telaComIcone(icone, iw, ih);
    Campo c;
    c.rotulo = tr(T::Nome);
    c.max = max;
    strlcpy(c.buf, destino, sizeof(c.buf));
    c.tam = strlen(c.buf);
    desenharCampo(c);
    for (;;) {
        teclado::Evento ev = esperarTecla([&] { piscar(c); });
        if (ev.ehEsc()) {
            strlcpy(destino, c.buf, max + 1);
            return VOLTAR;
        }
        if (ev.tecla == Tecla::Enter) {
            if (c.tam == 0) continue;  // vazio: o Enter não faz nada
            strlcpy(destino, c.buf, max + 1);
            return AVANCAR;
        }
        editar(c, ev);
    }
}

// --- 4. Criar a senha ---------------------------------------------------------------------
Resultado passoSenha() {
    auto desenhar = [](Campo& c) {
        telaComIcone(icone_chave, 30, 30);
        desenharCampo(c);
        desenharDica(tr(T::SenhaRecomendada), 104);
    };
    Campo c;
    c.mascara = true;
    c.max = 32;
    c.rotulo = tr(T::Senha);
    char primeira[33] = "";
    bool repetindo = false;
    desenhar(c);
    for (;;) {
        teclado::Evento ev = esperarTecla([&] { piscar(c); });
        if (ev.ehEsc()) {
            if (!repetindo) { c.limpar(); return VOLTAR; }
            // Esc na segunda vez volta para a primeira, com o campo vazio.
            repetindo = false;
            c.limpar();
            c.rotulo = tr(T::Senha);
            desenhar(c);
            continue;
        }
        if (ev.tecla == Tecla::Enter) {
            if (!repetindo && c.tam == 0) {
                popup::Escolha e = popup::mostrar(popup::Categoria::Decisao, tr(T::ContinuarSemSenha),
                                                  tr(T::QualquerPessoa));
                if (e == popup::Escolha::Sim) {
                    g.senha[0] = 0;
                    return AVANCAR;
                }
                desenhar(c);
                continue;
            }
            if (!repetindo) {
                strlcpy(primeira, c.buf, sizeof(primeira));
                c.limpar();
                repetindo = true;
                c.rotulo = tr(T::Repetir);  // o conjunto é centralizado de novo
                desenhar(c);
                continue;
            }
            bool iguais = strcmp(primeira, c.buf) == 0;
            if (iguais) strlcpy(g.senha, primeira, sizeof(g.senha));
            memset(primeira, 0, sizeof(primeira));
            c.limpar();
            if (iguais) return AVANCAR;
            popup::mostrar(popup::Categoria::Erro, tr(T::SenhasNaoConferem), "");
            repetindo = false;
            c.rotulo = tr(T::Senha);
            desenhar(c);
            continue;
        }
        editar(c, ev);
    }
}

// --- 5. Fuso horário ----------------------------------------------------------------------
char dobrar(const char*& p) {  // próxima letra minúscula e sem acento
    unsigned c = (uint8_t)*p;
    if (!c) return 0;
    p++;
    if (c >= 0xC0 && ((uint8_t)*p & 0xC0) == 0x80) {
        c = ((c & 0x1F) << 6) | ((uint8_t)*p++ & 0x3F);
        static const char* const MAPA = "aaaaaaaceeeeiiiidnooooo_ouuuuyts"
                                        "aaaaaaaceeeeiiiidnooooo_ouuuuyty";
        return (c >= 0xC0 && c <= 0xFF) ? MAPA[c - 0xC0] : '?';
    }
    return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c;
}

Resultado passoFuso() {
    telaComIcone(icone_planeta, 30, 30);
    Lista& l = g_lista;
    l.limpar();
    char rot[44];
    for (int i = 0; i < fusos::quantidade(); i++) {
        fusos::rotulo(i, rot, sizeof(rot));
        l.add(rot);
    }
    // Sugestão pelo idioma: Português → Brasília, Español → Madrid, English → Londres.
    if (g.fuso < 0) {
        const char* zona = g.lingua == idioma::Lingua::Pt ? "America/Sao_Paulo"
                           : g.lingua == idioma::Lingua::Es ? "Europe/Madrid" : "Europe/London";
        g.fuso = fusos::procurar(zona);
    }
    focar(l, g.fuso);
    for (;;) {
        teclado::Evento ev = esperarTecla([] {});
        if (ehVoltarLista(ev)) return VOLTAR;
        if (ehCima(ev)) focar(l, l.foco - 1);
        else if (ehBaixo(ev)) focar(l, l.foco + 1);
        else if (ev.tecla == Tecla::Enter) {
            g.fuso = l.foco;
            fusos::aplicar(g.fuso);
            return AVANCAR;
        } else if (ev.tecla == Tecla::Caractere) {
            // Uma letra pula para a primeira cidade com essa letra (a lista é longa).
            const char* q = &ev.c;
            char letra = dobrar(q);
            if (letra < 'a' || letra > 'z') continue;
            const int lng = (int)idioma::atual();
            for (int i = 0; i < fusos::quantidade(); i++) {
                const char* cidade = fusos::fuso(i).cidade[lng];
                if (dobrar(cidade) == letra) { focar(l, i); break; }
            }
        }
    }
}

// --- 5b. Data e hora (só sem Wi-Fi) -------------------------------------------------------
bool dataEmIngles() { return g.lingua == idioma::Lingua::En; }

void formatarData(const char* d, char* out) {  // "18122026" -> "18/12/2026"
    int j = 0;
    for (int i = 0; d[i]; i++) {
        if (i == 2 || i == 4) out[j++] = '/';
        out[j++] = d[i];
    }
    out[j] = 0;
}

void formatarHora(const char* d, char* out) {  // "1652" -> "16:52"
    int j = 0;
    for (int i = 0; d[i]; i++) {
        if (i == 2) out[j++] = ':';
        out[j++] = d[i];
    }
    out[j] = 0;
}

// Data e hora da compilação do firmware, para a pessoa só corrigir.
void preencherCompilacao(Campo& data, Campo& hora) {
    static const char* const MESES = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char mesTxt[4] = {__DATE__[0], __DATE__[1], __DATE__[2], 0};
    int mes = (strstr(MESES, mesTxt) - MESES) / 3 + 1;
    int dia = atoi(__DATE__ + 4), ano = atoi(__DATE__ + 7);
    int hh = atoi(__TIME__), mm = atoi(__TIME__ + 3);
    if (dataEmIngles()) snprintf(data.buf, sizeof(data.buf), "%02d%02d%04d", mes, dia, ano);
    else snprintf(data.buf, sizeof(data.buf), "%02d%02d%04d", dia, mes, ano);
    snprintf(hora.buf, sizeof(hora.buf), "%02d%02d", hh, mm);
    data.tam = 8;
    hora.tam = 4;
}

Resultado passoDataHora() {
    Campo data, hora;
    data.rotulo = tr(T::Data);
    hora.rotulo = tr(T::Hora);
    data.soNumeros = hora.soNumeros = true;
    data.max = 8;
    hora.max = 4;
    data.formatar = formatarData;
    hora.formatar = formatarHora;
    data.y = 55;
    hora.y = 95;
    // As duas linhas alinhadas pelo rótulo mais largo.
    int wr = max(texto::largura(Fonte::R18, data.rotulo), texto::largura(Fonte::R18, hora.rotulo));
    data.larguraRotulo = hora.larguraRotulo = wr;
    preencherCompilacao(data, hora);

    auto desenhar = [&](int ativo) {
        telaComIcone(icone_planeta, 30, 30);
        hal::tela().fillRect(105, 17, 30, 30, BRANCO);  // o ícone sobe para dar espaço
        hal::tela().pushImage(105, 12, 30, 30, (const lgfx::swap565_t*)icone_planeta);
        data.ativo = ativo == 0;
        hora.ativo = ativo == 1;
        desenharCampo(data);
        desenharCampo(hora);
    };
    int ativo = 0;
    desenhar(ativo);
    for (;;) {
        Campo& c = ativo == 0 ? data : hora;
        teclado::Evento ev = esperarTecla([&] { piscar(c); });
        if (ev.ehEsc()) return VOLTAR;
        if (ev.tecla == Tecla::Enter) {
            if (ativo == 0) {
                ativo = 1;
                data.ativo = false; desenharConteudo(data);
                hora.ativo = true; desenharConteudo(hora);
                continue;
            }
            // Confere: a data existe e a hora está entre 00:00 e 23:59.
            int a = 0, b = 0, ano = 0, hh = -1, mm = -1;
            bool dataCompleta = data.tam == 8, horaCompleta = hora.tam == 4;
            if (dataCompleta) {
                a = (data.buf[0] - '0') * 10 + (data.buf[1] - '0');
                b = (data.buf[2] - '0') * 10 + (data.buf[3] - '0');
                ano = atoi(data.buf + 4);
            }
            if (horaCompleta) {
                hh = (hora.buf[0] - '0') * 10 + (hora.buf[1] - '0');
                mm = (hora.buf[2] - '0') * 10 + (hora.buf[3] - '0');
            }
            int dia = dataEmIngles() ? b : a, mes = dataEmIngles() ? a : b;
            bool horaOk = horaCompleta && hh <= 23 && mm <= 59;
            if (dataCompleta && horaOk && relogio::acertar(ano, mes, dia, hh, mm)) return AVANCAR;
            popup::mostrar(popup::Categoria::Erro, tr(T::DataInvalida), tr(T::ConfiraDataHora));
            // O cursor fica no campo errado.
            int dataOk = dataCompleta && relogio::acertar(ano, mes, dia, 0, 0);
            ativo = dataOk ? 1 : 0;
            desenhar(ativo);
            continue;
        }
        editar(c, ev);
    }
}

// ==========================================================================================

enum class Passo { Idioma, Wifi, Nome, Senha, Fuso, DataHora, Aparelho, Fim };

}  // namespace

int executar() {
    Serial.println("[setup] primeira inicializacao");
    g = Dados();
    g.lingua = idioma::Lingua::En;  // a tela 1 abre com o foco em English
    idioma::definir(g.lingua);

    Passo p = Passo::Idioma;
    while (p != Passo::Fim) {
        Resultado r = FICAR;
        switch (p) {
            case Passo::Idioma:
                r = passoIdioma();
                boasVindas();
                p = Passo::Wifi;
                break;
            case Passo::Wifi:
                r = passoWifi();
                p = r == VOLTAR ? Passo::Idioma : Passo::Nome;
                break;
            case Passo::Nome:
                r = passoTexto(icone_usuario, 30, 30, g.nome, 20);
                p = r == VOLTAR ? Passo::Wifi : Passo::Senha;
                break;
            case Passo::Senha:
                r = passoSenha();
                p = r == VOLTAR ? Passo::Nome : Passo::Fuso;
                break;
            case Passo::Fuso:
                r = passoFuso();
                // Sem Wi-Fi, a pessoa digita a data e a hora numa tela a mais.
                p = r == VOLTAR ? Passo::Senha : (g.wifiOk ? Passo::Aparelho : Passo::DataHora);
                break;
            case Passo::DataHora:
                r = passoDataHora();
                p = r == VOLTAR ? Passo::Fuso : Passo::Aparelho;
                break;
            case Passo::Aparelho:
                r = passoTexto(icone_aparelho, 30, 19, g.aparelho, 20);
                p = r == VOLTAR ? (g.wifiOk ? Passo::Fuso : Passo::DataHora) : Passo::Fim;
                break;
            default: break;
        }
        Serial.printf("[setup] passo -> %d\n", (int)p);
    }

    // Passo 7 (downloads): em aberto no CLAUDE.md; pulado por enquanto.
    // Grava tudo e cria a conta de administrador.
    config::Aparelho& ap = config::aparelho();
    ap.idioma = g.lingua;
    strlcpy(ap.fuso, fusos::fuso(g.fuso).zona, sizeof(ap.fuso));
    strlcpy(ap.nome, g.aparelho, sizeof(ap.nome));
    config::salvar();
    int conta = contas::criar(g.nome, g.senha, true);
    memset(g.senha, 0, sizeof(g.senha));
    if (conta >= 0) {
        config::Conta prefs;
        prefs.idioma = g.lingua;
        config::gravarConta(contas::conta(conta).id, prefs);
    }
    Serial.printf("[setup] pronto: conta %d, idioma %s, fuso %s, wifi %s\n", conta, config::codigo(g.lingua),
                  ap.fuso, g.wifiOk ? "conectado" : "pulado");
    return conta;
}

RTC_NOINIT_ATTR int g_previaPedida;

void previaIdioma() {
    const idioma::Lingua antes = idioma::atual();
    const idioma::Lingua escolhida = g.lingua;
    passoIdioma();
    boasVindas();
    Serial.printf("[previa] idioma escolhido na tela: %d (nada foi gravado)\n", (int)g.lingua);
    g.lingua = escolhida;
    idioma::definir(antes);
}

void previaWifi() {
    g_previa = true;
    Resultado r = passoWifi();
    g_previa = false;
    Serial.printf("[previa] wifi: %s (nenhuma rede foi gravada)\n",
                  r == VOLTAR ? "voltou" : g.wifiOk ? "conectou" : "pulou");
    wifi::conectarSalvas();
}

}  // namespace tela_setup

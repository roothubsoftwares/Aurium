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
#include "../core/pacotes.h"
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
    // English primeiro, depois Português e Español; os idiomas de pacote instalados
    // (ex.: Français) vêm no fim.
    idioma::Lingua ordem[idioma::LINGUAS] = {idioma::Lingua::En, idioma::Lingua::Pt, idioma::Lingua::Es};
    int nOrdem = 3;
    for (int i = 3; i < idioma::LINGUAS; i++)
        if (idioma::disponivel((idioma::Lingua)i)) ordem[nOrdem++] = (idioma::Lingua)i;
    for (int i = 0; i < nOrdem; i++) {
        l.add(idioma::nomeNativo(ordem[i]));
        if (ordem[i] == g.lingua) l.foco = i;
    }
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

// Molde das telas de formulário do setup (Wi-Fi, nome do usuário): ícone à esquerda
// (centrado em x 41, y 67), título em Roboto Medium 12 (#000) em x 92 e o "i" no canto.
void telaFormulario(const uint8_t* icone, int w, int h, const char* titulo) {
    auto& t = hal::tela();
    t.fillScreen(BRANCO);
    t.pushImage(41 - w / 2, 67 - h / 2, w, h, (const lgfx::swap565_t*)icone);
    t.pushImage(INFO_X, INFO_Y, INFO_TAM, INFO_TAM, (const lgfx::swap565_t*)icone_info);
    texto::desenhar(FUNDO, Fonte::M12, titulo, 92, 27, 0x0000);
}

void telaWifi() { telaFormulario(icone_wifi, 50, 39, tituloWifi()); }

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

// Indicador "Fn" ao lado do "i" enquanto o Fn está travado (2026-12-19): Roboto Medium 8
// (6 px de altura), #333, centrado na altura do "i" e terminando 3 px antes do lugar do
// seletor dele (que fica entre os dois quando o "i" está em foco). É só um aviso: nas caixas
// de texto as setas pedem o Fn.
void indicadorFn(bool ligado) {
    constexpr int FIM = INFO_X - seletor::RECUO - 3, TOPO = INFO_Y + INFO_TAM / 2 - 5;
    hal::tela().fillRect(FIM - 14, TOPO, 14, 10, BRANCO);
    if (ligado) texto::desenhar(FUNDO, Fonte::M8, "Fn", FIM, TOPO, TEXTO_LISTA, Alinha::Direita);
}

// Molde de uma tela de formulário com uma caixa (senha do Wi-Fi, nome do usuário, criar a
// senha). Volta AVANCAR com Enter na caixa ou no Ok, VOLTAR com Esc ou no Voltar. Quem chama
// confere o conteúdo e chama de novo se precisar.
//
// As setas (com o Fn) andam pela tela: na caixa, → vai ao Ok, ↓ e ← ao Voltar, ↑ ao "i";
// no Ok, ← volta à caixa, ↓ vai ao Voltar, ↑ ao "i"; no Voltar, ↑ e ← voltam à caixa; no
// "i", ↓ e ← voltam à caixa. Num botão, qualquer tecla de digitação volta para a caixa.
struct Formulario {
    const uint8_t* icone;
    int iw, ih;
    const char* titulo;
    const char* subtitulo;
    void (*ajuda)();
    // Na última tela (nome do equipamento), o Concluir fica no canto, com o Voltar à
    // esquerda dele; o Concluir avança como o Ok.
    bool concluir;
};

// Os dois botões do canto da última tela: Concluir à direita (x = 230) e o Voltar 14 px
// antes dele, como os botões do pop-up.
void botoesConcluir(bool focoVoltar, bool focoConcluir) {
    hal::tela().fillRect(100, 108, 140, 27, BRANCO);
    texto::Caixa c = texto::desenhar(FUNDO, Fonte::M12, tr(T::Concluir), 230, 113, seletor::cor(), Alinha::Direita);
    texto::Caixa v = texto::desenhar(FUNDO, Fonte::M12, tr(T::Voltar), c.x - 14, 113, seletor::cor(), Alinha::Direita);
    if (focoConcluir) seletor::desenhar(c.x, 113, Fonte::M12, true, BRANCO);
    if (focoVoltar) seletor::desenhar(v.x, 113, Fonte::M12, true, BRANCO);
}

Resultado editarFormulario(const Formulario& f, Campo& c) {
    enum class Foco { Caixa, Ok, Voltar, Concluir, Info };
    // O botão do canto que as setas alcançam de baixo: o Concluir, se houver.
    const Foco canto = f.concluir ? Foco::Concluir : Foco::Voltar;
    constexpr int OK_X = 210, OK_Y = 68;
    c.xFixo = WIFI_X;
    c.y = 65;
    c.largura = 99;
    c.altura = 22;
    c.fonte = Fonte::R12;
    c.corTexto = TEXTO_LISTA;
    Foco foco = Foco::Caixa;
    bool fn = teclado::fnFixado();
    auto desenharFocos = [&] {
        hal::tela().fillRect(OK_X - seletor::RECUO, OK_Y, 30, 15, BRANCO);
        texto::desenhar(FUNDO, Fonte::M12, tr(T::Ok), OK_X, OK_Y, seletor::cor());
        if (foco == Foco::Ok) seletor::desenhar(OK_X, OK_Y, Fonte::M12, true, BRANCO);
        if (f.concluir) botoesConcluir(foco == Foco::Voltar, foco == Foco::Concluir);
        else botaoWifi(idioma::T::Voltar, foco == Foco::Voltar);
        focoInfo(foco == Foco::Info);
        const bool ativo = foco == Foco::Caixa;
        if (c.ativo != ativo) {
            c.ativo = ativo;
            c.revelando = false;
            desenharConteudo(c);
        }
    };
    auto redesenhar = [&] {
        telaFormulario(f.icone, f.iw, f.ih, f.titulo);
        texto::desenhar(FUNDO, Fonte::R12, f.subtitulo, WIFI_X, 46, TEXTO_LISTA);
        c.ativo = foco == Foco::Caixa;
        desenharCampo(c);
        desenharFocos();
        indicadorFn(fn);
    };
    auto sair = [&](Resultado r) {
        g_optI = nullptr;
        c.revelando = false;
        return r;
    };
    auto ir = [&](Foco novo) {
        foco = novo;
        desenharFocos();
    };
    g_optI = [&] { f.ajuda(); redesenhar(); };
    redesenhar();
    for (;;) {
        teclado::Evento ev = esperarTecla([&] {
            piscar(c);
            if (teclado::fnFixado() != fn) indicadorFn(fn = teclado::fnFixado());
        });
        if (ev.ehEsc()) return sair(VOLTAR);
        if (ev.tecla == Tecla::Tab) {
            // Caixa → Ok → (Concluir →) Voltar → i → caixa.
            ir(foco == Foco::Caixa ? Foco::Ok : foco == Foco::Ok ? canto
               : foco == Foco::Concluir ? Foco::Voltar : foco == Foco::Voltar ? Foco::Info : Foco::Caixa);
            continue;
        }
        if (ev.tecla == Tecla::Enter) {
            if (foco == Foco::Voltar) return sair(VOLTAR);
            if (foco == Foco::Info) { f.ajuda(); redesenhar(); continue; }
            return sair(AVANCAR);
        }
        const Tecla k = ev.tecla;
        if (k == Tecla::Cima || k == Tecla::Baixo || k == Tecla::Esquerda || k == Tecla::Direita) {
            switch (foco) {
                case Foco::Caixa:
                    ir(k == Tecla::Direita ? Foco::Ok : k == Tecla::Cima ? Foco::Info : canto);
                    break;
                case Foco::Ok:
                    ir(k == Tecla::Esquerda ? Foco::Caixa : k == Tecla::Cima ? Foco::Info
                       : k == Tecla::Baixo ? canto : Foco::Ok);
                    break;
                case Foco::Voltar:
                    if (k == Tecla::Direita && f.concluir) ir(Foco::Concluir);
                    else if (k == Tecla::Cima || k == Tecla::Esquerda) ir(Foco::Caixa);
                    break;
                case Foco::Concluir:
                    if (k == Tecla::Esquerda) ir(Foco::Voltar);
                    else if (k == Tecla::Cima) ir(Foco::Caixa);
                    break;
                case Foco::Info:
                    if (k == Tecla::Baixo || k == Tecla::Esquerda) ir(Foco::Caixa);
                    break;
            }
            continue;
        }
        if (foco != Foco::Caixa) {
            // Num botão, qualquer tecla de digitação volta para a caixa (e vale nela).
            if (k == Tecla::Caractere || k == Tecla::Del || k == Tecla::Espaco) {
                ir(Foco::Caixa);
                editar(c, ev);
            }
            continue;
        }
        editar(c, ev);
    }
}

// --- 3. Wi-Fi: senha ----------------------------------------------------------------------
// O molde de formulário (editarFormulario): ícone do Wi-Fi, o título "Rede Wi-Fi", o nome
// da rede embaixo e a caixa de senha. Enter na caixa ou no Ok conecta.
Resultado passoSenhaWifi(const char* ssid) {
    char nome[48];
    cortarTexto(Fonte::R12, ssid, nome, sizeof(nome), 230 - WIFI_X);
    Campo c;
    c.mascara = true;
    c.max = 63;
    const Formulario f{icone_wifi, 50, 39, tituloWifi(), nome, ajudaWifi, false};
    for (;;) {
        if (editarFormulario(f, c) == VOLTAR) { c.limpar(); return VOLTAR; }
        if (c.tam == 0) continue;  // vazio: não faz nada
        c.ativo = false;
        desenharConteudo(c);
        const bool ok = conectarComStatus(ssid, c.buf, 93);
        if (ok) {
            if (!g_previa) wifi::salvarRede(ssid, c.buf);
            c.limpar();
            g.wifiOk = true;
            return AVANCAR;
        }
        c.limpar();
        popup::mostrar(popup::Categoria::Erro, tr(T::NaoConectou), tr(T::ConfiraSenhaWifi));
    }
}

// --- 4. Nome do usuário (2026-12-19) -------------------------------------------------------
// O molde da senha do Wi-Fi: ícone account_circle à esquerda, título "Nome", embaixo
// "Perfil administrador" (esta primeira conta é administrador, 9.13), a caixa com o Ok à
// direita, o Voltar no canto e o "i". A única diferença: o nome aparece como é digitado.
void ajudaNome() {
    const char* titulo;
    const char* msg;
    switch (idioma::atual()) {
        case idioma::Lingua::Pt:
            titulo = "Nome da conta";
            msg = "Digite o seu nome e aperte Enter (ou v\u00e1 at\u00e9 o Ok). Ele aparece na tela de "
                  "bloqueio e pode ter acentos e espa\u00e7os.\n"
                  "Esta primeira conta \u00e9 de administrador: s\u00f3 ela instala apps e cria outras contas.\n"
                  "O Tab passa por Ok, Voltar e Informa\u00e7\u00e3o.\n"
                  "Fn: um toque trava as fun\u00e7\u00f5es do Fn, como as setas (Fn + ; , . /); outro toque "
                  "destrava. Na caixa de texto, use o Fn para as setas.\n"
                  "Aa: segure o Aa junto com a letra para escrever em mai\u00fascula.\n"
                  "Opt + I abre esta ajuda a qualquer momento.";
            break;
        case idioma::Lingua::Es:
            titulo = "Nombre de la cuenta";
            msg = "Escribe tu nombre y pulsa Enter (o ve hasta Ok). Aparece en la pantalla de bloqueo "
                  "y puede tener tildes y espacios.\n"
                  "Esta primera cuenta es de administrador: solo ella instala apps y crea otras cuentas.\n"
                  "El Tab pasa por Ok, Volver e Informaci\u00f3n.\n"
                  "Fn: un toque bloquea las funciones del Fn, como las flechas (Fn + ; , . /); otro toque "
                  "las desbloquea. En el cuadro de texto, usa el Fn para las flechas.\n"
                  "Aa: mant\u00e9n pulsado Aa junto con la letra para escribir en may\u00fascula.\n"
                  "Opt + I abre esta ayuda en cualquier momento.";
            break;
        default:
            titulo = "Account name";
            msg = "Type your name and press Enter (or go to Ok). It appears on the lock screen and can "
                  "have accents and spaces.\n"
                  "This first account is an administrator: only it installs apps and creates other accounts.\n"
                  "Tab moves through Ok, Back and Information.\n"
                  "Fn: one tap locks the Fn functions, like the arrows (Fn + ; , . /); another tap "
                  "unlocks them. In the text box, use Fn for the arrows.\n"
                  "Aa: hold Aa together with a letter to type it in capitals.\n"
                  "Opt + I opens this help at any time.";
            break;
    }
    popup::mostrar(popup::Categoria::Info, titulo, msg);
}

const char* perfilAdministrador() {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return "Perfil administrador";
        case idioma::Lingua::Es: return "Perfil de administrador";
        default: return "Administrator profile";
    }
}

Resultado passoNomeUsuario(char* destino, int max) {
    Campo c;
    c.max = max;
    strlcpy(c.buf, destino, sizeof(c.buf));
    c.tam = strlen(c.buf);
    const Formulario f{icone_conta, 50, 50, tr(T::Nome), perfilAdministrador(), ajudaNome, false};
    for (;;) {
        const Resultado r = editarFormulario(f, c);
        if (r == AVANCAR && c.tam == 0) continue;  // vazio: o Enter não faz nada
        strlcpy(destino, c.buf, max + 1);
        return r;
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

// --- 6. Nome do equipamento (2026-12-19) ---------------------------------------------------
// O molde da tela de nome: desenho do aparelho à esquerda, título "Dispositivo", embaixo o
// modelo lido da HAL (o mesmo firmware se adapta a cada Cardputer) e a caixa. O botão do
// canto é o Concluir: esta é a última tela em que se digita algo.
void ajudaAparelho() {
    const char* titulo;
    const char* msg;
    switch (idioma::atual()) {
        case idioma::Lingua::Pt:
            titulo = "Nome do dispositivo";
            msg = "D\u00ea um nome a este aparelho e aperte Enter (ou v\u00e1 at\u00e9 o Ok ou o Concluir). "
                  "Ele ajuda a reconhecer o aparelho e pode ser trocado depois, em Configura\u00e7\u00f5es, "
                  "Sistema.\n"
                  "Embaixo do t\u00edtulo aparece o modelo deste aparelho.\n"
                  "O Tab passa por Ok, Concluir e Informa\u00e7\u00e3o. O Esc volta para a tela anterior.\n"
                  "Fn: um toque trava as fun\u00e7\u00f5es do Fn, como as setas (Fn + ; , . /); outro toque "
                  "destrava. Na caixa de texto, use o Fn para as setas.\n"
                  "Aa: segure o Aa junto com a letra para escrever em mai\u00fascula.\n"
                  "Opt + I abre esta ajuda a qualquer momento.";
            break;
        case idioma::Lingua::Es:
            titulo = "Nombre del dispositivo";
            msg = "Ponle un nombre a este equipo y pulsa Enter (o ve hasta Ok o Finalizar). Ayuda a "
                  "reconocer el equipo y puedes cambiarlo despu\u00e9s, en Ajustes, Sistema.\n"
                  "Debajo del t\u00edtulo aparece el modelo de este equipo.\n"
                  "El Tab pasa por Ok, Finalizar e Informaci\u00f3n. El Esc vuelve a la pantalla anterior.\n"
                  "Fn: un toque bloquea las funciones del Fn, como las flechas (Fn + ; , . /); otro toque "
                  "las desbloquea. En el cuadro de texto, usa el Fn para las flechas.\n"
                  "Aa: mant\u00e9n pulsado Aa junto con la letra para escribir en may\u00fascula.\n"
                  "Opt + I abre esta ayuda en cualquier momento.";
            break;
        default:
            titulo = "Device name";
            msg = "Give this device a name and press Enter (or go to Ok or Finish). It helps you "
                  "recognize the device and can be changed later, in Settings, System.\n"
                  "The model of this device appears under the title.\n"
                  "Tab moves through Ok, Finish and Information. Esc goes back to the previous screen.\n"
                  "Fn: one tap locks the Fn functions, like the arrows (Fn + ; , . /); another tap "
                  "unlocks them. In the text box, use Fn for the arrows.\n"
                  "Aa: hold Aa together with a letter to type it in capitals.\n"
                  "Opt + I opens this help at any time.";
            break;
    }
    popup::mostrar(popup::Categoria::Info, titulo, msg);
}

Resultado passoAparelho(char* destino, int max) {
    Campo c;
    c.max = max;
    strlcpy(c.buf, destino, sizeof(c.buf));
    c.tam = strlen(c.buf);
    // Por enquanto só há o desenho do clássico; o do Adv entra quando houver a imagem.
    const Formulario f{icone_aparelho, 51, 33, tr(T::Dispositivo), hal::nomeModelo(), ajudaAparelho, true};
    for (;;) {
        const Resultado r = editarFormulario(f, c);
        if (r == AVANCAR && c.tam == 0) continue;  // vazio: o Enter não faz nada
        strlcpy(destino, c.buf, max + 1);
        return r;
    }
}

// --- 4. Criar a senha ---------------------------------------------------------------------
// Molde da senha do Wi-Fi (2026-12-19): ícone key.svg, título "Senha" (na segunda vez,
// "Repetir"), "Perfil administrador" embaixo e a caixa de senha (o último caractere
// aparece por 2 s). Voltar ou Esc na segunda vez voltam para a primeira.
void ajudaSenha() {
    const char* titulo;
    const char* msg;
    switch (idioma::atual()) {
        case idioma::Lingua::Pt:
            titulo = "Senha da conta";
            msg = "Crie uma senha para proteger a sua conta: ela \u00e9 pedida ao ligar e ao desbloquear. "
                  "Digite a senha e aperte Enter (ou v\u00e1 at\u00e9 o Ok); depois digite de novo para "
                  "conferir.\n"
                  "A senha \u00e9 recomendada, mas opcional: deixe a caixa vazia e aperte Enter para "
                  "continuar sem senha. D\u00e1 para criar ou trocar depois, nas Configura\u00e7\u00f5es.\n"
                  "Cada letra aparece por 2 segundos e depois vira um ponto.\n"
                  "O Tab passa por Ok, Voltar e Informa\u00e7\u00e3o.\n"
                  "Fn: um toque trava as fun\u00e7\u00f5es do Fn, como as setas (Fn + ; , . /); outro toque "
                  "destrava. Na caixa de texto, use o Fn para as setas.\n"
                  "Aa: segure o Aa junto com a letra para escrever em mai\u00fascula.\n"
                  "Opt + I abre esta ajuda a qualquer momento.";
            break;
        case idioma::Lingua::Es:
            titulo = "Contrase\u00f1a de la cuenta";
            msg = "Crea una contrase\u00f1a para proteger tu cuenta: se pide al encender y al desbloquear. "
                  "Escribe la contrase\u00f1a y pulsa Enter (o ve hasta Ok); despu\u00e9s escr\u00edbela otra vez "
                  "para comprobarla.\n"
                  "La contrase\u00f1a es recomendable, pero opcional: deja el cuadro vac\u00edo y pulsa Enter "
                  "para seguir sin contrase\u00f1a. Puedes crearla o cambiarla despu\u00e9s, en Ajustes.\n"
                  "Cada letra aparece 2 segundos y despu\u00e9s se convierte en un punto.\n"
                  "El Tab pasa por Ok, Volver e Informaci\u00f3n.\n"
                  "Fn: un toque bloquea las funciones del Fn, como las flechas (Fn + ; , . /); otro toque "
                  "las desbloquea. En el cuadro de texto, usa el Fn para las flechas.\n"
                  "Aa: mant\u00e9n pulsado Aa junto con la letra para escribir en may\u00fascula.\n"
                  "Opt + I abre esta ayuda en cualquier momento.";
            break;
        default:
            titulo = "Account password";
            msg = "Create a password to protect your account: it is asked when the device turns on and "
                  "when you unlock it. Type the password and press Enter (or go to Ok); then type it again "
                  "to check it.\n"
                  "A password is recommended but optional: leave the box empty and press Enter to go on "
                  "without one. You can create or change it later, in Settings.\n"
                  "Each letter shows for 2 seconds and then turns into a dot.\n"
                  "Tab moves through Ok, Back and Information.\n"
                  "Fn: one tap locks the Fn functions, like the arrows (Fn + ; , . /); another tap "
                  "unlocks them. In the text box, use Fn for the arrows.\n"
                  "Aa: hold Aa together with a letter to type it in capitals.\n"
                  "Opt + I opens this help at any time.";
            break;
    }
    popup::mostrar(popup::Categoria::Info, titulo, msg);
}

Resultado passoSenha() {
    Campo c;
    c.mascara = true;
    c.max = 32;
    char primeira[33] = "";
    bool repetindo = false;
    for (;;) {
        const Formulario f{icone_chave, 48, 48, tr(repetindo ? T::Repetir : T::Senha), perfilAdministrador(),
                           ajudaSenha, false};
        const Resultado r = editarFormulario(f, c);
        if (r == VOLTAR) {
            c.limpar();
            if (!repetindo) return VOLTAR;
            repetindo = false;  // na segunda vez, volta para a primeira com a caixa vazia
            memset(primeira, 0, sizeof(primeira));
            continue;
        }
        if (!repetindo && c.tam == 0) {
            popup::Escolha e = popup::mostrar(popup::Categoria::Decisao, tr(T::ContinuarSemSenha),
                                              tr(T::QualquerPessoa));
            if (e == popup::Escolha::Sim) {
                g.senha[0] = 0;
                return AVANCAR;
            }
            continue;
        }
        if (!repetindo) {
            strlcpy(primeira, c.buf, sizeof(primeira));
            c.limpar();
            repetindo = true;
            continue;
        }
        const bool iguais = strcmp(primeira, c.buf) == 0;
        if (iguais) strlcpy(g.senha, primeira, sizeof(g.senha));
        memset(primeira, 0, sizeof(primeira));
        c.limpar();
        if (iguais) return AVANCAR;
        popup::mostrar(popup::Categoria::Erro, tr(T::SenhasNaoConferem), "");
        repetindo = false;
    }
}

// --- 5. Fuso horário (2026-12-19) ---------------------------------------------------------
// O molde das telas de formulário, com o ícone do globo e o título "Fuso horário".
// Com Wi-Fi: a lista de fusos ("UTC - Brasil −03:00"), já com o foco no fuso da rede (pelo
// IP; sem resposta, pelo idioma). Sem Wi-Fi: a hora atual em duas caixas (HH : MM); o fuso
// não faz diferença e a hora automática fica desligada.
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

// Sugestão pelo idioma: Português → Brasil, Español → Espanha, English → Reino Unido.
int fusoDoIdioma() {
    const char* zona = g.lingua == idioma::Lingua::Pt ? "America/Sao_Paulo"
                       : g.lingua == idioma::Lingua::Es ? "Europe/Madrid" : "Europe/London";
    return fusos::procurar(zona);
}

bool g_fusoPorIpTentado = false;

void ajudaFuso() {
    const char* titulo;
    const char* msg;
    switch (idioma::atual()) {
        case idioma::Lingua::Pt:
            titulo = "Fuso hor\u00e1rio";
            msg = "Escolha o fuso do lugar onde voc\u00ea est\u00e1: use ; para subir e . para descer e "
                  "aperte Enter. O fuso da sua rede j\u00e1 vem marcado. Digitar uma letra pula para o "
                  "primeiro pa\u00eds com ela.\n"
                  "A hora vem da internet. D\u00e1 para trocar o fuso depois, em Configura\u00e7\u00f5es, "
                  "Data e hora.\n"
                  "O Tab passa por Voltar e Informa\u00e7\u00e3o.\n"
                  "Opt + I abre esta ajuda a qualquer momento.";
            break;
        case idioma::Lingua::Es:
            titulo = "Zona horaria";
            msg = "Elige la zona del lugar donde est\u00e1s: usa ; para subir y . para bajar y pulsa "
                  "Enter. La zona de tu red ya viene marcada. Escribir una letra salta al primer pa\u00eds "
                  "con ella.\n"
                  "La hora viene de internet. Puedes cambiar la zona despu\u00e9s, en Ajustes, Fecha y hora.\n"
                  "El Tab pasa por Volver e Informaci\u00f3n.\n"
                  "Opt + I abre esta ayuda en cualquier momento.";
            break;
        default:
            titulo = "Time zone";
            msg = "Choose the time zone where you are: press ; to go up and . to go down, then Enter. "
                  "Your network's time zone is already marked. Typing a letter jumps to the first "
                  "country with it.\n"
                  "The time comes from the internet. You can change the time zone later, in Settings, "
                  "Date and time.\n"
                  "Tab moves through Back and Information.\n"
                  "Opt + I opens this help at any time.";
            break;
    }
    popup::mostrar(popup::Categoria::Info, titulo, msg);
}

Resultado passoFusoLista() {
    enum class Foco { Lista, Voltar, Info };
    Lista& l = g_lista;
    l.limpar();
    l.wifi = true;
    char rot[44];
    for (int i = 0; i < fusos::quantidade(); i++) {
        fusos::rotulo(i, rot, sizeof(rot));
        l.add(rot);
    }
    if (g.fuso < 0) g.fuso = fusoDoIdioma();
    Foco foco = Foco::Lista;
    bool fn = teclado::fnFixado();
    auto mostrarFoco = [&] {
        l.semFoco = foco != Foco::Lista;
        focar(l, l.foco);
        botaoWifi(idioma::T::Voltar, foco == Foco::Voltar);
        focoInfo(foco == Foco::Info);
    };
    auto redesenhar = [&] {
        telaFormulario(icone_globo, 50, 50, tr(T::FusoHorario));
        mostrarFoco();
        indicadorFn(fn);
    };
    auto ir = [&](Foco novo) { foco = novo; mostrarFoco(); };
    auto sair = [&](Resultado r) { g_optI = nullptr; return r; };
    g_optI = [&] { ajudaFuso(); redesenhar(); };
    l.foco = g.fuso;
    redesenhar();
    // Uma vez por setup: o fuso da rede pelo IP. Já marcado, mas só vale com o Enter.
    if (!g_fusoPorIpTentado) {
        g_fusoPorIpTentado = true;
        char zona[48];
        int minutos = 0;
        if (wifi::fusoPorIp(zona, sizeof(zona), minutos)) {
            int i = fusos::procurar(zona);
            if (i < 0) i = fusos::procurarDeslocamento(minutos);
            if (i >= 0) {
                g.fuso = i;
                l.foco = i;
                mostrarFoco();
            }
        }
    }
    for (;;) {
        teclado::Evento ev = esperarTecla([&] {
            if (teclado::fnFixado() != fn) indicadorFn(fn = teclado::fnFixado());
        });
        if (ev.tecla == Tecla::Tab) {
            ir(foco == Foco::Lista ? Foco::Voltar : foco == Foco::Voltar ? Foco::Info : Foco::Lista);
            continue;
        }
        if (foco == Foco::Info) {
            if (ev.tecla == Tecla::Enter) { ajudaFuso(); redesenhar(); }
            else if (ev.ehEsc() || ev.tecla == Tecla::Del) return sair(VOLTAR);
            else if (ehEsquerda(ev) || ehBaixo(ev)) ir(Foco::Voltar);
            continue;
        }
        if (foco == Foco::Voltar) {
            if (ev.tecla == Tecla::Enter || ev.ehEsc() || ev.tecla == Tecla::Del) return sair(VOLTAR);
            if (ehEsquerda(ev) || ehCima(ev)) ir(Foco::Lista);
            continue;
        }
        if (ehDireita(ev)) { ir(Foco::Voltar); continue; }
        if (ehVoltarLista(ev)) return sair(VOLTAR);
        if (ehCima(ev)) focar(l, l.foco - 1);
        else if (ehBaixo(ev)) focar(l, l.foco + 1);
        else if (ev.tecla == Tecla::Enter) {
            g.fuso = l.foco;
            if (!g_previa) fusos::aplicar(g.fuso);
            return sair(AVANCAR);
        } else if (ev.tecla == Tecla::Caractere) {
            // Uma letra pula para o primeiro país com essa letra (a lista é longa).
            const char* q = &ev.c;
            char letra = dobrar(q);
            if (letra < 'a' || letra > 'z') continue;
            const int lng = idioma::indice();
            for (int i = 0; i < fusos::quantidade(); i++) {
                const char* pais = fusos::fuso(i).pais[lng];
                if (dobrar(pais) == letra) { focar(l, i); break; }
            }
        }
    }
}

// --- 5b. Hora atual (sem Wi-Fi) -----------------------------------------------------------
// Duas caixas (hora e minuto) só com números, com o seletor antes da primeira. Depois de
// acertar, um pop-up avisa que a hora se perde ao desligar pela chave (só o Dormir guarda).
void ajudaHora() {
    const char* titulo;
    const char* msg;
    switch (idioma::atual()) {
        case idioma::Lingua::Pt:
            titulo = "Hora atual";
            msg = "Sem Wi-Fi, o aparelho n\u00e3o sabe a hora: digite a hora e o minuto de agora (s\u00f3 "
                  "n\u00fameros) e aperte Enter (ou v\u00e1 at\u00e9 o Ok). Depois de duas casas, o cursor "
                  "passa sozinho para o minuto.\n"
                  "Desligado pela chave, o aparelho perde a hora; em Dormir, ela continua contando. "
                  "Conectado ao Wi-Fi, ela \u00e9 acertada sozinha.\n"
                  "O Tab passa pelo minuto, Ok, Voltar e Informa\u00e7\u00e3o.\n"
                  "Opt + I abre esta ajuda a qualquer momento.";
            break;
        case idioma::Lingua::Es:
            titulo = "Hora actual";
            msg = "Sin Wi-Fi, el equipo no sabe la hora: escribe la hora y los minutos de ahora (solo "
                  "n\u00fameros) y pulsa Enter (o ve hasta Ok). Tras dos cifras, el cursor pasa solo a "
                  "los minutos.\n"
                  "Apagado con el interruptor, el equipo pierde la hora; en Dormir, sigue contando. "
                  "Conectado al Wi-Fi, se ajusta sola.\n"
                  "El Tab pasa por los minutos, Ok, Volver e Informaci\u00f3n.\n"
                  "Opt + I abre esta ayuda en cualquier momento.";
            break;
        default:
            titulo = "Current time";
            msg = "Without Wi-Fi, the device does not know the time: type the current hour and minute "
                  "(numbers only) and press Enter (or go to Ok). After two digits, the cursor moves to "
                  "the minutes by itself.\n"
                  "Turned off with the switch, the device loses the time; in Sleep, it keeps counting. "
                  "Connected to Wi-Fi, it is set automatically.\n"
                  "Tab moves through the minutes, Ok, Back and Information.\n"
                  "Opt + I opens this help at any time.";
            break;
    }
    popup::mostrar(popup::Categoria::Info, titulo, msg);
}

Resultado passoHoraAtual() {
    enum class Foco { Hora, Minuto, Ok, Voltar, Info };
    constexpr int OK_X = 210, OK_Y = 68, CX1 = WIFI_X, CX2 = 153, CY = 65, CW = 38, CH = 22;
    Campo hh, mm;
    Campo* caixas[2] = {&hh, &mm};
    for (int i = 0; i < 2; i++) {
        Campo& c = *caixas[i];
        c.xFixo = i == 0 ? CX1 : CX2;
        c.y = CY;
        c.largura = CW;
        c.altura = CH;
        c.fonte = Fonte::R12;
        c.corTexto = TEXTO_LISTA;
        c.soNumeros = true;
        c.max = 2;
    }
    Foco foco = Foco::Hora;
    bool fn = teclado::fnFixado();
    auto desenharFocos = [&] {
        const bool naCaixa = foco == Foco::Hora || foco == Foco::Minuto;
        seletor::desenharEm(CX1, CY + CH / 2, naCaixa, BRANCO);
        hal::tela().fillRect(OK_X - seletor::RECUO, OK_Y, 30, 15, BRANCO);
        texto::desenhar(FUNDO, Fonte::M12, tr(T::Ok), OK_X, OK_Y, seletor::cor());
        if (foco == Foco::Ok) seletor::desenhar(OK_X, OK_Y, Fonte::M12, true, BRANCO);
        botaoWifi(idioma::T::Voltar, foco == Foco::Voltar);
        focoInfo(foco == Foco::Info);
        for (int i = 0; i < 2; i++) {
            Campo& c = *caixas[i];
            const bool ativo = foco == (i == 0 ? Foco::Hora : Foco::Minuto);
            if (c.ativo != ativo) {
                c.ativo = ativo;
                desenharConteudo(c);
            }
        }
    };
    auto redesenhar = [&] {
        telaFormulario(icone_globo, 50, 50, tr(T::FusoHorario));
        texto::desenhar(FUNDO, Fonte::R12, tr(T::HoraAtual), WIFI_X, 46, TEXTO_LISTA);
        texto::desenhar(FUNDO, Fonte::R12, ":", (CX1 + CW + CX2) / 2, CY + 4, TEXTO_LISTA, Alinha::Centro);
        hh.ativo = foco == Foco::Hora;
        mm.ativo = foco == Foco::Minuto;
        desenharCampo(hh);
        desenharCampo(mm);
        desenharFocos();
        indicadorFn(fn);
    };
    auto ir = [&](Foco novo) { foco = novo; desenharFocos(); };
    auto sair = [&](Resultado r) { g_optI = nullptr; return r; };
    g_optI = [&] { ajudaHora(); redesenhar(); };
    redesenhar();
    for (;;) {
        Campo& c = foco == Foco::Minuto ? mm : hh;
        teclado::Evento ev = esperarTecla([&] {
            if (foco == Foco::Hora || foco == Foco::Minuto) piscar(c);
            if (teclado::fnFixado() != fn) indicadorFn(fn = teclado::fnFixado());
        });
        if (ev.ehEsc()) return sair(VOLTAR);
        if (ev.tecla == Tecla::Tab) {
            ir(foco == Foco::Hora ? Foco::Minuto : foco == Foco::Minuto ? Foco::Ok
               : foco == Foco::Ok ? Foco::Voltar : foco == Foco::Voltar ? Foco::Info : Foco::Hora);
            continue;
        }
        if (ev.tecla == Tecla::Enter) {
            if (foco == Foco::Voltar) return sair(VOLTAR);
            if (foco == Foco::Info) { ajudaHora(); redesenhar(); continue; }
            if (foco == Foco::Hora) { ir(Foco::Minuto); continue; }
            if (hh.tam == 0 || mm.tam == 0) continue;  // falta um número: não faz nada
            const int h = atoi(hh.buf), m = atoi(mm.buf);
            if (h > 23 || m > 59) {
                popup::mostrar(popup::Categoria::Erro, tr(T::HoraInvalida), tr(T::ConfiraHora));
                foco = h > 23 ? Foco::Hora : Foco::Minuto;
                redesenhar();
                continue;
            }
            if (!g_previa) relogio::acertarHora(h, m);
            popup::mostrar(popup::Categoria::Info, tr(T::SobreAHora), tr(T::HoraSeraPerdida));
            return sair(AVANCAR);
        }
        const Tecla k = ev.tecla;
        if (k == Tecla::Cima || k == Tecla::Baixo || k == Tecla::Esquerda || k == Tecla::Direita) {
            switch (foco) {
                case Foco::Hora:
                    ir(k == Tecla::Direita ? Foco::Minuto : k == Tecla::Cima ? Foco::Info : Foco::Voltar);
                    break;
                case Foco::Minuto:
                    ir(k == Tecla::Direita ? Foco::Ok : k == Tecla::Esquerda ? Foco::Hora
                       : k == Tecla::Cima ? Foco::Info : Foco::Voltar);
                    break;
                case Foco::Ok:
                    ir(k == Tecla::Esquerda ? Foco::Minuto : k == Tecla::Cima ? Foco::Info
                       : k == Tecla::Baixo ? Foco::Voltar : Foco::Ok);
                    break;
                case Foco::Voltar:
                    if (k == Tecla::Cima || k == Tecla::Esquerda) ir(Foco::Minuto);
                    break;
                case Foco::Info:
                    if (k == Tecla::Baixo || k == Tecla::Esquerda) ir(Foco::Hora);
                    break;
            }
            continue;
        }
        if (foco != Foco::Hora && foco != Foco::Minuto) {
            // Num botão, um número ou o Del voltam para a caixa (e valem nela).
            if (k == Tecla::Caractere || k == Tecla::Del) {
                ir(hh.tam < 2 ? Foco::Hora : Foco::Minuto);
                editar(foco == Foco::Hora ? hh : mm, ev);
            }
            continue;
        }
        // Del no minuto vazio volta para a hora.
        if (foco == Foco::Minuto && k == Tecla::Del && mm.tam == 0) { ir(Foco::Hora); continue; }
        editar(c, ev);
        // Duas casas na hora: o cursor passa sozinho para o minuto.
        if (foco == Foco::Hora && k == Tecla::Caractere && hh.tam == 2) ir(Foco::Minuto);
    }
}

// --- 7. Atualização (2026-12-19) ----------------------------------------------------------
// Só na primeira instalação, com Wi-Fi. Fundo branco, a logo do "a" (36x36) no alto,
// "Atualizando" em Roboto Medium 12, a barra do progresso total (todos os itens) e embaixo
// dela o que está acontecendo. No fim, "Tudo pronto" por 2 s e fade-out para a área de
// trabalho. Por enquanto o único item é o pacote do francês (teste).
namespace atualizacao {

constexpr int LOGO_X = 102, LOGO_Y = 21, LOGO_TAM = 36;
constexpr int TITULO_Y = 69;
constexpr int BARRA_X = 30, BARRA_Y = 92, BARRA_W = 180, BARRA_H = 8;
constexpr int STATUS_Y = 106;
constexpr uint16_t TRILHO = 0xE73C;  // #E6E6E6

struct Estado {
    int item = 0, total = 1;
    int larguraFeita = 0;
    pacotes::Etapa etapa = pacotes::Etapa::Conectando;
    bool etapaMostrada = false;
};

void status(const char* fmt, const char* nome, uint16_t cor = TEXTO_LISTA) {
    char txt[64];
    snprintf(txt, sizeof(txt), fmt, nome);
    hal::tela().fillRect(0, STATUS_Y - 1, 240, 17, BRANCO);
    texto::desenhar(FUNDO, Fonte::R12, txt, 120, STATUS_Y, cor, Alinha::Centro);
}

void barra(Estado& e, float fracaoItem) {
    if (fracaoItem > 1) fracaoItem = 1;
    const int w = (int)(BARRA_W * (e.item + fracaoItem) / e.total + 0.5f);
    // A carga só cresce: desenhar a nova por cima da antiga não pisca.
    if (w > e.larguraFeita && w >= BARRA_H) {
        hal::tela().fillRoundRect(BARRA_X, BARRA_Y, w, BARRA_H, BARRA_H / 2, seletor::cor());
        e.larguraFeita = w;
    }
}

void aviso(void* ctx, pacotes::Etapa etapa, size_t lido, size_t total) {
    Estado& e = *(Estado*)ctx;
    const char* nome = pacotes::item(e.item).nome;
    if (!e.etapaMostrada || etapa != e.etapa) {
        e.etapa = etapa;
        e.etapaMostrada = true;
        switch (etapa) {
            case pacotes::Etapa::Conectando: status("%s", tr(T::Conectando)); break;
            case pacotes::Etapa::Baixando: status(tr(T::BaixandoItem), nome); break;
            case pacotes::Etapa::Conferindo: status(tr(T::ConferindoItem), nome); break;
            case pacotes::Etapa::Instalando: status(tr(T::InstalandoItem), nome); break;
        }
    }
    // Cada item: o download vale 90% da parte dele; conferir e instalar, o resto.
    float f = 0;
    if (etapa == pacotes::Etapa::Baixando && total > 0) f = 0.9f * lido / total;
    else if (etapa == pacotes::Etapa::Conferindo) f = 0.9f;
    else if (etapa == pacotes::Etapa::Instalando) f = 0.95f;
    barra(e, f);
    sistema::tick();
}

// Desenha a tela inteira com as cores indo da cor final (k = 0) até o branco (k = n).
void desenhar(int k, int n, int largura, const char* txtStatus) {
    auto& t = hal::tela();
    uint16_t linha[LOGO_TAM];
    for (int y = 0; y < LOGO_TAM; y++) {
        for (int x = 0; x < LOGO_TAM; x++) {
            const uint8_t* p = logo_a + 2 * (y * LOGO_TAM + x);
            const uint16_t c = misturar((uint16_t)(p[0] << 8 | p[1]), BRANCO, k, n);
            linha[x] = (uint16_t)(c << 8 | c >> 8);  // a tela recebe os bytes trocados (swap565)
        }
        t.pushImage(LOGO_X, LOGO_Y + y, LOGO_TAM, 1, (const lgfx::swap565_t*)linha);
    }
    texto::desenhar(FUNDO, Fonte::M12, tr(T::Atualizando), 120, TITULO_Y, misturar(0x0000, BRANCO, k, n),
                    Alinha::Centro);
    t.fillRoundRect(BARRA_X, BARRA_Y, BARRA_W, BARRA_H, BARRA_H / 2, misturar(TRILHO, BRANCO, k, n));
    if (largura >= BARRA_H)
        t.fillRoundRect(BARRA_X, BARRA_Y, largura, BARRA_H, BARRA_H / 2, misturar(seletor::cor(), BRANCO, k, n));
    if (txtStatus) {
        t.fillRect(0, STATUS_Y - 1, 240, 17, BRANCO);
        texto::desenhar(FUNDO, Fonte::R12, txtStatus, 120, STATUS_Y, misturar(TEXTO_LISTA, BRANCO, k, n),
                        Alinha::Centro);
    }
}

}  // namespace atualizacao

int passoAtualizacao() {
    using namespace atualizacao;
    hal::tela().fillScreen(BRANCO);
    desenhar(0, 1, 0, nullptr);
    Estado e;
    e.total = pacotes::quantidade();
    int instalados = 0;
    for (e.item = 0; e.item < e.total; e.item++) {
        e.etapaMostrada = false;
        const pacotes::Item& it = pacotes::item(e.item);
        if (pacotes::instalar(it, aviso, &e)) {
            instalados++;
        } else {
            status(tr(T::FalhaItem), it.nome);
            esperarMs(2000);
        }
        barra(e, 1);
    }
    // Os idiomas novos já valem (Configurações → Região e idioma).
    if (instalados) idioma::carregarInstalados();
    status("%s", tr(T::TudoPronto));
    esperarMs(2000);
    // Fade-out de 0,8 s até o branco; depois abre a área de trabalho.
    // Cada passo segue o relógio (não um atraso fixo), para durar 0,8 s mesmo que desenhar a
    // logo demore; o último passo é sempre o branco.
    constexpr uint32_t FADE_MS = 800;
    constexpr int PASSOS = 16;
    const uint32_t t0 = millis();
    for (int k = 1; k <= PASSOS; k++) {
        const uint32_t alvo = FADE_MS * k / PASSOS;
        while (millis() - t0 < alvo) { sistema::tick(); delay(2); }
        desenhar(k, PASSOS, e.larguraFeita, tr(T::TudoPronto));
    }
    Serial.printf("[setup] fade-out: %u ms\n", (unsigned)(millis() - t0));
    Serial.printf("[setup] atualizacao: %d de %d item(ns) instalado(s)\n", instalados, e.total);
    return instalados;
}

// ==========================================================================================

enum class Passo { Idioma, Wifi, Nome, Senha, Fuso, Aparelho, Fim };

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
                r = passoNomeUsuario(g.nome, 20);
                p = r == VOLTAR ? Passo::Wifi : Passo::Senha;
                break;
            case Passo::Senha:
                r = passoSenha();
                p = r == VOLTAR ? Passo::Nome : Passo::Fuso;
                break;
            case Passo::Fuso:
                // Com Wi-Fi, a lista de fusos; sem Wi-Fi, a hora atual (o fuso não faz diferença).
                r = g.wifiOk ? passoFusoLista() : passoHoraAtual();
                p = r == VOLTAR ? Passo::Senha : Passo::Aparelho;
                break;
            case Passo::Aparelho:
                r = passoAparelho(g.aparelho, 20);
                p = r == VOLTAR ? Passo::Fuso : Passo::Fim;
                break;
            default: break;
        }
        Serial.printf("[setup] passo -> %d\n", (int)p);
    }

    // Grava tudo e cria a conta de administrador.
    config::Aparelho& ap = config::aparelho();
    ap.idioma = g.lingua;
    if (g.fuso < 0) g.fuso = fusoDoIdioma();
    strlcpy(ap.fuso, fusos::fuso(g.fuso).zona, sizeof(ap.fuso));
    // Sem Wi-Fi no setup, a hora automática fica desligada (9.5).
    ap.horaAutomatica = g.wifiOk;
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
    // Passo 7: as atualizações, só nesta primeira instalação e com Wi-Fi.
    if (g.wifiOk && conta >= 0) passoAtualizacao();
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

namespace tela_setup {

void previaSenha() {
    Resultado r = passoSenha();
    memset(g.senha, 0, sizeof(g.senha));
    Serial.printf("[previa] senha: %s (nada foi gravado)\n", r == VOLTAR ? "voltou" : "confirmou");
}

void previaNome() {
    char nome[24] = "";
    Resultado r = passoNomeUsuario(nome, 20);
    Serial.printf("[previa] nome: %s (nada foi gravado)\n", r == VOLTAR ? "voltou" : "confirmou");
}

void previaAtualizacao() {
    // Espera o Wi-Fi das redes salvas, como a prévia do fuso.
    for (uint32_t t0 = millis(); millis() - t0 < 10000 && wifi::estado() != wifi::Estado::Conectado;) {
        wifi::atualizar();
        delay(50);
    }
    if (wifi::estado() != wifi::Estado::Conectado) { Serial.println("[previa] atualizacao: sem Wi-Fi"); return; }
    Serial.printf("[previa] atualizacao: %d instalado(s)\n", passoAtualizacao());
}

void previaFuso() {
    g_previa = true;
    // No boot o Wi-Fi conecta sozinho nas redes salvas: espera até 10 s para mostrar a lista.
    for (uint32_t t0 = millis(); millis() - t0 < 10000 && wifi::estado() != wifi::Estado::Conectado;) {
        wifi::atualizar();
        delay(50);
    }
    g.wifiOk = wifi::estado() == wifi::Estado::Conectado;
    Resultado r = g.wifiOk ? passoFusoLista() : passoHoraAtual();
    g_previa = false;
    Serial.printf("[previa] fuso (%s): %s (nada foi gravado)\n", g.wifiOk ? "lista" : "hora",
                  r == VOLTAR ? "voltou" : "confirmou");
}

void previaAparelho() {
    char nome[24] = "";
    Resultado r = passoAparelho(nome, 20);
    Serial.printf("[previa] aparelho: %s (nada foi gravado)\n", r == VOLTAR ? "voltou" : "concluiu");
}

}  // namespace tela_setup

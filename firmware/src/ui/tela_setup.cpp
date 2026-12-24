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
#include "../core/recuperacao.h"
#include "../core/wifi.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "ponteiro.h"
#include "seletor.h"
#include "cores.h"
#include "barra.h"
#include "campo.h"
#include "fundo.h"
#include "icone_alfa.h"
#include "linha.h"
#include "popup.h"
#include "texto.h"

namespace tela_setup {

namespace {

using idioma::T;
using idioma::tr;
using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

// --- Cores e medidas (seção 10, "Layout das telas da instalação") --------------------------
// As cores são as do modo e da cor escolhidos na própria instalação (Aparência e Cor): ficam na
// configuração de conta em memória, que o seletor, as caixas e os pop-ups já leem.
const cor::Tema& tema() { return cor::tema(config::conta().temaEscuro); }
uint16_t corFundo() { return tema().fundo; }
uint16_t corTexto() { return tema().texto; }
uint16_t corApagado() { return tema().apagado; }
Fundo fundoTela() { return Fundo::cor(corFundo()); }
constexpr uint16_t TEXTO_CAIXA = cor::CLARO.texto;  // as caixas de texto são sempre brancas

enum Resultado { VOLTAR = -1, FICAR = 0, AVANCAR = 1 };

// --- Dados reunidos pelo setup ------------------------------------------------------------
struct Dados {
    idioma::Lingua lingua = idioma::Lingua::En;
    bool escuro = false;
    uint16_t cor = cor::DESTAQUE;
    bool wifiOk = false;
    char nome[24] = "";
    char senha[33] = "";
    int fuso = -1;
    char aparelho[24] = "";
};
Dados g;

const char* L(const char* pt, const char* en, const char* es) {
    return idioma::atual() == idioma::Lingua::Pt ? pt : idioma::atual() == idioma::Lingua::Es ? es : en;
}

void aplicarAparencia() {
    config::conta().temaEscuro = g.escuro;
    config::conta().corBarra = g.cor;
    popup::temaEscuro(g.escuro);
}

// ==========================================================================================
// Componentes
// ==========================================================================================

bool ehCima(const teclado::Evento& ev) {
    return ev.tecla == Tecla::Cima || (ev.tecla == Tecla::Caractere && ev.c == ';');
}
bool ehBaixo(const teclado::Evento& ev) {
    return ev.tecla == Tecla::Baixo || (ev.tecla == Tecla::Caractere && ev.c == '.');
}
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
    bool semFoco = false;    // o foco está num botão (Pular): a lista fica sem seletor
    atalho::Marca marcas[8]; // só nas listas de opções (atalhosLista)

    void limpar() { n = 0; foco = topo = 0; selecionaveis = -1; semFoco = false; for (auto& m : marcas) m = atalho::Marca(); }
    int linhas() const { return 4; }
    void add(const char* s) {
        if (n < MAX_ITENS) strlcpy(itens[n++], s, sizeof(itens[0]));
    }
    int ultimoSelecionavel() const { return (selecionaveis < 0 ? n : selecionaveis) - 1; }
};
Lista g_lista;

void atalhosLista(Lista& l) {
    const char* nomes[8];
    const int n = l.n < 8 ? l.n : 8;
    for (int i = 0; i < n; i++) nomes[i] = l.itens[i];
    atalho::escolher(nomes, n, l.marcas);
}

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
constexpr int LISTA_Y = 46;  // 4 linhas, na linha de lista padrão (ui/linha.h)

void desenharLista(Lista& l) {
    const int x0 = WIFI_X - linha::ICONE_X;
    hal::tela().fillRect(WIFI_X - seletor::RECUO, LISTA_Y, 240 - (WIFI_X - seletor::RECUO), 4 * linha::PASSO, corFundo());
    for (int v = 0; v < 4; v++) {
        const int i = l.topo + v;
        if (i >= l.n) break;
        const bool status = l.selecionaveis >= 0 && i >= l.selecionaveis;
        const bool foco = i == l.foco && !l.semFoco && !status;
        char buf[48];
        cortarTexto(linha::fonte(foco), l.itens[i], buf, sizeof(buf), 232 - WIFI_X);
        linha::desenhar(nullptr, buf, x0, LISTA_Y + v * linha::PASSO, foco, status ? corApagado() : corTexto(), corFundo(),
                        i < 8 ? l.marcas[i].pos : -1, l.itens[i]);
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

void status(const char* txt, int y) {
    hal::tela().fillRect(0, y, 240, 16, corFundo());
    if (txt) texto::desenhar(fundoTela(), Fonte::R12, txt, 120, y, corApagado(), Alinha::Centro);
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
void telaFormulario(const uint8_t* icone, const char* titulo, bool info = true);

// O nome da tela no idioma em foco (2026-12-23), inclusive nos idiomas de pacote.
const char* palavraIdioma(idioma::Lingua l) {
    switch (l) {
        case idioma::Lingua::Pt: case idioma::Lingua::Es: return "Idioma";
        case idioma::Lingua::Fr: return "Langue";
        default: return "Language";
    }
}

Resultado passoIdioma() {
    Lista& l = g_lista;
    l.limpar();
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
    telaFormulario(su_idioma, palavraIdioma(ordem[l.foco]), false);
    atalhosLista(l);
    focar(l, l.foco);
    auto ir = [&](int novo) {
        focar(l, novo);
        texto::faixa(fundoTela(), Fonte::M14, palavraIdioma(ordem[l.foco]), 92, 22, 148, texto::altura(Fonte::M14), corTexto());
    };
    for (;;) {
        teclado::Evento ev = esperarTecla([] {});
        const int letra = atalho::achar(l.marcas, l.n, ev);
        if (letra >= 0) ir(letra);
        if (ehCima(ev)) ir(l.foco - 1);
        else if (ehBaixo(ev)) ir(l.foco + 1);
        else if (ev.tecla == Tecla::Enter || letra >= 0) {
            g.lingua = ordem[l.foco];
            idioma::definir(g.lingua);
            return AVANCAR;
        }
    }
}

// --- 1b. Boas-vindas (2026-12-19) ---------------------------------------------------------
// "Bem-Vindo" (Roboto 22, cor padrão) e "auriumOS" (Poppins Medium 12)
// no idioma escolhido, centralizados. Fade-in de 0,8 s, 2 s parada e fade-out de 0,8 s.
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
    const uint16_t COR_TITULO = seletor::cor(), COR_MARCA = corApagado();
    constexpr int PASSOS = 16;               // 16 x 50 ms = 0,8 s
    const char* titulo = idioma::atual() == idioma::Lingua::Pt   ? "Bem-Vindo"
                         : idioma::atual() == idioma::Lingua::Es ? "Bienvenido"
                                                                 : "Welcome";
    hal::tela().fillScreen(corFundo());
    auto quadro = [&](int k) {
        texto::desenhar(fundoTela(), Fonte::R22, titulo, 120, 47, misturar(corFundo(), COR_TITULO, k, PASSOS), Alinha::Centro);
        texto::desenhar(fundoTela(), Fonte::P12, "auriumOS", 120, 70, misturar(corFundo(), COR_MARCA, k, PASSOS), Alinha::Centro);
    };
    for (int k = 1; k <= PASSOS; k++) { quadro(k); esperarMs(50); }
    esperarMs(2000);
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

// Molde de todas as telas da instalação (2026-12-23): o ícone (até 56 px) centrado em (41, 62),
// o título em Roboto Medium 14 em x 92, o "i" no canto e, embaixo do ícone, um ponto por passo
// (os já feitos e o de agora na cor de destaque), como os da tela de carregamento.
constexpr int PASSOS_TOTAL = 8;
int g_passo = 0;  // o passo de agora, a partir de 1 (0 = sem os pontos)

void telaFormulario(const uint8_t* icone, const char* titulo, bool info) {
    auto& t = hal::tela();
    t.fillScreen(corFundo());
    if (icone) icone_alfa::desenhar(icone, 41 - icone[0] / 2, 62 - icone[1] / 2, fundoTela());
    if (info) icone_alfa::mascara(su_info, INFO_TAM, INFO_TAM, INFO_X, INFO_Y, corApagado(), corFundo());
    texto::desenhar(fundoTela(), Fonte::M14, titulo, 92, 22, corTexto());
    for (int i = 0; g_passo && i < PASSOS_TOTAL; i++)
        t.fillCircle(41 - (PASSOS_TOTAL - 1) * 4 + i * 8, 119, 2, i < g_passo ? seletor::cor() : tema().trilho);
}

void telaWifi() { telaFormulario(su_wifi, tituloWifi()); }

void focoInfo(bool focado) { seletor::desenharEm(INFO_X, INFO_Y + INFO_TAM / 2, focado, corFundo()); }

// 'letra': a posição da letra de atalho no nome (ui/atalho.h), ou -1.
void botaoWifi(idioma::T rotulo, bool focado, int letra = 0) {
    hal::tela().fillRect(140, 108, 100, 27, corFundo());
    // Topo em y = 113: a linha de base (sem letras com perna) fica em y = 125.
    texto::Caixa cx = texto::desenhar(fundoTela(), Fonte::M12, tr(rotulo), 230, 113, seletor::cor(), Alinha::Direita);
    atalho::sublinhar(Fonte::M12, tr(rotulo), letra, cx.x, 113, seletor::cor());
    if (focado) seletor::desenhar(cx.x, 113, Fonte::M12, true, corFundo());
}

// Pop-up de ajuda das telas de Wi-Fi (botão i ou Opt + I).
void ajudaWifi() {
    const char* titulo;
    const char* msg;
    switch (idioma::atual()) {
        case idioma::Lingua::Pt:
            titulo = "Como conectar";
            msg = "Escolha a sua rede: use ; para subir e . para descer, e aperte Enter no nome dela. "
                  "Depois, aperte Enter na caixa, digite a senha e aperte Enter de novo.\n"
                  "Letras sublinhadas: fora da caixa, aperte a letra para usar aquele bot\u00e3o.\n"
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
                  "Despu\u00e9s, pulsa Enter en el cuadro, escribe la contrase\u00f1a y pulsa Enter otra vez.\n"
                  "Letras subrayadas: fuera del cuadro, pulsa la letra para usar ese bot\u00f3n.\n"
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
                  "Next, press Enter on the box, type the password and press Enter again.\n"
                  "Underlined letters: outside the box, press the letter to use that button.\n"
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
    hal::tela().fillRect(FIM - 14, TOPO, 14, 10, corFundo());
    if (ligado) texto::desenhar(fundoTela(), Fonte::M8, "Fn", FIM, TOPO, corTexto(), Alinha::Direita);
}

// Molde de uma tela de formulário com uma caixa (senha do Wi-Fi, nome do usuário, criar a
// senha). Volta AVANCAR com Enter na caixa ou no Ok, VOLTAR com Esc ou no Voltar. Quem chama
// confere o conteúdo e chama de novo se precisar.
//
// A caixa abre só marcada pela seta (2026-12-23): o Enter começa a digitar. Enquanto não se
// digita, as letras sublinhadas dos botões e as setas (sem o Fn) valem. Digitando, o Enter
// confirma e o Esc para de digitar; as setas pedem o Fn.
//
// As setas andam pela tela: na caixa, → vai ao Ok, ↓ e ← ao Voltar, ↑ ao "i"; no Ok, ← volta à
// caixa, ↓ vai ao Voltar, ↑ ao "i"; no Voltar, ↑ e ← voltam à caixa; no "i", ↓ e ← voltam à caixa.
struct Formulario {
    const uint8_t* icone;
    const char* titulo;
    const char* subtitulo;
    void (*ajuda)();
    // Na última tela (nome do equipamento), o Concluir fica no canto, com o Voltar à
    // esquerda dele; o Concluir avança como o Ok.
    bool concluir;
    bool digitando;  // já abre digitando (repetir a senha, corrigir um erro)
};

// Os dois botões do canto da última tela: Concluir à direita (x = 230) e o Voltar 14 px
// antes dele, como os botões do pop-up.
void botoesConcluir(bool focoVoltar, bool focoConcluir, int letraVoltar, int letraConcluir) {
    hal::tela().fillRect(100, 108, 140, 27, corFundo());
    texto::Caixa c = texto::desenhar(fundoTela(), Fonte::M12, tr(T::Concluir), 230, 113, seletor::cor(), Alinha::Direita);
    texto::Caixa v = texto::desenhar(fundoTela(), Fonte::M12, tr(T::Voltar), c.x - 14, 113, seletor::cor(), Alinha::Direita);
    atalho::sublinhar(Fonte::M12, tr(T::Concluir), letraConcluir, c.x, 113, seletor::cor());
    atalho::sublinhar(Fonte::M12, tr(T::Voltar), letraVoltar, v.x, 113, seletor::cor());
    if (focoConcluir) seletor::desenhar(c.x, 113, Fonte::M12, true, corFundo());
    if (focoVoltar) seletor::desenhar(v.x, 113, Fonte::M12, true, corFundo());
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
    c.corTexto = TEXTO_CAIXA;
    Foco foco = Foco::Caixa;
    bool digitando = f.digitando;
    bool fn = teclado::fnFixado();
    const char* const nomes[3] = {tr(T::Ok), f.concluir ? tr(T::Concluir) : nullptr, tr(T::Voltar)};
    atalho::Marca marcas[3];
    atalho::escolher(nomes, 3, marcas);
    auto desenharFocos = [&] {
        hal::tela().fillRect(OK_X - seletor::RECUO, OK_Y, 30, 15, corFundo());
        seletor::desenharEm(WIFI_X, c.y + c.altura / 2, foco == Foco::Caixa, corFundo());
        texto::desenhar(fundoTela(), Fonte::M12, tr(T::Ok), OK_X, OK_Y, seletor::cor());
        atalho::sublinhar(Fonte::M12, tr(T::Ok), marcas[0].pos, OK_X, OK_Y, seletor::cor());
        if (foco == Foco::Ok) seletor::desenhar(OK_X, OK_Y, Fonte::M12, true, corFundo());
        if (f.concluir) botoesConcluir(foco == Foco::Voltar, foco == Foco::Concluir, marcas[2].pos, marcas[1].pos);
        else botaoWifi(idioma::T::Voltar, foco == Foco::Voltar, marcas[2].pos);
        focoInfo(foco == Foco::Info);
        const bool ativo = foco == Foco::Caixa && digitando;
        if (c.ativo != ativo) {
            c.ativo = ativo;
            c.revelando = false;
            desenharConteudo(c);
            campo::desenharDica(c);
        }
    };
    auto redesenhar = [&] {
        telaFormulario(f.icone, f.titulo);
        texto::desenhar(fundoTela(), Fonte::R12, f.subtitulo, WIFI_X, 46, corTexto());
        c.ativo = foco == Foco::Caixa && digitando;
        desenharCampo(c);
        campo::desenharDica(c);
        desenharFocos();
        indicadorFn(fn);
    };
    auto sair = [&](Resultado r) {
        g_optI = nullptr;
        c.revelando = false;
        return r;
    };
    auto ir = [&](Foco novo, bool digitar = false) {
        foco = novo;
        digitando = digitar;
        desenharFocos();
    };
    g_optI = [&] { f.ajuda(); redesenhar(); };
    redesenhar();
    for (;;) {
        teclado::Evento ev = esperarTecla([&] {
            piscar(c);
            if (teclado::fnFixado() != fn) indicadorFn(fn = teclado::fnFixado());
        });
        if (ev.ehEsc()) {
            if (!digitando) return sair(VOLTAR);
            ir(Foco::Caixa);
            continue;
        }
        if (ev.tecla == Tecla::Tab) {
            // Caixa → Ok → (Concluir →) Voltar → i → caixa.
            ir(foco == Foco::Caixa ? Foco::Ok : foco == Foco::Ok ? canto
               : foco == Foco::Concluir ? Foco::Voltar : foco == Foco::Voltar ? Foco::Info : Foco::Caixa);
            continue;
        }
        if (ev.tecla == Tecla::Enter) {
            if (foco == Foco::Voltar) return sair(VOLTAR);
            if (foco == Foco::Info) { f.ajuda(); redesenhar(); continue; }
            if (foco == Foco::Caixa && !digitando) { ir(Foco::Caixa, true); continue; }
            return sair(AVANCAR);
        }
        Tecla k = ev.tecla;
        if (!digitando) {
            k = ehCima(ev) ? Tecla::Cima : ehBaixo(ev) ? Tecla::Baixo : ehEsquerda(ev) ? Tecla::Esquerda
                : ehDireita(ev) ? Tecla::Direita : k;
            const int letra = atalho::achar(marcas, 3, ev);
            if (letra >= 0) return sair(letra == 2 ? VOLTAR : AVANCAR);
        }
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
        if (digitando) editar(c, ev);
    }
}

// --- Aparência, cor e restauração (2026-12-23) --------------------------------------------
// Telas de escolher um item com as setas (sem o Fn) e confirmar com Enter. O Voltar fica no
// canto; Tab passa itens → Voltar → i.
struct Selecao {
    const uint8_t* icone;  // nullptr: a tela desenha a dela
    const char* titulo;
    int n, colunas;
    void (*ajuda)();
    std::function<void(int foco, bool ativo)> itens;  // desenha os itens
    std::function<bool(int foco)> mudou;              // true = redesenhar a tela inteira
    const atalho::Marca* marcas;                      // as letras dos itens, quando eles têm nome
};

Resultado selecionar(const Selecao& s, int& foco) {
    enum class Onde { Itens, Voltar, Info };
    Onde onde = Onde::Itens;
    char usadas[8] = "";
    for (int i = 0; s.marcas && i < s.n && i < 7; i++) usadas[i] = s.marcas[i].letra;
    const char* const nomeVoltar = tr(T::Voltar);
    atalho::Marca volta;
    atalho::escolher(&nomeVoltar, 1, &volta, usadas);
    auto focos = [&] {
        s.itens(foco, onde == Onde::Itens);
        botaoWifi(T::Voltar, onde == Onde::Voltar, volta.pos);
        focoInfo(onde == Onde::Info);
    };
    auto redesenhar = [&] {
        telaFormulario(s.icone, s.titulo);
        focos();
    };
    auto sair = [&](Resultado r) { g_optI = nullptr; return r; };
    g_optI = [&] { s.ajuda(); redesenhar(); };
    redesenhar();
    for (;;) {
        const teclado::Evento ev = esperarTecla([] {});
        if (ev.ehEsc() || ev.tecla == Tecla::Del) return sair(VOLTAR);
        if (ev.tecla == Tecla::Tab) {
            onde = onde == Onde::Itens ? Onde::Voltar : onde == Onde::Voltar ? Onde::Info : Onde::Itens;
            focos();
            continue;
        }
        if (ev.tecla == Tecla::Enter) {
            if (onde == Onde::Voltar) return sair(VOLTAR);
            if (onde == Onde::Info) { s.ajuda(); redesenhar(); continue; }
            return sair(AVANCAR);
        }
        if (atalho::achar(&volta, 1, ev) == 0) return sair(VOLTAR);
        const int letra = s.marcas ? atalho::achar(s.marcas, s.n, ev) : -1;
        if (letra >= 0) {
            if (letra != foco) { foco = letra; if (s.mudou) s.mudou(foco); }
            return sair(AVANCAR);
        }
        const bool cima = ehCima(ev), baixo = ehBaixo(ev), esq = ehEsquerda(ev), dir = ehDireita(ev);
        if (onde != Onde::Itens) {
            if (cima || baixo || esq || dir) { onde = Onde::Itens; focos(); }
            continue;
        }
        int novo = foco;
        if (esq && foco > 0) novo--;
        else if (dir && foco < s.n - 1) novo++;
        else if (cima) {
            if (foco < s.colunas) { onde = Onde::Info; focos(); continue; }
            novo -= s.colunas;
        } else if (baixo) {
            if (foco + s.colunas >= s.n) { onde = Onde::Voltar; focos(); continue; }
            novo += s.colunas;
        }
        if (novo == foco) continue;
        foco = novo;
        if (s.mudou && s.mudou(foco)) redesenhar();
        else focos();
    }
}

void ajudaAparencia() {
    popup::mostrar(popup::Categoria::Info, L("Aparência", "Appearance", "Apariencia"),
                   L("Use as setas ( ; . , / ) para escolher e aperte Enter. Para ficar com o padrão, é só apertar Enter. A tela já muda enquanto você escolhe.\n"
                     "O modo vale para as janelas e os menus. A cor vale para a barra do alto, os botões e o que "
                     "está marcado.\n"
                     "Dá para trocar depois, em Configurações, Personalizar.\n"
                     "O Tab passa por Voltar e Informação.",
                     "Use the arrows ( ; . , / ) to choose and press Enter. To keep the default, just press Enter. The screen changes as you choose.\n"
                     "The mode applies to windows and menus. The color applies to the top bar, the buttons and "
                     "whatever is selected.\n"
                     "You can change it later, in Settings, Personalize.\n"
                     "Tab moves through Back and Information.",
                     "Usa las flechas ( ; . , / ) para elegir y pulsa Enter. Para dejar el valor inicial, solo pulsa Enter. La pantalla cambia mientras eliges.\n"
                     "El modo vale para las ventanas y los menús. El color vale para la barra de arriba, los "
                     "botones y lo que está marcado.\n"
                     "Puedes cambiarlo después, en Ajustes, Personalizar.\n"
                     "El Tab pasa por Volver e Información."));
}

// Uma janela em miniatura, com as cores de verdade: a barra, uma lista e uma chave ligada.
void miniatura(int x, int y, int w, int h, bool escuro, uint16_t corBarra, uint16_t destaque) {
    auto& t = hal::tela();
    const cor::Tema& c = cor::tema(escuro);
    t.fillRoundRect(x, y, w, h, 4, c.fundo);
    t.fillRoundRect(x, y, w, 12, 4, corBarra);
    t.fillRect(x, y + 7, w, 5, corBarra);
    t.fillCircle(x + w - 7, y + 5, 2, barra::corDoTexto(corBarra));
    for (int i = 0; y + 19 + i * 9 < y + h - 5; i++) {
        t.fillRect(x + 6, y + 18 + i * 9, 4, 4, i == 0 ? destaque : c.apagado);
        t.fillRect(x + 14, y + 19 + i * 9, w - (i == 0 ? 34 : 26), 2, c.texto);
    }
    t.fillRoundRect(x + w - 15, y + 17, 10, 6, 3, destaque);
    t.drawRoundRect(x, y, w, h, 4, c.linha);
}

// 2. Aparência: o modo claro ou escuro. A tela inteira já muda com a escolha.
Resultado passoModo() {
    constexpr int X[2] = {97, 169}, Y = 47, W = 60, H = 42;
    int foco = g.escuro;
    const char* const nomes[2] = {L("Claro", "Light", "Claro"), L("Escuro", "Dark", "Oscuro")};
    atalho::Marca marcas[2];
    atalho::escolher(nomes, 2, marcas);
    const Selecao s{su_aparencia, L("Aparência", "Appearance", "Apariencia"), 2, 2, ajudaAparencia,
        [&](int f, bool ativo) {
            auto& t = hal::tela();
            t.fillRect(88, Y - 4, 152, H + 26, corFundo());
            for (int i = 0; i < 2; i++) {
                miniatura(X[i], Y, W, H, i == 1, g.cor, seletor::corNoModo(g.cor, i == 1));
                if (i == f)  // continua marcado com o foco num botão
                    for (int k = 2; k <= 3; k++)
                        t.drawRoundRect(X[i] - k, Y - k, W + 2 * k, H + 2 * k, 4 + k, ativo ? seletor::cor() : corApagado());
                const auto cx = texto::desenhar(fundoTela(), linha::fonte(i == f), nomes[i], X[i] + W / 2, Y + H + 5,
                                                corTexto(), Alinha::Centro);
                atalho::sublinhar(linha::fonte(i == f), nomes[i], marcas[i].pos, cx.x, Y + H + 5, corTexto());
            }
        },
        [&](int f) { g.escuro = f == 1; aplicarAparencia(); return true; }, marcas};
    return selecionar(s, foco);
}

// 3. Cor da barra, dos botões e do que está marcado: as 18 cores de Personalizar. No lugar do
// ícone, uma janela em miniatura na cor escolhida.
Resultado passoCor() {
    constexpr int X = 100, Y = 48, PX = 21, PY = 19, LADO = 13;
    int foco = 0;
    for (int i = 0; i < 18; i++)
        if (cor::rgb(cor::PALETA[i]) == g.cor) foco = i;
    const Selecao s{nullptr, L("Cor do sistema", "System color", "Color del sistema"), 18, 6, ajudaAparencia,
        [&](int f, bool ativo) {
            auto& t = hal::tela();
            miniatura(11, 36, 60, 52, g.escuro, g.cor, seletor::cor());
            for (int i = 0; i < PASSOS_TOTAL && g_passo; i++)  // os pontos seguem a cor
                t.fillCircle(41 - (PASSOS_TOTAL - 1) * 4 + i * 8, 119, 2, i < g_passo ? seletor::cor() : tema().trilho);
            t.fillRect(X - 4, Y - 4, 6 * PX, 3 * PY, corFundo());
            for (int i = 0; i < 18; i++) {
                const int x = X + i % 6 * PX, y = Y + i / 6 * PY;
                t.fillRoundRect(x, y, LADO, LADO, 3, cor::rgb(cor::PALETA[i]));
                if (i >= 16) t.drawRoundRect(x, y, LADO, LADO, 3, tema().linha);  // o preto e o branco somem no fundo
                if (i == f) t.drawRoundRect(x - 3, y - 3, LADO + 6, LADO + 6, 5, ativo ? corTexto() : corApagado());
            }
        },
        [&](int f) { g.cor = cor::rgb(cor::PALETA[f]); aplicarAparencia(); return false; }};
    return selecionar(s, foco);
}

void ajudaRestaurar() {
    popup::mostrar(popup::Categoria::Info, L("Restaurar", "Restore", "Restaurar"),
                   L("Este aparelho já teve o Aurium e ainda guarda arquivos de antes.\n"
                     "Manter arquivos: o sistema é instalado de novo, e os documentos e os apps ficam. Dê à conta o "
                     "mesmo nome de antes para encontrar os documentos dela.\n"
                     "Apagar tudo: contas, documentos e apps saem da memória interna e do cartão. Outros arquivos "
                     "do cartão ficam.",
                     "This device had Aurium before and still holds earlier files.\n"
                     "Keep files: the system is installed again, and documents and apps stay. Give the account the "
                     "same name as before to find its documents.\n"
                     "Erase everything: accounts, documents and apps leave the internal storage and the card. "
                     "Other files on the card stay.",
                     "Este equipo ya tuvo Aurium y aún guarda archivos de antes.\n"
                     "Mantener archivos: el sistema se instala de nuevo, y los documentos y las apps se quedan. "
                     "Dale a la cuenta el mismo nombre de antes para encontrar sus documentos.\n"
                     "Borrar todo: las cuentas, los documentos y las apps salen de la memoria interna y de la "
                     "tarjeta. Los demás archivos de la tarjeta se quedan."));
}

// Só quando há dados de uma instalação anterior: manter os arquivos ou apagar tudo.
Resultado passoRestaurar(int& escolha) {
    const char* const op[2] = {L("Manter arquivos", "Keep files", "Mantener archivos"),
                               L("Apagar tudo", "Erase everything", "Borrar todo")};
    atalho::Marca marcas[2];
    atalho::escolher(op, 2, marcas);
    const Selecao s{su_restaurar, L("Restaurar", "Restore", "Restaurar"), 2, 1, ajudaRestaurar,
        [&](int f, bool ativo) {
            const char* d[2][2] = {{L("Só o sistema é novo;", "Only the system is new;", "Solo el sistema es nuevo;"),
                                    L("os seus arquivos ficam.", "your files stay.", "tus archivos siguen.")},
                                   {L("Contas, documentos e", "Accounts, documents and", "Cuentas, documentos y"),
                                    L("apps são apagados.", "apps are erased.", "apps se borran.")}};
            hal::tela().fillRect(WIFI_X - seletor::RECUO, 44, 240 - WIFI_X + seletor::RECUO, 64, corFundo());
            for (int i = 0; i < 2; i++) {
                linha::desenhar(nullptr, op[i], WIFI_X - linha::ICONE_X, 44 + i * linha::PASSO, i == f && ativo, corTexto(), corFundo(),
                                marcas[i].pos);
                texto::desenhar(fundoTela(), Fonte::R12, d[f][i], WIFI_X, 80 + i * 14, corApagado());
            }
        }, nullptr, marcas};
    return selecionar(s, escolha);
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
    Formulario f{su_wifi, tituloWifi(), nome, ajudaWifi, false};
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
        f.digitando = true;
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
            msg = "Aperte Enter na caixa, digite o seu nome e aperte Enter de novo. Ele aparece na tela de "
                  "bloqueio e pode ter acentos e espa\u00e7os.\n"
                  "Esta primeira conta \u00e9 de administrador: s\u00f3 ela instala apps e cria outras contas.\n"
                  "Letras sublinhadas: fora da caixa, aperte a letra para usar aquele bot\u00e3o.\n"
                  "O Tab passa por Ok, Voltar e Informa\u00e7\u00e3o.\n"
                  "Fn: um toque trava as fun\u00e7\u00f5es do Fn, como as setas (Fn + ; , . /); outro toque "
                  "destrava. Na caixa de texto, use o Fn para as setas.\n"
                  "Aa: segure o Aa junto com a letra para escrever em mai\u00fascula.\n"
                  "Opt + I abre esta ajuda a qualquer momento.";
            break;
        case idioma::Lingua::Es:
            titulo = "Nombre de la cuenta";
            msg = "Pulsa Enter en el cuadro, escribe tu nombre y pulsa Enter otra vez. Aparece en la pantalla de bloqueo "
                  "y puede tener tildes y espacios.\n"
                  "Esta primera cuenta es de administrador: solo ella instala apps y crea otras cuentas.\n"
                  "Letras subrayadas: fuera del cuadro, pulsa la letra para usar ese bot\u00f3n.\n"
                  "El Tab pasa por Ok, Volver e Informaci\u00f3n.\n"
                  "Fn: un toque bloquea las funciones del Fn, como las flechas (Fn + ; , . /); otro toque "
                  "las desbloquea. En el cuadro de texto, usa el Fn para las flechas.\n"
                  "Aa: mant\u00e9n pulsado Aa junto con la letra para escribir en may\u00fascula.\n"
                  "Opt + I abre esta ayuda en cualquier momento.";
            break;
        default:
            titulo = "Account name";
            msg = "Press Enter on the box, type your name and press Enter again. It appears on the lock screen and can "
                  "have accents and spaces.\n"
                  "This first account is an administrator: only it installs apps and creates other accounts.\n"
                  "Underlined letters: outside the box, press the letter to use that button.\n"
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
    const Formulario f{su_conta, tr(T::Nome), perfilAdministrador(), ajudaNome, false};
    for (;;) {
        const Resultado r = editarFormulario(f, c);
        if (r == AVANCAR && c.tam == 0) continue;  // vazio: o Enter não faz nada
        strlcpy(destino, c.buf, max + 1);
        return r;
    }
}

// --- 2. Wi-Fi: escolher a rede ------------------------------------------------------------
// Lista, 4 linhas a partir de x 101. "Pular" é um botão no canto e o
// "i" abre a ajuda. Tab: lista → Pular → i → lista. → (ou / e ?, sem o Fn) leva ao Pular;
// ← ou ↑ voltam para a lista.
void montarListaWifi(bool buscando) {
    Lista& l = g_lista;
    const bool semFoco = l.semFoco;
    l.limpar();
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
            const bool agora = wifi::buscando();
            if (agora && !buscando) {  // o sistema procurou de novo sozinho: a lista antiga não vale mais
                buscando = true;
                montarListaWifi(true);
                if (foco == Foco::Lista) foco = Foco::Pular;
                mostrarFoco();
            } else if (buscando && !agora) {  // a busca terminou: mostra as redes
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
            msg = "Aperte Enter na caixa, d\u00ea um nome a este aparelho e aperte Enter de novo. Sem nome, ele fica com o do modelo. "
                  "Ele ajuda a reconhecer o aparelho e pode ser trocado depois, em Configura\u00e7\u00f5es, "
                  "Sistema.\n"
                  "Embaixo do t\u00edtulo aparece o modelo deste aparelho.\n"
                  "Letras sublinhadas: fora da caixa, aperte a letra para usar aquele bot\u00e3o.\n"
                  "O Tab passa por Ok, Concluir e Informa\u00e7\u00e3o. O Esc volta para a tela anterior.\n"
                  "Fn: um toque trava as fun\u00e7\u00f5es do Fn, como as setas (Fn + ; , . /); outro toque "
                  "destrava. Na caixa de texto, use o Fn para as setas.\n"
                  "Aa: segure o Aa junto com a letra para escrever em mai\u00fascula.\n"
                  "Opt + I abre esta ajuda a qualquer momento.";
            break;
        case idioma::Lingua::Es:
            titulo = "Nombre del dispositivo";
            msg = "Pulsa Enter en el cuadro, ponle un nombre a este equipo y pulsa Enter otra vez. Sin nombre, usa el del modelo. Ayuda a "
                  "reconocer el equipo y puedes cambiarlo despu\u00e9s, en Ajustes, Sistema.\n"
                  "Debajo del t\u00edtulo aparece el modelo de este equipo.\n"
                  "Letras subrayadas: fuera del cuadro, pulsa la letra para usar ese bot\u00f3n.\n"
                  "El Tab pasa por Ok, Finalizar e Informaci\u00f3n. El Esc vuelve a la pantalla anterior.\n"
                  "Fn: un toque bloquea las funciones del Fn, como las flechas (Fn + ; , . /); otro toque "
                  "las desbloquea. En el cuadro de texto, usa el Fn para las flechas.\n"
                  "Aa: mant\u00e9n pulsado Aa junto con la letra para escribir en may\u00fascula.\n"
                  "Opt + I abre esta ayuda en cualquier momento.";
            break;
        default:
            titulo = "Device name";
            msg = "Press Enter on the box, give this device a name and press Enter again. Without a name, it uses the model's. It helps you "
                  "recognize the device and can be changed later, in Settings, System.\n"
                  "The model of this device appears under the title.\n"
                  "Underlined letters: outside the box, press the letter to use that button.\n"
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
    const Formulario f{su_aparelho, tr(T::Dispositivo), hal::nomeModelo(), ajudaAparelho, true};
    for (;;) {
        const Resultado r = editarFormulario(f, c);
        strlcpy(destino, c.buf, max + 1);
        if (r == AVANCAR && c.tam == 0) strlcpy(destino, hal::nomeModelo(), max + 1);  // sem nome: o modelo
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
                  "Aperte Enter na caixa, digite a senha e aperte Enter; depois digite de novo para "
                  "conferir.\n"
                  "A senha \u00e9 recomendada, mas opcional: deixe a caixa vazia e escolha Ok para "
                  "continuar sem senha. D\u00e1 para criar ou trocar depois, nas Configura\u00e7\u00f5es.\n"
                  "Cada letra aparece por 2 segundos e depois vira um ponto.\n"
                  "Letras sublinhadas: fora da caixa, aperte a letra para usar aquele bot\u00e3o.\n"
                  "O Tab passa por Ok, Voltar e Informa\u00e7\u00e3o.\n"
                  "Fn: um toque trava as fun\u00e7\u00f5es do Fn, como as setas (Fn + ; , . /); outro toque "
                  "destrava. Na caixa de texto, use o Fn para as setas.\n"
                  "Aa: segure o Aa junto com a letra para escrever em mai\u00fascula.\n"
                  "Opt + I abre esta ajuda a qualquer momento.";
            break;
        case idioma::Lingua::Es:
            titulo = "Contrase\u00f1a de la cuenta";
            msg = "Crea una contrase\u00f1a para proteger tu cuenta: se pide al encender y al desbloquear. "
                  "Pulsa Enter en el cuadro, escribe la contrase\u00f1a y pulsa Enter; despu\u00e9s escr\u00edbela otra vez "
                  "para comprobarla.\n"
                  "La contrase\u00f1a es recomendable, pero opcional: deja el cuadro vac\u00edo y elige Ok "
                  "para seguir sin contrase\u00f1a. Puedes crearla o cambiarla despu\u00e9s, en Ajustes.\n"
                  "Cada letra aparece 2 segundos y despu\u00e9s se convierte en un punto.\n"
                  "Letras subrayadas: fuera del cuadro, pulsa la letra para usar ese bot\u00f3n.\n"
                  "El Tab pasa por Ok, Volver e Informaci\u00f3n.\n"
                  "Fn: un toque bloquea las funciones del Fn, como las flechas (Fn + ; , . /); otro toque "
                  "las desbloquea. En el cuadro de texto, usa el Fn para las flechas.\n"
                  "Aa: mant\u00e9n pulsado Aa junto con la letra para escribir en may\u00fascula.\n"
                  "Opt + I abre esta ayuda en cualquier momento.";
            break;
        default:
            titulo = "Account password";
            msg = "Create a password to protect your account: it is asked when the device turns on and "
                  "when you unlock it. Press Enter on the box, type the password and press Enter; then type it again "
                  "to check it.\n"
                  "A password is recommended but optional: leave the box empty and choose Ok to go on "
                  "without one. You can create or change it later, in Settings.\n"
                  "Each letter shows for 2 seconds and then turns into a dot.\n"
                  "Underlined letters: outside the box, press the letter to use that button.\n"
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
    bool repetindo = false, digitando = false;
    for (;;) {
        const Formulario f{su_senha, tr(repetindo ? T::Repetir : T::Senha), perfilAdministrador(),
                           ajudaSenha, false, digitando};
        digitando = false;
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
            repetindo = digitando = true;
            continue;
        }
        const bool iguais = strcmp(primeira, c.buf) == 0;
        if (iguais) strlcpy(g.senha, primeira, sizeof(g.senha));
        memset(primeira, 0, sizeof(primeira));
        c.limpar();
        if (iguais) return AVANCAR;
        popup::mostrar(popup::Categoria::Erro, tr(T::SenhasNaoConferem), "");
        repetindo = false;
        digitando = true;
    }
}

// --- 5. Fuso horário (2026-12-19) ---------------------------------------------------------
// O molde das telas de formulário, com o ícone do globo e o título "Fuso horário".
// Com Wi-Fi: a lista de fusos ("UTC - Brasil −03:00"), já com o foco no fuso da rede (pelo
// IP; sem resposta, pelo idioma). Sem Wi-Fi: a hora atual em duas caixas (HH : MM); o fuso
// não faz diferença e a hora automática fica desligada.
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
        botaoWifi(idioma::T::Voltar, foco == Foco::Voltar, -1);  // aqui uma letra pula para o país
        focoInfo(foco == Foco::Info);
    };
    auto redesenhar = [&] {
        telaFormulario(su_relogio, tr(T::FusoHorario));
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
            char letra = atalho::dobrar(q);
            if (letra < 'a' || letra > 'z') continue;
            const int lng = idioma::indice();
            for (int i = 0; i < fusos::quantidade(); i++) {
                const char* pais = fusos::fuso(i).pais[lng];
                if (atalho::dobrar(pais) == letra) { focar(l, i); break; }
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
        c.corTexto = TEXTO_CAIXA;
        c.soNumeros = true;
        c.max = 2;
    }
    Foco foco = Foco::Hora;
    // As caixas só aceitam números: aqui as letras dos botões e as setas (sem o Fn) sempre valem.
    const char* const nomes[2] = {tr(T::Ok), tr(T::Voltar)};
    atalho::Marca marcas[2];
    atalho::escolher(nomes, 2, marcas);
    bool fn = teclado::fnFixado();
    auto desenharFocos = [&] {
        const bool naCaixa = foco == Foco::Hora || foco == Foco::Minuto;
        seletor::desenharEm(CX1, CY + CH / 2, naCaixa, corFundo());
        hal::tela().fillRect(OK_X - seletor::RECUO, OK_Y, 30, 15, corFundo());
        texto::desenhar(fundoTela(), Fonte::M12, tr(T::Ok), OK_X, OK_Y, seletor::cor());
        atalho::sublinhar(Fonte::M12, tr(T::Ok), marcas[0].pos, OK_X, OK_Y, seletor::cor());
        if (foco == Foco::Ok) seletor::desenhar(OK_X, OK_Y, Fonte::M12, true, corFundo());
        botaoWifi(idioma::T::Voltar, foco == Foco::Voltar, marcas[1].pos);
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
        telaFormulario(su_relogio, tr(T::FusoHorario));
        texto::desenhar(fundoTela(), Fonte::R12, tr(T::HoraAtual), WIFI_X, 46, corTexto());
        texto::desenhar(fundoTela(), Fonte::R12, ":", (CX1 + CW + CX2) / 2, CY + 4, corTexto(), Alinha::Centro);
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
        const int letra = atalho::achar(marcas, 2, ev);
        if (letra == 1) return sair(VOLTAR);
        if (letra == 0) { ev.tecla = Tecla::Enter; ir(Foco::Ok); }
        if (ehCima(ev)) ev.tecla = Tecla::Cima;
        else if (ehBaixo(ev)) ev.tecla = Tecla::Baixo;
        else if (ehEsquerda(ev)) ev.tecla = Tecla::Esquerda;
        else if (ehDireita(ev)) ev.tecla = Tecla::Direita;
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

}  // namespace

// --- Progresso: a atualização da instalação e a Recuperação -------------------------------
namespace progresso {
namespace {
constexpr int BARRA_X = 30, BARRA_Y = 93, BARRA_W = 180, BARRA_H = 8, STATUS_Y = 108;
int g_larguraFeita = 0;
}  // namespace

void abrir(const uint8_t* icone, const char* titulo) {
    auto& t = hal::tela();
    t.fillScreen(corFundo());
    icone_alfa::desenhar(icone, 120 - icone[0] / 2, 36 - icone[1] / 2, fundoTela());
    texto::desenhar(fundoTela(), Fonte::M14, titulo, 120, 68, corTexto(), Alinha::Centro);
    t.fillRoundRect(BARRA_X, BARRA_Y, BARRA_W, BARRA_H, BARRA_H / 2, tema().trilho);
    g_larguraFeita = 0;
}

void passo(float feito, const char* txt) {
    const int w = (int)(BARRA_W * (feito > 1 ? 1 : feito) + 0.5f);
    // A carga só cresce: desenhar a nova por cima da antiga não pisca.
    if (w > g_larguraFeita && w >= BARRA_H) {
        hal::tela().fillRoundRect(BARRA_X, BARRA_Y, w, BARRA_H, BARRA_H / 2, seletor::cor());
        g_larguraFeita = w;
    }
    if (txt) texto::faixa(fundoTela(), Fonte::R12, txt, 0, STATUS_Y, 240, 16, corApagado(), Alinha::Centro);
}

void fim() {
    passo(1, tr(T::TudoPronto));
    esperarMs(1500);
}
}  // namespace progresso

namespace {

// --- Atualização: só na instalação e com Wi-Fi --------------------------------------------
// Cada item (core/pacotes.h) ocupa uma parte igual da barra. A área de trabalho que vem depois
// já entra com o próprio fade.
struct Baixando { int item, total; int etapa; };

void aoBaixar(void* ctx, pacotes::Etapa etapa, size_t lido, size_t total) {
    Baixando& b = *(Baixando*)ctx;
    char txt[64];
    const bool nova = (int)etapa != b.etapa;
    b.etapa = (int)etapa;
    if (nova) {
        const T t = etapa == pacotes::Etapa::Baixando ? T::BaixandoItem
                    : etapa == pacotes::Etapa::Conferindo ? T::ConferindoItem : T::InstalandoItem;
        if (etapa == pacotes::Etapa::Conectando) strlcpy(txt, tr(T::Conectando), sizeof(txt));
        else snprintf(txt, sizeof(txt), tr(t), pacotes::item(b.item).nome);
    }
    const float f = etapa == pacotes::Etapa::Conectando ? 0 : etapa == pacotes::Etapa::Baixando ? (total ? 0.9f * lido / total : 0)
                    : etapa == pacotes::Etapa::Conferindo ? 0.9f : 0.95f;
    progresso::passo((b.item + f) / b.total, nova ? txt : nullptr);
    sistema::tick();
}

int passoAtualizacao() {
    // Sem o cartão não há o que baixar (CLAUDE.md 13.1): vai direto para a área de trabalho.
    bool algum = false;
    for (int i = 0; i < pacotes::quantidade(); i++) algum |= pacotes::cabe(pacotes::item(i));
    if (!algum) { Serial.println("[setup] sem o cartao: nada para baixar"); return 0; }
    progresso::abrir(su_atualizar, tr(T::Atualizando));
    Baixando b{0, pacotes::quantidade(), -1};
    int instalados = 0;
    for (; b.item < b.total; b.item++) {
        b.etapa = -1;
        if (!pacotes::cabe(pacotes::item(b.item)) || pacotes::apagado(pacotes::item(b.item))) continue;
        if (pacotes::instalar(pacotes::item(b.item), aoBaixar, &b)) {
            instalados++;
        } else {
            char txt[64];
            snprintf(txt, sizeof(txt), tr(T::FalhaItem), pacotes::item(b.item).nome);
            progresso::passo((b.item + 1.0f) / b.total, txt);
            esperarMs(2000);
        }
    }
    if (instalados) idioma::carregarInstalados();  // os idiomas novos já valem
    progresso::fim();
    Serial.printf("[setup] atualizacao: %d de %d item(ns) instalado(s)\n", instalados, b.total);
    return instalados;
}

// ==========================================================================================

// Os pontos embaixo do ícone seguem esta ordem; Restaurar não conta, porque quase nunca aparece.
enum class Passo { Idioma, Restaurar, Modo, Cor, Wifi, Nome, Senha, Fuso, Aparelho, Fim };

void marcarPasso(Passo p) {
    g_passo = p == Passo::Idioma ? 1 : p == Passo::Restaurar ? 0 : (int)p;
}

}  // namespace

int executar() {
    const ponteiro::Esconder semMouse;  // a instalação é só pelo teclado
    Serial.println("[setup] primeira inicializacao");
    g = Dados();
    idioma::definir(g.lingua);  // a tela 1 abre com o foco em English
    aplicarAparencia();
    char contaAntiga[32];
    bool perguntar = recuperacao::dadosAnteriores(contaAntiga, sizeof(contaAntiga));

    Passo p = Passo::Idioma;
    while (p != Passo::Fim) {
        Resultado r = FICAR;
        marcarPasso(p);
        switch (p) {
            case Passo::Idioma:
                passoIdioma();
                boasVindas();
                p = perguntar ? Passo::Restaurar : Passo::Modo;
                break;
            case Passo::Restaurar: {
                int escolha = 0;
                if (passoRestaurar(escolha) == VOLTAR) { p = Passo::Idioma; break; }
                if (escolha == 1) {
                    if (popup::mostrar(popup::Categoria::Decisao, L("Apagar tudo?", "Erase everything?", "¿Borrar todo?"),
                                       L("Não dá para desfazer.", "This can't be undone.", "No se puede deshacer."), true)
                        != popup::Escolha::Sim) break;
                    progresso::abrir(su_restaurar, L("Apagando tudo", "Erasing everything", "Borrando todo"));
                    recuperacao::apagarArquivos(progresso::passo);
                    progresso::fim();
                } else {
                    recuperacao::manterArquivos();
                    if (contaAntiga[0] && !g.nome[0]) {  // o mesmo nome encontra os documentos de antes
                        strlcpy(g.nome, contaAntiga, 21);
                        g.nome[0] = toupper(g.nome[0]);
                    }
                }
                perguntar = false;
                p = Passo::Modo;
                break;
            }
            case Passo::Modo: p = passoModo() == VOLTAR ? Passo::Idioma : Passo::Cor; break;
            case Passo::Cor: p = passoCor() == VOLTAR ? Passo::Modo : Passo::Wifi; break;
            case Passo::Wifi: p = passoWifi() == VOLTAR ? Passo::Cor : Passo::Nome; break;
            case Passo::Nome: p = passoNomeUsuario(g.nome, 20) == VOLTAR ? Passo::Wifi : Passo::Senha; break;
            case Passo::Senha: p = passoSenha() == VOLTAR ? Passo::Nome : Passo::Fuso; break;
            case Passo::Fuso:
                // Com Wi-Fi, a lista de fusos; sem Wi-Fi, a hora atual (o fuso não faz diferença).
                r = g.wifiOk ? passoFusoLista() : passoHoraAtual();
                p = r == VOLTAR ? Passo::Senha : Passo::Aparelho;
                break;
            case Passo::Aparelho: p = passoAparelho(g.aparelho, 20) == VOLTAR ? Passo::Fuso : Passo::Fim; break;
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
        prefs.temaEscuro = g.escuro;
        prefs.corBarra = g.cor;
        config::gravarConta(contas::conta(conta).id, prefs);
    }
    Serial.printf("[setup] pronto: conta %d, idioma %s, fuso %s, wifi %s\n", conta, config::codigo(g.lingua),
                  ap.fuso, g.wifiOk ? "conectado" : "pulado");
    // Passo 7: as atualizações, só nesta primeira instalação e com Wi-Fi.
    if (g.wifiOk && conta >= 0) passoAtualizacao();
    return conta;
}

// --- Prévias (testes): uma tela só, sem gravar nada ----------------------------------------
RTC_NOINIT_ATTR int g_previaPedida;

namespace {
const char* const PREVIAS[] = {"idioma", "wifi", "nome", "senha", "aparelho", "fuso", "atualizacao", "aparencia", "cor", "restaurar"};

// No boot o Wi-Fi conecta sozinho nas redes salvas: espera até 10 s.
bool esperarWifi() {
    for (uint32_t t0 = millis(); millis() - t0 < 10000 && wifi::estado() != wifi::Estado::Conectado;) {
        wifi::atualizar();
        delay(50);
    }
    return wifi::estado() == wifi::Estado::Conectado;
}
}  // namespace

int numeroDaPrevia(const char* nome) {
    for (int i = 0; i < (int)(sizeof(PREVIAS) / sizeof(PREVIAS[0])); i++)
        if (!strcmp(nome, PREVIAS[i])) return i + 1;
    return 0;
}

void previa(int qual) {
    const ponteiro::Esconder semMouse;
    const idioma::Lingua antes = idioma::atual();
    g = Dados();
    g.lingua = antes;
    g_previa = true;
    Resultado r = AVANCAR;
    char nome[24] = "";
    int escolha = 0;
    switch (qual) {
        case 1: marcarPasso(Passo::Idioma); passoIdioma(); boasVindas(); break;
        case 2: marcarPasso(Passo::Wifi); r = passoWifi(); break;
        case 3: marcarPasso(Passo::Nome); r = passoNomeUsuario(nome, 20); break;
        case 4: marcarPasso(Passo::Senha); r = passoSenha(); memset(g.senha, 0, sizeof(g.senha)); break;
        case 5: marcarPasso(Passo::Aparelho); r = passoAparelho(nome, 20); break;
        case 6: marcarPasso(Passo::Fuso); g.wifiOk = esperarWifi(); r = g.wifiOk ? passoFusoLista() : passoHoraAtual(); break;
        case 7: if (esperarWifi()) passoAtualizacao(); else r = VOLTAR; break;  // baixa e instala de novo
        case 8: marcarPasso(Passo::Modo); r = passoModo(); break;
        case 9: marcarPasso(Passo::Cor); r = passoCor(); break;
        case 10: marcarPasso(Passo::Restaurar); r = passoRestaurar(escolha); break;
        default: break;
    }
    g_previa = false;
    if (qual == 2) wifi::conectarSalvas();
    Serial.printf("[previa] %s: %s (nada foi gravado)\n", PREVIAS[qual - 1], r == VOLTAR ? "voltou" : "confirmou");
    config::entrarNaConta(nullptr);  // o idioma e as cores de antes
    idioma::definir(antes);
}

}  // namespace tela_setup

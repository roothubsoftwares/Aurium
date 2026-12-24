#include "cores.h"
#include "app_remote.h"

#include <Arduino.h>
#include "../core/arquivos.h"
#include "../core/config.h"
#include "../core/drives.h"
#include "../core/m5remote.h"
#include "../core/sistema.h"
#include "../core/tarefas.h"
#include "../core/usb_modo.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "atalho.h"
#include "barra.h"
#include "campo.h"
#include "icone_alfa.h"
#include "janela.h"
#include "linha.h"
#include "navegar.h"
#include "pedido_remoto.h"
#include "popup.h"
#include "remote_controle.h"
#include "ponteiro.h"
#include "seletor.h"
#include "texto.h"
#include "usb_pendrive.h"

// Aurium Remote no visual de 2026-12-23 (CLAUDE.md, seção 3, "Telas do Aurium Remote"): o ID em
// destaque e três ações, ver a tela de um PC, teclado e mouse, e o cartão como pendrive.

namespace app_remote {

namespace {

using janela::corFundo;
using janela::corTexto;
using janela::corValor;
using janela::L;
using m5remote::Estado;
using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

constexpr uint16_t VERDE = 0x3666, AMARELO = 0xFD40;

// Como uma tela de dentro do app terminou.
enum class Sub { Voltar, Minimizar, Bloquear };

const char* nomeSessao() { return m5remote::sessaoNome()[0] ? m5remote::sessaoNome() : m5remote::sessaoCom(); }

// --- Tela inicial -------------------------------------------------------------------------

enum Acao : int { VerTela, Entradas, Pendrive, N_ACOES };

// Tudo o que a tela inicial mostra; só o que mudou é redesenhado.
struct Inicio {
    Estado estado = Estado::Desligado;
    bool cabo = false, cartao = false;
    int foco = Entradas;      // a ação em foco
    bool naBarra = false;     // o foco subiu para o Minimizar e o Fechar
    bool operator==(const Inicio& o) const {
        return estado == o.estado && cabo == o.cabo && cartao == o.cartao && foco == o.foco && naBarra == o.naBarra;
    }
};

bool noAr(const Inicio& t) { return t.estado == Estado::Pronto; }
bool vale(const Inicio& t, int a) {
    return a == VerTela ? noAr(t) : a == Entradas ? t.cabo || noAr(t) : t.cabo && t.cartao;
}

const char* faltaRede(const Inicio& t) {
    return t.estado == Estado::SemWifi ? L("Conecte o Wi-Fi primeiro", "Connect to Wi-Fi first", "Conecta el Wi-Fi primero")
                                       : L("Espere a conexão", "Wait for the connection", "Espera la conexión");
}

// O nome da ação em foco, ou o que falta para ela valer.
const char* nomeAcao(const Inicio& t, int a) {
    const char* semCabo = L("Ligue o cabo USB num computador", "Plug the USB cable into a computer", "Conecta el cable USB a un ordenador");
    switch (a) {
        case VerTela:
            return noAr(t) ? L("Ver a tela de um PC", "See a PC screen", "Ver la pantalla de un PC") : faltaRede(t);
        case Entradas:
            return t.cabo    ? L("Teclado e mouse · pelo cabo", "Keyboard and mouse · cable", "Teclado y ratón · por cable")
                   : noAr(t) ? L("Teclado e mouse · pela internet", "Keyboard and mouse · internet", "Teclado y ratón · por internet")
                             : semCabo;
        default:
            return !t.cabo      ? semCabo
                   : !t.cartao ? L("Sem cartão SD no aparelho", "No SD card in the device", "Sin tarjeta SD en el dispositivo")
                               : L("Cartão como pendrive", "Card as a USB drive", "Tarjeta como pendrive");
    }
}

void desenharSituacao(const Inicio& t) {
    const char* s;
    uint16_t c = AMARELO;
    switch (t.estado) {
        case Estado::Pronto:
        case Estado::Pedido: s = L("Pronto para conectar", "Ready to connect", "Listo para conectar"); c = VERDE; break;
        case Estado::SemWifi: s = L("Sem Wi-Fi", "No Wi-Fi", "Sin Wi-Fi"); c = janela::corVermelho(); break;
        case Estado::Erro: s = L("Sem servidor, tentando de novo", "No server, trying again", "Sin servidor, reintentando"); c = janela::corVermelho(); break;
        default: s = L("Conectando…", "Connecting…", "Conectando…"); break;
    }
    hal::tela().fillRect(0, 57, 240, 16, corFundo());
    const int x = 120 - (texto::largura(Fonte::R12, s) + 9) / 2;
    hal::tela().fillSmoothCircle(x + 2, 64, 2, c);
    texto::desenhar(Fundo::cor(corFundo()), Fonte::R12, s, x + 9, 57, corTexto());
}

void desenharAcoes(const Inicio& t) {
    static const struct { const uint8_t* m; int lado; } ICONES[N_ACOES] = {{rm_pc, 24}, {rm_teclado, 26}, {rm_disco, 24}};
    for (int i = 0; i < N_ACOES; i++) {
        const int lado = ICONES[i].lado, x = 60 + 60 * i - lado / 2;
        const bool foco = i == t.foco && !t.naBarra;
        icone_alfa::mascara(ICONES[i].m, lado, lado, x, 94 - lado / 2,
                            !vale(t, i) ? cor::tema(janela::escuro()).trilho : foco ? seletor::cor() : corTexto(), corFundo());
        alvo::item(60 * i + 34, 79, 52, 31, 60 + 60 * i, 94);
        seletor::desenharEm(x, 94, foco, corFundo());
    }
    hal::tela().fillRect(0, 111, 240, 18, corFundo());
    texto::desenhar(Fundo::cor(corFundo()), Fonte::M12, nomeAcao(t, t.foco), 120, 112, corTexto(), Alinha::Centro);
}

atalho::Marca g_letra;  // a letra do botão Encerrar ou Cancelar

// Uma linha pequena, um nome grande e um botão: com um PC acessando e enquanto se espera o PC.
void desenharNome(const char* acima, const char* nome, const char* botao, bool foco = true) {
    janela::limpar();
    const Fundo f = Fundo::cor(corFundo());
    char s[48];
    janela::cortar(Fonte::R22, nome, s, sizeof(s), 220);
    texto::desenhar(f, Fonte::R12, acima, 120, 32, corValor(), Alinha::Centro);
    texto::desenhar(f, Fonte::R22, s, 120, 45, seletor::cor(), Alinha::Centro);
    atalho::escolher(&botao, 1, &g_letra);
    const int x = 120 - texto::largura(Fonte::M12, botao) / 2;
    texto::desenhar(f, Fonte::M12, botao, x, 88, seletor::cor());
    atalho::sublinhar(Fonte::M12, botao, g_letra.pos, x, 88, seletor::cor());
    seletor::desenhar(x, 88, Fonte::M12, foco, corFundo());
}

void desenharSessao(bool foco) {
    desenharNome(L("Acessado por", "Accessed by", "Accedido por"), nomeSessao(), L("Encerrar", "End", "Terminar"), foco);
}

void desenharTudo(const Inicio& t) {
    if (t.estado == Estado::EmSessao) { desenharSessao(!t.naBarra); return; }
    janela::limpar();
    const Fundo f = Fundo::cor(corFundo());
    texto::desenhar(f, Fonte::R12, L("Seu ID", "Your ID", "Tu ID"), 120, 19, corValor(), Alinha::Centro);
    char idf[12];
    m5remote::idFormatado(idf);
    texto::desenhar(f, Fonte::R22, idf, 120, 31, seletor::cor(), Alinha::Centro);
    hal::tela().drawFastHLine(12, 76, 216, janela::corLinha());
    desenharSituacao(t);
    desenharAcoes(t);
}

void perguntar() {
    char msg[160], de[12];
    snprintf(de, sizeof(de), "%.3s %.3s %.3s", m5remote::pedidoDe(), m5remote::pedidoDe() + 3, m5remote::pedidoDe() + 6);
    snprintf(msg, sizeof(msg),
             L("%s (ID %s) quer ver e controlar este aparelho.\nAceitar?",
               "%s (ID %s) wants to see and control this device.\nAccept?",
               "%s (ID %s) quiere ver y controlar este dispositivo.\n¿Aceptar?"),
             m5remote::pedidoNome()[0] ? m5remote::pedidoNome() : "PC", de);
    const auto r = popup::mostrar(popup::Categoria::Decisao, L("Pedido de acesso", "Access request", "Solicitud de acceso"),
                                  msg, true);
    const bool sim = r == popup::Escolha::Sim;
    char nome[33];
    strlcpy(nome, m5remote::pedidoNome(), sizeof(nome));
    const bool seguro = sim && pedido_remoto::perguntarSeguro(nome);
    m5remote::responder(sim, seguro);
}

// --- Acessar um PC ---------------------------------------------------------------------------

void formatarId(const char* in, char* out) {
    size_t o = 0;
    for (size_t i = 0; in[i] && o < 14; i++) {
        if (i == 3 || i == 6) out[o++] = ' ';
        out[o++] = in[i];
    }
    out[o] = 0;
}

const char* motivoTexto(const char* m) {
    if (!strcmp(m, "recusado")) return L("O PC recusou o acesso.", "The PC refused the access.", "El PC rechazó el acceso.");
    if (!strcmp(m, "offline")) return L("Esse PC não está disponível. Abra o Aurium Remote nele.", "That PC is not available. Open Aurium Remote on it.", "Ese PC no está disponible. Abre Aurium Remote en él.");
    if (!strcmp(m, "ocupado")) return L("Esse PC já está numa sessão.", "That PC is already in a session.", "Ese PC ya está en una sesión.");
    if (!strcmp(m, "voce_mesmo")) return L("Esse é o ID deste aparelho.", "That is this device's ID.", "Ese es el ID de este dispositivo.");
    if (!strcmp(m, "sem_ram")) return L("Sem memória para mostrar a tela do PC.", "Not enough memory to show the PC screen.", "Sin memoria para mostrar la pantalla del PC.");
    return L("Não foi possível conectar a esse ID.", "Could not connect to that ID.", "No se pudo conectar a ese ID.");
}

using namespace remote_controle;  // as entradas para o PC

void aviso(const char* s) {  // faixa escura no alto, por cima da imagem (o próximo quadro apaga)
    auto& t = hal::tela();
    const int w = texto::largura(Fonte::M12, s) + 12;
    t.fillRect(0, 0, w, 17, 0x0000);
    texto::desenhar(Fundo::cor(0x0000), Fonte::M12, s, 6, 2, 0xFFFF);
}

const char* textoAjudaPc() {
    return L("Opt + M: troca entre mouse e teclado.\n"
             "Mouse: ; . , / (ou as setas) movem o ponteiro; Enter clica; segurar Enter = botão direito; Espaço = duplo clique; G segura o botão (arrastar); W e S rolam; = e - aproximam e afastam.\n"
             "Teclado: as teclas digitam no PC; as setas, Enter, Del, Tab e Esc também vão.\n"
             "Opt + X encerra.",
             "Opt + M: switches between mouse and keyboard.\n"
             "Mouse: ; . , / (or the arrows) move the pointer; Enter clicks; hold Enter = right button; Space = double click; G holds the button (drag); W and S scroll; = and - zoom in and out.\n"
             "Keyboard: keys type on the PC; arrows, Enter, Del, Tab and Esc too.\n"
             "Opt + X ends.",
             "Opt + M: cambia entre ratón y teclado.\n"
             "Ratón: ; . , / (o las flechas) mueven el puntero; Enter hace clic; mantener Enter = botón derecho; Espacio = doble clic; G mantiene el botón (arrastrar); W y S desplazan; = y - acercan y alejan.\n"
             "Teclado: las teclas escriben en el PC; flechas, Enter, Del, Tab y Esc también.\n"
             "Opt + X termina.");
}

// Tela cheia com a tela do PC. Volta quando a sessão acaba. true = pediram para bloquear.
bool visualizar() {
    auto& t = hal::tela();
    t.fillScreen(0x0000);
    char s[64];
    snprintf(s, sizeof(s), L("Conectado a %s", "Connected to %s", "Conectado a %s"),
             m5remote::sessaoNome()[0] ? m5remote::sessaoNome() : m5remote::sessaoCom());
    texto::desenhar(Fundo::cor(0x0000), Fonte::R12, s, 120, 50, 0xFFFF, Alinha::Centro);
    texto::desenhar(Fundo::cor(0x0000), Fonte::R12, L("Opt + I: como usar", "Opt + I: how to use", "Opt + I: cómo usar"), 120, 70, 0xA514, Alinha::Centro);

    bool modoMouse = true;
    int zoom = 2;          // 0 = tela inteira; 1, 2, 3 = 2x, 4x, 8x com o ponteiro no meio (o PC começa em 4x)
    bool segurando = false;
    uint32_t avisoAte = millis() + 2500;
    const char* textoAviso = L("Mouse", "Mouse", "Ratón");
    bool bloquear = false;
    int passos = 0;        // repetições seguidas da mesma seta (acelera o ponteiro)
    RatoUsb rato;          // um mouse USB move o ponteiro do PC

    while (m5remote::estado() == Estado::Vendo) {
        sistema::tick();
        rato.mandar();
        if (rato.usou()) modoMouse = false;  // com um mouse de verdade, as teclas ficam para escrever
        if (!modoMouse) teclado::marcarDigitacao();  // as letras vão para o PC
        if (sistema::bloqueioPendente()) { bloquear = true; m5remote::encerrarSessao(); break; }
        const uint8_t* jpg;
        size_t n;
        if (m5remote::quadro(jpg, n)) {
            t.drawJpg(jpg, n, 0, 0);
            m5remote::quadroDesenhado();
            if ((int32_t)(avisoAte - millis()) > 0) aviso(textoAviso);
        }
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo == teclado::Tipo::Atalho) {
                if (ev.c == 'x') {
                    m5remote::encerrarSessao();
                } else if (ev.c == 'm') {
                    modoMouse = !modoMouse;
                    textoAviso = modoMouse ? L("Mouse", "Mouse", "Ratón") : L("Teclado", "Keyboard", "Teclado");
                    avisoAte = millis() + 1500;
                    aviso(textoAviso);
                } else if (ev.c == 'i') {
                    popup::mostrar(popup::Categoria::Info, L("Acessar um PC", "Access a PC", "Acceder a un PC"), textoAjudaPc());
                }
                continue;
            }
            if (!modoMouse) { digitar(ev); continue; }
            if (ev.tipo == teclado::Tipo::MenuOpcoes) { mandarBotao(2, 2); continue; }
            // Setas com ou sem o Fn (; . , /).
            int dx = 0, dy = 0;
            switch (ev.tecla) {
                case Tecla::Cima: dy = -1; break;
                case Tecla::Baixo: dy = 1; break;
                case Tecla::Esquerda: dx = -1; break;
                case Tecla::Direita: dx = 1; break;
                case Tecla::Caractere:
                    if (ev.c == ';') dy = -1;
                    else if (ev.c == '.') dy = 1;
                    else if (ev.c == ',') dx = -1;
                    else if (ev.c == '/') dx = 1;
                    break;
                default: break;
            }
            if (dx || dy) {
                passos = ev.repeticao ? passos + 1 : 0;
                // Começa fino (2 px) e acelera segurando, até 32 px por repetição.
                const int passo = passos < 2 ? 2 : passos < 12 ? 2 + passos * 2 : 32;
                mandarMouse(dx * passo, dy * passo);
                continue;
            }
            switch (ev.tecla) {
                case Tecla::Enter: mandarBotao(1, 2); continue;
                case Tecla::Espaco: mandarBotao(1, 3); continue;
                case Tecla::Del:
                case Tecla::Tab:
                case Tecla::Esc: digitar(ev); continue;
                default: break;
            }
            if (ev.tecla != Tecla::Caractere) continue;
            const char c = ev.c | 0x20;  // minúscula
            if (c == 'g') {
                segurando = !segurando;
                mandarBotao(1, segurando ? 1 : 0);
                textoAviso = segurando ? L("Segurando", "Holding", "Manteniendo") : L("Mouse", "Mouse", "Ratón");
                avisoAte = millis() + 1500;
                aviso(textoAviso);
            } else if (c == 'w' || c == 's') {
                mandarRolagem(c == 'w' ? 1 : -1);
            } else if (ev.c == '=' || ev.c == '+' || ev.c == '-' || ev.c == '_') {
                zoom += (ev.c == '-' || ev.c == '_') ? -1 : 1;
                zoom = zoom < 0 ? 0 : zoom > 3 ? 3 : zoom;
                const uint8_t m[2] = {'Z', (uint8_t)zoom};
                m5remote::mandarEntrada(m, 2);
                static const char* const NOMES[] = {"1x", "2x", "4x", "8x"};
                textoAviso = NOMES[zoom];
                avisoAte = millis() + 1200;
                aviso(textoAviso);
            } else if (ev.ehEsc()) {
                mandarTecla(0x1B);
            }
        }
    }
    return bloquear;
}

// Sessão de teclado e mouse pela internet (também ao reabrir o app minimizado no meio dela).
Sub controlar() {
    switch (remote_controle::executar()) {
        case remote_controle::Fim::Bloquear: return Sub::Bloquear;
        case remote_controle::Fim::Minimizar: return Sub::Minimizar;
        default: break;
    }
    popup::mostrar(popup::Categoria::Info, L("Teclado e mouse", "Keyboard and mouse", "Teclado y ratón"),
                   L("Sessão encerrada.", "Session ended.", "Sesión terminada."));
    return Sub::Voltar;
}

const char* tituloDe(int acao) {
    return acao == Entradas ? L("Teclado e mouse", "Keyboard and mouse", "Teclado y ratón")
                            : L("Ver a tela de um PC", "See a PC screen", "Ver la pantalla de un PC");
}

void cabecalho(const char* s) {
    janela::limpar();
    janela::escrever(Fonte::M12, s, 4, 15, corTexto(), 226);
    hal::tela().drawFastHLine(0, 30, 240, janela::corLinha());
}

// Pede o acesso ao PC `id`, espera ele aceitar e abre a tela da sessão.
Sub conectarPc(const char* id, const char* nome, int acao) {
    if (!m5remote::pedir(id, acao == Entradas)) {
        popup::mostrar(popup::Categoria::Erro, tituloDe(acao), motivoTexto(""));
        return Sub::Voltar;
    }
    char idf[16];
    formatarId(id, idf);
    desenharNome(L("Esperando aceitar no PC", "Waiting for the PC to accept", "Esperando que el PC acepte"),
                 nome[0] ? nome : idf, L("Cancelar", "Cancel", "Cancelar"));
    while (m5remote::estado() == Estado::Pedindo) {
        sistema::tick();
        if (sistema::bloqueioPendente()) { m5remote::encerrarSessao(); return Sub::Bloquear; }
        barra::atualizar();
        teclado::Evento ev;
        while (teclado::proximo(ev))
            if (ev.tipo == teclado::Tipo::Tecla &&
                (ev.ehEsc() || ev.tecla == Tecla::Del || ev.tecla == Tecla::Enter || atalho::achar(&g_letra, 1, ev) == 0))
                m5remote::encerrarSessao();
    }
    if (m5remote::estado() == Estado::Vendo) {
        if (m5remote::soEntrada()) return controlar();
        if (visualizar()) return Sub::Bloquear;
        popup::mostrar(popup::Categoria::Info, tituloDe(acao), L("Sessão encerrada.", "Session ended.", "Sesión terminada."));
        return Sub::Voltar;
    }
    const char* m = m5remote::resultadoPedido();
    if (m[0]) popup::mostrar(popup::Categoria::Erro, tituloDe(acao), motivoTexto(m));
    return Sub::Voltar;
}

// A sessão chegou ou alguém pediu acesso: a tela inicial cuida.
bool chamaramAqui() { return m5remote::estado() == Estado::Pedido || m5remote::estado() == Estado::EmSessao; }

// A caixa para um ID novo. `id` recebe os 9 números; falso = desistiu (ou a tela tem de sair).
bool digitarId(int acao, char primeiro, char* id) {
    cabecalho(tituloDe(acao));
    const Fundo f = Fundo::cor(corFundo());
    campo::Campo c;
    c.soNumeros = true;
    c.max = 9;
    c.formatar = formatarId;
    c.xFixo = 55;
    c.y = 62;
    c.largura = 130;
    c.altura = 24;
    c.fonte = Fonte::R18;
    c.fundo = f;
    if (primeiro) { c.buf[0] = primeiro; c.buf[1] = 0; c.tam = 1; }
    texto::desenhar(f, Fonte::R12, L("ID do PC", "PC ID", "ID del PC"), 55, 44, corTexto());
    texto::desenhar(f, Fonte::R12, L("Enter conecta · Esc volta", "Enter connects · Esc goes back", "Enter conecta · Esc vuelve"),
                    120, 117, corValor(), Alinha::Centro);
    campo::desenharCampo(c);
    for (;;) {
        sistema::tick();
        if (sistema::bloqueioPendente() || chamaramAqui()) return false;
        barra::atualizar();
        campo::piscar(c);
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            if (ev.ehEsc() || (ev.tecla == Tecla::Del && !c.tam)) return false;
            if (ev.tecla == Tecla::Enter) {
                if (c.tam != 9) continue;
                strlcpy(id, c.buf, 10);
                return true;
            }
            if (campo::editar(c, ev)) campo::desenharConteudo(c);
        }
    }
}

// Escolher o PC: digitar um ID ou um dos que já se conectaram.
Sub escolherPc(int acao) {
    constexpr int Y0 = 35, PASSO = 20, VISIVEIS = 4;
    m5remote::Recente rec[m5remote::MAX_RECENTES];
    int n = m5remote::recentes(rec, m5remote::MAX_RECENTES);
    int sel = n ? 1 : 0, topo = 0;  // 0 = digitar; 1..n = um PC
    const char* digitar = L("Digitar um ID", "Type an ID", "Escribir un ID");
    atalho::Marca marca;
    atalho::escolher(&digitar, 1, &marca);

    auto lista = [&] {
        auto& t = hal::tela();
        if (sel > n) sel = n;
        if (sel < topo) topo = sel;
        if (sel >= topo + VISIVEIS) topo = sel - VISIVEIS + 1;
        if (topo > max(0, n + 1 - VISIVEIS)) topo = max(0, n + 1 - VISIVEIS);
        t.fillRect(0, 31, 240, 85, corFundo());
        for (int i = topo; i <= n && i < topo + VISIVEIS; i++) {
            const int y = Y0 + (i - topo) * PASSO;
            if (!i) {
                linha::desenhar(mn_renomear, digitar, 0, y, sel == 0, corTexto(), corFundo(), marca.pos);
                continue;
            }
            const auto& r = rec[i - 1];
            char idf[16], nome[40];
            formatarId(r.id, idf);
            janela::cortar(linha::fonte(i == sel), r.nome[0] ? r.nome : "PC", nome, sizeof(nome), r.seguro ? 112 : 126);
            const auto c = linha::desenhar(ps_bloqueio, nome, 0, y, i == sel, corTexto(), corFundo());
            if (r.seguro) icone_alfa::mascara(rm_seguro, 10, 10, c.x + c.w + 4, y + 2, corValor(), corFundo());
            texto::desenhar(Fundo::cor(corFundo()), Fonte::R12, idf, 228, y, corValor(), Alinha::Direita);
        }
        if (!n)
            texto::desenhar(Fundo::cor(corFundo()), Fonte::R12,
                            L("Os PCs que se conectarem ficam aqui.", "PCs that connect stay here.", "Los PC que se conecten quedan aquí."),
                            14, Y0 + 2 * PASSO, corValor());
        if (n + 1 > VISIVEIS) {
            const int alt = 80 * VISIVEIS / (n + 1);
            t.fillRoundRect(233, 34, 3, 80, 1, cor::tema(janela::escuro()).trilho);
            t.fillRoundRect(233, 34 + (80 - alt) * topo / (n + 1 - VISIVEIS), 3, alt, 1, corTexto());
        }
        t.fillRect(0, 116, 240, 17, corFundo());
        texto::desenhar(Fundo::cor(corFundo()), Fonte::R12,
                        sel ? L("Enter conecta · Del esquece", "Enter connects · Del forgets", "Enter conecta · Del olvida")
                            : L("Enter digita · Esc volta", "Enter types · Esc goes back", "Enter escribe · Esc vuelve"),
                        14, 117, corValor());
    };
    auto tudo = [&] { cabecalho(tituloDe(acao)); lista(); };
    auto conectar = [&](const char* id, const char* nome) {
        const Sub r = conectarPc(id, nome, acao);
        n = m5remote::recentes(rec, m5remote::MAX_RECENTES);  // pode ter entrado um PC novo
        return r;
    };
    tudo();
    for (;;) {
        sistema::tick();
        if (sistema::bloqueioPendente()) return Sub::Bloquear;
        if (chamaramAqui()) return Sub::Voltar;
        barra::atualizar();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            char primeiro = 0;
            if (ev.tecla == Tecla::Caractere && ev.c >= '0' && ev.c <= '9') { primeiro = ev.c; sel = 0; }
            const Tecla k = primeiro || atalho::achar(&marca, 1, ev) == 0 ? (sel = 0, Tecla::Enter) : janela::seta(ev);
            if (k == Tecla::Esc || k == Tecla::Esquerda) return Sub::Voltar;
            if (k == Tecla::Del && !sel) return Sub::Voltar;
            const int antes = sel;
            if (k == Tecla::Cima && sel) sel--;
            else if (k == Tecla::Baixo && sel < n) sel++;
            else if (k == Tecla::Tab) sel = (sel + 1) % (n + 1);
            if (sel != antes) { lista(); continue; }
            if (k == Tecla::Enter) {
                char id[10] = "", nome[33] = "";
                if (sel) {
                    strlcpy(id, rec[sel - 1].id, sizeof(id));
                    strlcpy(nome, rec[sel - 1].nome, sizeof(nome));
                } else if (!digitarId(acao, primeiro, id)) {
                    if (sistema::bloqueioPendente()) return Sub::Bloquear;
                    tudo();
                    continue;
                }
                const Sub r = conectar(id, nome);
                if (r != Sub::Voltar) return r;
                tudo();
            } else if (k == Tecla::Del) {
                const auto& r = rec[sel - 1];
                char msg[140], idf[16];
                formatarId(r.id, idf);
                snprintf(msg, sizeof(msg), L("Tirar \"%s\" (%s) da lista? Ele vai precisar pedir de novo.", "Remove \"%s\" (%s) from the list? It will have to ask again.", "¿Quitar \"%s\" (%s) de la lista? Tendrá que pedir otra vez."),
                         r.nome[0] ? r.nome : "PC", idf);
                if (popup::mostrar(popup::Categoria::Decisao, L("Esquecer PC", "Forget PC", "Olvidar PC"), msg) == popup::Escolha::Sim) {
                    m5remote::esquecerPc(r.id);
                    n = m5remote::recentes(rec, m5remote::MAX_RECENTES);
                }
                tudo();
            }
        }
    }
}

// Enter numa das três ações.
Sub abrir(const Inicio& t) {
    if (!vale(t, t.foco)) {
        popup::mostrar(popup::Categoria::Info, "Aurium Remote",
                       t.foco == Entradas ? L("Ligue o cabo USB num computador, ou conecte o Wi-Fi para usar pela internet.",
                                              "Plug the USB cable into a computer, or connect to Wi-Fi to use it over the internet.",
                                              "Conecta el cable USB a un ordenador, o el Wi-Fi para usarlo por internet.")
                                          : nomeAcao(t, t.foco));
        return Sub::Voltar;
    }
    if (t.foco == Pendrive) return usb_pendrive::executar() ? Sub::Bloquear : Sub::Voltar;
    if (t.foco == Entradas && t.cabo) {
        switch (remote_controle::executarPeloCabo()) {
            case remote_controle::Fim::Bloquear: return Sub::Bloquear;
            case remote_controle::Fim::Minimizar: return Sub::Minimizar;
            case remote_controle::Fim::Falhou:
                popup::mostrar(popup::Categoria::Erro, tituloDe(Entradas),
                               L("Não foi possível usar o cabo como teclado.", "Could not use the cable as a keyboard.",
                                 "No se pudo usar el cable como teclado."));
            default: return Sub::Voltar;
        }
    }
    return escolherPc(t.foco);
}

// --- Minimizar (seção 7) --------------------------------------------------------------------
// O app não tem o que guardar: o state.json só diz que ele está aberto (barra e Visão de
// tarefas). A sessão em si fica no serviço (core/m5remote).

void salvarMinimizado() {
    if (!config::idConta()[0]) return;
    char pasta[80], arq[96], resumo[64];
    snprintf(pasta, sizeof(pasta), "/usuarios/%s/tmp/remote", config::idConta());
    snprintf(arq, sizeof(arq), "%s/state.json", pasta);
    arquivos::criarPastas(pasta);
    File f = drives::de(arq).open(arq, FILE_WRITE);
    if (!f) { Serial.println("[remote] nao gravou o estado"); return; }
    f.print("{}");
    f.close();
    const Estado e = m5remote::estado();
    if (e == Estado::EmSessao) snprintf(resumo, sizeof(resumo), L("Acessado por %s", "Accessed by %s", "Accedido por %s"), nomeSessao());
    else if (e == Estado::Vendo && m5remote::soEntrada()) snprintf(resumo, sizeof(resumo), L("Controlando %s", "Controlling %s", "Controlando %s"), nomeSessao());
    else resumo[0] = 0;
    tarefas::registrar(config::idConta(), "remote", resumo);
}

void apagarMinimizado() {
    if (!config::idConta()[0]) return;
    char pasta[80];
    snprintf(pasta, sizeof(pasta), "/usuarios/%s/tmp/remote", config::idConta());
    if (drives::montado(pasta) && drives::existe(pasta)) arquivos::apagarRecursivo(pasta);
    tarefas::remover(config::idConta(), "remote");
}

}  // namespace

Saida executar() {
    apagarMinimizado();
    m5remote::ligar(true);
    barra::definirJanela(true);
    enum class Fim { Nao, Fechar, Minimizar, Bloquear } fim = Fim::Nao;
    Inicio t;
    bool fechar = false;  // com o foco na barra: Fechar (ou Minimizar)
    auto olhar = [&] {
        t.estado = m5remote::estado();
        t.cabo = usb_modo::cabo();
        t.cartao = hal::sdMontado();
    };
    auto naBarra = [&](bool sim, bool f = false) {
        t.naBarra = sim;
        fechar = f;
        barra::Foco b;
        b.item = !sim ? barra::Item::Nenhum : f ? barra::Item::Fechar : barra::Item::Minimizar;
        barra::definirFoco(b);
    };
    auto depois = [&](Sub r) {  // de volta de uma tela de dentro
        if (r == Sub::Bloquear) fim = Fim::Bloquear;
        else if (r == Sub::Minimizar) fim = Fim::Minimizar;
        else { olhar(); desenharTudo(t); }
    };
    olhar();
    t.foco = t.cabo ? Entradas : VerTela;
    bool eraSessao = t.estado == Estado::EmSessao;
    if (t.estado == Estado::Vendo && m5remote::soEntrada()) depois(controlar());
    else desenharTudo(t);
    Inicio naTela = t;
    while (fim == Fim::Nao) {
        sistema::tick();
        if (sistema::bloqueioPendente()) { fim = Fim::Bloquear; break; }
        barra::atualizar();
        olhar();
        // Um PC começou a acessar o aparelho: o app sai da frente sozinho.
        if (t.estado == Estado::EmSessao && !eraSessao) { fim = Fim::Minimizar; break; }
        eraSessao = t.estado == Estado::EmSessao;
        if (t.estado == Estado::Pedido) {
            perguntar();
            naBarra(false);
            olhar();
            desenharTudo(t);
            naTela = t;
            continue;
        }
        teclado::Evento ev;
        while (fim == Fim::Nao && teclado::proximo(ev)) {
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            const bool sessao = t.estado == Estado::EmSessao;
            Tecla k = janela::seta(ev);
            if (sessao && atalho::achar(&g_letra, 1, ev) == 0) { naBarra(false); k = Tecla::Enter; }
            if (t.naBarra) {
                if (k == Tecla::Esquerda) naBarra(true, false);
                else if (k == Tecla::Direita || (k == Tecla::Tab && !fechar)) naBarra(true, true);
                else if (k == Tecla::Tab || k == Tecla::Baixo || k == Tecla::Esc || k == Tecla::Del) naBarra(false);
                else if (k == Tecla::Enter) fim = fechar ? Fim::Fechar : Fim::Minimizar;
                continue;
            }
            if (k == Tecla::Esc || k == Tecla::Del) fim = Fim::Fechar;
            else if (k == Tecla::Cima) naBarra(true);
            else if (k == Tecla::Tab) { if (sessao || t.foco == N_ACOES - 1) naBarra(true); else t.foco++; }
            else if (k == Tecla::Enter && sessao) m5remote::encerrarSessao();
            else if (k == Tecla::Enter) { depois(abrir(t)); naTela = t; }
            else if (k == Tecla::Esquerda && t.foco) t.foco--;
            else if (k == Tecla::Direita && t.foco < N_ACOES - 1) t.foco++;
        }
        if (fim != Fim::Nao || t == naTela) continue;
        if (t.estado == Estado::EmSessao || naTela.estado == Estado::EmSessao) desenharTudo(t);
        else {
            if (t.estado != naTela.estado) desenharSituacao(t);
            desenharAcoes(t);
        }
        naTela = t;
    }
    // Um atalho ou a barra pediram outra tela: o app fica nos abertos.
    if (navegar::fechando()) fim = Fim::Fechar;  // o Fechar da barra, com o mouse
    else if (fim == Fim::Bloquear && navegar::pendente()) fim = Fim::Minimizar;
    barra::definirFoco({});
    barra::definirJanela(false);
    if (fim == Fim::Minimizar) salvarMinimizado();
    Serial.printf("[remote] app %s\n", fim == Fim::Minimizar ? "minimizado" : fim == Fim::Bloquear ? "fechado (bloquear)" : "fechado");
    // Sem sessão e sem computadores seguros, sai do servidor e devolve a RAM do TLS.
    m5remote::ligar(false);
    return fim == Fim::Bloquear ? Saida::Bloquear : Saida::Fechar;
}

}  // namespace app_remote

#include "app_mensagens.h"

#include <Arduino.h>
#include <vector>
#include "../core/bluetooth.h"
#include "../core/config.h"
#include "../core/mensagens.h"
#include "../core/registro.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "barra.h"
#include "campo.h"
#include "cores.h"
#include "estilo.h"
#include "janela.h"
#include "ponteiro.h"
#include "seletor.h"
#include "tela_notificacoes.h"
#include "texto.h"

namespace app_mensagens {

namespace {

using janela::L;
using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

constexpr int X = 42, FIM = 228, BALAO = 190, MARGEM = 6;

enum class Sub : uint8_t { Lista, Sair };  // para onde ir depois da conversa

uint16_t g_aberta = 0;   // a conversa na tela, para o Minimizar
uint16_t g_proxima = 0;  // outra conversa pedida com o app já aberto (Notificações)

int A() { return barra::altura(); }
int linhaY() { return A() + estilo::altInfo(); }  // a linha embaixo do cabeçalho
int altTexto() { return texto::altura(estilo::leitura()); }

void cabecalho(const char* titulo, const char* direita, int32_t bola = -1) {
    auto& t = hal::tela();
    const uint16_t fd = janela::corFundo();
    const Fundo f = Fundo::cor(fd);
    t.fillRect(0, A(), 240, linhaY() - A(), fd);
    t.drawFastHLine(0, linhaY(), 240, janela::corLinha());
    const int w = texto::largura(estilo::leitura(), direita);
    texto::desenhar(f, estilo::leitura(), direita, 234, A(), janela::corValor(), Alinha::Direita);
    if (bola >= 0) t.fillCircle(234 - w - 7, A() + estilo::altInfo() / 2 + 1, 2, (uint16_t)bola);
    char b[80];
    janela::cortar(estilo::info(), titulo, b, sizeof(b), 234 - w - 12 - 5);
    texto::desenhar(f, estilo::info(), b, 5, A(), janela::corTexto());
}

// --- A lista de conversas --------------------------------------------------------------------

struct Lista {
    int foco = 0, topo = 0;
    bool naBarra = false;
};

int passo() { return 2 * estilo::altInfo() + 3; }
int visiveis() { return (135 - linhaY() - 4) / passo(); }

void cabecalhoLista() {
    const bool tem = bluetooth::estado() == bluetooth::Estado::Conectado;
    cabecalho(L("Mensagens", "Messages", "Mensajes"),
              tem ? L("Celular conectado", "Phone connected", "Móvil conectado") : L("Sem o celular", "No phone", "Sin el móvil"),
              tem ? 0x3666 : 0xA514);
}

void desenharLista(Lista& v) {
    auto& t = hal::tela();
    const uint16_t fd = janela::corFundo(), fraco = janela::corValor();
    const Fundo f = Fundo::cor(fd);
    const int y0 = linhaY() + 1, n = mensagens::quantidade(), vis = visiveis();
    t.fillRect(0, y0, 240, 135 - y0, fd);
    if (!n) {
        const bool recebe = bluetooth::ligado() && config::conta().mensagens;
        texto::desenhar(f, estilo::info(), L("Nenhuma mensagem", "No messages", "Sin mensajes"), 120, 62, janela::corTexto(), Alinha::Centro);
        texto::desenhar(f, estilo::leitura(),
                        recebe ? L("As do celular aparecem aqui", "New phone messages show up here", "Los nuevos del móvil salen aquí")
                               : L("Para receber: Opt + B", "To receive them: Opt + B", "Para recibirlos: Opt + B"),
                        120, 62 + estilo::altInfo() + 3, fraco, Alinha::Centro);
        return;
    }
    v.foco = constrain(v.foco, 0, n - 1);
    if (v.foco < v.topo) v.topo = v.foco;
    if (v.foco >= v.topo + vis) v.topo = v.foco - vis + 1;
    v.topo = constrain(v.topo, 0, max(0, n - vis));
    for (int k = 0; k < vis && v.topo + k < n; k++) {
        const auto& c = mensagens::conversa(v.topo + k);
        const int y = y0 + 3 + k * passo(), cy = y + estilo::altInfo();
        disco(c.app, c.nome, 25, cy);
        char h[12], b[160];
        tela_notificacoes::hora(c.quando, h, sizeof(h));
        texto::desenhar(f, estilo::leitura(), h, FIM, y, fraco, Alinha::Direita);
        janela::cortar(estilo::info(), c.nome, b, sizeof(b), FIM - X - 8 - texto::largura(estilo::leitura(), h));
        texto::desenhar(f, estilo::info(), b, X, y, janela::corTexto());
        // A última mensagem; a que ainda não foi aberta fica na cor do texto.
        const auto& m = mensagens::mensagem(c.chave, mensagens::quantas(c.chave) - 1);
        String s = m.minha ? L("Você: ", "You: ", "Tú: ") : "";
        s += m.texto;
        s.replace('\n', ' ');
        if (s.length() > 140) {  // sem cortar um acento no meio
            int z = 140;
            while (z && ((uint8_t)s[z] & 0xC0) == 0x80) z--;
            s.remove(z);
        }
        janela::cortar(estilo::leitura(), s.c_str(), b, sizeof(b), FIM - X);
        texto::desenhar(f, estilo::leitura(), b, X, y + estilo::altInfo() - 1, c.nova ? janela::corTexto() : fraco);
        alvo::item(0, y - 2, 232, passo(), 25, cy);
        if (!v.naBarra && v.topo + k == v.foco) seletor::desenharEm(16, cy, true, fd);
    }
    if (n > vis) {
        const int alt = 135 - y0 - 9, alca = max(10, alt * vis / n);
        t.fillRoundRect(233, y0 + 4, 3, alt, 1, cor::tema(janela::escuro()).trilho);
        t.fillRoundRect(233, y0 + 4 + (alt - alca) * v.topo / (n - vis), 3, alca, 1, janela::corTexto());
    }
}

// --- Uma conversa ------------------------------------------------------------------------------

struct Linha {
    int16_t msg, y;          // de qual mensagem; y a partir do começo da conversa
    uint16_t de, tam;        // o pedaço do texto
};

struct Tela {
    uint16_t chave;
    std::vector<Linha> linhas;
    int altura = 0, rolagem = 0;  // rolagem: quanto do fim está escondido embaixo
    bool noEnviar = false, enviou = false, falhou = false;
    campo::Campo c;
};

int campoY() { return 135 - 4 - (estilo::altInfo() + 4); }
int fimConversa(const Tela& v) { return campoY() - 3 - (v.falhou ? altTexto() + 1 : 0); }

// Quebra por palavra (ou no meio, se uma palavra não cabe numa linha).
void quebrar(Tela& v) {
    v.linhas.clear();
    const Fonte f = estilo::leitura();
    const int n = mensagens::quantas(v.chave), h = altTexto();
    int y = 0;
    char b[404];
    for (int i = 0; i < n; i++) {
        const char* t = mensagens::mensagem(v.chave, i).texto;
        int p = 0;
        y += 1;
        do {
            int fim = p, ultimo = -1;
            for (;;) {
                if (!t[fim] || t[fim] == '\n') break;
                int prox = fim + 1;
                while (((uint8_t)t[prox] & 0xC0) == 0x80) prox++;
                memcpy(b, t + p, prox - p);
                b[prox - p] = 0;
                if (t[fim] == ' ') ultimo = fim;
                else if (texto::largura(f, b) > BALAO) {
                    if (ultimo > p) fim = ultimo;
                    else if (fim == p) fim = prox;
                    break;
                }
                fim = prox;
            }
            v.linhas.push_back({(int16_t)i, (int16_t)y, (uint16_t)p, (uint16_t)(fim - p)});
            y += h;
            p = fim;
            if (t[p] == ' ' || t[p] == '\n') p++;
        } while (t[p]);
        y += 4 + 4;  // a margem de baixo e o espaço até a próxima
    }
    if (v.enviou) y += h - 1;
    v.altura = y;
}

void desenharConversa(Tela& v) {
    auto& t = hal::tela();
    const Fonte fo = estilo::leitura();
    const uint16_t fd = janela::corFundo();
    const int y0 = linhaY() + 1, fim = fimConversa(v), cabe = fim - y0 - 4, h = altTexto();
    v.rolagem = constrain(v.rolagem, 0, max(0, v.altura - 4 - cabe));
    const int dy = y0 + 4 - (max(0, v.altura - 4 - cabe) - v.rolagem);
    t.setClipRect(0, y0, 240, fim - y0);
    t.fillRect(0, y0, 240, fim - y0, fd);
    char b[404];
    for (size_t i = 0; i < v.linhas.size();) {
        size_t j = i;
        int w = 0;
        const auto& m = mensagens::mensagem(v.chave, v.linhas[i].msg);
        auto pedaco = [&](const Linha& l) { memcpy(b, m.texto + l.de, l.tam); b[l.tam] = 0; };
        for (; j < v.linhas.size() && v.linhas[j].msg == v.linhas[i].msg; j++) {
            pedaco(v.linhas[j]);
            w = max(w, texto::largura(fo, b));
        }
        const int y = v.linhas[i].y - 1 + dy, alt = (j - i) * h + 5;
        if (y < fim && y + alt > y0) {
            w += 2 * MARGEM;
            const int x = m.minha ? FIM - w : 8;
            const uint16_t cx = m.minha ? seletor::cor() : janela::escuro() ? cor::rgb(0x3D434A) : cor::CLARO.faixa;
            const uint16_t ct = !m.minha ? janela::corTexto() : estilo::claro(cx) ? 0x0000 : 0xFFFF;
            t.fillRoundRect(x, y, w, alt, 4, cx);
            for (size_t k = i; k < j; k++) {
                const int ly = v.linhas[k].y + dy;
                if (ly >= fim || ly + h <= y0) continue;
                pedaco(v.linhas[k]);
                texto::desenhar(Fundo::cor(cx), fo, b, x + MARGEM, ly, ct);
            }
        }
        i = j;
    }
    if (v.enviou)
        texto::desenhar(Fundo::cor(fd), fo, L("Enviada ao celular", "Sent to phone", "Enviado al móvil"), FIM,
                        v.altura - 4 - h + dy, janela::corValor(), Alinha::Direita);
    t.clearClipRect();
    if (v.altura - 4 > cabe) {  // há mais: a barra de rolagem
        const int alt = fim - y0 - 6, total = v.altura - 4, alca = max(10, alt * cabe / total);
        t.fillRoundRect(233, y0 + 3, 3, alt, 1, cor::tema(janela::escuro()).trilho);
        t.fillRoundRect(233, y0 + 3 + (alt - alca) * (total - cabe - v.rolagem) / (total - cabe), 3, alca, 1, janela::corTexto());
    }
}

const char* enviar() { return L("Enviar", "Send", "Enviar"); }

void rodape(Tela& v, bool naBarra = false) {
    const uint16_t fd = janela::corFundo();
    const Fundo f = Fundo::cor(fd);
    const int y = fimConversa(v), cy = campoY() + v.c.altura / 2;
    hal::tela().fillRect(0, y, 240, 135 - y, fd);
    if (v.falhou)
        texto::desenhar(f, estilo::leitura(), L("Não enviada: sem o celular", "Not sent: no phone", "Sin enviar: falta el móvil"),
                        14, y + 1, janela::corVermelho());
    v.c.ativo = !v.noEnviar && !naBarra;
    campo::desenharCampo(v.c);
    const int x = 230 - texto::largura(estilo::info(), enviar());
    texto::desenhar(f, estilo::info(), enviar(), x, cy - estilo::altInfo() / 2, seletor::cor());
    alvo::item(x - 6, cy - 10, 240 - x + 6, 20, x + 8, cy);
    if (!naBarra) seletor::desenharEm(v.noEnviar ? x : 14, cy, true, fd);
}

void tudo(Tela& v) {
    const auto& c = mensagens::conversa(mensagens::indice(v.chave));
    janela::limpar();
    cabecalho(c.nome, c.app);
    quebrar(v);
    desenharConversa(v);
    rodape(v);
}

void mandar(Tela& v) {
    // Só espaços não é resposta.
    const char* p = v.c.buf;
    while (*p == ' ') p++;
    if (!*p) return;
    const bool foi = mensagens::responder(v.chave, p);
    registro::evento(foi ? "Respondeu uma mensagem" : "Resposta não enviada: sem o celular");
    v.enviou = foi;
    v.falhou = !foi;
    v.noEnviar = false;
    v.rolagem = 0;
    if (foi) { v.c.limpar(); campo::historico::reiniciar(&v.c); }
    tudo(v);
}

Sub conversar(uint16_t chave) {
    Tela v;
    v.chave = g_aberta = chave;
    v.c.max = mensagens::MAX_RESPOSTA;
    v.c.xFixo = 14;
    v.c.y = campoY();
    v.c.altura = estilo::altInfo() + 4;
    v.c.fonte = estilo::leitura();
    v.c.largura = 230 - texto::largura(estilo::info(), enviar()) - 10 - 14;
    v.c.fundo = Fundo::cor(janela::corFundo());
    strlcpy(v.c.buf, mensagens::rascunho(chave), sizeof(v.c.buf));
    v.c.tam = strlen(v.c.buf);
    mensagens::lida(chave);
    tudo(v);
    uint32_t mudou = mensagens::mudancas();
    // Guarda o que estava escrito, para voltar depois; vazio, esquece.
    struct Guardar {
        Tela& v;
        ~Guardar() { mensagens::guardarRascunho(v.c.tam ? v.chave : 0, v.c.buf); memset(v.c.buf, 0, sizeof(v.c.buf)); }
    } guardar{v};
    auto conferir = [&] {  // chegou algo com a conversa aberta
        if (mensagens::mudancas() == mudou) return false;
        mudou = mensagens::mudancas();
        if (mensagens::indice(chave) < 0) return true;  // saiu para dar lugar a outra
        const int antes = v.altura;
        const int n = mensagens::quantas(chave);
        if (n && !mensagens::mensagem(chave, n - 1).minha) v.enviou = false;
        quebrar(v);
        if (v.rolagem) v.rolagem += v.altura - antes;  // lendo as antigas: fica onde está
        mensagens::lida(chave);
        desenharConversa(v);
        return false;
    };
    for (;;) {
        sistema::tick();
        if (sistema::bloqueioPendente()) return Sub::Sair;
        barra::atualizar();
        if (conferir()) return Sub::Lista;
        if ((g_proxima = mensagens::tomarPedido())) {
            if (g_proxima != chave) return Sub::Lista;
            g_proxima = 0;
        }
        campo::piscar(v.c);
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            if (ev.ehEsc()) { g_aberta = 0; return Sub::Lista; }
            const Tecla k = v.noEnviar ? janela::seta(ev) : ev.tecla;  // na caixa, ; . , / são letras
            if (ev.tecla == Tecla::Enter) { mandar(v); mudou = mensagens::mudancas(); continue; }
            if (!v.noEnviar && k == Tecla::Cima) { v.rolagem += 2 * altTexto(); desenharConversa(v); continue; }
            if (!v.noEnviar && k == Tecla::Baixo) { v.rolagem -= 2 * altTexto(); desenharConversa(v); continue; }
            if (!v.noEnviar && (k == Tecla::Tab || k == Tecla::Direita)) { v.noEnviar = true; rodape(v); continue; }
            if (v.noEnviar && k == Tecla::Esquerda) { v.noEnviar = false; rodape(v); continue; }
            if (v.noEnviar && (k == Tecla::Tab || k == Tecla::Cima)) {  // sobe para o Minimizar
                rodape(v, true);
                const bool volta = janela::naBarra([&] { if (mensagens::indice(chave) >= 0) conferir(); return false; });
                if (!volta) return Sub::Sair;
                if (mensagens::indice(chave) < 0) return Sub::Lista;
                v.noEnviar = false;
                rodape(v);
                continue;
            }
            if (v.noEnviar && (ev.tecla == Tecla::Caractere || ev.tecla == Tecla::Del || ev.tecla == Tecla::Espaco) && k != Tecla::Baixo &&
                k != Tecla::Direita) {  // digitar volta para a caixa
                v.noEnviar = false;
                rodape(v);
            }
            if (!v.noEnviar && campo::editar(v.c, ev) && v.falhou) {  // mudou o texto: o aviso sai
                v.falhou = false;
                desenharConversa(v);
                rodape(v);
            }
        }
    }
}

// A lista até sair, ou até abrir uma conversa (devolve a chave).
uint16_t escolher(Lista& v) {
    g_aberta = 0;
    janela::limpar();
    cabecalhoLista();
    desenharLista(v);
    uint32_t mudou = mensagens::mudancas();
    auto estado = bluetooth::estado();
    uint16_t pedida = 0;
    auto conferir = [&] {
        if (bluetooth::estado() != estado) {
            estado = bluetooth::estado();
            cabecalhoLista();
            if (!mensagens::quantidade()) desenharLista(v);
        }
        if (mensagens::mudancas() != mudou) {
            mudou = mensagens::mudancas();
            mensagens::avisada();
            desenharLista(v);
        }
        pedida = mensagens::tomarPedido();
        return pedida != 0;
    };
    Tecla k;
    while (janela::esperar(k, conferir)) {
        const int n = mensagens::quantidade();
        if (pedida) return pedida;
        if (k == Tecla::Esc || k == Tecla::Esquerda) return 0;
        if (k == Tecla::Tab || (k == Tecla::Cima && !v.foco)) {
            v.naBarra = true;
            desenharLista(v);
            const bool volta = janela::naBarra([&] { conferir(); return false; });
            v.naBarra = false;
            if (!volta) return 0;
            desenharLista(v);
        } else if (!n) {
            if (k == Tecla::Del) return 0;
        } else if (k == Tecla::Cima || k == Tecla::Baixo) {
            v.foco += k == Tecla::Baixo ? 1 : -1;
            desenharLista(v);
        } else if (k == Tecla::Del) {
            mensagens::apagar(mensagens::conversa(v.foco).chave);
        } else if (k == Tecla::Enter || k == Tecla::Direita) {
            return mensagens::conversa(v.foco).chave;
        }
    }
    return 0;
}

}  // namespace

void disco(const char* app, const char* nome, int cx, int cy) {
    static const struct { const char* app; uint32_t cor; } CORES[] = {
        {"WhatsApp", 0x128C7E}, {"Instagram", 0xC13584}, {"Telegram", 0x2A7AB8}, {"Messenger", 0x7A4FE0}, {"Signal", 0x3A60D0}};
    uint16_t c = cor::rgb(0x546E7A);
    for (const auto& x : CORES)
        if (!strncmp(app, x.app, strlen(x.app))) c = cor::rgb(x.cor);
    hal::tela().fillCircle(cx, cy, 9, c);
    char b[5] = "";
    int n = 1;
    while (((uint8_t)nome[n] & 0xC0) == 0x80 && n < 4) n++;
    if (!nome[0]) return;
    memcpy(b, nome, n);
    if (n == 1) b[0] = toupper(b[0]);
    else if (n == 2 && (uint8_t)b[0] == 0xC3 && (uint8_t)b[1] >= 0xA0 && (uint8_t)b[1] != 0xB7 && (uint8_t)b[1] != 0xBF) b[1] -= 0x20;  // é -> É
    texto::desenhar(Fundo::cor(c), Fonte::M12, b, cx + 1, cy - 7, 0xFFFF, Alinha::Centro);
}

Saida executar() {
    registro::evento("Abriu as Mensagens");
    janela::limparPedido();
    uint16_t abrir = janela::retomar("mensagens").toInt();
    if (const uint16_t p = mensagens::tomarPedido()) abrir = p;
    barra::definirJanela(true, true);
    Lista v;
    for (;;) {
        if (mensagens::indice(abrir) < 0) abrir = escolher(v);
        if (!abrir || sistema::bloqueioPendente()) break;
        if (mensagens::indice(abrir) < 0) continue;
        if (conversar(abrir) == Sub::Sair) break;
        v.foco = max(0, mensagens::indice(abrir));
        abrir = g_proxima;
        g_proxima = 0;
    }
    barra::definirFoco({});
    barra::definirJanela(false);
    const bool minimizar = janela::pedido() == janela::Pedido::Minimizar;
    if (minimizar || sistema::bloqueioPendente()) {
        // Sem nomes nem textos: isto vai para o disco.
        char r[32], c[8];
        const int n = mensagens::quantidade();
        snprintf(r, sizeof(r), "%d %s", n, n == 1 ? L("conversa", "chat", "chat") : L("conversas", "chats", "chats"));
        snprintf(c, sizeof(c), "%u", g_aberta);
        janela::guardar("mensagens", c, r);
    }
    g_aberta = 0;
    if (sistema::bloqueioPendente()) return Saida::Bloquear;
    return minimizar ? Saida::Minimizar : Saida::Fechar;
}

}  // namespace app_mensagens

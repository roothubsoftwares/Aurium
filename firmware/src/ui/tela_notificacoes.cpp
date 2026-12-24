#include "tela_notificacoes.h"

#include <Arduino.h>
#include "../core/bluetooth.h"
#include "../core/config.h"
#include "../core/idioma.h"
#include "../core/mensagens.h"
#include "../core/notificacoes.h"
#include "../core/registro.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../recursos/gerado/recursos.h"
#include "ajuda.h"
#include "atalho.h"
#include "barra.h"
#include "cores.h"
#include "icone_alfa.h"
#include "janela.h"
#include "navegar.h"
#include "ponteiro.h"
#include "seletor.h"
#include "texto.h"

namespace tela_notificacoes {

namespace {

using janela::L;
using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

// Título e "Limpar" numa linha; embaixo, 3 notas de duas linhas (quem e a hora, o texto).
constexpr int X = 14, FIM = 228, TIT_Y = 17, LINHA_Y = 35, LISTA_Y = 39, PASSO = 32, VISIVEIS = 3;

struct Tela {
    int foco = 0, topo = 0;
    bool noLimpar = false;
    atalho::Marca letra;
};

const char* limpar() { return L("Limpar", "Clear", "Borrar"); }

void cabecalho(Tela& v) {
    const uint16_t fd = janela::corFundo();
    hal::tela().fillRect(0, 15, 240, LINHA_Y - 15, fd);
    if (ponteiro::estado().visivel) {  // com um mouse em uso, um X para fechar
        icone_alfa::mascara(pop_fechar, 14, 14, FIM - 3, TIT_Y + 2, janela::corTexto(), fd);
        alvo::tecla(FIM - 7, 15, 240 - FIM + 7, LINHA_Y - 15, Tecla::Esc, FIM + 4, TIT_Y + 9);
    }
    texto::desenhar(Fundo::cor(fd), Fonte::M14, L("Notificações", "Notifications", "Notificaciones"), X, TIT_Y, janela::corTexto());
    if (notificacoes::quantidade()) {
        const int x = FIM - (ponteiro::estado().visivel ? 12 : 0) - texto::largura(Fonte::M12, limpar());
        const uint16_t c = seletor::cor();
        texto::desenhar(Fundo::cor(fd), Fonte::M12, limpar(), x, TIT_Y + 1, c);
        atalho::sublinhar(Fonte::M12, limpar(), limpar(), v.letra.pos, x, TIT_Y + 1, c);
        seletor::desenhar(x, TIT_Y + 1, Fonte::M12, v.noLimpar, fd);
    }
    hal::tela().drawFastHLine(0, LINHA_Y, 240, janela::corLinha());
}

void lista(Tela& v) {
    const uint16_t fd = janela::corFundo(), cor = janela::corTexto(), fraco = janela::corValor();
    const Fundo f = Fundo::cor(fd);
    auto& t = hal::tela();
    t.fillRect(0, LINHA_Y + 1, 240, 135 - LINHA_Y - 1, fd);
    const int n = notificacoes::quantidade();
    if (!n) {
        const bool recebe = bluetooth::ligado() && config::conta().mensagens;
        texto::desenhar(f, Fonte::M12, L("Nenhuma notificação", "No notifications", "Sin notificaciones"), 120, 66, cor, Alinha::Centro);
        texto::desenhar(f, Fonte::R12,
                        recebe ? L("As mensagens do celular aparecem aqui", "Phone messages show up here", "Los mensajes del móvil salen aquí")
                               : L("Para receber as do celular: Opt + B", "To get your phone's: Opt + B", "Para recibir las del móvil: Opt + B"),
                        120, 84, fraco, Alinha::Centro);
        return;
    }
    v.foco = constrain(v.foco, 0, n - 1);
    if (v.foco < v.topo) v.topo = v.foco;
    if (v.foco >= v.topo + VISIVEIS) v.topo = v.foco - VISIVEIS + 1;
    v.topo = constrain(v.topo, 0, max(0, n - VISIVEIS));
    for (int k = 0; k < VISIVEIS && v.topo + k < n; k++) {
        const auto& nt = notificacoes::nota(v.topo + k);
        const int y = LISTA_Y + k * PASSO;
        const bool foco = !v.noLimpar && v.topo + k == v.foco;
        char h[12], b[180];
        hora(nt.quando, h, sizeof(h));
        texto::desenhar(f, Fonte::R12, h, FIM, y, fraco, Alinha::Direita);
        // O app só aparece se não for o próprio título.
        char quem[96];
        if (nt.app[0] && strcmp(nt.app, nt.titulo)) snprintf(quem, sizeof(quem), "%s · %s", nt.titulo, nt.app);
        else strlcpy(quem, nt.titulo, sizeof(quem));
        janela::cortar(Fonte::M12, quem, b, sizeof(b), FIM - X - 8 - texto::largura(Fonte::R12, h));
        texto::desenhar(f, Fonte::M12, b, X, y, cor);
        char uma[180];
        strlcpy(uma, nt.texto, sizeof(uma));
        for (char* c = uma; *c; c++) if (*c == '\n') *c = ' ';
        // strlcpy pode ter cortado um acento no meio: o resto dele sai.
        size_t z = strlen(uma);
        while (z && ((uint8_t)uma[z - 1] & 0xC0) == 0x80) z--;
        if (z && ((uint8_t)uma[z - 1] & 0xC0) == 0xC0 && strlen(uma) == sizeof(uma) - 1) uma[z - 1] = 0;
        janela::cortar(Fonte::R12, uma, b, sizeof(b), FIM - X);
        texto::desenhar(f, Fonte::R12, b, X, y + 14, fraco);
        alvo::item(0, y - 2, 232, PASSO, X + 4, y + 7);
        if (foco) seletor::desenhar(X, y, Fonte::M12, true, fd);
    }
    if (n > VISIVEIS) {
        const int alt = VISIVEIS * PASSO - 6, alca = max(10, alt * VISIVEIS / n);
        const int y = LISTA_Y + 2 + (alt - alca) * v.topo / (n - VISIVEIS);
        t.fillRoundRect(233, LISTA_Y + 2, 3, alt, 1, cor::tema(janela::escuro()).trilho);
        t.fillRoundRect(233, y, 3, alca, 1, cor);
    }
}

void tudo(Tela& v) {
    barra::desenhar();
    cabecalho(v);
    lista(v);
}

void abrirNota(const notificacoes::Nota& n) {
    String s;
    char h[12];
    hora(n.quando, h, sizeof(h));
    s = n.app;
    if (h[0]) { if (s.length()) s += "  ·  "; s += h; }
    if (s.length()) s += "\n\n";
    s += n.texto;
    ajuda::doTexto(n.titulo, s.c_str());
}

}  // namespace

void hora(time_t quando, char* out, size_t tam) {
    out[0] = 0;
    if (!quando) return;
    struct tm t, h;
    const time_t agora = time(nullptr);
    localtime_r(&quando, &t);
    localtime_r(&agora, &h);
    if (t.tm_yday != h.tm_yday) {
        if (idioma::atual() == idioma::Lingua::En) snprintf(out, tam, "%d/%d", t.tm_mon + 1, t.tm_mday);
        else snprintf(out, tam, "%02d/%02d", t.tm_mday, t.tm_mon + 1);
        return;
    }
    const bool h24 = config::aparelho().formato24h;
    snprintf(out, tam, h24 ? "%02d:%02d" : "%d:%02d", h24 ? t.tm_hour : t.tm_hour % 12 ? t.tm_hour % 12 : 12, t.tm_min);
}

void abrir() {
    registro::evento("Abriu as notificações");
    notificacoes::lidas();
    Tela v;
    const char* nm = limpar();
    atalho::escolher(&nm, 1, &v.letra);
    tudo(v);
    uint32_t mudou = notificacoes::mudancas();
    for (;;) {
        sistema::tick();
        if (sistema::bloqueioPendente()) return;
        barra::atualizar();
        if (notificacoes::mudancas() != mudou) {  // chegou (ou saiu) uma com a lista aberta
            mudou = notificacoes::mudancas();
            notificacoes::lidas();
            if (!notificacoes::quantidade()) v.noLimpar = false;
            cabecalho(v);
            lista(v);
        }
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            const int n = notificacoes::quantidade();
            const bool letra = n && atalho::achar(&v.letra, 1, ev) >= 0;
            const Tecla k = janela::seta(ev);
            if (letra || (k == Tecla::Enter && v.noLimpar)) { notificacoes::limpar(); break; }
            if (k == Tecla::Esc || (k == Tecla::Esquerda && !v.noLimpar)) return;
            if (!n) { if (k == Tecla::Del) return; continue; }
            const bool antes = v.noLimpar;
            if (k == Tecla::Tab) v.noLimpar = !v.noLimpar;
            else if (k == Tecla::Cima) { if (v.foco == 0) v.noLimpar = true; else if (!v.noLimpar) v.foco--; }
            else if (k == Tecla::Baixo) { if (v.noLimpar) v.noLimpar = false; else if (v.foco < n - 1) v.foco++; }
            else if (k == Tecla::Esquerda) v.noLimpar = false;
            else if (k == Tecla::Del) { if (!v.noLimpar) notificacoes::apagar(v.foco); break; }
            else if (k == Tecla::Enter || k == Tecla::Direita) {
                if (v.noLimpar) continue;
                // Uma mensagem que dá para responder abre na conversa dela.
                const auto& nt = notificacoes::nota(v.foco);
                if (const uint16_t c = nt.id ? mensagens::procurar(nt.app, nt.titulo) : 0) {
                    mensagens::pedirAbrir(c);
                    navegar::irParaApp("mensagens");
                    return;
                }
                abrirNota(notificacoes::nota(v.foco));
                if (sistema::bloqueioPendente()) return;
                tudo(v);
                continue;
            } else continue;
            if (antes != v.noLimpar) cabecalho(v);
            lista(v);
        }
    }
}

}  // namespace tela_notificacoes

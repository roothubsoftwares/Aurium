#include "aviso_mensagem.h"

#include <Arduino.h>
#include "../core/m5remote.h"
#include "../core/mensagens.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "ponteiro.h"
#include "../hal/teclado.h"
#include "app_mensagens.h"
#include "barra.h"
#include "cores.h"
#include "janela.h"
#include "seletor.h"
#include "texto.h"

namespace aviso_mensagem {

namespace {

using texto::Alinha;
using texto::Fonte;

constexpr int ALT = 38;
constexpr uint32_t MOSTRAR_MS = 4000, PARADO_MS = 1200, VALE_MS = 6000;

bool g_mostrando = false;
uint16_t g_conversa = 0;
uint32_t g_fim = 0;

void desenhar(const mensagens::Conversa& c, int y) {
    auto& t = hal::tela();
    const uint16_t fd = cor::tema(janela::escuro()).faixa;
    const Fundo f = Fundo::cor(fd);
    t.fillRect(0, y, 240, ALT - 1, fd);
    t.drawFastHLine(0, y + ALT - 1, 240, seletor::cor());
    app_mensagens::disco(c.app, c.nome, 16, y + 18);
    const char* tecla = "Opt + N";
    char b[160], uma[160];
    texto::desenhar(f, Fonte::M12, tecla, 234, y + 3, janela::corTexto(), Alinha::Direita);
    janela::cortar(Fonte::M12, c.nome, b, sizeof(b), 234 - 32 - 8 - texto::largura(Fonte::M12, tecla));
    texto::desenhar(f, Fonte::M12, b, 32, y + 3, janela::corTexto());
    const char* s = mensagens::mensagem(c.chave, mensagens::quantas(c.chave) - 1).texto;
    size_t n = strlcpy(uma, s, sizeof(uma));
    if (n >= sizeof(uma)) {  // sem cortar um acento no meio
        n = sizeof(uma) - 1;
        while (n && ((uint8_t)s[n] & 0xC0) == 0x80) n--;
        uma[n] = 0;
    }
    for (char* p = uma; *p; p++) if (*p == '\n') *p = ' ';
    janela::cortar(Fonte::R12, uma, b, sizeof(b), 200);
    texto::desenhar(f, Fonte::R12, b, 32, y + 18, janela::corTexto());
}

}  // namespace

bool abrir() {
    if (!g_conversa || (!g_mostrando && millis() - g_fim > VALE_MS) || mensagens::indice(g_conversa) < 0) return false;
    mensagens::pedirAbrir(g_conversa);
    g_conversa = 0;
    return true;
}

void verificar() {
    const uint16_t chave = mensagens::paraAvisar();
    if (g_mostrando || !chave) return;
    if (!strcmp(barra::appNaTela(), "mensagens")) return;  // o app já a mostra
    if (sistema::telaApagada() || sistema::bloqueioPendente()) return;
    if (millis() - teclado::ultimaAtividade() < PARADO_MS || teclado::pendente()) return;
    const auto r = m5remote::estado();
    if (r == m5remote::Estado::Vendo) return;  // controlando um PC: fica só a bolinha
    const int i = mensagens::indice(chave);
    mensagens::avisada();
    if (i < 0) return;
    // A tela de baixo volta igual: não há framebuffer, então a faixa é lida dela. Sem RAM, fica
    // só a bolinha verde.
    const int y = barra::altura();
    const size_t tam = 240 * ALT * 2;
    uint16_t* antes = ESP.getMaxAllocHeap() > tam + 24 * 1024 ? (uint16_t*)malloc(tam) : nullptr;
    if (!antes) return;
    hal::tela().readRect(0, y, 240, ALT, antes);  // swap565
    alvo::Guardados* const alvos = alvo::guardar();
    g_mostrando = true;
    g_conversa = chave;
    desenhar(mensagens::conversa(i), y);
    const uint32_t t0 = millis();
    ponteiro::apertados();
    // A tecla fica na fila: quem a recebe é a tela de baixo (ou os atalhos).
    while (millis() - t0 < MOSTRAR_MS && !teclado::pendente() && !sistema::bloqueioPendente()) {
        sistema::tick();
        const auto rato = ponteiro::estado();
        if (ponteiro::apertados() && rato.visivel && rato.y >= y && rato.y < y + ALT) {  // clicar no aviso = Opt + N
            teclado::Evento ev;
            ev.tipo = teclado::Tipo::Atalho;
            ev.c = 'n';
            teclado::injetar(ev);
            break;
        }
        const uint16_t outra = mensagens::paraAvisar();
        if (outra && mensagens::indice(outra) >= 0) {  // chegou mais uma: troca o texto
            mensagens::avisada();
            g_conversa = outra;
            desenhar(mensagens::conversa(mensagens::indice(outra)), y);
        }
    }
    hal::tela().pushImage(0, y, 240, ALT, (const lgfx::swap565_t*)antes);
    free(antes);
    alvo::devolver(alvos);
    g_mostrando = false;
    g_fim = millis();
}

}  // namespace aviso_mensagem

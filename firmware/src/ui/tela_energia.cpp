#include "tela_energia.h"

#include <Arduino.h>
#include <SD.h>
#include "../core/drives.h"
#include "../core/bateria.h"
#include "esp_sleep.h"
#include "../core/arquivos.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "cores.h"
#include "fundo.h"
#include "icone_alfa.h"
#include "popup.h"
#include "linha.h"
#include "ponteiro.h"
#include "seletor.h"
#include "navegar.h"
#include "../core/radio.h"
#include "../core/registro.h"
#include "texto.h"

namespace tela_energia {

namespace {

using teclado::Tecla;
using texto::Fonte;

// Painel (protótipo de 2026-12-20): x 136 a 239, a tela de trás escurecida 40%.
constexpr int PAINEL_X = 136, ITEM_Y0 = 10;
// Tela de desligar: fundo #333333, letreiro e mensagem em #999999.
constexpr uint16_t COR_FUNDO = 0x3186, COR_TEXTO = 0x9CD3;
constexpr int LETREIRO_Y = 59, MSG_Y = 116;

inline uint16_t troca(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }

void escurecer(int x, int y, int w, int h, int porcento = 40) {
    const int fica = 100 - porcento;
    auto& t = hal::tela();
    constexpr int FAIXA = 8;
    uint16_t* buf = (uint16_t*)malloc(w * FAIXA * 2);
    if (!buf) return;
    for (int yy = y; yy < y + h; yy += FAIXA) {
        const int hh = (y + h - yy) < FAIXA ? (y + h - yy) : FAIXA;
        t.readRect(x, yy, w, hh, buf);  // swap565
        for (int i = 0; i < w * hh; i++) {
            const uint16_t v = troca(buf[i]);
            const uint16_t r = (v >> 11) * fica / 100, g = ((v >> 5) & 63) * fica / 100, b = (v & 31) * fica / 100;
            buf[i] = troca((uint16_t)(r << 11 | g << 5 | b));
        }
        t.pushImage(x, yy, w, hh, (const lgfx::swap565_t*)buf);
    }
    free(buf);
}

const char* rotulo(Escolha e) {
    switch (e) {
        case Escolha::Desligar: return idioma::tr(idioma::T::Desligar);
        case Escolha::Reiniciar: return idioma::tr(idioma::T::Reiniciar);
        case Escolha::Bloquear: return idioma::tr(idioma::T::Bloquear);
        case Escolha::TrocarConta: return idioma::tr(idioma::T::TrocarConta);
        default: return idioma::tr(idioma::T::Dormir);
    }
}

// Cada canal anda 1/resto do caminho até o alvo: no último passo chega nele.
uint16_t aproximar(uint16_t v, uint16_t alvo, int resto) {
    int r = v >> 11, g = (v >> 5) & 63, b = v & 31;
    const int ar = alvo >> 11, ag = (alvo >> 5) & 63, ab = alvo & 31;
    r += (ar - r) / resto;
    g += (ag - g) / resto;
    b += (ab - b) / resto;
    if (resto == 1) { r = ar; g = ag; b = ab; }
    return (uint16_t)(r << 11 | g << 5 | b);
}

uint16_t misturar(uint16_t a, uint16_t b, int k, int n) {  // k/n do caminho de a até b
    const int r = (a >> 11) + (((b >> 11) - (a >> 11)) * k) / n;
    const int g = ((a >> 5) & 63) + ((((b >> 5) & 63) - ((a >> 5) & 63)) * k) / n;
    const int bl = (a & 31) + (((b & 31) - (a & 31)) * k) / n;
    return (uint16_t)(r << 11 | g << 5 | bl);
}

// Fade-out da tela atual até o fundo escuro e depois o letreiro e a mensagem aparecendo.
void telaFinal(idioma::T mensagem) {
    auto& t = hal::tela();
    constexpr int FAIXA = 8, PASSOS = 12;
    const int W = t.width(), H = t.height();
    uint16_t* buf = (uint16_t*)malloc(W * FAIXA * 2);
    if (buf) {
        for (int p = 0; p < PASSOS; p++) {
            const uint32_t t0 = millis();
            for (int y = 0; y < H; y += FAIXA) {
                const int h = (H - y) < FAIXA ? (H - y) : FAIXA;
                t.readRect(0, y, W, h, buf);
                for (int i = 0; i < W * h; i++) buf[i] = troca(aproximar(troca(buf[i]), COR_FUNDO, PASSOS - p));
                t.pushImage(0, y, W, h, (const lgfx::swap565_t*)buf);
            }
            while (millis() - t0 < 40) delay(1);
        }
        free(buf);
    }
    t.fillScreen(COR_FUNDO);
    const int lw = letreiro_aurium[0], lh = letreiro_aurium[1];
    const Fundo f = Fundo::cor(COR_FUNDO);
    for (int p = 1; p <= 8; p++) {
        const uint16_t c = misturar(COR_FUNDO, COR_TEXTO, p, 8);
        icone_alfa::mascara(letreiro_aurium + 2, lw, lh, 120 - lw / 2, LETREIRO_Y, c, COR_FUNDO);
        texto::desenhar(f, Fonte::R12, idioma::tr(mensagem), 120, MSG_Y, c, texto::Alinha::Centro);
        delay(40);
    }
}

void prepararParaDesligar() {
    radio::parar();
    bateria::salvar();
    navegar::liberar(false);
    registro::gravar();
    if (hal::sdMontado()) SD.end();
    Serial.println("[energia] SD fechado");
}

}  // namespace

namespace {

Escolha painel(bool escuro, bool comBloquear, bool comTrocar, int px, int py, int pw, bool escurecerResto) {
    auto& t = hal::tela();
    const uint16_t fundo = cor::tema(escuro).fundo;
    const uint16_t corTexto = cor::tema(escuro).texto;
    if (escurecerResto) escurecer(0, 0, px, t.height());
    t.fillRect(px, py, pw, t.height() - py, fundo);
    alvo::painel(px, py, pw, t.height() - py, px + pw - 1, t.height() - 1);
    const int y0 = py + ITEM_Y0;
    const uint8_t* icones[5] = {en_desligar, en_reiniciar, en_dormir};
    Escolha itens[5] = {Escolha::Desligar, Escolha::Reiniciar, Escolha::Dormir};
    int n = 3;
    if (comBloquear) { icones[n] = en_bloquear; itens[n++] = Escolha::Bloquear; }
    if (comTrocar) { icones[n] = en_conta; itens[n++] = Escolha::TrocarConta; }
    int foco = 0;
    const char* nomes[5];
    atalho::Marca marcas[5];
    for (int i = 0; i < n; i++) nomes[i] = rotulo(itens[i]);
    atalho::escolher(nomes, n, marcas);
    auto desenhar = [&](int i, bool emFoco) {
        const int y = y0 + i * linha::PASSO_MENU;
        t.fillRect(px, y, pw, linha::PASSO, fundo);
        linha::desenhar(icones[i], nomes[i], px, y, emFoco, corTexto, fundo, marcas[i].pos);
    };
    for (int i = 0; i < n; i++) desenhar(i, i == foco);
    Serial.println("[energia] menu");
    for (;;) {
        sistema::tick();
        if (navegar::pendente()) return Escolha::Nenhuma;
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            // Sem caixa de texto: as setas valem com ou sem o Fn.
            const bool cima = ev.tecla == Tecla::Cima || (ev.tecla == Tecla::Caractere && (ev.c == ';' || ev.c == ':'));
            const bool baixo = ev.tecla == Tecla::Baixo || ev.tecla == Tecla::Tab ||
                               (ev.tecla == Tecla::Caractere && (ev.c == '.' || ev.c == '>'));
            if (ev.ehEsc() || ev.tecla == Tecla::Del || ev.tecla == Tecla::Esquerda ||
                (ev.tecla == Tecla::Caractere && ev.c == ','))
                return Escolha::Nenhuma;
            if (ev.tecla == Tecla::Enter) return itens[foco];
            const int letra = atalho::achar(marcas, n, ev);
            if (letra >= 0) return itens[letra];
            if (cima || baixo) {
                desenhar(foco, false);
                foco = (foco + (baixo ? 1 : n - 1)) % n;
                desenhar(foco, true);
            }
        }
    }
}

}  // namespace

Escolha menu(bool escuro, bool comBloquear, bool comTrocar) {
    // "Trocar de conta" é mais largo que o painel de antes: ele cresce para a esquerda.
    int w = 240 - PAINEL_X;
    const int preciso = linha::TEXTO_X + texto::largura(Fonte::M12, rotulo(Escolha::TrocarConta)) + 6;
    if (comTrocar && preciso > w) w = preciso;
    return painel(escuro, comBloquear, comTrocar, 240 - w, 0, w, true);
}

Escolha menuEsquerda(bool escuro, bool comBloquear) { return painel(escuro, comBloquear, true, 0, 15, 120, false); }

void escurecerArea(int x, int y, int w, int h, int porcento) { escurecer(x, y, w, h, porcento); }

void fecharProgramas(const char* conta) {
    if (!conta || !*conta) return;
    char tmp[64];
    snprintf(tmp, sizeof(tmp), "/usuarios/%s/tmp", conta);
    if (!drives::montado(tmp)) return;  // tmp/ fica no C: (core/drives.h)
    arquivos::apagarRecursivo(tmp);
    arquivos::criarPastas(tmp);
    Serial.printf("[energia] programas de %s fechados\n", conta);
}

void executar(Escolha e, const char* conta) {
    if (e == Escolha::Nenhuma || e == Escolha::Bloquear || e == Escolha::TrocarConta) return;
    const bool aberta = conta && *conta;
    if (aberta && (e == Escolha::Desligar || e == Escolha::Reiniciar)) {
        if (popup::mostrar(popup::Categoria::Alerta, rotulo(e), idioma::tr(idioma::T::ProgramasFechados)) !=
            popup::Escolha::Sim)
            return;
        fecharProgramas(conta);
    }
    switch (e) {
        case Escolha::Desligar: desligar();
        case Escolha::Reiniciar: reiniciar();
        default: dormir();
    }
}

void desligar() {
    Serial.println("[energia] desligar");
    registro::evento("Desligou pelo menu");
    prepararParaDesligar();
    telaFinal(idioma::T::PodeDesligar);
    for (;;) {
        // Continua dando tick (watchdog e shell), mas descarta as teclas e não apaga a tela.
        sistema::tick();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {}
    }
}

void reiniciar() {
    Serial.println("[energia] reiniciar");
    registro::evento("Reiniciou pelo menu");
    prepararParaDesligar();
    Serial.flush();
    delay(50);
    ESP.restart();
    for (;;) {}
}

void dormir() {
    Serial.println("[energia] dormir");
    registro::evento("Dormiu pelo menu");
    prepararParaDesligar();
    telaFinal(idioma::T::PodeLigarG0);
    for (uint32_t t0 = millis(); millis() - t0 < 3000;) {
        sistema::tick();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {}
    }
    hal::brilho(0);
    hal::dormirTela();
    Serial.println("[energia] sono profundo (G0 acorda)");
    Serial.flush();
    delay(50);
    // G0 (GPIO0) tem pull-up e vai a 0 ao apertar.
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
    esp_deep_sleep_start();
}

}  // namespace tela_energia

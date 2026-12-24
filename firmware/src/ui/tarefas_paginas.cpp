#include "tarefas_paginas.h"

#include <Arduino.h>
#include <SD.h>
#include <WiFi.h>
#include "../core/apps.h"
#include "../core/atualizacao.h"
#include "../core/bluetooth.h"
#include "../core/config.h"
#include "../core/desempenho.h"
#include "../core/dispositivos.h"
#include "../core/drives.h"
#include "../core/erros.h"
#include "../core/idioma.h"
#include "../core/inicio.h"
#include "../core/m5remote.h"
#include "../core/memoria.h"
#include "../core/relogio.h"
#include "../core/usb_modo.h"
#include "../core/wifi.h"
#include "../hal/hal.h"
#include "../recursos/gerado/recursos.h"
#include "cores.h"
#include "estilo.h"
#include "icone.h"
#include "icone_alfa.h"
#include "icones_apps.h"
#include "janela.h"
#include "popup.h"
#include "ponteiro.h"
#include "seletor.h"
#include "texto.h"

namespace tarefas_paginas {

namespace {

using janela::L;
using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

Fundo fundoTema() { return Fundo::cor(janela::corFundo()); }
uint16_t trilho() { return cor::tema(janela::escuro()).trilho; }

// Quebra por palavra, em até 'linhas' linhas.
void paragrafo(const char* s, int x, int y, int larg, int linhas) {
    const Fonte f = estilo::leitura();
    while (*s && linhas--) {
        char b[96] = "";
        size_t cabe = 0;
        for (size_t i = 0; i < sizeof(b) - 1; i++) {
            if (s[i] && s[i] != ' ') { b[i] = s[i]; b[i + 1] = 0; continue; }
            b[i] = 0;
            if (cabe && texto::largura(f, b) > larg) break;
            cabe = i;
            if (!s[i]) break;
            b[i] = ' ';
            b[i + 1] = 0;
        }
        if (!cabe) return;
        b[cabe] = 0;
        texto::desenhar(fundoTema(), f, b, x, y, janela::corTexto());
        y += texto::altura(f);
        s += cabe;
        while (*s == ' ') s++;
    }
}

// O número grande com a legenda ao lado, até onde começam as abas.
void numeroGrande(int n, const char* legenda) {
    const Fundo f = fundoTema();
    char b[12];
    snprintf(b, sizeof(b), "%d", max(0, n));  // a M26 só tem algarismos
    const int w = texto::largura(Fonte::M26, b);
    texto::faixa(f, Fonte::M26, b, 10, 15, w, 31, janela::corTexto());
    hal::tela().fillRect(10 + w, 15, 5, 31, f.corSolida);
    const int x = 15 + w, desce = 11 - (texto::altura(estilo::leitura()) - texto::altura(Fonte::R12));
    char c[48];
    janela::cortar(estilo::leitura(), legenda, c, sizeof(c), antesDasAbas() - 1 - x);
    texto::faixa(f, estilo::leitura(), c, x, 15, antesDasAbas() - x, 31, janela::corTexto(), Alinha::Esquerda, -1, desce);
}

void rolagem(int y, int h, int n, int visiveis, int topo) {
    auto& t = hal::tela();
    if (n <= visiveis) return;
    t.fillRoundRect(233, y, 3, h, 1, trilho());
    const int a = max(8, h * visiveis / n);
    t.fillRoundRect(233, y + (h - a) * topo / (n - visiveis), 3, a, 1, janela::corTexto());
}

// --- Desempenho -----------------------------------------------------------------------------

constexpr int GX = 10, GY = 47, GW = 218, GH = 48;

struct Desempenho : Pagina {
    int qual = 0;
    bool ativo = true;
    uint32_t visto = 0;

    ::desempenho::Medida medida() const { return (::desempenho::Medida)qual; }

    // O topo do gráfico do Wi-Fi, em décimos de KB/s: 10, 20, 50, 100... KB/s, o que couber o pico.
    int maximo() const {
        if (qual < 2) return 100;
        int pico = 0, m = 100;
        for (int i = 0; i < ::desempenho::quantas(); i++) pico = max(pico, ::desempenho::amostra(medida(), i));
        for (int k = 0; m < pico; k++) m = k % 3 == 1 ? m * 5 / 2 : m * 2;
        return m;
    }

    void grafico(int maximo) {
        auto& t = hal::tela();
        const uint16_t fd = janela::corFundo(), linha = seletor::cor(), tr = trilho();
        const uint16_t claro = estilo::misturar(fd, linha, 77);  // 30%
        const int n = ::desempenho::quantas(), base = GY + GH - 2;
        t.startWrite();
        t.drawRect(GX, GY, GW, GH, tr);
        int antes = -1;
        for (int i = 0; i < GW - 2; i++) {
            const int x = GX + 1 + i;
            // A última amostra fica sempre na direita; antes de completar um minuto, o começo é vazio.
            const int p = i * (::desempenho::AMOSTRAS - 1) * 256 / (GW - 3) - (::desempenho::AMOSTRAS - n) * 256;
            int y = base + 1;
            if (p >= 0 && n) {
                const int k = p >> 8, a = ::desempenho::amostra(medida(), k),
                          b = k + 1 < n ? ::desempenho::amostra(medida(), k + 1) : a;
                const int v = min(maximo, a + (b - a) * (p & 255) / 256);
                y = base - (GH - 4) * v / maximo;
            }
            // Cada coluna é pintada uma vez só: não pisca.
            t.drawFastVLine(x, GY + 1, y - GY - 1, fd);
            if (y <= base) {
                t.drawFastVLine(x, y, base - y + 1, claro);
                const int de = antes < 0 ? y : min(y, antes), ate = antes < 0 ? y : max(y, antes);
                t.drawFastVLine(x, de, ate - de + 1, linha);
                antes = y;
            }
            if (i % 4 == 1)
                for (int q = 1; q < 4; q++)
                    if (GY + GH * q / 4 < y) t.drawPixel(x, GY + GH * q / 4, tr);
        }
        t.endWrite();
    }

    void numeros(int maximo) {
        const int v = ::desempenho::agora(medida());
        numeroGrande(qual == 2 ? (v + 5) / 10 : v, qual == 0 ? L("% da CPU", "% of the CPU", "% de la CPU")
                                       : qual == 1           ? L("% da memória", "% of memory", "% de la memoria")
                                                             : "KB/s");
        char d[80], e[48];
        const char* rede = wifi::conectadaEm();
        if (qual == 0) {
            snprintf(d, sizeof(d), L("2 núcleos · %d MHz", "2 cores · %d MHz", "2 núcleos · %d MHz"), (int)getCpuFrequencyMhz());
        } else if (qual == 1) {
            snprintf(d, sizeof(d), L("%d KB livres de %d", "%d KB free of %d", "%d KB libres de %d"),
                     (int)(memoria::ler().livre / 1024), (int)(ESP.getHeapSize() / 1024));
        } else if (rede) {
            const int s = WiFi.RSSI();
            snprintf(d, sizeof(d), "%s · %s", s >= -60   ? L("Sinal bom", "Good signal", "Buena señal")
                                              : s >= -75 ? L("Sinal médio", "Fair signal", "Señal media")
                                                         : L("Sinal fraco", "Weak signal", "Señal débil"), rede);
        } else {
            strlcpy(d, L("Sem conexão", "Not connected", "Sin conexión"), sizeof(d));
        }
        if (qual == 2) snprintf(e, sizeof(e), L("1 minuto, até %d KB/s", "1 minute, up to %d KB/s", "1 minuto, hasta %d KB/s"), maximo / 10);
        else strlcpy(e, L("1 minuto", "1 minute", "1 minuto"), sizeof(e));
        const Fundo f = fundoTema();
        const Fonte fo = estilo::leitura();
        const int w = texto::largura(fo, e), h = texto::altura(fo);
        char c[80];
        janela::cortar(fo, d, c, sizeof(c), GW - w - 10);
        texto::faixa(f, fo, e, GX, 96, w, h, janela::corValor());
        texto::faixa(f, fo, c, GX + w, 96, GW - w, h, janela::corTexto(), Alinha::Direita);
    }

    void escolhas() {
        static constexpr int X[] = {24, 88, 172};
        const char* const R[] = {"CPU", L("Memória", "Memory", "Memoria"), "Wi-Fi"};
        const Fundo f = fundoTema();
        const int y = 123 - texto::altura(estilo::leitura()) / 2;
        hal::tela().fillRect(0, 113, 240, 22, f.corSolida);
        for (int i = 0; i < 3; i++) {
            texto::desenhar(f, i == qual ? estilo::info() : estilo::leitura(), R[i], X[i], y, janela::corTexto());
            alvo::item(X[i] - 10, 112, 66, 22, X[i] + 6, 123);
            if (i == qual && ativo) seletor::desenharEm(X[i], 123, true, f.corSolida);
        }
    }

    void medidas() {
        visto = ::desempenho::contador();
        const int m = maximo();
        numeros(m);
        grafico(m);
    }

    void desenhar() override { medidas(); escolhas(); }
    void reler() override { if (visto != ::desempenho::contador()) medidas(); }
    void foco(bool sim) override { ativo = sim; escolhas(); }

    Depois tecla(Tecla k, int) override {
        if (k == Tecla::Cima || k == Tecla::Tab) return Depois::Abas;
        if (k == Tecla::Esc || k == Tecla::Del) return Depois::Fechar;
        const int antes = qual;
        if (k == Tecla::Esquerda) qual = max(0, qual - 1);
        if (k == Tecla::Direita) qual = min(2, qual + 1);
        if (qual != antes) desenhar();
        return Depois::Nada;
    }
};

// --- Ao ligar -------------------------------------------------------------------------------

struct AoLigar : Pagina {
    static constexpr int VISIVEIS = 5, Y0 = 53, PASSO = 17;
    struct Linha {
        int8_t servico;  // -1 = app
        int16_t app;
    };
    Linha linhas[3 + 48];
    int n = 0, sel = 0, topo = 0;
    bool ativo = true;
    inicio::Lista lista;

    AoLigar() {
        inicio::ler(lista);
        linhas[n++] = {(int8_t)inicio::Servico::Wifi, -1};
        linhas[n++] = {(int8_t)inicio::Servico::Bluetooth, -1};
        // Sem um computador seguro, o Aurium Remote só liga quando a pessoa abre o app.
        if (m5remote::temSeguro()) linhas[n++] = {(int8_t)inicio::Servico::Remote, -1};
        for (int i = 0; i < apps::quantidade() && n < (int)(sizeof(linhas) / sizeof(linhas[0])); i++) {
            const char* id = apps::app(i).id;
            if (strcmp(id, "tarefas") && strcmp(id, "remote")) linhas[n++] = {-1, (int16_t)i};
        }
    }

    const char* nome(const Linha& l) const {
        return l.servico < 0 ? apps::nome(l.app) : l.servico == 0 ? "Wi-Fi" : l.servico == 1 ? "Bluetooth" : "Aurium Remote";
    }
    bool ligada(const Linha& l) const {
        return l.servico < 0 ? lista.casa(apps::app(l.app).id) >= 0 : inicio::liga((inicio::Servico)l.servico);
    }

    void linha(int i) {
        if (i < topo || i >= topo + VISIVEIS || i >= n) return;
        auto& t = hal::tela();
        const Linha& l = linhas[i];
        const int cy = Y0 + (i - topo) * PASSO, y = cy - texto::altura(estilo::leitura()) / 2;
        const Fundo f = fundoTema();
        t.fillRect(0, cy - 8, 232, PASSO, f.corSolida);
        char kb[32] = "";
        if (l.servico >= 0) {
            static const uint8_t* const M[] = {cf_wifi, cf_bluetooth, st_remote};
            icone_alfa::mascara(M[l.servico], 12, 12, 14, cy - 6, janela::corTexto(), f.corSolida);
            snprintf(kb, sizeof(kb), "%d KB", inicio::kb((inicio::Servico)l.servico));
        } else {
            const apps::App& a = apps::app(l.app);
            const uint8_t* d = icones_apps::dock(a.id, false);
            if (!d) d = icones_apps::lista(a.id);
            uint8_t* menor = d ? icone_alfa::reduzir(d, 14) : nullptr;
            if (menor) d = menor;
            if (d) icone_alfa::desenhar(d, 20 - icone_alfa::largura(d) / 2, cy - icone_alfa::altura(d) / 2, f);
            else icone::desenhar(l.app, 13, cy - 7, 14, f);
            free(menor);
            const int casa = lista.casa(a.id);
            if (casa >= 0 && casa == lista.n - 1) strlcpy(kb, L("Abre na tela", "Opens on screen", "Se abre"), sizeof(kb));
            else if (casa >= 0) strlcpy(kb, L("Minimizado", "Minimized", "Minimizada"), sizeof(kb));
            else if (a.lua) snprintf(kb, sizeof(kb), "%d KB", inicio::kbApp(a.id));
        }
        const bool foco = i == sel && ativo;
        const Fonte fn = foco ? estilo::info() : estilo::leitura();
        const int fim = *kb ? texto::desenhar(f, estilo::leitura(), kb, 206, y, janela::corValor(), Alinha::Direita).x : 206;
        char b[64];
        janela::cortar(fn, nome(l), b, sizeof(b), fim - 6 - 32);
        texto::desenhar(f, fn, b, 32, y, janela::corTexto());
        const bool on = ligada(l);
        t.fillRoundRect(212, cy - 4, 16, 8, 4, on ? seletor::cor() : cor::tema(janela::escuro()).apagado);
        t.fillCircle(on ? 223 : 216, cy, 2, 0xFFFF);
        alvo::item(0, cy - 8, 232, 17, 40, cy);
        if (foco) seletor::desenharEm(l.servico < 0 ? 13 : 14, cy, true, f.corSolida);
    }

    void itens() {
        hal::tela().fillRect(232, 45, 8, 88, janela::corFundo());
        for (int k = 0; k < VISIVEIS; k++) linha(topo + k);
        rolagem(47, 82, n, VISIVEIS, topo);
    }
    void numero() {
        numeroGrande(inicio::livreAoLigar(lista), L("livres ao ligar", "free at startup", "libres al inicio"));
    }

    void desenhar() override { numero(); itens(); }
    void foco(bool sim) override { ativo = sim; linha(sel); }

    // Quanto falta para caber, em KB (0 = cabe).
    int falta() const { return max(0, inicio::KB_RESERVA - inicio::livreAoLigar(lista)); }

    Depois trocar() {
        const Linha& l = linhas[sel];
        const bool ligar = !ligada(l);
        const inicio::Lista antes = lista;
        const int faltava = falta();
        const char* id = l.servico < 0 ? apps::app(l.app).id : nullptr;
        if (id && ligar) {
            if (lista.n == inicio::MAX) {
                popup::mostrar(popup::Categoria::Bloqueio, nome(l), L("A lista já tem 12 apps. Tire um antes.", "The list already has 12 apps. Remove one first.",
                                                                     "La lista ya tiene 12 apps. Quita una antes."));
                return Depois::Redesenhar;
            }
            strlcpy(lista.id[lista.n++], id, sizeof(lista.id[0]));
        } else if (id) {
            const int c = lista.casa(id);
            for (int i = c; i + 1 < lista.n; i++) memcpy(lista.id[i], lista.id[i + 1], sizeof(lista.id[0]));
            lista.n--;
        } else {
            inicio::definir((inicio::Servico)l.servico, ligar);
        }
        // Tirar o app da tela põe o anterior no lugar dele, que pode ser maior: confere sempre.
        const int f = falta();
        if (f && (ligar || (id && f > faltava))) {
            lista = antes;
            if (!id) inicio::definir((inicio::Servico)l.servico, !ligar);
            char m[260], s[96] = "";
            snprintf(m, sizeof(m), L("Não cabe na memória: faltam %d KB.", "Not enough memory: %d KB short.", "No cabe en la memoria: faltan %d KB."), f);
            for (int i = 0; i < n && linhas[i].servico >= 0; i++) {
                if (i == sel || !ligada(linhas[i])) continue;
                char um[40];
                snprintf(um, sizeof(um), "%s%s (%d KB)", *s ? L(" ou ", " or ", " o ") : "", nome(linhas[i]), inicio::kb((inicio::Servico)linhas[i].servico));
                strlcat(s, um, sizeof(s));
            }
            if (*s) {
                strlcat(m, L(" Desligue antes: ", " First turn off: ", " Apaga antes: "), sizeof(m));
                strlcat(m, s, sizeof(m));
                strlcat(m, ".", sizeof(m));
            }
            char tit[48];
            strlcpy(tit, nome(l), sizeof(tit));
            popup::mostrar(popup::Categoria::Bloqueio, tit, m);
            return Depois::Redesenhar;
        }
        if (id) inicio::gravar(lista);
        numero();
        itens();
        return Depois::Nada;
    }

    Depois tecla(Tecla k, int) override {
        if (k == Tecla::Tab || (k == Tecla::Cima && !sel)) return Depois::Abas;
        if (k == Tecla::Esc || k == Tecla::Del) return Depois::Fechar;
        if (k == Tecla::Enter || k == Tecla::Espaco) return trocar();
        const int antes = sel, tAntes = topo;
        if (k == Tecla::Cima) sel--;
        if (k == Tecla::Baixo) sel = min(n - 1, sel + 1);
        if (sel == antes) return Depois::Nada;
        topo = constrain(topo, sel - VISIVEIS + 1, sel);
        if (topo != tAntes) itens();
        else { linha(antes); linha(sel); }
        return Depois::Nada;
    }
};

// --- Dispositivos ---------------------------------------------------------------------------

using dispositivos::Estado;
using dispositivos::Peca;
constexpr int PECAS = dispositivos::N;

const char* nomePeca(Peca p) {
    switch (p) {
        case Peca::Cartao: return L("Cartão SD", "SD card", "Tarjeta SD");
        case Peca::Wifi: return "Wi-Fi";
        case Peca::Bluetooth: return "Bluetooth";
        case Peca::Tela: return L("Tela", "Screen", "Pantalla");
        case Peca::Bateria: return L("Bateria", "Battery", "Batería");
        case Peca::Som: return L("Alto-falante", "Speaker", "Altavoz");
        case Peca::Teclado: return L("Teclado", "Keyboard", "Teclado");
        case Peca::Interna: return L("Memória interna", "Internal storage", "Memoria interna");
        case Peca::Ir: return L("Infravermelho", "Infrared", "Infrarrojo");
        case Peca::Microfone: return L("Microfone", "Microphone", "Micrófono");
        default: return "USB";
    }
}

const uint8_t* iconePeca(Peca p, bool grande) {
    static const uint8_t* const M[PECAS][2] = {
        {cf_armaz, dg_disco}, {cf_wifi, dg_wifi}, {cf_bluetooth, dg_bt}, {ps_bloqueio, dg_tela},
        {cf_bateria, dg_bateria}, {cf_som, dg_som}, {dv_teclado, dg_teclado}, {cf_apps, dg_cpu},
        {lan_brilho, dg_ir}, {dv_mic, dg_mic}, {dv_usb, dg_usb}};
    return M[(int)p][grande];
}

const char* situacao(Peca p) {
    switch (dispositivos::estado(p)) {
        case Estado::Ok: return "OK";
        case Estado::Desligado: return L("Desligado", "Off", "Apagado");
        case Estado::Ausente: return L("Sem cartão", "No card", "Sin tarjeta");
        case Estado::Testar: return L("Testar", "Test", "Probar");
        default: return L("Com erro", "Error", "Con error");
    }
}

struct Dispositivos : Pagina {
    static constexpr int VISIVEIS = 6, Y0 = 44, PASSO = 16;
    Peca ordem[PECAS];
    int sel = 0, topo = 0;
    int ficha = -1, botao = 0;
    bool ativo = true;
    Estado visto[PECAS];

    Dispositivos() {
        ::dispositivos::conferir();
        ordenar();
    }
    // Os que têm problema vêm primeiro.
    void ordenar() {
        int n = 0;
        for (int erro = 1; erro >= 0; erro--)
            for (int i = 0; i < PECAS; i++)
                if ((::dispositivos::estado((Peca)i) == Estado::Erro) == (bool)erro) ordem[n++] = (Peca)i;
        lembrar();
    }
    void lembrar() { for (int i = 0; i < PECAS; i++) visto[i] = ::dispositivos::estado(ordem[i]); }

    bool comAbas() const override { return ficha < 0; }

    void linha(int i) {
        if (i < topo || i >= topo + VISIVEIS) return;
        const Peca p = ordem[i];
        const Estado e = ::dispositivos::estado(p);
        const int cy = Y0 + (i - topo) * PASSO, y = cy - texto::altura(estilo::leitura()) / 2;
        const Fundo f = fundoTema();
        const bool foco = i == sel && ativo, ruim = e == Estado::Erro;
        hal::tela().fillRect(0, cy - 8, 232, PASSO, f.corSolida);
        icone_alfa::mascara(iconePeca(p, false), 12, 12, 14, cy - 6, janela::corTexto(), f.corSolida);
        texto::desenhar(f, foco ? estilo::info() : estilo::leitura(), nomePeca(p), 30, y, janela::corTexto());
        const auto c = texto::desenhar(f, ruim ? estilo::info() : estilo::leitura(), situacao(p), 226, y,
                                       ruim ? janela::corVermelho() : e == Estado::Testar ? seletor::cor() : janela::corValor(), Alinha::Direita);
        if (ruim) icone_alfa::mascara(dv_alerta, 14, 14, c.x - 17, cy - 7, janela::corVermelho(), f.corSolida);
        alvo::item(0, cy - 8, 232, PASSO, 40, cy);
        if (foco) seletor::desenharEm(14, cy, true, f.corSolida);
    }

    void itens() {
        hal::tela().fillRect(232, 36, 8, 97, janela::corFundo());
        for (int k = 0; k < VISIVEIS; k++) linha(topo + k);
        rolagem(37, 94, PECAS, VISIVEIS, topo);
    }

    // --- A ficha de um dispositivo ---

    struct Dado { const char* nome; char valor[56]; };

    int dados(Peca p, Dado* d) {
        int n = 0;
        auto por = [&](const char* nome, const char* v) { d[n].nome = nome; strlcpy(d[n++].valor, v, sizeof(d[0].valor)); };
        char b[56];
        const char* versao = L("Versão", "Version", "Versión");
        const char* tipo = L("Tipo", "Type", "Tipo");
        const char* ligadoEm = L("Conectado a", "Connected to", "Conectado a");
        auto programa = [&] {  // o rádio não tem um programa separado: ele vem no sistema
            snprintf(b, sizeof(b), L("vem no Aurium %s", "part of Aurium %s", "incluido en Aurium %s"), AURIUM_VERSAO);
            por(L("Programa", "Software", "Programa"), b);
            if (atualizacao::disponivel()) snprintf(b, sizeof(b), L("Aurium %s disponível", "Aurium %s available", "Aurium %s disponible"), atualizacao::versaoNova());
            else strlcpy(b, atualizacao::conferida() ? L("em dia", "up to date", "al día") : L("ainda não procurada", "not checked yet", "aún no buscada"), sizeof(b));
            por(L("Atualização", "Update", "Actualización"), b);
        };
        auto espaco = [&](uint64_t total, uint64_t usado) {
            const bool gb = total >= 1ull << 30;
            const double k = gb ? 1073741824.0 : 1048576.0;
            snprintf(b, sizeof(b), "%.1f %s", (total > usado ? total - usado : 0) / k, gb ? "GB" : "MB");
            por(L("Livre", "Free", "Libre"), b);
            snprintf(b, sizeof(b), "%.1f %s", total / k, gb ? "GB" : "MB");
            por("Total", b);
            if (idioma::atual() != idioma::Lingua::En)
                for (int i = n - 2; i < n; i++) if (char* q = strchr(d[i].valor, '.')) *q = ',';
        };
        switch (p) {
            case Peca::Cartao:
                if (::dispositivos::estado(p) != Estado::Ok) break;
                por(tipo, SD.cardType() == CARD_SDHC ? "microSDHC / SDXC" : "microSD");
                espaco(SD.totalBytes(), SD.usedBytes());
                break;
            case Peca::Interna:
                por(tipo, L("dentro do aparelho", "inside the device", "dentro del aparato"));
                espaco(drives::cTotal(), drives::cUsado());
                break;
            case Peca::Wifi: {
                const char* r = wifi::conectadaEm();
                por(versao, "Wi-Fi 4 (2,4 GHz)");
                por(ligadoEm, r ? r : L("nenhuma rede", "no network", "ninguna red"));
                programa();
                break;
            }
            case Peca::Bluetooth:
                por(versao, "Bluetooth 5 (LE)");
                por(L("Antena", "Antenna", "Antena"), L("a mesma do Wi-Fi", "shared with Wi-Fi", "la misma del Wi-Fi"));
                programa();
                break;
            case Peca::Tela:
                por(L("Tamanho", "Size", "Tamaño"), L("240 x 135 pontos", "240 x 135 pixels", "240 x 135 puntos"));
                por(L("Controlador", "Controller", "Controlador"), "ST7789");
                break;
            case Peca::Bateria:
                snprintf(b, sizeof(b), "%d%%", hal::bateriaPorcento());
                por(L("Carga", "Charge", "Carga"), b);
                snprintf(b, sizeof(b), "%.2f V", hal::bateriaMv() / 1000.0);
                por(L("Tensão", "Voltage", "Tensión"), b);
                break;
            case Peca::Som:
                snprintf(b, sizeof(b), "%d%%", config::aparelho().volume);
                por("Volume", b);
                if (idioma::atual() == idioma::Lingua::Es) d[n - 1].nome = "Volumen";
                break;
            case Peca::Teclado:
                por(L("Teclas", "Keys", "Teclas"), "56");
                por(L("Se ele travar", "If it freezes", "Si se bloquea"), L("aperte o botão G0", "press the G0 button", "pulsa el botón G0"));
                break;
            case Peca::Ir:
                por(L("Alcance", "Range", "Alcance"), L("só envia, não recebe", "sends only", "solo envía"));
                break;
            case Peca::Microfone: por(tipo, L("dentro do aparelho", "inside the device", "dentro del aparato")); break;
            case Peca::Usb:
                por(L("Cabo", "Cable", "Cable"), usb_modo::cabo() ? L("num computador", "in a computer", "en un ordenador")
                                                                  : L("sem computador", "no computer", "sin ordenador"));
                por(L("Funciona como", "Works as", "Funciona como"), L("porta serial", "serial port", "puerto serie"));
                break;
        }
        return n;
    }

    // O título do erro e o que fazer, em até 3 linhas.
    void erro(Peca p, const char*& que, const char*& fazer) {
        const char* reinicie = L("Tente Reconectar. Se não resolver, desligue e ligue o aparelho.",
                                 "Try Reconnect. If it does not help, turn the device off and on.",
                                 "Prueba Reconectar. Si no se resuelve, apaga y enciende el aparato.");
        fazer = reinicie;
        que = L("Parou de responder", "Stopped responding", "Dejó de responder");
        if (p == Peca::Cartao && ::dispositivos::estado(p) == Estado::Ausente) {
            que = L("Nenhum cartão encontrado", "No card found", "No se encontró la tarjeta");
            fazer = L("Encaixe um cartão microSD e escolha Reconectar. Não precisa desligar o aparelho.",
                      "Insert a microSD card and choose Reconnect. No need to turn the device off.",
                      "Inserta una tarjeta microSD y elige Reconectar. No hace falta apagar el aparato.");
        } else if (p == Peca::Cartao && ::dispositivos::semFormato()) {
            que = L("Formato não reconhecido", "Unknown format", "Formato no reconocido");
            fazer = L("O cartão responde, mas não está em FAT32. Formate-o em FAT32 num computador.",
                      "The card responds, but it is not FAT32. Format it as FAT32 on a computer.",
                      "La tarjeta responde, pero no está en FAT32. Formatéala en FAT32 en un ordenador.");
        } else if (p == Peca::Cartao) {
            que = L("O cartão parou de responder", "The card stopped responding", "La tarjeta dejó de responder");
            fazer = L("Tente Reconectar. Se não resolver, tire o cartão, coloque de novo e repita.",
                      "Try Reconnect. If it does not help, take the card out, put it back and repeat.",
                      "Prueba Reconectar. Si no se resuelve, saca la tarjeta, ponla de nuevo y repite.");
        } else if (p == Peca::Bluetooth) {
            que = L("O Bluetooth não ligou", "Bluetooth did not turn on", "El Bluetooth no se encendió");
            fazer = L("Pode ter faltado memória. Feche algum programa e tente Reconectar.",
                      "There may not be enough memory. Close a program and try Reconnect.",
                      "Puede faltar memoria. Cierra algún programa y prueba Reconectar.");
        }
    }

    bool temTeste(Peca p) const { return p == Peca::Som || p == Peca::Ir || p == Peca::Microfone; }

    int nBotoes(Peca p) const { return temTeste(p) ? 2 : 1; }
    void botoes(Peca p) {
        const char* r[2];
        int n = 0;
        if (temTeste(p)) r[n++] = L("Testar", "Test", "Probar");
        r[n++] = ::dispositivos::estado(p) == Estado::Desligado ? L("Ligar", "Turn on", "Encender") : L("Reconectar", "Reconnect", "Reconectar");
        atalho::escolher(r, n, letras);
        const Fundo f = fundoTema();
        const Fonte fo = estilo::info();
        const int y = 121 - texto::altura(fo) / 2;
        hal::tela().fillRect(0, 111, 240, 22, f.corSolida);
        int x = 228;
        for (int i = n - 1; i >= 0; i--) {
            x -= texto::largura(fo, r[i]);
            texto::desenhar(f, fo, r[i], x, y, seletor::cor());
            atalho::sublinhar(fo, r[i], letras[i].pos, x, y, seletor::cor());
            if (i == botao && ativo) seletor::desenharEm(x, 121, true, f.corSolida);
            x -= 18;
        }
    }

    void desenharFicha() {
        const Peca p = ordem[ficha];
        const Estado e = ::dispositivos::estado(p);
        const Fundo f = fundoTema();
        const uint16_t cv = janela::corVermelho();
        icone_alfa::mascara(iconePeca(p, true), 20, 20, 12, 19, janela::corTexto(), f.corSolida);
        texto::desenhar(f, estilo::titulo(), nomePeca(p), 40, 29 - texto::altura(estilo::titulo()) / 2, janela::corTexto());
        if (e == Estado::Erro || e == Estado::Ausente) {
            const char *que, *fazer;
            erro(p, que, fazer);
            const uint16_t c = e == Estado::Erro ? cv : janela::corTexto();
            icone_alfa::mascara(dv_alerta, 14, 14, 12, 46, c, f.corSolida);
            janela::escrever(estilo::info(), que, 32, 46, c, 200);
            paragrafo(fazer, 12, 64, 214, 3);
        } else {
            texto::desenhar(f, estilo::info(), situacao(p), 228, 29 - texto::altura(estilo::info()) / 2,
                            e == Estado::Desligado ? janela::corValor() : seletor::cor(), Alinha::Direita);
            Dado d[5];
            const int n = dados(p, d);
            for (int i = 0; i < n; i++) {
                const int y = 44 + 17 * i;
                const auto c = texto::desenhar(f, estilo::leitura(), d[i].nome, 12, y, janela::corValor());
                char b[56];
                janela::cortar(estilo::leitura(), d[i].valor, b, sizeof(b), 228 - c.x - c.w - 8);
                texto::desenhar(f, estilo::leitura(), b, 228, y, janela::corTexto(), Alinha::Direita);
            }
        }
        botoes(p);
    }

    void desenhar() override {
        lembrar();
        if (ficha >= 0) { desenharFicha(); return; }
        for (auto& l : letras) l = {};
        texto::desenhar(fundoTema(), estilo::info(), L("Dispositivos", "Devices", "Dispositivos"), 4, 16, janela::corTexto());
        itens();
    }

    void reler() override {  // o Wi-Fi e o Bluetooth mudam sozinhos
        for (int i = 0; i < PECAS; i++) {
            const Estado e = ::dispositivos::estado(ordem[i]);
            if (e == visto[i]) continue;
            visto[i] = e;
            if (ficha < 0) linha(i);
        }
    }
    void foco(bool sim) override {
        ativo = sim;
        if (ficha >= 0) botoes(ordem[ficha]);
        else linha(sel);
    }

    void aguarde(const char* s) {
        hal::tela().fillRect(0, 111, 240, 22, janela::corFundo());
        texto::desenhar(fundoTema(), estilo::leitura(), s, 228, 121 - texto::altura(estilo::leitura()) / 2, janela::corValor(), Alinha::Direita);
    }

    // Só a pessoa sabe se ouviu o som ou viu a luz.
    void perguntar(Peca p) {
        const char* m = p == Peca::Som
            ? L("Você ouviu dois sons?", "Did you hear two sounds?", "¿Has oído dos sonidos?")
            : L("Aponte a câmera do celular para a ponta do aparelho e teste de novo se precisar. A luz piscou na tela do celular?",
                "Point your phone camera at the end of the device and test again if needed. Did the light blink on the phone screen?",
                "Apunta la cámara del móvil a la punta del aparato y prueba otra vez si hace falta. ¿Parpadeó la luz en la pantalla del móvil?");
        const auto r = popup::mostrar(popup::Categoria::Decisao, nomePeca(p), m);
        if (r == popup::Escolha::Sim || r == popup::Escolha::Nao) ::dispositivos::responder(p, r == popup::Escolha::Sim);
    }

    Depois agir(Peca p) {
        const bool testar = temTeste(p) && botao == 0;
        if (!testar) {
            if (::dispositivos::ocupada(p)) {
                popup::mostrar(popup::Categoria::Bloqueio, nomePeca(p),
                               L("Em uso agora por um computador. Espere terminar e tente de novo.",
                                 "In use by a computer right now. Wait for it to finish and try again.",
                                 "En uso ahora por un ordenador. Espera a que termine y prueba de nuevo."));
                return Depois::Redesenhar;
            }
            const bool sessao = m5remote::estado() == m5remote::Estado::EmSessao;
            if (sessao && (p == Peca::Wifi || p == Peca::Usb) &&
                popup::mostrar(popup::Categoria::Decisao, nomePeca(p),
                               L("O computador que está acessando este aparelho pode ser desconectado. Continuar?",
                                 "The computer accessing this device may be disconnected. Continue?",
                                 "El ordenador que está accediendo a este aparato puede desconectarse. ¿Continuar?"), true) != popup::Escolha::Sim)
                return Depois::Redesenhar;
        }
        if (testar && p == Peca::Som && !config::aparelho().volume) {
            popup::mostrar(popup::Categoria::Info, nomePeca(p), L("O volume está em 0%. Aumente antes de testar.", "The volume is at 0%. Turn it up before testing.",
                                                                 "El volumen está al 0%. Súbelo antes de probar."));
            return Depois::Redesenhar;
        }
        aguarde(!testar                  ? L("Reconectando…", "Reconnecting…", "Reconectando…")
                : p == Peca::Microfone   ? L("Escutando…", "Listening…", "Escuchando…")
                                         : L("Testando…", "Testing…", "Probando…"));
        if (testar) ::dispositivos::testar(p);
        else ::dispositivos::reconectar(p);
        if (p == Peca::Som && !testar && config::aparelho().volume) ::dispositivos::testar(p);
        if ((p == Peca::Som && config::aparelho().volume) || (p == Peca::Ir && ::dispositivos::estado(p) != Estado::Erro)) perguntar(p);
        else if (::dispositivos::estado(p) == Estado::Ok && !testar) {
            // Quem apertou precisa saber que aconteceu algo: a ficha fica igual.
            popup::mostrar(popup::Categoria::Sucesso, nomePeca(p), p == Peca::Teclado ? L("Religado. Se ele travar de vez, aperte o botão G0 na lateral.",
                "Restarted. If it ever freezes, press the G0 button on the side.", "Reiniciado. Si se bloquea del todo, pulsa el botón G0 del lateral.")
                : L("Reconectado, sem reiniciar o aparelho.", "Reconnected, without restarting the device.", "Reconectado, sin reiniciar el aparato."));
        }
        return Depois::Redesenhar;
    }

    Depois tecla(Tecla k, int letra) override {
        if (ficha >= 0) {
            const Peca p = ordem[ficha];
            if (letra >= 0 && letra < nBotoes(p)) botao = letra;
            if (k == Tecla::Enter) return agir(p);
            if (k == Tecla::Esc || k == Tecla::Del) {
                ficha = -1;
                ordenar();
                for (int i = 0; i < PECAS; i++) if (ordem[i] == p) sel = i;
                topo = constrain(topo, max(0, sel - VISIVEIS + 1), sel);
                return Depois::Redesenhar;
            }
            if (k == Tecla::Cima || (k == Tecla::Tab && botao == nBotoes(p) - 1)) { botao = k == Tecla::Tab ? 0 : botao; return Depois::Barra; }
            const int antes = botao;
            if (k == Tecla::Direita || k == Tecla::Tab) botao = min(nBotoes(p) - 1, botao + 1);
            if (k == Tecla::Esquerda) botao = max(0, botao - 1);
            if (botao != antes) botoes(p);
            return Depois::Nada;
        }
        if (k == Tecla::Tab || (k == Tecla::Cima && !sel)) return Depois::Abas;
        if (k == Tecla::Esc || k == Tecla::Del) return Depois::Fechar;
        if (k == Tecla::Enter || k == Tecla::Direita) { ficha = sel; botao = 0; return Depois::Redesenhar; }
        const int antes = sel, tAntes = topo;
        if (k == Tecla::Cima) sel--;
        if (k == Tecla::Baixo) sel = min(PECAS - 1, sel + 1);
        if (sel == antes) return Depois::Nada;
        topo = constrain(topo, sel - VISIVEIS + 1, sel);
        if (topo != tAntes) itens();
        else { linha(antes); linha(sel); }
        return Depois::Nada;
    }
};

// --- Erros ----------------------------------------------------------------------------------

using ::erros::Erro;
using TipoErro = ::erros::Tipo;

struct Erros : Pagina {
    static constexpr int VISIVEIS = 6, Y0 = 44, PASSO = 16, OQUE_X = 102;
    std::unique_ptr<Erro[]> l;
    int n = 0, sel = 0, topo = 0;
    bool ficha = false, ativo = true, leu = false;
    char hoje[11] = "", ontem[11] = "";

    bool comAbas() const override { return !ficha; }

    void ler() {
        leu = true;
        if (relogio::acertado()) {
            time_t t = time(nullptr);
            struct tm m;
            localtime_r(&t, &m);
            strftime(hoje, sizeof(hoje), "%d/%m/%Y", &m);
            m.tm_mday--;
            m.tm_hour = 12;
            t = mktime(&m);
            localtime_r(&t, &m);
            strftime(ontem, sizeof(ontem), "%d/%m/%Y", &m);
        }
        l.reset(new (std::nothrow) Erro[::erros::MAX]);
        n = l ? ::erros::ler(l.get(), ::erros::MAX) : -1;
    }

    const char* quem(const Erro& e) const {
        if (e.tipo == TipoErro::Peca) return nomePeca((Peca)constrain((int)e.peca, 0, PECAS - 1));
        return e.quem[0] ? e.quem : L("Sistema", "System", "Sistema");
    }

    void oQue(const Erro& e, char* b, size_t tam) const {
        const char* s = "";
        switch (e.tipo) {
            case TipoErro::Memoria: s = L("Memória cheia", "Out of memory", "Memoria llena"); break;
            case TipoErro::NaoAbriu: s = L("Não abriu", "Did not open", "No se abrió"); break;
            case TipoErro::App: s = L("Erro no app", "App error", "Error en la app"); break;
            case TipoErro::Travou: s = L("Travou", "Crashed", "Se bloqueó"); break;
            case TipoErro::Preso: s = L("Não respondia", "Not responding", "No respondía"); break;
            case TipoErro::Energia: s = L("Faltou energia", "Power dropped", "Faltó energía"); break;
            case TipoErro::Peca: s = L("Com erro", "Error", "Con error"); break;
            case TipoErro::Ram: s = L("RAM com defeito", "Faulty RAM", "RAM defectuosa"); break;
            case TipoErro::Pouca: s = L("Pouca memória", "Low memory", "Poca memoria"); break;
            case TipoErro::Lento:
                snprintf(b, tam, L("Lento por %u,%u s", "Slow for %u.%u s", "Lento %u,%u s"), (unsigned)(e.lentoMs / 1000), (unsigned)(e.lentoMs / 100 % 10));
                return;
        }
        strlcpy(b, s, tam);
    }

    // Hoje: a hora. Ontem: "ontem". Antes: o dia. Sem a data (o relógio não estava certo), a hora.
    void quando(const Erro& e, char* b, size_t tam) const {
        const bool en = idioma::atual() != idioma::Lingua::Pt && idioma::atual() != idioma::Lingua::Es;
        if (e.data[0] == '?' || !strcmp(e.data, hoje) || strlen(e.data) < 10) strlcpy(b, e.hora, tam);
        else if (!strcmp(e.data, ontem) && !en) strlcpy(b, L("ontem", "", "ayer"), tam);
        else dia(e, b, tam, en);
    }
    static void dia(const Erro& e, char* b, size_t tam, bool en) {
        if (en) snprintf(b, tam, "%.2s/%.2s", e.data + 3, e.data);
        else snprintf(b, tam, "%.5s", e.data);
    }

    void linha(int i) {
        if (i < topo || i >= topo + VISIVEIS || i >= n) return;
        const Erro& e = l[i];
        const Fundo f = fundoTema();
        const Fonte fl = estilo::leitura();
        const int cy = Y0 + (i - topo) * PASSO, y = cy - texto::altura(fl) / 2;
        const bool foco = i == sel && ativo;
        hal::tela().fillRect(0, cy - 8, 232, PASSO, f.corSolida);
        janela::escrever(foco ? estilo::info() : fl, quem(e), 14, y, janela::corTexto(), OQUE_X - 18);
        char b[40], c[48];
        quando(e, b, sizeof(b));
        const auto h = texto::desenhar(f, fl, b, 228, y, janela::corTexto(), Alinha::Direita);
        oQue(e, c, sizeof(c));
        janela::escrever(fl, c, OQUE_X, y, ::erros::grave(e.tipo) ? janela::corVermelho() : janela::corValor(), h.x - OQUE_X - 6);
        alvo::item(0, cy - 8, 232, PASSO, 40, cy);
        if (foco) seletor::desenharEm(14, cy, true, f.corSolida);
    }

    void itens() {
        hal::tela().fillRect(232, 36, 8, 97, janela::corFundo());
        for (int k = 0; k < VISIVEIS; k++) linha(topo + k);
        rolagem(37, 94, n, VISIVEIS, topo);
    }

    // "; ↑  OK  FN ↓ x3" vira "cima, OK, baixo x3": a fonte não tem as setas.
    static void teclasLegiveis(const char* s, char* out, size_t tam) {
        static const struct { const char* de; const char* pt; const char* en; const char* es; } T[] = {
            {"↑", "cima", "up", "arriba"}, {"↓", "baixo", "down", "abajo"},
            {"←", "esquerda", "left", "izquierda"}, {"→", "direita", "right", "derecha"}};
        out[0] = 0;
        while (*s) {
            const char* fim = strstr(s, "  ");
            char um[32];
            snprintf(um, sizeof(um), "%.*s", (int)(fim ? fim - s : strlen(s)), s);
            if (out[0]) strlcat(out, ", ", tam);
            const char* seta = nullptr;
            for (auto& t : T)
                if ((seta = strstr(um, t.de))) {
                    strlcat(out, L(t.pt, t.en, t.es), tam);
                    strlcat(out, seta + strlen(t.de), tam);
                    break;
                }
            if (!seta) strlcat(out, um, tam);
            if (!fim) break;
            s = fim + 2;
        }
    }

    void desenharFicha() {
        const Erro& e = l[sel];
        const Fundo f = fundoTema();
        const Fonte fl = estilo::leitura();
        const uint16_t c = ::erros::grave(e.tipo) ? janela::corVermelho() : janela::corValor();
        char b[120], d[40];
        for (auto& x : letras) x = {};
        strlcpy(d, e.hora, sizeof(d));
        if (e.data[0] != '?' && strcmp(e.data, hoje) && strlen(e.data) >= 10) {
            dia(e, d, sizeof(d), idioma::atual() != idioma::Lingua::Pt && idioma::atual() != idioma::Lingua::Es);
            strlcat(d, "  ", sizeof(d));
            strlcat(d, e.hora, sizeof(d));
        }
        icone_alfa::mascara(dv_alerta, 14, 14, 12, 21, c, f.corSolida);
        const auto h = texto::desenhar(f, fl, d, 228, 28 - texto::altura(fl) / 2, janela::corValor(), Alinha::Direita);
        janela::escrever(estilo::titulo(), quem(e), 34, 28 - texto::altura(estilo::titulo()) / 2, janela::corTexto(), h.x - 42);

        int y = 42;
        const int passo = max(15, texto::altura(fl));
        auto por = [&](const char* nome, const char* v) {
            if (!v[0] || y + texto::altura(fl) > 135) return;
            const auto r = texto::desenhar(f, fl, nome, 12, y, janela::corValor());
            char cv[120];
            janela::cortar(fl, v, cv, sizeof(cv), 220 - r.x - r.w);
            texto::desenhar(f, fl, cv, 228, y, janela::corTexto(), Alinha::Direita);
            y += passo;
        };
        oQue(e, b, sizeof(b));
        if (e.vezes > 1) snprintf(b + strlen(b), sizeof(b) - strlen(b), "  (%u x)", e.vezes);
        por(L("O que houve", "What happened", "Qué pasó"), b);
        if (!e.quem[0]) por(L("Onde", "Where", "Dónde"), e.lugar);
        snprintf(b, sizeof(b), "%u KB", e.livre);
        por(L("Memória livre", "Free memory", "Memoria libre"), b);
        // O erro de um app é uma frase comprida: vai por último, com a largura toda.
        if (e.tipo != TipoErro::App) {
            const char* v = strstr(e.detalhe, ": ");  // "Memória cheia: o app usava…": o começo já foi dito
            por(L("Detalhe", "Detail", "Detalle"), v && e.tipo == TipoErro::Memoria ? v + 2 : e.detalhe);
        }
        teclasLegiveis(e.teclas, b, sizeof(b));
        // Se não couber, valem as últimas.
        const char* t = b;
        const int cabe = 208 - texto::largura(fl, L("Antes disso", "Before that", "Antes de eso"));
        while (texto::largura(fl, t) > cabe) {
            const char* v = strstr(t, ", ");
            if (!v) break;
            t = v + 2;
        }
        por(L("Antes disso", "Before that", "Antes de eso"), t);
        por(L("Versão", "Version", "Versión"), e.versao);
        if (e.tipo == TipoErro::App) paragrafo(e.detalhe, 12, y, 216, min(3, (135 - y) / texto::altura(fl)));
    }

    void desenhar() override {
        if (ficha) { desenharFicha(); return; }
        const Fundo f = fundoTema();
        texto::desenhar(f, estilo::info(), L("Erros", "Errors", "Errores"), 4, 16, janela::corTexto());
        if (!leu) ler();
        if (n > 0) { itens(); return; }
        texto::desenhar(f, estilo::leitura(), n < 0 ? L("Não foi possível ler o registro", "Could not read the log", "No se pudo leer el registro")
                                                    : L("Nenhum erro guardado", "No errors saved", "Ningún error guardado"),
                        120, 74, janela::corValor(), Alinha::Centro);
    }

    void foco(bool sim) override {
        ativo = sim;
        if (!ficha && n > 0) linha(sel);
    }

    Depois tecla(Tecla k, int) override {
        if (ficha) {
            if (k == Tecla::Tab) return Depois::Barra;
            const int antes = sel;
            if (k == Tecla::Cima) { if (!sel) return Depois::Barra; sel--; }  // o erro ao lado, sem voltar à lista
            else if (k == Tecla::Baixo) sel = min(n - 1, sel + 1);
            else if (k == Tecla::Esc || k == Tecla::Del || k == Tecla::Esquerda || k == Tecla::Enter) ficha = false;
            else return Depois::Nada;
            topo = constrain(topo, max(0, sel - VISIVEIS + 1), sel);
            return !ficha || sel != antes ? Depois::Redesenhar : Depois::Nada;
        }
        if (k == Tecla::Tab || (k == Tecla::Cima && !sel)) return Depois::Abas;
        if (k == Tecla::Esc || k == Tecla::Del) return Depois::Fechar;
        if (n <= 0) return Depois::Nada;
        if (k == Tecla::Enter || k == Tecla::Direita) { ficha = true; return Depois::Redesenhar; }
        const int antes = sel, tAntes = topo;
        if (k == Tecla::Cima) sel--;
        if (k == Tecla::Baixo) sel = min(n - 1, sel + 1);
        if (sel == antes) return Depois::Nada;
        topo = constrain(topo, max(0, sel - VISIVEIS + 1), sel);
        if (topo != tAntes) itens();
        else { linha(antes); linha(sel); }
        return Depois::Nada;
    }
};

}  // namespace

int antesDasAbas() { return inicio::vale() ? 141 : 159; }  // com cinco abas, elas começam 18 px antes
std::unique_ptr<Pagina> erros() { return std::unique_ptr<Pagina>(new Erros); }
std::unique_ptr<Pagina> desempenho() { return std::unique_ptr<Pagina>(new Desempenho); }
std::unique_ptr<Pagina> aoLigar() { return std::unique_ptr<Pagina>(new AoLigar); }
std::unique_ptr<Pagina> dispositivos() { return std::unique_ptr<Pagina>(new Dispositivos); }

}  // namespace tarefas_paginas

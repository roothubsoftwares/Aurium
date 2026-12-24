#include "cores.h"
#include "status.h"

#include <Arduino.h>
#include "../core/bluetooth.h"
#include "../core/config.h"
#include "../core/idioma.h"
#include "../core/m5remote.h"
#include "../core/registro.h"
#include "../core/relogio.h"
#include "../core/sistema.h"
#include "../core/wifi.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "barra.h"
#include "estilo.h"
#include "gaveta.h"
#include "icone_alfa.h"
#include "janela.h"
#include "ponteiro.h"
#include "seletor.h"
#include "tela_energia.h"
#include "texto.h"

namespace status {

namespace {

using janela::L;
using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

enum Linha { Atalhos, Volume, Brilho, N_LINHAS };
enum Atalho { Wifi, Bluetooth, Mensagens, Remote, N_ATALHOS };
constexpr uint16_t APAGADO = 0x9CD3;  // #999999

// A geometria: hora e data centradas e três linhas bem separadas. A bateria fica só na barra.
// Só a data muda com o tamanho do texto, e cabe no mesmo lugar.
constexpr int PX = 123, PW = 240 - PX, MARGEM = 14, MARGEM_D = 8;
constexpr int HORA_Y = 12, DATA_Y = 36, ATALHO_Y = 70, VOLUME_Y = 96, BRILHO_Y = 117;
constexpr int BARRA_X = 32, BARRA_L = PW - BARRA_X - MARGEM_D, BARRA_H = 4;

struct Painel {
    int x;  // começo do painel (muda durante a animação)
    uint16_t fundo, texto, trilho, vivo;
    int linha = Atalhos, atalho = Wifi;
    bool mudou = false;  // volume, brilho ou Wi-Fi: gravar ao fechar
    int minuto = -1;
    uint32_t recadoAte = 0;
};

int atalhoX(const Painel& p, int i) { return p.x + MARGEM + 6 + i * (PW - MARGEM - MARGEM_D - 12) / 3; }
int valorY(int l) { return l == Volume ? VOLUME_Y : BRILHO_Y; }

bool ligado(int i) {
    switch (i) {
        case Wifi: return config::aparelho().wifiLigado;
        case Bluetooth: return bluetooth::ligado();
        case Mensagens: return bluetooth::ligado() && config::conta().mensagens;
        case Remote: return m5remote::temSeguro();  // há um computador seguro pareado
        default: return false;
    }
}

void desenharAtalho(const Painel& p, int i) {
    static const uint8_t* const LIGADO[N_ATALHOS] = {st_wifi, st_bt, st_msg, st_remote};
    static const uint8_t* const DESLIGADO[N_ATALHOS] = {st_wifi, st_bt_off, st_msg, st_remote};
    const int cx = atalhoX(p, i), cy = ATALHO_Y;
    const bool on = ligado(i);
    hal::tela().fillRect(cx - 6, cy - 6, 12, 12, p.fundo);
    icone_alfa::mascara(on ? LIGADO[i] : DESLIGADO[i], 12, 12, cx - 6, cy - 6, on ? p.vivo : APAGADO, p.fundo);
    alvo::item(cx - 11, cy - 11, 22, 22);
}

void desenharValor(const Painel& p, int l) {
    auto& t = hal::tela();
    const int v = l == Volume ? config::aparelho().volume : config::aparelho().brilho;
    const int bx = p.x + BARRA_X, y = valorY(l) - BARRA_H / 2, cheia = BARRA_L * v / 100;
    t.fillRect(bx, y, cheia, BARRA_H, p.vivo);
    t.fillRect(bx + cheia, y, BARRA_L - cheia, BARRA_H, p.trilho);
    alvo::valor(bx, y - 7, BARRA_L, BARRA_H + 14, v);
}

// "Ter, 22 dez", ou um recado por um instante.
void desenharData(const Painel& p, const char* recado = nullptr) {
    char s[48] = "";
    int ds, dia, mes, ano;
    if (recado) {
        strlcpy(s, recado, sizeof(s));
    } else if (relogio::data(ds, dia, mes, ano)) {
        static const char* const DIAS[3][7] = {{"Dom", "Seg", "Ter", "Qua", "Qui", "Sex", "Sáb"},
                                               {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"},
                                               {"Dom", "Lun", "Mar", "Mié", "Jue", "Vie", "Sáb"}};
        static const char* const MESES[3][12] = {
            {"jan", "fev", "mar", "abr", "mai", "jun", "jul", "ago", "set", "out", "nov", "dez"},
            {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},
            {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"}};
        const int i = idioma::indice(), k = i == 0 || i == 2 ? i : 1;  // um idioma de pacote usa o inglês
        if (k == 1) snprintf(s, sizeof(s), "%s, %s %d", DIAS[k][ds], MESES[k][mes - 1], dia);
        else snprintf(s, sizeof(s), "%s, %d %s", DIAS[k][ds], dia, MESES[k][mes - 1]);
    }
    texto::faixa(Fundo::cor(p.fundo), estilo::info(), s, p.x, DATA_Y, PW, estilo::altInfo(), p.texto, Alinha::Centro);
}

void desenharHora(Painel& p) {
    int h, m;
    relogio::horaMinuto(h, m);
    p.minuto = m;
    if (!config::aparelho().formato24h) h = h % 12 == 0 ? 12 : h % 12;
    char s[8];
    snprintf(s, sizeof(s), config::aparelho().formato24h ? "%02d:%02d" : "%d:%02d", h, m);
    const int w = texto::largura(Fonte::M26, "00:00") + 2;
    texto::faixa(Fundo::cor(p.fundo), Fonte::M26, s, p.x + (PW - w) / 2, HORA_Y, w, 20, p.texto, Alinha::Centro, -1, -6);
}

void marcar(const Painel& p, bool ativo) {
    const bool atalho = p.linha == Atalhos;
    const int x = atalho ? atalhoX(p, p.atalho) - 6 : p.x + MARGEM;
    seletor::desenharEm(x, atalho ? ATALHO_Y : valorY(p.linha), ativo, p.fundo);
}

void desenhar(Painel& p) {
    hal::tela().fillRect(p.x, 0, PW, 135, p.fundo);
    alvo::painel(p.x, 0, PW, 135, p.x + 1, 134);
    desenharHora(p);
    desenharData(p);
    for (int i = 0; i < N_ATALHOS; i++) desenharAtalho(p, i);
    for (int l : {(int)Volume, (int)Brilho}) {
        icone_alfa::mascara(l == Volume ? st_volume : st_brilho, 10, 10, p.x + MARGEM, valorY(l) - 5, p.texto, p.fundo);
        desenharValor(p, l);
    }
    marcar(p, true);
}

void recado(Painel& p, const char* s) {
    desenharData(p, s);
    p.recadoAte = millis() + 1500;
}

// O nome do ícone em foco, no lugar da data por um instante.
void nomeAtalho(Painel& p) {
    static const char* const NOMES[3][N_ATALHOS] = {{"Wi-Fi", "Bluetooth", "Mensagens", "Aurium Remote"},
                                                    {"Wi-Fi", "Bluetooth", "Messages", "Aurium Remote"},
                                                    {"Wi-Fi", "Bluetooth", "Mensajes", "Aurium Remote"}};
    recado(p, L(NOMES[0][p.atalho], NOMES[1][p.atalho], NOMES[2][p.atalho]));
}

// Bluetooth ou as mensagens do celular: liga e desliga. Falso = é preciso parear antes.
bool alternarBt(Painel& p, bool mensagens) {
    const bool sim = !ligado(mensagens ? Mensagens : Bluetooth);
    if (sim) recado(p, L("Ligando…", "Turning on…", "Encendiendo…"));  // a pilha leva um instante
    if (!(mensagens ? bluetooth::receber(sim) : bluetooth::ligar(sim))) {
        recado(p, L("Falta memória", "Not enough memory", "Falta memoria"));
        return true;
    }
    bluetooth::Aparelho a[bluetooth::MAX_APARELHOS];
    if (sim && !bluetooth::lembrados(a)) return false;
    recado(p, mensagens ? sim ? L("Mensagens ligadas", "Messages on", "Mensajes activos")
                              : L("Mensagens desligadas", "Messages off", "Mensajes apagados")
                        : sim ? L("Bluetooth ligado", "Bluetooth on", "Bluetooth activo")
                              : L("Bluetooth desligado", "Bluetooth off", "Bluetooth apagado"));
    return true;
}

void mudarValor(Painel& p, int d) {
    auto& a = config::aparelho();
    if (p.linha == Volume) {
        a.volume = constrain((int)a.volume + d, 0, 100);
        hal::volume(a.volume);
        hal::bip();
    } else {
        a.brilho = constrain((int)a.brilho + d, 10, 100);
        sistema::definirBrilho(a.brilho * 255 / 100);
    }
    p.mudou = true;
    desenharValor(p, p.linha);
    char s[32];
    if (p.linha == Volume) snprintf(s, sizeof(s), "%s %d%%", L("Volume", "Volume", "Volumen"), a.volume);
    else snprintf(s, sizeof(s), "%s %d%%", L("Brilho", "Brightness", "Brillo"), a.brilho);
    recado(p, s);
}

}  // namespace

Saida abrir() {
    Painel p;
    p.x = PX;
    const bool escuro = janela::escuro();
    p.fundo = janela::corFundo();
    p.texto = janela::corTexto();
    p.trilho = cor::tema(escuro).trilho;
    p.vivo = estilo::destaque();
    registro::evento("Abriu o Status");
    tela_energia::escurecerArea(0, 0, 240, 135, 50);
    gaveta::Gaveta g(PX, 0, PW, 135, false);
    g.abrir([&](int x) {
        p.x = x;
        desenhar(p);
        p.x = PX;
    });

    Saida saida = Saida::Fechou;
    bool sair = false;
    bool bt = ligado(Bluetooth);
    while (!sair) {
        sistema::tick();
        if (sistema::bloqueioPendente()) break;
        int h, m;
        relogio::horaMinuto(h, m);
        if (m != p.minuto) { desenharHora(p); if (!p.recadoAte) desenharData(p); }
        if (p.recadoAte && (int32_t)(millis() - p.recadoAte) >= 0) { p.recadoAte = 0; desenharData(p); }
        if (ligado(Bluetooth) != bt) {  // desliga sozinho depois de um tempo sem uso
            bt = !bt;
            desenharAtalho(p, Bluetooth);
            desenharAtalho(p, Mensagens);
        }
        teclado::Evento ev;
        while (!sair && teclado::proximo(ev)) {
            if (ev.tipo == teclado::Tipo::MenuOpcoes && p.linha == Atalhos) {  // segurou o Enter
                if (p.atalho == Wifi) saida = Saida::Wifi;
                else if (p.atalho == Bluetooth || p.atalho == Mensagens) saida = Saida::Bluetooth;
                sair = saida != Saida::Fechou;
                continue;
            }
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            const Tecla k = janela::seta(ev);
            if (k == Tecla::Esc || k == Tecla::Del) { sair = true; break; }
            int linha = p.linha, atalho = p.atalho;
            if (k == Tecla::Cima) linha = (linha + N_LINHAS - 1) % N_LINHAS;
            else if (k == Tecla::Baixo || k == Tecla::Tab) linha = (linha + 1) % N_LINHAS;
            else if (k == Tecla::Esquerda || k == Tecla::Direita) {
                const int d = k == Tecla::Direita ? 1 : -1;
                if (linha == Atalhos) atalho = constrain(atalho + d, 0, N_ATALHOS - 1);
                else if (linha == Volume || linha == Brilho) mudarValor(p, 10 * d);
            } else if (k == Tecla::Enter) {
                if (linha != Atalhos) continue;
                if (atalho == Wifi) {
                    auto& a = config::aparelho();
                    a.wifiLigado = !a.wifiLigado;
                    p.mudou = true;
                    if (!a.wifiLigado) {
                        wifi::desligar();
                        recado(p, L("Wi-Fi desligado", "Wi-Fi off", "Wi-Fi apagado"));
                    } else if (wifi::redesSalvas()) {
                        wifi::conectarSalvas();
                        recado(p, L("Conectando…", "Connecting…", "Conectando…"));
                    } else { saida = Saida::Wifi; sair = true; }
                } else if (atalho == Bluetooth) {
                    if (!alternarBt(p, false)) { saida = Saida::Bluetooth; sair = true; }
                } else if (atalho == Remote) {
                    saida = Saida::Remote;
                    sair = true;
                } else {
                    if (!alternarBt(p, true)) { saida = Saida::Bluetooth; sair = true; }
                }
                for (int i = 0; i < N_ATALHOS; i++) desenharAtalho(p, i);
            }
            if (linha != p.linha || atalho != p.atalho) {
                marcar(p, false);
                p.linha = linha;
                p.atalho = atalho;
                marcar(p, true);
                if (linha == Atalhos) nomeAtalho(p);
            }
        }
    }
    // Um atalho ou o bloqueio já abrem outra tela por cima: sem animação.
    if (sair && saida == Saida::Fechou) g.fechar();
    if (p.mudou) config::salvar();
    return saida;
}

}  // namespace status

#include "tela_bloqueio.h"

#include <Arduino.h>
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/relogio.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "cores.h"
#include "fundo.h"
#include "tela_login.h"
#include "texto.h"

namespace tela_bloqueio {

namespace {

using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

// Layout (seção 5, item 3): tudo a 10 px das bordas.
constexpr int MARGEM = 10;
constexpr int HORA_Y = 10, MINUTO_Y = 55, DATA_Y = 105;

struct Estado {
    Fundo fundo;
    int hora = -1, minuto = -1;
    char data[32] = "";
    texto::Caixa cxHora, cxMinuto, cxData, cxTemp;
};

Fundo fundoDaConta(int) { return fundo::dePreferencia(config::conta().fundoBloqueio, fundo::bloqueioPadrao()); }

void desenharSeta() {
    // Dica de desbloqueio: 22x11, a 10 px da borda direita, centrada na altura da data.
    hal::tela().fillTriangle(219, 109, 208, 120, 230, 120, cor::BRANCO);
}

// Redesenha só o que mudou (dirty rectangles): minutos todo minuto, a hora quando muda.
void atualizarRelogio(Estado& e, bool tudo) {
    int h, m;
    relogio::horaMinuto(h, m);
    char t[4];
    if (tudo || h != e.hora) {
        if (!config::aparelho().formato24h) h = h % 12 == 0 ? 12 : h % 12;  // 9.5: de 1 a 12
        snprintf(t, sizeof(t), "%02d", h);
        e.cxHora = texto::trocar(e.fundo, e.cxHora, Fonte::R40, t, MARGEM, HORA_Y, cor::BRANCO);
        e.hora = h;
    }
    if (tudo || m != e.minuto) {
        snprintf(t, sizeof(t), "%02d", m);
        e.cxMinuto = texto::trocar(e.fundo, e.cxMinuto, Fonte::R40, t, MARGEM, MINUTO_Y, cor::BRANCO);
        e.minuto = m;
    }
    // Data: só com a hora acertada.
    char d[32] = "";
    int sem, dia, mes;
    if (relogio::data(sem, dia, mes)) idioma::dataCurta(d, sizeof(d), sem, dia, mes);
    if (tudo || strcmp(d, e.data) != 0) {
        if (*d) e.cxData = texto::trocar(e.fundo, e.cxData, Fonte::R18, d, MARGEM, DATA_Y, cor::BRANCO);
        else if (e.cxData.w) { fundo::restaurar(e.fundo, e.cxData.x, e.cxData.y, e.cxData.w, e.cxData.h); e.cxData = {}; }
        strlcpy(e.data, d, sizeof(e.data));
    }
}

void desenharTudo(Estado& e, int conta) {
    e = Estado();
    e.fundo = fundoDaConta(conta);
    fundo::desenhar(e.fundo);
    // Temperatura só pela internet (Open-Meteo). Sem Wi-Fi conectado: "--°C".
    e.cxTemp = texto::desenhar(e.fundo, Fonte::R18, "--°C", 240 - MARGEM, HORA_Y, cor::BRANCO, Alinha::Direita);
    desenharSeta();
    atualizarRelogio(e, true);
}

// ▲: a seta do Fn, ou ";" e ":" sem o Fn. As outras teclas não fazem nada, para o
// aparelho não desbloquear sem querer dentro de uma bolsa.
bool ehSetaCima(const teclado::Evento& ev) {
    if (ev.tipo != teclado::Tipo::Tecla) return false;
    return ev.tecla == Tecla::Cima || (ev.tecla == Tecla::Caractere && (ev.c == ';' || ev.c == ':'));
}

}  // namespace

Saida executar(int conta) {
    Estado e;
    desenharTudo(e, conta);
    sistema::limparBloqueio();
    Serial.printf("[bloqueio] conta %s bloqueada\n", contas::conta(conta).id);

    for (;;) {
        sistema::tick();
        sistema::limparBloqueio();  // já está bloqueado
        if (!sistema::telaApagada()) atualizarRelogio(e, false);

        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            const bool temSenha = contas::conta(conta).temSenha;
            // Opt + Esc direto aqui: só para contas sem senha (as com senha usam o texto
            // "Trocar de perfil" da tela de senha).
            if (ev.tipo == teclado::Tipo::Atalho && ev.tecla == Tecla::Esc) {
                if (!temSenha && contas::quantidade() > 1) return Saida::TrocarPerfil;
                continue;
            }
            if (!ehSetaCima(ev)) continue;
            if (!temSenha) return Saida::Desbloqueou;
            switch (tela_login::senhaDesbloqueio(conta)) {
                case tela_login::Desbloqueio::Entrou: return Saida::Desbloqueou;
                case tela_login::Desbloqueio::TrocarPerfil: return Saida::TrocarPerfil;
                case tela_login::Desbloqueio::Voltou:
                    desenharTudo(e, conta);
                    sistema::limparBloqueio();
                    break;
            }
            break;  // a tela mudou: descarta o resto desta leva de teclas
        }
    }
}

}  // namespace tela_bloqueio

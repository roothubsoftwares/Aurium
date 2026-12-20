#include "tela_bloqueio.h"

#include <Arduino.h>
#include "../core/clima.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/relogio.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "cores.h"
#include "fundo.h"
#include "icone_alfa.h"
#include "../recursos/gerado/recursos.h"
#include "tela_login.h"
#include "texto.h"

namespace tela_bloqueio {

namespace {

using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

// Layout (protótipo de 2026-12-20): temperatura e ícone do tempo, a hora "10:15" e a data
// embaixo à esquerda, a ▲ embaixo à direita, sobre um gradiente escuro de 110 linhas.
constexpr int TEXTO_X = 9;
constexpr int TEMP_Y = 62, HORA_Y = 75, DATA_Y = 112;
constexpr int ICONE_TAM = 14, ICONE_Y = 64, ICONE_ESPACO = 4;

struct Estado {
    Fundo fundo;
    int hora = -1, minuto = -1;
    char data[40] = "";
    texto::Caixa cxHora, cxData, cxTemp;
    int iconeX = -1;
    bool tempValida = false;
    uint32_t versaoClima = 0;
};

Fundo fundoDaConta(int) {
    Fundo f = fundo::dePreferencia(config::conta().fundoBloqueio, fundo::bloqueioPadrao());
    f.gradiente = true;  // 110 linhas, de 0% a 80% de preto (o protótipo)
    f.gradAltura = 110;
    f.gradMax = 205;
    return f;
}

void desenharSeta() {
    // Dica de desbloqueio: 7x7, a 10 px da borda direita, na altura da data.
    hal::tela().fillTriangle(227, 117, 224, 123, 230, 123, cor::BRANCO);
}

const uint8_t* iconeClima(const clima::Leitura& l) {
    switch (l.tipo) {
        case clima::Tipo::Limpo: return l.dia ? clima_sol : clima_lua;
        case clima::Tipo::PoucasNuvens: return l.dia ? clima_poucas_dia : clima_poucas_noite;
        case clima::Tipo::Nublado: return clima_nuvem;
        case clima::Tipo::Neblina: return clima_neblina;
        case clima::Tipo::Chuva: return clima_chuva;
        case clima::Tipo::Neve: return clima_neve;
        default: return clima_tempestade;
    }
}

// Temperatura pelo Open-Meteo; sem Wi-Fi ou sem resposta: "--°C" e sem ícone.
void desenharClima(Estado& e, bool tudo) {
    const clima::Leitura l = clima::atual();
    if (!tudo && l.valida == e.tempValida && (!l.valida || l.versao == e.versaoClima)) return;
    if (e.iconeX >= 0) fundo::restaurar(e.fundo, e.iconeX, ICONE_Y, ICONE_TAM, ICONE_TAM);
    e.iconeX = -1;
    char t[12];
    if (l.valida) snprintf(t, sizeof(t), "%d°C", l.temperatura);
    else strlcpy(t, "--°C", sizeof(t));
    e.cxTemp = texto::trocar(e.fundo, e.cxTemp, Fonte::R14, t, TEXTO_X, TEMP_Y, cor::BRANCO);
    if (l.valida) {
        e.iconeX = e.cxTemp.x + e.cxTemp.w + ICONE_ESPACO;
        icone_alfa::mascara(iconeClima(l), ICONE_TAM, ICONE_TAM, e.iconeX, ICONE_Y, cor::BRANCO, e.fundo);
    }
    e.tempValida = l.valida;
    e.versaoClima = l.versao;
}

// Redesenha só o que mudou (dirty rectangles): minutos todo minuto, a hora quando muda.
void atualizarRelogio(Estado& e, bool tudo) {
    int h, m;
    relogio::horaMinuto(h, m);
    if (!config::aparelho().formato24h) h = h % 12 == 0 ? 12 : h % 12;  // 9.5: de 1 a 12
    if (tudo || h != e.hora || m != e.minuto) {
        char t[8];
        snprintf(t, sizeof(t), "%02d:%02d", h, m);
        e.cxHora = texto::trocar(e.fundo, e.cxHora, Fonte::M34, t, TEXTO_X, HORA_Y, cor::BRANCO);
        e.hora = h;
        e.minuto = m;
    }
    // Data: só com a hora acertada.
    char d[40] = "";
    int sem, dia, mes, ano;
    if (relogio::data(sem, dia, mes, ano)) idioma::dataLonga(d, sizeof(d), sem, dia, mes, ano);
    if (tudo || strcmp(d, e.data) != 0) {
        if (*d) e.cxData = texto::trocar(e.fundo, e.cxData, Fonte::R14, d, TEXTO_X, DATA_Y, cor::BRANCO);
        else if (e.cxData.w) { fundo::restaurar(e.fundo, e.cxData.x, e.cxData.y, e.cxData.w, e.cxData.h); e.cxData = {}; }
        strlcpy(e.data, d, sizeof(e.data));
    }
}

void desenharTudo(Estado& e, int conta) {
    e = Estado();
    e.fundo = fundoDaConta(conta);
    fundo::desenhar(e.fundo);
    desenharClima(e, true);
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
        clima::verificar();
        if (!sistema::telaApagada()) {
            atualizarRelogio(e, false);
            desenharClima(e, false);
        }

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

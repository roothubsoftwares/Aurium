#include "tela_login.h"

#include <Arduino.h>
#include <memory>
#include <new>
#include <math.h>
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "avatar.h"
#include "cores.h"
#include "fundo.h"
#include "icone_alfa.h"
#include "popup.h"
#include "ponteiro.h"
#include "seletor.h"
#include "tela_energia.h"
#include "texto.h"

extern const uint8_t avatares[];  // ui/avatar.cpp (desenhos de 40x40)

namespace tela_login {

namespace {

using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

// Layout (protótipo de 2026-12-20). Escolha: foto em (120, 57), nome embaixo, setas só com
// outras contas. Senha: foto em (120, 41), nome, caixa com borda na cor de destaque, Ok,
// Sair embaixo à esquerda. As duas: o botão ⏻ embaixo à direita.
constexpr int FOTO_X = 120, FOTO_R = 20, FOTO_Y_ESCOLHA = 57, FOTO_Y_SENHA = 41;
constexpr int NOME_Y_ESCOLHA = 83, NOME_Y_SENHA = 68;
constexpr int CAMPO_X = 70, CAMPO_Y = 89, CAMPO_W = 100, CAMPO_H = 18;
constexpr int OK_X = 179, OK_Y = 91, SAIR_X = 7, SAIR_Y = 118;
constexpr int ENERGIA_X = 221, ENERGIA_Y = 118, ENERGIA_TAM = 12;
constexpr int SETA_Y = 67;
constexpr uint16_t COR_PONTOS = 0x2104;  // #222222
constexpr int SENHA_MAX = 32;
constexpr uint32_t PISCAR_MS = 500;

enum class Modo { Escolha, Senha };
enum class Foco { Conta, Campo, Ok, Sair, Energia };

struct Estado {
    Modo modo = Modo::Escolha;
    Foco foco = Foco::Conta;
    int conta = 0;
    Fundo fundo;
    bool escuro = false;
    char senha[SENHA_MAX + 1] = "";
    int tam = 0;
    bool cursorVisivel = true;
    uint32_t piscouEm = 0;
    // Senha padrão do sistema (2026-12-19): o último caractere aparece por 2 s.
    bool revelando = false;
    uint32_t revelouEm = 0;
    bool desbloqueio = false;  // tela de senha do desbloqueio (pós-login), não a do boot
};

// 9.3: cada conta tem o próprio wallpaper de bloqueio, lido antes do login. O tema dela
// também: os pop-ups e o painel de energia já saem no tema da conta mostrada.
Fundo fundoDaConta(Estado& e) {
    const config::Conta c = config::lerConta(contas::conta(e.conta).id);
    popup::temaEscuro(c.temaEscuro);
    e.escuro = c.temaEscuro;
    return fundo::daConta(c.fundoBloqueio, true, contas::conta(e.conta).id);
}

inline uint16_t troca(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }

uint16_t misturar(uint16_t a, uint16_t b, int k) {  // k/256 de b sobre a
    const int r = (a >> 11) + ((((b >> 11) - (a >> 11)) * k) >> 8);
    const int g = ((a >> 5) & 63) + (((((b >> 5) & 63) - ((a >> 5) & 63)) * k) >> 8);
    const int bl = (a & 31) + ((((b & 31) - (a & 31)) * k) >> 8);
    return (uint16_t)(r << 11 | g << 5 | bl);
}

// A foto é redonda (2026-12-20): os 38x38 do meio do desenho de 40x40, recortados num
// círculo de diâmetro 38 com a borda suavizada sobre o wallpaper. Linha a linha, sem
// buffer grande.
void desenharFoto(Estado& e, int cy) {
    constexpr int D = FOTO_R * 2 - 2;  // 38
    const int n = contas::conta(e.conta).avatar % avatar::QUANTIDADE;
    const uint8_t* img = avatares + (size_t)n * avatar::TAMANHO * avatar::TAMANHO * 2;
    const int off = (avatar::TAMANHO - D) / 2;
    const int x0 = FOTO_X - D / 2, y0 = cy - D / 2;
    const float raio = D / 2.0f, c = (D - 1) / 2.0f;
    auto& t = hal::tela();
    // O fundo atrás da foto numa leitura só do SD (38 x 38 x 2 = 2,9 KB), não uma por linha.
    std::unique_ptr<uint16_t[]> guarda(new (std::nothrow) uint16_t[D * D]);
    uint16_t* const bloco = guarda.get();
    if (!bloco) return;
    fundo::ler(e.fundo, x0, y0, D, D, bloco);  // big-endian
    for (int l = 0; l < D; l++) {
        uint16_t* linha = bloco + l * D;
        const uint8_t* p = img + ((size_t)(l + off) * avatar::TAMANHO + off) * 2;
        for (int k = 0; k < D; k++) {
            const float dx = k - c, dy = l - c;
            const float d = sqrtf(dx * dx + dy * dy);
            const float cob = raio + 0.5f - d;  // 1 dentro, 0 fora, suave na borda
            if (cob <= 0) continue;
            const uint16_t px = (uint16_t)(p[k * 2] << 8 | p[k * 2 + 1]);
            const int a = cob >= 1 ? 256 : (int)(cob * 256);
            linha[k] = troca(misturar(troca(linha[k]), px, a));
        }
        t.pushImage(x0, y0 + l, D, 1, (const lgfx::swap565_t*)linha);
    }
}

void desenharEnergia(const Estado& e) {
    icone_alfa::mascara(ic_energia, ENERGIA_TAM, ENERGIA_TAM, ENERGIA_X, ENERGIA_Y, cor::BRANCO, e.fundo);
    alvo::porTab(ENERGIA_X - 8, ENERGIA_Y - 8, 240 - ENERGIA_X + 8, 135 - ENERGIA_Y + 8);
}

// O seletor (▶) do item em foco, sobre o wallpaper (o campo não tem: tem o cursor).
void seletorFoco(Estado& e, bool ligado) {
    int x, cy;
    switch (e.foco) {
        case Foco::Ok: x = OK_X; cy = OK_Y + 7; break;
        case Foco::Sair: x = SAIR_X + 3; cy = SAIR_Y + 7; break;  // colado na borda: 1 px do texto
        case Foco::Energia: x = ENERGIA_X; cy = ENERGIA_Y + ENERGIA_TAM / 2; break;
        // Sem o seletor: a foto e o campo.
        case Foco::Conta: if (ligado) alvo::foco(FOTO_X, FOTO_Y_ESCOLHA); return;
        case Foco::Campo: if (ligado) alvo::foco(CAMPO_X + 2, CAMPO_Y + CAMPO_H / 2); return;
        default: return;
    }
    if (ligado) seletor::triangulo(x, cy);
    else fundo::restaurar(e.fundo, x - seletor::RECUO, cy - seletor::ALTURA / 2, seletor::LARGURA, seletor::ALTURA);
}

void mudarFoco(Estado& e, Foco f) {
    seletorFoco(e, false);
    e.foco = f;
    seletorFoco(e, true);
}

// --- Tela 1: escolher a conta -----------------------------------------------------------

void desenharEscolha(Estado& e) {
    e.fundo = fundoDaConta(e);
    fundo::desenhar(e.fundo);
    desenharFoto(e, FOTO_Y_ESCOLHA);
    if (contas::quantidade() > 1) {  // as setas só com outras contas
        auto& t = hal::tela();
        t.fillTriangle(11, SETA_Y, 14, SETA_Y - 3, 14, SETA_Y + 3, cor::BRANCO);
        t.fillTriangle(225, SETA_Y, 222, SETA_Y - 3, 222, SETA_Y + 3, cor::BRANCO);
        alvo::tecla(0, SETA_Y - 25, 40, 50, Tecla::Esquerda, 13, SETA_Y);
        alvo::tecla(200, SETA_Y - 25, 40, 50, Tecla::Direita, 223, SETA_Y);
        alvo::rodaDeLado(13, SETA_Y);
    }
    texto::desenhar(e.fundo, Fonte::M12, contas::conta(e.conta).nome, 120, NOME_Y_ESCOLHA, cor::BRANCO,
                    Alinha::Centro);
    desenharEnergia(e);
    alvo::item(FOTO_X - 40, FOTO_Y_ESCOLHA - 25, 80, 60, FOTO_X, FOTO_Y_ESCOLHA);
    e.modo = Modo::Escolha;
    if (e.foco != Foco::Energia) e.foco = Foco::Conta;
    seletorFoco(e, true);
}

// --- Tela 2: senha ------------------------------------------------------------------------

void desenharCampo(Estado& e) {
    auto& t = hal::tela();
    t.fillRect(CAMPO_X, CAMPO_Y, CAMPO_W, CAMPO_H, cor::BRANCO);
    t.drawRect(CAMPO_X, CAMPO_Y, CAMPO_W, CAMPO_H, seletor::cor());  // a cor de destaque da conta
    // Um "•" por caractere (o último aparece por 2 s); se não couber, mostra só os últimos.
    char pontos[SENHA_MAX * 3 + 2] = "";
    int n = e.tam;
    for (;;) {
        pontos[0] = 0;
        const bool rev = e.revelando && e.tam > 0;
        for (int i = 0; i < (rev ? n - 1 : n); i++) strcat(pontos, "•");
        if (rev && n > 0) {
            size_t k = strlen(pontos);
            pontos[k] = e.senha[e.tam - 1];
            pontos[k + 1] = 0;
        }
        if (n == 0 || texto::largura(Fonte::R12, pontos) <= CAMPO_W - 10) break;
        n--;
    }
    const Fundo branco = Fundo::cor(cor::BRANCO);
    int h = texto::altura(Fonte::R12);
    int y = CAMPO_Y + (CAMPO_H - h) / 2;
    texto::Caixa c;
    c.x = CAMPO_X + 4;
    if (n > 0) c = texto::desenhar(branco, Fonte::R12, pontos, CAMPO_X + 4, y, COR_PONTOS);
    int xc = n > 0 ? c.x + c.w + 1 : CAMPO_X + 4;
    alvo::caixa(CAMPO_X, CAMPO_Y, CAMPO_W, CAMPO_H, e.foco == Foco::Campo);
    if (e.cursorVisivel && e.foco == Foco::Campo) t.drawFastVLine(xc, CAMPO_Y + 4, CAMPO_H - 8, COR_PONTOS);
}

void desenharSenha(Estado& e) {
    e.fundo = fundoDaConta(e);
    fundo::desenhar(e.fundo);
    desenharFoto(e, FOTO_Y_SENHA);
    texto::desenhar(e.fundo, Fonte::M12, contas::conta(e.conta).nome, 120, NOME_Y_SENHA, cor::BRANCO,
                    Alinha::Centro);
    e.tam = 0;
    e.senha[0] = 0;
    e.cursorVisivel = true;
    e.piscouEm = millis();
    e.foco = Foco::Campo;
    desenharCampo(e);
    texto::desenhar(e.fundo, Fonte::M12, idioma::tr(idioma::T::Ok), OK_X, OK_Y, cor::BRANCO);
    const texto::Caixa sair = texto::desenhar(e.fundo, Fonte::M12, idioma::tr(idioma::T::Sair), SAIR_X, SAIR_Y, cor::BRANCO);
    alvo::porTab(OK_X - 6, OK_Y - 6, 30, 26);
    alvo::porTab(0, SAIR_Y - 6, sair.x + sair.w + 10, 135 - SAIR_Y + 6);
    desenharEnergia(e);
    e.modo = Modo::Senha;
}

void limparSenha(Estado& e) {
    memset(e.senha, 0, sizeof(e.senha));
    e.tam = 0;
    e.revelando = false;
}

// Confere a senha. Errada: pop-up de erro, limpa o campo e redesenha a tela.
bool tentarEntrar(Estado& e) {
    if (e.tam == 0) return false;
    uint32_t espera = contas::esperaRestanteMs(e.conta);
    bool ok = espera == 0 && contas::conferirSenha(e.conta, e.senha);
    limparSenha(e);
    if (ok) return true;
    espera = contas::esperaRestanteMs(e.conta);
    // A mensagem nunca vai vazia (no tema escuro parecia que o texto sumia).
    char msg[128], m2[64] = "";
    if (espera > 0) snprintf(m2, sizeof(m2), idioma::tr(idioma::T::TenteDeNovoEm), (int)((espera + 999) / 1000));
    snprintf(msg, sizeof(msg), "%s%s%s", idioma::tr(idioma::T::SenhaNaoConfere), m2[0] ? " " : "", m2);
    popup::mostrar(popup::Categoria::Erro, idioma::tr(idioma::T::SenhaIncorreta), msg);
    desenharSenha(e);
    return false;
}

// O botão ⏻: o painel de energia. Só volta se a pessoa desistiu (aí redesenha a tela).
// Verdadeiro: escolheu Trocar de conta (a tela de escolha não mostra esse item).
bool abrirEnergia(Estado& e) {
    const tela_energia::Escolha esc = tela_energia::menu(e.escuro, false, e.modo == Modo::Senha);
    if (esc == tela_energia::Escolha::TrocarConta) { limparSenha(e); return true; }
    tela_energia::executar(esc, e.desbloqueio ? contas::conta(e.conta).id : nullptr);
    if (e.modo == Modo::Escolha) {
        desenharEscolha(e);
    } else {
        desenharSenha(e);
        mudarFoco(e, Foco::Energia);
        desenharCampo(e);
    }
    return false;
}

// O que a tela de senha faz com uma tecla.
enum class Acao { Nada, Entrou, Voltar, Sair, TrocarConta };

Acao tratarSenha(Estado& e, const teclado::Evento& ev) {
    if (ev.ehEsc()) {
        limparSenha(e);
        return Acao::Voltar;
    }
    if (ev.tecla == Tecla::Tab) {
        const Foco prox = e.foco == Foco::Campo ? Foco::Ok : e.foco == Foco::Ok ? Foco::Sair
                        : e.foco == Foco::Sair ? Foco::Energia : Foco::Campo;
        mudarFoco(e, prox);
        desenharCampo(e);
        return Acao::Nada;
    }
    // Setas (com o Fn, porque a caixa de texto digita ; . , /).
    if (ev.tecla == Tecla::Cima || ev.tecla == Tecla::Baixo || ev.tecla == Tecla::Esquerda ||
        ev.tecla == Tecla::Direita) {
        Foco f = e.foco;
        const Tecla t = ev.tecla;
        switch (e.foco) {
            case Foco::Campo: f = t == Tecla::Direita ? Foco::Ok : t == Tecla::Baixo ? Foco::Sair : f; break;
            case Foco::Ok:
                f = (t == Tecla::Esquerda || t == Tecla::Cima) ? Foco::Campo : t == Tecla::Baixo ? Foco::Energia : f;
                break;
            case Foco::Sair: f = t == Tecla::Cima ? Foco::Campo : t == Tecla::Direita ? Foco::Energia : f; break;
            case Foco::Energia: f = t == Tecla::Cima ? Foco::Ok : t == Tecla::Esquerda ? Foco::Sair : f; break;
            default: break;
        }
        if (f != e.foco) {
            mudarFoco(e, f);
            desenharCampo(e);
        }
        return Acao::Nada;
    }
    if (ev.tecla == Tecla::Enter) {
        switch (e.foco) {
            case Foco::Sair: limparSenha(e); return Acao::Sair;
            case Foco::Energia: return abrirEnergia(e) ? Acao::TrocarConta : Acao::Nada;
            default: return tentarEntrar(e) ? Acao::Entrou : Acao::Nada;
        }
    }
    const bool digita = (ev.tecla == Tecla::Caractere && !ev.ctrl && !ev.c2) || ev.tecla == Tecla::Espaco;
    if (e.foco != Foco::Campo && (digita || ev.tecla == Tecla::Del)) mudarFoco(e, Foco::Campo);
    if (ev.tecla == Tecla::Del) {
        if (e.tam > 0) e.senha[--e.tam] = 0;
        e.revelando = false;
    } else if (digita && e.tam < SENHA_MAX) {
        e.senha[e.tam++] = ev.c;
        e.senha[e.tam] = 0;
        e.revelando = true;
        e.revelouEm = millis();
    } else {
        return Acao::Nada;
    }
    e.cursorVisivel = true;
    desenharCampo(e);
    return Acao::Nada;
}

void piscarCursor(Estado& e) {
    teclado::marcarDigitacao();
    if (e.revelando && millis() - e.revelouEm >= 2000) {
        e.revelando = false;
        desenharCampo(e);
    }
    if (millis() - e.piscouEm < PISCAR_MS) return;
    e.piscouEm = millis();
    e.cursorVisivel = !e.cursorVisivel;
    desenharCampo(e);
}

// Na escolha não há caixa de texto: as setas valem com ou sem o Fn.
Tecla setaEscolha(const teclado::Evento& ev) {
    if (ev.tecla != Tecla::Caractere) return ev.tecla;
    switch (ev.c) {
        case ';': case ':': return Tecla::Cima;
        case '.': case '>': return Tecla::Baixo;
        case ',': case '<': return Tecla::Esquerda;
        case '/': case '?': return Tecla::Direita;
        default: return Tecla::Nenhuma;
    }
}

// "Sair" com a conta aberta: avisa que os programas serão fechados. true se aceitou.
bool confirmarSair(Estado& e) {
    if (popup::mostrar(popup::Categoria::Alerta, idioma::tr(idioma::T::Sair),
                       idioma::tr(idioma::T::ProgramasFechados)) != popup::Escolha::Sim) {
        desenharSenha(e);
        return false;
    }
    tela_energia::fecharProgramas(contas::conta(e.conta).id);
    return true;
}

}  // namespace

int executar() {
    const int n = contas::quantidade();
    Estado e;
    e.conta = 0;
    // Ao ligar e ao sair de uma conta: sempre a escolha de conta (2026-12-20).
    desenharEscolha(e);

    for (;;) {
        sistema::tick();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != teclado::Tipo::Tecla) continue;  // atalhos com Opt: depois
            if (e.modo == Modo::Escolha) {
                const Tecla t = setaEscolha(ev);
                if ((t == Tecla::Esquerda || t == Tecla::Direita) && e.foco == Foco::Conta && n > 1) {
                    e.conta = (e.conta + (t == Tecla::Direita ? 1 : n - 1)) % n;
                    desenharEscolha(e);  // muda o wallpaper: a tela inteira
                } else if (t == Tecla::Tab) {
                    mudarFoco(e, e.foco == Foco::Energia ? Foco::Conta : Foco::Energia);
                } else if ((t == Tecla::Baixo || t == Tecla::Direita) && e.foco == Foco::Conta) {
                    mudarFoco(e, Foco::Energia);
                } else if ((t == Tecla::Cima || t == Tecla::Esquerda || ev.ehEsc()) && e.foco == Foco::Energia) {
                    mudarFoco(e, Foco::Conta);
                } else if (t == Tecla::Enter) {
                    if (e.foco == Foco::Energia) abrirEnergia(e);
                    else if (!contas::conta(e.conta).temSenha) return e.conta;
                    else { desenharSenha(e); teclado::marcarDigitacao(); }
                }
            } else {
                Acao a = tratarSenha(e, ev);
                if (a == Acao::Entrou) return e.conta;
                if (a == Acao::Voltar || a == Acao::Sair || a == Acao::TrocarConta) {
                    e.foco = Foco::Conta;
                    desenharEscolha(e);
                }
            }
        }
        if (e.modo == Modo::Senha) piscarCursor(e);
    }
}

Desbloqueio senhaDesbloqueio(int conta, bool comFade) {
    Estado e;
    e.conta = conta;
    e.desbloqueio = true;
    desenharSenha(e);
    teclado::marcarDigitacao();
    if (comFade) sistema::esmaecer(true);
    sistema::limparBloqueio();
    for (;;) {
        sistema::tick();
        // Nada digitado até a tela apagar: volta para a tela de bloqueio.
        if (sistema::bloqueioPendente()) {
            limparSenha(e);
            return Desbloqueio::Voltou;
        }
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            Acao a = tratarSenha(e, ev);
            if (a == Acao::Entrou) return Desbloqueio::Entrou;
            if (a == Acao::Voltar) return Desbloqueio::Voltou;
            if (a == Acao::TrocarConta) return Desbloqueio::TrocarConta;
            if (a == Acao::Sair && confirmarSair(e)) return Desbloqueio::TrocarPerfil;
        }
        piscarCursor(e);
    }
}

}  // namespace tela_login

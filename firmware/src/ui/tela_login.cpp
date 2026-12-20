#include "tela_login.h"

#include <Arduino.h>
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "cores.h"
#include "fundo.h"
#include "popup.h"
#include "texto.h"

namespace tela_login {

namespace {

using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

constexpr int FOTO_X = 120, FOTO_Y = 44, FOTO_R = 33;
constexpr int CAMPO_X = 38, CAMPO_Y = 85, CAMPO_W = 164, CAMPO_H = 20;
constexpr uint16_t COR_PONTOS = 0x2104;  // #222222
constexpr int SENHA_MAX = 32;
constexpr uint32_t PISCAR_MS = 500;

// PROVISÓRIO: os 9 desenhos de img/perfil.png ainda não podem entrar no firmware (licença
// do banco de imagens, seção 14). Até lá, cada desenho é um círculo de uma cor com a
// inicial do nome.
constexpr uint16_t COR_AVATAR[9] = {0x8410, 0xFB20, 0x6B4D, 0xFB56, 0xC618,
                                    0xA285, 0x2104, 0xFD20, 0x7BEF};

enum class Modo { Escolha, Senha };

struct Estado {
    Modo modo = Modo::Escolha;
    int conta = 0;
    Fundo fundo;
    texto::Caixa nome, botao;
    char senha[SENHA_MAX + 1] = "";
    int tam = 0;
    bool cursorVisivel = true;
    uint32_t piscouEm = 0;
    // Senha padrão do sistema (2026-12-19): o último caractere aparece por 2 s.
    bool revelando = false;
    uint32_t revelouEm = 0;
    bool desbloqueio = false;  // tela de senha do desbloqueio (pós-login), não a do boot
    texto::Caixa trocarPerfil;
};

// 9.3: cada conta tem o próprio wallpaper de bloqueio, lido antes do login. O tema dela
// também: os pop-ups da tela de senha (senha errada, trocar de perfil) já saem no tema da
// conta mostrada, e não no claro de antes do login.
Fundo fundoDaConta(int i) {
    const config::Conta c = config::lerConta(contas::conta(i).id);
    popup::temaEscuro(c.temaEscuro);
    return fundo::dePreferencia(c.fundoBloqueio, fundo::bloqueioPadrao());
}

// Primeira letra do nome em maiúscula (ASCII e Latin-1).
void inicial(const char* nome, char* out) {
    const uint8_t* p = (const uint8_t*)nome;
    if (*p >= 0xC3 && *p < 0xE0 && (p[1] & 0xC0) == 0x80) {  // 2 bytes (á, é, ç...)
        uint32_t cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
        if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) cp -= 0x20;
        out[0] = 0xC0 | (cp >> 6);
        out[1] = 0x80 | (cp & 0x3F);
        out[2] = 0;
        return;
    }
    char c = *p ? (char)*p : '?';
    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
    out[0] = c;
    out[1] = 0;
}

void desenharFoto(int i) {
    const auto& c = contas::conta(i);
    uint16_t corFoto = COR_AVATAR[c.avatar % 9];
    hal::tela().fillCircle(FOTO_X, FOTO_Y, FOTO_R, corFoto);
    char ini[4];
    inicial(c.nome, ini);
    int h = texto::altura(Fonte::R18);
    texto::desenhar(Fundo::cor(corFoto), Fonte::R18, ini, FOTO_X, FOTO_Y - h / 2, cor::BRANCO,
                    Alinha::Centro);
}

void desenharSetas() {
    auto& t = hal::tela();
    t.fillTriangle(5, 44, 19, 31, 19, 57, cor::BRANCO);
    t.fillTriangle(235, 44, 221, 31, 221, 57, cor::BRANCO);
}

texto::Caixa desenharBotao(const Fundo& f, idioma::T rotulo) {
    // Canto inferior direito a 5 px das bordas (termina em 235, 130).
    int y = 130 - texto::altura(Fonte::R14);
    return texto::desenhar(f, Fonte::R14, idioma::tr(rotulo), 235, y, cor::BRANCO, Alinha::Direita);
}

void apagar(const Fundo& f, const texto::Caixa& c) { fundo::restaurar(f, c.x, c.y, c.w, c.h); }

// --- Tela 1: escolher a conta -----------------------------------------------------------

void desenharEscolha(Estado& e, bool fundoInteiro) {
    e.fundo = fundoDaConta(e.conta);
    if (fundoInteiro) {
        fundo::desenhar(e.fundo);
    } else {
        // Saindo da senha: só o que muda (dirty rectangles).
        fundo::restaurar(e.fundo, 5, 5, 9, 17);                          // seta de voltar
        fundo::restaurar(e.fundo, CAMPO_X, CAMPO_Y, CAMPO_W, CAMPO_H);  // campo
        apagar(e.fundo, e.botao);
    }
    desenharFoto(e.conta);
    if (contas::quantidade() > 1) desenharSetas();
    e.nome = texto::desenhar(e.fundo, Fonte::R18, contas::conta(e.conta).nome, 120, 86, cor::BRANCO,
                             Alinha::Centro);
    e.botao = desenharBotao(e.fundo, idioma::T::Selecionar);
    e.modo = Modo::Escolha;
}

// --- Tela 2: senha ------------------------------------------------------------------------

void desenharCampo(Estado& e) {
    auto& t = hal::tela();
    t.fillRect(CAMPO_X, CAMPO_Y, CAMPO_W, CAMPO_H, cor::BRANCO);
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
        if (n == 0 || texto::largura(Fonte::R14, pontos) <= CAMPO_W - 10) break;
        n--;
    }
    const Fundo branco = Fundo::cor(cor::BRANCO);
    int h = texto::altura(Fonte::R14);
    int y = CAMPO_Y + (CAMPO_H - h) / 2;
    texto::Caixa c;
    c.x = CAMPO_X + 4;
    if (n > 0) c = texto::desenhar(branco, Fonte::R14, pontos, CAMPO_X + 4, y, COR_PONTOS);
    int xc = n > 0 ? c.x + c.w + 1 : CAMPO_X + 4;
    if (e.cursorVisivel) t.drawFastVLine(xc, CAMPO_Y + 4, CAMPO_H - 8, COR_PONTOS);
}

void desenharSenha(Estado& e, bool fundoInteiro) {
    e.fundo = fundoDaConta(e.conta);
    if (fundoInteiro) {
        fundo::desenhar(e.fundo);
        desenharFoto(e.conta);
    } else {
        // Vindo da escolha: a foto fica; troca nome, setas e "Selecionar".
        apagar(e.fundo, e.nome);
        fundo::restaurar(e.fundo, 5, 31, 15, 27);
        fundo::restaurar(e.fundo, 221, 31, 15, 27);
        apagar(e.fundo, e.botao);
    }
    // Seta de voltar: no boot, só com mais de uma conta; no desbloqueio, volta ao bloqueio.
    if (contas::quantidade() > 1 || e.desbloqueio) hal::tela().fillTriangle(5, 13, 13, 5, 13, 21, cor::BRANCO);
    if (e.desbloqueio && contas::quantidade() > 1)
        e.trocarPerfil = texto::desenhar(e.fundo, Fonte::R12, idioma::tr(idioma::T::TrocarPerfil), CAMPO_X, 110,
                                         cor::BRANCO);
    e.tam = 0;
    e.senha[0] = 0;
    e.cursorVisivel = true;
    e.piscouEm = millis();
    desenharCampo(e);
    e.botao = desenharBotao(e.fundo, idioma::T::Entrar);
    e.modo = Modo::Senha;
}

void limparSenha(Estado& e) {
    memset(e.senha, 0, sizeof(e.senha));
    e.tam = 0;
    e.revelando = false;
}

// Confere a senha. Errada: pop-up de erro, limpa o campo e redesenha a tela.
bool tentarEntrar(Estado& e) {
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
    desenharSenha(e, true);
    return false;
}

// O que a tela de senha faz com uma tecla.
enum class Acao { Nada, Entrou, Voltar };

Acao tratarSenha(Estado& e, const teclado::Evento& ev) {
    const bool podeVoltar = e.desbloqueio || contas::quantidade() > 1;
    if ((ev.ehEsc() || ev.tecla == Tecla::Esquerda) && podeVoltar) {
        limparSenha(e);
        return Acao::Voltar;
    }
    if (ev.tecla == Tecla::Enter) return tentarEntrar(e) ? Acao::Entrou : Acao::Nada;
    if (ev.tecla == Tecla::Del) {
        if (e.tam > 0) e.senha[--e.tam] = 0;
        e.revelando = false;
    } else if ((ev.tecla == Tecla::Caractere || ev.tecla == Tecla::Espaco) && e.tam < SENHA_MAX) {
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
    if (e.revelando && millis() - e.revelouEm >= 2000) {
        e.revelando = false;
        desenharCampo(e);
    }
    if (millis() - e.piscouEm < PISCAR_MS) return;
    e.piscouEm = millis();
    e.cursorVisivel = !e.cursorVisivel;
    desenharCampo(e);
}

}  // namespace

int executar() {
    const int n = contas::quantidade();
    Estado e;
    e.conta = 0;
    if (n == 1) {
        if (!contas::conta(0).temSenha) return 0;  // uma conta sem senha: direto
        desenharSenha(e, true);
    } else {
        desenharEscolha(e, true);
    }

    for (;;) {
        sistema::tick();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo != teclado::Tipo::Tecla) continue;  // atalhos com Opt: depois
            if (e.modo == Modo::Escolha) {
                if (ev.tecla == Tecla::Esquerda || ev.tecla == Tecla::Direita) {
                    e.conta = (e.conta + (ev.tecla == Tecla::Direita ? 1 : n - 1)) % n;
                    desenharEscolha(e, true);  // muda o wallpaper: a tela inteira
                } else if (ev.tecla == Tecla::Enter) {
                    if (!contas::conta(e.conta).temSenha) return e.conta;
                    desenharSenha(e, false);
                }
            } else {
                Acao a = tratarSenha(e, ev);
                if (a == Acao::Entrou) return e.conta;
                if (a == Acao::Voltar) desenharEscolha(e, false);
            }
        }
        if (e.modo == Modo::Senha) piscarCursor(e);
    }
}

Desbloqueio senhaDesbloqueio(int conta) {
    Estado e;
    e.conta = conta;
    e.desbloqueio = true;
    desenharSenha(e, true);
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
            if (ev.tipo == teclado::Tipo::Atalho && ev.tecla == Tecla::Esc) {
                if (contas::quantidade() > 1) {
                    limparSenha(e);
                    return Desbloqueio::TrocarPerfil;
                }
                continue;
            }
            if (ev.tipo != teclado::Tipo::Tecla) continue;
            Acao a = tratarSenha(e, ev);
            if (a == Acao::Entrou) return Desbloqueio::Entrou;
            if (a == Acao::Voltar) return Desbloqueio::Voltou;
        }
        piscarCursor(e);
    }
}

}  // namespace tela_login

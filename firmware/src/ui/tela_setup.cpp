#include "tela_setup.h"

#include <Arduino.h>
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/fusos.h"
#include "../core/idioma.h"
#include "../core/relogio.h"
#include "../core/sistema.h"
#include "../core/wifi.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../recursos/gerado/recursos.h"
#include "cores.h"
#include "campo.h"
#include "fundo.h"
#include "popup.h"
#include "texto.h"

namespace tela_setup {

namespace {

using idioma::T;
using idioma::tr;
using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

// --- Cores e medidas (seção 10, "Layout das telas do setup") ------------------------------
constexpr uint16_t BRANCO = 0xFFFF;
constexpr uint16_t TEXTO = 0x2104;     // #222222
constexpr uint16_t MARCADOR = 0xE71C;  // #E2E2E2
constexpr uint16_t BORDA = 0x83EF;     // #827E7E
constexpr uint16_t APAGADO = 0x83EF;   // texto de status ("Buscando redes…")
const Fundo FUNDO = Fundo::cor(BRANCO);

constexpr int LISTA_Y[3] = {59, 82, 105};

enum Resultado { VOLTAR = -1, FICAR = 0, AVANCAR = 1 };

// --- Dados reunidos pelo setup ------------------------------------------------------------
struct Dados {
    idioma::Lingua lingua = idioma::Lingua::En;
    bool wifiOk = false;
    char nome[24] = "";
    char senha[33] = "";
    int fuso = -1;
    char aparelho[24] = "";
};
Dados g;

// ==========================================================================================
// Componentes
// ==========================================================================================

void telaComIcone(const uint8_t* icone, int w, int h) {
    auto& t = hal::tela();
    t.fillScreen(BRANCO);
    // Ícone no espaço de 30x30 em (105, 17); o do aparelho (30x19) fica centrado nele.
    t.pushImage(105, 17 + (30 - h) / 2, w, h, (const lgfx::swap565_t*)icone);
}

bool ehCima(const teclado::Evento& ev) {
    return ev.tecla == Tecla::Cima || (ev.tecla == Tecla::Caractere && ev.c == ';');
}
bool ehBaixo(const teclado::Evento& ev) {
    return ev.tecla == Tecla::Baixo || (ev.tecla == Tecla::Caractere && ev.c == '.');
}
bool ehVoltar(const teclado::Evento& ev) { return ev.ehEsc() || ev.tecla == Tecla::Esquerda; }

// Espera a próxima tecla normal, dando tick (e chamando 'enquanto' a cada volta).
template <typename F>
teclado::Evento esperarTecla(F enquanto) {
    for (;;) {
        sistema::tick();
        enquanto();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo == teclado::Tipo::Tecla) return ev;
        }
    }
}

// --- Lista com o triângulo marcador -------------------------------------------------------
constexpr int MAX_ITENS = 40;
struct Lista {
    char itens[MAX_ITENS][44];
    int n = 0;
    int foco = 0;
    int topo = 0;
    int selecionaveis = -1;  // -1 = todos; senão, só os primeiros N (o resto é status)

    void limpar() { n = 0; foco = topo = 0; selecionaveis = -1; }
    void add(const char* s) {
        if (n < MAX_ITENS) strlcpy(itens[n++], s, sizeof(itens[0]));
    }
    int ultimoSelecionavel() const { return (selecionaveis < 0 ? n : selecionaveis) - 1; }
};
Lista g_lista;

void desenharLista(Lista& l) {
    hal::tela().fillRect(0, 50, 240, 85, BRANCO);
    // O bloco (triângulo + textos) é centralizado pela largura do maior texto da lista.
    int maior = 0;
    for (int i = 0; i < l.n; i++) {
        int w = texto::largura(Fonte::R18, l.itens[i]);
        if (w > maior) maior = w;
    }
    const int bx = 120 - (24 + maior) / 2;
    for (int v = 0; v < 3; v++) {
        int i = l.topo + v;
        if (i >= l.n) break;
        int y = LISTA_Y[v];
        bool status = l.selecionaveis >= 0 && i >= l.selecionaveis;
        texto::desenhar(FUNDO, status ? Fonte::R14 : Fonte::R18, l.itens[i], bx + 24, y + (status ? 3 : 0),
                        status ? APAGADO : TEXTO);
        if (i == l.foco) hal::tela().fillTriangle(bx, y - 5, bx, y + 25, bx + 15, y + 10, MARCADOR);
    }
}

void focar(Lista& l, int novo) {
    if (novo < 0) novo = 0;
    if (novo > l.ultimoSelecionavel()) novo = l.ultimoSelecionavel();
    l.foco = novo;
    if (l.foco < l.topo) l.topo = l.foco;
    if (l.foco >= l.topo + 3) l.topo = l.foco - 2;
    desenharLista(l);
}

// --- Campo de texto com rótulo: ui/campo.h --------------------------------------------
using campo::Campo;
using campo::desenharCampo;
using campo::desenharConteudo;
using campo::editar;
using campo::piscar;

// Texto pequeno centralizado, quebrando em até 2 linhas se não couber.
void desenharDica(const char* txt, int y) {
    hal::tela().fillRect(0, y, 240, 28, BRANCO);
    if (texto::largura(Fonte::R10, txt) <= 230) {
        texto::desenhar(FUNDO, Fonte::R10, txt, 120, y, TEXTO, Alinha::Centro);
        return;
    }
    // Quebra no espaço mais perto do meio.
    char a[96];
    strlcpy(a, txt, sizeof(a));
    int meio = strlen(a) / 2, corte = -1;
    for (int d = 0; d <= meio && corte < 0; d++) {
        if (a[meio + d] == ' ') corte = meio + d;
        else if (meio - d >= 0 && a[meio - d] == ' ') corte = meio - d;
    }
    if (corte < 0) { texto::desenhar(FUNDO, Fonte::R10, a, 120, y, TEXTO, Alinha::Centro); return; }
    a[corte] = 0;
    texto::desenhar(FUNDO, Fonte::R10, a, 120, y, TEXTO, Alinha::Centro);
    texto::desenhar(FUNDO, Fonte::R10, a + corte + 1, 120, y + 13, TEXTO, Alinha::Centro);
}

void status(const char* txt, int y) {
    hal::tela().fillRect(0, y, 240, 14, BRANCO);
    if (txt) texto::desenhar(FUNDO, Fonte::R10, txt, 120, y, APAGADO, Alinha::Centro);
}

// Conecta mostrando "Conectando…" e espera o resultado.
bool conectarComStatus(const char* ssid, const char* senha, int yStatus) {
    status(tr(T::Conectando), yStatus);
    wifi::conectar(ssid, senha);
    while (wifi::estado() == wifi::Estado::Conectando) {
        sistema::tick();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {}
    }
    status(nullptr, yStatus);
    return wifi::estado() == wifi::Estado::Conectado;
}

// ==========================================================================================
// Passos
// ==========================================================================================

// --- 1. Idioma ----------------------------------------------------------------------------
Resultado passoIdioma() {
    telaComIcone(icone_idioma, 30, 30);
    Lista& l = g_lista;
    l.limpar();
    l.add("English");
    l.add("Português");
    l.add("Español");
    // Mesma ordem do enum Lingua seria Pt, En, Es; a lista mostra English primeiro.
    const idioma::Lingua ordem[3] = {idioma::Lingua::En, idioma::Lingua::Pt, idioma::Lingua::Es};
    for (int i = 0; i < 3; i++) if (ordem[i] == g.lingua) l.foco = i;
    desenharLista(l);
    for (;;) {
        teclado::Evento ev = esperarTecla([] {});
        if (ehCima(ev)) focar(l, l.foco - 1);
        else if (ehBaixo(ev)) focar(l, l.foco + 1);
        else if (ev.tecla == Tecla::Enter) {
            g.lingua = ordem[l.foco];
            idioma::definir(g.lingua);
            return AVANCAR;
        }
    }
}

// --- 3. Wi-Fi: senha ----------------------------------------------------------------------
Resultado passoSenhaWifi(const char* ssid) {
    telaComIcone(icone_wifi, 30, 30);
    Campo c;
    c.rotulo = tr(T::Senha);
    c.mascara = true;
    c.revelar = true;  // pedido do usuário (2026-12-18): a senha do Wi-Fi é longa e difícil
    c.max = 63;
    desenharCampo(c);
    for (;;) {
        teclado::Evento ev = esperarTecla([&] { piscar(c); });
        if (ehVoltar(ev)) { c.limpar(); return VOLTAR; }
        if (ev.tecla == Tecla::Enter && c.tam > 0) {
            c.ativo = false;
            c.revelando = false;
            desenharConteudo(c);
            bool ok = conectarComStatus(ssid, c.buf, 110);
            if (ok) {
                wifi::salvarRede(ssid, c.buf);
                c.limpar();
                g.wifiOk = true;
                return AVANCAR;
            }
            c.limpar();
            popup::mostrar(popup::Categoria::Erro, tr(T::NaoConectou), tr(T::ConfiraSenhaWifi));
            telaComIcone(icone_wifi, 30, 30);
            c.ativo = true;
            desenharCampo(c);
            continue;
        }
        editar(c, ev);
    }
}

// --- 2. Wi-Fi: escolher a rede ------------------------------------------------------------
void montarListaWifi(bool buscando) {
    Lista& l = g_lista;
    l.limpar();
    for (int i = 0; i < wifi::quantidadeRedes(); i++) l.add(wifi::rede(i).ssid);
    l.add(tr(T::Pular));  // sempre o último, e já aparece durante a busca
    if (buscando) {
        l.selecionaveis = l.n;
        l.add(tr(T::BuscandoRedes));
    }
}

Resultado passoWifi() {
    telaComIcone(icone_wifi, 30, 30);
    if (wifi::quantidadeRedes() == 0) wifi::iniciarBusca();
    bool buscando = wifi::buscando();
    montarListaWifi(buscando);
    desenharLista(g_lista);
    for (;;) {
        teclado::Evento ev = esperarTecla([&] {
            if (buscando && !wifi::buscando()) {  // a busca terminou: mostra as redes
                buscando = false;
                montarListaWifi(false);
                desenharLista(g_lista);
            }
        });
        Lista& l = g_lista;
        if (ehVoltar(ev)) return VOLTAR;
        if (ehCima(ev)) focar(l, l.foco - 1);
        else if (ehBaixo(ev)) focar(l, l.foco + 1);
        else if (ev.tecla == Tecla::Enter) {
            const int pular = buscando ? l.selecionaveis - 1 : l.n - 1;
            if (l.foco == pular) {
                g.wifiOk = false;
                wifi::desligar();
                return AVANCAR;
            }
            const wifi::Rede r = wifi::rede(l.foco);
            if (r.aberta) {
                hal::tela().fillRect(0, 50, 240, 85, BRANCO);
                if (conectarComStatus(r.ssid, nullptr, 82)) {
                    wifi::salvarRede(r.ssid, "");
                    g.wifiOk = true;
                    return AVANCAR;
                }
                popup::mostrar(popup::Categoria::Erro, tr(T::NaoConectou), r.ssid);
            } else if (passoSenhaWifi(r.ssid) == AVANCAR) {
                return AVANCAR;
            }
            telaComIcone(icone_wifi, 30, 30);
            buscando = wifi::buscando();
            montarListaWifi(buscando);
            desenharLista(g_lista);
        }
    }
}

// --- Telas de digitação de um campo (nome do usuário, nome do equipamento) ----------------
Resultado passoTexto(const uint8_t* icone, int iw, int ih, char* destino, int max) {
    telaComIcone(icone, iw, ih);
    Campo c;
    c.rotulo = tr(T::Nome);
    c.max = max;
    strlcpy(c.buf, destino, sizeof(c.buf));
    c.tam = strlen(c.buf);
    desenharCampo(c);
    for (;;) {
        teclado::Evento ev = esperarTecla([&] { piscar(c); });
        if (ev.ehEsc()) {
            strlcpy(destino, c.buf, max + 1);
            return VOLTAR;
        }
        if (ev.tecla == Tecla::Enter) {
            if (c.tam == 0) continue;  // vazio: o Enter não faz nada
            strlcpy(destino, c.buf, max + 1);
            return AVANCAR;
        }
        editar(c, ev);
    }
}

// --- 4. Criar a senha ---------------------------------------------------------------------
Resultado passoSenha() {
    auto desenhar = [](Campo& c) {
        telaComIcone(icone_chave, 30, 30);
        desenharCampo(c);
        desenharDica(tr(T::SenhaRecomendada), 104);
    };
    Campo c;
    c.mascara = true;
    c.max = 32;
    c.rotulo = tr(T::Senha);
    char primeira[33] = "";
    bool repetindo = false;
    desenhar(c);
    for (;;) {
        teclado::Evento ev = esperarTecla([&] { piscar(c); });
        if (ev.ehEsc()) {
            if (!repetindo) { c.limpar(); return VOLTAR; }
            // Esc na segunda vez volta para a primeira, com o campo vazio.
            repetindo = false;
            c.limpar();
            c.rotulo = tr(T::Senha);
            desenhar(c);
            continue;
        }
        if (ev.tecla == Tecla::Enter) {
            if (!repetindo && c.tam == 0) {
                popup::Escolha e = popup::mostrar(popup::Categoria::Decisao, tr(T::ContinuarSemSenha),
                                                  tr(T::QualquerPessoa));
                if (e == popup::Escolha::Sim) {
                    g.senha[0] = 0;
                    return AVANCAR;
                }
                desenhar(c);
                continue;
            }
            if (!repetindo) {
                strlcpy(primeira, c.buf, sizeof(primeira));
                c.limpar();
                repetindo = true;
                c.rotulo = tr(T::Repetir);  // o conjunto é centralizado de novo
                desenhar(c);
                continue;
            }
            bool iguais = strcmp(primeira, c.buf) == 0;
            if (iguais) strlcpy(g.senha, primeira, sizeof(g.senha));
            memset(primeira, 0, sizeof(primeira));
            c.limpar();
            if (iguais) return AVANCAR;
            popup::mostrar(popup::Categoria::Erro, tr(T::SenhasNaoConferem), "");
            repetindo = false;
            c.rotulo = tr(T::Senha);
            desenhar(c);
            continue;
        }
        editar(c, ev);
    }
}

// --- 5. Fuso horário ----------------------------------------------------------------------
char dobrar(const char*& p) {  // próxima letra minúscula e sem acento
    unsigned c = (uint8_t)*p;
    if (!c) return 0;
    p++;
    if (c >= 0xC0 && ((uint8_t)*p & 0xC0) == 0x80) {
        c = ((c & 0x1F) << 6) | ((uint8_t)*p++ & 0x3F);
        static const char* const MAPA = "aaaaaaaceeeeiiiidnooooo_ouuuuyts"
                                        "aaaaaaaceeeeiiiidnooooo_ouuuuyty";
        return (c >= 0xC0 && c <= 0xFF) ? MAPA[c - 0xC0] : '?';
    }
    return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c;
}

Resultado passoFuso() {
    telaComIcone(icone_planeta, 30, 30);
    Lista& l = g_lista;
    l.limpar();
    char rot[44];
    for (int i = 0; i < fusos::quantidade(); i++) {
        fusos::rotulo(i, rot, sizeof(rot));
        l.add(rot);
    }
    // Sugestão pelo idioma: Português → Brasília, Español → Madrid, English → Londres.
    if (g.fuso < 0) {
        const char* zona = g.lingua == idioma::Lingua::Pt ? "America/Sao_Paulo"
                           : g.lingua == idioma::Lingua::Es ? "Europe/Madrid" : "Europe/London";
        g.fuso = fusos::procurar(zona);
    }
    focar(l, g.fuso);
    for (;;) {
        teclado::Evento ev = esperarTecla([] {});
        if (ehVoltar(ev)) return VOLTAR;
        if (ehCima(ev)) focar(l, l.foco - 1);
        else if (ehBaixo(ev)) focar(l, l.foco + 1);
        else if (ev.tecla == Tecla::Enter) {
            g.fuso = l.foco;
            fusos::aplicar(g.fuso);
            return AVANCAR;
        } else if (ev.tecla == Tecla::Caractere) {
            // Uma letra pula para a primeira cidade com essa letra (a lista é longa).
            const char* q = &ev.c;
            char letra = dobrar(q);
            if (letra < 'a' || letra > 'z') continue;
            const int lng = (int)idioma::atual();
            for (int i = 0; i < fusos::quantidade(); i++) {
                const char* cidade = fusos::fuso(i).cidade[lng];
                if (dobrar(cidade) == letra) { focar(l, i); break; }
            }
        }
    }
}

// --- 5b. Data e hora (só sem Wi-Fi) -------------------------------------------------------
bool dataEmIngles() { return g.lingua == idioma::Lingua::En; }

void formatarData(const char* d, char* out) {  // "18122026" -> "18/12/2026"
    int j = 0;
    for (int i = 0; d[i]; i++) {
        if (i == 2 || i == 4) out[j++] = '/';
        out[j++] = d[i];
    }
    out[j] = 0;
}

void formatarHora(const char* d, char* out) {  // "1652" -> "16:52"
    int j = 0;
    for (int i = 0; d[i]; i++) {
        if (i == 2) out[j++] = ':';
        out[j++] = d[i];
    }
    out[j] = 0;
}

// Data e hora da compilação do firmware, para a pessoa só corrigir.
void preencherCompilacao(Campo& data, Campo& hora) {
    static const char* const MESES = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char mesTxt[4] = {__DATE__[0], __DATE__[1], __DATE__[2], 0};
    int mes = (strstr(MESES, mesTxt) - MESES) / 3 + 1;
    int dia = atoi(__DATE__ + 4), ano = atoi(__DATE__ + 7);
    int hh = atoi(__TIME__), mm = atoi(__TIME__ + 3);
    if (dataEmIngles()) snprintf(data.buf, sizeof(data.buf), "%02d%02d%04d", mes, dia, ano);
    else snprintf(data.buf, sizeof(data.buf), "%02d%02d%04d", dia, mes, ano);
    snprintf(hora.buf, sizeof(hora.buf), "%02d%02d", hh, mm);
    data.tam = 8;
    hora.tam = 4;
}

Resultado passoDataHora() {
    Campo data, hora;
    data.rotulo = tr(T::Data);
    hora.rotulo = tr(T::Hora);
    data.soNumeros = hora.soNumeros = true;
    data.max = 8;
    hora.max = 4;
    data.formatar = formatarData;
    hora.formatar = formatarHora;
    data.y = 55;
    hora.y = 95;
    // As duas linhas alinhadas pelo rótulo mais largo.
    int wr = max(texto::largura(Fonte::R18, data.rotulo), texto::largura(Fonte::R18, hora.rotulo));
    data.larguraRotulo = hora.larguraRotulo = wr;
    preencherCompilacao(data, hora);

    auto desenhar = [&](int ativo) {
        telaComIcone(icone_planeta, 30, 30);
        hal::tela().fillRect(105, 17, 30, 30, BRANCO);  // o ícone sobe para dar espaço
        hal::tela().pushImage(105, 12, 30, 30, (const lgfx::swap565_t*)icone_planeta);
        data.ativo = ativo == 0;
        hora.ativo = ativo == 1;
        desenharCampo(data);
        desenharCampo(hora);
    };
    int ativo = 0;
    desenhar(ativo);
    for (;;) {
        Campo& c = ativo == 0 ? data : hora;
        teclado::Evento ev = esperarTecla([&] { piscar(c); });
        if (ev.ehEsc()) return VOLTAR;
        if (ev.tecla == Tecla::Enter) {
            if (ativo == 0) {
                ativo = 1;
                data.ativo = false; desenharConteudo(data);
                hora.ativo = true; desenharConteudo(hora);
                continue;
            }
            // Confere: a data existe e a hora está entre 00:00 e 23:59.
            int a = 0, b = 0, ano = 0, hh = -1, mm = -1;
            bool dataCompleta = data.tam == 8, horaCompleta = hora.tam == 4;
            if (dataCompleta) {
                a = (data.buf[0] - '0') * 10 + (data.buf[1] - '0');
                b = (data.buf[2] - '0') * 10 + (data.buf[3] - '0');
                ano = atoi(data.buf + 4);
            }
            if (horaCompleta) {
                hh = (hora.buf[0] - '0') * 10 + (hora.buf[1] - '0');
                mm = (hora.buf[2] - '0') * 10 + (hora.buf[3] - '0');
            }
            int dia = dataEmIngles() ? b : a, mes = dataEmIngles() ? a : b;
            bool horaOk = horaCompleta && hh <= 23 && mm <= 59;
            if (dataCompleta && horaOk && relogio::acertar(ano, mes, dia, hh, mm)) return AVANCAR;
            popup::mostrar(popup::Categoria::Erro, tr(T::DataInvalida), tr(T::ConfiraDataHora));
            // O cursor fica no campo errado.
            int dataOk = dataCompleta && relogio::acertar(ano, mes, dia, 0, 0);
            ativo = dataOk ? 1 : 0;
            desenhar(ativo);
            continue;
        }
        editar(c, ev);
    }
}

// ==========================================================================================

enum class Passo { Idioma, Wifi, Nome, Senha, Fuso, DataHora, Aparelho, Fim };

}  // namespace

int executar() {
    Serial.println("[setup] primeira inicializacao");
    g = Dados();
    g.lingua = idioma::Lingua::En;  // a tela 1 abre com o foco em English
    idioma::definir(g.lingua);

    Passo p = Passo::Idioma;
    while (p != Passo::Fim) {
        Resultado r = FICAR;
        switch (p) {
            case Passo::Idioma:
                r = passoIdioma();
                p = Passo::Wifi;
                break;
            case Passo::Wifi:
                r = passoWifi();
                p = r == VOLTAR ? Passo::Idioma : Passo::Nome;
                break;
            case Passo::Nome:
                r = passoTexto(icone_usuario, 30, 30, g.nome, 20);
                p = r == VOLTAR ? Passo::Wifi : Passo::Senha;
                break;
            case Passo::Senha:
                r = passoSenha();
                p = r == VOLTAR ? Passo::Nome : Passo::Fuso;
                break;
            case Passo::Fuso:
                r = passoFuso();
                // Sem Wi-Fi, a pessoa digita a data e a hora numa tela a mais.
                p = r == VOLTAR ? Passo::Senha : (g.wifiOk ? Passo::Aparelho : Passo::DataHora);
                break;
            case Passo::DataHora:
                r = passoDataHora();
                p = r == VOLTAR ? Passo::Fuso : Passo::Aparelho;
                break;
            case Passo::Aparelho:
                r = passoTexto(icone_aparelho, 30, 19, g.aparelho, 20);
                p = r == VOLTAR ? (g.wifiOk ? Passo::Fuso : Passo::DataHora) : Passo::Fim;
                break;
            default: break;
        }
        Serial.printf("[setup] passo -> %d\n", (int)p);
    }

    // Passo 7 (downloads): em aberto no CLAUDE.md; pulado por enquanto.
    // Grava tudo e cria a conta de administrador.
    config::Aparelho& ap = config::aparelho();
    ap.idioma = g.lingua;
    strlcpy(ap.fuso, fusos::fuso(g.fuso).zona, sizeof(ap.fuso));
    strlcpy(ap.nome, g.aparelho, sizeof(ap.nome));
    config::salvar();
    int conta = contas::criar(g.nome, g.senha, true);
    memset(g.senha, 0, sizeof(g.senha));
    if (conta >= 0) {
        config::Conta prefs;
        prefs.idioma = g.lingua;
        config::gravarConta(contas::conta(conta).id, prefs);
    }
    Serial.printf("[setup] pronto: conta %d, idioma %s, fuso %s, wifi %s\n", conta, config::codigo(g.lingua),
                  ap.fuso, g.wifiOk ? "conectado" : "pulado");
    return conta;
}

}  // namespace tela_setup

#include "cores.h"
#include "app_configuracoes.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <SD.h>
#include "../core/pacotes.h"
#include "../core/m5remote.h"
#include "../core/drives.h"
#include "../core/ota.h"
#include "../core/assinatura.h"
#include <functional>
#include <memory>
#include <vector>
#include "esp_task_wdt.h"
#include "../core/apps.h"
#include "../core/arquivos.h"
#include "../core/bateria.h"
#include <new>
#include "../core/bluetooth.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/fusos.h"
#include "../core/idioma.h"
#include "../core/relogio.h"
#include "../core/sistema.h"
#include "../core/tarefas.h"
#include "../core/wifi.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "app_instalador.h"
#include "app_pastas.h"
#include "barra.h"
#include "fundo.h"
#include "campo.h"
#include "icone_alfa.h"
#include "icones_apps.h"
#include "popup.h"
#include "../core/receptor.h"
#include "ponteiro.h"
#include "seletor.h"
#include "tela_setup.h"
#include "linha.h"
#include "navegar.h"
#include "../core/recuperacao.h"
#include "../core/registro.h"
#include "texto.h"
#include "usb_pendrive.h"
#include "../recursos/gerado/recursos.h"

namespace configuracoes {

namespace {

using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

// ==========================================================================================
// Base: idioma, cores, saída
// ==========================================================================================

// Textos deste app nos 3 idiomas (pt, en, es).
const char* L(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

// Cores pelo tema da conta, as da janela de pastas (protótipo de 2026-12-20). A chave, o ✓
// e as barras usam a cor padrão (seletor::cor), que a conta pode trocar.
constexpr uint16_t CINZA = 0xA514;  // #A1A1A1
bool escuro() { return config::conta().temaEscuro; }
uint16_t corFundo() { return cor::tema(escuro()).fundo; }
uint16_t corTexto() { return cor::tema(escuro()).texto; }
uint16_t corValor() { return cor::tema(escuro()).apagado; }
uint16_t corLinha() { return cor::tema(escuro()).linha; }
uint16_t corDestaque() { return seletor::cor(); }
Fundo fundoTela() { return Fundo::cor(corFundo()); }

int g_conta = 0;
bool g_sair = false;
Saida g_saida = Saida::Fechar;

const contas::Conta& eu() { return contas::conta(g_conta); }

// Numa caixa de texto as teclas ; . , / digitam; fora delas são as setas, com ou sem o
// Fn (como na área de trabalho, 2026-12-20).
int g_digitando = 0;
struct Digitando {
    Digitando() { g_digitando++; }
    ~Digitando() { g_digitando--; }
};

void setasSemFn(teclado::Evento& ev) {
    if (g_digitando || ev.tecla != Tecla::Caractere) return;
    switch (ev.c) {
        case ';': case ':': ev.tecla = Tecla::Cima; break;
        case '.': case '>': ev.tecla = Tecla::Baixo; break;
        case ',': case '<': ev.tecla = Tecla::Esquerda; break;
        case '/': case '?': ev.tecla = Tecla::Direita; break;
    }
}

// Espera a próxima tecla normal. Trata os atalhos do sistema. O bloqueio (tempo sem uso
// ou Opt + L) abre por cima desta tela e volta para ela (sistema::tick); só a troca de
// perfil fecha as Configurações. Devolve false quando o app tem de fechar (g_sair).
bool esperar(teclado::Evento& ev, const std::function<void()>& enquanto = nullptr) {
    for (;;) {
        if (g_sair) return false;
        sistema::tick();
        if (sistema::bloqueioPendente()) {
            g_sair = true;
            g_saida = navegar::pendente() ? Saida::Minimizar : Saida::Bloquear;
            return false;
        }
        barra::atualizar();
        if (enquanto) enquanto();
        if (g_digitando) teclado::marcarDigitacao();
        while (teclado::proximo(ev)) {
            if (ev.tipo == teclado::Tipo::Tecla) { setasSemFn(ev); return true; }
        }
    }
}

bool voltar(const teclado::Evento& ev) { return ev.ehEsc() || ev.tecla == Tecla::Del; }

// --- Cabeçalho (protótipo de 2026-12-20): o caminho ("Configurações/Wi-Fi") e a busca,
// como na janela de pastas, com Minimizar e Fechar na barra superior.
constexpr int CAB_Y = 15, LINHA_Y = 29, CAMINHO_X = 5, SEP_X = 225, BUSCA_X = 226;
constexpr int TRILHA_MAX = 6;
char g_trilha[TRILHA_MAX][40];
int g_nTrilha = 0;

void desenharCaminho() {
    char c[200];
    strlcpy(c, L("Configurações", "Settings", "Ajustes"), sizeof(c));
    for (int i = 0; i < g_nTrilha; i++) { strlcat(c, "/", sizeof(c)); strlcat(c, g_trilha[i], sizeof(c)); }
    // Não coube: o começo vira "…/" e fica o fim do caminho.
    const int larg = SEP_X - 3 - CAMINHO_X;
    const char* p = c;
    char curto[204];
    while (texto::largura(Fonte::R12, p) > larg) {
        const char* b = strchr(p + 1, '/');
        if (!b) break;
        p = b + 1;
        snprintf(curto, sizeof(curto), "…/%s", p);
        if (texto::largura(Fonte::R12, curto) <= larg) { p = curto; break; }
    }
    hal::tela().fillRect(0, CAB_Y, SEP_X, LINHA_Y - CAB_Y, corFundo());
    texto::desenhar(fundoTela(), Fonte::R12, p, CAMINHO_X, CAB_Y, corTexto());
    // O fundo do texto (com o "ç" e o "g" embaixo) pode passar da faixa: a linha volta.
    hal::tela().drawFastHLine(0, LINHA_Y, SEP_X, corLinha());
    if (g_nTrilha) alvo::tecla(0, CAB_Y, SEP_X, LINHA_Y - CAB_Y, Tecla::Esc);  // clicar no caminho volta
}

void desenharCabecalho() {
    auto& t = hal::tela();
    t.fillRect(0, CAB_Y, 240, LINHA_Y - CAB_Y, corFundo());
    t.drawFastVLine(SEP_X, CAB_Y, LINHA_Y - CAB_Y, corLinha());
    icone_alfa::mascara(jan_buscar, 14, 14, BUSCA_X, CAB_Y, corTexto(), corFundo());
    alvo::porTab(BUSCA_X, CAB_Y, 14, 14);
    t.drawFastHLine(0, LINHA_Y, 240, corLinha());
    desenharCaminho();
}

void limparTela() {
    hal::tela().fillRect(0, CAB_Y, 240, 135 - CAB_Y, corFundo());
    desenharCabecalho();
    barra::desenhar();
}

// O nome da tela entra no caminho: se já está nele, o caminho volta até ele (a tela de
// cima voltou); senão, é uma tela nova embaixo da última. nullptr = o menu principal.
void titulo(const char* t) {
    if (!t) g_nTrilha = 0;
    else {
        int k = 0;
        while (k < g_nTrilha && strcmp(g_trilha[k], t)) k++;
        if (k < g_nTrilha) g_nTrilha = k + 1;
        else if (g_nTrilha < TRILHA_MAX) strlcpy(g_trilha[g_nTrilha++], t, sizeof(g_trilha[0]));
    }
    desenharCaminho();
    // O registro de uso: a tela em que a pessoa entrou (titulo() roda de novo a cada redesenho).
    static char ultima[TRILHA_MAX * 40];
    char c[sizeof(ultima)] = "";
    for (int i = 0; i < g_nTrilha; i++) { if (i) strlcat(c, "/", sizeof(c)); strlcat(c, g_trilha[i], sizeof(c)); }
    if (strcmp(c, ultima)) {
        strlcpy(ultima, c, sizeof(ultima));
        if (c[0]) registro::evento("Abriu Configurações/%s", c);
    }
}

// Texto cortado com "…" para caber em 'largura'.
void cortar(Fonte f, const char* in, char* out, size_t tam, int largura) {
    strlcpy(out, in, tam);
    if (texto::largura(f, out) <= largura) return;
    size_t n = strlen(out);
    while (n > 0) {
        do { n--; } while (n > 0 && ((uint8_t)out[n] & 0xC0) == 0x80);
        out[n] = 0;
        char t[64];
        snprintf(t, sizeof(t), "%s…", out);
        if (texto::largura(f, t) <= largura) { strlcpy(out, t, tam); return; }
    }
}

void aviso(popup::Categoria c, const char* t, const char* m) { popup::mostrar(c, t, m); }

void emConstrucao() {
    aviso(popup::Categoria::Erro, L("Ainda não existe", "Not available yet", "Aún no existe"),
          L("Esta parte do sistema ainda não foi feita.", "This part of the system is not built yet.",
            "Esta parte del sistema aún no está hecha."));
}

// ==========================================================================================
// Lista com o marcador de triângulo (menu principal e submenus)
// ==========================================================================================

struct Linha {
    char rotulo[48] = "";
    char valor[40] = "";
    int8_t chave = -1;    // -1 sem chave; 0 desligada; 1 ligada
    bool marcado = false; // ✓ (tela de escolha)
    bool status = false;  // texto informativo, não dá para selecionar
    bool secao = false;   // título de uma parte da tela ("Redes disponíveis"), em x 8
    const uint8_t* icone = nullptr;  // 12x12, antes do texto
    bool atalho = true;   // tem a letra sublinhada (ui/atalho.h); não em nomes de redes, contas e valores
    atalho::Marca marca;
};

constexpr int MAX_LINHAS = 40;
Linha* g_l = nullptr;  // só com as Configurações abertas (4 KB)
int g_n = 0;

bool g_comAtalhos = true;

void novaLista(bool comAtalhos = true) { g_n = 0; g_comAtalhos = comAtalhos; }
Linha& add(const char* rotulo, const char* valor = "", int8_t chave = -1) {
    Linha& l = g_l[g_n < MAX_LINHAS ? g_n++ : MAX_LINHAS - 1];
    l = Linha();
    strlcpy(l.rotulo, rotulo, sizeof(l.rotulo));
    strlcpy(l.valor, valor ? valor : "", sizeof(l.valor));
    l.chave = chave;
    l.atalho = g_comAtalhos;
    return l;
}

// As letras da lista, na ordem dos itens. A lista pode mudar com a tela aberta (redes Wi-Fi).
void escolherLetras() {
    static const char* nomes[MAX_LINHAS];
    static atalho::Marca m[MAX_LINHAS];
    for (int i = 0; i < g_n; i++) nomes[i] = g_l[i].atalho && !g_l[i].status ? g_l[i].rotulo : nullptr;
    atalho::escolher(nomes, g_n, m);
    for (int i = 0; i < g_n; i++) g_l[i].marca = m[i];
}

// Nas telas próprias: a letra de um item vale como o Enter nele. Devolve o item, ou -1.
int porLetra(const atalho::Marca* m, int n, teclado::Evento& ev) {
    const int i = atalho::achar(m, n, ev);
    if (i >= 0) ev.tecla = Tecla::Enter;
    return i;
}
Linha& secao(const char* rotulo) { Linha& l = add(rotulo); l.secao = true; l.status = true; return l; }

struct Rolagem { int foco = 0, topo = 0; };

// As linhas são as do sistema (ui/linha.h), iguais às do Lançador; os títulos de parte, em x 8.
constexpr int LISTA_Y = 34, SECAO_X = 8;
constexpr int SUB_TEXTO_X = linha::TEXTO_X;
constexpr int FIM_X = 228;     // onde terminam a chave, o ✓ e o valor

void desenharChave(int cy, bool ligada) {
    auto& t = hal::tela();
    t.fillRoundRect(FIM_X - 16, cy - 4, 16, 8, 4, ligada ? corDestaque() : CINZA);
    t.fillCircle(ligada ? FIM_X - 5 : FIM_X - 12, cy, 2, 0xFFFF);
}

void desenharCheck(int cy) {
    auto& t = hal::tela();
    for (int d = 0; d < 2; d++) {  // duas linhas de 2 px
        t.drawLine(FIM_X - 10, cy + d, FIM_X - 7, cy + 3 + d, corDestaque());
        t.drawLine(FIM_X - 7, cy + 3 + d, FIM_X, cy - 4 + d, corDestaque());
    }
}

bool selecionavel(int i) { return i >= 0 && i < g_n && !g_l[i].status; }
int primeiroSelecionavel() { for (int i = 0; i < g_n; i++) if (selecionavel(i)) return i; return 0; }
int ultimoSelecionavel() { for (int i = g_n - 1; i >= 0; i--) if (selecionavel(i)) return i; return 0; }
int vizinho(int i, int d) {
    for (int k = i + d; k >= 0 && k < g_n; k += d) if (selecionavel(k)) return k;
    return i;
}

// Põe o foco à vista: o topo sobe até ele ou desce até a linha dele caber.
void rolarAteFoco(Rolagem& r) {
    if (r.foco < r.topo) r.topo = r.foco;
    // Um título de parte logo acima do foco aparece junto.
    if (r.topo == r.foco && r.topo > 0 && g_l[r.topo - 1].secao) r.topo--;
    for (;;) {
        int y = LISTA_Y;
        for (int i = r.topo; i < r.foco; i++) y += linha::PASSO;
        if (y + linha::PASSO <= 135 || r.topo >= r.foco) break;
        r.topo++;
    }
}

void desenharLinhas(Rolagem& r) {
    escolherLetras();
    hal::tela().fillRect(0, LINHA_Y + 1, 240, 135 - LINHA_Y - 1, corFundo());
    // Foco fora da lista (-1, na busca ou na barra): a rolagem fica onde estava. Antes o
    // topo ia para -1 e a lista lia g_l[-1] (travava na Bateria, 2026-12-20).
    if (g_n && r.foco >= 0) rolarAteFoco(r);
    if (r.topo < 0) r.topo = 0;
    const Fundo fd = fundoTela();
    int y = LISTA_Y;
    for (int i = r.topo; i < g_n; i++) {
        const Linha& l = g_l[i];
        if (y + linha::PASSO > 135 + 3) break;
        const bool foco = i == r.foco && selecionavel(i);
        const Fonte f = linha::fonte(foco || l.secao);
        const int cy = y + linha::CENTRO;
        const int x = l.secao ? SECAO_X : l.icone ? linha::TEXTO_X : linha::ICONE_X;
        int fimRotulo = FIM_X;
        if (l.chave >= 0) fimRotulo = FIM_X - 22;
        else if (l.marcado) fimRotulo = FIM_X - 14;
        else if (l.valor[0]) fimRotulo = 150;
        char buf[64];
        cortar(f, l.rotulo, buf, sizeof(buf), fimRotulo - x);
        const uint16_t cor = l.status && !l.secao ? corValor() : corTexto();
        const texto::Caixa cx = l.secao ? texto::desenhar(fd, f, buf, x, y, cor)
                                        : linha::desenhar(l.icone, buf, 0, y, foco, cor, corFundo(),
                                                          l.marca.pos, l.rotulo);
        if (l.chave >= 0) desenharChave(cy, l.chave);
        else if (l.marcado) desenharCheck(cy);
        else if (l.valor[0]) {
            cortar(Fonte::R12, l.valor, buf, sizeof(buf), FIM_X - (cx.x + cx.w + 8));
            texto::desenhar(fd, Fonte::R12, buf, FIM_X, y, corValor(), Alinha::Direita);
        }
        y += linha::PASSO;
    }
}

// Onde está o foco: na lista, na busca ou nos botões Minimizar e Fechar da barra.
enum class Zona : uint8_t { Lista, Buscar, Minimizar, Fechar };

void focoZona(Zona z, bool ativo) {
    if (z == Zona::Buscar) {
        hal::tela().drawRect(BUSCA_X, CAB_Y, 13, 14, ativo ? corDestaque() : corFundo());
        if (ativo) alvo::foco(BUSCA_X + 6, CAB_Y + 7, true);
    }
    if (z == Zona::Minimizar || z == Zona::Fechar) {
        barra::Foco f;
        if (ativo) f.item = z == Zona::Minimizar ? barra::Item::Minimizar : barra::Item::Fechar;
        barra::definirFoco(f);
    }
}

void emBreveBusca() {
    aviso(popup::Categoria::Info, L("Localizar", "Search", "Buscar"), idioma::tr(idioma::T::EmBreve));
}

// --- A faixa da janela (2026-12-20): a 🔍, o Minimizar e o Fechar, iguais em todas as telas
// das Configurações. Cada tela cuida só do conteúdo dela; quando o foco sai dele (▲ no topo
// ou o Tab depois do último item), chama janelaEntrar e passa as teclas para janelaTecla até
// ela devolver Tela.
//   🔍: ▲ vai ao _; ▼, ◀ ou Esc voltam para a tela; Enter mostra "Em breve" (layout depois).
//   _ e X: ◀ e ▶ passam entre eles; ▼ ou Esc voltam à 🔍; Enter minimiza ou fecha.
//   Tab: 🔍 → _ → X → a tela.
enum class RJanela : uint8_t { Fica, Tela, Sair };

void janelaMudar(Zona& z, Zona nova) {
    if (nova == z) return;
    focoZona(z, false);
    z = nova;
    focoZona(z, true);
}

void janelaEntrar(Zona& z, Zona nova = Zona::Buscar) { janelaMudar(z, nova); }

// 'redesenhar' refaz a tela inteira depois do pop-up da busca (sem o seletor da tela).
RJanela janelaTecla(Zona& z, const teclado::Evento& ev, const std::function<void()>& redesenhar) {
    const Tecla t = ev.tecla;
    if (t == Tecla::Tab) {
        if (z == Zona::Buscar) janelaMudar(z, Zona::Minimizar);
        else if (z == Zona::Minimizar) janelaMudar(z, Zona::Fechar);
        else { janelaMudar(z, Zona::Lista); return RJanela::Tela; }
        return RJanela::Fica;
    }
    switch (z) {
        case Zona::Buscar:
            if (t == Tecla::Cima) janelaMudar(z, Zona::Minimizar);
            else if (t == Tecla::Baixo || t == Tecla::Esquerda || voltar(ev)) { janelaMudar(z, Zona::Lista); return RJanela::Tela; }
            else if (t == Tecla::Enter) {
                emBreveBusca();
                if (g_sair) return RJanela::Sair;
                redesenhar();
                focoZona(z, true);
            }
            break;
        case Zona::Minimizar:
        case Zona::Fechar:
            if (t == Tecla::Esquerda) janelaMudar(z, Zona::Minimizar);
            else if (t == Tecla::Direita) janelaMudar(z, Zona::Fechar);
            else if (t == Tecla::Baixo || voltar(ev)) janelaMudar(z, Zona::Buscar);
            else if (t == Tecla::Enter) {
                g_saida = z == Zona::Fechar ? Saida::Fechar : Saida::Minimizar;
                g_sair = true;
                focoZona(z, false);
                z = Zona::Lista;
                return RJanela::Sair;
            }
            break;
        case Zona::Lista: return RJanela::Tela;
    }
    return RJanela::Fica;
}

// Mostra a lista g_l. Devolve o índice escolhido com Enter, -1 com Esc/Del e -2 ao sair.
// 'atualizar' (opcional) é chamado a cada volta; se devolver true, a lista foi refeita.
int lista(const char* tit, Rolagem& r, bool principal = false,
          const std::function<bool()>& atualizar = nullptr) {
    limparTela();
    titulo(tit);
    if (!selecionavel(r.foco)) r.foco = r.foco > ultimoSelecionavel() ? ultimoSelecionavel() : vizinho(r.foco, 1);
    if (!selecionavel(r.foco)) r.foco = primeiroSelecionavel();
    desenharLinhas(r);
    Zona z = Zona::Lista;
    // Redesenha a lista com o seletor só quando o foco está nela.
    auto redesenhar = [&] {
        if (z == Zona::Lista) { desenharLinhas(r); return; }
        const int f = r.foco;
        r.foco = -1;
        desenharLinhas(r);
        r.foco = f;
    };
    for (;;) {
        teclado::Evento ev;
        bool ok = esperar(ev, [&] {
            if (atualizar && atualizar()) {
                if (!selecionavel(r.foco)) r.foco = primeiroSelecionavel();
                redesenhar();
            }
        });
        if (!ok) { focoZona(z, false); return -2; }
        const Tecla t = ev.tecla;
        if (z != Zona::Lista) {
            auto refazer = [&] { limparTela(); titulo(tit); redesenhar(); };
            const RJanela rj = janelaTecla(z, ev, refazer);
            if (rj == RJanela::Sair) return -2;
            if (rj == RJanela::Tela) redesenhar();  // o seletor volta para a lista
            continue;
        }
        if (t == Tecla::Tab || (t == Tecla::Cima && (!g_n || vizinho(r.foco, -1) == r.foco))) {
            // Sai da lista para a faixa da janela: o seletor some antes.
            z = Zona::Buscar;
            redesenhar();
            z = Zona::Lista;
            janelaEntrar(z);
            continue;
        }
        if (voltar(ev)) return -1;
        if (!g_n) continue;
        for (int i = 0; i < g_n; i++) {
            if (atalho::achar(&g_l[i].marca, 1, ev) < 0) continue;
            r.foco = i;
            registro::evento("Escolheu %s", g_l[i].rotulo);
            return i;
        }
        if (t == Tecla::Cima) {
            r.foco = vizinho(r.foco, -1);
            desenharLinhas(r);
        } else if (t == Tecla::Baixo) {
            const int n = vizinho(r.foco, 1);
            if (n != r.foco) { r.foco = n; desenharLinhas(r); }
        } else if (t == Tecla::Enter && selecionavel(r.foco)) {
            registro::evento("Escolheu %s", g_l[r.foco].rotulo);
            return r.foco;
        }
    }
}

// Tela de escolha: a lista g_l com ✓ no item 'atual'. Devolve o escolhido ou -1.
int escolha(const char* tit, int atual) {
    for (int i = 0; i < g_n; i++) g_l[i].marcado = i == atual;
    Rolagem r;
    r.foco = atual < 0 ? 0 : atual;
    int e = lista(tit, r);
    return e < 0 ? -1 : e;
}

constexpr int TF_TIT_Y = 34;

// Barra (volume, brilho; protótipo de 2026-12-21): uma linha com o ícone e o nome, a barra à
// direita (a parte cheia na cor de destaque, o resto cinza) e a porcentagem embaixo dela.
// ◀ / ▶ mudam 10%, com o efeito na hora.
void barraValor(const char* tit, uint8_t& valor, int minimo, const std::function<void(uint8_t)>& aplicar,
                const uint8_t* icone = nullptr) {
    constexpr int LIN_Y = 34, BX = 103, BW = 122, BH = 4, PCT_Y = 46;
    constexpr int CY = LIN_Y + 7;
    texto::Caixa cx;
    auto desenharLinha = [&] {
        linha::desenhar(icone, tit, 0, LIN_Y, true, corTexto(), corFundo());
    };
    auto desenhar = [&] {
        auto& t = hal::tela();
        const int cheio = BW * valor / 100;
        t.fillRect(BX, CY - BH / 2, cheio, BH, corDestaque());
        t.fillRect(BX + cheio, CY - BH / 2, BW - cheio, BH, CINZA);
        alvo::valor(BX, CY - 9, BW, 18, valor);
        char v[8];
        snprintf(v, sizeof(v), "%d%%", valor);
        cx = texto::trocar(fundoTela(), cx, Fonte::M12, v, BX + BW / 2, PCT_Y, corTexto(), Alinha::Centro);
    };
    auto tudo = [&] { limparTela(); titulo(tit); cx = texto::Caixa(); desenharLinha(); desenhar(); };
    tudo();
    Zona jz = Zona::Lista;
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev)) break;
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, tudo);
            if (rj == RJanela::Sair) break;
            continue;
        }
        // ◀ / ▶ mudam o valor; ▲ e o Tab sobem para a faixa da janela (2026-12-20).
        if (ev.tecla == Tecla::Cima || ev.tecla == Tecla::Tab) { janelaEntrar(jz); continue; }
        if (voltar(ev) || ev.tecla == Tecla::Enter) break;
        int novo = valor;
        if (ev.tecla == Tecla::Direita) novo += 10;
        else if (ev.tecla == Tecla::Esquerda) novo -= 10;
        else continue;
        novo = constrain(novo, minimo, 100);
        if (novo == valor) continue;
        valor = novo;
        aplicar(valor);
        desenhar();
    }
    config::salvar();
}

// Pede um texto. Devolve true com Enter (e texto não vazio, a não ser com vazioOk). A caixa abre só
// marcada pela seta e o Enter começa a digitar (2026-12-23); com 'direto' (a segunda de duas telas
// seguidas), já abre digitando. Digitando, o Esc para de digitar; outro Esc volta.
bool pedirTexto(const char* tit, const char* rotulo, char* destino, int max, bool mascara,
                bool vazioOk = false, const char* dica = nullptr, bool direto = false) {
    campo::Campo c;
    c.rotulo = rotulo;
    c.max = max;
    c.mascara = mascara;
    c.y = 55;
    c.fundo = fundoTela();
    c.corRotulo = corTexto();
    if (!mascara) {
        strlcpy(c.buf, destino, sizeof(c.buf));
        c.tam = strlen(c.buf);
    }
    c.ativo = false;
    Zona jz = Zona::Lista;
    auto seta = [&] { seletor::desenharEm(c.fx, c.y + c.altura / 2, jz == Zona::Lista, corFundo()); };
    auto tudo = [&] {
        limparTela();
        titulo(tit);
        campo::desenharCampo(c);
        campo::desenharDica(c);
        seta();
        if (dica) texto::desenhar(fundoTela(), Fonte::R12, dica, 120, 96, corValor(), Alinha::Centro);
    };
    tudo();
    auto digitar = [&](bool sim) {
        if (c.ativo == sim) return;
        c.ativo = sim;
        c.revelando = false;
        g_digitando += sim ? 1 : -1;
        campo::desenharConteudo(c);
        campo::desenharDica(c);
    };
    if (direto) digitar(true);
    bool ok = false;
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev, [&] { if (c.ativo) campo::piscar(c); })) break;
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, tudo);
            if (rj == RJanela::Sair) break;
            if (rj == RJanela::Tela) seta();
            continue;
        }
        // ▲ (digitando, com o Fn) ou o Tab sobem para a faixa da janela.
        if (ev.tecla == Tecla::Cima || ev.tecla == Tecla::Tab) { digitar(false); janelaEntrar(jz); seta(); continue; }
        if (ev.ehEsc()) {
            if (!c.ativo) break;
            digitar(false);
            continue;
        }
        if (ev.tecla == Tecla::Enter) {
            if (!c.ativo) { digitar(true); continue; }
            if (c.tam == 0 && !vazioOk) continue;
            strlcpy(destino, c.buf, max + 1);
            ok = true;
            break;
        }
        if (c.ativo) campo::editar(c, ev);
    }
    if (c.ativo) g_digitando--;
    c.limpar();
    return ok;
}

// Mensagem no meio da tela enquanto algo demora.
void mensagem(const char* tit, const char* msg) {
    limparTela();
    if (tit) titulo(tit);
    texto::desenhar(fundoTela(), Fonte::R14, msg, 120, 70, corTexto(), Alinha::Centro);
}

void formatarBytes(uint64_t b, char* out, size_t tam) {
    static const char* const U[] = {"B", "KB", "MB", "GB"};
    double v = (double)b;
    int k = 0;
    while (v >= 1024 && k < 3) { v /= 1024; k++; }
    if (k == 0) snprintf(out, tam, "%u B", (unsigned)b);
    else snprintf(out, tam, "%.1f %s", v, U[k]);
    if (idioma::atual() != idioma::Lingua::En)
        for (char* p = out; *p; p++) if (*p == '.') *p = ',';
}

// ==========================================================================================
// Senha da conta (9.9): Criar, Alterar, Remover
// ==========================================================================================

// Confere a senha atual da conta, com a espera crescente. true se certa.
bool conferirAtual(const char* tit) {
    uint32_t espera = contas::esperaRestanteMs(g_conta);
    if (espera) {
        char m[64];
        snprintf(m, sizeof(m), idioma::tr(idioma::T::TenteDeNovoEm), (int)((espera + 999) / 1000));
        aviso(popup::Categoria::Erro, idioma::tr(idioma::T::SenhaIncorreta), m);
        return false;
    }
    char s[33] = "";
    if (!pedirTexto(tit, L("Atual", "Current", "Actual"), s, 32, true)) return false;
    bool ok = contas::conferirSenha(g_conta, s);
    memset(s, 0, sizeof(s));
    if (!ok) aviso(popup::Categoria::Erro, idioma::tr(idioma::T::SenhaIncorreta), idioma::tr(idioma::T::SenhaNaoConfere));
    return ok;
}

// Pede a senha nova duas vezes. true e 'saida' preenchida se conferem.
bool pedirNova(const char* tit, char* saida) {
    for (;;) {
        char a[33] = "", b[33] = "";
        if (!pedirTexto(tit, idioma::tr(idioma::T::Senha), a, 32, true)) return false;
        if (!pedirTexto(tit, idioma::tr(idioma::T::Repetir), b, 32, true, false, nullptr, true)) { memset(a, 0, sizeof(a)); return false; }
        bool iguais = !strcmp(a, b);
        if (iguais) strlcpy(saida, a, 33);
        memset(a, 0, sizeof(a));
        memset(b, 0, sizeof(b));
        if (iguais) return true;
        aviso(popup::Categoria::Erro, idioma::tr(idioma::T::SenhasNaoConferem), "");
        if (g_sair) return false;
    }
}

void naoGravou(const char* tit) {
    aviso(popup::Categoria::Erro, tit,
          L("Não foi possível gravar. Nada mudou.", "Could not save. Nothing changed.", "No se pudo guardar. Nada cambió."));
}

void criarSenha() {
    const char* tit = L("Criar senha", "Create password", "Crear contraseña");
    char nova[33];
    if (!pedirNova(tit, nova)) return;
    const bool ok = contas::definirSenha(g_conta, nova);
    memset(nova, 0, sizeof(nova));
    if (!ok) { naoGravou(tit); return; }
    aviso(popup::Categoria::Sucesso, tit, L("Senha criada.", "Password created.", "Contraseña creada."));
}

void alterarSenha() {
    const char* tit = L("Alterar senha", "Change password", "Cambiar contraseña");
    if (!conferirAtual(tit)) return;
    char nova[33];
    if (!pedirNova(tit, nova)) return;
    const bool ok = contas::definirSenha(g_conta, nova);
    memset(nova, 0, sizeof(nova));
    if (!ok) { naoGravou(tit); return; }
    aviso(popup::Categoria::Sucesso, tit, L("Senha alterada.", "Password changed.", "Contraseña cambiada."));
}

void removerSenha() {
    const char* tit = L("Remover senha", "Remove password", "Quitar contraseña");
    if (!conferirAtual(tit)) return;
    if (popup::mostrar(popup::Categoria::Decisao, L("Remover a senha?", "Remove the password?", "¿Quitar la contraseña?"),
                       L("Qualquer pessoa poderá usar a conta.", "Anyone will be able to use the account.",
                         "Cualquier persona podrá usar la cuenta.")) != popup::Escolha::Sim)
        return;
    if (!contas::definirSenha(g_conta, nullptr)) naoGravou(tit);
}

// Acrescenta as linhas de senha à lista e devolve o índice da primeira.
int linhasSenha() {
    int i = g_n;
    if (eu().temSenha) {
        add(L("Alterar senha", "Change password", "Cambiar contraseña"));
        add(L("Remover senha", "Remove password", "Quitar contraseña"));
    } else {
        add(L("Criar senha", "Create password", "Crear contraseña"));
    }
    return i;
}

void acaoSenha(int deslocamento) {
    if (!eu().temSenha) criarSenha();
    else if (deslocamento == 0) alterarSenha();
    else removerSenha();
}

// ==========================================================================================
// 9.1 Bluetooth
// ==========================================================================================

void comoParear() {
    aviso(popup::Categoria::Info, L("Parear um celular Android", "Pair an Android phone", "Vincular un móvil Android"),
          L("1. No celular, instale o app Gadgetbridge (f-droid.org) e permita o acesso às notificações.\n"
            "2. Deixe esta tela aberta.\n"
            "3. No Gadgetbridge, toque em + e escolha \"Bangle.js Aurium\".\n"
            "4. Confira se o código é o mesmo nos dois e confirme.\n"
            "O iPhone ainda não funciona.",
            "1. On the phone, install the Gadgetbridge app (f-droid.org) and allow notification access.\n"
            "2. Keep this screen open.\n"
            "3. In Gadgetbridge, tap + and choose \"Bangle.js Aurium\".\n"
            "4. Check that the code is the same on both and confirm.\n"
            "The iPhone does not work yet.",
            "1. En el móvil, instala la app Gadgetbridge (f-droid.org) y permite el acceso a las notificaciones.\n"
            "2. Deja esta pantalla abierta.\n"
            "3. En Gadgetbridge, toca + y elige \"Bangle.js Aurium\".\n"
            "4. Comprueba que el código es el mismo en los dos y confirma.\n"
            "El iPhone todavía no funciona."));
}

// A chave, "Receber mensagens do celular" e os celulares pareados. Com esta tela aberta um celular
// novo pode parear (o código aparece em ui/aviso_bluetooth).
void itemBluetooth(const char* tit) {
    struct Novos {
        Novos() { bluetooth::aceitarNovos(true); }
        ~Novos() { bluetooth::aceitarNovos(false); }
    } novos;
    enum { Chave, Mensagens, Parear, Titulo, Primeiro };
    Rolagem r;
    bluetooth::Aparelho a[bluetooth::MAX_APARELHOS];
    int n = 0;
    auto estado = bluetooth::estado();
    char conectado[32] = "";
    auto montar = [&] {
        novaLista();
        estado = bluetooth::estado();
        strlcpy(conectado, bluetooth::conectadoA(), sizeof(conectado));
        add("Bluetooth", "", estado != bluetooth::Estado::Desligado).icone = cf_bluetooth;
        n = 0;
        if (estado == bluetooth::Estado::Desligado) return;
        add(L("Receber mensagens do celular", "Receive phone messages", "Recibir mensajes del móvil"), "", config::conta().mensagens);
        add(L("Como parear um celular", "How to pair a phone", "Cómo vincular un móvil"));
        n = bluetooth::lembrados(a);
        if (!n) return;
        secao(L("Celulares pareados", "Paired phones", "Móviles vinculados"));
        for (int i = 0; i < n; i++) {
            const char* nome = a[i].nome[0] ? a[i].nome : "Android";
            const bool aqui = conectado[0] && !strcmp(nome, conectado);
            add(nome, aqui ? L("Conectado", "Connected", "Conectado") : L("Pareado", "Paired", "Vinculado")).atalho = false;
        }
    };
    montar();
    for (;;) {
        const int e = lista(tit, r, false, [&] {
            if (estado == bluetooth::estado() && !strcmp(conectado, bluetooth::conectadoA())) return false;
            montar();
            return true;
        });
        if (e < 0) return;
        if (e == Chave || e == Mensagens) {
            const bool sim = e == Chave ? !bluetooth::ligado() : !config::conta().mensagens;
            if (!(e == Chave ? bluetooth::ligar(sim) : bluetooth::receber(sim)))
                aviso(popup::Categoria::Erro, "Bluetooth",
                      L("Não há memória livre para ligar o Bluetooth. Feche os programas abertos e tente de novo.",
                        "There is not enough free memory to turn Bluetooth on. Close the open apps and try again.",
                        "No hay memoria libre para encender el Bluetooth. Cierra los programas abiertos e inténtalo de nuevo."));
        } else if (e == Parear) comoParear();
        else if (e >= Primeiro && e - Primeiro < n) {
            const bluetooth::Aparelho& x = a[e - Primeiro];
            char m[160];
            snprintf(m, sizeof(m), L("Esquecer \"%s\"? Para voltar, ele tem de ser pareado de novo.",
                                     "Forget \"%s\"? It will have to be paired again to come back.",
                                     "¿Olvidar \"%s\"? Para volver, hay que vincularlo otra vez."), x.nome[0] ? x.nome : "Android");
            if (popup::mostrar(popup::Categoria::Decisao, L("Esquecer o celular?", "Forget the phone?", "¿Olvidar el móvil?"), m) ==
                popup::Escolha::Sim)
                bluetooth::esquecer(x);
        }
        if (g_sair) return;
        montar();
    }
}

// ==========================================================================================
// 9.2 Wi-Fi
// ==========================================================================================

// Conecta mostrando "Conectando…". true se conectou (e grava a rede).
bool conectarRede(const char* ssid, const char* senha) {
    mensagem(ssid, idioma::tr(idioma::T::Conectando));
    wifi::conectar(ssid, senha);
    while (wifi::estado() == wifi::Estado::Conectando) {
        sistema::tick();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {}
    }
    if (wifi::estado() != wifi::Estado::Conectado) {
        aviso(popup::Categoria::Erro, idioma::tr(idioma::T::NaoConectou),
              senha && *senha ? idioma::tr(idioma::T::ConfiraSenhaWifi) : ssid);
        return false;
    }
    wifi::salvarRede(ssid, senha ? senha : "");
    return true;
}

// Pede a senha da rede (o último caractere fica visível por 2 s, como no setup) e conecta.
// true se conectou.
bool conectarEscolhida(const wifi::Rede& n) {
    if (n.aberta) return conectarRede(n.ssid, nullptr);
    char senha[65] = "";
    const bool enviar = pedirTexto(n.ssid, idioma::tr(idioma::T::Senha), senha, 63, true);
    if (g_sair) return false;
    const bool ok = enviar && conectarRede(n.ssid, senha);
    memset(senha, 0, sizeof(senha));
    return ok;
}

// Wi-Fi (protótipo de 2026-12-20): a chave e, com ele ligado, as redes disponíveis na mesma
// tela. As redes salvas ficam só para o sistema (conectar sozinho), sem aparecer aqui.
void itemWifi(const char* tit) {
    Rolagem r;
    config::Aparelho& a = config::aparelho();
    bool buscando = false;
    char naTela[33] = "";  // a rede que aparece como Conectada
    auto emUso = [] { const char* s = wifi::conectadaEm(); return s ? s : ""; };
    if (a.wifiLigado) { wifi::iniciarBusca(); buscando = true; }
    constexpr int PRIMEIRA_REDE = 2;  // 0 = a chave, 1 = "Redes disponíveis"
    auto montar = [&] {
        novaLista();
        add("Wi-Fi", "", a.wifiLigado).icone = cf_wifi;
        if (!a.wifiLigado) return;
        secao(L("Redes disponíveis", "Available networks", "Redes disponibles"));
        strlcpy(naTela, emUso(), sizeof(naTela));
        for (int i = 0; i < wifi::quantidadeRedes(); i++) {
            const wifi::Rede& n = wifi::rede(i);
            Linha& l = add(n.ssid, naTela[0] && !strcmp(naTela, n.ssid) ? L("Conectada", "Connected", "Conectada") : "");
            l.atalho = false;
            // Força do sinal: 3 barras a partir de -60 dBm, 2 a partir de -75, senão 1.
            l.icone = n.rssi >= -60 ? wf_sinal3 : n.rssi >= -75 ? wf_sinal2 : wf_sinal1;
        }
        Linha* st = nullptr;
        if (buscando) st = &add(idioma::tr(idioma::T::BuscandoRedes));
        else if (g_n == PRIMEIRA_REDE) st = &add(L("Nenhuma rede encontrada", "No networks found", "No se encontraron redes"));
        if (st) st->status = true;
    };
    montar();
    for (;;) {
        int e = lista(tit, r, false, [&] {
            if (wifi::buscando()) { buscando = true; return false; }  // também a busca que o sistema faz sozinho
            if (!buscando && !strcmp(naTela, emUso())) return false;
            buscando = false;
            montar();
            return a.wifiLigado;
        });
        if (e < 0) return;
        if (e == 0) {
            a.wifiLigado = !a.wifiLigado;
            config::salvar();
            if (a.wifiLigado) { wifi::conectarSalvas(); wifi::iniciarBusca(); buscando = true; }
            else { wifi::desligar(); buscando = false; }
        } else if (e - PRIMEIRA_REDE < wifi::quantidadeRedes()) {
            const wifi::Rede n = wifi::rede(e - PRIMEIRA_REDE);
            conectarEscolhida(n);
            if (g_sair) return;
        }
        montar();
    }
}

// ==========================================================================================
// 9.3 Personalizar (protótipos de 2026-12-20): Tela de fundo, Cores, Brilho, Tela de
// bloqueio e Modo desenvolvedor
// ==========================================================================================

uint16_t rgb565(uint32_t rgb) {
    return (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}

// As 18 cores sólidas do protótipo (6 x 3).
constexpr const auto& CORES = cor::PALETA;

// Tela escura atrás de um painel: cada canal a 60% (a tela de trás escurecida 40%).
void escurecerTela(int x, int y, int w, int h) {
    auto& t = hal::tela();
    constexpr int FAIXA = 8;
    uint16_t* buf = (uint16_t*)malloc(w * FAIXA * 2);
    if (!buf) return;
    for (int yy = y; yy < y + h; yy += FAIXA) {
        const int hh = (y + h - yy) < FAIXA ? (y + h - yy) : FAIXA;
        t.readRect(x, yy, w, hh, buf);  // swap565
        for (int i = 0; i < w * hh; i++) {
            const uint16_t v = (buf[i] >> 8) | (buf[i] << 8);
            const uint16_t r = ((v >> 11) * 3) / 5, g = (((v >> 5) & 63) * 3) / 5, b = ((v & 31) * 3) / 5;
            const uint16_t o = (r << 11) | (g << 5) | b;
            buf[i] = (o >> 8) | (o << 8);
        }
        t.pushImage(x, yy, w, hh, (const lgfx::swap565_t*)buf);
    }
    free(buf);
}

// --- Converter uma imagem do SD num wallpaper .raw -----------------------------------------

// Largura e altura pelo cabeçalho do arquivo (PNG, JPEG ou BMP).
bool tamanhoImagem(const char* caminho, int& w, int& h) {
    File f = app_pastas::disco(caminho).open(app_pastas::caminhoNoDisco(caminho), FILE_READ);
    if (!f) return false;
    uint8_t c[26];
    bool ok = false;
    if (f.read(c, 26) == 26) {
        if (c[0] == 0x89 && c[1] == 'P' && c[2] == 'N' && c[3] == 'G') {
            w = (c[16] << 24) | (c[17] << 16) | (c[18] << 8) | c[19];
            h = (c[20] << 24) | (c[21] << 16) | (c[22] << 8) | c[23];
            ok = true;
        } else if (c[0] == 'B' && c[1] == 'M') {
            w = (int32_t)(c[18] | (c[19] << 8) | (c[20] << 16) | (c[21] << 24));
            h = (int32_t)(c[22] | (c[23] << 8) | (c[24] << 16) | (c[25] << 24));
            if (h < 0) h = -h;
            ok = true;
        } else if (c[0] == 0xFF && c[1] == 0xD8) {
            // Anda pelos marcadores até o SOF (início do quadro), que tem o tamanho.
            uint32_t pos = 2;
            for (int k = 0; k < 64 && !ok; k++) {
                uint8_t m[9];
                f.seek(pos);
                if (f.read(m, 4) != 4 || m[0] != 0xFF) break;
                const uint8_t tipo = m[1];
                const uint16_t len = (m[2] << 8) | m[3];
                if (tipo >= 0xC0 && tipo <= 0xC3) {
                    if (f.read(m, 5) != 5) break;
                    h = (m[1] << 8) | m[2];
                    w = (m[3] << 8) | m[4];
                    ok = true;
                }
                pos += 2 + len;
            }
        }
    }
    f.close();
    return ok && w > 0 && h > 0 && w <= 8192 && h <= 8192;
}

// Desenha a imagem cobrindo a tela inteira (corta as sobras, sem distorcer) e guarda o que
// ficou na tela em 'destino', em faixas: a tela devolve os pixels (seção 5, "Pop-up"), então
// não precisa de framebuffer. true se deu certo.
bool converterImagem(const char* origem, const char* destino) {
    int w = 0, h = 0;
    if (!tamanhoImagem(origem, w, h)) return false;
    const float s = fmaxf(240.0f / w, 135.0f / h);
    auto& t = hal::tela();
    t.fillScreen(0x0000);
    const char* ext = strrchr(origem, '.');
    bool ok = false;
    const uint32_t t0 = millis();
    if (ext && !strcasecmp(ext, ".png")) ok = t.drawPngFile(app_pastas::disco(origem), app_pastas::caminhoNoDisco(origem), 0, 0, 240, 135, 0, 0, s, s, lgfx::datum_t::middle_center);
    else if (ext && !strcasecmp(ext, ".bmp")) ok = t.drawBmpFile(app_pastas::disco(origem), app_pastas::caminhoNoDisco(origem), 0, 0, 240, 135, 0, 0, s, s, lgfx::datum_t::middle_center);
    else ok = t.drawJpgFile(app_pastas::disco(origem), app_pastas::caminhoNoDisco(origem), 0, 0, 240, 135, 0, 0, s, s, lgfx::datum_t::middle_center);
    t.releasePngMemory();  // a biblioteca guarda ~44 KB para o próximo PNG (2026-12-23)
    Serial.printf("[fundo] %dx%d escala %.3f: %s em %lu ms\n", w, h, s, ok ? "ok" : "FALHOU", millis() - t0);
    if (!ok) return false;
    char tmp[80];
    snprintf(tmp, sizeof(tmp), "%s.part", destino);
    constexpr int FAIXA = 8;
    uint16_t* buf = (uint16_t*)malloc(240 * FAIXA * 2);
    fs::FS& fsd = drives::de(destino);  // a imagem própria fica no C: (core/drives.h)
    File f = fsd.open(tmp, FILE_WRITE);
    ok = buf && f;
    for (int y = 0; ok && y < 135; y += FAIXA) {
        const int hh = 135 - y < FAIXA ? 135 - y : FAIXA;
        t.readRect(0, y, 240, hh, buf);  // swap565 = a ordem do .raw
        ok = f.write((const uint8_t*)buf, 240 * hh * 2) == (size_t)(240 * hh * 2);
    }
    if (f) f.close();
    free(buf);
    if (ok) {
        if (drives::existe(destino)) fsd.remove(destino);
        ok = fsd.rename(tmp, destino);
    }
    if (!ok) fsd.remove(tmp);
    return ok;
}

// --- Escolha a cor (protótipo de 2026-12-20, com a matiz a mais) ----------------------------

void hsvParaRgb(int h, int s, int v, uint8_t& r, uint8_t& g, uint8_t& b) {
    h %= 360;
    const int reg = h / 60, f = (h % 60) * 255 / 60;
    const int p = v * (255 - s) / 255, q = v * (255 - s * f / 255) / 255, t = v * (255 - s * (255 - f) / 255) / 255;
    switch (reg) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
}

void rgbParaHsv(uint8_t r, uint8_t g, uint8_t b, int& h, int& s, int& v) {
    const int mx = max(r, max(g, b)), mn = min(r, min(g, b)), d = mx - mn;
    v = mx;
    s = mx ? d * 255 / mx : 0;
    if (!d) { h = 0; return; }
    if (mx == r) h = (60 * (g - b) / d + 360) % 360;
    else if (mx == g) h = 60 * (b - r) / d + 120;
    else h = 60 * (r - g) / d + 240;
}

// Devolve a cor escolhida (RGB565) ou -1 com Esc.
int32_t escolhaDaCor(uint16_t inicial) {
    constexpr int PREV_X = 10, PREV_Y = 37, PREV_W = 110, PREV_H = 65;
    constexpr int HEX_X = 144, HEX_Y = 40, HEX_W = 84, HEX_H = 18;
    constexpr int TRILHO_X = 144, TRILHO_W = 84, MATIZ_CY = 72, BRILHO_CY = 92;
    constexpr int LINHA2_Y = 109, BOTAO_Y = 116, BOTAO_FIM = 230;
    uint8_t r = ((inicial >> 11) & 31) * 255 / 31, g = ((inicial >> 5) & 63) * 255 / 63, b = (inicial & 31) * 255 / 31;
    int H, S, V;
    rgbParaHsv(r, g, b, H, S, V);
    char hex[7];
    snprintf(hex, sizeof(hex), "%02X%02X%02X", r, g, b);
    int nHex = 6;
    enum Foco { Hex, Matiz, Brilho, Botao, Nada } foco = Hex;  // Nada: na faixa da janela
    bool digitando = false;  // o código: Enter começa a digitar
    const char* const nomeEscolher = L("Escolher", "Choose", "Elegir");
    atalho::Marca marca;
    atalho::escolher(&nomeEscolher, 1, &marca);
    Foco voltarPara = Hex;
    Zona jz = Zona::Lista;
    auto& tl = hal::tela();
    auto cor24 = [&] { hsvParaRgb(H, S, V, r, g, b); };
    auto c565 = [&] { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); };
    auto desenharPrevia = [&] {
        tl.fillRect(PREV_X, PREV_Y, PREV_W, PREV_H, c565());
        tl.drawRect(PREV_X, PREV_Y, PREV_W, PREV_H, corLinha());
    };
    auto desenharHex = [&] {
        tl.fillRect(HEX_X, HEX_Y, HEX_W, HEX_H, corFundo());
        char t[8];
        snprintf(t, sizeof(t), "#%.*s", nHex, hex);
        texto::Caixa c = texto::desenhar(fundoTela(), Fonte::R12, t, HEX_X + 5, HEX_Y + 3, corTexto());
        tl.drawRect(HEX_X, HEX_Y, HEX_W, HEX_H, corDestaque());  // depois do texto, que passa da borda de baixo
        if (digitando) tl.drawFastVLine(c.x + c.w + 1, HEX_Y + 4, 10, corTexto());  // cursor
        alvo::caixa(HEX_X, HEX_Y, HEX_W, HEX_H, digitando);
    };
    auto desenharTrilho = [&](int cy, bool matiz) {
        tl.fillRect(TRILHO_X - 5, cy - 5, TRILHO_W + 10, 11, corFundo());
        uint8_t rr, gg, bb;
        for (int i = 0; i < TRILHO_W; i++) {
            if (matiz) hsvParaRgb(i * 359 / (TRILHO_W - 1), 255, 255, rr, gg, bb);
            else hsvParaRgb(H, S, 255 - i * 255 / (TRILHO_W - 1), rr, gg, bb);  // da cor ao preto
            tl.drawFastVLine(TRILHO_X + i, cy - 2, 4, ((rr & 0xF8) << 8) | ((gg & 0xFC) << 3) | (bb >> 3));
        }
        const int k = matiz ? H * (TRILHO_W - 1) / 359 : (255 - V) * (TRILHO_W - 1) / 255;
        tl.fillCircle(TRILHO_X + k, cy, 4, corDestaque());
        tl.drawCircle(TRILHO_X + k, cy, 4, 0xFFFF);
        alvo::valor(TRILHO_X, cy - 9, TRILHO_W, 18, k * 100 / (TRILHO_W - 1));
    };
    auto desenharBotao = [&] {
        tl.fillRect(150, LINHA2_Y + 1, 90, 135 - LINHA2_Y - 1, corFundo());
        texto::Caixa c = texto::desenhar(fundoTela(), Fonte::M12, nomeEscolher, BOTAO_FIM, BOTAO_Y,
                                         corDestaque(), Alinha::Direita);
        atalho::sublinhar(Fonte::M12, nomeEscolher, marca.pos, c.x, BOTAO_Y, corDestaque());
        if (foco == Botao) seletor::desenhar(c.x, BOTAO_Y, Fonte::M12, true, corFundo());
    };
    auto desenharSeletores = [&] {
        seletor::desenharEm(HEX_X - 2, HEX_Y + HEX_H / 2, foco == Hex, corFundo());
        seletor::desenharEm(TRILHO_X - 4, MATIZ_CY, foco == Matiz, corFundo());
        seletor::desenharEm(TRILHO_X - 4, BRILHO_CY, foco == Brilho, corFundo());
    };
    auto tudo = [&] {
        limparTela();
        auto& t = hal::tela();
        t.fillRect(0, CAB_Y, SEP_X, LINHA_Y - CAB_Y, corFundo());
        texto::desenhar(fundoTela(), Fonte::R12, L("Escolha a cor", "Choose the color", "Elige el color"), CAMINHO_X, CAB_Y, corTexto());
        t.drawFastHLine(0, LINHA_Y, SEP_X, corLinha());
        desenharPrevia();
        desenharHex();
        desenharTrilho(MATIZ_CY, true);
        desenharTrilho(BRILHO_CY, false);
        t.drawFastHLine(0, LINHA2_Y, 240, corLinha());
        desenharBotao();
        desenharSeletores();
    };
    auto mudouCor = [&](bool deHex) {
        if (!deHex) { cor24(); snprintf(hex, sizeof(hex), "%02X%02X%02X", r, g, b); nHex = 6; }
        desenharPrevia();
        desenharHex();
        desenharTrilho(MATIZ_CY, true);
        desenharTrilho(BRILHO_CY, false);
        desenharSeletores();
    };
    tudo();
    int32_t res = -1;
    for (;;) {
        teclado::Evento ev;
        // Digitando o código, as letras são dele (as setas pedem o Fn).
        if (digitando) g_digitando++;
        const bool ok = esperar(ev);
        if (digitando) g_digitando--;
        if (!ok) break;
        const Tecla t = ev.tecla;
        const Foco antes = foco;
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, tudo);
            if (rj == RJanela::Sair) break;
            if (rj == RJanela::Tela) {
                foco = t == Tecla::Tab ? Hex : voltarPara;
                desenharHex(); desenharBotao(); desenharSeletores();
            }
            continue;
        }
        auto paraJanela = [&] {
            voltarPara = foco;
            foco = Nada;
            digitando = false;
            desenharHex(); desenharBotao(); desenharSeletores();
            janelaEntrar(jz);
        };
        if (!digitando && porLetra(&marca, 1, ev) == 0) { res = c565(); break; }
        if (ev.ehEsc()) {
            if (!digitando) break;
            digitando = false;
            if (nHex < 6) { snprintf(hex, sizeof(hex), "%02X%02X%02X", r, g, b); nHex = 6; }
            desenharHex();
            continue;
        }
        if (foco == Hex && !digitando) {
            if (t == Tecla::Enter) { digitando = true; desenharHex(); continue; }
            if (t == Tecla::Del) break;
            if (t == Tecla::Caractere || t == Tecla::Espaco) continue;
        }
        if (t == Tecla::Tab) {
            if (foco == Botao) { paraJanela(); continue; }
            foco = (Foco)(foco + 1);
        } else if (foco == Hex && t == Tecla::Cima) {
            paraJanela();
            continue;
        } else if (foco == Hex) {
            if (t == Tecla::Caractere && isxdigit((unsigned char)ev.c) && nHex < 6) {
                hex[nHex++] = (char)toupper(ev.c);
                hex[nHex] = 0;
                if (nHex == 6) {
                    const uint32_t v = strtoul(hex, nullptr, 16);
                    r = v >> 16; g = (v >> 8) & 255; b = v & 255;
                    rgbParaHsv(r, g, b, H, S, V);
                    mudouCor(true);
                } else desenharHex();
            } else if (t == Tecla::Del) {
                if (nHex > 0) hex[--nHex] = 0;
                desenharHex();
            } else if (t == Tecla::Enter || t == Tecla::Baixo) {
                if (nHex < 6) { snprintf(hex, sizeof(hex), "%02X%02X%02X", r, g, b); nHex = 6; }
                foco = t == Tecla::Enter ? Botao : Matiz;
            } else if (t == Tecla::Direita) foco = Matiz;
        } else if (foco == Matiz || foco == Brilho) {
            if (voltar(ev)) break;
            if (t == Tecla::Cima) foco = foco == Matiz ? Hex : Matiz;
            else if (t == Tecla::Baixo) foco = foco == Matiz ? Brilho : Botao;
            else if (t == Tecla::Esquerda || t == Tecla::Direita) {
                const int d = t == Tecla::Direita ? 1 : -1;
                if (foco == Matiz) H = (H + d * 6 + 360) % 360;
                else V = constrain(V - d * 12, 0, 255);  // → vai para o preto
                if (foco == Brilho && S == 0 && V == 0) { /* preto puro */ }
                mudouCor(false);
            } else if (t == Tecla::Enter) foco = Botao;
        } else {  // Botao
            if (voltar(ev)) break;
            if (t == Tecla::Enter) { res = c565(); break; }
            if (t == Tecla::Cima || t == Tecla::Esquerda) foco = Brilho;
        }
        if (foco != antes) { digitando = false; desenharHex(); desenharBotao(); desenharSeletores(); }
    }
    return res;
}

// --- Tela de fundo (área de trabalho ou bloqueio) -------------------------------------------

constexpr int MINI_X0 = 37, MINI_PASSO_X = 47, MINI_Y0 = 52, MINI_PASSO_Y = 31;
constexpr int COR_X0 = 37, COR_PASSO_X = 29, COR_Y0 = 48, COR_PASSO_Y = 22, COR_TAM = 12;
constexpr int TF_ESC_Y = 118;

// Painel ⋮ à direita (protótipo): Imagem e Cor sólida. Devolve 0, 1 ou -1.
int painelModo(bool cor) {
    constexpr int PX = 113;
    escurecerTela(0, CAB_Y, PX, 135 - CAB_Y);  // abaixo da barra, que continua se atualizando
    auto& t = hal::tela();
    int foco = cor ? 1 : 0;
    const char* const nm[2] = {L("Imagem", "Picture", "Imagen"), L("Cor sólida", "Solid color", "Color sólido")};
    atalho::Marca marcas[2];
    atalho::escolher(nm, 2, marcas);
    auto desenhar = [&] {
        t.fillRect(PX, CAB_Y, 240 - PX, 135 - CAB_Y, corFundo());
        alvo::painel(PX, CAB_Y, 240 - PX, 135 - CAB_Y, 239, 134);
        const uint8_t* ic[2] = {ps_imagem, ps_cores};
        for (int i = 0; i < 2; i++) {
            linha::desenhar(ic[i], nm[i], PX, CAB_Y + 6 + i * linha::PASSO, i == foco, corTexto(), corFundo(), marcas[i].pos);
        }
    };
    desenhar();
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev)) return -1;
        const int letra = atalho::achar(marcas, 2, ev);
        if (letra >= 0) return letra;
        if (voltar(ev) || ev.tecla == Tecla::Esquerda) return -1;
        if (ev.tecla == Tecla::Enter) return foco;
        if (ev.tecla == Tecla::Cima || ev.tecla == Tecla::Baixo || ev.tecla == Tecla::Tab) { foco ^= 1; desenhar(); }
    }
}

void telaFundo(const char* tit, bool bloqueio) {
    config::Conta& c = config::conta();
    int32_t& pref = bloqueio ? c.fundoBloqueio : c.fundoArea;
    bool modoCor = pref >= 0;
    // Foco: -1 = a linha do título (com o ⋮), 0.. = a grade, 100 = Escolher.
    // NADA: o foco está na faixa da janela (🔍, _ ou X; ver janelaTecla).
    constexpr int NADA = -5, TITULO = -1, ESCOLHER = 100;
    int foco = TITULO, voltarPara = TITULO;
    atalho::Marca marcas[2];  // a linha do título e o Escolher
    Zona jz = Zona::Lista;
    auto& t = hal::tela();
    // Imagens: o padrão, os papéis do cartão e, no fim, a imagem própria que não veio de um deles.
    struct Papeis { char id[fundo::MAX_PAPEIS][fundo::TAM_ID]; };
    const std::unique_ptr<Papeis> papeis(new (std::nothrow) Papeis);
    char* const meuPapel = bloqueio ? c.papelBloqueio : c.papelArea;
    int nPapeis = 0, topo = 0;  // topo: a primeira linha da grade na tela
    bool propria = false;
    auto listar = [&] {
        nPapeis = papeis ? fundo::listarPapeis(papeis->id, fundo::MAX_PAPEIS) : 0;
        propria = pref == fundo::PREF_PROPRIA;
        for (int i = 0; i < nPapeis; i++) propria = propria && strcmp(papeis->id[i], meuPapel);
    };
    listar();
    auto nGrade = [&] { return modoCor ? 18 : 1 + nPapeis + propria; };
    auto colunas = [&] { return modoCor ? 6 : 3; };
    auto atual = [&]() -> int {  // o item da grade que está valendo
        if (modoCor) { for (int i = 0; i < 18; i++) if (pref >= 0 && rgb565(CORES[i]) == pref) return i; return -1; }
        if (pref >= 0) return -1;
        if (pref == fundo::PREF_PROPRIA && propria) return 1 + nPapeis;
        const int s = pref == config::COR_PADRAO ? bloqueio : fundo::imagemDaPref(pref);
        for (int i = 0; i < nPapeis; i++)
            if (pref == fundo::PREF_PROPRIA ? !strcmp(papeis->id[i], meuPapel) : fundo::numero(papeis->id[i]) == s) return 1 + i;
        return 0;
    };
    auto celula = [&](int i, int& x, int& y, int& w, int& h) {
        const int col = i % colunas(), lin = i / colunas();
        if (modoCor) { x = COR_X0 + col * COR_PASSO_X; y = COR_Y0 + lin * COR_PASSO_Y; w = h = COR_TAM; }
        else { x = MINI_X0 + col * MINI_PASSO_X; y = MINI_Y0 + (lin - topo) * MINI_PASSO_Y; w = fundo::MINI_L; h = fundo::MINI_A; }
    };
    auto desenharCelula = [&](int i) {
        if (!modoCor && (i / 3 < topo || i / 3 > topo + 1)) return;
        int x, y, w, h;
        celula(i, x, y, w, h);
        const bool emFoco = i == foco, valendo = i == atual();
        if (modoCor) {
            // O seletor fica antes da cor em foco.
            seletor::desenharEm(x, y + h / 2, emFoco, corFundo());
            t.fillRect(x - 2, y - 2, w + 4, h + 4, corFundo());
            t.fillRect(x, y, w, h, rgb565(CORES[i]));
            if (CORES[i] == 0xF2F2F2 || (escuro() && CORES[i] == 0)) t.drawRect(x, y, w, h, corLinha());
            if (valendo) t.drawRect(x - 2, y - 2, w + 4, h + 4, corTexto());
        } else {
            t.fillRect(x - 2, y - 2, w + 4, h + 4, corFundo());
            uint16_t mini[fundo::MINI_L * fundo::MINI_A];
            char caminho[64];
            Fundo f = fundo::areaDeTrabalhoPadrao();
            if (i) {
                if (i <= nPapeis) fundo::caminhoPapel(papeis->id[i - 1], caminho, sizeof(caminho));
                else fundo::caminhoProprio(config::idConta(), bloqueio, caminho, sizeof(caminho));
                f.caminhoSD = caminho;
            }
            fundo::miniatura(f, mini);
            t.pushImage(x, y, w, h, (const lgfx::swap565_t*)mini);
            // Em foco: contorno de 2 px na cor de destaque; a que vale: 1 px na cor do texto.
            if (emFoco) { t.drawRect(x - 2, y - 2, w + 4, h + 4, corDestaque()); t.drawRect(x - 1, y - 1, w + 2, h + 2, corDestaque()); }
            else if (valendo) t.drawRect(x - 1, y - 1, w + 2, h + 2, corTexto());
        }
        if (modoCor) alvo::item(x - 10, y - 5, COR_PASSO_X, COR_PASSO_Y, x + 6, y + 6);
        else alvo::item(x, y, w, h);
        if (emFoco) alvo::foco(x + w / 2, y + h / 2);
    };
    auto desenharTitulo = [&] {
        t.fillRect(0, TF_TIT_Y - 1, 240, 15, corFundo());
        const char* const nomes[2] = {modoCor ? L("Cor sólida", "Solid color", "Color sólido")
                                              : L("Imagem de fundo", "Background picture", "Imagen de fondo"),
                                      L("Escolher", "Choose", "Elegir")};
        atalho::escolher(nomes, 2, marcas);
        linha::desenhar(modoCor ? ps_cores : ps_imagem, nomes[0], 0, TF_TIT_Y, foco == TITULO, corTexto(), corFundo(),
                        marcas[0].pos);
        // ▼ de lista suspensa na ponta direita da linha (protótipo; Enter abre Imagem / Cor sólida).
        t.fillTriangle(227, TF_TIT_Y + 4, 233, TF_TIT_Y + 4, 230, TF_TIT_Y + 8, corTexto());
    };
    auto desenharEscolher = [&] {
        t.fillRect(0, TF_ESC_Y - 2, 240, 135 - TF_ESC_Y + 2, corFundo());
        linha::desenhar(ps_escolher, L("Escolher", "Choose", "Elegir"), 0, TF_ESC_Y, foco == ESCOLHER, corTexto(), corFundo(),
                        marcas[1].pos);
        // O padrão é o único que não sai.
        if (!modoCor && foco > 0 && foco < ESCOLHER) {
            texto::desenhar(Fundo::cor(corFundo()), Fonte::R12, L("Del: apagar", "Del: delete", "Supr: borrar"), 230, TF_ESC_Y,
                            corValor(), Alinha::Direita);
            alvo::tecla(160, TF_ESC_Y - 2, 72, 18, Tecla::Del);
        }
    };
    auto desenharGrade = [&] {
        if (!modoCor) {
            t.fillRect(0, MINI_Y0 - 2, 240, TF_ESC_Y - MINI_Y0, corFundo());
            const int linhas = (nGrade() + 2) / 3;  // mais embaixo ou em cima?
            if (topo > 0) t.fillTriangle(201, 64, 207, 64, 204, 60, corTexto());
            if (topo + 2 < linhas) t.fillTriangle(201, 94, 207, 94, 204, 98, corTexto());
        }
        for (int i = 0; i < nGrade(); i++) desenharCelula(i);
    };
    auto tudo = [&] {
        limparTela();
        titulo(tit);
        desenharTitulo();
        desenharGrade();
        desenharEscolher();
    };
    auto aplicar = [&](int32_t nova) {
        const int antes = atual();
        pref = nova;
        config::salvarConta();
        if (antes >= 0) desenharCelula(antes);
        if (atual() >= 0) desenharCelula(atual());
    };
    auto trocarFoco = [&](int novo) {
        const int velho = foco;
        foco = novo;
        if (velho == TITULO || novo == TITULO) desenharTitulo();
        const auto apagavel = [&](int f) { return !modoCor && f > 0 && f < ESCOLHER; };
        if (velho == ESCOLHER || novo == ESCOLHER || apagavel(velho) != apagavel(novo)) desenharEscolher();
        if (!modoCor && novo >= 0 && novo < ESCOLHER && (novo / 3 < topo || novo / 3 > topo + 1)) {
            topo = novo / 3 < topo ? novo / 3 : novo / 3 - 1;
            desenharGrade();
            return;
        }
        if (velho >= 0 && velho < ESCOLHER) desenharCelula(velho);
        if (novo >= 0 && novo < ESCOLHER) desenharCelula(novo);
    };
    auto apagar = [&] {
        if (popup::mostrar(popup::Categoria::Decisao, L("Apagar esta imagem?", "Delete this picture?", "¿Borrar esta imagen?"),
                           foco > nPapeis ? L("Ela sai do fundo de tela. O arquivo de onde veio continua onde está.",
                                              "It leaves the background. The original file stays where it is.",
                                              "Sale del fondo. El archivo original se queda donde está.")
                                          : L("Ela sai do aparelho, para todas as contas. Para ter de novo, baixe na Loja.",
                                              "It leaves the device, for every account. To get it back, use the Store.",
                                              "Sale del aparato, para todas las cuentas. Para recuperarla, usa la Tienda."),
                           true) == popup::Escolha::Sim) {
            if (foco > nPapeis) { fundo::usarPapel("alvorada", bloqueio); }
            else if (!fundo::apagarPapel(papeis->id[foco - 1]))
                aviso(popup::Categoria::Erro, L("Imagem", "Picture", "Imagen"),
                      L("Não foi possível apagar.", "It could not be deleted.", "No se pudo borrar."));
            listar();
            if (foco >= nGrade()) foco = nGrade() - 1;
            if (topo > foco / 3) topo = foco / 3;
        }
        if (!g_sair) tudo();
    };
    auto paraJanela = [&](Zona z) {  // o seletor da tela some e o foco vai para a faixa
        voltarPara = foco;
        trocarFoco(NADA);
        janelaEntrar(jz, z);
    };
    tudo();
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev)) return;
        Tecla k = ev.tecla;
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, tudo);
            if (rj == RJanela::Sair) return;
            if (rj == RJanela::Tela) trocarFoco(k == Tecla::Tab ? TITULO : voltarPara);
            continue;
        }
        if (k == Tecla::Del && !modoCor && foco > 0 && foco < ESCOLHER) {
            apagar();
            if (g_sair) return;
            continue;
        }
        if (voltar(ev)) return;
        const int letra = porLetra(marcas, 2, ev);
        if (letra >= 0) { k = Tecla::Enter; trocarFoco(letra ? ESCOLHER : TITULO); }
        const int n = nGrade(), cols = colunas();
        if (k == Tecla::Tab) {
            if (foco == ESCOLHER) paraJanela(Zona::Buscar);
            else trocarFoco(foco == TITULO ? 0 : ESCOLHER);
        } else if (foco == TITULO) {
            if (k == Tecla::Baixo) trocarFoco(0);
            else if (k == Tecla::Direita) paraJanela(Zona::Buscar);
            else if (k == Tecla::Cima) paraJanela(Zona::Minimizar);
            else if (k == Tecla::Enter) {
                const int m = painelModo(modoCor);
                if (m >= 0 && (m == 1) != modoCor) { modoCor = m == 1; topo = 0; }
                tudo();
            }
        } else if (foco == ESCOLHER) {
            if (k == Tecla::Cima) trocarFoco(n - 1 - (n - 1) % cols);
            else if (k == Tecla::Enter) {
                if (modoCor) {
                    const int32_t novaCor = escolhaDaCor(pref >= 0 ? (uint16_t)pref : corDestaque());
                    if (novaCor >= 0) { pref = novaCor; config::salvarConta(); }
                } else {
                    char origem[160], destino[80];
                    if (app_pastas::escolherImagem(origem, sizeof(origem))) {
                        fundo::caminhoProprio(config::idConta(), bloqueio, destino, sizeof(destino));
                        char pasta[64];
                        snprintf(pasta, sizeof(pasta), "/usuarios/%s/config", config::idConta());
                        arquivos::criarPastas(pasta);
                        if (converterImagem(origem, destino)) {
                            pref = fundo::PREF_PROPRIA;
                            meuPapel[0] = 0;
                            config::salvarConta();
                            listar();
                            barra::desenhar();
                            delay(1200);  // a imagem fica um pouco na tela
                        } else {
                            barra::desenhar();
                            aviso(popup::Categoria::Erro, L("Imagem", "Picture", "Imagen"),
                                  L("Não foi possível usar esta imagem.", "This picture could not be used.",
                                    "No se pudo usar esta imagen."));
                        }
                    }
                }
                if (g_sair) return;
                tudo();
            }
        } else {
            const int col = foco % cols;
            if (k == Tecla::Esquerda && foco > 0) trocarFoco(foco - 1);
            else if (k == Tecla::Direita && foco + 1 < n) trocarFoco(foco + 1);
            else if (k == Tecla::Cima) trocarFoco(foco >= cols ? foco - cols : TITULO);
            else if (k == Tecla::Baixo) trocarFoco(foco + cols < n ? foco + cols : ESCOLHER);
            else if (k == Tecla::Enter) {
                if (modoCor) aplicar((int32_t)rgb565(CORES[foco]));
                else if (foco <= nPapeis && foco != atual()) {
                    const int n0 = nGrade();
                    if (!fundo::usarPapel(foco ? papeis->id[foco - 1] : "alvorada", bloqueio))
                        aviso(popup::Categoria::Erro, L("Imagem", "Picture", "Imagen"),
                              L("Sem espaço na memória interna.", "The internal storage is full.", "Sin espacio en la memoria interna."));
                    if (g_sair) return;
                    listar();
                    if (nGrade() != n0) tudo();
                    else { desenharGrade(); }
                }
            }
            (void)col;
        }
        if (g_sair) return;
    }
}

// Ligar o modo desenvolvedor (só administrador; a opção nem aparece para as outras contas):
// pop-up de risco com o Ok liberado só depois de 10 s. Desligar não pergunta nada.
void alternarDesenvolvedor() {
    config::Aparelho& a = config::aparelho();
    if (!eu().admin) return;
    if (!a.modoDesenvolvedor &&
        popup::mostrarComEspera(L("Modo desenvolvedor", "Developer mode", "Modo desarrollador"),
                                L("Isso pode danificar o sistema. Ao continuar, você concorda com os riscos.",
                                  "This may damage the system. By continuing, you accept the risks.",
                                  "Esto puede dañar el sistema. Al continuar, aceptas los riesgos."),
                                10) != popup::Escolha::Ok)
        return;
    a.modoDesenvolvedor = !a.modoDesenvolvedor;
    config::salvar();
}

// Cores (protótipo de 2026-12-21): Tema escuro e a cor em destaque, que vale para a barra
// superior, o seletor, as chaves, as caixas de texto e os botões (seletor::cor()).
void itemCores(const char* tit) {
    config::Conta& c = config::conta();
    constexpr int TEMA_Y = 34, DEST_Y = 50, GRADE_Y0 = 70, GRADE_PASSO_Y = 18, ESC_Y = 121;
    constexpr int NADA = -5, TEMA = -1, ESCOLHER = 100;
    int foco = TEMA, voltarPara = TEMA;
    const char* const nomes[2] = {L("Tema escuro", "Dark theme", "Tema oscuro"), L("Escolher", "Choose", "Elegir")};
    atalho::Marca marcas[2];
    atalho::escolher(nomes, 2, marcas);
    Zona jz = Zona::Lista;
    auto& t = hal::tela();
    auto atual = [&]() -> int {
        for (int i = 0; i < 18; i++) if (rgb565(CORES[i]) == c.corBarra) return i;
        return -1;
    };
    auto desenharCelula = [&](int i) {
        const int x = COR_X0 + (i % 6) * COR_PASSO_X, y = GRADE_Y0 + (i / 6) * GRADE_PASSO_Y;
        seletor::desenharEm(x, y + COR_TAM / 2, i == foco, corFundo());
        t.fillRect(x - 2, y - 2, COR_TAM + 4, COR_TAM + 4, corFundo());
        t.fillRect(x, y, COR_TAM, COR_TAM, rgb565(CORES[i]));
        if (CORES[i] == 0xF2F2F2 || (escuro() && CORES[i] == 0)) t.drawRect(x, y, COR_TAM, COR_TAM, corLinha());
        if (i == atual()) t.drawRect(x - 2, y - 2, COR_TAM + 4, COR_TAM + 4, corTexto());
        alvo::item(x - 10, y - 3, COR_PASSO_X, GRADE_PASSO_Y, x + 6, y + 6);
        if (i == foco) alvo::foco(x + 6, y + 6);
    };
    auto desenharTema = [&] {
        t.fillRect(0, TEMA_Y - 1, 240, 15, corFundo());
        linha::desenhar(ps_contraste, nomes[0], 0, TEMA_Y, foco == TEMA, corTexto(), corFundo(), marcas[0].pos);
        desenharChave(TEMA_Y + 7, c.temaEscuro);
    };
    auto desenharEscolher = [&] {
        t.fillRect(0, ESC_Y - 2, 240, 135 - ESC_Y + 2, corFundo());
        linha::desenhar(ps_escolher, nomes[1], 0, ESC_Y, foco == ESCOLHER, corTexto(), corFundo(), marcas[1].pos);
    };
    auto tudo = [&] {
        limparTela();
        titulo(tit);
        desenharTema();
        linha::desenhar(ps_cores, L("Cor em destaque", "Accent color", "Color de acento"), 0, DEST_Y, false, corTexto(), corFundo());
        for (int i = 0; i < 18; i++) desenharCelula(i);
        desenharEscolher();
    };
    // A cor nova muda a barra, as chaves e o seletor: a tela inteira é redesenhada.
    auto aplicar = [&](uint16_t nova) {
        c.corBarra = nova;
        config::salvarConta();
        barra::desenhar();
        tudo();
    };
    auto trocarFoco = [&](int novo) {
        const int velho = foco;
        foco = novo;
        if (velho == TEMA || novo == TEMA) desenharTema();
        if (velho == ESCOLHER || novo == ESCOLHER) desenharEscolher();
        if (velho >= 0 && velho < ESCOLHER) desenharCelula(velho);
        if (novo >= 0 && novo < ESCOLHER) desenharCelula(novo);
    };
    auto paraJanela = [&](Zona z) {
        voltarPara = foco;
        trocarFoco(NADA);
        janelaEntrar(jz, z);
    };
    tudo();
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev)) return;
        Tecla k = ev.tecla;
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, tudo);
            if (rj == RJanela::Sair) return;
            if (rj == RJanela::Tela) trocarFoco(k == Tecla::Tab ? TEMA : voltarPara);
            continue;
        }
        if (voltar(ev)) return;
        const int letra = porLetra(marcas, 2, ev);
        if (letra >= 0) { k = Tecla::Enter; trocarFoco(letra ? ESCOLHER : TEMA); }
        if (k == Tecla::Tab) {
            if (foco == ESCOLHER) paraJanela(Zona::Buscar);
            else trocarFoco(foco == TEMA ? 0 : ESCOLHER);
        } else if (foco == TEMA) {
            if (k == Tecla::Baixo) trocarFoco(0);
            else if (k == Tecla::Direita) paraJanela(Zona::Buscar);
            else if (k == Tecla::Cima) paraJanela(Zona::Minimizar);
            else if (k == Tecla::Enter) {
                c.temaEscuro = !c.temaEscuro;
                config::salvarConta();
                tudo();
            }
        } else if (foco == ESCOLHER) {
            if (k == Tecla::Cima) trocarFoco(12);
            else if (k == Tecla::Enter) {
                const int32_t nova = escolhaDaCor(c.corBarra);
                if (g_sair) return;
                if (nova >= 0) aplicar((uint16_t)nova);
                else tudo();
            }
        } else {
            if (k == Tecla::Esquerda && foco > 0) trocarFoco(foco - 1);
            else if (k == Tecla::Direita && foco < 17) trocarFoco(foco + 1);
            else if (k == Tecla::Cima) trocarFoco(foco >= 6 ? foco - 6 : TEMA);
            else if (k == Tecla::Baixo) trocarFoco(foco + 6 < 18 ? foco + 6 : ESCOLHER);
            else if (k == Tecla::Enter) aplicar(rgb565(CORES[foco]));
        }
        if (g_sair) return;
    }
}

void itemPersonalizar(const char* tit) {
    Rolagem r;
    config::Aparelho& a = config::aparelho();
    for (;;) {
        const char* fundoT = L("Tela de fundo", "Background", "Fondo de pantalla");
        const char* cores = L("Cores", "Colors", "Colores");
        const char* brilho = L("Brilho", "Brightness", "Brillo");
        const char* bloq = L("Tela de bloqueio", "Lock screen", "Pantalla de bloqueo");
        const char* dev = L("Modo desenvolvedor", "Developer mode", "Modo desarrollador");
        novaLista();
        add(fundoT).icone = ps_imagem;
        add(cores).icone = ps_cores;
        add(brilho).icone = ps_brilho;
        add(bloq).icone = ps_bloqueio;
        if (eu().admin) add(dev, "", a.modoDesenvolvedor).icone = ps_dev;  // só administrador (9.13)
        int e = lista(tit, r);
        if (e < 0) return;
        switch (e) {
            case 0: telaFundo(fundoT, false); break;
            case 1: itemCores(cores); break;
            case 2: barraValor(brilho, a.brilho, 10, [](uint8_t v) { sistema::definirBrilho(v * 255 / 100); }, ps_brilho); break;
            case 3: telaFundo(bloq, true); break;
            case 4: alternarDesenvolvedor(); break;
        }
        if (g_sair) return;
    }
}

// ==========================================================================================
// Bateria (2026-12-20): a carga, a porcentagem na barra e a saúde da bateria (9.12)
// ==========================================================================================

// ==========================================================================================
// Bateria (2026-12-21): a carga, o tempo na bateria, o gráfico da carga, a previsão e o
// consumo de cada parte e de cada app (core/bateria). A tela é mais alta que a tela do
// aparelho: o conteúdo rola por paradas (topo, gráfico, previsão e cada opção).
// ==========================================================================================

uint16_t misturar565(uint16_t a, uint16_t b, int alfa) {  // alfa 0..255 de 'a' sobre 'b'
    const int ra = (a >> 11) & 31, ga = (a >> 5) & 63, ba = a & 31;
    const int rb = (b >> 11) & 31, gb = (b >> 5) & 63, bb = b & 31;
    const int r = (ra * alfa + rb * (255 - alfa)) / 255, g = (ga * alfa + gb * (255 - alfa)) / 255,
              bl = (ba * alfa + bb * (255 - alfa)) / 255;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

// "9h57min", "57min".
void formatarDuracao(uint32_t s, char* out, size_t tam) {
    const uint32_t h = s / 3600, m = (s % 3600) / 60;
    if (h) snprintf(out, tam, "%luh%02lumin", (unsigned long)h, (unsigned long)m);
    else snprintf(out, tam, "%lumin", (unsigned long)m);
}

// A hora de uma amostra ("16h42"). Sem hora acertada, quanto tempo ligado antes ou depois
// de agora ("-2h10", "+35min").
void formatarMomento(uint32_t epoca, int32_t relativo, char* out, size_t tam) {
    if (epoca) {
        time_t t = epoca;
        struct tm tm;
        localtime_r(&t, &tm);
        int h = tm.tm_hour;
        if (!config::aparelho().formato24h) { h %= 12; if (!h) h = 12; }
        snprintf(out, tam, "%dh%02d", h, tm.tm_min);
        return;
    }
    if (relativo == 0) { strlcpy(out, L("Agora", "Now", "Ahora"), tam); return; }
    const uint32_t a = relativo < 0 ? -relativo : relativo;
    const uint32_t h = a / 3600, m = (a % 3600) / 60;
    if (h) snprintf(out, tam, "%c%luh%02lu", relativo < 0 ? '-' : '+', (unsigned long)h, (unsigned long)m);
    else snprintf(out, tam, "%c%lumin", relativo < 0 ? '-' : '+', (unsigned long)m);
}

// Porcentagem com 3 algarismos ("88,8%", "6,06%"), com a vírgula no português e no espanhol.
void formatarPorcento(float v, char* out, size_t tam) {
    if (v >= 99.95f) snprintf(out, tam, "100%%");
    else if (v >= 10) snprintf(out, tam, "%.1f%%", v);
    else snprintf(out, tam, "%.2f%%", v);
    if (idioma::atual() != idioma::Lingua::En)
        for (char* p = out; *p; p++) if (*p == '.') *p = ',';
}

// Texto quebrado por palavra em linhas de 'largura'. Devolve quantas linhas desenhou.
int desenharQuebrado(const Fundo& fd, Fonte f, const char* txt, int x, int y, int largura, int passo,
                     uint16_t cor, bool desenhar = true) {
    char linha[96] = "";
    int n = 0;
    const char* p = txt;
    while (*p) {
        const char* fim = strchr(p, ' ');
        const size_t len = fim ? (size_t)(fim - p) : strlen(p);
        char tenta[96];
        snprintf(tenta, sizeof(tenta), "%s%s%.*s", linha, linha[0] ? " " : "", (int)len, p);
        if (linha[0] && texto::largura(f, tenta) > largura) {
            if (desenhar) texto::desenhar(fd, f, linha, x, y + n * passo, cor);
            n++;
            snprintf(linha, sizeof(linha), "%.*s", (int)len, p);
        } else strlcpy(linha, tenta, sizeof(linha));
        p += len;
        while (*p == ' ') p++;
    }
    if (linha[0]) { if (desenhar) texto::desenhar(fd, f, linha, x, y + n * passo, cor); n++; }
    return n;
}

void linhaPontilhadaH(int x0, int x1, int y, uint16_t cor) {
    for (int x = x0; x <= x1; x += 3) hal::tela().drawPixel(x, y, cor);
}
void linhaPontilhadaV(int x, int y0, int y1, uint16_t cor) {
    for (int y = y0; y <= y1; y += 3) hal::tela().drawPixel(x, y, cor);
}

// Um rótulo de hora no alto de um gráfico, sem encostar no anterior. 'x' é o centro (ou a
// borda, para o primeiro e o último). Devolve false se não coube.
struct Rotulos {
    int ocupadoAte = -1000;
    int limite = 240;
    bool por(const Fundo& fd, const char* s, int x, int y, Alinha a, const uint8_t* icone = nullptr) {
        const int w = texto::largura(Fonte::R12, s) + (icone ? 12 : 0);
        int x0 = a == Alinha::Esquerda ? x : a == Alinha::Direita ? x - w : x - w / 2;
        if (x0 < 4) x0 = 4;
        if (x0 + w > limite) x0 = limite - w;
        if (x0 < ocupadoAte + 6) return false;
        int xt = x0;
        if (icone) { icone_alfa::mascara(icone, 10, 10, x0, y + 2, corTexto(), fd.corSolida); xt += 12; }
        texto::desenhar(fd, Fonte::R12, s, xt, y, corValor());
        ocupadoAte = x0 + w;
        return true;
    }
};

// Consumo da bateria: as partes do aparelho e os apps, com a barra na cor de destaque.
void telaConsumo(const char* tit) {
    struct Item { const char* nome; const char* id; const uint8_t* icone; float pct; };
    Item partes[bateria::N_PARTES];
    Item lapps[16];
    int np = 0, na = 0;
    const float total = bateria::consumoTotal();
    if (total > 0) {
        const struct { bateria::Parte p; const char* nome; const uint8_t* icone; } P[] = {
            {bateria::Tela, L("Tela", "Screen", "Pantalla"), ps_brilho},
            {bateria::WiFi, "Wi-Fi", cf_wifi},
            {bateria::Bluetooth, "Bluetooth", cf_bluetooth},
            {bateria::Processador, L("Processador", "Processor", "Procesador"), bt_aparelho},
        };
        for (const auto& q : P) {
            const float v = bateria::consumoParte(q.p) * 100.0f / total;
            if (v >= 0.005f) partes[np++] = {q.nome, nullptr, q.icone, v};
        }
        for (int i = 0; i < bateria::appsComConsumo() && na < 16; i++) {
            const float v = bateria::consumoApp(i) * 100.0f / total;
            if (v < 0.005f) continue;
            const char* id = bateria::appId(i);
            const int k = apps::procurar(id);
            lapps[na++] = {k >= 0 ? apps::nome(k) : id, id, nullptr, v};
        }
        auto ordenar = [](Item* v, int n) {
            for (int i = 1; i < n; i++)
                for (int j = i; j > 0 && v[j].pct > v[j - 1].pct; j--) std::swap(v[j], v[j - 1]);
        };
        ordenar(partes, np);
        ordenar(lapps, na);
    }
    constexpr int Y0 = 34, SEC_H = 18, PARTE_H = 24, APP_H = 28, VIS_Y1 = 134;
    const int altura = np ? SEC_H + np * PARTE_H + (na ? SEC_H + na * APP_H : 0) : 40;
    const int maxOff = max(0, Y0 + altura - VIS_Y1);
    int off = 0;
    Zona jz = Zona::Lista;
    auto& t = hal::tela();
    auto conteudo = [&] {
        const Fundo fd = fundoTela();
        t.fillRect(0, LINHA_Y + 1, 240, 135 - LINHA_Y - 1, corFundo());
        t.setClipRect(0, LINHA_Y + 1, 240, 135 - LINHA_Y - 1);
        int y = Y0 - off;
        char pct[16];
        if (!np) {
            const char* msg = bateria::carregando()
                ? L("Na carga, o consumo não é contado.", "While charging, usage is not counted.",
                    "Mientras carga, el consumo no se cuenta.")
                : L("Ainda não há consumo desde a última carga completa.",
                    "No usage since the last full charge yet.",
                    "Aún no hay consumo desde la última carga completa.");
            desenharQuebrado(fd, Fonte::R12, msg, 10, y, 216, 14, corValor());
        } else {
            texto::desenhar(fd, Fonte::M12, L("Consumo do dispositivo", "Device usage", "Consumo del dispositivo"), 8, y, corTexto());
            y += SEC_H;
            for (int i = 0; i < np; i++, y += PARTE_H) {
                if (y > VIS_Y1 || y + PARTE_H < LINHA_Y) continue;
                const Item& it = partes[i];
                linha::desenhar(it.icone, it.nome, 0, y, false, corTexto(), corFundo());
                formatarPorcento(it.pct, pct, sizeof(pct));
                texto::desenhar(fd, Fonte::R12, pct, FIM_X, y, corValor(), Alinha::Direita);
                const int w = (int)(198 * it.pct / 100.0f + 0.5f);
                t.fillRoundRect(30, y + 16, 198, 3, 1, CINZA);
                if (w > 0) t.fillRoundRect(30, y + 16, max(w, 2), 3, 1, corDestaque());
            }
            if (na) {
                texto::desenhar(fd, Fonte::M12, L("Consumo por apps", "Usage by app", "Consumo por apps"), 8, y, corTexto());
                y += SEC_H;
                for (int i = 0; i < na; i++, y += APP_H) {
                    if (y > VIS_Y1 || y + APP_H < LINHA_Y) continue;
                    const Item& it = lapps[i];
                    const int cy = y + 12;
                    const uint8_t* g = icones_apps::lista(it.id);
                    const int k = apps::procurar(it.id);
                    if (g) icone_alfa::desenhar(g, 16, cy - 10, fd);
                    else t.fillRoundRect(16, cy - 10, 20, 20, 4, k >= 0 ? apps::app(k).cor : CINZA);
                    char nome[48];
                    formatarPorcento(it.pct, pct, sizeof(pct));
                    const int wp = texto::largura(Fonte::R12, pct);
                    cortar(Fonte::R12, it.nome, nome, sizeof(nome), FIM_X - wp - 8 - 46);
                    texto::desenhar(fd, Fonte::R12, nome, 46, cy - 10, corTexto());
                    texto::desenhar(fd, Fonte::R12, pct, FIM_X, cy - 10, corValor(), Alinha::Direita);
                    const int w = (int)(182 * it.pct / 100.0f + 0.5f);
                    t.fillRoundRect(46, cy + 5, 182, 3, 1, CINZA);
                    if (w > 0) t.fillRoundRect(46, cy + 5, max(w, 2), 3, 1, corDestaque());
                }
            }
        }
        t.clearClipRect();
    };
    auto tudo = [&] { limparTela(); titulo(tit); conteudo(); };
    tudo();
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev)) return;
        Tecla k = ev.tecla;
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, tudo);
            if (rj == RJanela::Sair) return;
            continue;
        }
        if (voltar(ev)) return;
        if (k == Tecla::Tab || (k == Tecla::Cima && off == 0)) { janelaEntrar(jz); continue; }
        if (k == Tecla::Cima) { off = max(0, off - PARTE_H); conteudo(); }
        else if (k == Tecla::Baixo && off < maxOff) { off = min(maxOff, off + PARTE_H); conteudo(); }
    }
}

void itemBateria(const char* tit) {
    using bateria::Amostra;
    config::Conta& c = config::conta();
    config::Aparelho& a = config::aparelho();
    // Medidas da tela inteira (y com a rolagem em 0; a parte que aparece é y 30 a 134).
    constexpr int CARGA_Y = 34, ATIVO_Y = 55, TEMPO_Y = 69, LEGENDA_Y = 92;
    constexpr int G1_ROT_Y = 124, G1_Y0 = 141, G1_Y1 = 190, G1_X0 = 10, G1_X1 = 202, G1_EIXO_X = 207;
    constexpr int G2_Y = 200, G2_H = 54, G2_X = 6, G2_W = 228, G2_ROT_Y = 204, G2_Y0 = 221, G2_Y1 = 248;
    constexpr int G2_X0 = 14, G2_X1 = 225;
    constexpr int OP_Y0 = 262, OP_PASSO = linha::PASSO, NOTA_Y = OP_Y0 + 3 * OP_PASSO + 1;
    // Paradas da rolagem: 0 topo, 1 gráfico, 2 previsão, 3.. as opções.
    enum { TOPO, GRAF, PREV, CONSUMO, PORCENT, SAUDE, N_PARADAS };
    const char* NOTA = L("Avisa para carregar o aparelho em 20% e para tirar da tomada em 80%.",
                         "Reminds you to charge the device at 20% and to unplug it at 80%.",
                         "Avisa para cargar el dispositivo al 20% y para desenchufarlo al 80%.");
    const char* LEGENDA = L("Tempo na bateria desde a última carga acima de 90%",
                            "Time on battery since it was last charged above 90%",
                            "Tiempo con batería desde la última carga por encima del 90%");

    Amostra* am = (Amostra*)malloc(sizeof(Amostra) * (bateria::MAX_AMOSTRAS + 1));
    int n = 0;
    uint32_t lidoEm = 0;
    auto ler = [&] {
        n = am ? bateria::amostras(am, bateria::MAX_AMOSTRAS + 1) : 0;
        lidoEm = millis();
    };
    ler();

    int parada = TOPO, off = 0;
    Zona jz = Zona::Lista;
    bool naJanela = false;
    auto& t = hal::tela();

    auto alturaNota = [&] {
        return a.saudeBateria ? desenharQuebrado(fundoTela(), Fonte::R12, NOTA, SUB_TEXTO_X, 0, FIM_X - SUB_TEXTO_X, 14, 0, false) * 14 : 0;
    };
    // Uma página por vez (2026-12-21): o topo, o gráfico, a previsão e as opções, cada uma
    // com o ▼ no canto quando há mais embaixo.
    constexpr int OFF_PAGINA[4] = {0, 80, 154, 228};
    auto pagina = [&] { return parada < CONSUMO ? parada : 3; };
    auto ajustarRolagem = [&] { off = OFF_PAGINA[pagina()]; };
    // Sem leitura ou carregando: a previsão não tem o que mostrar.
    auto semPrevisao = [&] { return n < 1 || (am[n - 1].flags & bateria::AM_CARREGANDO); };
    // Gráfico 1: a carga ao longo do tempo (desde a descarga antes da última carga).
    auto grafico1 = [&](int dy) {
        const Fundo fd = fundoTela();
        const int y0 = G1_Y0 - dy, y1 = G1_Y1 - dy;
        // As linhas de 100%, 50% e 0% e os números à direita.
        linhaPontilhadaH(G1_X0, G1_X1, y0, corLinha());
        linhaPontilhadaH(G1_X0, G1_X1, (y0 + y1) / 2, corLinha());
        t.drawFastHLine(G1_X0, y1, G1_X1 - G1_X0 + 1, corLinha());
        texto::desenhar(fd, Fonte::R12, "100", G1_EIXO_X, y0 - 6, corValor());
        texto::desenhar(fd, Fonte::R12, "50", G1_EIXO_X, (y0 + y1) / 2 - 6, corValor());
        texto::desenhar(fd, Fonte::R12, "0", G1_EIXO_X, y1 - 6, corValor());
        if (n < 1) return;
        auto chg = [&](int i) { return (am[i].flags & bateria::AM_CARREGANDO) != 0; };
        int ini = 0, carga = -1;
        for (int i = n - 1; i >= 0; i--) if (chg(i) && (i == 0 || !chg(i - 1))) { carga = i; break; }
        const int ate = carga >= 0 ? carga : n;
        for (int i = ate - 1; i >= 0; i--) if (!chg(i) && (i == 0 || chg(i - 1))) { ini = i; break; }
        const uint32_t t0 = am[ini].ligado, tn = am[n - 1].ligado;
        const uint32_t span = max<uint32_t>(tn - t0, 600);
        const int W = G1_X1 - G1_X0;
        auto xDe = [&](uint32_t lig) { return G1_X0 + (int)((uint64_t)(lig - t0) * W / span); };
        auto yDe = [&](int pct) { return y1 - (pct * (y1 - y0) + 50) / 100; };
        // Área clara embaixo da linha e a linha de 2 px na cor de destaque.
        const uint16_t claro = misturar565(corDestaque(), corFundo(), 60);
        for (int i = ini; i + 1 < n; i++) {
            const int xa = xDe(am[i].ligado), xb = xDe(am[i + 1].ligado);
            for (int x = xa; x <= xb; x++) {
                const int pct = xb == xa ? am[i + 1].pct : am[i].pct + (am[i + 1].pct - am[i].pct) * (x - xa) / (xb - xa);
                const int y = yDe(pct);
                if (y < y1) t.drawFastVLine(x, y, y1 - y, claro);
            }
        }
        for (int i = ini; i + 1 < n; i++) {
            const int xa = xDe(am[i].ligado), xb = xDe(am[i + 1].ligado);
            t.drawLine(xa, yDe(am[i].pct), xb, yDe(am[i + 1].pct), corDestaque());
            t.drawLine(xa, yDe(am[i].pct) - 1, xb, yDe(am[i + 1].pct) - 1, corDestaque());
        }
        if (n == 1 || xDe(tn) == G1_X0) t.fillCircle(G1_X0, yDe(am[n - 1].pct), 2, corDestaque());
        // Rótulos: o começo, a ligação na carga (com o plugue), os 100% e agora.
        int cheio = -1;
        if (carga >= 0)
            for (int i = carga; i < n; i++) if (chg(i) && am[i].pct >= 100) { cheio = i; break; }
        Rotulos r;
        r.limite = G1_X1 + 2;
        char s[16];
        const int ry = G1_ROT_Y - dy;
        auto rel = [&](int i) { return (int32_t)am[i].ligado - (int32_t)tn; };
        formatarMomento(am[ini].epoca, rel(ini), s, sizeof(s));
        r.por(fd, s, G1_X0, ry, Alinha::Esquerda);
        // "Agora" primeiro na conta do espaço: fica sempre.
        char sAgora[16];
        formatarMomento(am[n - 1].epoca, 0, sAgora, sizeof(sAgora));
        const int wAgora = texto::largura(Fonte::R12, sAgora);
        r.limite = G1_X1 + 2 - wAgora - 6;
        for (int i : {carga, cheio}) {
            if (i <= ini || i >= n - 1) continue;
            const int x = xDe(am[i].ligado);
            formatarMomento(am[i].epoca, rel(i), s, sizeof(s));
            if (r.por(fd, s, x, ry, Alinha::Centro, i == carga ? bt_plugue : nullptr))
                linhaPontilhadaV(x, ry + 13, y1 - 1, corLinha());
        }
        r.limite = G1_X1 + 2;
        r.ocupadoAte = min(r.ocupadoAte, G1_X1 + 2 - wAgora - 6);
        r.por(fd, sAgora, G1_X1 + 2, ry, Alinha::Direita);
    };

    // Gráfico 2: desde que saiu da carga até agora e a previsão até acabar a bateria.
    auto grafico2 = [&](int dy) {
        const uint16_t cinza = escuro() ? 0x4208 : 0xEF7D;  // #444444 / #EEEEEE
        const Fundo fd = Fundo::cor(cinza);
        const int by = G2_Y - dy;
        t.fillRoundRect(G2_X, by, G2_W, G2_H, 4, cinza);
        const int y0 = G2_Y0 - dy, y1 = G2_Y1 - dy, ry = G2_ROT_Y - dy;
        auto chg = [&](int i) { return (am[i].flags & bateria::AM_CARREGANDO) != 0; };
        if (n < 1 || chg(n - 1)) {
            texto::desenhar(fd, Fonte::R12, n < 1 ? L("Sem leitura da bateria", "No battery reading", "Sin lectura de la batería")
                                                  : L("Carregando", "Charging", "Cargando"),
                            G2_X + G2_W / 2, by + G2_H / 2 - 7, corValor(), Alinha::Centro);
            return;
        }
        int u = 0;
        for (int i = n - 1; i >= 0; i--) if (!chg(i) && (i == 0 || chg(i - 1))) { u = i; break; }
        const Amostra& ag = am[n - 1];
        const uint32_t passado = ag.ligado - am[u].ligado;
        const int caiu = (int)am[u].pct - (int)ag.pct;
        uint32_t resta = 0;
        if (passado >= 600 && caiu >= 1) {
            resta = (uint32_t)((uint64_t)ag.pct * passado / caiu);
            if (resta > 72UL * 3600) resta = 72UL * 3600;
        }
        const uint32_t span = max<uint32_t>(passado + resta, 600);
        const int W = G2_X1 - G2_X0;
        auto xDe = [&](uint32_t d) { return G2_X0 + (int)((uint64_t)d * W / span); };
        auto yDe = [&](int pct) { return y1 - (pct * (y1 - y0) + 50) / 100; };
        t.drawFastHLine(G2_X0, y1, W + 1, misturar565(corLinha(), cinza, 160));
        // O que passou, cheio na cor de destaque.
        for (int i = u; i + 1 < n; i++) {
            const int xa = xDe(am[i].ligado - am[u].ligado), xb = xDe(am[i + 1].ligado - am[u].ligado);
            for (int x = xa; x <= xb; x++) {
                const int pct = xb == xa ? am[i + 1].pct : am[i].pct + (am[i + 1].pct - am[i].pct) * (x - xa) / (xb - xa);
                const int y = yDe(pct);
                if (y < y1) t.drawFastVLine(x, y, y1 - y, corDestaque());
            }
        }
        const int xAgora = xDe(passado);
        // A previsão, na cor de destaque com 60% de transparência.
        if (resta) {
            const uint16_t prev = misturar565(corDestaque(), cinza, 102);
            const int xFim = xDe(passado + resta);
            for (int x = xAgora + 1; x <= xFim; x++) {
                const int pct = (int)ag.pct - (int)ag.pct * (x - xAgora) / max(1, xFim - xAgora);
                const int y = yDe(pct);
                if (y < y1) t.drawFastVLine(x, y, y1 - y, prev);
            }
        }
        // Agora: a linha pontilhada e a bateria em cima.
        linhaPontilhadaV(xAgora, y0 - 2, y1, corTexto());
        Rotulos r;
        r.limite = G2_X1 + 2;
        char s[16], sAgora[16], sFim[16];
        formatarMomento(am[u].epoca, (int32_t)am[u].ligado - (int32_t)ag.ligado, s, sizeof(s));
        formatarMomento(ag.epoca, 0, sAgora, sizeof(sAgora));
        if (resta) formatarMomento(ag.epoca ? ag.epoca + resta : 0, (int32_t)resta, sFim, sizeof(sFim));
        else strlcpy(sFim, L("Calculando…", "Estimating…", "Calculando…"), sizeof(sFim));
        const int wFim = texto::largura(Fonte::R12, sFim);
        const int wAgora = texto::largura(Fonte::R12, sAgora) + 12;
        // Agora vale mais que o começo: entra primeiro no espaço, no centro da linha.
        int xa0 = xAgora - wAgora / 2;
        xa0 = constrain(xa0, G2_X0 - 4, G2_X1 + 2 - wFim - 6 - wAgora);
        if (u < n - 1 && texto::largura(Fonte::R12, s) + G2_X0 + 6 <= xa0) r.por(fd, s, G2_X0 - 4, ry, Alinha::Esquerda);
        r.ocupadoAte = min(r.ocupadoAte, xa0 - 6);
        r.por(fd, sAgora, xa0, ry, Alinha::Esquerda, bt_agora);
        r.por(fd, sFim, G2_X1 + 2, ry, Alinha::Direita);
    };

    const char* const nomesOp[3] = {L("Consumo da bateria", "Battery usage", "Consumo de la batería"),
                                    L("Porcentagem na barra", "Percentage in the bar", "Porcentaje en la barra"),
                                    eu().admin ? L("Saúde da bateria", "Battery health", "Salud de la batería") : nullptr};
    atalho::Marca marcas[3];
    atalho::escolher(nomesOp, 3, marcas);
    auto conteudo = [&] {
        const Fundo fd = fundoTela();
        t.fillRect(0, LINHA_Y + 1, 240, 135 - LINHA_Y - 1, corFundo());
        t.setClipRect(0, LINHA_Y + 1, 240, 135 - LINHA_Y - 1);
        const int pg = pagina();
        auto ve = [&](int y, int h) { (void)h; return y < OP_Y0 ? (y < G1_ROT_Y ? pg == 0 : y < G2_Y ? pg == 1 : pg == 2) : pg == 3; };
        char s[24];
        if (ve(CARGA_Y, 19)) {
            const int pct = bateria::porcento();
            if (pct >= 0) snprintf(s, sizeof(s), "%d%%", pct); else strlcpy(s, "--", sizeof(s));
            linha::desenhar(bt_carga, L("Carga", "Charge", "Carga"), 0, CARGA_Y - off, false, corValor(), corFundo());
            texto::desenhar(fd, Fonte::R12, s, FIM_X, CARGA_Y - off, corValor(), Alinha::Direita);
        }
        if (ve(ATIVO_Y, 40)) {
            texto::desenhar(fd, Fonte::M12, L("Ativo", "Active", "Activo"), 10, ATIVO_Y - off, corTexto());
            formatarDuracao(bateria::segundosNaBateria(), s, sizeof(s));
            texto::desenhar(fd, Fonte::R18, s, 10, TEMPO_Y - off, corTexto());
        }
        if (ve(LEGENDA_Y, 28)) desenharQuebrado(fd, Fonte::R12, LEGENDA, 10, LEGENDA_Y - off, 218, 14, corValor());
        if (ve(G1_ROT_Y, G1_Y1 - G1_ROT_Y + 1)) grafico1(off);
        if (ve(G2_Y, G2_H)) grafico2(off);
        struct Op { const uint8_t* icone; const char* rot; int chave; };
        const Op ops[3] = {
            {bt_consumo, L("Consumo da bateria", "Battery usage", "Consumo de la batería"), -1},
            {bt_barra, L("Porcentagem na barra", "Percentage in the bar", "Porcentaje en la barra"), c.porcentagem},
            {bt_saude, L("Saúde da bateria", "Battery health", "Salud de la batería"), a.saudeBateria},
        };
        for (int i = 0; i < 3; i++) {
            const int y = OP_Y0 + i * OP_PASSO;
            if (!ve(y, OP_PASSO)) continue;
            // Só um administrador muda a Saúde da bateria (9.12); os outros veem em cinza.
            const bool cinzaOp = i == 2 && !eu().admin;
            linha::desenhar(ops[i].icone, ops[i].rot, 0, y - off, !naJanela && parada == CONSUMO + i,
                            cinzaOp ? corValor() : corTexto(), corFundo(), marcas[i].pos);
            if (ops[i].chave >= 0) desenharChave(y - off + 7, ops[i].chave);
        }
        if (a.saudeBateria && ve(NOTA_Y, alturaNota()))
            desenharQuebrado(fd, Fonte::R12, NOTA, SUB_TEXTO_X, NOTA_Y - off, FIM_X - SUB_TEXTO_X, 14, corValor());
        if (pg < 3) t.fillTriangle(222, 127, 228, 127, 225, 131, corTexto());  // ▼: tem mais embaixo
        t.clearClipRect();
    };
    auto tudo = [&] { limparTela(); titulo(tit); conteudo(); };
    tudo();
    for (;;) {
        teclado::Evento ev;
        // A cada 30 s a tela relê o registro (a carga, o tempo e o "agora" dos gráficos).
        const bool ok = esperar(ev, [&] {
            if (millis() - lidoEm < 30000) return;
            ler();
            if (parada == PREV && semPrevisao()) { parada = GRAF; ajustarRolagem(); }
            conteudo();
        });
        if (!ok) break;
        Tecla k = ev.tecla;
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, tudo);
            if (rj == RJanela::Sair) break;
            if (rj == RJanela::Tela) { naJanela = false; if (k == Tecla::Tab) parada = TOPO; ajustarRolagem(); conteudo(); }
            continue;
        }
        if (voltar(ev)) break;
        const int letra = porLetra(marcas, 3, ev);
        if (letra >= 0) { k = Tecla::Enter; parada = CONSUMO + letra; ajustarRolagem(); conteudo(); }
        if ((k == Tecla::Cima && parada == TOPO) || (k == Tecla::Tab && parada == SAUDE)) {
            naJanela = true;
            conteudo();
            janelaEntrar(jz);
            continue;
        }
        if (k == Tecla::Cima || k == Tecla::Baixo || k == Tecla::Tab) {
            parada += k == Tecla::Cima ? -1 : 1;
            if (parada == SAUDE && !eu().admin && k == Tecla::Tab) parada = SAUDE;
            parada = constrain(parada, (int)TOPO, (int)SAUDE);
            // Na carga não há previsão: a página dela é pulada (2026-12-21).
            if (parada == PREV && semPrevisao()) parada = k == Tecla::Cima ? GRAF : CONSUMO;
            ajustarRolagem();
            conteudo();
        } else if (k == Tecla::Enter) {
            if (parada == CONSUMO) {
                telaConsumo(L("Consumo da bateria", "Battery usage", "Consumo de la batería"));
                if (g_sair) break;
                tudo();
            } else if (parada == PORCENT) {
                c.porcentagem = !c.porcentagem;
                config::salvarConta();
                barra::desenhar();
                conteudo();
            } else if (parada == SAUDE && eu().admin) {
                a.saudeBateria = !a.saudeBateria;
                config::salvar();
                ajustarRolagem();
                conteudo();
            }
        }
    }
    free(am);
}

// ==========================================================================================
// 9.4 Aplicativos (protótipo de 2026-12-20): a lista dos apps e, para cada um, uma tela com
// versão, armazenamento, uso de rede, notificações, Desinstalar e Buscar atualização.
// ==========================================================================================

uint64_t tamanhoPasta(const char* caminho, fs::FS& fs = SD);

// Notificações por app, da conta: /usuarios/<conta>/config/apps.json, {"<app>": {"notif": false}}.
// Por enquanto só a chave (as notificações ainda não existem).
void arqAppsConta(char* out, size_t tam) { snprintf(out, tam, "/usuarios/%s/config/apps.json", config::idConta()); }

bool notificacoesLigadas(const char* id) {
    char p[80];
    arqAppsConta(p, sizeof(p));
    if (!drives::existe(p)) return true;
    File f = drives::de(p).open(p, FILE_READ);
    if (!f) return true;
    JsonDocument doc;
    const bool ok = !deserializeJson(doc, f);
    f.close();
    return ok ? (doc[id]["notif"] | true) : true;
}

void definirNotificacoes(const char* id, bool ligadas) {
    char p[80];
    arqAppsConta(p, sizeof(p));
    JsonDocument doc;
    fs::FS& fs = drives::de(p);
    File f = drives::existe(p) ? fs.open(p, FILE_READ) : File();
    if (f) { deserializeJson(doc, f); f.close(); }
    doc[id]["notif"] = ligadas;
    {
        String pasta = p;
        arquivos::criarPastas(pasta.substring(0, pasta.lastIndexOf('/')).c_str());
    }
    f = fs.open(p, FILE_WRITE);
    if (f) { serializeJson(doc, f); f.close(); }
}

// Devolve true se o app foi desinstalado (a lista tem de ser refeita).
bool telaApp(int indice) {
    const apps::App ap = apps::app(indice);
    char id[24], nome[48];
    strlcpy(id, ap.id, sizeof(id));
    strlcpy(nome, apps::nome(indice), sizeof(nome));
    // Versão, tamanho e rede: os apps em Lua pelo manifesto; os nativos são do sistema.
    char versao[24] = AURIUM_VERSAO, tamanho[24], rede[32];
    bool usaRede = !strcmp(id, "remote") || !strcmp(id, "loja") || !strcmp(id, "configuracoes");
    if (ap.lua) {
        char p[96];
        File f = apps::abrir(id, "manifest.json");
        if (f) {
            JsonDocument doc;
            if (!deserializeJson(doc, f)) {
                strlcpy(versao, doc["versao"] | "?", sizeof(versao));
                usaRede = false;
                for (JsonVariant v : doc["permissoes"].as<JsonArray>()) if (!strcmp(v | "", "net")) usaRede = true;
            }
            f.close();
        }
        snprintf(p, sizeof(p), "/apps/%s", id);
        formatarBytes(tamanhoPasta(p, apps::disco(id)), tamanho, sizeof(tamanho));
    } else {
        strlcpy(tamanho, L("Parte do sistema", "Part of the system", "Parte del sistema"), sizeof(tamanho));
    }
    strlcpy(rede, usaRede ? L("Utiliza", "Uses", "Utiliza") : L("Não utiliza", "Does not use", "No utiliza"), sizeof(rede));
    bool notif = notificacoesLigadas(id);
    // Desinstalar: só administrador (9.13) e só os apps instalados (os nativos não saem).
    const bool podeDesinstalar = eu().admin && ap.lua;
    // Enter na linha do armazenamento leva o app para o outro disco (só administrador, só
    // apps em Lua e com os dois discos).
    const bool podeMover = eu().admin && ap.lua && hal::sdMontado() && drives::cMontado();

    // Layout (protótipo de 2026-12-21): tudo numa coluna mais alta que a tela. Com o foco nas
    // ações, o conteúdo sobe ROLA px e as três aparecem; o ícone e o nome saem por cima.
    constexpr int ICONE_X = 14, ICONE_Y = 33, NOME_X = 40, NOME_Y = 32, VERSAO_Y = 46;
    constexpr int LIN_X = 14, LIN_Y0 = 64, LIN_PASSO = 15, ACAO_Y0 = 117, ROLA = 32, TOPO_Y = LINHA_Y + 1;
    enum Foco { Local, Notif, Buscar, Area, Desinstalar, Nada };  // Nada: na faixa da janela
    const Foco primeiro = podeMover ? Local : Notif, ultimo = podeDesinstalar ? Desinstalar : Area;
    Foco foco = primeiro, voltarPara = foco;
    int rola = 0;
    Zona jz = Zona::Lista;
    auto& t = hal::tela();
    const Fundo fd = fundoTela();
    const char* tBuscar = L("Buscar atualização", "Check for update", "Buscar actualización");
    const char* nomes[Nada];  // o do botão da tela inicial muda
    atalho::Marca marcas[Nada];
    auto letras = [&] {
        nomes[Local] = L("Armazenamento", "Storage", "Almacenamiento");
        nomes[Notif] = L("Notificações", "Notifications", "Notificaciones");
        nomes[Buscar] = tBuscar;
        nomes[Area] = config::fixoNaArea(id) ? L("Sempre na tela inicial", "Always on the home screen", "Siempre en inicio")
                    : config::naArea(id) ? L("Remover da tela inicial", "Remove from home screen", "Quitar de inicio")
                                         : L("Adicionar à tela inicial", "Add to home screen", "Añadir a inicio");
        nomes[Desinstalar] = L("Desinstalar", "Uninstall", "Desinstalar");
        const char* ativos[Nada];
        for (int i = 0; i < Nada; i++) ativos[i] = nomes[i];
        if (!podeMover) ativos[Local] = nullptr;
        if (!podeDesinstalar) ativos[Desinstalar] = nullptr;
        if (config::fixoNaArea(id)) ativos[Area] = nullptr;
        atalho::escolher(ativos, Nada, marcas);
    };

    auto linha = [&](int l, const char* rot, const char* val, int chave, bool emFoco, int letra = -1) {
        const int y = LIN_Y0 + l * LIN_PASSO - rola;
        t.fillRect(0, y - 1, 240, LIN_PASSO, corFundo());
        texto::desenhar(fd, Fonte::R12, rot, LIN_X, y, corTexto());
        atalho::sublinhar(Fonte::R12, rot, letra, LIN_X, y, corTexto());
        if (chave >= 0) desenharChave(y + 7, chave);
        else texto::desenhar(fd, Fonte::R12, val, FIM_X, y, corTexto(), Alinha::Direita);
        if (val == nullptr || chave >= 0 || (l == 0 && podeMover)) alvo::item(0, y - 1, 240, LIN_PASSO, LIN_X + 2, y + 7);
        if (emFoco) seletor::desenhar(LIN_X, y, Fonte::R12, true, corFundo());
    };
    auto acao = [&](Foco f, uint16_t cor) {
        const char* rot = nomes[f];
        const int y = ACAO_Y0 + (f - Buscar) * LIN_PASSO - rola;
        if (y > 120) return;  // não cabe inteira
        t.fillRect(0, y - 1, 220, LIN_PASSO, corFundo());
        texto::desenhar(fd, linha::fonte(foco == f), rot, LIN_X, y, cor);
        atalho::sublinhar(linha::fonte(foco == f), rot, marcas[f].pos, LIN_X, y, cor);
        alvo::item(0, y - 1, 220, LIN_PASSO, LIN_X + 2, y + 7);
        if (foco == f) seletor::desenhar(LIN_X, y, Fonte::M12, true, corFundo());
    };
    auto desenharFoco = [&] {
        letras();
        t.setClipRect(0, TOPO_Y, 240, 135 - TOPO_Y);
        char local[48];
        if (ap.lua) snprintf(local, sizeof(local), "%s (%s)", tamanho, ap.noC ? "int" : "sd");
        else strlcpy(local, tamanho, sizeof(local));
        linha(0, nomes[Local], local, -1, foco == Local, marcas[Local].pos);
        linha(2, nomes[Notif], "", notif, foco == Notif, marcas[Notif].pos);
        acao(Buscar, corDestaque());
        acao(Area, corDestaque());
        if (podeDesinstalar) acao(Desinstalar, janela::corVermelho());
        t.clearClipRect();
    };
    auto conteudo = [&] {
        t.setClipRect(0, TOPO_Y, 240, 135 - TOPO_Y);
        t.fillRect(0, TOPO_Y, 240, 135 - TOPO_Y, corFundo());
        if (!rola) {
            const uint8_t* ic = icones_apps::lista(id);
            if (ic) icone_alfa::desenhar(ic, ICONE_X, ICONE_Y, fd);
            else t.fillRoundRect(ICONE_X, ICONE_Y, 20, 20, 4, ap.cor);
            char b[64];
            cortar(Fonte::M12, nome, b, sizeof(b), FIM_X - NOME_X);
            texto::desenhar(fd, Fonte::M12, b, NOME_X, NOME_Y, corTexto());
            snprintf(b, sizeof(b), "%s %s", L("Versão", "Version", "Versión"), versao);
            texto::desenhar(fd, Fonte::R12, b, NOME_X, VERSAO_Y, corValor());
            t.fillTriangle(222, 127, 228, 127, 225, 131, corTexto());  // ▼: há mais embaixo
        }
        linha(1, L("Uso de rede", "Network use", "Uso de red"), rede, -1, false);
        t.clearClipRect();
        desenharFoco();
    };
    auto tudo = [&] {
        limparTela();
        titulo(nome);
        conteudo();
    };
    tudo();
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev)) return false;
        Tecla k = ev.tecla;
        if (jz == Zona::Lista) {
            const int letra = porLetra(marcas, Nada, ev);
            if (letra >= 0) {
                k = Tecla::Enter;
                foco = (Foco)letra;
                const int nova = foco >= Buscar ? ROLA : 0;
                if (nova != rola) { rola = nova; conteudo(); }
                else desenharFoco();
            }
        }
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, tudo);
            if (rj == RJanela::Sair) return false;
            if (rj != RJanela::Tela) continue;
            foco = k == Tecla::Tab ? primeiro : voltarPara;
        } else if (voltar(ev)) {
            return false;
        } else if ((k == Tecla::Tab && foco == ultimo) || (k == Tecla::Cima && foco == primeiro)) {
            voltarPara = foco;
            foco = Nada;
            desenharFoco();
            janelaEntrar(jz);
            continue;
        } else if (k == Tecla::Tab || k == Tecla::Baixo) {
            if (foco == ultimo) continue;
            foco = (Foco)(foco + 1);
        } else if (k == Tecla::Cima) {
            foco = (Foco)(foco - 1);
        } else if (k != Tecla::Enter) {
            continue;
        } else if (foco == Notif) {
            notif = !notif;
            definirNotificacoes(id, notif);
        } else if (foco == Local) {
            const bool paraC = !ap.noC;
            if (popup::mostrar(popup::Categoria::Decisao, nome,
                               paraC ? L("Mover o app para a memória interna (int)? Ele abre mesmo sem o cartão.",
                                         "Move the app to internal storage (int)? It opens even without the card.",
                                         "¿Mover la app a la memoria interna (int)? Se abre incluso sin la tarjeta.")
                                     : L("Mover o app para o cartão SD (sd)? Sem o cartão, ele não aparece.",
                                         "Move the app to the SD card (sd)? Without the card, it won't show up.",
                                         "¿Mover la app a la tarjeta SD (sd)? Sin la tarjeta, no aparece.")) == popup::Escolha::Sim) {
                mensagem(nome, L("Movendo…", "Moving…", "Moviendo…"));
                if (!apps::mover(id, paraC))
                    aviso(popup::Categoria::Erro, nome, L("Não foi possível mover (falta espaço?).", "Couldn't move (out of space?).",
                                                          "No se pudo mover (¿falta espacio?)."));
                return true;  // a lista de apps mudou: volta para ela
            }
            if (g_sair) return false;
            tudo();
            continue;
        } else if (foco == Area) {
            if (config::fixoNaArea(id)) continue;
            if (config::naArea(id)) config::tirarDaArea(id);
            else if (!config::porNaArea(id)) {
                aviso(popup::Categoria::Erro, L("Tela inicial", "Home screen", "Inicio"),
                      L("Não cabe mais nenhum app.", "There is no room for another app.", "No cabe ninguna app más."));
                if (g_sair) return false;
                tudo();
                continue;
            }
        } else if (foco == Buscar) {
            aviso(popup::Categoria::Info, tBuscar, idioma::tr(idioma::T::EmBreve));  // vem depois
            if (g_sair) return false;
            tudo();
            continue;
        } else {
            app_instalador::desinstalar(id, nome);
            if (g_sair || apps::procurar(id) < 0) return true;
            tudo();
            continue;
        }
        const int novo = foco >= Buscar ? ROLA : 0;
        if (novo != rola) { rola = novo; conteudo(); }
        else desenharFoco();
    }
}

// Lista dos apps (protótipo de 2026-12-21): ícone de 20 px (x 16) e o nome em Roboto 12
// (x 46), 4 por tela com 24 px entre elas, o seletor antes do ícone.
void itemAplicativos(const char* tit) {
    constexpr int VIS = 4, PASSO = 24, CY0 = 44, ICONE_X = 16, NOME_X = 46;
    int foco = 0, topo = 0, voltarPara = 0;
    bool naJanela = false;
    Zona jz = Zona::Lista;
    auto& t = hal::tela();
    std::vector<atalho::Marca> marcas;
    auto letras = [&] {
        std::vector<const char*> nomes(apps::quantidade());
        for (size_t i = 0; i < nomes.size(); i++) nomes[i] = apps::nome(i);
        marcas.resize(nomes.size());
        atalho::escolher(nomes.data(), nomes.size(), marcas.data());
    };
    letras();
    auto linha = [&](int i) {
        if (i < topo || i >= topo + VIS) return;
        const int cy = CY0 + (i - topo) * PASSO;
        t.fillRect(0, cy - PASSO / 2, 240, PASSO, corFundo());
        const uint8_t* g = icones_apps::lista(apps::app(i).id);
        if (g) icone_alfa::desenhar(g, ICONE_X, cy - 10, fundoTela());
        else t.fillRoundRect(ICONE_X, cy - 10, 20, 20, 4, apps::app(i).cor);
        char nome[48];
        cortar(Fonte::R12, apps::nome(i), nome, sizeof(nome), FIM_X - NOME_X);
        texto::desenhar(fundoTela(), Fonte::R12, nome, NOME_X, cy - 7, corTexto());
        atalho::sublinhar(Fonte::R12, apps::nome(i), nome, marcas[i].pos, NOME_X, cy - 7, corTexto());
        alvo::item(0, cy - PASSO / 2, 240, PASSO, ICONE_X + 10, cy);
        seletor::desenharEm(ICONE_X - 1, cy, i == foco && !naJanela, corFundo());
    };
    auto tudo = [&] {
        limparTela();
        titulo(tit);
        for (int i = topo; i < topo + VIS && i < apps::quantidade(); i++) linha(i);
    };
    tudo();
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev)) return;
        const int total = apps::quantidade();
        Tecla k = ev.tecla;
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, tudo);
            if (rj == RJanela::Sair) return;
            if (rj == RJanela::Tela) { naJanela = false; foco = k == Tecla::Tab ? 0 : voltarPara; topo = foco < topo ? foco : topo; tudo(); }
            continue;
        }
        if (voltar(ev)) return;
        if (total == 0) continue;
        const int letra = porLetra(marcas.data(), marcas.size(), ev);
        if (letra >= 0) {
            k = Tecla::Enter;
            foco = letra;
            if (foco < topo) topo = foco;
            if (foco >= topo + VIS) topo = foco - VIS + 1;
        }
        if ((k == Tecla::Cima && foco == 0) || (k == Tecla::Tab && foco == total - 1)) {
            voltarPara = foco;
            naJanela = true;
            linha(foco);
            janelaEntrar(jz);
            continue;
        }
        if (k == Tecla::Enter) {
            if (telaApp(foco) && foco >= apps::quantidade()) foco = topo = 0;
            if (g_sair) return;
            letras();
            if (topo + VIS > apps::quantidade()) topo = apps::quantidade() > VIS ? apps::quantidade() - VIS : 0;
            tudo();
            continue;
        }
        int novo = foco;
        if (k == Tecla::Baixo || k == Tecla::Tab) novo = foco + 1 < total ? foco + 1 : foco;
        else if (k == Tecla::Cima) novo = foco - 1;
        if (novo == foco) continue;
        const int velho = foco, topoAntes = topo;
        foco = novo;
        if (foco < topo) topo = foco;
        if (foco >= topo + VIS) topo = foco - VIS + 1;
        if (topo != topoAntes) tudo();
        else { linha(velho); linha(foco); }
    }
}

// ==========================================================================================
// 9.5 Data e hora
// ==========================================================================================

void formatarData(const char* d, char* out) {
    int j = 0;
    for (int i = 0; d[i]; i++) { if (i == 2 || i == 4) out[j++] = '/'; out[j++] = d[i]; }
    out[j] = 0;
}
void formatarHora(const char* d, char* out) {
    int j = 0;
    for (int i = 0; d[i]; i++) { if (i == 2) out[j++] = ':'; out[j++] = d[i]; }
    out[j] = 0;
}

void acertarDataHora(const char* tit) {
    const bool ingles = idioma::atual() == idioma::Lingua::En;
    campo::Campo data, hora;
    data.rotulo = idioma::tr(idioma::T::Data);
    hora.rotulo = idioma::tr(idioma::T::Hora);
    data.soNumeros = hora.soNumeros = true;
    data.max = 8; hora.max = 4;
    data.formatar = formatarData; hora.formatar = formatarHora;
    data.y = 48; hora.y = 90;
    data.fundo = hora.fundo = fundoTela();
    data.corRotulo = hora.corRotulo = corTexto();
    int wr = max(texto::largura(Fonte::R18, data.rotulo), texto::largura(Fonte::R18, hora.rotulo));
    data.larguraRotulo = hora.larguraRotulo = wr;
    // Começa com a hora atual (ou a da compilação, se ainda não foi acertada).
    time_t agora = time(nullptr);
    struct tm t;
    localtime_r(&agora, &t);
    if (!relogio::acertado()) {
        static const char* const MESES = "JanFebMarAprMayJunJulAugSepOctNovDec";
        char m[4] = {__DATE__[0], __DATE__[1], __DATE__[2], 0};
        t.tm_mon = (strstr(MESES, m) - MESES) / 3;
        t.tm_mday = atoi(__DATE__ + 4);
        t.tm_year = atoi(__DATE__ + 7) - 1900;
    }
    snprintf(data.buf, sizeof(data.buf), "%02d%02d%04d", ingles ? t.tm_mon + 1 : t.tm_mday,
             ingles ? t.tm_mday : t.tm_mon + 1, t.tm_year + 1900);
    snprintf(hora.buf, sizeof(hora.buf), "%02d%02d", t.tm_hour, t.tm_min);
    data.tam = 8; hora.tam = 4;

    int ativo = 0;
    auto desenhar = [&] {
        limparTela();
        titulo(tit);
        data.ativo = ativo == 0;
        hora.ativo = ativo == 1;
        campo::desenharCampo(data);
        campo::desenharCampo(hora);
    };
    desenhar();
    Digitando dg;
    Zona jz = Zona::Lista;
    int voltarPara = 0;
    auto mudarCampo = [&](int novo) {  // -1: nenhum (o foco está na faixa da janela)
        ativo = novo;
        data.ativo = ativo == 0; campo::desenharConteudo(data);
        hora.ativo = ativo == 1; campo::desenharConteudo(hora);
    };
    for (;;) {
        campo::Campo& c = ativo == 1 ? hora : data;
        teclado::Evento ev;
        if (!esperar(ev, [&] { if (ativo >= 0) campo::piscar(c); })) {
            if (jz != Zona::Lista) g_digitando++;  // na faixa da janela já tinha saído da conta
            return;
        }
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, desenhar);
            if (rj == RJanela::Sair) { g_digitando++; return; }
            if (rj == RJanela::Tela) { g_digitando++; mudarCampo(ev.tecla == Tecla::Tab ? 0 : voltarPara); }
            continue;
        }
        // Fn + ▲ / ▼ andam entre a data e a hora; ▲ na data e o Tab na hora sobem para a
        // faixa da janela (lá as setas valem sem o Fn).
        const bool sobe = (ev.tecla == Tecla::Cima && ativo == 0) || (ev.tecla == Tecla::Tab && ativo == 1);
        if (sobe) { voltarPara = ativo; mudarCampo(-1); g_digitando--; janelaEntrar(jz); continue; }
        if (ev.tecla == Tecla::Cima) { mudarCampo(0); continue; }
        if (ev.tecla == Tecla::Baixo || ev.tecla == Tecla::Tab) { mudarCampo(1); continue; }
        if (ev.ehEsc()) return;
        if (ev.tecla == Tecla::Enter) {
            if (ativo == 0) {
                ativo = 1;
                data.ativo = false; campo::desenharConteudo(data);
                hora.ativo = true; campo::desenharConteudo(hora);
                continue;
            }
            int a = 0, b = 0, ano = 0, hh = 99, mm = 99;
            if (data.tam == 8) {
                a = (data.buf[0] - '0') * 10 + data.buf[1] - '0';
                b = (data.buf[2] - '0') * 10 + data.buf[3] - '0';
                ano = atoi(data.buf + 4);
            }
            if (hora.tam == 4) {
                hh = (hora.buf[0] - '0') * 10 + hora.buf[1] - '0';
                mm = (hora.buf[2] - '0') * 10 + hora.buf[3] - '0';
            }
            int dia = ingles ? b : a, mes = ingles ? a : b;
            if (relogio::acertar(ano, mes, dia, hh, mm)) {
                Serial.println("[config] data e hora acertadas a mao");
                return;
            }
            aviso(popup::Categoria::Erro, idioma::tr(idioma::T::DataInvalida), idioma::tr(idioma::T::ConfiraDataHora));
            if (g_sair) return;
            ativo = hh > 23 || mm > 59 ? 1 : 0;  // o foco vai para a caixa errada
            desenhar();
            continue;
        }
        campo::editar(c, ev);
    }
}

void itemDataHora(const char* tit) {
    Rolagem r;
    config::Aparelho& a = config::aparelho();
    for (;;) {
        const char* acertar = L("Acertar data e hora", "Set date and time", "Ajustar fecha y hora");
        const char* fuso = L("Fuso horário", "Time zone", "Zona horaria");
        novaLista();
        add(L("Hora automática", "Automatic time", "Hora automática"), "", a.horaAutomatica);
        int iAcertar = -1;
        if (!a.horaAutomatica) { iAcertar = g_n; add(acertar); }
        int iFuso = g_n;
        int f = fusos::procurar(a.fuso);
        add(fuso, f >= 0 ? fusos::fuso(f).cidade[idioma::indice()] : a.fuso);
        int iFormato = g_n;
        add(L("Formato 24 h", "24-hour format", "Formato 24 h"), "", a.formato24h);
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) {
            a.horaAutomatica = !a.horaAutomatica;
            if (a.horaAutomatica) wifi::pedirHora();
        } else if (e == iAcertar) {
            acertarDataHora(acertar);
        } else if (e == iFuso) {
            novaLista(false);
            char rot[48];
            for (int i = 0; i < fusos::quantidade(); i++) { fusos::rotulo(i, rot, sizeof(rot)); add(rot); }
            int novo = escolha(fuso, f);
            if (novo >= 0) {
                strlcpy(a.fuso, fusos::fuso(novo).zona, sizeof(a.fuso));
                fusos::aplicar(novo);
            }
        } else if (e == iFormato) {
            a.formato24h = !a.formato24h;
        }
        config::salvar();
        if (g_sair) return;
    }
}

// ==========================================================================================
// 9.6 Região e idioma, 9.7 Acessibilidade, 9.8 Som
// ==========================================================================================

void itemIdioma() {
    // Os idiomas de pacote instalados (ex.: Français) vêm depois dos três do firmware.
    idioma::Lingua ordem[idioma::LINGUAS] = {idioma::Lingua::En, idioma::Lingua::Pt, idioma::Lingua::Es};
    int nOrdem = 3;
    for (int i = 3; i < idioma::LINGUAS; i++)
        if (idioma::disponivel((idioma::Lingua)i)) ordem[nOrdem++] = (idioma::Lingua)i;
    for (;;) {
        novaLista();
        for (int i = 0; i < nOrdem; i++) add(idioma::nomeNativo(ordem[i]));
        int atual = 0;
        for (int i = 0; i < nOrdem; i++) if (ordem[i] == config::conta().idioma) atual = i;
        int e = escolha(L("Região e idioma", "Region and language", "Región e idioma"), atual);
        if (e < 0) return;
        config::conta().idioma = ordem[e];
        config::salvarConta();  // já redesenha no idioma novo
        // Com uma conta só, as telas antes do login seguem o mesmo idioma.
        if (contas::quantidade() == 1) { config::aparelho().idioma = ordem[e]; config::salvar(); }
    }
}

void itemAcessibilidade(const char* tit) {
    Rolagem r;
    config::Conta& c = config::conta();
    for (;;) {
        const char* tamanho = L("Tamanho do texto", "Text size", "Tamaño del texto");
        const char* const NOMES[3] = {L("Pequeno", "Small", "Pequeño"), L("Médio", "Medium", "Mediano"),
                                      L("Grande", "Large", "Grande")};
        novaLista();
        add(tamanho, NOMES[c.tamanhoTexto % 3]);
        add(L("Borda de seleção grossa", "Thick selection border", "Borde de selección grueso"), "", c.bordaGrossa);
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) {
            novaLista();
            for (auto n : NOMES) add(n);
            int t = escolha(tamanho, c.tamanhoTexto);
            if (t >= 0) c.tamanhoTexto = t;
        } else {
            c.bordaGrossa = !c.bordaGrossa;
        }
        config::salvarConta();
        if (g_sair) return;
    }
}

// Teclado e mouse USB (2026-12-23; core/receptor). O interruptor e a velocidade valem para o
// aparelho; o idioma do teclado, para a conta.
void itemEntradas(const char* tit) {
    Rolagem r;
    for (;;) {
        config::Aparelho& a = config::aparelho();
        const char* const IDIOMAS[3] = {"Português (ABNT2)", "English (US)", "Español"};
        const char* const VEL[5] = {L("Muito lenta", "Very slow", "Muy lenta"), L("Lenta", "Slow", "Lenta"), L("Normal", "Normal", "Normal"),
                                    L("Rápida", "Fast", "Rápida"), L("Muito rápida", "Very fast", "Muy rápida")};
        const char* idiomaTit = L("Idioma do teclado", "Keyboard language", "Idioma del teclado");
        const char* velTit = L("Velocidade do ponteiro", "Pointer speed", "Velocidad del puntero");
        receptor::Estado visto;
        bool teclas, rato;
        auto montar = [&] {
            visto = receptor::estado();
            teclas = receptor::temTeclado();
            rato = receptor::temMouse();
            novaLista();
            add(L("Usar pela porta USB", "Use on the USB port", "Usar en el puerto USB"), "", a.receptorUsb);
            if (!a.receptorUsb) return;
            const char* s = visto == receptor::Estado::Pronto
                                ? teclas && rato ? L("Teclado e mouse", "Keyboard, mouse", "Teclado y ratón")
                                  : teclas ? L("Teclado", "Keyboard", "Teclado") : L("Mouse", "Mouse", "Ratón")
                            : visto == receptor::Estado::Ligando ? L("Conectando…", "Connecting…", "Conectando…")
                            : visto == receptor::Estado::Reiniciar ? L("Reinicie o aparelho", "Restart the device", "Reinicia el equipo")
                                                                   : L("Nenhum", "None", "Ninguno");
            add(L("Conectado", "Connected", "Conectado"), s);
            add(idiomaTit, IDIOMAS[receptor::idiomaDoTeclado() - 1]);
            add(velTit, VEL[constrain((int)a.mouseVel, 1, 5) - 1]);
        };
        montar();
        const int e = lista(tit, r, false, [&] {
            if (visto == receptor::estado() && teclas == receptor::temTeclado() && rato == receptor::temMouse()) return false;
            montar();
            return true;
        });
        if (e < 0) return;
        if (e == 0) {
            a.receptorUsb = !a.receptorUsb;
            config::salvar();
            if (!a.receptorUsb) receptor::soltar();
        } else if (e == 1) {
            aviso(popup::Categoria::Info, tit,
                  L("Ligue a pecinha do teclado e do mouse sem fio com um adaptador USB-C. Um computador na mesma porta precisa sair antes.",
                    "Plug in the wireless keyboard and mouse receiver with a USB-C adapter. Unplug the computer from this port first.",
                    "Conecta el receptor del teclado y ratón con un adaptador USB-C. Antes, desconecta el ordenador de este puerto."));
        } else {
            novaLista();
            if (e == 2) for (auto n : IDIOMAS) add(n);
            else for (auto n : VEL) add(n);
            const int x = escolha(e == 2 ? idiomaTit : velTit, e == 2 ? receptor::idiomaDoTeclado() - 1 : constrain((int)a.mouseVel, 1, 5) - 1);
            if (x >= 0 && e == 2) { config::conta().tecladoUsb = x + 1; config::salvarConta(); }
            else if (x >= 0) { a.mouseVel = x + 1; config::salvar(); }
        }
        if (g_sair) return;
    }
}

void itemSom(const char* tit) {
    barraValor(tit, config::aparelho().volume, 0, [](uint8_t v) {
        hal::volume(v);
        hal::bip();
    }, cf_som);
}

// ==========================================================================================
// 9.9 Tela e bloqueio
// ==========================================================================================

struct OpcaoTempo { uint16_t seg; const char* nome[3]; };
const OpcaoTempo APAGAR[] = {
    {60, {"1 min", "1 min", "1 min"}}, {180, {"3 min", "3 min", "3 min"}},
    {300, {"5 min", "5 min", "5 min"}}, {0, {"Nunca", "Never", "Nunca"}},
};
const OpcaoTempo BLOQUEAR[] = {
    {0, {"Ao apagar a tela", "When the screen turns off", "Al apagar la pantalla"}},
    {30, {"30 s", "30 s", "30 s"}}, {60, {"1 min", "1 min", "1 min"}}, {120, {"2 min", "2 min", "2 min"}},
    {180, {"3 min", "3 min", "3 min"}}, {300, {"5 min", "5 min", "5 min"}},
};

template <size_t N>
int indiceTempo(const OpcaoTempo (&ops)[N], uint16_t seg) {
    for (size_t i = 0; i < N; i++) if (ops[i].seg == seg) return i;
    return 0;
}

template <size_t N>
void escolherTempo(const char* tit, const OpcaoTempo (&ops)[N], uint16_t& seg) {
    novaLista();
    for (auto& o : ops) add(o.nome[idioma::indice()]);
    int e = escolha(tit, indiceTempo(ops, seg));
    if (e >= 0) seg = ops[e].seg;
}

void itemTela(const char* tit) {
    Rolagem r;
    config::Aparelho& a = config::aparelho();
    for (;;) {
        const int lng = idioma::indice();
        const char* brilho = L("Brilho", "Brightness", "Brillo");
        const char* apagar = L("Apagar a tela", "Turn off screen", "Apagar la pantalla");
        const char* bloquear = eu().temSenha ? L("Bloquear com senha após", "Lock with password after", "Bloquear con contraseña tras")
                                             : L("Bloquear após", "Lock after", "Bloquear tras");
        char pct[8];
        snprintf(pct, sizeof(pct), "%d%%", a.brilho);
        novaLista();
        add(brilho, pct);
        add(apagar, APAGAR[indiceTempo(APAGAR, a.apagarTelaSeg)].nome[lng]);
        add(bloquear, BLOQUEAR[indiceTempo(BLOQUEAR, a.bloquearSeg)].nome[lng]);
        int iSenha = linhasSenha();
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) barraValor(brilho, a.brilho, 10, [](uint8_t v) { sistema::definirBrilho(v * 255 / 100); }, ps_brilho);
        else if (e == 1) escolherTempo(apagar, APAGAR, a.apagarTelaSeg);
        else if (e == 2) escolherTempo(bloquear, BLOQUEAR, a.bloquearSeg);
        else acaoSenha(e - iSenha);
        config::salvar();
        if (g_sair) return;
    }
}

// ==========================================================================================
// 9.10 Armazenamento
// ==========================================================================================

uint64_t tamanhoPasta(const char* caminho, fs::FS& fs) {
    File d = fs.open(caminho);
    if (!d) return 0;
    if (!d.isDirectory()) { uint64_t s = d.size(); d.close(); return s; }
    uint64_t total = 0;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        esp_task_wdt_reset();
        if (f.isDirectory()) {
            String p = f.path();
            f.close();
            total += tamanhoPasta(p.c_str(), fs);
        } else {
            total += f.size();
            f.close();
        }
    }
    d.close();
    return total;
}

void itemArmazenamento(const char* tit) {
    // Dois discos (2026-12-21): a memória interna (int) e o cartão (D:); ← / → trocam.
    int disco = 0;
    uint64_t total = 0, usado = 0, livre = 0;
    struct Cat { const char* nome; uint64_t b; uint16_t cor; };
    Cat cats[5];
    auto calcular = [&] {
        mensagem(tit, L("Calculando…", "Calculating…", "Calculando…"));
        uint32_t t0 = millis();
        esp_task_wdt_reset();
        const bool c = disco == 0;
        fs::FS& fs = c ? drives::c() : (fs::FS&)SD;
        const bool ok = c ? drives::cMontado() : hal::sdMontado();
        total = !ok ? 0 : c ? drives::cTotal() : SD.totalBytes();
        esp_task_wdt_reset();
        usado = !ok ? 0 : c ? drives::cUsado() : SD.usedBytes();
        const uint64_t sistemaB = ok ? tamanhoPasta("/system", fs) + (c ? tamanhoPasta("/config", fs) : 0) : 0;
        const uint64_t appsB = ok ? tamanhoPasta("/apps", fs) : 0;
        const uint64_t docsB = ok ? tamanhoPasta("/usuarios", fs) : 0;
        const uint64_t soma = sistemaB + appsB + docsB;
        const uint64_t outrosB = usado > soma ? usado - soma : 0;
        livre = total > usado ? total - usado : 0;
        Serial.printf("[armazenamento] %s calculado em %lu ms\n", c ? "C:" : "D:", millis() - t0);
        cats[0] = {L("Sistema", "System", "Sistema"), sistemaB, corDestaque()};
        cats[1] = {L("Apps", "Apps", "Apps"), appsB, 0xFE00};
        cats[2] = {L("Documentos", "Documents", "Documentos"), docsB, 0x4508};
        cats[3] = {L("Outros", "Other", "Otros"), outrosB, CINZA};
        cats[4] = {L("Livre", "Free", "Libre"), livre, escuro() ? cor::ESCURO.trilho : cor::BRANCO};
    };
    calcular();
    const char* ops[2] = {L("Gerenciador de tarefas", "Task manager", "Administrador de tareas"),
                          L("Armazenamento USB", "USB storage", "Almacenamiento USB")};
    constexpr int TOPO_OP[2] = {101, 117};
    atalho::Marca marcas[2];
    atalho::escolher(ops, 2, marcas);
    int foco = 0;

    auto marcador = [&] {
        for (int i = 0; i < 2; i++) {
            int t = TOPO_OP[i];
            hal::tela().fillRect(0, t, 240, linha::PASSO, corFundo());
            linha::desenhar(nullptr, ops[i], 0, t, i == foco, corTexto(), corFundo(), marcas[i].pos);
        }
    };
    auto desenhar = [&] {
        limparTela();
        titulo(tit);
        auto& t = hal::tela();
        // Barra de 200x12 dividida por categoria, proporcional ao espaço.
        int x = 20;
        for (int i = 0; i < 5; i++) {
            int w = total ? (int)(200.0 * cats[i].b / total + 0.5) : 0;
            if (i == 4) w = 220 - x;  // o resto (arredondamentos) fica no Livre
            if (w > 0) t.fillRect(x, 44, w, 12, cats[i].cor);
            x += w;
        }
        t.drawRect(19, 43, 202, 14, corValor());
        // Legenda em duas colunas.
        const Fundo fd = fundoTela();
        char tam[16], linha[48];
        for (int i = 0; i < 4; i++) {
            int lx = i % 2 ? 142 : 20, ly = i < 2 ? 58 : 72;
            t.fillRect(lx, ly + 3, 8, 8, cats[i].cor);
            formatarBytes(cats[i].b, tam, sizeof(tam));
            snprintf(linha, sizeof(linha), "%s %s", cats[i].nome, tam);
            texto::desenhar(fd, Fonte::R12, linha, lx + 11, ly, corTexto());
        }
        char l1[16], l2[16];
        formatarBytes(livre, l1, sizeof(l1));
        formatarBytes(total, l2, sizeof(l2));
        if (!total)
            snprintf(linha, sizeof(linha), "%s", disco ? L("sd: cartão SD não encontrado", "sd: SD card not found", "sd: tarjeta SD no encontrada")
                                                       : L("int: memória interna com erro", "int: internal storage error", "int: error en la memoria interna"));
        else
            snprintf(linha, sizeof(linha), L("%s livre: %s de %s", "%s free: %s of %s", "%s libre: %s de %s"),
                     disco ? "sd" : "int", l1, l2);
        texto::desenhar(fd, Fonte::R12, linha, 20, 86, corValor());
        // ◀ ▶ à direita da linha: há outro disco para ver.
        texto::desenhar(fd, Fonte::R12, disco ? "< int" : "sd >", 196, 86, corValor());
        marcador();
    };
    desenhar();
    Zona jz = Zona::Lista;
    int voltarPara = 0;
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev)) return;
        if (jz != Zona::Lista) {
            const RJanela rj = janelaTecla(jz, ev, [&] { limparTela(); titulo(tit); desenhar(); });
            if (rj == RJanela::Sair) return;
            if (rj == RJanela::Tela) { foco = ev.tecla == Tecla::Tab ? 0 : voltarPara; marcador(); }
            continue;
        }
        if (voltar(ev)) return;
        const int letra = porLetra(marcas, 2, ev);
        if (letra >= 0) foco = letra;
        const bool sobe = (ev.tecla == Tecla::Cima && foco == 0) || (ev.tecla == Tecla::Tab && foco == 1);
        if (sobe) { voltarPara = foco; foco = -1; marcador(); janelaEntrar(jz); continue; }
        if (ev.tecla == Tecla::Cima) { foco = 0; marcador(); }
        else if (ev.tecla == Tecla::Baixo || ev.tecla == Tecla::Tab) { foco = 1; marcador(); }
        else if ((ev.tecla == Tecla::Esquerda && disco == 1) || (ev.tecla == Tecla::Direita && disco == 0)) {
            disco = 1 - disco;
            calcular();
            desenhar();
        } else if (ev.tecla == Tecla::Enter) {
            if (foco == 1) {
                // O bloqueio espera o cartão voltar (a tela de baixo é guardada nele).
                sistema::pausarBloqueioNoLugar(true);
                usb_pendrive::executar();
                sistema::pausarBloqueioNoLugar(false);
                calcular();
            } else {
                navegar::irParaApp("tarefas");  // sai daqui no próximo esperar()
                continue;
            }
            if (g_sair) return;
            desenhar();
        }
    }
}

// ==========================================================================================
// 9.11 Aurium Update
// ==========================================================================================

// O pacote do sistema copiado para o cartão (2026-12-21): /instalar/aurium.bin e o .sig ao lado.
constexpr const char* ARQ_SISTEMA = "/instalar/aurium.bin";

void instalarSistema(const char* tit) {
    assinatura::Manifesto m;
    char sig[64];
    snprintf(sig, sizeof(sig), "%s.sig", ARQ_SISTEMA);
    if (assinatura::conferirManifesto(sig, &m) != assinatura::Resultado::Ok || strcmp(m.tipo, "sistema")) {
        aviso(popup::Categoria::Erro, tit, L("O pacote do cartão não tem uma assinatura válida do Aurium.",
                                             "The package on the card does not have a valid Aurium signature.",
                                             "El paquete de la tarjeta no tiene una firma válida de Aurium."));
        return;
    }
    char msg[280];
    snprintf(msg, sizeof(msg), L("Instalar o Aurium OS %s?%s O aparelho vai reiniciar. A versão atual (%s) %s",
                                 "Install Aurium OS %s?%s The device will restart. The current version (%s) %s",
                                 "¿Instalar Aurium OS %s?%s El equipo se reiniciará. La versión actual (%s) %s"),
             m.versao, m.chaveTeste ? L(" (assinado com a chave de TESTE.)", " (signed with the TEST key.)", " (firmado con la clave de PRUEBA.)") : "",
             AURIUM_VERSAO, ota::temReserva() ? L("está guardada no cartão.", "is saved on the card.", "está guardada en la tarjeta.")
                                              : L("ainda não tem cópia no cartão.", "has no copy on the card yet.", "aún no tiene copia en la tarjeta."));
    if (popup::mostrar(popup::Categoria::Decisao, tit, msg) != popup::Escolha::Sim) return;
    mensagem(tit, L("Conferindo…", "Checking…", "Comprobando…"));
    const ota::Resultado r = ota::instalar(ARQ_SISTEMA);
    if (r != ota::Resultado::Ok) {
        aviso(popup::Categoria::Erro, tit, L("Não foi possível instalar. Nada mudou no aparelho.", "Couldn't install. Nothing changed on the device.",
                                             "No se pudo instalar. Nada cambió en el equipo."));
        return;
    }
    ota::reiniciar();
}

void voltarVersao(const char* tit, const char* v) {
    char msg[160];
    snprintf(msg, sizeof(msg), L("Voltar para o Aurium OS %s? O aparelho vai reiniciar.", "Go back to Aurium OS %s? The device will restart.",
                                 "¿Volver a Aurium OS %s? El equipo se reiniciará."), v);
    if (popup::mostrar(popup::Categoria::Decisao, tit, msg) != popup::Escolha::Sim) return;
    if (!ota::voltarAnterior()) {
        aviso(popup::Categoria::Erro, tit, L("A versão anterior não está mais no cartão.", "The previous version is no longer on the card.",
                                             "La versión anterior ya no está en la tarjeta."));
        return;
    }
    ota::reiniciar();
}

void itemUpdate(const char* tit) {
    Rolagem r;
    config::Aparelho& a = config::aparelho();
    for (;;) {
        // Instalar e voltar mexem no sistema: só administrador (9.13).
        const bool admin = eu().admin;
        const bool temPacote = admin && hal::sdMontado() && SD.exists(ARQ_SISTEMA);
        char ant[16], rotAnt[64];
        const bool temAnterior = admin && ota::versaoAnterior(ant, sizeof(ant));
        snprintf(rotAnt, sizeof(rotAnt), L("Voltar para a %s", "Go back to %s", "Volver a la %s"), ant);
        novaLista();
        add(L("Procurar ao ligar", "Check at startup", "Buscar al encender"), "", a.procurarAtualizacoes);
        add(L("Buscar agora", "Check now", "Buscar ahora"));
        add(L("Histórico de atualizações", "Update history", "Historial de actualizaciones"));
        int iPac = -1, iAnt = -1, n = 3;
        if (temPacote) { add(L("Instalar do cartão SD", "Install from SD card", "Instalar desde la tarjeta SD")); iPac = n++; }
        if (temAnterior) { add(rotAnt); iAnt = n++; }
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) { a.procurarAtualizacoes = !a.procurarAtualizacoes; config::salvar(); }
        else if (e == 1) {
            aviso(popup::Categoria::Erro, tit,
                  L("O servidor de atualizações ainda não existe.", "The update server does not exist yet.",
                    "El servidor de actualizaciones aún no existe."));
        } else if (e == 2) {
            novaLista(false);
            char v[40];
            snprintf(v, sizeof(v), "Aurium OS %s", AURIUM_VERSAO);
            add(v, __DATE__);
            if (temAnterior) {
                snprintf(v, sizeof(v), "Aurium OS %s", ant);
                add(v, L("anterior", "previous", "anterior"));
            }
            Rolagem r2;
            lista(L("Histórico", "History", "Historial"), r2);
        } else if (e == iPac) {
            instalarSistema(tit);
        } else if (e == iAnt) {
            voltarVersao(tit, ant);
        }
        if (g_sair) return;
    }
}

// ==========================================================================================
// 9.12 Sistema
// ==========================================================================================

void sobreDispositivo(const char* tit) {
    Rolagem r;
    config::Aparelho& a = config::aparelho();
    for (;;) {
        char v[40];
        novaLista(false);  // são informações; só o Renomear é um botão
        add(idioma::tr(idioma::T::Nome), a.nome);
        add(L("Modelo", "Model", "Modelo"), hal::nomeModelo());
        snprintf(v, sizeof(v), "%s rev %d", ESP.getChipModel(), ESP.getChipRevision());
        add("Chip", v);
        snprintf(v, sizeof(v), L("512 KB (livre %u KB)", "512 KB (%u KB free)", "512 KB (libre %u KB)"),
                 (unsigned)(ESP.getFreeHeap() / 1024));
        add("RAM", v);
        snprintf(v, sizeof(v), "%u MB", (unsigned)(ESP.getFlashChipSize() / (1024 * 1024)));
        add("Flash", v);
        if (drives::cMontado()) formatarBytes(drives::cTotal(), v, sizeof(v));
        else strlcpy(v, "--", sizeof(v));
        add(L("Memória interna (int)", "Internal storage (int)", "Memoria interna (int)"), v);
        if (hal::sdMontado()) formatarBytes(SD.totalBytes(), v, sizeof(v));
        else strlcpy(v, "--", sizeof(v));
        add(L("Cartão SD", "SD card", "Tarjeta SD"), v);
        int b = hal::bateriaPorcento();
        if (b < 0) strlcpy(v, "--", sizeof(v));
        else snprintf(v, sizeof(v), "%d%%%s", b, hal::carregando() ? L(" (carregando)", " (charging)", " (cargando)") : "");
        add(L("Bateria", "Battery", "Batería"), v);
        const int iRenomear = g_n;
        add(L("Renomear", "Rename", "Cambiar nombre")).atalho = true;
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0 || e == iRenomear) {
            char nome[24];
            strlcpy(nome, a.nome, sizeof(nome));
            if (pedirTexto(L("Renomear", "Rename", "Cambiar nombre"), idioma::tr(idioma::T::Nome), nome, 20, false)) {
                strlcpy(a.nome, nome, sizeof(a.nome));
                config::salvar();
            }
        }
        if (g_sair) return;
    }
}

void sobreAurium(const char* tit) {
    char v[40];
    novaLista(false);
    add(L("Versão", "Version", "Versión"), AURIUM_VERSAO);
    snprintf(v, sizeof(v), "%s %s", __DATE__, __TIME__);
    add("Build", v);
    snprintf(v, sizeof(v), "%u KB", (unsigned)(ESP.getFreeHeap() / 1024));
    add(L("RAM livre", "Free RAM", "RAM libre"), v);
    snprintf(v, sizeof(v), "%u KB", (unsigned)(ESP.getMinFreeHeap() / 1024));
    add(L("Menor marca", "Lowest mark", "Marca mínima"), v);
    add(L("Licença", "License", "Licencia"), "GPLv3+");
    Rolagem r;
    lista(tit, r);
}

// Recuperação (9.12, 2026-12-23): só o sistema (contas, apps e arquivos ficam) ou tudo. Quem
// apaga é core/recuperacao.h.
bool senhaDaRecuperacao(const char* tit, int vezes) {
    if (!eu().temSenha) return true;
    for (int vez = 0; vez < vezes; vez++) {
        char s[33] = "";
        if (!pedirTexto(tit, vez ? idioma::tr(idioma::T::Repetir) : idioma::tr(idioma::T::Senha), s, 32, true,
                        false, nullptr, vez > 0))
            return false;
        const bool ok = contas::conferirSenha(g_conta, s);
        memset(s, 0, sizeof(s));
        if (!ok) { aviso(popup::Categoria::Erro, idioma::tr(idioma::T::SenhaIncorreta), idioma::tr(idioma::T::SenhaNaoConfere)); return false; }
    }
    return true;
}

void restaurarSistema(const char* tit) {
    if (popup::mostrar(popup::Categoria::Decisao, tit,
                       L("O sistema é conferido e as configurações voltam ao padrão. As contas, os apps, os documentos e as redes ficam. O aparelho vai reiniciar. Continuar?",
                         "The system is checked and the settings go back to default. Accounts, apps, documents and networks are kept. The device will restart. Continue?",
                         "El sistema se comprueba y los ajustes vuelven al valor inicial. Las cuentas, las apps, los documentos y las redes se conservan. El equipo se reiniciará. ¿Continuar?"))
        != popup::Escolha::Sim) return;
    if (!senhaDaRecuperacao(tit, 1)) return;
    tela_setup::progresso::abrir(su_restaurar, L("Restaurando", "Restoring", "Restaurando"));
    if (!recuperacao::restaurarSistema(tela_setup::progresso::passo)) {
        aviso(popup::Categoria::Erro, tit,
              L("O sistema gravado no aparelho está com defeito e nada foi mudado. Instale o Aurium de novo pelo computador.",
                "The system stored on the device is damaged and nothing was changed. Install Aurium again from the computer.",
                "El sistema grabado en el equipo está dañado y no se cambió nada. Instala Aurium de nuevo desde el ordenador."));
        return;
    }
    tela_setup::progresso::fim();
    ESP.restart();
}

void apagarTudo(const char* tit) {
    if (popup::mostrar(popup::Categoria::Alerta, tit,
                       L("Tudo será apagado: contas, apps, documentos e redes.",
                         "Everything will be erased: accounts, apps, documents and networks.",
                         "Se borrará todo: cuentas, apps, documentos y redes.")) != popup::Escolha::Sim)
        return;
    if (!senhaDaRecuperacao(tit, 2)) return;
    // Um código de 4 caracteres, sem os fáceis de confundir (0 e O, 1, I e L).
    static const char ALFABETO[] = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
    char codigo[5];
    for (int i = 0; i < 4; i++) codigo[i] = ALFABETO[esp_random() % (sizeof(ALFABETO) - 1)];
    codigo[4] = 0;
    char dica[48];
    snprintf(dica, sizeof(dica), L("Digite o código %s", "Type the code %s", "Escribe el código %s"), codigo);
    char digitado[8] = "";
    if (!pedirTexto(tit, L("Código", "Code", "Código"), digitado, 4, false, false, dica)) return;
    for (char* p = digitado; *p; p++) *p = toupper(*p);
    if (strcmp(digitado, codigo)) {
        aviso(popup::Categoria::Erro, tit, L("O código não confere.", "The code does not match.", "El código no coincide."));
        return;
    }
    tela_setup::progresso::abrir(su_restaurar, L("Apagando tudo", "Erasing everything", "Borrando todo"));
    recuperacao::apagarTudo(tela_setup::progresso::passo);
    tela_setup::progresso::fim();
    ESP.restart();
}

void itemRecuperacao(const char* tit) {
    Rolagem r;
    for (;;) {
        novaLista();
        add(L("Restaurar só o sistema", "Restore only the system", "Restaurar solo el sistema"));
        add(L("Apagar tudo e restaurar", "Erase everything and restore", "Borrar todo y restaurar"));
        const int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) restaurarSistema(tit);
        else apagarTudo(tit);
        if (g_sair) return;
    }
}

// Registro de uso (core/registro.h): uma planilha para abrir no PC, nos Documentos da conta. Tem
// o que todas as contas fizeram: só administrador.
void salvarRegistro(const char* tit) {
    namespace cam = app_pastas::caminhos;
    char pasta[120], c[180], nome[48];
    cam::documentos(pasta, sizeof(pasta));
    if (relogio::acertado()) {
        const time_t agora = time(nullptr);
        struct tm m;
        localtime_r(&agora, &m);
        strftime(nome, sizeof(nome), "registro-%Y%m%d-%H%M%S.csv", &m);
    } else {
        for (int i = 1; i < 1000; i++) {
            snprintf(nome, sizeof(nome), "registro-%d.csv", i);
            snprintf(c, sizeof(c), "%s/%s", pasta, nome);
            if (!cam::existe(c)) break;
        }
    }
    snprintf(c, sizeof(c), "%s/%s", pasta, nome);
    // Em UTF-16 ele ocupa o dobro: no C: tem que sobrar espaço para o sistema.
    const bool cabe = hal::sdMontado() || drives::cTotal() - drives::cUsado() > 400 * 1024;
    File f = cabe ? cam::abrir(c, FILE_WRITE) : File();
    const int n = f ? registro::exportar(f) : -1;
    if (f) f.close();
    if (n < 0 && cabe) cam::apagarTudo(c);
    char msg[220];
    if (n >= 0)
        snprintf(msg, sizeof(msg), L("%d linhas salvas em Documentos, no arquivo %s. Ele abre no Excel.",
                                     "%d lines saved in Documents, in the file %s. It opens in Excel.",
                                     "%d líneas guardadas en Documentos, en el archivo %s. Se abre en Excel."), n, nome);
    else
        strlcpy(msg, L("Não foi possível salvar. Veja se há espaço no disco.", "Could not save. Check the free space.",
                       "No se pudo guardar. Revisa el espacio libre."), sizeof(msg));
    popup::mostrar(n >= 0 ? popup::Categoria::Sucesso : popup::Categoria::Erro, tit, msg);
}

void itemSistema(const char* tit) {
    Rolagem r;
    config::Aparelho& a = config::aparelho();
    for (;;) {
        const char* sDisp = L("Sobre o dispositivo", "About device", "Acerca del dispositivo");
        const char* sAur = L("Sobre o Aurium", "About Aurium", "Acerca de Aurium");
        const char* dev = L("Modo desenvolvedor", "Developer mode", "Modo desarrollador");
        const char* rec = L("Recuperação", "Recovery", "Recuperación");
        const char* reg = L("Salvar registro de uso", "Save activity log", "Guardar registro de uso");
        novaLista();
        add(sDisp);
        add(sAur);
        if (eu().admin) {  // só administrador (9.13)
            add(reg);
            add(dev, "", a.modoDesenvolvedor);
            add(rec);
        }
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) sobreDispositivo(sDisp);
        else if (e == 1) sobreAurium(sAur);
        else if (e == 2) salvarRegistro(reg);
        else if (e == 3) alternarDesenvolvedor();
        else if (e == 4) itemRecuperacao(rec);
        if (g_sair) return;
    }
}

// ==========================================================================================
// 9.13 Usuários
// ==========================================================================================

const char* nomeTipo(bool admin) {
    return admin ? L("Administrador", "Administrator", "Administrador") : L("Usuário", "User", "Usuario");
}

void minhaConta(const char* tit) {
    Rolagem r;
    for (;;) {
        novaLista();
        add(idioma::tr(idioma::T::Nome), eu().nome);
        add(L("Foto da conta", "Account picture", "Foto de la cuenta"));
        int iSenha = linhasSenha();
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) {
            char nome[24];
            strlcpy(nome, eu().nome, sizeof(nome));
            if (pedirTexto(tit, idioma::tr(idioma::T::Nome), nome, 20, false) && nome[0] && !contas::renomear(g_conta, nome)) naoGravou(tit);
        } else if (e == 1) {
            emConstrucao();  // falta a tela de escolher a foto (ui/avatar.h)
        } else {
            acaoSenha(e - iSenha);
        }
        if (g_sair) return;
    }
}

void criarConta(const char* tit) {
    if (contas::quantidade() >= contas::MAXIMO) return;
    char nome[24] = "";
    if (!pedirTexto(tit, idioma::tr(idioma::T::Nome), nome, 20, false)) return;
    novaLista();
    add(nomeTipo(false));
    add(nomeTipo(true));
    int tipo = escolha(L("Tipo da conta", "Account type", "Tipo de cuenta"), 0);
    if (tipo < 0) return;
    // 9.13: com um administrador sem senha, a conta comum poderá fazer tudo o que ele faz.
    if (tipo == 0) {
        bool adminSemSenha = false;
        for (int i = 0; i < contas::quantidade(); i++) adminSemSenha |= contas::conta(i).admin && !contas::conta(i).temSenha;
        if (adminSemSenha &&
            popup::mostrar(popup::Categoria::Alerta, idioma::tr(idioma::T::Atencao),
                           L("Há um administrador sem senha: esta conta poderá fazer tudo o que ele faz.",
                             "An administrator has no password: this account will be able to do anything.",
                             "Hay un administrador sin contraseña: esta cuenta podrá hacer todo.")) != popup::Escolha::Sim)
            return;
    }
    char senha[33] = "";
    for (;;) {
        if (!pedirTexto(tit, idioma::tr(idioma::T::Senha), senha, 32, true, true, idioma::tr(idioma::T::SenhaRecomendada)))
            return;
        if (!senha[0]) {
            if (popup::mostrar(popup::Categoria::Decisao, idioma::tr(idioma::T::ContinuarSemSenha),
                               idioma::tr(idioma::T::QualquerPessoa)) == popup::Escolha::Sim)
                break;
            if (g_sair) return;
            continue;
        }
        char rep[33] = "";
        if (!pedirTexto(tit, idioma::tr(idioma::T::Repetir), rep, 32, true, false, nullptr, true)) { memset(senha, 0, sizeof(senha)); return; }
        bool iguais = !strcmp(senha, rep);
        memset(rep, 0, sizeof(rep));
        if (iguais) break;
        memset(senha, 0, sizeof(senha));
        aviso(popup::Categoria::Erro, idioma::tr(idioma::T::SenhasNaoConferem), "");
        if (g_sair) return;
    }
    int nova = contas::criar(nome, senha, tipo == 1);
    memset(senha, 0, sizeof(senha));
    if (nova < 0) aviso(popup::Categoria::Erro, tit, L("Não foi possível criar a conta.", "Could not create the account.", "No se pudo crear la cuenta."));
    else aviso(popup::Categoria::Sucesso, tit, contas::conta(nova).nome);
}

void contasDoAparelho(const char* tit) {
    Rolagem r;
    for (;;) {
        const char* criar = L("Criar conta", "Create account", "Crear cuenta");
        novaLista(false);
        for (int i = 0; i < contas::quantidade(); i++) add(contas::conta(i).nome, nomeTipo(contas::conta(i).admin));
        int iCriar = -1;
        if (contas::quantidade() < contas::MAXIMO) { iCriar = g_n; add(criar).atalho = true; }
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == iCriar) { criarConta(criar); if (g_sair) return; continue; }

        const contas::Conta alvo = contas::conta(e);
        const bool ultimoAdmin = alvo.admin && contas::administradores() <= 1;
        novaLista();
        add(alvo.admin ? L("Tornar usuário", "Make user", "Convertir en usuario")
                       : L("Tornar administrador", "Make administrator", "Convertir en administrador"));
        add(L("Excluir", "Delete", "Eliminar"));
        Rolagem r2;
        int a = lista(alvo.nome, r2);
        if (a == 0) {
            if (!ultimoAdmin) {
                if (!contas::definirAdmin(e, !alvo.admin)) naoGravou(alvo.nome);
            } else
                aviso(popup::Categoria::Erro, alvo.nome,
                      L("Precisa sobrar pelo menos um administrador.", "At least one administrator must remain.",
                        "Debe quedar al menos un administrador."));
        } else if (a == 1) {
            if (e == g_conta) {
                aviso(popup::Categoria::Erro, alvo.nome,
                      L("Você não pode excluir a sua própria conta.", "You cannot delete your own account.",
                        "No puedes eliminar tu propia cuenta."));
            } else if (ultimoAdmin) {
                aviso(popup::Categoria::Erro, alvo.nome,
                      L("Precisa sobrar pelo menos um administrador.", "At least one administrator must remain.",
                        "Debe quedar al menos un administrador."));
            } else if (popup::mostrar(popup::Categoria::Decisao, L("Excluir a conta?", "Delete the account?", "¿Eliminar la cuenta?"),
                                      L("Os documentos e os dados dela serão apagados.", "Its documents and data will be erased.",
                                        "Se borrarán sus documentos y datos.")) == popup::Escolha::Sim) {
                char meuId[24];
                strlcpy(meuId, eu().id, sizeof(meuId));
                if (contas::apagar(e)) {
                    // Os índices andam: acha a conta atual de novo pelo id.
                    for (int i = 0; i < contas::quantidade(); i++) if (!strcmp(contas::conta(i).id, meuId)) g_conta = i;
                    r.foco = 0;
                }
            }
        }
        if (g_sair) return;
        // Se a própria conta deixou de ser administrador, esta tela some.
        if (!eu().admin) return;
    }
}

void itemUsuarios(const char* tit) {
    Rolagem r;
    for (;;) {
        const char* minha = L("Minha conta", "My account", "Mi cuenta");
        const char* todas = L("Contas do aparelho", "Device accounts", "Cuentas del equipo");
        novaLista();
        add(minha, eu().nome);
        if (eu().admin) add(todas);
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) minhaConta(minha);
        else contasDoAparelho(todas);
        if (g_sair) return;
    }
}

// ==========================================================================================
// Menu principal
// ==========================================================================================

enum Item { BT, WIFI, PERS, BATERIA, APPS, DATA, IDIOMA, ACESS, SOM, TELA, ENTRADAS, ARMAZ, UPDATE, SISTEMA, USUARIOS, N_ITENS };

const char* nomeItem(int i) {
    switch (i) {
        case BT: return "Bluetooth";
        case WIFI: return "Wi-Fi";
        case PERS: return L("Personalizar", "Personalize", "Personalizar");
        case BATERIA: return L("Bateria", "Battery", "Batería");
        case APPS: return L("Apps", "Apps", "Apps");
        case DATA: return L("Data e hora", "Date and time", "Fecha y hora");
        case IDIOMA: return L("Região e idioma", "Region and language", "Región e idioma");
        case ACESS: return L("Acessibilidade", "Accessibility", "Accesibilidad");
        case SOM: return L("Volume", "Volume", "Volumen");
        case TELA: return L("Tela e bloqueio", "Display and lock", "Pantalla y bloqueo");
        case ENTRADAS: return L("Teclado e mouse", "Keyboard and mouse", "Teclado y ratón");
        case ARMAZ: return L("Armazenamento", "Storage", "Almacenamiento");
        case UPDATE: return "Aurium Update";
        case SISTEMA: return L("Sistema", "System", "Sistema");
        default: return L("Usuários", "Users", "Usuarios");
    }
}

const uint8_t* iconeItem(int i) {
    static const uint8_t* const ICONES[N_ITENS] = {cf_bluetooth, cf_wifi, cf_personalizar, cf_bateria, cf_apps, cf_data,
                                                    cf_idioma, cf_acess, cf_som, cf_tela, cf_entradas, cf_armaz,
                                                    cf_update, cf_sistema, cf_usuarios};
    return i >= 0 && i < N_ITENS ? ICONES[i] : nullptr;
}

}  // namespace

static_assert(WIFI == ITEM_WIFI && SOM == ITEM_VOLUME && TELA == ITEM_TELA && UPDATE == ITEM_UPDATE && BT == ITEM_BLUETOOTH, "itens de abertura direta");

// Minimizar (seção 7): /usuarios/<conta>/tmp/configuracoes/state.json guarda o item em que
// a janela estava (-1: o menu principal). Os abertos só listam apps com esse arquivo.
void pastaEstado(char* out, size_t tam) { snprintf(out, tam, "/usuarios/%s/tmp/configuracoes", config::idConta()); }

void salvarMinimizado(int item) {
    char pasta[80], arq[100];
    pastaEstado(pasta, sizeof(pasta));
    snprintf(arq, sizeof(arq), "%s/state.json", pasta);
    arquivos::criarPastas(pasta);
    fs::FS& fs = drives::de(arq);
    File f = fs.open(arq, FILE_WRITE);
    if (!f) { Serial.println("[config] nao gravou o estado"); return; }
    f.printf("{\"item\":%d}", item);
    f.close();
    Serial.printf("[config] minimizada em %s (item %d, %s)\n", arq, item, drives::existe(arq) ? "gravado" : "NAO gravado");
}

// -2 sem estado salvo.
int lerMinimizado() {
    char arq[100];
    pastaEstado(arq, sizeof(arq));
    strlcat(arq, "/state.json", sizeof(arq));
    if (!drives::montado(arq) || !drives::existe(arq)) return -2;
    File f = drives::de(arq).open(arq, FILE_READ);
    if (!f) return -2;
    char b[32] = "";
    f.readBytes(b, sizeof(b) - 1);
    f.close();
    const char* p = strchr(b, ':');
    const int item = p ? atoi(p + 1) : -1;
    return item >= -1 && item < N_ITENS ? item : -1;
}

void apagarMinimizado() {
    char pasta[80];
    pastaEstado(pasta, sizeof(pasta));
    if (drives::montado(pasta) && drives::existe(pasta)) arquivos::apagarRecursivo(pasta);
    tarefas::remover(config::idConta(), "configuracoes");
}

Saida executar(int& conta, int direto) {
    g_conta = conta;
    g_digitando = 0;
    g_sair = false;
    g_saida = Saida::Fechar;
    g_nTrilha = 0;
    g_l = new (std::nothrow) Linha[MAX_LINHAS];
    if (!g_l) return Saida::Fechar;
    struct Soltar { ~Soltar() { delete[] g_l; g_l = nullptr; } } soltar;
    Serial.println("[config] Configuracoes abertas");
    barra::definirJanela(true);
    Rolagem r;
    // Voltando de minimizado (Enter no ícone dos abertos ou no app): reabre o item de antes.
    int voltarEm = direto < 0 ? lerMinimizado() : -2;
    if (voltarEm < 0) voltarEm = -1;
    int ultimo = -1;
    for (;;) {
        int e = direto;
        if (voltarEm >= 0) { e = voltarEm; voltarEm = -1; r.foco = e; }
        if (e < 0) {
            novaLista();
            for (int i = 0; i < N_ITENS; i++) add(nomeItem(i)).icone = iconeItem(i);
            e = lista(nullptr, r, true);
            if (e < 0) break;
        }
        const char* tit = nomeItem(e);
        ultimo = e;
        g_nTrilha = 0;
        switch (e) {
            case BT: itemBluetooth(tit); break;
            case WIFI: itemWifi(tit); break;
            case PERS: itemPersonalizar(tit); break;
            case BATERIA: itemBateria(tit); break;
            case APPS: itemAplicativos(tit); break;
            case DATA: itemDataHora(tit); break;
            case IDIOMA: itemIdioma(); break;
            case ACESS: itemAcessibilidade(tit); break;
            case SOM: itemSom(tit); break;
            case TELA: itemTela(tit); break;
            case ENTRADAS: itemEntradas(tit); break;
            case ARMAZ: itemArmazenamento(tit); break;
            case UPDATE: itemUpdate(tit); break;
            case SISTEMA: itemSistema(tit); break;
            case USUARIOS: itemUsuarios(tit); break;
        }
        if (g_sair || direto >= 0) break;
        ultimo = -1;
    }
    barra::definirJanela(false);
    barra::definirFoco({});
    if (g_saida == Saida::Minimizar) {
        salvarMinimizado(ultimo);
        char resumo[64];
        snprintf(resumo, sizeof(resumo), L("Em %s", "In %s", "En %s"),
                 ultimo >= 0 ? nomeItem(ultimo) : L("Configurações", "Settings", "Ajustes"));
        tarefas::registrar(config::idConta(), "configuracoes", resumo);
    } else if (g_saida == Saida::Fechar && direto < 0) {  // aberta direto (Volume): não mexe na janela minimizada
        apagarMinimizado();
    }
    conta = g_conta;
    Serial.printf("[config] Configuracoes fechadas (%s)\n", g_saida == Saida::Bloquear ? "bloquear"
                                                             : g_saida == Saida::Minimizar ? "minimizar" : "fechar");
    return g_saida;
}

}  // namespace configuracoes

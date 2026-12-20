#include "app_configuracoes.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <functional>
#include "esp_task_wdt.h"
#include "../core/apps.h"
#include "../core/arquivos.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/fusos.h"
#include "../core/idioma.h"
#include "../core/relogio.h"
#include "../core/sistema.h"
#include "../core/wifi.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "barra.h"
#include "campo.h"
#include "popup.h"
#include "seletor.h"
#include "texto.h"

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

// Cores (seção 9, "Layout e controles"), pelo tema da conta.
constexpr uint16_t AZUL = 0x0476;   // #008EB5
constexpr uint16_t CINZA = 0xA514;  // #A1A1A1
bool escuro() { return config::conta().temaEscuro; }
uint16_t corFundo() { return escuro() ? 0x3186 : 0xE73C; }
uint16_t corTexto() { return escuro() ? 0xE73C : 0x3186; }
uint16_t corValor() { return escuro() ? 0xA514 : 0x83EF; }
Fundo fundoTela() { return Fundo::cor(corFundo()); }

int g_conta = 0;
bool g_sair = false;
Saida g_saida = Saida::Fechar;

const contas::Conta& eu() { return contas::conta(g_conta); }

// Espera a próxima tecla normal. Trata os atalhos do sistema e o bloqueio por tempo.
// Devolve false quando o app tem de fechar (g_sair).
bool esperar(teclado::Evento& ev, const std::function<void()>& enquanto = nullptr) {
    for (;;) {
        if (g_sair) return false;
        sistema::tick();
        if (sistema::bloqueioPendente()) {
            g_sair = true;
            g_saida = Saida::Bloquear;
            return false;
        }
        barra::atualizar();
        if (enquanto) enquanto();
        while (teclado::proximo(ev)) {
            if (ev.tipo == teclado::Tipo::Atalho) {
                if (ev.c == 'l') { g_sair = true; g_saida = Saida::Bloquear; return false; }
                if (ev.c == 'h' || ev.c == 'q') { g_sair = true; g_saida = Saida::Fechar; return false; }
                continue;
            }
            if (ev.tipo == teclado::Tipo::Tecla) return true;
        }
    }
}

bool voltar(const teclado::Evento& ev) { return ev.ehEsc() || ev.tecla == Tecla::Del; }

void limparTela() {
    hal::tela().fillRect(0, 15, 240, 120, corFundo());
    barra::desenhar();
}

void titulo(const char* t) { texto::desenhar(fundoTela(), Fonte::R18, t, 10, 20, corTexto()); }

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
};

constexpr int MAX_LINHAS = 40;
Linha g_l[MAX_LINHAS];
int g_n = 0;

void novaLista() { g_n = 0; }
Linha& add(const char* rotulo, const char* valor = "", int8_t chave = -1) {
    Linha& l = g_l[g_n < MAX_LINHAS ? g_n++ : MAX_LINHAS - 1];
    l = Linha();
    strlcpy(l.rotulo, rotulo, sizeof(l.rotulo));
    strlcpy(l.valor, valor ? valor : "", sizeof(l.valor));
    l.chave = chave;
    return l;
}

struct Rolagem { int foco = 0, topo = 0; };

constexpr int TOPO_MENU[4] = {22, 48, 74, 100};  // menu principal: Roboto 18
constexpr int TOPO_SUB[4] = {45, 64, 83, 102};   // submenu: Roboto 14

void desenharChave(int cy, bool ligada) {
    auto& t = hal::tela();
    t.fillRoundRect(208, cy - 6, 22, 12, 6, ligada ? AZUL : CINZA);
    t.fillCircle(ligada ? 224 : 214, cy, 4, 0xFFFF);
}

void desenharCheck(int cy) {
    auto& t = hal::tela();
    for (int d = 0; d < 2; d++) {  // duas linhas de 2 px
        t.drawLine(219, cy + d, 222, cy + 3 + d, AZUL);
        t.drawLine(222, cy + 3 + d, 229, cy - 4 + d, AZUL);
    }
}

int ultimoSelecionavel() {
    int u = g_n - 1;
    while (u > 0 && g_l[u].status) u--;
    return u;
}

void desenharLinhas(Rolagem& r, bool principal) {
    const int* tops = principal ? TOPO_MENU : TOPO_SUB;
    const Fonte f = principal ? Fonte::R18 : Fonte::R14;
    hal::tela().fillRect(0, tops[0] - 3, 240, 135 - (tops[0] - 3), corFundo());
    if (r.foco < r.topo) r.topo = r.foco;
    if (r.foco >= r.topo + 4) r.topo = r.foco - 3;
    const Fundo fd = fundoTela();
    for (int v = 0; v < 4; v++) {
        int i = r.topo + v;
        if (i >= g_n) break;
        const Linha& l = g_l[i];
        const int t = tops[v];
        const int cy = principal ? t + 9 : t + 8;
        int fimRotulo = 230;
        if (l.chave >= 0) fimRotulo = 200;
        else if (l.marcado) fimRotulo = 212;
        else if (l.valor[0]) fimRotulo = 150;
        char buf[64];
        cortar(f, l.rotulo, buf, sizeof(buf), fimRotulo - 24);
        texto::Caixa cx = texto::desenhar(fd, f, buf, 24, t, l.status ? corValor() : corTexto());
        if (l.chave >= 0) desenharChave(cy, l.chave);
        else if (l.marcado) desenharCheck(cy);
        else if (l.valor[0]) {
            cortar(Fonte::R14, l.valor, buf, sizeof(buf), 230 - (cx.x + cx.w + 8));
            texto::desenhar(fd, Fonte::R14, buf, 230, principal ? t + 2 : t, corValor(), Alinha::Direita);
        }
        if (i == r.foco) seletor::desenhar(24, t, f, true, corFundo());
    }
}

// Mostra a lista g_l. Devolve o índice escolhido com Enter, -1 com Esc/Del e -2 ao sair.
// 'atualizar' (opcional) é chamado a cada volta; se devolver true, a lista foi refeita.
int lista(const char* tit, Rolagem& r, bool principal = false,
          const std::function<bool()>& atualizar = nullptr) {
    limparTela();
    if (tit) titulo(tit);
    if (r.foco > ultimoSelecionavel()) r.foco = ultimoSelecionavel();
    if (r.foco < 0) r.foco = 0;
    desenharLinhas(r, principal);
    for (;;) {
        teclado::Evento ev;
        bool ok = esperar(ev, [&] {
            if (atualizar && atualizar()) {
                if (r.foco > ultimoSelecionavel()) r.foco = ultimoSelecionavel();
                desenharLinhas(r, principal);
            }
        });
        if (!ok) return -2;
        if (voltar(ev)) return -1;
        if (g_n == 0) continue;
        if (ev.tecla == Tecla::Cima && r.foco > 0) { r.foco--; desenharLinhas(r, principal); }
        else if (ev.tecla == Tecla::Baixo && r.foco < ultimoSelecionavel()) { r.foco++; desenharLinhas(r, principal); }
        else if (ev.tecla == Tecla::Enter && !g_l[r.foco].status) return r.foco;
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

// Barra (volume, brilho): ↑/→ aumentam e ↓/← diminuem 10%, com o efeito na hora.
void barraValor(const char* tit, uint8_t& valor, int minimo, const std::function<void(uint8_t)>& aplicar) {
    limparTela();
    titulo(tit);
    texto::Caixa cx;
    auto desenhar = [&] {
        auto& t = hal::tela();
        t.fillRect(20, 70, 200, 8, CINZA);
        t.fillRect(20, 70, 200 * valor / 100, 8, AZUL);
        char v[8];
        snprintf(v, sizeof(v), "%d%%", valor);
        cx = texto::trocar(fundoTela(), cx, Fonte::R18, v, 120, 88, corTexto(), Alinha::Centro);
    };
    desenhar();
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev)) break;
        if (voltar(ev) || ev.tecla == Tecla::Enter) break;
        int novo = valor;
        if (ev.tecla == Tecla::Cima || ev.tecla == Tecla::Direita) novo += 10;
        else if (ev.tecla == Tecla::Baixo || ev.tecla == Tecla::Esquerda) novo -= 10;
        else continue;
        novo = constrain(novo, minimo, 100);
        if (novo == valor) continue;
        valor = novo;
        aplicar(valor);
        desenhar();
    }
    config::salvar();
}

// Pede um texto. Devolve true com Enter (e texto não vazio, a não ser com vazioOk).
bool pedirTexto(const char* tit, const char* rotulo, char* destino, int max, bool mascara,
                bool vazioOk = false, const char* dica = nullptr) {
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
    limparTela();
    titulo(tit);
    campo::desenharCampo(c);
    if (dica) texto::desenhar(fundoTela(), Fonte::R12, dica, 120, 96, corValor(), Alinha::Centro);
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev, [&] { campo::piscar(c); })) { c.limpar(); return false; }
        if (ev.ehEsc()) { c.limpar(); return false; }
        if (ev.tecla == Tecla::Enter) {
            if (c.tam == 0 && !vazioOk) continue;
            strlcpy(destino, c.buf, max + 1);
            c.limpar();
            return true;
        }
        campo::editar(c, ev);
    }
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
        if (!pedirTexto(tit, idioma::tr(idioma::T::Repetir), b, 32, true)) { memset(a, 0, sizeof(a)); return false; }
        bool iguais = !strcmp(a, b);
        if (iguais) strlcpy(saida, a, 33);
        memset(a, 0, sizeof(a));
        memset(b, 0, sizeof(b));
        if (iguais) return true;
        aviso(popup::Categoria::Erro, idioma::tr(idioma::T::SenhasNaoConferem), "");
        if (g_sair) return false;
    }
}

void criarSenha() {
    const char* tit = L("Criar senha", "Create password", "Crear contraseña");
    char nova[33];
    if (!pedirNova(tit, nova)) return;
    contas::definirSenha(g_conta, nova);
    memset(nova, 0, sizeof(nova));
    aviso(popup::Categoria::Sucesso, tit, L("Senha criada.", "Password created.", "Contraseña creada."));
}

void alterarSenha() {
    const char* tit = L("Alterar senha", "Change password", "Cambiar contraseña");
    if (!conferirAtual(tit)) return;
    char nova[33];
    if (!pedirNova(tit, nova)) return;
    contas::definirSenha(g_conta, nova);
    memset(nova, 0, sizeof(nova));
    aviso(popup::Categoria::Sucesso, tit, L("Senha alterada.", "Password changed.", "Contraseña cambiada."));
}

void removerSenha() {
    const char* tit = L("Remover senha", "Remove password", "Quitar contraseña");
    if (!conferirAtual(tit)) return;
    if (popup::mostrar(popup::Categoria::Decisao, L("Remover a senha?", "Remove the password?", "¿Quitar la contraseña?"),
                       L("Qualquer pessoa poderá usar a conta.", "Anyone will be able to use the account.",
                         "Cualquier persona podrá usar la cuenta.")) != popup::Escolha::Sim)
        return;
    contas::definirSenha(g_conta, nullptr);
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

void itemBluetooth(const char* tit) {
    Rolagem r;
    for (;;) {
        novaLista();
        add("Bluetooth", "", 0);
        if (lista(tit, r) < 0) return;
        emConstrucao();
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

void redesDisponiveis() {
    const char* tit = L("Redes disponíveis", "Available networks", "Redes disponibles");
    wifi::iniciarBusca();
    Rolagem r;
    bool buscando = true;
    auto montar = [&] {
        novaLista();
        for (int i = 0; i < wifi::quantidadeRedes(); i++) {
            const wifi::Rede& n = wifi::rede(i);
            const char* conectada = wifi::conectadaEm();
            add(n.ssid, conectada && !strcmp(conectada, n.ssid) ? L("Conectada", "Connected", "Conectada")
                        : n.aberta ? L("Aberta", "Open", "Abierta") : "");
        }
        if (buscando) add(idioma::tr(idioma::T::BuscandoRedes)).status = true;
        else if (g_n == 0) add(L("Nenhuma rede encontrada", "No networks found", "No se encontraron redes")).status = true;
    };
    montar();
    for (;;) {
        int e = lista(tit, r, false, [&] {
            if (buscando && !wifi::buscando()) { buscando = false; montar(); return true; }
            return false;
        });
        if (e < 0) return;
        if (e >= wifi::quantidadeRedes()) continue;
        const wifi::Rede n = wifi::rede(e);
        if (n.aberta) {
            if (conectarRede(n.ssid, nullptr)) return;
        } else {
            char senha[65] = "";
            // Como no setup: o último caractere fica visível por 2 s (seção 10, tela 3).
            campo::Campo c;
            c.rotulo = idioma::tr(idioma::T::Senha);
            c.max = 63;
            c.mascara = true;
            c.revelar = true;
            c.y = 55;
            c.fundo = fundoTela();
            c.corRotulo = corTexto();
            limparTela();
            titulo(n.ssid);
            campo::desenharCampo(c);
            bool enviar = false;
            for (;;) {
                teclado::Evento ev;
                if (!esperar(ev, [&] { campo::piscar(c); })) break;
                if (ev.ehEsc()) break;
                if (ev.tecla == Tecla::Enter && c.tam > 0) { strlcpy(senha, c.buf, sizeof(senha)); enviar = true; break; }
                campo::editar(c, ev);
            }
            c.limpar();
            if (g_sair) return;
            bool ok = enviar && conectarRede(n.ssid, senha);
            memset(senha, 0, sizeof(senha));
            if (ok) return;
        }
        if (g_sair) return;
        montar();
    }
}

void redesSalvas() {
    const char* tit = L("Redes salvas", "Saved networks", "Redes guardadas");
    Rolagem r;
    for (;;) {
        novaLista();
        char ssid[33];
        for (int i = 0; wifi::redeSalva(i, ssid); i++) add(ssid);
        if (g_n == 0) add(L("Nenhuma rede salva", "No saved networks", "No hay redes guardadas")).status = true;
        int e = lista(tit, r);
        if (e < 0 || !wifi::redeSalva(e, ssid)) return;
        novaLista();
        add(L("Esquecer", "Forget", "Olvidar"));
        add(L("Subir", "Move up", "Subir"));
        add(L("Descer", "Move down", "Bajar"));
        Rolagem r2;
        int a = lista(ssid, r2);
        if (a == 0) {
            if (popup::mostrar(popup::Categoria::Decisao, L("Esquecer a rede?", "Forget the network?", "¿Olvidar la red?"),
                               ssid) == popup::Escolha::Sim)
                wifi::esquecerRede(e);
        } else if (a == 1 && e > 0) { wifi::moverRede(e, -1); r.foco = e - 1; }
        else if (a == 2) { wifi::moverRede(e, +1); r.foco = e + 1; }
        if (g_sair) return;
    }
}

void itemWifi(const char* tit) {
    Rolagem r;
    config::Aparelho& a = config::aparelho();
    for (;;) {
        novaLista();
        add("Wi-Fi", "", a.wifiLigado);
        if (a.wifiLigado) {
            const char* conectada = wifi::conectadaEm();
            add(L("Redes disponíveis", "Available networks", "Redes disponibles"), conectada ? conectada : "");
            char n[8];
            snprintf(n, sizeof(n), "%d", wifi::redesSalvas());
            add(L("Redes salvas", "Saved networks", "Redes guardadas"), n);
        }
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) {
            a.wifiLigado = !a.wifiLigado;
            config::salvar();
            if (a.wifiLigado) wifi::conectarSalvas();
            else wifi::desligar();
        } else if (e == 1) redesDisponiveis();
        else redesSalvas();
        if (g_sair) return;
    }
}

// ==========================================================================================
// 9.3 Personalizar
// ==========================================================================================

struct OpcaoCor { const char* nome[3]; int32_t cor; };
const OpcaoCor FUNDOS[] = {
    {{"Padrão", "Default", "Predeterminado"}, config::COR_PADRAO},
    {{"Azul", "Blue", "Azul"}, 0x0476},
    {{"Verde", "Green", "Verde"}, 0x2BE6},
    {{"Roxo", "Purple", "Morado"}, 0x68D3},
    {{"Grafite", "Graphite", "Grafito"}, 0x3186},
    {{"Preto", "Black", "Negro"}, 0x0000},
};
const OpcaoCor BARRAS[] = {
    {{"Azul (padrão)", "Blue (default)", "Azul (predeterminado)"}, 0x0476},
    {{"Branco", "White", "Blanco"}, 0xFFFF},
    {{"Cinza claro", "Light gray", "Gris claro"}, 0xE73C},
    {{"Grafite", "Graphite", "Grafito"}, 0x3186},
    {{"Preto", "Black", "Negro"}, 0x0000},
};

const char* nomeCor(const OpcaoCor* ops, int n, int32_t cor) {
    for (int i = 0; i < n; i++) if (ops[i].cor == cor) return ops[i].nome[idioma::indice()];
    return "?";
}

int32_t escolherCor(const char* tit, const OpcaoCor* ops, int n, int32_t atual) {
    novaLista();
    int sel = 0;
    for (int i = 0; i < n; i++) {
        add(ops[i].nome[idioma::indice()]);
        if (ops[i].cor == atual) sel = i;
    }
    int e = escolha(tit, sel);
    return e < 0 ? atual : ops[e].cor;
}

void itemPersonalizar(const char* tit) {
    Rolagem r;
    config::Conta& c = config::conta();
    constexpr int NF = sizeof(FUNDOS) / sizeof(FUNDOS[0]), NB = sizeof(BARRAS) / sizeof(BARRAS[0]);
    for (;;) {
        const char* fArea = L("Fundo da área de trabalho", "Desktop background", "Fondo del escritorio");
        const char* fBloq = L("Wallpaper de bloqueio", "Lock screen wallpaper", "Fondo de bloqueo");
        const char* fBarra = L("Cor da barra superior", "Top bar color", "Color de la barra");
        novaLista();
        add(fArea, nomeCor(FUNDOS, NF, c.fundoArea));
        add(fBloq, nomeCor(FUNDOS, NF, c.fundoBloqueio));
        add(L("Porcentagem da bateria", "Battery percentage", "Porcentaje de batería"), "", c.porcentagem);
        add(L("Tema escuro", "Dark theme", "Tema oscuro"), "", c.temaEscuro);
        add(fBarra, nomeCor(BARRAS, NB, c.corBarra));
        int e = lista(tit, r);
        if (e < 0) return;
        switch (e) {
            case 0: c.fundoArea = escolherCor(fArea, FUNDOS, NF, c.fundoArea); break;
            case 1: c.fundoBloqueio = escolherCor(fBloq, FUNDOS, NF, c.fundoBloqueio); break;
            case 2: c.porcentagem = !c.porcentagem; break;
            case 3: c.temaEscuro = !c.temaEscuro; break;
            case 4: c.corBarra = (uint16_t)escolherCor(fBarra, BARRAS, NB, c.corBarra); break;
        }
        config::salvarConta();
        if (g_sair) return;
    }
}

// ==========================================================================================
// 9.4 Aplicativos
// ==========================================================================================

void itemAplicativos(const char* tit) {
    Rolagem r;
    for (;;) {
        novaLista();
        for (int i = 0; i < apps::quantidade(); i++) add(apps::nome(i));
        if (lista(tit, r) < 0) return;
        emConstrucao();  // Buscar atualização, Desinstalar e Idioma do app vêm com o motor de apps
        if (g_sair) return;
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
    for (;;) {
        campo::Campo& c = ativo == 0 ? data : hora;
        teclado::Evento ev;
        if (!esperar(ev, [&] { campo::piscar(c); })) return;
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
            ativo = relogio::acertar(ano, mes, dia, 0, 0) ? 1 : 0;  // (só confere a data)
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
            novaLista();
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

void itemSom(const char* tit) {
    barraValor(tit, config::aparelho().volume, 0, [](uint8_t v) {
        hal::volume(v);
        hal::bip();
    });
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
        if (e == 0) barraValor(brilho, a.brilho, 10, [](uint8_t v) { sistema::definirBrilho(v * 255 / 100); });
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

uint64_t tamanhoPasta(const char* caminho) {
    File d = SD.open(caminho);
    if (!d) return 0;
    if (!d.isDirectory()) { uint64_t s = d.size(); d.close(); return s; }
    uint64_t total = 0;
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
        esp_task_wdt_reset();
        if (f.isDirectory()) {
            String p = f.path();
            f.close();
            total += tamanhoPasta(p.c_str());
        } else {
            total += f.size();
            f.close();
        }
    }
    d.close();
    return total;
}

void itemArmazenamento(const char* tit) {
    if (!hal::sdMontado()) {
        aviso(popup::Categoria::Erro, tit, L("Cartão SD não encontrado.", "SD card not found.", "No se encontró la tarjeta SD."));
        return;
    }
    mensagem(tit, L("Calculando…", "Calculating…", "Calculando…"));
    uint32_t t0 = millis();
    esp_task_wdt_reset();
    const uint64_t total = SD.totalBytes();
    esp_task_wdt_reset();
    const uint64_t usado = SD.usedBytes();
    const uint64_t sistemaB = tamanhoPasta("/system");
    const uint64_t appsB = tamanhoPasta("/apps");
    const uint64_t docsB = tamanhoPasta("/usuarios");
    const uint64_t soma = sistemaB + appsB + docsB;
    const uint64_t outrosB = usado > soma ? usado - soma : 0;
    const uint64_t livre = total > usado ? total - usado : 0;
    Serial.printf("[armazenamento] calculado em %lu ms\n", millis() - t0);

    struct Cat { const char* nome; uint64_t b; uint16_t cor; };
    const Cat cats[5] = {
        {L("Sistema", "System", "Sistema"), sistemaB, AZUL},
        {L("Apps", "Apps", "Apps"), appsB, 0xFE00},
        {L("Documentos", "Documents", "Documentos"), docsB, 0x4508},
        {L("Outros", "Other", "Otros"), outrosB, CINZA},
        {L("Livre", "Free", "Libre"), livre, (uint16_t)(escuro() ? 0x528A : 0xFFFF)},
    };
    const char* ops[2] = {L("Gerenciador de tarefas", "Task manager", "Administrador de tareas"),
                          L("Armazenamento USB", "USB storage", "Almacenamiento USB")};
    constexpr int TOPO_OP[2] = {101, 118};
    int foco = 0;

    auto marcador = [&] {
        for (int i = 0; i < 2; i++) {
            int t = TOPO_OP[i];
            seletor::desenhar(24, t, Fonte::R14, i == foco, corFundo());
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
            int lx = i % 2 ? 125 : 20, ly = i < 2 ? 60 : 73;
            t.fillRect(lx, ly + 3, 8, 8, cats[i].cor);
            formatarBytes(cats[i].b, tam, sizeof(tam));
            snprintf(linha, sizeof(linha), "%s %s", cats[i].nome, tam);
            texto::desenhar(fd, Fonte::R12, linha, lx + 11, ly, corTexto());
        }
        char l1[16], l2[16];
        formatarBytes(livre, l1, sizeof(l1));
        formatarBytes(total, l2, sizeof(l2));
        snprintf(linha, sizeof(linha), L("Livre: %s de %s", "Free: %s of %s", "Libre: %s de %s"), l1, l2);
        texto::desenhar(fd, Fonte::R12, linha, 20, 86, corValor());
        for (int i = 0; i < 2; i++) texto::desenhar(fd, Fonte::R14, ops[i], 24, TOPO_OP[i], corTexto());
        marcador();
    };
    desenhar();
    for (;;) {
        teclado::Evento ev;
        if (!esperar(ev)) return;
        if (voltar(ev)) return;
        if (ev.tecla == Tecla::Cima || ev.tecla == Tecla::Baixo) { foco = 1 - foco; marcador(); }
        else if (ev.tecla == Tecla::Enter) {
            emConstrucao();  // gerenciador (seção 8) e USB MSC ainda não existem
            if (g_sair) return;
            desenhar();
        }
    }
}

// ==========================================================================================
// 9.11 Aurium Update
// ==========================================================================================

void itemUpdate(const char* tit) {
    Rolagem r;
    config::Aparelho& a = config::aparelho();
    for (;;) {
        novaLista();
        add(L("Procurar ao ligar", "Check at startup", "Buscar al encender"), "", a.procurarAtualizacoes);
        add(L("Buscar agora", "Check now", "Buscar ahora"));
        add(L("Histórico de atualizações", "Update history", "Historial de actualizaciones"));
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) { a.procurarAtualizacoes = !a.procurarAtualizacoes; config::salvar(); }
        else if (e == 1) {
            aviso(popup::Categoria::Erro, tit,
                  L("O servidor de atualizações ainda não existe.", "The update server does not exist yet.",
                    "El servidor de actualizaciones aún no existe."));
        } else {
            novaLista();
            char v[32];
            snprintf(v, sizeof(v), "Aurium OS %s", AURIUM_VERSAO);
            add(v, __DATE__);
            Rolagem r2;
            lista(L("Histórico", "History", "Historial"), r2);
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
        novaLista();
        add(idioma::tr(idioma::T::Nome), a.nome);
        add(L("Modelo", "Model", "Modelo"), hal::nomeModelo());
        snprintf(v, sizeof(v), "%s rev %d", ESP.getChipModel(), ESP.getChipRevision());
        add("Chip", v);
        snprintf(v, sizeof(v), L("512 KB (livre %u KB)", "512 KB (%u KB free)", "512 KB (libre %u KB)"),
                 (unsigned)(ESP.getFreeHeap() / 1024));
        add("RAM", v);
        snprintf(v, sizeof(v), "%u MB", (unsigned)(ESP.getFlashChipSize() / (1024 * 1024)));
        add("Flash", v);
        if (hal::sdMontado()) formatarBytes(SD.totalBytes(), v, sizeof(v));
        else strlcpy(v, "--", sizeof(v));
        add(L("Cartão SD", "SD card", "Tarjeta SD"), v);
        int b = hal::bateriaPorcento();
        if (b < 0) strlcpy(v, "--", sizeof(v));
        else snprintf(v, sizeof(v), "%d%%%s", b, hal::carregando() ? L(" (carregando)", " (charging)", " (cargando)") : "");
        add(L("Bateria", "Battery", "Batería"), v);
        const int iRenomear = g_n;
        add(L("Renomear", "Rename", "Cambiar nombre"));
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
    novaLista();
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

// Recuperação (9.12): confirmação em passos e depois apaga tudo (sem internet: mantém /system).
void recuperacao(const char* tit) {
    if (popup::mostrar(popup::Categoria::Alerta, tit,
                       L("Tudo será apagado: contas, apps, documentos e redes.",
                         "Everything will be erased: accounts, apps, documents and networks.",
                         "Se borrará todo: cuentas, apps, documentos y redes.")) != popup::Escolha::Sim)
        return;
    if (eu().temSenha) {
        // Passos 2 e 3: a senha da conta, duas vezes.
        for (int vez = 0; vez < 2; vez++) {
            char s[33] = "";
            if (!pedirTexto(tit, vez ? idioma::tr(idioma::T::Repetir) : idioma::tr(idioma::T::Senha), s, 32, true))
                return;
            bool ok = contas::conferirSenha(g_conta, s);
            memset(s, 0, sizeof(s));
            if (!ok) { aviso(popup::Categoria::Erro, idioma::tr(idioma::T::SenhaIncorreta), idioma::tr(idioma::T::SenhaNaoConfere)); return; }
        }
    }
    // Passo 4: código de 4 caracteres, sem os fáceis de confundir (0 e O, 1, I e L).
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
    mensagem(tit, L("Restaurando…", "Restoring…", "Restaurando…"));
    Serial.println("[recuperacao] apagando tudo (sem internet: /system fica)");
    Preferences p;
    for (const char* ns : {"contas", "wifi"}) { p.begin(ns, false); p.clear(); p.end(); }
    wifi::desligar();
    if (hal::sdMontado()) {
        for (const char* d : {"/usuarios", "/apps", "/config", "/cache", "/logs", "/instalar"}) {
            esp_task_wdt_reset();
            if (SD.exists(d)) arquivos::apagarRecursivo(d);
        }
    }
    Serial.println("[recuperacao] pronto; reiniciando na primeira inicializacao");
    Serial.flush();
    delay(300);
    ESP.restart();
}

void itemSistema(const char* tit) {
    Rolagem r;
    config::Aparelho& a = config::aparelho();
    for (;;) {
        const char* sDisp = L("Sobre o dispositivo", "About device", "Acerca del dispositivo");
        const char* sAur = L("Sobre o Aurium", "About Aurium", "Acerca de Aurium");
        const char* dev = L("Modo desenvolvedor", "Developer mode", "Modo desarrollador");
        const char* rec = L("Recuperação", "Recovery", "Recuperación");
        novaLista();
        add(sDisp);
        add(sAur);
        if (eu().admin) {  // só administrador (9.13)
            add(dev, "", a.modoDesenvolvedor);
            add(rec);
        }
        int e = lista(tit, r);
        if (e < 0) return;
        if (e == 0) sobreDispositivo(sDisp);
        else if (e == 1) sobreAurium(sAur);
        else if (e == 2) {
            if (!a.modoDesenvolvedor &&
                popup::mostrar(popup::Categoria::Alerta, dev,
                               L("Permite instalar apps não assinados neste aparelho.",
                                 "Allows installing unsigned apps on this device.",
                                 "Permite instalar apps sin firma en este equipo.")) != popup::Escolha::Sim) {
                // não liga
            } else {
                a.modoDesenvolvedor = !a.modoDesenvolvedor;
                config::salvar();
            }
        } else if (e == 3) recuperacao(rec);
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
            if (pedirTexto(tit, idioma::tr(idioma::T::Nome), nome, 20, false)) contas::renomear(g_conta, nome);
        } else if (e == 1) {
            emConstrucao();  // os 9 desenhos dependem da licença da imagem (CLAUDE.md, seção 14)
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
        if (!pedirTexto(tit, idioma::tr(idioma::T::Repetir), rep, 32, true)) { memset(senha, 0, sizeof(senha)); return; }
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
        novaLista();
        for (int i = 0; i < contas::quantidade(); i++) add(contas::conta(i).nome, nomeTipo(contas::conta(i).admin));
        int iCriar = -1;
        if (contas::quantidade() < contas::MAXIMO) { iCriar = g_n; add(criar); }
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
            if (ultimoAdmin || !contas::definirAdmin(e, !alvo.admin))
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

enum Item { BT, WIFI, PERS, APPS, DATA, IDIOMA, ACESS, SOM, TELA, ARMAZ, UPDATE, SISTEMA, USUARIOS, N_ITENS };

const char* nomeItem(int i) {
    switch (i) {
        case BT: return "Bluetooth";
        case WIFI: return "Wi-Fi";
        case PERS: return L("Personalizar", "Personalize", "Personalizar");
        case APPS: return L("Aplicativos", "Apps", "Aplicaciones");
        case DATA: return L("Data e hora", "Date and time", "Fecha y hora");
        case IDIOMA: return L("Região e idioma", "Region and language", "Región e idioma");
        case ACESS: return L("Acessibilidade", "Accessibility", "Accesibilidad");
        case SOM: return L("Som", "Sound", "Sonido");
        case TELA: return L("Tela e bloqueio", "Display and lock", "Pantalla y bloqueo");
        case ARMAZ: return L("Armazenamento", "Storage", "Almacenamiento");
        case UPDATE: return "Aurium Update";
        case SISTEMA: return L("Sistema", "System", "Sistema");
        default: return L("Usuários", "Users", "Usuarios");
    }
}

}  // namespace

static_assert(WIFI == ITEM_WIFI && UPDATE == ITEM_UPDATE, "itens de abertura direta");

Saida executar(int& conta, int direto) {
    g_conta = conta;
    g_sair = false;
    g_saida = Saida::Fechar;
    Serial.println("[config] Configuracoes abertas");
    Rolagem r;
    for (;;) {
        int e = direto;
        if (e < 0) {
            novaLista();
            for (int i = 0; i < N_ITENS; i++) add(nomeItem(i));
            e = lista(nullptr, r, true);
            if (e < 0) break;
        }
        const char* tit = nomeItem(e);
        switch (e) {
            case BT: itemBluetooth(tit); break;
            case WIFI: itemWifi(tit); break;
            case PERS: itemPersonalizar(tit); break;
            case APPS: itemAplicativos(tit); break;
            case DATA: itemDataHora(tit); break;
            case IDIOMA: itemIdioma(); break;
            case ACESS: itemAcessibilidade(tit); break;
            case SOM: itemSom(tit); break;
            case TELA: itemTela(tit); break;
            case ARMAZ: itemArmazenamento(tit); break;
            case UPDATE: itemUpdate(tit); break;
            case SISTEMA: itemSistema(tit); break;
            case USUARIOS: itemUsuarios(tit); break;
        }
        if (g_sair || direto >= 0) break;
    }
    conta = g_conta;
    Serial.printf("[config] Configuracoes fechadas (%s)\n", g_saida == Saida::Bloquear ? "bloquear" : "fechar");
    return g_saida;
}

}  // namespace configuracoes

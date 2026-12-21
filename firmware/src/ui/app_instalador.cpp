#include "app_instalador.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <M5GFX.h>
#include <SD.h>
#include "../core/apps.h"
#include "../core/arquivos.h"
#include "../core/aup.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/drives.h"
#include "../core/idioma.h"
#include "../core/sistema.h"
#include "../core/tarefas.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "barra.h"
#include "fundo.h"
#include "popup.h"
#include "seletor.h"
#include "texto.h"

namespace app_instalador {

namespace {

using teclado::Tecla;
using teclado::Tipo;
using texto::Alinha;
using texto::Fonte;

const char* L(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

bool escuro() { return config::conta().temaEscuro; }
uint16_t corFundo() { return escuro() ? 0x3186 : 0xFFFF; }
uint16_t corTexto() { return escuro() ? 0xE73C : 0x3186; }
uint16_t corValor() { return escuro() ? 0xA514 : 0x83EF; }
uint16_t corLinha() { return escuro() ? 0x7BEF : 0x9CD3; }
uint16_t corVermelho() { return escuro() ? 0xFBEF : 0xB800; }  // as cores do pop-up de Erro
uint16_t corVerde() { return escuro() ? 0xAF55 : 0x3666; }     // e do de Sucesso

const char* tituloApp() { return L("Instalador", "Installer", "Instalador"); }

bool ehAdmin() {
    for (int i = 0; i < contas::quantidade(); i++)
        if (!strcmp(contas::conta(i).id, config::idConta())) return contas::conta(i).admin;
    return false;
}

// Texto cortado com "…" para caber em 'largura'.
void cortar(Fonte f, const char* in, char* out, size_t tam, int largura) {
    strlcpy(out, in, tam);
    size_t n = strlen(out);
    while (texto::largura(f, out) > largura && n > 0) {
        do { n--; } while (n > 0 && ((uint8_t)out[n] & 0xC0) == 0x80);
        if (n + 4 > tam) continue;
        strcpy(out + n, "…");
    }
}

void escrever(Fonte f, const char* s, int x, int y, uint16_t cor, int largura) {
    char b[160];
    cortar(f, s, b, sizeof(b), largura);
    texto::desenhar(Fundo::cor(corFundo()), f, b, x, y, cor);
}

// Fora das caixas de texto, ; . , / são as setas, com ou sem o Fn.
Tecla seta(const teclado::Evento& ev) {
    if (ev.ehEsc()) return Tecla::Esc;
    if (ev.tecla != Tecla::Caractere) return ev.tecla;
    switch (ev.c) {
        case ';': case ':': return Tecla::Cima;
        case '.': case '>': return Tecla::Baixo;
        case ',': case '<': return Tecla::Esquerda;
        case '/': case '?': return Tecla::Direita;
    }
    return Tecla::Nenhuma;
}

Pedido g_pedido = Pedido::Nenhum;

// A próxima tecla. Falso quando a tela tem de sair (Opt + H, Opt + Q ou troca de conta).
bool esperar(Tecla& k) {
    for (;;) {
        sistema::tick();
        if (sistema::bloqueioPendente()) return false;
        barra::atualizar();
        teclado::Evento ev;
        while (teclado::proximo(ev)) {
            if (ev.tipo == Tipo::Atalho) {
                if (ev.c == 'l') sistema::pedirBloqueio();
                if (ev.c == 'h') { g_pedido = Pedido::Minimizar; return false; }
                if (ev.c == 'q') { g_pedido = Pedido::Fechar; return false; }
                continue;
            }
            if (ev.tipo != Tipo::Tecla) continue;
            k = seta(ev);
            if (k != Tecla::Nenhuma) return true;
        }
    }
}

// O foco subiu para o Minimizar e o Fechar da barra. true = voltou para a tela; false = a
// tela tem de sair (g_pedido diz como, ou é o bloqueio).
bool naBarra() {
    bool fechar = false;
    Tecla k;
    for (;;) {
        barra::Foco f;
        f.item = fechar ? barra::Item::Fechar : barra::Item::Minimizar;
        barra::definirFoco(f);
        if (!esperar(k)) break;
        if (k == Tecla::Esquerda) fechar = false;
        else if (k == Tecla::Direita) fechar = true;
        else if (k == Tecla::Tab && !fechar) fechar = true;
        else if (k == Tecla::Tab || k == Tecla::Baixo || k == Tecla::Esc || k == Tecla::Del) {
            barra::definirFoco({});
            return true;
        } else if (k == Tecla::Enter) {
            g_pedido = fechar ? Pedido::Fechar : Pedido::Minimizar;
            break;
        }
    }
    barra::definirFoco({});
    return false;
}

void limpar() {
    hal::tela().fillRect(0, 15, 240, 120, corFundo());
    barra::desenhar();
}

// --- Progresso: a mesma barra do passo 7 do setup ---------------------------------------
int g_larguraFeita = -1;

void telaProgresso(const char* nome, const char* msg) {
    limpar();
    char b[64];
    cortar(Fonte::M12, nome, b, sizeof(b), 220);
    texto::desenhar(Fundo::cor(corFundo()), Fonte::M12, b, 120, 52, corTexto(), Alinha::Centro);
    hal::tela().fillRoundRect(30, 76, 180, 8, 4, escuro() ? 0x528A : 0xE73C);
    texto::desenhar(Fundo::cor(corFundo()), Fonte::R12, msg, 120, 92, corValor(), Alinha::Centro);
    g_larguraFeita = -1;
}

void progresso(uint32_t feito, uint32_t total) {
    const int w = total ? (int)(180.0f * feito / total) : 180;
    if (w == g_larguraFeita || w < 8) return;
    g_larguraFeita = w;
    hal::tela().fillRoundRect(30, 76, w, 8, 4, seletor::cor());
}

// --- Confirmação ------------------------------------------------------------------------
// [Layout proposto em 2026-12-21.] Ícone 36x36, nome, versão e autor, origem; as
// permissões; o disco; Cancelar e Instalar.
constexpr int ICONE_X = 10, ICONE_Y = 21, ICONE_T = 36, INFO_X = 54, FIM_X = 230;
constexpr int NOME_Y = 18, VERSAO_Y = 32, ORIGEM_Y = 46, LINHA1_Y = 63;
constexpr int PEDE_Y = 67, PEDE_X = 14, PEDE_LARG = 216, DISCO_Y = 97, BOTOES_Y = 116;
constexpr uint32_t MAX_ICONE = 32 * 1024;

uint16_t corDoApp(const aup::Info& a) {
    if (a.cor[0] != '#' || strlen(a.cor) != 7) return 0x528A;
    const long v = strtol(a.cor + 1, nullptr, 16);
    return ((v >> 8) & 0xF800) | ((v >> 5) & 0x07E0) | ((v >> 3) & 0x001F);
}

void desenharIcone(fs::FS& fs, const char* arquivo, const aup::Info& a) {
    auto& t = hal::tela();
    bool ok = false;
    if (a.iconeTam && a.iconeTam <= MAX_ICONE) {
        uint8_t* png = (uint8_t*)malloc(a.iconeTam);
        File f = png ? fs.open(arquivo, FILE_READ) : File();
        if (f && f.seek(a.iconePos) && f.read(png, a.iconeTam) == a.iconeTam)
            ok = t.drawPng(png, a.iconeTam, ICONE_X, ICONE_Y, ICONE_T, ICONE_T, 0, 0, ICONE_T / 144.0f, ICONE_T / 144.0f);
        if (f) f.close();
        free(png);
    }
    if (!ok) t.fillRoundRect(ICONE_X, ICONE_Y, ICONE_T, ICONE_T, 6, corDoApp(a));
}

void textoPermissoes(const aup::Info& a, char* out, size_t tam) {
    if (!a.permissoes) {
        strlcpy(out, L("Não pede nenhuma permissão.", "Asks for no permissions.", "No pide ningún permiso."), tam);
        return;
    }
    const char* const NOMES[aup::N_PERMISSOES] = {
        "Internet", L("Cartão SD", "SD card", "Tarjeta SD"), L("Documentos", "Documents", "Documentos"),
        L("Som", "Sound", "Sonido"), L("Microfone", "Microphone", "Micrófono"), "Bluetooth",
        L("Infravermelho", "Infrared", "Infrarrojo")};
    strlcpy(out, L("Quer usar: ", "Wants to use: ", "Quiere usar: "), tam);
    bool primeiro = true;
    for (int i = 0; i < aup::N_PERMISSOES; i++) {
        if (!(a.permissoes & (1 << i))) continue;
        if (!primeiro) strlcat(out, ", ", tam);
        strlcat(out, NOMES[i], tam);
        primeiro = false;
    }
}

// Quebra em até 2 linhas, por palavra.
void desenharPermissoes(const aup::Info& a) {
    char s[160];
    textoPermissoes(a, s, sizeof(s));
    char* corte = nullptr;
    if (texto::largura(Fonte::R12, s) > PEDE_LARG) {
        for (char* p = s; (p = strchr(p, ' ')); p++) {
            *p = 0;
            const bool cabe = texto::largura(Fonte::R12, s) <= PEDE_LARG;
            *p = ' ';
            if (!cabe) break;
            corte = p;
        }
        if (corte) *corte++ = 0;
    }
    escrever(Fonte::R12, s, PEDE_X, PEDE_Y, corTexto(), PEDE_LARG);
    if (corte) escrever(Fonte::R12, corte, PEDE_X, PEDE_Y + 14, corTexto(), PEDE_LARG);
}

enum class Foco { Disco, Instalar, Cancelar, Barra };

// Pergunta se instala. noC entra com o disco sugerido e sai com o escolhido.
bool confirmar(fs::FS& fs, const char* arquivo, const aup::Info& a, bool& noC) {
    const char* nome = a.nome[idioma::indice()];
    const bool podeTrocar = !a.instalado && drives::cMontado() && hal::sdMontado();
    const int cmp = a.instalado ? aup::compararVersoes(a.versao, a.versaoInstalada) : 1;
    const Foco primeiro = podeTrocar ? Foco::Disco : Foco::Instalar;  // o de cima
    const char* acao = !a.instalado ? L("Instalar", "Install", "Instalar")
                       : cmp > 0    ? L("Atualizar", "Update", "Actualizar")
                       : cmp == 0   ? L("Reinstalar", "Reinstall", "Reinstalar")
                                    : L("Voltar versão", "Downgrade", "Volver versión");
    Foco foco = Foco::Instalar;
    const Fundo fd = Fundo::cor(corFundo());
    auto& t = hal::tela();

    auto desenharDisco = [&] {
        t.fillRect(0, DISCO_Y - 1, 240, 16, corFundo());
        texto::desenhar(fd, Fonte::R12, L("Instalar em", "Install to", "Instalar en"), PEDE_X, DISCO_Y, corTexto());
        texto::desenhar(fd, Fonte::R12, noC ? L("Memória interna (C:)", "Internal storage (C:)", "Memoria interna (C:)")
                                            : L("Cartão SD (D:)", "SD card (D:)", "Tarjeta SD (D:)"),
                        FIM_X, DISCO_Y, corValor(), Alinha::Direita);
        if (foco == Foco::Disco) seletor::desenhar(PEDE_X, DISCO_Y, Fonte::R12, true, corFundo());
    };
    auto desenharBotoes = [&] {
        t.fillRect(0, BOTOES_Y - 1, 240, 135 - BOTOES_Y + 1, corFundo());
        const texto::Caixa c = texto::desenhar(fd, Fonte::M12, acao, FIM_X, BOTOES_Y, seletor::cor(), Alinha::Direita);
        const texto::Caixa n = texto::desenhar(fd, Fonte::M12, idioma::tr(idioma::T::Cancelar), c.x - 18, BOTOES_Y,
                                               corTexto(), Alinha::Direita);
        if (foco == Foco::Instalar) seletor::desenhar(c.x, BOTOES_Y, Fonte::M12, true, corFundo());
        if (foco == Foco::Cancelar) seletor::desenhar(n.x, BOTOES_Y, Fonte::M12, true, corFundo());
    };
    limpar();
    desenharIcone(fs, arquivo, a);
    escrever(Fonte::M12, nome, INFO_X, NOME_Y, corTexto(), FIM_X - INFO_X);
    char b[96];
    if (a.instalado && cmp)
        snprintf(b, sizeof(b), L("%s (instalada: %s) · %s", "%s (installed: %s) · %s", "%s (instalada: %s) · %s"),
                 a.versao, a.versaoInstalada, a.autor);
    else snprintf(b, sizeof(b), "%s · %s", a.versao, a.autor);
    escrever(Fonte::R12, b, INFO_X, VERSAO_Y, corValor(), FIM_X - INFO_X);
    if (!a.assinado)
        escrever(Fonte::R12, L("Não assinado", "Not signed", "Sin firma"),
                 INFO_X, ORIGEM_Y, corVermelho(), FIM_X - INFO_X);
    else
        escrever(Fonte::R12, a.chaveTeste ? L("Assinado (chave de teste)", "Signed (test key)", "Firmado (clave de prueba)")
                                          : L("Oficial da Aurium Store", "Official, from Aurium Store", "Oficial de Aurium Store"),
                 INFO_X, ORIGEM_Y, corVerde(), FIM_X - INFO_X);
    t.drawFastHLine(10, LINHA1_Y, 220, corLinha());
    desenharPermissoes(a);
    desenharDisco();
    desenharBotoes();

    Tecla k;
    while (esperar(k)) {
        const Foco antes = foco;
        switch (k) {
            case Tecla::Esc: case Tecla::Del: return false;
            case Tecla::Tab:
                foco = foco == Foco::Disco ? Foco::Instalar : foco == Foco::Instalar ? Foco::Cancelar : Foco::Barra;
                break;
            case Tecla::Cima: foco = foco == Foco::Disco || !podeTrocar ? Foco::Barra : Foco::Disco; break;
            case Tecla::Baixo: if (foco == Foco::Disco) foco = Foco::Instalar; break;
            case Tecla::Esquerda: case Tecla::Direita:
                if (foco == Foco::Disco) { noC = !noC; desenharDisco(); }
                else foco = k == Tecla::Esquerda ? Foco::Cancelar : Foco::Instalar;
                break;
            case Tecla::Enter:
                if (foco == Foco::Instalar) return true;
                if (foco == Foco::Cancelar) return false;
                noC = !noC;
                desenharDisco();
                break;
            default: break;
        }
        if (foco == antes) continue;
        desenharDisco();
        desenharBotoes();
        if (foco != Foco::Barra) continue;
        if (!naBarra()) return false;
        foco = primeiro;
        desenharDisco();
        desenharBotoes();
    }
    return false;
}

void avisarErro(const char* titulo, aup::Resultado r, const aup::Info& a) {
    char m[200];
    popup::Categoria c = popup::Categoria::Erro;
    switch (r) {
        case aup::Resultado::SemArquivo:
            strlcpy(m, L("O arquivo não foi encontrado.", "The file was not found.", "No se encontró el archivo."), sizeof(m)); break;
        case aup::Resultado::Danificado:
            strlcpy(m, L("O pacote está danificado ou não é um app do Aurium.", "The package is damaged or is not an Aurium app.",
                         "El paquete está dañado o no es una app de Aurium."), sizeof(m)); break;
        case aup::Resultado::AssinaturaInvalida:
        case aup::Resultado::Alterado:
            c = popup::Categoria::Bloqueio;
            strlcpy(m, L("O pacote foi alterado ou a assinatura não vale. Ele não será instalado.",
                         "The package was changed or its signature is not valid. It won't be installed.",
                         "El paquete fue alterado o la firma no es válida. No se instalará."), sizeof(m)); break;
        case aup::Resultado::NaoAssinado:
            c = popup::Categoria::Bloqueio;
            strlcpy(m, L("Este app não é assinado. Para instalar, ligue o modo desenvolvedor em Configurações > Personalizar.",
                         "This app is not signed. To install it, turn on developer mode in Settings > Personalize.",
                         "Esta app no está firmada. Para instalarla, activa el modo desarrollador en Ajustes > Personalizar."), sizeof(m)); break;
        case aup::Resultado::IdReservado:
            c = popup::Categoria::Bloqueio;
            strlcpy(m, L("Este pacote usa o nome de um app do sistema.", "This package uses the name of a system app.",
                         "Este paquete usa el nombre de una app del sistema."), sizeof(m)); break;
        case aup::Resultado::SistemaAntigo:
            snprintf(m, sizeof(m), L("Este app precisa do Aurium OS %s ou mais novo. O aparelho tem o %s.",
                                     "This app needs Aurium OS %s or newer. This device has %s.",
                                     "Esta app necesita Aurium OS %s o más nuevo. El equipo tiene %s."), a.auriumMin, AURIUM_VERSAO); break;
        case aup::Resultado::SemEspaco:
            strlcpy(m, L("Não há espaço neste disco.", "There is not enough space on this disk.", "No hay espacio en este disco."), sizeof(m)); break;
        case aup::Resultado::SemMemoria:
            strlcpy(m, L("Sem memória. Feche algum app e tente de novo.", "Out of memory. Close an app and try again.",
                         "Sin memoria. Cierra una app e inténtalo de nuevo."), sizeof(m)); break;
        default:
            strlcpy(m, L("Não foi possível gravar no disco. Nada mudou.", "Couldn't write to the disk. Nothing changed.",
                         "No se pudo escribir en el disco. Nada cambió."), sizeof(m)); break;
    }
    popup::mostrar(c, titulo, m);
}

// O estado suspenso da versão antiga pode não servir para a nova.
void esquecerEstado(const char* id) {
    char p[96];
    for (int i = 0; i < contas::quantidade(); i++) {
        snprintf(p, sizeof(p), "/usuarios/%s/tmp/%s", contas::conta(i).id, id);
        if (drives::montado(p) && drives::existe(p)) arquivos::apagarRecursivo(p);
        tarefas::remover(contas::conta(i).id, id);
    }
}

// --- A lista de /instalar/ ---------------------------------------------------------------
constexpr const char* PASTA = "/instalar";
constexpr int MAX_LISTA = 16, VIS = 4, PASSO = 20, LISTA_Y = 40;
char g_nomes[MAX_LISTA][64];
int g_n = 0;

void listar() {
    g_n = 0;
    if (!hal::sdMontado() || !SD.exists(PASTA)) return;
    File d = SD.open(PASTA);
    for (File f = d.openNextFile(); f && g_n < MAX_LISTA; f = d.openNextFile()) {
        const char* n = f.name();
        const size_t t = strlen(n);
        if (!f.isDirectory() && n[0] != '.' && t > 4 && t < sizeof(g_nomes[0]) && !strcasecmp(n + t - 4, ".aup"))
            strlcpy(g_nomes[g_n++], n, sizeof(g_nomes[0]));
        f.close();
    }
    d.close();
}

// Minimizar (seção 7): state.json guarda o pacote em foco. Os abertos só listam apps com ele.
void caminhoEstado(char* out, size_t tam, const char* arq) {
    snprintf(out, tam, "/usuarios/%s/tmp/instalador%s", config::idConta(), arq);
}

void salvarEstado(const char* pacote) {
    char c[96];
    caminhoEstado(c, sizeof(c), "");
    arquivos::criarPastas(c);
    caminhoEstado(c, sizeof(c), "/state.json");
    File f = drives::de(c).open(c, FILE_WRITE);
    if (!f) { Serial.println("[instalador] nao gravou o estado"); return; }
    JsonDocument doc;
    doc["pacote"] = pacote;
    serializeJson(doc, f);
    f.close();
    char resumo[64];
    if (*pacote) strlcpy(resumo, pacote, sizeof(resumo));
    else strlcpy(resumo, L("Nenhum pacote", "No packages", "Ningún paquete"), sizeof(resumo));
    tarefas::registrar(config::idConta(), "instalador", resumo);
}

// O índice do pacote guardado, ou 0. O estado sai: a janela está aberta de novo.
int lerEstado() {
    char c[96];
    caminhoEstado(c, sizeof(c), "/state.json");
    int foco = 0;
    if (drives::montado(c) && drives::existe(c)) {
        File f = drives::de(c).open(c, FILE_READ);
        JsonDocument doc;
        if (f && !deserializeJson(doc, f)) {
            const char* p = doc["pacote"] | "";
            for (int i = 0; i < g_n; i++) if (!strcmp(g_nomes[i], p)) foco = i;
        }
        if (f) f.close();
        caminhoEstado(c, sizeof(c), "");
        arquivos::apagarRecursivo(c);
    }
    tarefas::remover(config::idConta(), "instalador");
    return foco;
}

}  // namespace

Pedido pedido() { return g_pedido; }

bool abrir(fs::FS& fs, const char* arquivo) {
    g_pedido = Pedido::Nenhum;
    const char* b = strrchr(arquivo, '/');
    char titulo[64];
    strlcpy(titulo, b ? b + 1 : arquivo, sizeof(titulo));
    // Instalar vale para o aparelho todo: só um administrador (9.13).
    // [ABERTO: pedir aqui a senha de um administrador, em vez de recusar.]
    if (!ehAdmin()) {
        popup::mostrar(popup::Categoria::Bloqueio, titulo,
                       L("Só um administrador pode instalar apps.", "Only an administrator can install apps.",
                         "Solo un administrador puede instalar apps."));
        return false;
    }
    telaProgresso(titulo, L("Conferindo o pacote…", "Checking the package…", "Comprobando el paquete…"));
    aup::Info a;
    aup::Resultado r = aup::conferir(fs, arquivo, a, progresso);
    if (r != aup::Resultado::Ok) { avisarErro(titulo, r, a); return false; }

    bool noC = a.instalado ? a.instaladoNoC : !hal::sdMontado();
    if (!confirmar(fs, arquivo, a, noC)) return false;
    const char* nome = a.nome[idioma::indice()];
    telaProgresso(nome, L("Instalando… não desligue o aparelho.", "Installing… don't turn off the device.",
                          "Instalando… no apagues el equipo."));
    r = aup::instalar(fs, arquivo, a, noC, progresso);
    if (r != aup::Resultado::Ok) { avisarErro(nome, r, a); return false; }
    if (a.instalado) esquecerEstado(a.id);
    popup::mostrar(popup::Categoria::Sucesso, nome,
                   a.instalado ? L("O app foi atualizado. Os dados dele continuam iguais.", "The app was updated. Its data is unchanged.",
                                   "La app se actualizó. Sus datos siguen igual.")
                               : L("O app foi instalado. Ele está no Launcher, em Apps.", "The app was installed. Find it in the Launcher, under Apps.",
                                   "La app se instaló. Está en el Launcher, en Apps."));
    return true;
}

Saida executar() {
    int foco = 0, topo = 0;
    bool barraEmFoco = false;
    g_pedido = Pedido::Nenhum;
    const Fundo fd = Fundo::cor(corFundo());
    auto linha = [&](int i) {
        const int y = LISTA_Y + (i - topo) * PASSO;
        hal::tela().fillRect(0, y - 1, 240, 17, corFundo());
        if (i >= g_n) return;
        escrever(Fonte::R12, g_nomes[i], 20, y, corTexto(), 210);
        if (i == foco && !barraEmFoco) seletor::desenhar(20, y, Fonte::R12, true, corFundo());
    };
    auto tudo = [&] {
        limpar();
        texto::desenhar(fd, Fonte::M12, tituloApp(), 10, 19, corTexto());
        hal::tela().drawFastHLine(0, 35, 240, corLinha());
        if (!g_n) {
            texto::desenhar(fd, Fonte::R12, L("Nenhum pacote para instalar.", "No packages to install.", "No hay paquetes para instalar."),
                            120, 62, corTexto(), Alinha::Centro);
            texto::desenhar(fd, Fonte::R12, L("Copie o .aup para a pasta instalar", "Copy the .aup to the instalar folder", "Copia el .aup a la carpeta instalar"),
                            120, 82, corValor(), Alinha::Centro);
            texto::desenhar(fd, Fonte::R12, L("do cartão SD.", "on the SD card.", "de la tarjeta SD."), 120, 96, corValor(), Alinha::Centro);
        }
        for (int i = topo; i < topo + VIS && g_n; i++) linha(i);
    };
    listar();
    foco = lerEstado();
    if (foco >= VIS) topo = foco - VIS + 1;
    barra::definirJanela(true);
    tudo();
    Tecla k;
    while (esperar(k)) {
        if (k == Tecla::Esc || k == Tecla::Del) break;
        if (k == Tecla::Tab || (k == Tecla::Cima && foco == 0)) {  // sobe para o Minimizar
            barraEmFoco = true;
            linha(foco);
            if (!naBarra()) break;
            barraEmFoco = false;
            linha(foco);
            continue;
        }
        if (!g_n) continue;
        if (k == Tecla::Enter || k == Tecla::Direita) {
            char c[96];
            snprintf(c, sizeof(c), "%s/%s", PASTA, g_nomes[foco]);
            abrir(SD, c);
            if (sistema::bloqueioPendente() || g_pedido != Pedido::Nenhum) break;
            tudo();
            continue;
        }
        const int antes = foco;
        if (k == Tecla::Cima && foco > 0) foco--;
        if (k == Tecla::Baixo && foco < g_n - 1) foco++;
        if (foco == antes) continue;
        const int topoAntes = topo;
        if (foco < topo) topo = foco;
        if (foco >= topo + VIS) topo = foco - VIS + 1;
        if (topo != topoAntes) for (int i = topo; i < topo + VIS; i++) linha(i);
        else { linha(antes); linha(foco); }
    }
    barra::definirFoco({});
    barra::definirJanela(false);
    const bool minimizar = g_pedido == Pedido::Minimizar;
    if (minimizar || sistema::bloqueioPendente()) salvarEstado(g_n ? g_nomes[foco] : "");
    if (sistema::bloqueioPendente()) return Saida::Bloquear;
    return minimizar ? Saida::Minimizar : Saida::Fechar;
}

}  // namespace app_instalador

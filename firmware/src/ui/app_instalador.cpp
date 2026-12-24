#include "app_instalador.h"

#include <Arduino.h>
#include <M5GFX.h>
#include <SD.h>
#include "../core/m5remote.h"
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
#include "../core/registro.h"
#include "fundo.h"
#include "janela.h"
#include "popup.h"
#include "ponteiro.h"
#include "seletor.h"
#include "texto.h"

namespace app_instalador {

namespace {

using teclado::Tecla;
using teclado::Tipo;
using texto::Alinha;
using texto::Fonte;
using namespace janela;

const char* tituloApp() { return L("Instalador", "Installer", "Instalador"); }

bool ehAdmin() {
    for (int i = 0; i < contas::quantidade(); i++)
        if (!strcmp(contas::conta(i).id, config::idConta())) return contas::conta(i).admin;
    return false;
}

// --- Confirmação ------------------------------------------------------------------------
// [Layout proposto em 2026-12-21.] Ícone 36x36, nome, versão e autor, origem; as
// permissões; Cancelar e Instalar. O disco é perguntado depois, numa tela própria.
constexpr int ICONE_X = 10, ICONE_Y = 21, ICONE_T = 36, INFO_X = 54, FIM_X = 230;
constexpr int NOME_Y = 18, VERSAO_Y = 32, ORIGEM_Y = 46, LINHA1_Y = 63;
constexpr int PEDE_Y = 67, PEDE_X = 10, PEDE_LARG = 220, DISCO_Y = 97, BOTOES_Y = 116;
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
        t.releasePngMemory();  // a biblioteca guarda ~44 KB para o próximo PNG (2026-12-23)
        if (f) f.close();
        free(png);
    }
    if (!ok) t.fillRoundRect(ICONE_X, ICONE_Y, ICONE_T, ICONE_T, 6, corDoApp(a));
}

void textoPermissoes(uint8_t permissoes, char* out, size_t tam) {
    if (!permissoes) {
        strlcpy(out, L("Não pede nenhuma permissão.", "Asks for no permissions.", "No pide ningún permiso."), tam);
        return;
    }
    char nomes[128];
    listaPermissoes(permissoes, nomes, sizeof(nomes));
    snprintf(out, tam, "%s%s", L("Quer usar: ", "Wants to use: ", "Quiere usar: "), nomes);
}

// Quebra em até 2 linhas, por palavra.
void desenharDuasLinhas(char* s, int y, uint16_t cor) {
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
    escrever(Fonte::R12, s, PEDE_X, y, cor, PEDE_LARG);
    if (corte) escrever(Fonte::R12, corte, PEDE_X, y + 14, cor, PEDE_LARG);
}

void desenharPermissoes(uint8_t permissoes, int y) {
    char s[160];
    textoPermissoes(permissoes, s, sizeof(s));
    desenharDuasLinhas(s, y, corTexto());
}

const char* nomeDisco(bool noC) {
    return noC ? L("Memória interna (int)", "Internal storage (int)", "Memoria interna (int)")
               : L("Cartão SD (sd)", "SD card (sd)", "Tarjeta SD (sd)");
}

void textoLivre(bool noC, char* out, size_t tam) {
    const uint64_t b = noC ? drives::cTotal() - drives::cUsado() : SD.totalBytes() - SD.usedBytes();
    const bool gb = b >= (1ULL << 30);
    snprintf(out, tam, L("%.1f %s livres", "%.1f %s free", "%.1f %s libres"), b / (gb ? 1073741824.0 : 1048576.0), gb ? "GB" : "MB");
    if (idioma::atual() != idioma::Lingua::En)
        if (char* p = strchr(out, '.')) *p = ',';
}

enum class Foco { Instalar, Cancelar, Barra };

// Pergunta se instala. O disco vem depois (escolherDisco), se houver dois.
bool confirmar(fs::FS& fs, const char* arquivo, const aup::Info& a, bool noC, bool perguntaDisco) {
    const char* nome = a.nome[idioma::indice()];
    const int cmp = a.instalado ? aup::compararVersoes(a.versao, a.versaoInstalada) : 1;
    const char* acao = !a.instalado ? L("Instalar", "Install", "Instalar")
                       : a.projeto  ? L("Atualizar", "Update", "Actualizar")
                       : cmp > 0    ? L("Atualizar", "Update", "Actualizar")
                       : cmp == 0   ? L("Reinstalar", "Reinstall", "Reinstalar")
                                    : L("Voltar versão", "Downgrade", "Volver versión");
    Foco foco = Foco::Instalar;
    const Fundo fd = Fundo::cor(corFundo());
    auto& t = hal::tela();
    const char* const nomes[2] = {acao, idioma::tr(idioma::T::Cancelar)};
    atalho::Marca marcas[2];
    atalho::escolher(nomes, 2, marcas);
    const janela::Atalhos atalhos(marcas, 2);

    auto desenharBotoes = [&] {
        t.fillRect(0, BOTOES_Y - 1, 240, 135 - BOTOES_Y + 1, corFundo());
        const texto::Caixa c = texto::desenhar(fd, Fonte::M12, acao, FIM_X, BOTOES_Y, seletor::cor(), Alinha::Direita);
        const texto::Caixa n = texto::desenhar(fd, Fonte::M12, idioma::tr(idioma::T::Cancelar), c.x - 18, BOTOES_Y,
                                               corTexto(), Alinha::Direita);
        atalho::sublinhar(Fonte::M12, nomes[0], marcas[0].pos, c.x, BOTOES_Y, seletor::cor());
        atalho::sublinhar(Fonte::M12, nomes[1], marcas[1].pos, n.x, BOTOES_Y, corTexto());
        if (foco == Foco::Instalar) seletor::desenhar(c.x, BOTOES_Y, Fonte::M12, true, corFundo());
        if (foco == Foco::Cancelar) seletor::desenhar(n.x, BOTOES_Y, Fonte::M12, true, corFundo());
    };
    limpar();
    desenharIcone(fs, arquivo, a);
    escrever(Fonte::M12, nome, INFO_X, NOME_Y, corTexto(), FIM_X - INFO_X);
    char b[96];
    if (a.projeto) strlcpy(b, L("Projeto do UIFlow2", "UIFlow2 project", "Proyecto de UIFlow2"), sizeof(b));
    else if (a.instalado && cmp)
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
    if (a.faltam[0]) {
        char s[160];
        snprintf(s, sizeof(s), L("Pode não abrir: usa o que o Aurium ainda não tem (%s).",
                                 "May not open: it uses what Aurium doesn't have yet (%s).",
                                 "Puede no abrir: usa lo que Aurium aún no tiene (%s)."), a.faltam);
        desenharDuasLinhas(s, PEDE_Y, corVermelho());
    } else desenharPermissoes(a.permissoes, PEDE_Y);
    if (!perguntaDisco) {  // só há um lugar para ele: diz qual
        texto::desenhar(fd, Fonte::R12, L("Instalar em", "Install to", "Instalar en"), PEDE_X, DISCO_Y, corTexto());
        texto::desenhar(fd, Fonte::R12, nomeDisco(noC), FIM_X, DISCO_Y, corValor(), Alinha::Direita);
    }
    desenharBotoes();

    Tecla k;
    while (esperar(k)) {
        const Foco antes = foco;
        switch (k) {
            case Tecla::Esc: case Tecla::Del: return false;
            case Tecla::Tab:
                foco = foco == Foco::Instalar ? Foco::Cancelar : Foco::Barra;
                break;
            case Tecla::Cima: foco = Foco::Barra; break;
            case Tecla::Esquerda: foco = Foco::Cancelar; break;
            case Tecla::Direita: foco = Foco::Instalar; break;
            case Tecla::Enter: return janela::letraApertada() >= 0 ? janela::letraApertada() == 0 : foco == Foco::Instalar;
            default: break;
        }
        if (foco == antes) continue;
        desenharBotoes();
        if (foco != Foco::Barra) continue;
        if (!naBarra()) return false;
        foco = Foco::Instalar;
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
            strlcpy(m, L("O arquivo está danificado, ou não é um app do Aurium nem um projeto Python de até 48 KB.", "The file is damaged, or is neither an Aurium app nor a Python project of up to 48 KB.",
                         "El archivo está dañado, o no es una app de Aurium ni un proyecto Python de hasta 48 KB."), sizeof(m)); break;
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
        case aup::Resultado::SoBlocos:
            c = popup::Categoria::Info;
            strlcpy(m, L("Este arquivo só tem os blocos. No site do UIFlow2, abra a aba Python, copie o código e salve num arquivo .py.",
                         "This file only has the blocks. On the UIFlow2 site, open the Python tab, copy the code and save it as a .py file.",
                         "Este archivo solo tiene los bloques. En el sitio de UIFlow2, abre la pestaña Python, copia el código y guárdalo en un .py."), sizeof(m)); break;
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

// Um app sem assinatura (todo .py é) com o modo desenvolvedor desligado: oferece ligá-lo aqui
// mesmo, com a mesma espera das Configurações, e a instalação continua. Quem chamou já conferiu
// que a conta é de administrador.
bool ligarDesenvolvedor() {
    if (popup::mostrarComEspera(L("App não assinado", "Unsigned app", "App sin firma"),
                                L("Ligar o modo desenvolvedor e continuar? Apps assim podem danificar o sistema.",
                                  "Turn on developer mode and continue? Apps like this may damage the system.",
                                  "¿Activar el modo desarrollador y seguir? Estas apps pueden dañar el sistema."),
                                10) != popup::Escolha::Ok)
        return false;
    config::aparelho().modoDesenvolvedor = true;
    config::salvar();
    registro::evento("Ligou o modo desenvolvedor pelo Instalador");
    return true;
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
        if (!f.isDirectory() && n[0] != '.' && strlen(n) < sizeof(g_nomes[0]) && aup::abrivel(n))
            strlcpy(g_nomes[g_n++], n, sizeof(g_nomes[0]));
        f.close();
    }
    d.close();
}

}  // namespace

// O estado suspenso da versão antiga pode não servir para a nova.
void esquecerEstado(const char* id) {
    char p[96];
    for (int i = 0; i < contas::quantidade(); i++) {
        snprintf(p, sizeof(p), "/usuarios/%s/tmp/%s", contas::conta(i).id, id);
        if (drives::montado(p) && drives::existe(p)) arquivos::apagarRecursivo(p);
        tarefas::remover(contas::conta(i).id, id);
    }
}

void listaPermissoes(uint8_t permissoes, char* out, size_t tam) {
    const char* const NOMES[aup::N_PERMISSOES] = {
        "Internet", L("Cartão SD", "SD card", "Tarjeta SD"), L("Documentos", "Documents", "Documentos"),
        L("Som", "Sound", "Sonido"), L("Microfone", "Microphone", "Micrófono"), "Bluetooth",
        L("Infravermelho", "Infrared", "Infrarrojo")};
    out[0] = 0;
    for (int i = 0; i < aup::N_PERMISSOES; i++) {
        if (!(permissoes & (1 << i))) continue;
        if (out[0]) strlcat(out, ", ", tam);
        strlcat(out, NOMES[i], tam);
    }
}

bool permitido(const char* titulo) {
    if (ehAdmin()) return true;
    popup::mostrar(popup::Categoria::Bloqueio, titulo,
                   L("Só um administrador pode instalar ou desinstalar apps.", "Only an administrator can install or uninstall apps.",
                     "Solo un administrador puede instalar o desinstalar apps."));
    return false;
}

bool escolherDisco(const char* nome, uint8_t permissoes, bool& noC) {
    const bool tem[2] = {drives::cMontado(), hal::sdMontado()};  // C:, D:
    if (!tem[0] && !tem[1]) return false;
    constexpr int PERG_Y = 36, LIN_Y[2] = {55, 71}, LIN_X = 24, PERM_Y = 91, DICA_Y = 119;
    int foco = tem[1] ? 1 : 0;  // o cartão é o sugerido: tem mais espaço
    bool naJanela = false;
    const Fundo fd = Fundo::cor(corFundo());
    char tit[64], livre[2][24] = {"", ""};
    const char* const nomes[2] = {tem[0] ? nomeDisco(true) : nullptr, tem[1] ? nomeDisco(false) : nullptr};
    atalho::Marca marcas[2];
    atalho::escolher(nomes, 2, marcas);
    const janela::Atalhos atalhos(marcas, 2);
    snprintf(tit, sizeof(tit), L("Instalar %s", "Install %s", "Instalar %s"), nome);
    auto linha = [&](int i) {
        const int y = LIN_Y[i];
        hal::tela().fillRect(0, y - 1, 240, 16, corFundo());
        if (!tem[i]) return;
        texto::desenhar(fd, Fonte::R12, nomeDisco(i == 0), LIN_X, y, corTexto());
        atalho::sublinhar(Fonte::R12, nomes[i], marcas[i].pos, LIN_X, y, corTexto());
        texto::desenhar(fd, Fonte::R12, livre[i], FIM_X, y, corValor(), Alinha::Direita);
        alvo::item(0, y - 1, 240, 16, LIN_X + 2, y + 7);
        if (i == foco && !naJanela) seletor::desenhar(LIN_X, y, Fonte::R12, true, corFundo());
    };
    limpar();
    escrever(Fonte::M12, tit, 10, 18, corTexto(), 220);
    texto::desenhar(fd, Fonte::R12, L("Onde você quer instalar?", "Where do you want to install it?", "¿Dónde quieres instalarla?"),
                    10, PERG_Y, corTexto());
    desenharPermissoes(permissoes, PERM_Y);
    texto::desenhar(fd, Fonte::R12, L("Enter instala · Esc cancela", "Enter installs · Esc cancels", "Enter instala · Esc cancela"),
                    120, DICA_Y, corValor(), Alinha::Centro);
    linha(0);
    linha(1);
    for (int i = 0; i < 2; i++)  // depois de desenhar: contar o espaço do cartão pode demorar
        if (tem[i]) { textoLivre(i == 0, livre[i], sizeof(livre[i])); linha(i); }
    Tecla k;
    while (esperar(k)) {
        if (k == Tecla::Esc || k == Tecla::Del) return false;
        if (k == Tecla::Enter) { noC = (janela::letraApertada() >= 0 ? janela::letraApertada() : foco) == 0; return true; }
        const int outro = 1 - foco;
        const bool sobe = k == Tecla::Cima, desce = k == Tecla::Baixo, tab = k == Tecla::Tab;
        if (tem[outro] && ((sobe && foco == 1) || ((desce || tab) && foco == 0))) {
            foco = outro;
            linha(0);
            linha(1);
        } else if (sobe || tab) {
            naJanela = true;
            linha(foco);
            if (!naBarra()) return false;
            naJanela = false;
            foco = tem[0] ? 0 : 1;
            linha(0);
            linha(1);
        }
    }
    return false;
}

bool desinstalar(const char* id, const char* nome) {
    if (!permitido(nome)) return false;
    char tit[64];
    snprintf(tit, sizeof(tit), L("Desinstalar %s?", "Uninstall %s?", "¿Desinstalar %s?"), nome);
    if (popup::mostrar(popup::Categoria::Decisao, tit,
                       L("O app será removido para todas as contas do aparelho.",
                         "The app will be removed for every account on this device.",
                         "La app se quitará para todas las cuentas del equipo."), true) != popup::Escolha::Sim)
        return false;
    // Os dados do app ficam, a não ser que a pessoa peça (7.1).
    const bool dados = popup::mostrar(popup::Categoria::Decisao, L("Dados do app", "App data", "Datos de la app"),
                                      L("Apagar também os dados do app em todas as contas?",
                                        "Also delete the app's data in every account?",
                                        "¿Borrar también los datos de la app en todas las cuentas?")) == popup::Escolha::Sim;
    char p[96];
    snprintf(p, sizeof(p), "/apps/%s", id);
    const bool ok = drives::apagarPasta(apps::disco(id), p);  // C: ou cartão
    esquecerEstado(id);
    for (int i = 0; dados && hal::sdMontado() && i < contas::quantidade(); i++) {
        snprintf(p, sizeof(p), "/usuarios/%s/data/%s", contas::conta(i).id, id);
        if (SD.exists(p)) arquivos::apagarRecursivo(p);
    }
    config::tirarDaArea(id);
    registro::evento("Desinstalou %s%s", nome, dados ? " com os dados" : "");
    Serial.printf("[apps] %s desinstalado (%s)%s\n", id, ok ? "ok" : "com falha", dados ? " com os dados" : "");
    apps::recarregar();
    popup::mostrar(ok ? popup::Categoria::Sucesso : popup::Categoria::Erro, L("Desinstalar", "Uninstall", "Desinstalar"),
                   ok ? L("O app foi desinstalado.", "The app was uninstalled.", "La app se desinstaló.")
                      : L("Não foi possível apagar todos os arquivos do app.", "Some of the app's files could not be deleted.",
                          "No se pudieron borrar todos los archivos de la app."));
    return ok;
}

bool abrir(fs::FS& fs, const char* arquivo, const Combinado* c, bool daLoja) {
    janela::limparPedido();
    const char* b = strrchr(arquivo, '/');
    char titulo[64];
    strlcpy(titulo, b ? b + 1 : arquivo, sizeof(titulo));
    // Instalar vale para o aparelho todo: só um administrador (9.13).
    // [ABERTO: pedir aqui a senha de um administrador, em vez de recusar.]
    if (!permitido(titulo)) return false;
    m5remote::Segurar semRemote;
    aup::Info a;
    auto conferir = [&] {
        telaProgresso(titulo, L("Conferindo o pacote…", "Checking the package…", "Comprobando el paquete…"));
        return aup::conferir(fs, arquivo, a, progresso);
    };
    aup::Resultado r = conferir();
    // O que vem da Loja tem de ser assinado: ali não se oferece nada.
    if (r == aup::Resultado::NaoAssinado && !daLoja) {
        if (!ligarDesenvolvedor()) return false;
        r = conferir();
    }
    if (r != aup::Resultado::Ok) { avisarErro(titulo, r, a); return false; }

    bool noC = a.instalado ? a.instaladoNoC : !hal::sdMontado();
    // A Loja já perguntou tudo; vale se o pacote é mesmo o que ela mostrou.
    if (c && !a.instalado && !strcmp(c->id, a.id) && !strcmp(c->versao, a.versao) && c->permissoes == a.permissoes) {
        noC = c->noC;
    } else {
        const bool pergunta = !a.instalado && drives::cMontado() && hal::sdMontado();
        for (;;) {
            if (!confirmar(fs, arquivo, a, noC, pergunta)) return false;
            if (!pergunta || escolherDisco(a.nome[idioma::indice()], a.permissoes, noC)) break;
            if (sistema::bloqueioPendente() || janela::pedido() != Pedido::Nenhum) return false;  // Esc volta à tela de antes
        }
    }
    const char* nome = a.nome[idioma::indice()];
    telaProgresso(nome, L("Instalando… não desligue o aparelho.", "Installing… don't turn off the device.",
                          "Instalando… no apagues el equipo."));
    r = aup::instalar(fs, arquivo, a, noC, progresso);
    registro::evento("%s %s %s: %s", a.instalado ? "Atualizou" : "Instalou", nome, a.versao, aup::texto(r));
    registro::gravar();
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
    janela::limparPedido();
    const Fundo fd = Fundo::cor(corFundo());
    auto linha = [&](int i) {
        const int y = LISTA_Y + (i - topo) * PASSO;
        hal::tela().fillRect(0, y - 1, 240, 17, corFundo());
        if (i >= g_n) return;
        escrever(Fonte::R12, g_nomes[i], 20, y, corTexto(), 210);
        alvo::item(0, y - 1, 240, 17, 22, y + 7);
        if (i == foco && !barraEmFoco) seletor::desenhar(20, y, Fonte::R12, true, corFundo());
    };
    auto tudo = [&] {
        limpar();
        texto::desenhar(fd, Fonte::M12, tituloApp(), 10, 19, corTexto());
        hal::tela().drawFastHLine(0, 35, 240, corLinha());
        if (!g_n) {
            texto::desenhar(fd, Fonte::R12, L("Nenhum pacote para instalar.", "No packages to install.", "No hay paquetes para instalar."),
                            120, 62, corTexto(), Alinha::Centro);
            texto::desenhar(fd, Fonte::R12, L("Copie o .aup ou .py para a pasta instalar", "Copy the .aup or .py to the instalar folder", "Copia el .aup o .py a la carpeta instalar"),
                            120, 82, corValor(), Alinha::Centro);
            texto::desenhar(fd, Fonte::R12, L("do cartão SD.", "on the SD card.", "de la tarjeta SD."), 120, 96, corValor(), Alinha::Centro);
        }
        for (int i = topo; i < topo + VIS && g_n; i++) linha(i);
    };
    listar();
    {
        const String p = retomar("instalador");
        for (int i = 0; i < g_n; i++) if (p == g_nomes[i]) foco = i;
    }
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
            if (sistema::bloqueioPendente() || janela::pedido() != Pedido::Nenhum) break;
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
    const bool minimizar = janela::pedido() == Pedido::Minimizar;
    if (minimizar || sistema::bloqueioPendente())
        guardar("instalador", g_n ? g_nomes[foco] : "", g_n ? g_nomes[foco] : L("Nenhum pacote", "No packages", "Ningún paquete"));
    if (sistema::bloqueioPendente()) return Saida::Bloquear;
    return minimizar ? Saida::Minimizar : Saida::Fechar;
}

}  // namespace app_instalador

#include "app_loja.h"

#include <Arduino.h>
#include <M5GFX.h>
#include <memory>
#include "../core/apps.h"
#include "../core/aup.h"
#include "../core/idioma.h"
#include "../core/loja.h"
#include "../core/memoria.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "app_instalador.h"
#include "barra.h"
#include "icone_alfa.h"
#include "janela.h"
#include "popup.h"
#include "seletor.h"
#include "texto.h"

namespace app_loja {

namespace {

using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;
using namespace janela;

const char* titulo() { return L("Loja", "Store", "Tienda"); }

std::unique_ptr<loja::App[]> g_apps;
int g_n = 0;
Fundo g_fundo;  // a grade: liso, na cor do tema, com um degradê atrás do nome do app
char g_abrir[24];  // o app que a pessoa mandou abrir

bool sair() { return sistema::bloqueioPendente() || pedido() != Pedido::Nenhum || g_abrir[0]; }

void avisarErro(const char* tit, loja::Erro e) {
    const char* m;
    switch (e) {
        case loja::Erro::SemWifi:
            m = L("Sem Wi-Fi. Conecte em Configurações > Wi-Fi e tente de novo.",
                  "No Wi-Fi. Connect in Settings > Wi-Fi and try again.",
                  "Sin Wi-Fi. Conéctate en Ajustes > Wi-Fi e inténtalo de nuevo."); break;
        case loja::Erro::SemMemoria:
            m = L("Sem memória. Feche algum app e tente de novo.", "Out of memory. Close an app and try again.",
                  "Sin memoria. Cierra una app e inténtalo de nuevo."); break;
        case loja::Erro::Assinatura:
            m = L("O que chegou da internet não confere com a assinatura da Aurium Store e foi descartado. Tente de novo em alguns minutos.",
                  "What came from the internet doesn't match the Aurium Store signature and was discarded. Try again in a few minutes.",
                  "Lo que llegó de internet no coincide con la firma de Aurium Store y se descartó. Inténtalo en unos minutos."); break;
        case loja::Erro::Disco:
            m = L("Não foi possível gravar no disco. Veja se há espaço livre.", "Couldn't write to the disk. Check the free space.",
                  "No se pudo escribir en el disco. Revisa el espacio libre."); break;
        default:
            m = L("Não foi possível falar com a Aurium Store. Tente de novo.", "Couldn't reach the Aurium Store. Try again.",
                  "No se pudo contactar con Aurium Store. Inténtalo de nuevo."); break;
    }
    popup::mostrar(popup::Categoria::Erro, tit, m);
}

// Espera a tarefa da rede terminar. Falso se a pessoa desistiu (Esc) ou a tela tem de sair.
bool aguardar(const std::function<void()>& cada = nullptr) {
    Tecla k;
    while (loja::ocupada()) {
        const bool segue = esperar(k, [&] {
            if (cada) cada();
            return !loja::ocupada();
        });
        if (!segue || k == Tecla::Esc || k == Tecla::Del) {
            loja::parar();
            return false;
        }
    }
    return true;
}

// --- Imagens baixadas aos poucos, enquanto a pessoa navega --------------------------------
class Baixador {
public:
    // Chamar no ocioso. 'proxima' devolve a imagem que falta na tela (ou nullptr) e 'pronta'
    // é chamada quando uma chega.
    void passo(const std::function<const loja::Imagem*()>& proxima, const std::function<void(const loja::Imagem&)>& pronta) {
        if (loja::ocupada()) return;
        if (m_baixando) {
            m_baixando = false;
            if (m_erro == loja::Erro::Ok) pronta(m_im);
            else if (++m_falhas >= 3) Serial.println("[loja] imagens: desisti por agora");
            return;
        }
        if (m_falhas >= 3) return;  // sem internet: não insiste a cada volta
        const loja::Imagem* im = proxima();
        if (!im) return;
        m_im = *im;
        m_baixando = true;
        loja::rodar([this] { m_erro = loja::baixarImagem(m_im); });
    }
    // Antes de outro trabalho (ou de sair): este objeto não pode sumir com a tarefa nele.
    void parar() {
        if (m_baixando) loja::parar();
        m_baixando = false;
        m_falhas = 0;
    }
    ~Baixador() { parar(); }

private:
    loja::Imagem m_im;
    volatile loja::Erro m_erro = loja::Erro::Ok;
    bool m_baixando = false;
    int m_falhas = 0;
};

struct Livre { void operator()(uint8_t* p) const { free(p); } };
using Bytes = std::unique_ptr<uint8_t, Livre>;

bool desenharIcone(const loja::App& a, int x, int y, const Fundo& f) {
    size_t n;
    const Bytes d(loja::lerImagem(a.icone, n));
    if (d && n == 4 + 36 * 36 * 3 && d.get()[0] == 36 && d.get()[1] == 36) {
        icone_alfa::desenhar(d.get(), x, y, f);
        return true;
    }
    hal::tela().fillRoundRect(x + 2, y + 2, 32, 32, 6, a.cor);  // até o ícone chegar
    return false;
}

enum class Estado { NaoTem, Antigo, EmDia };
Estado estadoDe(const loja::App& a) {
    char v[16];
    if (!aup::versaoInstalada(a.id, v, sizeof(v))) return Estado::NaoTem;
    return aup::compararVersoes(a.versao, v) > 0 ? Estado::Antigo : Estado::EmDia;
}

// ==========================================================================================
// A página de um app: três partes, uma por tela, trocadas com ↑ e ↓.
//   Topo: ícone, nome, autor, categoria, o botão e os prints. Sobre: o texto. Informações.
// ==========================================================================================
constexpr int MARGEM = 10, FIM_X = 230, INFO_X = 54;
constexpr int PRINT_L = 96, PRINT_A = 54, PRINT_Y = 72, PRINT_X[2] = {18, 126};
constexpr int TITULO_Y = 18, REMOVER_Y = 33, TEXTO_Y = 36, LINHA_H = 14, LINHAS_VIS = 6;

const char* nomeCategoria(const char* c) {
    if (!strcmp(c, "jogos")) return L("Jogos", "Games", "Juegos");
    if (!strcmp(c, "ferramentas")) return L("Ferramentas", "Tools", "Herramientas");
    if (!strcmp(c, "produtividade")) return L("Produtividade", "Productivity", "Productividad");
    if (!strcmp(c, "educacao")) return L("Educação", "Education", "Educación");
    if (!strcmp(c, "midia")) return L("Mídia", "Media", "Multimedia");
    if (!strcmp(c, "comunicacao")) return L("Comunicação", "Communication", "Comunicación");
    return L("Outros", "Other", "Otros");
}

class Pagina {
public:
    Pagina(const loja::App& a) : m_a(a) {}

    void executar() {
        if (!loja::lerFicha(m_a, m_f)) { avisarErro(m_a.nome, loja::Erro::Resposta); return; }
        quebrarSobre();
        m_estado = estadoDe(m_a);
        desenhar();
        Tecla k;
        const janela::Atalhos atalhos(m_marcas, 2);
        while (esperar(k, [this] { return ocioso(); })) {
            if (k == Tecla::Esc || (k == Tecla::Del)) return;
            tecla(k);
            if (sair()) return;
        }
    }

private:
    enum Parte { TOPO, SOBRE, DADOS, N_PARTES };
    static constexpr int BOTAO = -1, NADA = -2, REMOVER = -3;  // Desinstalar, embaixo do botão

    const loja::App& m_a;
    loja::Ficha m_f;
    Estado m_estado = Estado::NaoTem;
    int m_parte = TOPO;
    int m_foco = BOTAO;     // BOTAO, REMOVER ou o número do print
    int m_primeiro = 0;     // primeiro print na tela
    int m_linha = 0;        // primeira linha do Sobre na tela
    uint16_t m_ini[64], m_tam[64];
    int m_nLinhas = 0;
    Baixador m_baixador;
    atalho::Marca m_marcas[2];  // o botão e o Desinstalar (ui/atalho.h)

    bool serve() const { return hal::modelo() == hal::Modelo::Adv ? m_f.adv : m_f.classico; }

    const char* acao() const {
        if (!serve() && m_estado == Estado::NaoTem) return L("Indisponível", "Unavailable", "No disponible");
        return m_estado == Estado::NaoTem   ? L("Instalar", "Install", "Instalar")
               : m_estado == Estado::Antigo ? L("Atualizar", "Update", "Actualizar")
                                            : L("Abrir", "Open", "Abrir");
    }

    bool instalado() const { return m_estado != Estado::NaoTem; }
    static const char* remover() { return L("Desinstalar", "Uninstall", "Desinstalar"); }

    bool ocioso() {
        if (m_parte != TOPO) return false;
        m_baixador.passo(
            [this]() -> const loja::Imagem* {
                for (int i = m_primeiro; i < m_f.nPrints && i < m_primeiro + 2; i++)
                    if (!loja::temImagem(m_f.prints[i])) return &m_f.prints[i];
                return loja::temImagem(m_a.icone) || !m_a.icone.nome[0] ? nullptr : &m_a.icone;
            },
            [this](const loja::Imagem& im) {
                if (!strcmp(im.nome, m_a.icone.nome)) desenharIcone(m_a, MARGEM, 21, Fundo::cor(corFundo()));
                for (int i = m_primeiro; i < m_f.nPrints && i < m_primeiro + 2; i++)
                    if (!strcmp(im.nome, m_f.prints[i].nome)) desenharPrint(i);
            });
        return false;
    }

    // --- Desenho ---
    void desenharBotao() {
        const int w = texto::largura(Fonte::M12, acao());
        const char* const nomes[2] = {serve() || instalado() ? acao() : nullptr, instalado() ? remover() : nullptr};
        atalho::escolher(nomes, 2, m_marcas);
        const bool cinza = !serve() && m_estado == Estado::NaoTem;
        texto::desenhar(Fundo::cor(corFundo()), Fonte::M12, acao(), FIM_X, TITULO_Y, cinza ? corValor() : seletor::cor(), Alinha::Direita);
        atalho::sublinhar(Fonte::M12, acao(), m_marcas[0].pos, FIM_X - w, TITULO_Y, seletor::cor());
        seletor::desenhar(FIM_X - w, TITULO_Y, Fonte::M12, m_foco == BOTAO, corFundo());
        if (!instalado()) return;
        texto::desenhar(Fundo::cor(corFundo()), Fonte::M12, remover(), FIM_X, REMOVER_Y, corVermelho(), Alinha::Direita);
        atalho::sublinhar(Fonte::M12, remover(), m_marcas[1].pos, FIM_X - texto::largura(Fonte::M12, remover()), REMOVER_Y, corVermelho());
        seletor::desenhar(FIM_X - texto::largura(Fonte::M12, remover()), REMOVER_Y, Fonte::M12, m_foco == REMOVER, corFundo());
    }

    void contornoPrint(int i) {
        auto& t = hal::tela();
        const int x = PRINT_X[i - m_primeiro];
        const bool f = i == m_foco;
        t.drawRect(x - 1, PRINT_Y - 1, PRINT_L + 2, PRINT_A + 2, f ? seletor::cor() : corLinha());
        t.drawRect(x - 2, PRINT_Y - 2, PRINT_L + 4, PRINT_A + 4, f ? seletor::cor() : corFundo());
    }

    void desenharPrint(int i) {
        auto& t = hal::tela();
        const int x = PRINT_X[i - m_primeiro];
        size_t n;
        const Bytes d(loja::lerImagem(m_f.prints[i], n));
        if (!d || !t.drawJpg(d.get(), n, x, PRINT_Y, PRINT_L, PRINT_A, 0, 0, 0.4f, 0.4f))
            t.fillRect(x, PRINT_Y, PRINT_L, PRINT_A, escuro() ? 0x4208 : 0xEF5D);
        contornoPrint(i);
    }

    void desenharPrints() {
        hal::tela().fillRect(0, PRINT_Y - 2, 240, PRINT_A + 4, corFundo());
        for (int i = m_primeiro; i < m_f.nPrints && i < m_primeiro + 2; i++) desenharPrint(i);
        // Há mais prints para um lado?
        auto& t = hal::tela();
        const int cy = PRINT_Y + PRINT_A / 2;
        if (m_primeiro > 0) t.fillTriangle(5, cy, 9, cy - 4, 9, cy + 4, corTexto());
        if (m_primeiro + 2 < m_f.nPrints) t.fillTriangle(234, cy, 230, cy - 4, 230, cy + 4, corTexto());
    }

    void setas() {  // ▼ e ▲: há outra parte embaixo ou em cima
        auto& t = hal::tela();
        if (m_parte < DADOS) t.fillTriangle(118, 129, 124, 129, 121, 133, corTexto());
        if (m_parte > TOPO) t.fillTriangle(222, 27, 228, 27, 225, 23, corTexto());
    }

    void desenhar() {
        auto& t = hal::tela();
        const Fundo fd = Fundo::cor(corFundo());
        limpar();
        if (m_parte == TOPO) {
            desenharIcone(m_a, MARGEM, 21, fd);
            escrever(Fonte::M12, m_a.nome, INFO_X, TITULO_Y, corTexto(),
                     FIM_X - INFO_X - texto::largura(Fonte::M12, acao()) - 16);
            escrever(Fonte::R12, m_f.autor, INFO_X, TITULO_Y + 14, corValor(),
                     FIM_X - INFO_X - (instalado() ? texto::largura(Fonte::M12, remover()) + 16 : 0));
            char b[64], tam[16];
            tamanho(tam, sizeof(tam));
            snprintf(b, sizeof(b), "%s · %s", nomeCategoria(m_f.categoria), tam);
            escrever(Fonte::R12, b, INFO_X, TITULO_Y + 28, corValor(), FIM_X - INFO_X);
            t.drawFastHLine(MARGEM, 65, FIM_X - MARGEM, corLinha());
            desenharBotao();
            desenharPrints();
        } else if (m_parte == SOBRE) {
            escrever(Fonte::M12, L("Sobre", "About", "Acerca de"), MARGEM, TITULO_Y, corTexto(), 200);
            desenharSobre();
        } else {
            escrever(Fonte::M12, L("Informações", "Information", "Información"), MARGEM, TITULO_Y, corTexto(), 200);
            desenharDados();
        }
        setas();
    }

    void tamanho(char* out, size_t tam) const {
        const uint32_t kb = (m_f.tamanho + 1023) / 1024;
        if (kb < 1024) snprintf(out, tam, "%u KB", (unsigned)kb);
        else snprintf(out, tam, idioma::atual() == idioma::Lingua::En ? "%u.%u MB" : "%u,%u MB", (unsigned)(kb / 1024), (unsigned)(kb % 1024 * 10 / 1024));
    }

    void quebrarSobre() {
        const char* s = m_f.sobre;
        char b[96];
        int i = 0;
        while (s[i] && m_nLinhas < 64) {
            int fim = i, boa = -1;  // boa: o último espaço que ainda cabe
            for (;; fim++) {
                const char c = s[fim];
                if (c && c != ' ' && c != '\n') continue;
                const int n = min(fim - i, (int)sizeof(b) - 1);
                memcpy(b, s + i, n);
                b[n] = 0;
                if (texto::largura(Fonte::R12, b) > 214 && boa >= 0) { fim = boa; break; }
                if (!c || c == '\n') break;
                boa = fim;
            }
            m_ini[m_nLinhas] = i;
            m_tam[m_nLinhas++] = fim - i;
            i = s[fim] ? fim + 1 : fim;
        }
    }

    void desenharSobre() {
        hal::tela().fillRect(0, TEXTO_Y - 1, 240, LINHAS_VIS * LINHA_H + 2, corFundo());
        for (int k = 0; k < LINHAS_VIS && m_linha + k < m_nLinhas; k++) {
            char b[96];
            const int i = m_linha + k, n = min((int)m_tam[i], (int)sizeof(b) - 1);
            memcpy(b, m_f.sobre + m_ini[i], n);
            b[n] = 0;
            escrever(Fonte::R12, b, MARGEM, TEXTO_Y + k * LINHA_H, corTexto(), 220);
        }
    }

    void desenharDados() {
        char b[96];
        int y = TEXTO_Y;
        const auto linha = [&](const char* nome, const char* valor) {
            const int w = texto::largura(Fonte::R12, nome);
            texto::desenhar(Fundo::cor(corFundo()), Fonte::R12, nome, MARGEM, y, corTexto());
            char v[96];
            cortar(Fonte::R12, valor, v, sizeof(v), FIM_X - MARGEM - w - 8);
            texto::desenhar(Fundo::cor(corFundo()), Fonte::R12, v, FIM_X, y, corValor(), Alinha::Direita);
            y += 15;
        };
        linha(L("Versão", "Version", "Versión"), m_a.versao);
        int a = 0, m = 0, d = 0;
        if (sscanf(m_f.atualizado, "%d-%d-%d", &a, &m, &d) == 3 && idioma::atual() != idioma::Lingua::En)
            snprintf(b, sizeof(b), "%02d/%02d/%04d", d, m, a);
        else strlcpy(b, m_f.atualizado, sizeof(b));
        linha(L("Última atualização", "Last updated", "Última actualización"), b);
        linha(L("Categoria", "Category", "Categoría"), nomeCategoria(m_f.categoria));
        tamanho(b, sizeof(b));
        linha(L("Tamanho", "Size", "Tamaño"), b);
        linha(L("Disponível para", "Available for", "Disponible para"),
              m_f.classico && m_f.adv ? L("M5 Cardputer e Adv", "M5 Cardputer and Adv", "M5 Cardputer y Adv")
              : m_f.adv               ? "M5 Cardputer-Adv"
                                      : "M5 Cardputer");
        app_instalador::listaPermissoes(m_f.permissoes, b, sizeof(b));
        linha(L("Permissões", "Permissions", "Permisos"), b[0] ? b : L("nenhuma", "none", "ninguno"));
    }

    // --- Teclas ---
    void irParte(int p) {
        m_parte = p;
        m_linha = 0;
        desenhar();
    }

    void focar(int novo) {
        const int antes = m_foco;
        m_foco = novo;
        if (novo >= 0 && (novo < m_primeiro || novo >= m_primeiro + 2)) {
            m_primeiro = novo < m_primeiro ? novo : novo - 1;
            desenharPrints();
        } else {
            if (antes >= 0) contornoPrint(antes);
            if (novo >= 0) contornoPrint(novo);
        }
        if (antes < 0 || novo < 0) desenharBotao();
    }

    void subirParaBarra() {
        const int volta = m_foco;
        m_foco = NADA;
        if (m_parte == TOPO) {
            desenharBotao();
            if (volta >= 0) contornoPrint(volta);
        }
        if (!naBarra([this] { return ocioso(); })) return;
        m_foco = volta;
        if (m_parte == TOPO) {
            desenharBotao();
            if (volta >= 0) contornoPrint(volta);
        }
    }

    void tecla(Tecla k) {
        if (janela::letraApertada() >= 0) {  // a letra de um botão (só no topo eles aparecem)
            if (m_parte != TOPO) return;
            focar(janela::letraApertada() == 0 ? BOTAO : REMOVER);
        }
        if (k == Tecla::Tab) {
            if (m_parte == TOPO && m_foco == BOTAO && instalado()) focar(REMOVER);
            else if (m_parte == TOPO && m_foco < 0 && m_f.nPrints) focar(m_primeiro);
            else {
                if (m_parte == TOPO && m_foco != BOTAO) focar(BOTAO);
                subirParaBarra();
            }
            return;
        }
        if (m_parte == SOBRE) {
            if (k == Tecla::Baixo && m_linha + LINHAS_VIS < m_nLinhas) { m_linha++; desenharSobre(); }
            else if (k == Tecla::Cima && m_linha > 0) { m_linha--; desenharSobre(); }
            else if (k == Tecla::Baixo) irParte(DADOS);
            else if (k == Tecla::Cima) irParte(TOPO);
            return;
        }
        if (m_parte == DADOS) {
            if (k == Tecla::Cima) irParte(SOBRE);
            return;
        }
        switch (k) {
            case Tecla::Cima:
                if (m_foco == BOTAO) subirParaBarra();
                else focar(m_foco >= 0 && instalado() ? REMOVER : BOTAO);
                break;
            case Tecla::Baixo:
                if (m_foco == BOTAO && instalado()) focar(REMOVER);
                else if (m_foco < 0 && m_f.nPrints) focar(m_primeiro);
                else irParte(SOBRE);
                break;
            case Tecla::Esquerda: if (m_foco > 0) focar(m_foco - 1); break;
            case Tecla::Direita: if (m_foco >= 0 && m_foco + 1 < m_f.nPrints) focar(m_foco + 1); break;
            case Tecla::Enter:
                if (m_foco >= 0) verPrint();
                else if (m_foco == REMOVER) apertarRemover();
                else apertarBotao();
                break;
            default: break;
        }
    }

    // O print na tela inteira, em cima até da barra. ← e → trocam; outra tecla volta.
    void verPrint() {
        Tecla k;
        for (;;) {
            size_t n;
            {
                const Bytes d(loja::lerImagem(m_f.prints[m_foco], n));
                if (!d) break;  // ainda não chegou
                hal::tela().drawJpg(d.get(), n, 0, 0, 240, 135);
            }
            k = Tecla::Nenhuma;
            teclado::Evento ev;
            bool fim = false;
            while (k == Tecla::Nenhuma && !fim) {
                // Sem a barra: esperar() a redesenharia por cima da foto.
                sistema::tick();
                if (sistema::bloqueioPendente()) return;
                while (k == Tecla::Nenhuma && teclado::proximo(ev)) {
                    if (ev.tipo == teclado::Tipo::Tecla) {
                        k = seta(ev);
                        fim = k == Tecla::Nenhuma;
                    }
                }
            }
            if (k == Tecla::Direita && m_foco + 1 < m_f.nPrints) m_foco++;
            else if (k == Tecla::Esquerda && m_foco > 0) m_foco--;
            else if (k != Tecla::Direita && k != Tecla::Esquerda) break;
        }
        if (m_foco < m_primeiro) m_primeiro = m_foco;
        if (m_foco >= m_primeiro + 2) m_primeiro = m_foco - 1;
        desenhar();
    }

    void apertarBotao() {
        if (m_estado == Estado::EmDia) { strlcpy(g_abrir, m_a.id, sizeof(g_abrir)); return; }
        if (!serve()) {
            popup::mostrar(popup::Categoria::Bloqueio, m_a.nome,
                           L("Este app não foi feito para este aparelho.", "This app was not made for this device.",
                             "Esta app no se hizo para este equipo."));
        } else if (app_instalador::permitido(m_a.nome)) {
            baixarEInstalar();
        }
        voltarDaAcao();
    }

    void apertarRemover() {
        m_baixador.parar();
        app_instalador::desinstalar(m_a.id, m_a.nome);
        voltarDaAcao();
    }

    void voltarDaAcao() {
        if (sair()) return;
        m_estado = estadoDe(m_a);
        if (!instalado() && m_foco == REMOVER) m_foco = BOTAO;
        desenhar();
    }

    void baixarEInstalar() {
        m_baixador.parar();
        // Primeira vez: pergunta o disco antes de baixar. Uma atualização fica onde o app está.
        app_instalador::Combinado c{m_a.id, m_a.versao, m_f.permissoes, false};
        const bool novo = !instalado();
        if (novo && !app_instalador::escolherDisco(m_a.nome, m_f.permissoes, c.noC)) return;
        telaProgresso(m_a.nome, L("Baixando… Esc cancela", "Downloading… Esc cancels", "Descargando… Esc cancela"));
        volatile loja::Erro erro = loja::Erro::Ok;
        loja::rodar([this, &erro] { erro = loja::baixarPacote(m_f); });
        const bool ok = aguardar([] { if (loja::total) progresso(loja::feito, loja::total); });
        loja::soltarConexao();  // o Instalador precisa da memória
        if (ok && erro == loja::Erro::Ok) app_instalador::abrir(loja::disco(), loja::arquivoPacote(), novo ? &c : nullptr);
        else if (ok) avisarErro(m_a.nome, erro);
        loja::apagarPacote();
    }
};

// ==========================================================================================
// A grade: 5 colunas x 2 linhas, sobre um fundo liso do tema (protótipo de 2026-12-21).
// ==========================================================================================
constexpr int COLS = 5, LINS = 2, POR_TELA = COLS * LINS, LADO = 36;
constexpr int CX[COLS] = {32, 78, 124, 170, 216}, CY[LINS] = {42, 84}, NOME_Y = 118;

uint16_t corNome() { return escuro() ? 0xFFFF : 0x3186; }

class Grade {
public:
    explicit Grade(int foco) : m_foco(foco) {}

    void executar(bool abrirPagina) {
        if (abrirPagina) entrar();
        if (sair()) return;
        desenhar();
        Tecla k;
        while (esperar(k, [this] { return ocioso(); })) {
            if (k == Tecla::Esc || k == Tecla::Del) return;
            if (k == Tecla::Enter) {
                entrar();
                if (sair()) return;
                desenhar();
                continue;
            }
            const int col = m_foco % COLS, lin = m_foco % POR_TELA / COLS;
            if (k == Tecla::Tab || (k == Tecla::Cima && lin == 0)) {
                seletorFoco(false);
                if (!naBarra([this] { return ocioso(); })) return;
                seletorFoco(true);
                continue;
            }
            int novo = m_foco;
            if (k == Tecla::Cima) novo -= COLS;
            else if (k == Tecla::Baixo && lin == 0 && m_foco - col + COLS < g_n) novo = min(m_foco + COLS, g_n - 1);
            else if (k == Tecla::Esquerda) novo = col ? m_foco - 1 : m_foco - POR_TELA + COLS - 1;
            else if (k == Tecla::Direita) novo = col < COLS - 1 ? m_foco + 1 : min(m_foco + POR_TELA - COLS + 1, ultimaPagina());
            if (novo < 0 || novo >= g_n || novo == m_foco) continue;
            const bool outraTela = novo / POR_TELA != m_foco / POR_TELA;
            if (!outraTela) seletorFoco(false);
            m_foco = novo;
            if (outraTela) desenhar();
            else { seletorFoco(true); desenharNome(); }
        }
    }

    // Em que app a pessoa estava, e se na página dele.
    int foco() const { return m_foco; }
    bool naPagina() const { return m_naPagina; }

private:
    int m_foco;
    bool m_naPagina = false;
    texto::Caixa m_nome;
    Baixador m_baixador;

    int primeiro() const { return m_foco / POR_TELA * POR_TELA; }
    // Na borda direita, → vai para a mesma linha da tela seguinte (ou o último app dela).
    int ultimaPagina() const { return primeiro() + POR_TELA < g_n ? g_n - 1 : m_foco; }
    static int x(int i) { return CX[i % COLS] - LADO / 2; }
    static int y(int i) { return CY[i % POR_TELA / COLS]; }

    void entrar() {
        m_baixador.parar();
        m_naPagina = true;
        std::unique_ptr<Pagina> p(new (std::nothrow) Pagina(g_apps[m_foco]));
        if (p) p->executar();
        else avisarErro(g_apps[m_foco].nome, loja::Erro::SemMemoria);
        if (!sair()) m_naPagina = false;
    }

    bool ocioso() {
        m_baixador.passo(
            [this]() -> const loja::Imagem* {
                for (int i = primeiro(); i < g_n && i < primeiro() + POR_TELA; i++)
                    if (g_apps[i].icone.nome[0] && !loja::temImagem(g_apps[i].icone)) return &g_apps[i].icone;
                return nullptr;
            },
            [this](const loja::Imagem& im) {
                for (int i = primeiro(); i < g_n && i < primeiro() + POR_TELA; i++) {
                    if (strcmp(im.nome, g_apps[i].icone.nome)) continue;
                    fundo::restaurar(g_fundo, x(i), y(i) - LADO / 2, LADO, LADO);
                    desenharIcone(g_apps[i], x(i), y(i) - LADO / 2, g_fundo);
                }
            });
        return false;
    }

    void seletorFoco(bool ligado) {
        const int xi = x(m_foco), cy = y(m_foco);
        if (ligado) seletor::triangulo(xi, cy, corTexto());
        else fundo::restaurar(g_fundo, xi - seletor::RECUO, cy - seletor::ALTURA / 2 - 1, seletor::LARGURA + 1, seletor::ALTURA + 2);
    }

    void desenharNome() {
        const loja::App& a = g_apps[m_foco];
        const Estado e = estadoDe(a);
        char b[80];
        snprintf(b, sizeof(b), "%s%s", a.nome,
                 e == Estado::Antigo  ? L(" · tem atualização", " · update available", " · hay actualización")
                 : e == Estado::EmDia ? L(" · instalado", " · installed", " · instalada")
                                      : "");
        m_nome = texto::trocar(g_fundo, m_nome, Fonte::M12, b, 120, NOME_Y, corNome(), Alinha::Centro);
    }

    void desenhar() {
        fundo::restaurar(g_fundo, 0, 15, 240, 120);
        barra::desenhar();
        m_nome = {};
        for (int i = primeiro(); i < g_n && i < primeiro() + POR_TELA; i++) desenharIcone(g_apps[i], x(i), y(i) - LADO / 2, g_fundo);
        seletorFoco(true);
        desenharNome();
        if (g_n > POR_TELA) {
            char b[12];
            snprintf(b, sizeof(b), "%d/%d", m_foco / POR_TELA + 1, (g_n - 1) / POR_TELA + 1);
            texto::desenhar(g_fundo, Fonte::R12, b, 235, NOME_Y, corNome(), Alinha::Direita);
        }
    }
};

// Traz o catálogo e lê a lista. Falso se não há o que mostrar (já avisou).
bool carregar() {
    fundo::restaurar(g_fundo, 0, 15, 240, 120);
    barra::desenhar();
    texto::desenhar(g_fundo, Fonte::M12, L("Abrindo a Loja…", "Opening the Store…", "Abriendo la Tienda…"), 120, 66, corNome(), Alinha::Centro);
    volatile loja::Erro erro = loja::Erro::Ok;
    volatile bool valido = false;
    loja::rodar([&] {
        erro = loja::sincronizar();
        if (erro != loja::Erro::Cancelado) valido = loja::catalogoValido();
    });
    if (!aguardar()) return false;
    // Sem internet, o catálogo guardado ainda serve para ver os apps.
    g_n = valido ? loja::listar(g_apps.get(), loja::MAX_APPS) : -1;
    Serial.printf("[loja] %d app(s)\n", g_n);
    if (g_n > 0) return true;
    avisarErro(titulo(), erro == loja::Erro::Ok ? loja::Erro::Resposta : (loja::Erro)erro);
    return false;
}

}  // namespace

Saida executar(char* app, size_t tam) {
    limparPedido();
    g_fundo = Fundo::cor(corFundo());
    g_fundo.gradiente = true;
    g_fundo.gradAltura = 23;
    g_fundo.gradMax = 95;  // 37% na última linha
    g_abrir[0] = 0;
    g_n = 0;
    const String voltar = retomar("loja");
    barra::definirJanela(true);
    g_apps.reset(new (std::nothrow) loja::App[loja::MAX_APPS]);
    String guardarFoco;
    if (!g_apps || !loja::abrir()) {
        avisarErro(titulo(), loja::Erro::SemMemoria);
    } else {
        if (carregar()) {
            memoria::imprimir("loja");
            int foco = 0;
            bool pagina = false;
            for (int i = 0; i < g_n; i++)
                if (voltar == g_apps[i].id) { foco = i; pagina = true; }
            Grade g(foco);
            g.executar(pagina);
            if (g.naPagina()) guardarFoco = g_apps[g.foco()].id;
        } else if (sistema::bloqueioPendente() || pedido() == Pedido::Minimizar) {
            guardarFoco = voltar;
        }
        loja::fechar();
    }
    barra::definirFoco({});
    barra::definirJanela(false);
    const bool bloquear = sistema::bloqueioPendente(), minimizar = pedido() == Pedido::Minimizar;
    if (bloquear || minimizar) {
        char resumo[64];
        strlcpy(resumo, L("Vendo os apps", "Browsing apps", "Viendo las apps"), sizeof(resumo));
        for (int i = 0; i < g_n; i++)
            if (guardarFoco == g_apps[i].id) snprintf(resumo, sizeof(resumo), L("Vendo %s", "Viewing %s", "Viendo %s"), g_apps[i].nome);
        guardar("loja", guardarFoco.c_str(), resumo);
    }
    g_apps.reset();
    if (bloquear) return Saida::Bloquear;
    if (minimizar) return Saida::Minimizar;
    if (g_abrir[0]) {
        strlcpy(app, g_abrir, tam);
        return Saida::AbrirApp;
    }
    return Saida::Fechar;
}

}  // namespace app_loja

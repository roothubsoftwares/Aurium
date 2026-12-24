#include "app_loja.h"

#include <Arduino.h>
#include <M5GFX.h>
#include <memory>
#include "../core/m5remote.h"
#include "../core/apps.h"
#include "../core/arquivos.h"
#include "../core/drives.h"
#include "../core/config.h"
#include "../core/pacotes.h"
#include "../core/wifi.h"
#include "../core/aup.h"
#include "../core/idioma.h"
#include "../core/loja.h"
#include "../core/memoria.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "app_instalador.h"
#include "barra.h"
#include "cores.h"
#include "fundo.h"
#include "icone_alfa.h"
#include "janela.h"
#include "popup.h"
#include "ponteiro.h"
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
std::unique_ptr<loja::Vitrine> g_vitrine;  // os banners e onde estão os temas
std::unique_ptr<loja::Tema> g_tema;        // os papéis de parede que estão na tela
Fundo g_fundo;  // liso, na cor do tema
char g_abrir[24];  // o app que a pessoa mandou abrir

// O que baixar. A Loja grava onde estava e sai da memória antes; no fim, abre de novo na página do
// app (regra do mantenedor, 2026-12-23: a memória é de quem está trabalhando).
struct Baixa {
    char id[24], nome[28], versao[16], sha256[65], url[200];
    uint32_t tamanho;
    uint8_t permissoes;
    bool novo, noC;
};
std::unique_ptr<Baixa> g_baixa;

bool sair() { return sistema::bloqueioPendente() || pedido() != Pedido::Nenhum || g_abrir[0] || g_baixa; }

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
        alvo::item(x, PRINT_Y, PRINT_L, PRINT_A);
        if (f) alvo::foco(x + PRINT_L / 2, PRINT_Y + PRINT_A / 2);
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
            prepararBaixa();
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

    void prepararBaixa() {
        m_baixador.parar();
        // Primeira vez: pergunta o disco antes de baixar. Uma atualização fica onde o app está.
        bool noC = false;
        if (!instalado() && !app_instalador::escolherDisco(m_a.nome, m_f.permissoes, noC)) return;
        g_baixa.reset(new (std::nothrow) Baixa);
        if (!g_baixa) { avisarErro(m_a.nome, loja::Erro::SemMemoria); return; }
        Baixa& b = *g_baixa;
        strlcpy(b.id, m_a.id, sizeof(b.id));
        strlcpy(b.nome, m_a.nome, sizeof(b.nome));
        strlcpy(b.versao, m_a.versao, sizeof(b.versao));
        strlcpy(b.sha256, m_f.sha256, sizeof(b.sha256));
        strlcpy(b.url, m_f.url, sizeof(b.url));
        b.tamanho = m_f.tamanho;
        b.permissoes = m_f.permissoes;
        b.novo = !instalado();
        b.noC = noC;
    }
};

// ==========================================================================================
// A tela principal (2026-12-23): três abas, um banner que troca sozinho e uma linha de 5 apps
// por vez, do mais baixado para o menos. A aba Papéis de parede tem um tema de 6 por tela.
// Os banners e as miniaturas vêm do catálogo, da internet, e ficam no cache com os ícones.
// ==========================================================================================
constexpr int COLS = 5, LADO = 36, NOME_Y = 117;
constexpr int CX[COLS] = {32, 78, 124, 170, 216}, ICONE_Y = 78;
constexpr int ABA_Y = 16, ABA_X = 12, ABA_LARG = 216, ABA_LINHA_Y = 32;
constexpr int BN_X = 12, BN_Y = 37, BN_L = 216, BN_A = 36;
constexpr int PP_COLS = 3, PP_X = 10, PP_Y = 37, PP_L = 68, PP_A = 38, PP_PASSO_X = 76, PP_PASSO_Y = 42;
constexpr uint32_t TROCA_MS = 5000;

class Principal {
public:
    // 'app': o app em que a pessoa estava, com a página dele aberta (-1 = começar do início).
    explicit Principal(int app) : m_abrir(app), m_aba(app >= 0 && !g_apps[app].jogo ? APPS : JOGOS) {
        montarLista();
        for (int i = 0; i < m_n; i++)
            if (m_lista[i] == app) m_foco = i;
    }

    void executar(bool abrirPagina) {
        if (abrirPagina && m_abrir >= 0) entrar(m_abrir);
        if (sair()) return;
        desenhar();
        Tecla k;
        while (esperar(k, [this] { return ocioso(); })) {
            if (k == Tecla::Esc || k == Tecla::Del) return;
            if (k == Tecla::Tab || (k == Tecla::Cima && m_zona == ABAS)) {
                if (k == Tecla::Tab && m_zona != ITENS) { mudarZona(abaixo(m_zona)); continue; }
                const Zona antes = m_zona;
                mudarZona(NENHUMA);
                if (!naBarra([this] { return ocioso(); })) return;
                mudarZona(antes == ITENS ? ABAS : antes);
                continue;
            }
            if (m_zona == ABAS) teclaAbas(k);
            else if (m_zona == BANNER) teclaBanner(k);
            else teclaItens(k);
            if (sair()) return;
        }
    }

    int naPagina() const { return m_naPagina; }  // o app da página aberta ao sair, ou -1

private:
    enum Aba { APPS, JOGOS, PAPEIS, N_ABAS };
    enum Zona { NENHUMA, ABAS, BANNER, ITENS };

    int m_abrir;
    Aba m_aba;
    Zona m_zona = ITENS;
    uint8_t m_lista[loja::MAX_APPS];  // os apps da aba, na ordem do catálogo
    int m_n = 0;
    int m_foco = 0;    // na lista de apps ou nos papéis de parede
    int m_banner = 0;
    uint32_t m_trocou = 0;
    int m_naPagina = -1;
    int m_tema = 0;
    char m_emUso[65] = "";  // SHA-256 da imagem própria da conta, se for ela o fundo
    texto::Caixa m_nome;
    Baixador m_baixador;

    bool temBanner() const { return m_aba != PAPEIS && g_vitrine->nBanners > 0; }
    Zona abaixo(Zona z) const { return z == ABAS && temBanner() ? BANNER : ITENS; }
    int nomeY() const { return m_aba == PAPEIS ? NOME_Y + 3 : NOME_Y; }  // livre do contorno das miniaturas
    int linha() const { return m_foco / COLS; }

    void montarLista() {
        m_n = 0;
        if (m_aba == PAPEIS) {
            verEmUso();
            abrirTema(m_tema);
        } else
            for (int i = 0; i < g_n; i++)
                if (g_apps[i].jogo == (m_aba == JOGOS)) m_lista[m_n++] = i;
        m_foco = 0;
    }

    void abrirTema(int i) {
        m_tema = i;
        m_n = loja::lerTema(*g_vitrine, i, *g_tema) ? g_tema->n : 0;
    }

    void entrar(int app) {
        m_baixador.parar();
        m_naPagina = app;
        {
            std::unique_ptr<Pagina> p(new (std::nothrow) Pagina(g_apps[app]));
            if (p) p->executar();
            else avisarErro(g_apps[app].nome, loja::Erro::SemMemoria);
        }
        if (!sair()) m_naPagina = -1;
    }

    // --- Teclas ---
    void teclaAbas(Tecla k) {
        if (k == Tecla::Baixo || k == Tecla::Enter) { mudarZona(abaixo(ABAS)); return; }
        const int nova = m_aba + (k == Tecla::Direita ? 1 : k == Tecla::Esquerda ? -1 : 0);
        if (nova == m_aba || nova < 0 || nova >= N_ABAS) return;
        m_aba = (Aba)nova;
        montarLista();
        desenhar();
    }

    void teclaBanner(Tecla k) {
        const int n = g_vitrine->nBanners;
        if (k == Tecla::Cima) mudarZona(ABAS);
        else if (k == Tecla::Baixo) mudarZona(ITENS);
        else if (k == Tecla::Esquerda || k == Tecla::Direita) trocarBanner((m_banner + (k == Tecla::Direita ? 1 : n - 1)) % n);
        else if (k == Tecla::Enter) {
            for (int i = 0; i < g_n; i++)
                if (!strcmp(g_apps[i].id, g_vitrine->banners[m_banner].app)) {
                    entrar(i);
                    if (!sair()) desenhar();
                    return;
                }
        }
    }

    void teclaItens(Tecla k) {
        const int cols = m_aba == PAPEIS ? PP_COLS : COLS;
        if (m_aba == PAPEIS && outroTema(k)) return;
        if (k == Tecla::Cima && m_foco < cols) { mudarZona(temBanner() ? BANNER : ABAS); return; }
        if (!m_n) return;
        if (k == Tecla::Enter) {
            if (m_aba == PAPEIS) { usarPapel(); return; }
            entrar(m_lista[m_foco]);
            if (!sair()) desenhar();
            return;
        }
        int novo = m_foco;
        if (k == Tecla::Cima) novo -= cols;
        else if (k == Tecla::Baixo && m_foco / cols < (m_n - 1) / cols) novo = min(m_foco + cols, m_n - 1);
        else if (k == Tecla::Esquerda) novo--;
        else if (k == Tecla::Direita) novo++;
        if (novo < 0 || novo >= m_n || novo == m_foco) return;
        const bool outraLinha = m_aba != PAPEIS && novo / COLS != linha();
        if (!outraLinha) marcarItem(false);
        m_foco = novo;
        if (outraLinha) desenharItens();
        else marcarItem(true);
        desenharNome();
    }

    // Passar da beirada da tela abre o tema seguinte ou o anterior.
    bool outroTema(Tecla k) {
        const int col = m_foco % PP_COLS;
        const bool desce = k == Tecla::Baixo && m_foco / PP_COLS == (m_n - 1) / PP_COLS, vai = k == Tecla::Direita && m_foco == m_n - 1;
        const bool sobe = k == Tecla::Cima && m_foco < PP_COLS, volta = k == Tecla::Esquerda && m_foco == 0;
        const int novo = m_tema + (desce || vai) - (sobe || volta);
        if (!m_n || novo == m_tema || novo < 0 || novo >= g_vitrine->nTemas) return false;
        m_baixador.parar();
        abrirTema(novo);
        const int fim = max(0, m_n - 1);
        m_foco = vai ? 0 : volta ? fim : min(desce ? col : fim / PP_COLS * PP_COLS + col, fim);
        desenhar();
        return true;
    }

    void mudarZona(Zona z) {
        const Zona antes = m_zona;
        m_zona = z;
        m_trocou = millis();
        for (const Zona x : {antes, z}) {
            if (x == ABAS) desenharAbas();
            else if (x == BANNER) {
                contorno(BN_X, BN_Y, BN_L, BN_A, z == BANNER);
                if (z == BANNER) alvo::foco(BN_X + BN_L / 2, BN_Y + BN_A / 2);
            }
            else if (x == ITENS && m_n) marcarItem(z == ITENS);
        }
        desenharNome();
    }

    // --- Imagens da internet ---
    const loja::Imagem* falta() const {
        const auto quer = [](const loja::Imagem& im) { return im.nome[0] && !loja::temImagem(im); };
        if (m_aba == PAPEIS) {
            for (int i = 0; i < m_n; i++)
                if (quer(g_tema->papeis[i].imagem)) return &g_tema->papeis[i].imagem;
            return nullptr;
        }
        const int nb = g_vitrine->nBanners;
        if (nb && quer(g_vitrine->banners[m_banner].imagem)) return &g_vitrine->banners[m_banner].imagem;
        for (int i = linha() * COLS; i < m_n && i < (linha() + 1) * COLS; i++)
            if (quer(g_apps[m_lista[i]].icone)) return &g_apps[m_lista[i]].icone;
        for (int i = 0; i < nb; i++)
            if (quer(g_vitrine->banners[i].imagem)) return &g_vitrine->banners[i].imagem;
        return nullptr;
    }

    void chegou(const loja::Imagem& im) {
        if (m_aba == PAPEIS) {
            for (int i = 0; i < m_n; i++)
                if (!strcmp(im.nome, g_tema->papeis[i].imagem.nome)) desenharPapel(i);
            return;
        }
        if (temBanner() && !strcmp(im.nome, g_vitrine->banners[m_banner].imagem.nome)) desenharBanner();
        for (int i = linha() * COLS; i < m_n && i < (linha() + 1) * COLS; i++)
            if (!strcmp(im.nome, g_apps[m_lista[i]].icone.nome)) desenharApp(i);
    }

    bool ocioso() {
        // Com o foco no banner ele para: o Enter abre o que a pessoa está vendo.
        if (temBanner() && m_zona != BANNER && millis() - m_trocou > TROCA_MS) {
            const int prox = (m_banner + 1) % g_vitrine->nBanners;
            if (prox != m_banner && loja::temImagem(g_vitrine->banners[prox].imagem)) trocarBanner(prox);
            m_trocou = millis();
        }
        m_baixador.passo([this] { return falta(); }, [this](const loja::Imagem& im) { chegou(im); });
        return false;
    }

    // --- Desenho ---
    static void contorno(int x, int y, int w, int h, bool ligado) {
        auto& t = hal::tela();
        const uint16_t c = ligado ? seletor::cor() : corFundo();
        t.drawRect(x - 2, y - 2, w + 4, h + 4, c);
        t.drawRect(x - 3, y - 3, w + 6, h + 6, c);
    }

    // Imagem crua do catálogo; até ela chegar, um retângulo liso.
    static void desenharCrua(const loja::Imagem& im, int x, int y, int w, int h) {
        size_t n;
        const Bytes d(loja::lerImagem(im, n));
        if (d && n == 4 + (size_t)w * h * 2 && d.get()[0] == w && d.get()[1] == h)
            hal::tela().pushImage(x, y, w, h, (const lgfx::swap565_t*)(d.get() + 4));
        else
            hal::tela().fillRect(x, y, w, h, cor::tema(escuro()).faixa);
    }

    void desenharAbas() {
        auto& t = hal::tela();
        const char* const nomes[N_ABAS] = {L("Aplicativos", "Apps", "Aplicaciones"), L("Jogos", "Games", "Juegos"),
                                           L("Papéis de parede", "Wallpapers", "Fondos")};
        int w[N_ABAS], soma = 0;
        for (int i = 0; i < N_ABAS; i++) soma += w[i] = texto::largura(Fonte::M12, nomes[i]);
        const int vao = min(28, (ABA_LARG - soma) / 2);
        t.fillRect(0, 15, 240, ABA_LINHA_Y - 14, corFundo());
        t.drawFastHLine(0, ABA_LINHA_Y, 240, corLinha());
        for (int i = 0, x = ABA_X; i < N_ABAS; x += w[i++] + vao) {
            const bool vale = i == m_aba;
            texto::desenhar(g_fundo, vale ? Fonte::M12 : Fonte::R12, nomes[i], x, ABA_Y, vale ? corTexto() : corValor());
            alvo::aba(x - 6, 15, w[i] + 12, ABA_LINHA_Y - 15);
            if (!vale) continue;
            t.fillRect(x - 2, ABA_LINHA_Y - 1, w[i] + 4, 2, seletor::cor());
            if (m_zona == ABAS) seletor::desenhar(x, ABA_Y, Fonte::M12, true, corFundo());
        }
    }

    void desenharBanner() {
        auto& t = hal::tela();
        const int n = g_vitrine->nBanners;
        desenharCrua(g_vitrine->banners[m_banner].imagem, BN_X, BN_Y, BN_L, BN_A);
        for (int i = 0; n > 1 && i < n; i++)  // um ponto para cada banner
            t.fillRect(BN_X + BN_L - 7 - (n - 1 - i) * 7, BN_Y + BN_A - 7, 4, 4, i == m_banner ? cor::BRANCO : cor::rgb(0x1E5A22));
        alvo::item(BN_X, BN_Y, BN_L, BN_A);
        if (m_zona == BANNER) alvo::foco(BN_X + BN_L / 2, BN_Y + BN_A / 2);
    }

    void trocarBanner(int i) {
        m_banner = i;
        m_trocou = millis();
        desenharBanner();
        if (m_zona == BANNER) desenharNome();
    }

    void desenharApp(int i) {
        const int cx = CX[i % COLS];
        desenharIcone(g_apps[m_lista[i]], cx - LADO / 2, ICONE_Y, g_fundo);
        alvo::item(cx - 23, ICONE_Y - 1, 46, LADO + 4, cx, ICONE_Y + LADO / 2);
    }

    static int xPapel(int i) { return PP_X + i % PP_COLS * PP_PASSO_X; }
    static int yPapel(int i) { return PP_Y + i / PP_COLS * PP_PASSO_Y; }
    void desenharPapel(int i) {
        desenharCrua(g_tema->papeis[i].imagem, xPapel(i), yPapel(i), PP_L, PP_A);
        alvo::item(xPapel(i), yPapel(i), PP_L, PP_A);
        if (m_zona == ITENS && i == m_foco) alvo::foco(xPapel(i) + PP_L / 2, yPapel(i) + PP_A / 2);
    }

    void marcarItem(bool ligado) {
        if (m_aba == PAPEIS) {
            contorno(xPapel(m_foco), yPapel(m_foco), PP_L, PP_A, ligado);
            if (ligado) alvo::foco(xPapel(m_foco) + PP_L / 2, yPapel(m_foco) + PP_A / 2);
        }
        else seletor::desenharEm(CX[m_foco % COLS] - LADO / 2, ICONE_Y + LADO / 2, ligado, corFundo());
    }

    void desenharItens() {
        auto& t = hal::tela();
        if (m_aba == PAPEIS) {
            for (int i = 0; i < m_n; i++) desenharPapel(i);
            char p[8];  // em que tema está
            snprintf(p, sizeof(p), "%d/%d", m_tema + 1, g_vitrine->nTemas);
            if (m_n) texto::desenhar(g_fundo, Fonte::R12, p, 234, nomeY(), corValor(), Alinha::Direita);
        } else {
            t.fillRect(0, ICONE_Y - 1, 240, 135 - ICONE_Y + 1, corFundo());
            m_nome = {};
            for (int i = linha() * COLS; i < m_n && i < (linha() + 1) * COLS; i++) desenharApp(i);
            // Há mais apps embaixo ou em cima?
            if (linha() < (m_n - 1) / COLS) t.fillTriangle(228, NOME_Y + 5, 233, NOME_Y + 5, 230, NOME_Y + 9, corTexto());
            if (linha() > 0) t.fillTriangle(217, NOME_Y + 9, 222, NOME_Y + 9, 219, NOME_Y + 5, corTexto());
        }
        if (m_zona == ITENS && m_n) marcarItem(true);
    }

    void desenharNome(const char* aviso = nullptr) {
        char b[80] = "";
        if (aviso) strlcpy(b, aviso, sizeof(b));
        else if (!m_n && m_zona != BANNER) strlcpy(b, L("Nada aqui ainda", "Nothing here yet", "Aún no hay nada"), sizeof(b));
        else if (m_zona == BANNER) {
            for (int i = 0; i < g_n; i++)
                if (!strcmp(g_apps[i].id, g_vitrine->banners[m_banner].app)) strlcpy(b, g_apps[i].nome, sizeof(b));
        } else if (m_zona == ITENS && m_aba == PAPEIS) {
            const loja::Papel& p = g_tema->papeis[m_foco];
            snprintf(b, sizeof(b), "%s · %s%s", g_tema->nome, p.nome, emUso(p) ? L(" · em uso", " · in use", " · en uso")
                                                                        : noAparelho(p) ? L(" · no aparelho", " · on device", " · en el aparato") : "");
        } else if (m_zona == ITENS) {
            const loja::App& a = g_apps[m_lista[m_foco]];
            const Estado e = estadoDe(a);
            snprintf(b, sizeof(b), "%s%s", a.nome,
                     e == Estado::Antigo  ? L(" · tem atualização", " · update available", " · hay actualización")
                     : e == Estado::EmDia ? L(" · instalado", " · installed", " · instalada")
                                          : "");
        }
        m_nome = texto::trocar(g_fundo, m_nome, Fonte::M12, b, 120, nomeY(), corTexto(), Alinha::Centro);
    }

    void desenhar() {
        limpar();
        m_nome = {};
        desenharAbas();
        if (temBanner()) {
            desenharBanner();
            contorno(BN_X, BN_Y, BN_L, BN_A, m_zona == BANNER);
        }
        m_trocou = millis();
        desenharItens();
        desenharNome();
    }

    // --- Papéis de parede ---
    // Os papéis ficam no cartão, em /system/wallpapers, e aparecem em Personalizar, onde dá para
    // apagar (ui/fundo.h). Sem o cartão, o escolhido vira a imagem própria da conta, no C:.
    static bool noAparelho(const loja::Papel& p) {
        char c[56];
        fundo::caminhoPapel(p.id, c, sizeof(c));
        return fundo::numero(p.id) == 0 || drives::existe(c);
    }
    void verEmUso() {
        m_emUso[0] = 0;
        if (config::conta().fundoArea != fundo::PREF_PROPRIA) return;
        char c[64];
        fundo::caminhoProprio(config::idConta(), false, c, sizeof(c));
        if (!loja::hashDoC(c, m_emUso)) m_emUso[0] = 0;
    }
    bool emUso(const loja::Papel& p) const {
        const int32_t pref = config::conta().fundoArea;
        if (pref == fundo::PREF_PROPRIA) return m_emUso[0] && !strncmp(m_emUso, p.arquivo.nome, 64);
        const int w = fundo::numero(p.id);
        return w >= 0 && w == (pref == config::COR_PADRAO ? 0 : fundo::imagemDaPref(pref));
    }

    // Enter: baixa se faltar e já põe na área de trabalho.
    void usarPapel() {
        const loja::Papel& p = g_tema->papeis[m_foco];
        if (emUso(p)) return;
        loja::Erro e = loja::Erro::Ok;
        const bool cartao = hal::sdMontado();
        if (!noAparelho(p)) {
            if (!loja::temImagem(p.arquivo)) e = baixarPapel(p);
            if (sair()) return;
            char c[64];
            if (cartao) {
                fundo::caminhoPapel(p.id, c, sizeof(c));
                arquivos::criarPastas("/system/wallpapers");
            } else {
                fundo::caminhoProprio(config::idConta(), false, c, sizeof(c));
            }
            if (e == loja::Erro::Ok && !loja::copiarPapel(p, c)) e = loja::Erro::Disco;
            if (e == loja::Erro::Ok && cartao) pacotes::marcarApagado(c, false);
        }
        if (e == loja::Erro::Ok) {
            if (noAparelho(p)) {
                if (!fundo::usarPapel(p.id, false)) e = loja::Erro::Disco;
            } else {
                config::conta().fundoArea = fundo::PREF_PROPRIA;
                config::conta().papelArea[0] = 0;
                config::salvarConta();
            }
        }
        if (e != loja::Erro::Ok) {
            if (e != loja::Erro::Cancelado) {
                avisarErro(p.nome, e);
                if (!sair()) desenhar();
            } else desenharNome();
            return;
        }
        verEmUso();
        desenharNome();
    }

    loja::Erro baixarPapel(const loja::Papel& p) {
        m_baixador.parar();
        static volatile loja::Erro erro;
        static loja::Papel qual;
        qual = p;
        int mostrado = -1;
        loja::rodar([] { erro = loja::baixarPapel(qual); });
        Tecla k;
        while (loja::ocupada()) {
            const bool segue = esperar(k, [&] {
                const int pct = loja::total ? (int)(loja::feito * 10 / loja::total) * 10 : 0;
                if (pct != mostrado) {
                    char b[40];
                    snprintf(b, sizeof(b), L("Baixando… %d%%", "Downloading… %d%%", "Descargando… %d%%"), mostrado = pct);
                    desenharNome(b);
                }
                return !loja::ocupada();
            });
            if (!segue || k == Tecla::Esc || k == Tecla::Del) loja::parar();
        }
        return erro;
    }
};

// Com a Loja já fora da memória: só o download e, depois dele, só o Instalador.
void baixar(const Baixa& b) {
    m5remote::Segurar semRemote;  // num pacote grande, a ligação dele voltava no meio
    memoria::imprimir("antes de baixar");
    telaProgresso(b.nome, L("Baixando… Esc cancela", "Downloading… Esc cancels", "Descargando… Esc cancela"));
    if (!loja::abrir()) { avisarErro(b.nome, loja::Erro::SemMemoria); return; }
    volatile loja::Erro erro = loja::Erro::Ok;
    loja::rodar([&] { erro = loja::baixarPacote(b.url, b.tamanho, b.sha256); });
    const bool ok = aguardar([] { if (loja::total) progresso(loja::feito, loja::total); });
    loja::fechar();
    memoria::imprimir("baixou");
    const app_instalador::Combinado c{b.id, b.versao, b.permissoes, b.noC};
    if (ok && erro == loja::Erro::Ok) app_instalador::abrir(loja::disco(), loja::arquivoPacote(), b.novo ? &c : nullptr, true);
    else if (ok) avisarErro(b.nome, erro);
    loja::apagarPacote();
    memoria::imprimir("instalou");
}

// Traz o catálogo e lê a lista. Falso se não há o que mostrar (já avisou). Voltando de um download,
// vale o que está guardado: não liga de novo.
bool carregar(bool daRede) {
    fundo::restaurar(g_fundo, 0, 15, 240, 120);
    barra::desenhar();
    texto::desenhar(g_fundo, Fonte::M12, L("Abrindo a Loja…", "Opening the Store…", "Abriendo la Tienda…"), 120, 66, corTexto(), Alinha::Centro);
    volatile loja::Erro erro = loja::Erro::Ok;
    volatile bool valido = false;
    loja::rodar([&] {
        if (daRede) erro = loja::sincronizar();
        if (erro != loja::Erro::Cancelado) valido = loja::catalogoValido();
    });
    if (!aguardar()) return false;
    // Sem internet, o catálogo guardado ainda serve para ver os apps.
    g_n = valido ? loja::listar(g_apps.get(), loja::MAX_APPS, *g_vitrine) : -1;
    Serial.printf("[loja] %d app(s)\n", g_n);
    if (g_n > 0) return true;
    avisarErro(titulo(), erro == loja::Erro::Ok ? loja::Erro::Resposta : (loja::Erro)erro);
    return false;
}

}  // namespace

Saida passada(char* app, size_t tam, bool daRede) {
    limparPedido();
    g_fundo = Fundo::cor(corFundo());
    g_abrir[0] = 0;
    g_n = 0;
    const String voltar = retomar("loja");
    barra::definirJanela(true);
    g_apps.reset(new (std::nothrow) loja::App[loja::MAX_APPS]);
    g_vitrine.reset(new (std::nothrow) loja::Vitrine);
    g_tema.reset(new (std::nothrow) loja::Tema);
    String guardarFoco;
    if (!g_apps || !g_vitrine || !g_tema || !loja::abrir()) {
        avisarErro(titulo(), loja::Erro::SemMemoria);
    } else {
        if (carregar(daRede)) {
            memoria::imprimir("loja");
            int foco = -1;
            bool pagina = false;
            for (int i = 0; i < g_n; i++)
                if (voltar == g_apps[i].id) { foco = i; pagina = true; }
            Principal g(foco);
            g.executar(pagina);
            if (g.naPagina() >= 0) guardarFoco = g_apps[g.naPagina()].id;
        } else if (sistema::bloqueioPendente() || pedido() == Pedido::Minimizar) {
            guardarFoco = voltar;
        }
        loja::fechar();
    }
    barra::definirFoco({});
    barra::definirJanela(false);
    const bool bloquear = sistema::bloqueioPendente(), minimizar = pedido() == Pedido::Minimizar;
    if (bloquear || minimizar || g_baixa || g_abrir[0]) {
        char resumo[64];
        strlcpy(resumo, L("Vendo os apps", "Browsing apps", "Viendo las apps"), sizeof(resumo));
        for (int i = 0; i < g_n; i++)
            if (guardarFoco == g_apps[i].id) snprintf(resumo, sizeof(resumo), L("Vendo %s", "Viewing %s", "Viendo %s"), g_apps[i].nome);
        guardar("loja", guardarFoco.c_str(), resumo);
    }
    g_apps.reset();
    g_vitrine.reset();
    g_tema.reset();
    if (bloquear) return Saida::Bloquear;
    if (minimizar) return Saida::Minimizar;
    if (g_abrir[0]) {
        strlcpy(app, g_abrir, tam);
        return Saida::AbrirApp;
    }
    return Saida::Fechar;
}

Saida executar(char* app, size_t tam) {
    g_baixa.reset();
    for (bool daRede = true;; daRede = false) {
        const Saida s = passada(app, tam, daRede);
        const std::unique_ptr<Baixa> b = std::move(g_baixa);
        if (!b || s != Saida::Fechar) return s;
        baixar(*b);
    }
}

}  // namespace app_loja

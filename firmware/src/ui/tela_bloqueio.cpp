#include "tela_bloqueio.h"
#include "aviso_bateria.h"

#include <Arduino.h>
#include <SD.h>
#include "esp_heap_caps.h"
#include "../core/clima.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/idioma.h"
#include "../core/relogio.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "ponteiro.h"
#include "../hal/teclado.h"
#include "cores.h"
#include "fundo.h"
#include "icone_alfa.h"
#include "navegar.h"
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
    Fundo f = fundo::daConta(config::conta().fundoBloqueio, true, config::idConta());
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
    alvo::tecla(0, 0, 240, 135, teclado::Tecla::Cima, 2, 2);
}

// Qualquer tecla abre (2026-12-21; antes só o ▲, que continua como a dica na tela).
bool abre(const teclado::Evento& ev) { return ev.tipo == teclado::Tipo::Tecla; }

bool g_fechou = false;

// Ao abrir (2026-12-21): o bloco da hora (temperatura, hora, data e ▲, de y 58 até o fim)
// sobe e sai pelo alto em 0,6 s; embaixo dele fica o wallpaper sem o gradiente, onde a tela de senha
// é desenhada. O bloco é lido de volta da tela uma vez (240 x 77 x 2 = 37 KB, só durante a
// animação). Sem RAM para isso, devolve false e quem chama faz o fade.
bool subirBloco(const Fundo& f) {
    constexpr int Y0 = 58, H = fundo::ALTURA - Y0;
    auto& t = hal::tela();
    uint16_t* buf = (uint16_t*)malloc(fundo::LARGURA * H * 2);
    if (!buf) return false;
    for (int y = 0; y < H; y += 8) t.readRect(0, Y0 + y, fundo::LARGURA, (H - y) < 8 ? H - y : 8, buf + y * fundo::LARGURA);
    Fundo limpo = f;
    limpo.gradiente = false;
    // 0,6 s marcados pelo relógio, começando devagar e acelerando (y cai com o quadrado do tempo).
    constexpr uint32_t DURACAO = 600;
    const uint32_t t0 = millis();
    int y = Y0;
    while (y + H > 0) {
        const uint32_t dt = millis() - t0;
        const float k = dt >= DURACAO ? 1.0f : (float)dt / DURACAO;
        int ny = Y0 - (int)((Y0 + H) * k * k + 0.5f);
        if (dt >= DURACAO) ny = -H;
        if (ny == y) { delay(2); continue; }
        const int corte = ny < 0 ? -ny : 0;  // linhas do bloco que já saíram por cima
        if (H - corte > 0)
            t.pushImage(0, ny + corte, fundo::LARGURA, H - corte, (const lgfx::swap565_t*)(buf + corte * fundo::LARGURA));
        const int ey = ny + H > 0 ? ny + H : 0;  // a faixa que o bloco deixou para trás
        if (y + H - ey > 0) fundo::restaurar(limpo, 0, ey, fundo::LARGURA, y + H - ey);
        y = ny;
    }
    free(buf);
    return true;
}
bool g_acender = false;  // conta sem senha: a tela de antes entra acendendo

// A tela de antes do bloqueio vai para o SD em faixas de 8 linhas (a tela devolve os
// pixels pela SPI; sem framebuffer, seção 6) e volta depois de desbloquear.
constexpr const char* ARQ_TELA = "/cache/.tela.raw";
constexpr int FAIXA = 8;

bool guardarTela() {
    if (!hal::sdMontado()) return false;
    auto& t = hal::tela();
    const int W = t.width(), H = t.height();
    uint16_t* buf = (uint16_t*)malloc(W * FAIXA * 2);
    if (!buf) return false;
    if (!SD.exists("/cache")) SD.mkdir("/cache");
    File f = SD.open(ARQ_TELA, FILE_WRITE);
    bool ok = (bool)f;
    for (int y = 0; ok && y < H; y += FAIXA) {
        const int h = (H - y) < FAIXA ? (H - y) : FAIXA;
        t.readRect(0, y, W, h, buf);  // vem em swap565
        ok = f.write((const uint8_t*)buf, W * h * 2) == (size_t)(W * h * 2);
    }
    if (f) f.close();
    free(buf);
    if (!ok) SD.remove(ARQ_TELA);
    return ok;
}

// Sem o cartão (ou com ele cheio), a tela vai para a RAM, só durante o bloqueio e só se
// sobrar memória para o resto (o clima usa ~45 KB de TLS): 240 x 135 x 2 = 64.800 bytes.
constexpr size_t MARGEM_RAM = 64 * 1024;
uint16_t* g_telaRam = nullptr;

bool guardarTelaRam() {
    auto& t = hal::tela();
    const size_t tam = (size_t)t.width() * t.height() * 2;
    if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < tam + MARGEM_RAM) return false;
    g_telaRam = (uint16_t*)malloc(tam);
    if (!g_telaRam) return false;
    for (int y = 0; y < t.height(); y += FAIXA) {
        const int h = (t.height() - y) < FAIXA ? (t.height() - y) : FAIXA;
        t.readRect(0, y, t.width(), h, g_telaRam + (size_t)y * t.width());
    }
    return true;
}

bool restaurarTelaRam() {
    if (!g_telaRam) return false;
    auto& t = hal::tela();
    t.pushImage(0, 0, t.width(), t.height(), (const lgfx::swap565_t*)g_telaRam);
    free(g_telaRam);
    g_telaRam = nullptr;
    return true;
}

void descartarTelaRam() {
    free(g_telaRam);
    g_telaRam = nullptr;
}

bool restaurarTela() {
    auto& t = hal::tela();
    const int W = t.width(), H = t.height();
    uint16_t* buf = (uint16_t*)malloc(W * FAIXA * 2);
    File f = SD.open(ARQ_TELA, FILE_READ);
    bool ok = buf && f;
    for (int y = 0; ok && y < H; y += FAIXA) {
        const int h = (H - y) < FAIXA ? (H - y) : FAIXA;
        ok = f.read((uint8_t*)buf, W * h * 2) == W * h * 2;
        if (ok) t.pushImage(0, y, W, h, (const lgfx::swap565_t*)buf);
    }
    if (f) f.close();
    free(buf);
    SD.remove(ARQ_TELA);  // não deixa a tela da conta no cartão
    return ok;
}

}  // namespace

bool fechouProgramas() { return g_fechou; }

bool noLugar() {
    int conta = -1;
    for (int i = 0; i < contas::quantidade(); i++)
        if (!strcmp(contas::conta(i).id, config::idConta())) conta = i;
    if (conta < 0) return true;
    g_fechou = false;
    aviso_bateria::pausar(true);  // nenhum aviso por cima do bloqueio e da senha
    navegar::pausar(true);        // nem atalhos do sistema
    struct Retomar { ~Retomar() { aviso_bateria::pausar(false); navegar::pausar(false); } } retomar;
    struct Alvos { alvo::Guardados* g = alvo::guardar(); ~Alvos() { alvo::devolver(g); } } alvos;
    const uint32_t t0 = millis();
    const bool guardou = guardarTela();
    const bool naRam = !guardou && guardarTelaRam();
    Serial.printf("[bloqueio] tela %s (%lu ms)\n",
                  guardou ? "guardada no SD" : naRam ? "guardada na RAM" : "NAO guardada", millis() - t0);
    const Saida s = executar(conta);
    if (s == Saida::TrocarPerfil) {
        if (g_acender) { g_acender = false; sistema::definirBrilho(sistema::brilho()); }
        if (guardou) SD.remove(ARQ_TELA);
        descartarTelaRam();
        return false;
    }
    // A tela de antes volta com fade-in de 0,5 s (2026-12-21).
    if (!g_acender) sistema::esmaecer(false, 150);  // com o fade de reserva, já está apagada
    const bool voltou = guardou ? restaurarTela() : restaurarTelaRam();
    Serial.printf("[bloqueio] desbloqueado; tela %s; pilha livre %u bytes\n", voltou ? "de volta" : "PERDIDA",
                  (unsigned)uxTaskGetStackHighWaterMark(nullptr));
    if (!voltou) hal::tela().fillScreen(0x0000);
    g_acender = false;
    sistema::esmaecer(true, 500);
    return true;
}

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
            if (!abre(ev)) continue;
            // O bloco da hora sobe; sem RAM para isso, fade pela luz da tela.
            const bool fade = !subirBloco(e.fundo);
            if (fade) sistema::esmaecer(false);
            if (!temSenha) { g_acender = fade; return Saida::Desbloqueou; }
            switch (tela_login::senhaDesbloqueio(conta, fade)) {
                case tela_login::Desbloqueio::Entrou: return Saida::Desbloqueou;
                case tela_login::Desbloqueio::TrocarConta: g_fechou = false; return Saida::TrocarPerfil;
                case tela_login::Desbloqueio::TrocarPerfil: g_fechou = true; return Saida::TrocarPerfil;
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

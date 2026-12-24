#include "central.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <SD.h>
#include "esp_task_wdt.h"
#include "../app/lua_app.h"
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "../ui/app_instalador.h"
#include "../ui/janela.h"
#include "../ui/navegar.h"
#include "../ui/popup.h"
#include "../ui/tela_guardada.h"
#include "apps.h"
#include "assinatura.h"
#include "aup.h"
#include "config.h"
#include "contas.h"
#include "drives.h"
#include "idioma.h"
#include "m5remote.h"
#include "usb_modo.h"
#include "ota.h"
#include "registro.h"
#include "sistema.h"

namespace central {

namespace {

using janela::L;

enum class Passo : uint8_t {
    Nada,
    RecebendoApp,
    InstalarApp,       // o pacote chegou inteiro: conferir e perguntar
    PedirSistema,      // chegou a assinatura: conferir e perguntar
    RecebendoSistema,  // indo direto para a outra parte da flash
};

constexpr uint32_t MAX_PACOTE = 8 * 1024 * 1024;
constexpr uint32_t FOLGA_C = 64 * 1024;
constexpr uint32_t PARADO_MS = 20000;  // sem um pedaço novo: desiste
constexpr size_t MAX_SIG = 480;
constexpr size_t PEDACO_LOG = 1024;

bool g_ligada = false;
bool g_mostrando = false;
char g_pc[33] = "";
Passo g_passo = Passo::Nada;
File g_arq;
bool g_noC = false;          // onde o PC pediu para instalar
bool g_pacoteNoC = false;    // onde o pacote está sendo guardado
uint32_t g_total = 0, g_feito = 0, g_ultimo = 0;
uint32_t g_lendoAte = 0;     // o PC está lendo o registro
char* g_sig = nullptr;       // as duas linhas, só durante a pergunta

void mandar(JsonDocument& d) {
    String s;
    serializeJson(d, s);
    m5remote::mandarCentral(s.c_str());
}

void dizer(const char* t) {
    JsonDocument d;
    d["t"] = t;
    mandar(d);
}

void negar(const char* motivo) {
    JsonDocument d;
    d["t"] = "nao";
    d["motivo"] = motivo;
    mandar(d);
    Serial.printf("[central] nao: %s\n", motivo);
}

void mandarRecebido() {
    uint8_t m[5] = {'a'};
    memcpy(m + 1, &g_feito, 4);
    m5remote::mandarCentral(m, sizeof(m));
}

bool ehAdmin() {
    for (int i = 0; i < contas::quantidade(); i++)
        if (!strcmp(contas::conta(i).id, config::idConta())) return contas::conta(i).admin;
    return false;
}

fs::FS& discoPacote() { return g_pacoteNoC ? drives::c() : (fs::FS&)SD; }
const char* arquivoPacote() { return g_pacoteNoC ? "/.pc.aup" : "/cache/pc.aup"; }

void apagarPacote() {
    if (g_arq) g_arq.close();
    if (g_pacoteNoC ? !drives::cMontado() : !hal::sdMontado()) return;
    if (drives::existeEm(discoPacote(), arquivoPacote())) discoPacote().remove(arquivoPacote());
}

void soltar() {
    if (g_passo == Passo::RecebendoSistema) ota::fluxoCancelar();
    if (g_passo == Passo::RecebendoApp || g_passo == Passo::InstalarApp) apagarPacote();
    free(g_sig);
    g_sig = nullptr;
    g_passo = Passo::Nada;
    g_total = g_feito = 0;
}

// Dá para mostrar um pop-up agora? Senão, o motivo que o PC explica à pessoa.
const char* impedimento() {
    if (!config::idConta()[0]) return "entre_na_conta";
    if (!ehAdmin()) return "nao_admin";
    if (sistema::telaApagada() || sistema::bloqueado() || sistema::bloqueioPendente()) return "bloqueado";
    if (popup::aberto() || g_mostrando) return "aviso_aberto";
    const auto r = m5remote::estado();
    if (r == m5remote::Estado::EmSessao || r == m5remote::Estado::Vendo) return "em_sessao";
    return nullptr;
}

void info() {
    // Antes do login a lista de apps ainda não foi lida.
    if (!config::idConta()[0]) apps::recarregar();
    JsonDocument d;
    d["t"] = "info";
    d["versao"] = AURIUM_VERSAO;
    d["parte"] = ota::parteAtual();
    d["nome"] = config::aparelho().nome;
    d["modelo"] = hal::nomeModelo();
    d["aparelho"] = hal::modelo() == hal::Modelo::Adv ? "cardputer_adv" : "cardputer";
    d["bateria"] = hal::bateriaPorcento();
    d["carregando"] = hal::carregando();
    d["admin"] = ehAdmin();
    d["dev"] = config::aparelho().modoDesenvolvedor;
    const char* imp = impedimento();
    if (imp) d["impede"] = imp;
    d["log"] = true;  // sabe mandar o registro (só no modo desenvolvedor)
    if (drives::cMontado()) {
        d["c"].add(drives::cUsado());
        d["c"].add(drives::cTotal());
    }
    if (hal::sdMontado()) {
        d["d"].add(SD.usedBytes());
        d["d"].add(SD.totalBytes());
    }
    mandar(d);
    for (int i = 0; i < apps::quantidade(); i++) {
        const apps::App& a = apps::app(i);
        if (!a.lua) continue;
        char v[16] = "";
        aup::versaoInstalada(a.id, v, sizeof(v));
        JsonDocument x;
        x["t"] = "app";
        x["id"] = a.id;
        x["nome"] = apps::nome(i);
        x["versao"] = v;
        x["c"] = a.noC;
        mandar(x);
        esp_task_wdt_reset();
    }
    dizer("info_fim");
}

// O registro de uso e de travamentos. O PC pede um pedaço por vez e guarda o que já leu: na
// próxima leitura só vem o que é novo. A mesma regra do "registro" na serial (6.1).
void mandarLog(JsonDocument& d) {
    if (!config::aparelho().modoDesenvolvedor) {
        JsonDocument r;
        r["t"] = "log";
        r["impede"] = "dev";
        mandar(r);
        return;
    }
    g_lendoAte = millis() + 500;
    if (!d["n"].is<int>()) {
        registro::Parte p[registro::MAX_PARTES];
        const int k = registro::listarPartes(p, registro::MAX_PARTES);
        JsonDocument r;
        r["t"] = "log";
        JsonArray lista = r["partes"].to<JsonArray>();
        for (int i = 0; i < k; i++) {
            JsonArray x = lista.add<JsonArray>();
            x.add(p[i].n);
            x.add(p[i].tam);
        }
        mandar(r);
        return;
    }
    const uint32_t n = d["n"].as<uint32_t>(), pos = d["pos"] | 0u;
    uint8_t* b = (uint8_t*)malloc(9 + PEDACO_LOG);
    if (!b) return;  // sem RAM agora: o PC pede de novo
    b[0] = 'L';
    memcpy(b + 1, &n, 4);
    memcpy(b + 5, &pos, 4);
    const size_t k = registro::ler((int)n, pos, b + 9, PEDACO_LOG);
    m5remote::mandarCentral(b, 9 + k);
    free(b);
}

bool recebendo() { return g_passo == Passo::RecebendoApp || g_passo == Passo::RecebendoSistema; }

void pedirApp(JsonDocument& d) {
    if (g_passo != Passo::Nada) { negar("ocupado"); return; }
    if (const char* m = impedimento()) { negar(m); return; }
    const uint32_t tam = d["tam"] | 0u;
    if (!tam || tam > MAX_PACOTE) { negar("danificado"); return; }
    g_noC = d["c"] | false;
    if (g_noC ? !drives::cMontado() : !hal::sdMontado()) { negar("sem_disco"); return; }
    g_pacoteNoC = !hal::sdMontado();
    apagarPacote();
    const uint64_t livre = g_pacoteNoC ? drives::cTotal() - drives::cUsado() : SD.totalBytes() - SD.usedBytes();
    if (livre < (uint64_t)tam + FOLGA_C) { negar("sem_espaco"); return; }
    if (!g_pacoteNoC && !SD.exists("/cache")) SD.mkdir("/cache");
    g_arq = discoPacote().open(arquivoPacote(), FILE_WRITE);
    if (!g_arq) { negar("gravacao"); return; }
    g_total = tam;
    g_feito = 0;
    g_ultimo = millis();
    g_passo = Passo::RecebendoApp;
    dizer("pode");
}

void pedirSistema(JsonDocument& d) {
    if (g_passo != Passo::Nada) { negar("ocupado"); return; }
    if (const char* m = impedimento()) { negar(m); return; }
    const char* sig = d["sig"] | "";
    if (!*sig || strlen(sig) > MAX_SIG) { negar("assinatura"); return; }
    // A versão nova passa pelo cartão, e quem grava é a recuperação (core/ota.h).
    if (usb_modo::modo() == usb_modo::Modo::Pendrive) { negar("pendrive"); return; }
    if (!hal::sdMontado()) { negar("semcartao"); return; }
    if (SD.totalBytes() - SD.usedBytes() < 5u * 1024 * 1024) { negar("sem_espaco"); return; }
    g_sig = strdup(sig);
    if (!g_sig) { negar("sem_memoria"); return; }
    g_passo = Passo::PedirSistema;
}

// O Ed25519 gasta uns 3 KB de pilha, e o tick() pode estar no fundo de uma tela.
assinatura::Resultado conferirSig(const char* sig, assinatura::Manifesto* m) {
    struct Ctx {
        const char* sig;
        assinatura::Manifesto* m;
        assinatura::Resultado r;
        SemaphoreHandle_t fim;
    } c = {sig, m, assinatura::Resultado::ErroLeitura, xSemaphoreCreateBinary()};
    if (!c.fim) return c.r;
    const auto corpo = [](void* p) {
        Ctx* x = (Ctx*)p;
        x->r = assinatura::conferirTexto(x->sig, x->m);
        xSemaphoreGive(x->fim);
        vTaskDelete(nullptr);
    };
    if (xTaskCreatePinnedToCore(corpo, "central", 8192, &c, 1, nullptr, 1) == pdPASS)
        while (xSemaphoreTake(c.fim, pdMS_TO_TICKS(100)) != pdTRUE) esp_task_wdt_reset();
    vSemaphoreDelete(c.fim);
    return c.r;
}

const char* motivoDe(aup::Resultado r) {
    switch (r) {
        case aup::Resultado::AssinaturaInvalida:
        case aup::Resultado::Alterado: return "assinatura";
        case aup::Resultado::NaoAssinado: return "nao_assinado";
        case aup::Resultado::SistemaAntigo: return "sistema_antigo";
        case aup::Resultado::SemEspaco: return "sem_espaco";
        case aup::Resultado::SemMemoria: return "sem_memoria";
        case aup::Resultado::ErroGravacao: return "gravacao";
        default: return "danificado";
    }
}

// Conferir e instalar seguram o loop: é daqui que o PC sabe que o aparelho continua vivo.
void andamento(uint32_t feito, uint32_t total) {
    static uint32_t ultimo = 0;
    if (feito < total && millis() - ultimo < 250) return;
    ultimo = millis();
    JsonDocument d;
    d["t"] = "prog";
    d["feito"] = feito;
    d["total"] = total;
    mandar(d);
}

void instalarApp() {
    aup::Info a;
    aup::Resultado r = aup::conferir(discoPacote(), arquivoPacote(), a, andamento);
    if (r != aup::Resultado::Ok) { negar(motivoDe(r)); return; }
    const char* nome = a.nome[idioma::indice()];
    if (!strcmp(lua_app::aberto(), a.id)) { negar("app_aberto"); return; }  // o código dele está em uso
    const bool noC = a.instalado ? a.instaladoNoC : g_noC;

    char msg[360], perm[128], vers[48];
    app_instalador::listaPermissoes(a.permissoes, perm, sizeof(perm));
    if (a.instalado) snprintf(vers, sizeof(vers), "%s > %s", a.versaoInstalada, a.versao);
    else strlcpy(vers, a.versao, sizeof(vers));
    snprintf(msg, sizeof(msg),
             L("O PC \"%s\" quer instalar este app no %s.\n%s · %s%s\n%s%s", "The PC \"%s\" wants to install this app on %s.\n%s · %s%s\n%s%s",
               "El PC \"%s\" quiere instalar esta app en %s.\n%s · %s%s\n%s%s"),
             g_pc, noC ? "int" : "sd", vers, a.autor,
             a.assinado ? "" : L("\nATENÇÃO: não assinado.", "\nWARNING: not signed.", "\nATENCIÓN: sin firma."),
             a.permissoes ? L("Quer usar: ", "Wants to use: ", "Quiere usar: ")
                          : L("Não pede nenhuma permissão.", "Asks for no permissions.", "No pide ningún permiso."), perm);
    dizer("confirme");
    if (popup::mostrar(popup::Categoria::Decisao, nome, msg, !a.assinado) != popup::Escolha::Sim) { negar("recusado"); return; }
    if (!g_ligada) return;  // o PC saiu enquanto a pergunta estava na tela
    janela::telaProgresso(nome, L("Instalando… não desligue o aparelho.", "Installing… don't turn off the device.",
                                  "Instalando… no apagues el equipo."));
    r = aup::instalar(discoPacote(), arquivoPacote(), a, noC, [](uint32_t f, uint32_t t) {
        janela::progresso(f, t);
        andamento(f, t);
    });
    registro::evento("%s %s %s pelo PC: %s", a.instalado ? "Atualizou" : "Instalou", nome, a.versao, aup::texto(r));
    registro::gravar();
    if (r != aup::Resultado::Ok) { negar(motivoDe(r)); return; }
    if (a.instalado) app_instalador::esquecerEstado(a.id);
    JsonDocument d;
    d["t"] = "feito";
    d["versao"] = a.versao;
    mandar(d);
    // A lista de apps mudou: a área de trabalho se desenha de novo com ela.
    if (!lua_app::aberto()[0]) navegar::irParaArea();
}

void instalarSistema() {
    assinatura::Manifesto m;
    const assinatura::Resultado ra = conferirSig(g_sig, &m);
    const String sig = g_sig;
    free(g_sig);
    g_sig = nullptr;
    if (ra != assinatura::Resultado::Ok || strcmp(m.tipo, "sistema")) { g_passo = Passo::Nada; negar("assinatura"); return; }
    char msg[360];
    snprintf(msg, sizeof(msg),
             L("O PC \"%s\" quer instalar o Aurium OS %s%s. O aparelho vai reiniciar, e o que não foi salvo será perdido. Não desligue até terminar.",
               "The PC \"%s\" wants to install Aurium OS %s%s. The device will restart and anything unsaved will be lost. Don't turn it off until it is done.",
               "El PC \"%s\" quiere instalar Aurium OS %s%s. El equipo se reiniciará y lo no guardado se perderá. No lo apagues hasta que termine."),
             g_pc, m.versao, m.chaveTeste ? L(" (chave de TESTE)", " (TEST key)", " (clave de PRUEBA)") : "");
    dizer("confirme");
    const bool sim = popup::mostrar(popup::Categoria::Decisao, L("Atualizar o sistema", "System update", "Actualizar el sistema"), msg) ==
                     popup::Escolha::Sim;
    if (!sim) { g_passo = Passo::Nada; negar("recusado"); return; }
    if (!g_ligada) { g_passo = Passo::Nada; return; }
    const char* tit = "Aurium OS";
    janela::telaProgresso(tit, L("Atualizando… não desligue o aparelho.", "Updating… don't turn off the device.",
                                 "Actualizando… no apagues el equipo."));
    if (ota::fluxoComecar(m, sig.c_str()) != ota::Resultado::Ok) { g_passo = Passo::Nada; negar("gravacao"); return; }
    g_total = m.tamanho;
    g_feito = 0;
    g_ultimo = millis();
    g_passo = Passo::RecebendoSistema;
    dizer("pode");
    uint32_t desenhado = 0;
    // A tela fica acesa e sem bloquear, e as teclas não valem, até o fim da gravação.
    struct SemBloqueio {
        SemBloqueio() { sistema::pausarBloqueioNoLugar(true); }
        ~SemBloqueio() { sistema::pausarBloqueioNoLugar(false); }
    } semBloqueio;
    while (g_passo == Passo::RecebendoSistema && g_feito < g_total) {
        teclado::marcarAtividade();
        sistema::tick();
        for (teclado::Evento ev; teclado::proximo(ev);) {}
        if (g_feito - desenhado >= 32768) janela::progresso(desenhado = g_feito, g_total);
        if (millis() - g_ultimo > PARADO_MS) { soltar(); negar("tempo"); return; }
    }
    if (g_passo != Passo::RecebendoSistema) return;  // o PC cancelou ou a ligação caiu
    janela::progresso(g_total, g_total);
    const ota::Resultado r = ota::fluxoTerminar();
    g_passo = Passo::Nada;
    if (r != ota::Resultado::Ok) { negar(r == ota::Resultado::ErroGravacao ? "gravacao" : "assinatura"); return; }
    registro::evento("Instalou o Aurium OS %s pelo PC", m.versao);
    registro::gravar();
    JsonDocument d;
    d["t"] = "feito";
    d["versao"] = m.versao;
    mandar(d);
    // Um instante para a resposta sair antes de reiniciar.
    for (const uint32_t t0 = millis(); millis() - t0 < 800;) sistema::tick();
    ota::reiniciar();
}

}  // namespace

void comecar(const char* nomePc) {
    soltar();
    strlcpy(g_pc, nomePc, sizeof(g_pc));
    g_ligada = true;
}

void fim() {
    g_ligada = false;
    g_lendoAte = 0;
    // Com um pop-up ou uma instalação em curso, quem limpa é o verificar() que os abriu.
    if (g_mostrando && g_passo != Passo::RecebendoSistema) return;
    soltar();
}

bool transferindo() { return recebendo() || (g_lendoAte && (int32_t)(g_lendoAte - millis()) > 0); }

void texto(const char* json) {
    JsonDocument d;
    if (deserializeJson(d, json)) return;
    const char* t = d["t"] | "";
    if (!strcmp(t, "info")) info();
    else if (!strcmp(t, "log")) mandarLog(d);
    else if (!strcmp(t, "app")) pedirApp(d);
    else if (!strcmp(t, "sistema")) pedirSistema(d);
    else if (!strcmp(t, "cancelar") && recebendo()) { soltar(); negar("cancelado"); }
}

void binario(const uint8_t* p, size_t n) {
    if (n < 6 || p[0] != 'D' || !recebendo()) return;
    uint32_t pos;
    memcpy(&pos, p + 1, 4);
    p += 5;
    n -= 5;
    if (pos == g_feito && n <= g_total - g_feito) {
        const bool ok = g_passo == Passo::RecebendoApp ? g_arq.write(p, n) == n : ota::fluxoEscrever(p, n);
        if (!ok) { soltar(); negar("gravacao"); return; }
        g_feito += n;
        g_ultimo = millis();
    }
    mandarRecebido();
    if (g_passo == Passo::RecebendoApp && g_feito == g_total) {
        g_arq.close();
        g_passo = Passo::InstalarApp;
    }
}

void verificar() {
    if (g_passo == Passo::RecebendoApp && millis() - g_ultimo > PARADO_MS) { soltar(); negar("tempo"); return; }
    if (g_mostrando || (g_passo != Passo::InstalarApp && g_passo != Passo::PedirSistema)) return;
    // Mudou alguma coisa enquanto o pacote chegava (bloqueou, abriu outro aviso)?
    if (const char* m = impedimento()) { soltar(); negar(m); return; }
    g_mostrando = true;
    const bool guardou = tela_guardada::guardar("central");
    if (g_passo == Passo::InstalarApp) instalarApp();
    else instalarSistema();
    if (guardou) tela_guardada::restaurar("central");
    g_mostrando = false;
    soltar();
}

}  // namespace central

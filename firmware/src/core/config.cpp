#include "config.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <SD.h>
#include "arquivos.h"
#include "drives.h"
#include "../hal/hal.h"
#include "../ui/popup.h"
#include "../ui/tela_boot.h"
#include "apps.h"
#include "fusos.h"
#include "sistema.h"

namespace config {

namespace {

const char* const ARQ_APARELHO = "/config/settings.json";
Aparelho g_aparelho;
Conta g_conta;
char g_idConta[24] = "";

idioma::Lingua deCodigo(const char* c, idioma::Lingua padrao) {
    if (!c) return padrao;
    if (!strcmp(c, "pt")) return idioma::Lingua::Pt;
    if (!strcmp(c, "en")) return idioma::Lingua::En;
    if (!strcmp(c, "es")) return idioma::Lingua::Es;
    for (int i = 3; i < idioma::LINGUAS; i++) {  // idiomas de pacote, se instalados
        const idioma::Lingua l = (idioma::Lingua)i;
        if (!strcmp(c, idioma::codigo(l)) && idioma::disponivel(l)) return l;
    }
    return padrao;
}

bool lerJson(const char* caminho, JsonDocument& doc) {
    if (!drives::montado(caminho) || !drives::existe(caminho)) return false;
    File f = drives::de(caminho).open(caminho, FILE_READ);
    if (!f) return false;
    DeserializationError erro = deserializeJson(doc, f);
    f.close();
    if (erro) Serial.printf("[config] %s invalido: %s\n", caminho, erro.c_str());
    return !erro;
}

bool gravarJson(const char* caminho, const JsonDocument& doc) {
    if (!drives::montado(caminho)) return false;
    fs::FS& fs = drives::de(caminho);
    arquivos::criarPastas(String(caminho).substring(0, String(caminho).lastIndexOf('/')).c_str());
    // Grava num temporário e troca, para um desligamento no meio não estragar o arquivo.
    String tmp = String(caminho) + ".novo";
    File f = fs.open(tmp, FILE_WRITE);
    if (!f) return false;
    serializeJsonPretty(doc, f);
    f.close();
    return !doc.overflowed() && arquivos::trocar(fs, tmp.c_str(), caminho, measureJsonPretty(doc));
}

void caminhoConta(const char* id, char* out, size_t tam) {
    snprintf(out, tam, "/usuarios/%s/config/preferencias.json", id);
}

void aplicarIdioma(idioma::Lingua l) {
    if (l != idioma::atual()) {
        idioma::definir(l);
        apps::ordenar();  // a ordem alfabética depende do idioma
    }
}

}  // namespace

const char* codigo(idioma::Lingua l) { return idioma::codigo(l); }

void carregar() {
    JsonDocument doc;
    Aparelho& a = g_aparelho;
    if (lerJson(ARQ_APARELHO, doc)) {
        a.idioma = deCodigo(doc["idioma"], a.idioma);
        strlcpy(a.fuso, doc["fuso"] | a.fuso, sizeof(a.fuso));
        strlcpy(a.nome, doc["nome"] | a.nome, sizeof(a.nome));
        a.horaAutomatica = doc["hora_automatica"] | a.horaAutomatica;
        a.formato24h = doc["formato_24h"] | a.formato24h;
        a.brilho = constrain((int)(doc["brilho"] | (int)a.brilho), 10, 100);
        a.apagarTelaSeg = doc["apagar_tela_s"] | a.apagarTelaSeg;
        a.bloquearSeg = doc["bloquear_s"] | a.bloquearSeg;
        a.volume = constrain((int)(doc["volume"] | (int)a.volume), 0, 100);
        a.wifiLigado = doc["wifi"] | a.wifiLigado;
        a.bluetoothLigado = doc["bluetooth"] | a.bluetoothLigado;
        a.procurarAtualizacoes = doc["procurar_atualizacoes"] | a.procurarAtualizacoes;
    a.saudeBateria = doc["saude_bateria"] | a.saudeBateria;
    a.receptorUsb = doc["teclado_mouse_usb"] | a.receptorUsb;
    a.mouseVel = constrain((int)(doc["mouse_velocidade"] | 3), 1, 5);
        a.modoDesenvolvedor = doc["modo_desenvolvedor"] | a.modoDesenvolvedor;
        a.inicioWifi = constrain((int)(doc["inicio_wifi"] | -1), -1, 1);
        a.inicioBluetooth = constrain((int)(doc["inicio_bluetooth"] | -1), -1, 1);
        a.inicioRemote = constrain((int)(doc["inicio_remote"] | -1), -1, 1);
    }
    fusos::aplicar(fusos::procurar(a.fuso));
    aplicarIdioma(a.idioma);
    sistema::definirBrilho(a.brilho * 255 / 100);
    hal::volume(a.volume);
    Serial.printf("[config] idioma %s, fuso %s, nome \"%s\"\n", idioma::codigo(a.idioma), a.fuso, a.nome);
}

void salvar() {
    JsonDocument doc;
    const Aparelho& a = g_aparelho;
    doc["idioma"] = idioma::codigo(a.idioma);
    doc["fuso"] = a.fuso;
    doc["nome"] = a.nome;
    doc["hora_automatica"] = a.horaAutomatica;
    doc["formato_24h"] = a.formato24h;
    doc["brilho"] = a.brilho;
    doc["apagar_tela_s"] = a.apagarTelaSeg;
    doc["bloquear_s"] = a.bloquearSeg;
    doc["volume"] = a.volume;
    doc["wifi"] = a.wifiLigado;
    doc["bluetooth"] = a.bluetoothLigado;
    doc["procurar_atualizacoes"] = a.procurarAtualizacoes;
    doc["saude_bateria"] = a.saudeBateria;
    doc["teclado_mouse_usb"] = a.receptorUsb;
    doc["mouse_velocidade"] = a.mouseVel;
    doc["modo_desenvolvedor"] = a.modoDesenvolvedor;
    if (a.inicioWifi >= 0) doc["inicio_wifi"] = a.inicioWifi;
    if (a.inicioBluetooth >= 0) doc["inicio_bluetooth"] = a.inicioBluetooth;
    if (a.inicioRemote >= 0) doc["inicio_remote"] = a.inicioRemote;
    if (!gravarJson(ARQ_APARELHO, doc)) Serial.println("[config] falha ao gravar settings.json");
}

const char* idConta() { return g_idConta; }
Aparelho& aparelho() { return g_aparelho; }

bool fixoNaArea(const char* id) { return !strcmp(id, "meu_m5") || !strcmp(id, "lixeira"); }

Conta lerConta(const char* id) {
    Conta c;
    c.idioma = g_aparelho.idioma;
    if (!id) return c;
    char caminho[64];
    caminhoConta(id, caminho, sizeof(caminho));
    JsonDocument doc;
    if (!lerJson(caminho, doc)) return c;
    c.idioma = deCodigo(doc["idioma"], c.idioma);
    c.temaEscuro = doc["tema_escuro"] | c.temaEscuro;
    c.porcentagem = doc["porcentagem_bateria"] | c.porcentagem;
    c.fundoArea = doc["fundo_area"] | c.fundoArea;
    c.fundoBloqueio = doc["fundo_bloqueio"] | c.fundoBloqueio;
    strlcpy(c.papelArea, doc["papel_area"] | "", sizeof(c.papelArea));
    strlcpy(c.papelBloqueio, doc["papel_bloqueio"] | "", sizeof(c.papelBloqueio));
    // "barra_cor" (2026-12-19): a chave antiga "cor_barra" guardava o branco de antes como
    // padrão; ela é ignorada para todas as contas começarem na cor padrão nova.
    c.corBarra = doc["barra_cor"] | c.corBarra;
    // Antes de 2026-12-22 a cor padrão (#008EB5) era gravada como se fosse uma escolha.
    if (!doc["cor_escolhida"].is<bool>() && c.corBarra == cor::rgb(0x008EB5)) c.corBarra = cor::DESTAQUE;
    // "dock" (2026-12-22). Uma conta de antes tem a grade antiga em "area_trabalho": começa
    // com os apps padrão do dock, mais os que ela tinha posto lá, até caber.
    const bool temDock = doc["dock"].is<JsonArrayConst>();
    if (temDock) c.nArea = 0;
    for (const char* a : doc[temDock ? "dock" : "area_trabalho"].as<JsonArrayConst>()) {
        if (!a || fixoNaArea(a) || c.nArea >= Conta::MAX_AREA) continue;
        bool ja = false;
        for (int i = 0; i < c.nArea; i++) ja |= !strcmp(c.area[i], a);
        if (!ja) strlcpy(c.area[c.nArea++], a, sizeof(c.area[0]));
    }
    c.bordaGrossa = doc["borda_grossa"] | c.bordaGrossa;
    // "texto" (2026-12-22): a chave antiga "tamanho_texto" guardava o Médio sem nenhuma tela usar.
    c.tamanhoTexto = doc["texto"] | c.tamanhoTexto;
    if (c.tamanhoTexto > 2) c.tamanhoTexto = 0;
    c.mensagens = doc["mensagens_celular"] | c.mensagens;
    c.pastasEmLista = doc["pastas_em_lista"] | c.pastasEmLista;
    c.tecladoPc = doc["teclado_pc"] | c.tecladoPc;
    c.tecladoUsb = doc["teclado_usb"] | c.tecladoUsb;
    return c;
}

void gravarConta(const char* id, const Conta& c) {
    char caminho[64];
    caminhoConta(id, caminho, sizeof(caminho));
    JsonDocument doc;
    doc["idioma"] = idioma::codigo(c.idioma);
    doc["tema_escuro"] = c.temaEscuro;
    doc["porcentagem_bateria"] = c.porcentagem;
    doc["fundo_area"] = c.fundoArea;
    doc["fundo_bloqueio"] = c.fundoBloqueio;
    if (c.papelArea[0]) doc["papel_area"] = (const char*)c.papelArea;
    if (c.papelBloqueio[0]) doc["papel_bloqueio"] = (const char*)c.papelBloqueio;
    // A cor padrão não é gravada: quem não escolheu uma acompanha cor::DESTAQUE se ela mudar.
    if (c.corBarra != cor::DESTAQUE) { doc["barra_cor"] = c.corBarra; doc["cor_escolhida"] = true; }
    JsonArray area = doc["dock"].to<JsonArray>();
    for (int i = 0; i < c.nArea; i++) area.add(c.area[i]);
    doc["borda_grossa"] = c.bordaGrossa;
    doc["texto"] = c.tamanhoTexto;
    doc["mensagens_celular"] = c.mensagens;
    doc["pastas_em_lista"] = c.pastasEmLista;
    if (c.tecladoPc) doc["teclado_pc"] = c.tecladoPc;
    if (c.tecladoUsb) doc["teclado_usb"] = c.tecladoUsb;
    if (!gravarJson(caminho, doc)) Serial.printf("[config] falha ao gravar %s\n", caminho);
}

void entrarNaConta(const char* id) {
    strlcpy(g_idConta, id ? id : "", sizeof(g_idConta));
    g_conta = id ? lerConta(id) : Conta();
    if (!id) g_conta.idioma = g_aparelho.idioma;
    aplicarIdioma(g_conta.idioma);
    popup::temaEscuro(g_conta.temaEscuro);
    if (g_idConta[0]) tela_boot::lembrarModo(g_conta.temaEscuro);
}

Conta& conta() { return g_conta; }

namespace {
int casaNaArea(const char* id) {
    for (int i = 0; i < g_conta.nArea; i++)
        if (!strcmp(g_conta.area[i], id)) return i;
    return -1;
}
}  // namespace

bool naArea(const char* id) { return fixoNaArea(id) || casaNaArea(id) >= 0; }

bool porNaArea(const char* id) {
    if (naArea(id)) return true;
    if (g_conta.nArea >= Conta::MAX_AREA) return false;
    strlcpy(g_conta.area[g_conta.nArea++], id, sizeof(g_conta.area[0]));
    salvarConta();
    return true;
}

void tirarDaArea(const char* id) {
    const int i = casaNaArea(id);
    if (i < 0) return;
    g_conta.nArea--;
    memmove(g_conta.area[i], g_conta.area[i + 1], (g_conta.nArea - i) * sizeof(g_conta.area[0]));
    salvarConta();
}

void salvarConta() {
    if (!g_idConta[0]) return;
    gravarConta(g_idConta, g_conta);
    aplicarIdioma(g_conta.idioma);
    popup::temaEscuro(g_conta.temaEscuro);
    if (g_idConta[0]) tela_boot::lembrarModo(g_conta.temaEscuro);
}

}  // namespace config

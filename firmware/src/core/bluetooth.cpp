#include "bluetooth.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <WiFi.h>
#include <freertos/stream_buffer.h>
#include <sys/time.h>
#include "bateria.h"
#include "config.h"
#include "gadgetbridge.h"
#include "m5remote.h"
#include "memoria.h"
#include "mensagens.h"
#include "notificacoes.h"
#include "registro.h"
#include "relogio.h"
#include "sistema.h"

// O Arduino devolve a memória do Bluetooth no boot se ninguém disser que vai usá-la.
extern "C" bool btInUse() { return true; }

namespace bluetooth {

namespace {

constexpr const char* NOME = "Bangle.js Aurium";  // o Gadgetbridge só reconhece com este começo
constexpr const char* NUS = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
constexpr const char* NUS_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";
constexpr const char* NUS_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";

constexpr size_t FILA = 3072, LINHA = 2048;
constexpr uint32_t SEG = 1000;
constexpr uint32_t PEDIR_CHAVE_MS = 1500;       // o celular não pediu a segurança: pede o aparelho
constexpr uint32_t SEM_CHAVE_MS = 45 * SEG;     // conectou e não pareou: sai da vaga
constexpr uint32_t IDENTIDADE_MS = 2500;        // o endereço fixo do celular chega depois da chave
constexpr uint32_t ECONOMIA_MS = 15 * SEG, SILENCIO_MS = 3 * SEG;  // depois da descoberta de serviços
constexpr uint32_t PONTUAL_MS = 5 * 60 * SEG, PARADO_MS = 2 * 60 * SEG;
constexpr uint32_t BATERIA_MS = 10 * 60 * SEG;
constexpr uint32_t LIVRE_MIN = 85 * 1024, BLOCO_MIN = 36 * 1024;

// --- Vem da tarefa da pilha: só marca e enfileira.
volatile uint16_t g_con = BLE_HS_CONN_HANDLE_NONE;
volatile uint32_t g_conectou = 0, g_trafego = 0, g_autenticou = 0;
volatile bool g_inscrito = false, g_perdeu = false, g_pedido = false, g_temNome = false;
volatile uint32_t g_codigo = 0;
char g_nomeLido[32] = "";
StreamBufferHandle_t g_fila = nullptr;

bool g_ligado = false, g_novos = false, g_confirmou = false, g_aceito = false;
bool g_pediuChave = false, g_economia = false, g_pediuNome = false;
uint32_t g_ligouEm = 0, g_bateriaEm = 0;
char* g_linha = nullptr;
size_t g_nLinha = 0;
NimBLECharacteristic* g_tx = nullptr;
Aparelho g_atual;  // o celular conectado e aceito

class Servidor : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer*, NimBLEConnInfo& i) override {
        g_autenticou = 0;
        g_inscrito = g_pedido = g_temNome = false;
        g_conectou = g_trafego = millis();
        g_con = i.getConnHandle();
    }
    void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
        g_con = BLE_HS_CONN_HANDLE_NONE;
        g_pedido = false;
    }
    // Celulares antigos, sem a comparação de números: um código que ninguém sabe, e não pareia.
    uint32_t onPassKeyDisplay() override { return esp_random() % 1000000; }
    void onConfirmPassKey(NimBLEConnInfo&, uint32_t pin) override { g_codigo = pin; g_pedido = true; }
    void onAuthenticationComplete(NimBLEConnInfo& i) override {
        g_pedido = false;
        if (i.isEncrypted() && i.isAuthenticated() && i.isBonded()) g_autenticou = millis() | 1;
        else NimBLEDevice::getServer()->disconnect(i.getConnHandle());
    }
};

class Entrada : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& i) override {
        if (!i.isAuthenticated() || !g_fila) return;
        const NimBLEAttValue v = c->getValue();
        g_trafego = millis();
        if (xStreamBufferSend(g_fila, v.data(), v.size(), 0) < v.size()) g_perdeu = true;
    }
};

class Saida : public NimBLECharacteristicCallbacks {
    void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo&, uint16_t v) override { g_inscrito = v != 0; }
};

Servidor g_cbServidor;
Entrada g_cbEntrada;
Saida g_cbSaida;

int lerNome(uint16_t, const ble_gatt_error* e, ble_gatt_attr* a, void*) {
    if (e->status == 0 && a && !g_temNome) {
        uint16_t n = 0;
        ble_hs_mbuf_to_flat(a->om, g_nomeLido, sizeof(g_nomeLido) - 1, &n);
        g_nomeLido[n] = 0;
        g_temNome = n > 0;
    }
    return 0;
}

// --- Os celulares pareados: NVS "bt", um registro só. As chaves são da pilha (NVS dela).
int carregar(Aparelho* a) {
    Preferences p;
    p.begin("bt", true);
    const size_t n = p.isKey("lista") ? p.getBytes("lista", a, sizeof(Aparelho) * MAX_APARELHOS) : 0;
    p.end();
    return n / sizeof(Aparelho);
}

void gravar(const Aparelho* a, int n) {
    Preferences p;
    p.begin("bt", false);
    if (n) p.putBytes("lista", a, sizeof(Aparelho) * n);
    else if (p.isKey("lista")) p.remove("lista");
    p.end();
}

bool mesmo(const Aparelho& a, const uint8_t* end) { return !memcmp(a.end, end, 6); }

NimBLEAddress endereco(const Aparelho& a) {
    ble_addr_t e;
    e.type = a.tipo;
    memcpy(e.val, a.end, 6);
    return NimBLEAddress(e);
}

// Tira da pilha as chaves de celulares que saíram da lista (esquecidos com o Bluetooth desligado).
void arrumarChaves() {
    Aparelho a[MAX_APARELHOS];
    const int n = carregar(a);
    for (int i = NimBLEDevice::getNumBonds() - 1; i >= 0; i--) {
        const NimBLEAddress e = NimBLEDevice::getBondedAddress(i);
        bool tem = false;
        for (int k = 0; k < n; k++) tem |= mesmo(a[k], e.getVal());
        if (!tem) NimBLEDevice::deleteBond(e);
    }
}

void desconectar() {
    if (g_con != BLE_HS_CONN_HANDLE_NONE) NimBLEDevice::getServer()->disconnect(g_con);
}

void zerarConexao() {
    g_aceito = g_confirmou = g_pediuChave = g_economia = g_pediuNome = false;
    g_autenticou = 0;
    g_nLinha = 0;
    g_bateriaEm = 0;
    if (g_fila) xStreamBufferReset(g_fila);
    memset(&g_atual, 0, sizeof(g_atual));
}

// Falso se a linha não foi inteira. No modo econômico o celular só busca a cada 0,5 s: com a fila
// da pilha cheia, "insistir" espera (até 3 s no total) e tenta de novo.
bool enviar(const char* s, bool insistir = false) {
    if (!g_aceito || !g_inscrito) return false;
    const size_t mtu = NimBLEDevice::getServer()->getPeerMTU(g_con);
    const size_t parte = mtu > 23 ? mtu - 3 : 20;
    const uint32_t t0 = millis();
    static bool cortou = false;  // a linha anterior ficou pela metade: fecha antes da nova
    if (cortou && !g_tx->notify((const uint8_t*)"\n", 1, g_con)) return false;
    cortou = false;
    for (size_t i = 0, n = strlen(s); i < n; i += parte)
        while (!g_tx->notify((const uint8_t*)s + i, min(parte, n - i), g_con)) {
            if (!insistir || g_con == BLE_HS_CONN_HANDLE_NONE || millis() - t0 > 3000) { cortou = i > 0; return false; }
            delay(20);
        }
    return true;
}

// Uma linha do celular. O conteúdo das mensagens nunca vai para a serial nem para o registro.
void tratar(const char* l) {
    if (const uint32_t t = gadgetbridge::hora(l)) {
        // Com a hora manual (9.5), o celular só acerta se ela não é conhecida.
        if (t > 1767225600 && (config::aparelho().horaAutomatica || !relogio::acertado())) {
            const struct timeval tv = {(time_t)t, 0};
            settimeofday(&tv, nullptr);
            Serial.println("[bt] hora acertada pelo celular");
        }
        return;
    }
    const char* o = gadgetbridge::objeto(l);
    char tipo[16];
    if (!o || !gadgetbridge::texto(o, "t", tipo, sizeof(tipo))) return;
    uint32_t id = 0;
    gadgetbridge::numero(o, "id", id);
    if (!strcmp(tipo, "notify-")) { notificacoes::removerId(id); return; }
    const bool nova = !strcmp(tipo, "notify"), chamada = !strcmp(tipo, "call");
    if ((!nova && !chamada) || !config::conta().mensagens) return;
    auto* n = (notificacoes::Nota*)malloc(sizeof(notificacoes::Nota));  // só como rascunho dos textos
    if (!n) return;
    if (chamada) {
        char cmd[12];
        gadgetbridge::texto(o, "cmd", cmd, sizeof(cmd));
        if (!strcmp(cmd, "incoming")) {
            if (!gadgetbridge::texto(o, "name", n->titulo, sizeof(n->titulo)) || !n->titulo[0])
                gadgetbridge::texto(o, "number", n->titulo, sizeof(n->titulo));
            gadgetbridge::texto(o, "number", n->texto, sizeof(n->texto));
            const auto k = idioma::atual();
            notificacoes::adicionar(0, k == idioma::Lingua::Pt ? "Chamada" : k == idioma::Lingua::Es ? "Llamada" : "Call",
                                    n->titulo, n->texto);
        }
    } else {
        gadgetbridge::texto(o, "src", n->app, sizeof(n->app));
        if (!gadgetbridge::texto(o, "title", n->titulo, sizeof(n->titulo)) || !n->titulo[0])
            if (!gadgetbridge::texto(o, "sender", n->titulo, sizeof(n->titulo)) || !n->titulo[0])
                gadgetbridge::texto(o, "subject", n->titulo, sizeof(n->titulo));
        if (!gadgetbridge::texto(o, "body", n->texto, sizeof(n->texto)) || !n->texto[0])
            gadgetbridge::texto(o, "subject", n->texto, sizeof(n->texto));
        if (!n->titulo[0]) strlcpy(n->titulo, n->app, sizeof(n->titulo));
        // Uma conversa que dá para responder fica também no app Mensagens. O WhatsApp repete a
        // notificação ao mudar algo nela: a repetida não entra de novo.
        const bool repetida = gadgetbridge::verdadeiro(o, "reply") && !mensagens::chegou(id, n->app, n->titulo, n->texto);
        if (!repetida && (n->titulo[0] || n->texto[0])) {
            notificacoes::adicionar(id, n->app, n->titulo, n->texto);
            Serial.printf("[bt] notificacao de \"%s\"\n", n->app);
        }
    }
    memset(n, 0, sizeof(*n));
    free(n);
}

void lerFila() {
    char b[128];
    size_t n;
    int voltas = 0;
    while (voltas++ < 16 && (n = xStreamBufferReceive(g_fila, b, sizeof(b), 0)) > 0) {
        for (size_t i = 0; i < n; i++) {
            if (b[i] != '\n') { if (g_nLinha + 1 < LINHA) g_linha[g_nLinha++] = b[i]; continue; }
            g_linha[g_nLinha] = 0;
            if (g_nLinha) tratar(g_linha);
            g_nLinha = 0;
        }
    }
    if (g_perdeu) { g_perdeu = false; g_nLinha = 0; Serial.println("[bt] fila cheia: uma mensagem se perdeu"); }
}

bool iniciar() {
    if (g_ligado) return true;
    if (ESP.getFreeHeap() < LIVRE_MIN || ESP.getMaxAllocHeap() < BLOCO_MIN) m5remote::soltarParada();
    if (ESP.getFreeHeap() < LIVRE_MIN || ESP.getMaxAllocHeap() < BLOCO_MIN) {
        Serial.printf("[bt] sem RAM para ligar (%u livres)\n", (unsigned)ESP.getFreeHeap());
        return false;
    }
    const uint32_t t0 = millis(), antes = ESP.getFreeHeap();
    g_fila = xStreamBufferCreate(FILA, 1);
    g_linha = (char*)malloc(LINHA);
    // Com os dois rádios, o Wi-Fi tem de cochilar entre os pacotes (senão o sistema para).
    if (WiFi.getMode() != WIFI_OFF) WiFi.setSleep(true);
    if (!g_fila || !g_linha || !NimBLEDevice::init(NOME)) {
        if (NimBLEDevice::isInitialized()) NimBLEDevice::deinit(true);
        if (g_fila) vStreamBufferDelete(g_fila);
        free(g_linha);
        g_fila = nullptr;
        g_linha = nullptr;
        Serial.println("[bt] a pilha nao ligou");
        return false;
    }
    NimBLEDevice::setMTU(255);
    NimBLEDevice::setSecurityAuth(true, true, true);  // guarda a chave, confere o código, só o método novo
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_YESNO);
    NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
    NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
    arrumarChaves();
    NimBLEServer* s = NimBLEDevice::createServer();
    s->setCallbacks(&g_cbServidor, false);
    s->advertiseOnDisconnect(true);
    NimBLEService* sv = s->createService(NUS);
    NimBLECharacteristic* rx = sv->createCharacteristic(
        NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN);
    rx->setCallbacks(&g_cbEntrada);
    g_tx = sv->createCharacteristic(NUS_TX, NIMBLE_PROPERTY::NOTIFY);
    g_tx->setCallbacks(&g_cbSaida);
    s->start();
    zerarConexao();
    NimBLEAdvertising* ad = NimBLEDevice::getAdvertising();
    ad->enableScanResponse(true);  // o nome não cabe junto com o serviço
    ad->addServiceUUID(NUS);
    ad->setName(NOME);
    ad->setMinInterval(320);  // 200 a 400 ms: acha rápido e gasta pouco
    ad->setMaxInterval(640);
    ad->start();
    g_ligado = true;
    g_ligouEm = millis();
    Serial.printf("[bt] ligado em %lu ms; custou %d KB\n", millis() - t0, (int)(antes - ESP.getFreeHeap()) / 1024);
    memoria::imprimir("bluetooth ligado");
    registro::evento("Bluetooth ligado");
    return true;
}

void parar(const char* motivo) {
    if (!g_ligado) return;
    g_ligado = false;
    NimBLEDevice::getServer()->advertiseOnDisconnect(false);
    NimBLEDevice::stopAdvertising();
    desconectar();
    for (int i = 0; i < 50 && g_con != BLE_HS_CONN_HANDLE_NONE; i++) delay(10);
    NimBLEDevice::deinit(true);
    g_con = BLE_HS_CONN_HANDLE_NONE;
    g_tx = nullptr;
    g_pedido = false;
    zerarConexao();
    vStreamBufferDelete(g_fila);
    g_fila = nullptr;
    memset(g_linha, 0, LINHA);
    free(g_linha);
    g_linha = nullptr;
    Serial.printf("[bt] desligado (%s)\n", motivo);
    memoria::imprimir("bluetooth desligado");
    registro::evento("Bluetooth desligado (%s)", motivo);
}

// Depois da chave: o celular é desta conta?
void conferirCelular() {
    Aparelho a[MAX_APARELHOS];
    int n = carregar(a);
    const NimBLEConnInfo i = NimBLEDevice::getServer()->getPeerInfoByHandle(g_con);
    const NimBLEAddress e = i.getIdAddress();
    for (int k = 0; k < n; k++) {
        if (!mesmo(a[k], e.getVal())) continue;
        if (g_confirmou) {  // pareou de novo: passa a ser desta conta
            strlcpy(a[k].conta, config::idConta(), sizeof(a[k].conta));
            gravar(a, n);
        }
        if (strcmp(a[k].conta, config::idConta())) break;
        g_atual = a[k];
        g_aceito = true;
        break;
    }
    if (!g_aceito) {
        if (millis() - g_autenticou < IDENTIDADE_MS) return;
        if (!g_confirmou) {
            Serial.println("[bt] celular de outra conta: recusado");
            desconectar();
            return;
        }
        if (n == MAX_APARELHOS) {  // a lista está cheia: sai o mais antigo
            NimBLEDevice::deleteBond(endereco(a[0]));
            memmove(a, a + 1, sizeof(Aparelho) * --n);
        }
        Aparelho& x = a[n];
        memset(&x, 0, sizeof(x));
        memcpy(x.end, e.getVal(), 6);
        x.tipo = e.getType();
        strlcpy(x.conta, config::idConta(), sizeof(x.conta));
        gravar(a, n + 1);
        g_atual = x;
        g_aceito = true;
        registro::evento("Pareou um celular por Bluetooth");
    }
    g_confirmou = false;
    Serial.println("[bt] celular conectado e aceito");
}

void guardarNome() {
    g_temNome = false;
    char nome[sizeof(g_atual.nome)];
    strlcpy(nome, g_nomeLido, sizeof(nome));
    if (!strcmp(nome, g_atual.nome)) return;
    strlcpy(g_atual.nome, nome, sizeof(g_atual.nome));
    Aparelho a[MAX_APARELHOS];
    const int n = carregar(a);
    for (int k = 0; k < n; k++)
        if (mesmo(a[k], g_atual.end)) strlcpy(a[k].nome, nome, sizeof(a[k].nome));
    gravar(a, n);
}

}  // namespace

Estado estado() { return !g_ligado ? Estado::Desligado : g_aceito ? Estado::Conectado : Estado::Esperando; }
bool ligado() { return g_ligado; }
const char* conectadoA() { return !g_aceito ? "" : g_atual.nome[0] ? g_atual.nome : "Android"; }

bool ligar(bool sim) {
    if (sim && !iniciar()) return false;
    if (!sim) parar("pela pessoa");
    if (config::aparelho().bluetoothLigado != sim) {
        config::aparelho().bluetoothLigado = sim;
        config::salvar();
    }
    return true;
}

bool receber(bool sim) {
    if (sim && !g_ligado && !ligar(true)) return false;
    config::conta().mensagens = sim;
    config::salvarConta();
    g_ligouEm = millis();  // sem as mensagens, os 5 min contam daqui
    return true;
}

void entrouConta(const char* id) {
    if (!id) { parar("saiu da conta"); notificacoes::limpar(); mensagens::limpar(); return; }
    // Sem "Receber mensagens", o Bluetooth é pontual: não volta sozinho.
    // No "Ao ligar" (core/inicio.h) a pessoa pode pedir que ele suba mesmo assim.
    const config::Aparelho& a = config::aparelho();
    if (a.bluetoothLigado && (config::conta().mensagens || (a.modoDesenvolvedor && a.inicioBluetooth == 1))) iniciar();
}

bool responderMensagem(uint32_t id, const char* texto) {
    if (!g_ligado || !g_aceito) return false;
    // Tudo em ASCII, com os acentos em \uXXXX: o Gadgetbridge lê a linha em Latin-1.
    String s;
    s.reserve(64 + strlen(texto) * 2);
    char b[16];
    s = "{\"t\":\"notify\",\"id\":";
    snprintf(b, sizeof(b), "%ld", (long)(int32_t)id);  // no celular é um int de Java
    s += b;
    s += ",\"n\":\"REPLY\",\"msg\":\"";
    for (const uint8_t* p = (const uint8_t*)texto; *p;) {
        uint32_t u = *p++;
        if (u >= 0xC0) {
            const int k = u >= 0xF0 ? 3 : u >= 0xE0 ? 2 : 1;
            u &= 0x3F >> k;
            for (int i = 0; i < k && (*p & 0xC0) == 0x80; i++) u = (u << 6) | (*p++ & 0x3F);
        }
        if (u == '"' || u == '\\') { s += '\\'; s += (char)u; }
        else if (u >= 0x20 && u < 0x7F) s += (char)u;
        else if (u <= 0xFFFF) { snprintf(b, sizeof(b), "\\u%04x", (unsigned)u); s += b; }
    }
    s += "\"}\n";
    const bool foi = enviar(s.c_str(), true);
    if (foi) g_trafego = millis();
    Serial.printf("[bt] resposta %s\n", foi ? "entregue ao celular" : "nao saiu");
    return foi;
}

void pausar(bool sim) {
    static bool pausado = false;
    if (sim && g_ligado) { pausado = true; parar("a memória é do app"); }
    else if (!sim && pausado) { pausado = false; if (config::aparelho().bluetoothLigado) iniciar(); }
}

#ifdef AURIUM_TESTE_SERIAL
void testar(const uint8_t* b, size_t n) {
    if (!g_ligado) return;
    if (xStreamBufferSend(g_fila, b, n, 0) < n) g_perdeu = true;
    lerFila();
}
#endif

void aceitarNovos(bool sim) { g_novos = sim; }

bool pedido(uint32_t& codigo) {
    if (!g_ligado || !g_pedido) return false;
    // Com a tela apagada ou bloqueada, quem está na frente do aparelho pode não ser o dono.
    if (!g_novos || sistema::bloqueado() || sistema::telaApagada()) { responder(false); return false; }
    codigo = g_codigo;
    return true;
}

void responder(bool sim) {
    if (!g_pedido) return;  // o celular desistiu
    g_pedido = false;
    if (g_con == BLE_HS_CONN_HANDLE_NONE) return;
    g_confirmou = sim;
    NimBLEDevice::injectConfirmPasskey(NimBLEDevice::getServer()->getPeerInfoByHandle(g_con), sim);
    if (!sim) desconectar();
}

int lembrados(Aparelho* out) {
    const int n = carregar(out);
    int k = 0;
    for (int i = 0; i < n; i++)
        if (!strcmp(out[i].conta, config::idConta())) out[k++] = out[i];
    return k;
}

void esquecer(const Aparelho& x) {
    Aparelho a[MAX_APARELHOS];
    const int n = carregar(a);
    int k = 0;
    for (int i = 0; i < n; i++) if (!mesmo(a[i], x.end)) a[k++] = a[i];
    gravar(a, k);
    if (!g_ligado) return;  // a chave sai na próxima vez que ligar
    if (g_aceito && mesmo(g_atual, x.end)) desconectar();
    NimBLEDevice::deleteBond(endereco(x));
}

void esquecerConta(const char* id) {
    Aparelho a[MAX_APARELHOS];
    const int n = carregar(a);
    int k = 0;
    for (int i = 0; i < n; i++) if (strcmp(a[i].conta, id)) a[k++] = a[i];
    if (k != n) gravar(a, k);
}

void atualizar() {
    if (!g_ligado) return;
    const uint32_t agora = millis();
    static uint16_t antes = BLE_HS_CONN_HANDLE_NONE;
    static uint32_t antesEm = 0;
    const uint16_t con = g_con;
    if (con != antes || (con != BLE_HS_CONN_HANDLE_NONE && antesEm != g_conectou)) {
        antes = con;
        antesEm = g_conectou;
        Serial.printf("[bt] %s\n", con == BLE_HS_CONN_HANDLE_NONE ? "celular desconectado" : "celular conectando");
        const uint32_t aut = g_autenticou;
        zerarConexao();
        g_autenticou = aut;
    }
    const bool mensagens = config::conta().mensagens;
    if (con == BLE_HS_CONN_HANDLE_NONE) {
        if (!mensagens && !g_novos && agora - g_ligouEm > PONTUAL_MS) {
            parar("sem uso");
            config::aparelho().bluetoothLigado = false;
            config::salvar();
        }
        return;
    }
    const uint32_t ha = agora - g_conectou;
    if (!g_aceito) {
        if (g_autenticou) conferirCelular();
        else if (!g_pediuChave && ha > PEDIR_CHAVE_MS) { g_pediuChave = true; NimBLEDevice::startSecurity(con); }
        else if (ha > SEM_CHAVE_MS) desconectar();
        return;
    }
    lerFila();
    const uint32_t parado = agora - g_trafego;
    if (!g_pediuNome && ha > 5 * SEG && parado > SEG) {
        g_pediuNome = true;
        const ble_uuid16_t u = BLE_UUID16_INIT(0x2A00);
        ble_gattc_read_by_uuid(con, 1, 0xFFFF, &u.u, lerNome, nullptr);
    }
    if (g_temNome) guardarNome();
    if (!g_economia && ha > ECONOMIA_MS && parado > SILENCIO_MS) {
        g_economia = true;
        NimBLEDevice::getServer()->updateConnParams(con, 320, 400, 4, 600);
    }
    if (g_inscrito && (!g_bateriaEm || agora - g_bateriaEm > BATERIA_MS) && ha > 4 * SEG) {
        g_bateriaEm = agora | 1;
        char s[64];
        snprintf(s, sizeof(s), "{\"t\":\"status\",\"bat\":%d,\"chg\":%d}\n", bateria::porcento(), bateria::carregando());
        enviar(s);
    }
    if (!mensagens && !g_novos && agora - g_ligouEm > PONTUAL_MS && ha > PONTUAL_MS && parado > PARADO_MS) {
        parar("sem uso");
        config::aparelho().bluetoothLigado = false;
        config::salvar();
    }
}

}  // namespace bluetooth

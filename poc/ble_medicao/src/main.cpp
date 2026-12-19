// Prova de conceito do Aurium OS: RAM do Bluetooth com Wi-Fi ligado.
//
// Compara as duas estratégias da seção 9.1 do CLAUDE.md:
//   ABERTA: conexão BLE mantida em modo econômico (intervalo longo + slave latency).
//   DUTY:   a cada 15 s liga o NimBLE, espera o celular reconectar, troca dados,
//           desconecta e desliga (deinit), medindo a fragmentação ao longo dos ciclos.
//
// O celular é um Android com o Gadgetbridge. O aparelho se anuncia como "Bangle.js Aurium"
// e fala o protocolo do Bangle.js (linhas de texto/JSON pelo serviço Nordic UART).
//
// Comandos pela serial (115200): a = ABERTA, d = DUTY, p = parar BLE, h = heap agora.
// Linhas "HEAP ..." e "DUTY ..." são lidas pelo script medir.py.

#include <Arduino.h>
#include <WiFi.h>
#include <NimBLEDevice.h>
#include "esp_heap_caps.h"

#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#define TEM_WIFI 1
#else
#define TEM_WIFI 0
#endif

static const char* NOME_BLE = "Bangle.js Aurium";
static const char* NUS_SERVICO = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
static const char* NUS_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";  // celular -> Cardputer
static const char* NUS_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";  // Cardputer -> celular

// Parâmetros pedidos no modo ABERTA (unidades do BLE).
static const uint16_t ITVL_MIN = 320;    // x 1,25 ms = 400 ms
static const uint16_t ITVL_MAX = 400;    // x 1,25 ms = 500 ms
static const uint16_t LATENCIA = 4;      // pode pular 4 eventos sem tráfego
static const uint16_t SUPERVISAO = 600;  // x 10 ms = 6 s

static const uint32_t DUTY_PERIODO_MS = 15000;
static const uint32_t DUTY_ESPERA_CONEXAO_MS = 10000;
static const uint32_t DUTY_SILENCIO_MS = 1500;
static const uint32_t DUTY_MAX_CONECTADO_MS = 6000;

enum Modo { PARADO = 0, ABERTA = 1, DUTY = 2 };
static const char* NOME_MODO[] = {"parado", "aberta", "duty"};

static Modo modo = PARADO;
static bool bleLigado = false;
static NimBLEServer* servidor = nullptr;
static NimBLECharacteristic* tx = nullptr;

static volatile bool conectado = false;
static volatile uint16_t conexao = BLE_HS_CONN_HANDLE_NONE;
static volatile uint32_t ultimoTrafego = 0;
static volatile uint32_t conectadoEm = 0;
static volatile bool parametrosPedidos = false;

// O modo econômico só é pedido depois que o celular terminou de descobrir os serviços:
// pedir intervalo longo logo na conexão deixa a descoberta lentíssima e o celular desiste.
static const uint32_t ECONOMICO_APOS_MS = 15000;
static const uint32_t ECONOMICO_SILENCIO_MS = 3000;
static volatile uint32_t bytesRx = 0, notificacoes = 0, ajustesHora = 0, linhas = 0;

static char linha[256];
static size_t tamLinha = 0;

// Menores valores vistos desde a última troca de modo.
static uint32_t minLivreModo = UINT32_MAX, minMaiorModo = UINT32_MAX;
static uint32_t dutyCiclo = 0;

static void amostrar() {
  uint32_t livre = heap_caps_get_free_size(MALLOC_CAP_8BIT);
  uint32_t maior = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  if (livre < minLivreModo) minLivreModo = livre;
  if (maior < minMaiorModo) minMaiorModo = maior;
}

static void imprimirHeap(const char* fase) {
  amostrar();
  Serial.printf("HEAP fase=%s modo=%s livre=%u maior=%u minimo_boot=%u min_livre_modo=%u min_maior_modo=%u wifi=%d ble=%d conectado=%d\n",
                fase, NOME_MODO[modo],
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
                (unsigned)minLivreModo, (unsigned)minMaiorModo,
                WiFi.status() == WL_CONNECTED, bleLigado, (int)conectado);
}

static void imprimirParametrosConexao() {
  if (!conectado) return;
  ble_gap_conn_desc d;
  if (ble_gap_conn_find(conexao, &d) == 0) {
    Serial.printf("CONN itvl_ms=%.2f latencia=%u supervisao_ms=%u\n",
                  d.conn_itvl * 1.25f, d.conn_latency, d.supervision_timeout * 10);
  }
}

// Uma linha completa vinda do Gadgetbridge.
static void processarLinha(const char* s) {
  linhas++;
  if (strstr(s, "\"t\":\"notify\"")) notificacoes++;
  if (strstr(s, "setTime(")) ajustesHora++;
  char resumo[81];
  size_t i = 0;
  for (; s[i] && i < 80; i++) resumo[i] = (s[i] >= 32 && s[i] < 127) ? s[i] : '.';
  resumo[i] = 0;
  Serial.printf("RX %s\n", resumo);
}

class CbServidor : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, ble_gap_conn_desc* d) override {
    conectado = true;
    conexao = d->conn_handle;
    ultimoTrafego = millis();
    conectadoEm = millis();
    parametrosPedidos = false;
    Serial.printf("BLE conectado itvl_ms=%.2f latencia=%u\n", d->conn_itvl * 1.25f, d->conn_latency);
  }
  void onDisconnect(NimBLEServer*) override {
    conectado = false;
    conexao = BLE_HS_CONN_HANDLE_NONE;
    Serial.printf("BLE desconectado apos_ms=%u\n", (unsigned)(millis() - conectadoEm));
    if (modo == ABERTA) NimBLEDevice::startAdvertising();
  }
};

class CbRx : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    NimBLEAttValue v = c->getValue();
    const uint8_t* p = v.data();
    size_t n = v.length();
    bytesRx += n;
    ultimoTrafego = millis();
    for (size_t i = 0; i < n; i++) {
      char ch = (char)p[i];
      if (ch == '\n') {
        linha[tamLinha] = 0;
        processarLinha(linha);
        tamLinha = 0;
      } else if (tamLinha < sizeof(linha) - 1) {
        linha[tamLinha++] = ch;
      }
    }
  }
};

static void enviar(const char* s) {
  if (!conectado || !tx) return;
  tx->setValue((const uint8_t*)s, strlen(s));
  tx->notify();
}

static void enviarStatus() {
  // Bateria fixa: a prova mede RAM, não bateria.
  enviar("{\"t\":\"status\",\"bat\":80,\"chg\":0}\n");
}

static void ligarBle() {
  if (bleLigado) return;
  NimBLEDevice::init(NOME_BLE);
  servidor = NimBLEDevice::createServer();
  servidor->setCallbacks(new CbServidor(), true);
  servidor->advertiseOnDisconnect(modo == ABERTA);
  NimBLEService* svc = servidor->createService(NUS_SERVICO);
  NimBLECharacteristic* rx = svc->createCharacteristic(NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  // Objeto estático: o NimBLE-Arduino 1.4 não apaga callbacks de característica no deinit,
  // então um `new` aqui vazava ~20 bytes a cada ciclo do duty cycling.
  static CbRx cbRx;
  rx->setCallbacks(&cbRx);
  tx = svc->createCharacteristic(NUS_TX, NIMBLE_PROPERTY::NOTIFY);
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(NUS_SERVICO);
  adv->setScanResponse(true);
  adv->start();
  bleLigado = true;
}

static void desligarBle() {
  if (!bleLigado) return;
  if (conectado && servidor) servidor->disconnect(conexao);
  uint32_t t0 = millis();
  while (conectado && millis() - t0 < 1000) delay(10);
  NimBLEDevice::deinit(true);
  servidor = nullptr;
  tx = nullptr;
  conectado = false;
  bleLigado = false;
}

static volatile int ultimoMotivoWifi = 0;

// Diagnóstico do Wi-Fi sem imprimir o nome nem a senha da rede.
static void diagnosticarWifi() {
#if TEM_WIFI
  Serial.printf("WIFI status=%d ultimo_motivo_desconexao=%d (2=auth expirou, 15=senha errada, 201=rede nao encontrada)\n",
                (int)WiFi.status(), ultimoMotivoWifi);
  bool estavaConectado = WiFi.status() == WL_CONNECTED;
  WiFi.disconnect(false);  // a busca falha (-2) enquanto o Wi-Fi tenta conectar
  delay(200);
  int n = WiFi.scanNetworks();
  String alvo = String(WIFI_SSID);
  String alvoNorm = alvo;
  alvoNorm.trim();
  alvoNorm.toLowerCase();
  bool exato = false, parecido = false;
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    if (s == alvo) {
      exato = true;
      Serial.printf("WIFI rede configurada encontrada: canal=%d rssi=%d seguranca=%d\n",
                    WiFi.channel(i), WiFi.RSSI(i), (int)WiFi.encryptionType(i));
    } else {
      String norm = s;
      norm.trim();
      norm.toLowerCase();
      if (norm == alvoNorm) parecido = true;
    }
  }
  Serial.printf("WIFI busca: %d redes 2,4 GHz visiveis; nome exato=%s; nome igual ignorando maiusculas/espacos=%s; tamanho do nome configurado=%u\n",
                n, exato ? "sim" : "nao", parecido ? "sim" : "nao", (unsigned)alvo.length());
  WiFi.scanDelete();
  WiFi.begin(WIFI_SSID, WIFI_PASS);  // a busca desconectou: reconectar sempre
  if (estavaConectado) {
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(100);
    Serial.printf("WIFI reconectado=%d\n", WiFi.status() == WL_CONNECTED);
  }
#else
  Serial.println("WIFI sem wifi_secrets.h");
#endif
}

static void trocarModo(Modo novo) {
  desligarBle();
  modo = novo;
  minLivreModo = UINT32_MAX;
  minMaiorModo = UINT32_MAX;
  dutyCiclo = 0;
  imprimirHeap("troca_modo");
  if (modo == ABERTA) ligarBle();
}

static void lerComandos() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == 'a') trocarModo(ABERTA);
    else if (c == 'd') trocarModo(DUTY);
    else if (c == 'p') trocarModo(PARADO);
    else if (c == 'h') imprimirHeap("pedido");
    else if (c == 'w') diagnosticarWifi();
  }
}

// Espera até `ms` ou até `fim()` ser verdadeiro, amostrando a RAM e atendendo comandos.
template <typename F>
static bool esperar(uint32_t ms, F fim) {
  uint32_t t0 = millis();
  Modo inicio = modo;
  while (millis() - t0 < ms) {
    if (fim()) return true;
    amostrar();
    lerComandos();
    if (modo != inicio) return false;
    delay(20);
  }
  return fim();
}

static void cicloDuty() {
  uint32_t t0 = millis();
  dutyCiclo++;
  ligarBle();
  bool conectou = esperar(DUTY_ESPERA_CONEXAO_MS, [] { return (bool)conectado; });
  if (modo != DUTY) return;
  uint32_t tempoConexao = millis() - t0;
  uint32_t linhasAntes = linhas;
  if (conectou) {
    enviarStatus();
    uint32_t tc = millis();
    esperar(DUTY_MAX_CONECTADO_MS, [tc] {
      return millis() - tc > 1000 && millis() - ultimoTrafego > DUTY_SILENCIO_MS;
    });
    if (modo != DUTY) return;
  }
  amostrar();
  desligarBle();
  amostrar();
  Serial.printf("DUTY ciclo=%u conectou=%d tempo_conexao_ms=%u linhas=%u livre=%u maior=%u\n",
                (unsigned)dutyCiclo, conectou, (unsigned)(conectou ? tempoConexao : 0),
                (unsigned)(linhas - linhasAntes),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  imprimirHeap("duty_pos_deinit");
  uint32_t gasto = millis() - t0;
  if (gasto < DUTY_PERIODO_MS) esperar(DUTY_PERIODO_MS - gasto, [] { return false; });
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\nAURIUM POC ble_medicao");
  imprimirHeap("boot");

  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
    ultimoMotivoWifi = info.wifi_sta_disconnected.reason;
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
#if TEM_WIFI
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(100);
  Serial.printf("WIFI %s\n", WiFi.status() == WL_CONNECTED ? "conectado" : "falhou");
  if (WiFi.status() != WL_CONNECTED) diagnosticarWifi();
#else
  Serial.println("WIFI sem wifi_secrets.h: Wi-Fi ligado em modo STA, mas sem conectar");
#endif
  imprimirHeap("wifi");
  Serial.println("PRONTO comandos: a=aberta d=duty p=parar h=heap w=wifi");
}

void loop() {
  static uint32_t ultimoRelatorio = 0, ultimoStatus = 0;
  lerComandos();
  amostrar();

  if (modo == DUTY) {
    cicloDuty();
    return;
  }

  uint32_t agora = millis();
  if (agora - ultimoRelatorio >= 5000) {
    ultimoRelatorio = agora;
    imprimirHeap("periodico");
    imprimirParametrosConexao();
    Serial.printf("TRAFEGO bytes_rx=%u linhas=%u notificacoes=%u ajustes_hora=%u\n",
                  (unsigned)bytesRx, (unsigned)linhas, (unsigned)notificacoes, (unsigned)ajustesHora);
  }
  if (modo == ABERTA && conectado && !parametrosPedidos && agora - conectadoEm >= ECONOMICO_APOS_MS &&
      agora - ultimoTrafego >= ECONOMICO_SILENCIO_MS && servidor) {
    parametrosPedidos = true;
    servidor->updateConnParams(conexao, ITVL_MIN, ITVL_MAX, LATENCIA, SUPERVISAO);
    Serial.println("BLE pedido modo economico");
  }
  if (modo == ABERTA && conectado && agora - ultimoStatus >= 60000) {
    ultimoStatus = agora;
    enviarStatus();
  }
  delay(20);
}

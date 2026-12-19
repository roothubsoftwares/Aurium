// Prova de conceito do Aurium OS: consumo de bateria + notificações reais.
//
// O Cardputer clássico não mede corrente, só a tensão da bateria. Este firmware roda
// um modo por vez, FORA DO USB (senão a bateria carrega), e grava a cada minuto no SD
// a tensão, o modo e o tráfego. Comparando quanto a tensão cai em cada modo no mesmo
// tempo, estima-se quanto cada modo gasta.
//
// Modos (escolhidos no teclado ao ligar):
//   1 = BASE:    Wi-Fi e Bluetooth desligados (linha de base)
//   2 = BT:      conexão BLE aberta econômica com o celular (Gadgetbridge)
//   3 = BT+WIFI: o mesmo, com o Wi-Fi conectado
//
// A tela fica apagada. Qualquer tecla acende por 10 s com o resumo e as últimas
// notificações. Arquivos no SD:
//   /logs/poc_bateria.csv  uma linha por minuto
//   /logs/poc_notif.csv    uma linha por notificação (origem e tamanho, sem o conteúdo)

#include <Arduino.h>
#include <M5Cardputer.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include "esp_heap_caps.h"

// Só escreve na serial com o cabo USB conectado: fora do USB, a escrita pode
// esperar pelo PC e atrasar o registro.
#define LOGF(...) do { if (Serial) Serial.printf(__VA_ARGS__); } while (0)

// Guarda na flash o modo e a execução em andamento, para retomar sozinho se o
// aparelho reiniciar no meio da descarga.
static Preferences prefs;
static uint32_t segundosBase = 0;   // tempo acumulado antes do último reinício
static uint32_t retomarEm = 0;      // millis() em que a descarga é retomada (0 = não retomar)
static int modoSalvo = 0;

#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#define TEM_WIFI 1
#else
#define TEM_WIFI 0
#endif

// SD do Cardputer
static const int SD_SCK = 40, SD_MISO = 39, SD_MOSI = 14, SD_CS = 12;
static const char* ARQ_BATERIA = "/logs/poc_bateria.csv";
static const char* ARQ_NOTIF = "/logs/poc_notif.csv";

static const char* NOME_BLE = "Bangle.js Aurium";
static const char* NUS_SERVICO = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
static const char* NUS_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";
static const char* NUS_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";

static const uint32_t INTERVALO_LOG_MS = 60000;
static const uint32_t TELA_ACESA_MS = 10000;
static const uint32_t ECONOMICO_APOS_MS = 15000;
static const uint32_t ECONOMICO_SILENCIO_MS = 3000;

enum Modo { NENHUM = 0, BASE = 1, BT = 2, BT_WIFI = 3 };
static const char* NOME_MODO[] = {"nenhum", "base", "bt", "bt_wifi"};
static Modo modo = NENHUM;

static bool sdOk = false;
static char execucao[9];  // identifica esta descarga no CSV

static NimBLEServer* servidor = nullptr;
static NimBLECharacteristic* tx = nullptr;
static volatile bool conectado = false;
static volatile uint16_t conexao = BLE_HS_CONN_HANDLE_NONE;
static volatile uint32_t conectadoEm = 0, ultimoTrafego = 0;
static volatile bool parametrosPedidos = false;
static volatile uint32_t bytesRx = 0, notificacoes = 0, ajustesHora = 0, desconexoes = 0;

// Linha recebida e notificações para a tela (processadas no loop, não no callback do BLE).
static char linha[512];
static size_t tamLinha = 0;
// Fila de linhas prontas: o Gadgetbridge pode mandar várias seguidas.
static const int FILA = 4;
static char filaLinhas[FILA][512];
static volatile int filaIni = 0, filaFim = 0, linhasPerdidas = 0;

struct Notif {
  char origem[24];
  char titulo[40];
  char corpo[80];
};
static Notif ultimas[3];
static int qtdUltimas = 0;

// Música tocando no celular (vem do Gadgetbridge: musicinfo e musicstate).
static char musArtista[40] = "", musFaixa[48] = "", musEstado[12] = "";
static uint32_t musInfos = 0, musEstados = 0, musComandos = 0;

static uint32_t telaAteMs = 0;
static bool telaAcesa = true;

// ---------- utilidades ----------

static void extrair(const char* s, const char* chave, char* out, size_t n) {
  out[0] = 0;
  char padrao[24];
  snprintf(padrao, sizeof(padrao), "\"%s\":", chave);
  const char* p = strstr(s, padrao);
  if (!p) return;
  p += strlen(padrao);
  while (*p == ' ') p++;
  if (*p != '"') return;
  p++;
  size_t i = 0;
  while (*p && *p != '"' && i < n - 1) {
    if (*p == '\\' && p[1]) {
      p++;
      out[i++] = (*p == 'n') ? ' ' : *p;
    } else {
      out[i++] = *p;
    }
    p++;
  }
  out[i] = 0;
}

static void gravar(const char* arquivo, const char* cabecalho, const char* texto) {
  if (!sdOk) return;
  bool novo = !SD.exists(arquivo);
  File f = SD.open(arquivo, FILE_APPEND);
  if (!f) return;
  if (novo) f.println(cabecalho);
  f.println(texto);
  f.close();
}

// ---------- BLE ----------

class CbServidor : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, ble_gap_conn_desc* d) override {
    conectado = true;
    conexao = d->conn_handle;
    conectadoEm = ultimoTrafego = millis();
    parametrosPedidos = false;
    LOGF("BLE conectado\n");
  }
  void onDisconnect(NimBLEServer*) override {
    conectado = false;
    conexao = BLE_HS_CONN_HANDLE_NONE;
    desconexoes++;
    LOGF("BLE desconectado\n");
    NimBLEDevice::startAdvertising();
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
        int prox = (filaFim + 1) % FILA;
        if (prox != filaIni) {
          memcpy(filaLinhas[filaFim], linha, tamLinha + 1);
          filaFim = prox;
        } else {
          linhasPerdidas++;  // fila cheia
        }
        tamLinha = 0;
      } else if (tamLinha < sizeof(linha) - 1) {
        linha[tamLinha++] = ch;
      }
    }
  }
};

static void ligarBle() {
  NimBLEDevice::init(NOME_BLE);
  servidor = NimBLEDevice::createServer();
  servidor->setCallbacks(new CbServidor(), true);
  NimBLEService* svc = servidor->createService(NUS_SERVICO);
  NimBLECharacteristic* rx = svc->createCharacteristic(NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  static CbRx cbRx;  // estático: o NimBLE 1.4 não apaga callbacks de característica
  rx->setCallbacks(&cbRx);
  tx = svc->createCharacteristic(NUS_TX, NIMBLE_PROPERTY::NOTIFY);
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(NUS_SERVICO);
  adv->setScanResponse(true);
  adv->start();
}

// Manda em pedaços do tamanho do MTU: o Gadgetbridge junta tudo até o '\n'.
static void enviar(const char* s) {
  if (!conectado || !tx || !servidor) return;
  size_t pedaco = servidor->getPeerMTU(conexao);
  pedaco = (pedaco > 3) ? pedaco - 3 : 20;
  size_t n = strlen(s);
  for (size_t i = 0; i < n; i += pedaco) {
    size_t t = (n - i < pedaco) ? n - i : pedaco;
    tx->setValue((const uint8_t*)s + i, t);
    tx->notify();
    if (i + t < n) delay(10);
  }
}

// Comando de música para o celular (protocolo do Bangle.js no Gadgetbridge).
static void comandoMusica(const char* acao) {
  char m[48];
  snprintf(m, sizeof(m), "{\"t\":\"music\",\"n\":\"%s\"}\n", acao);
  enviar(m);
  musComandos++;
  LOGF("MUSICA comando=%s conectado=%d mtu=%u\n", acao, (int)conectado,
       servidor && conectado ? (unsigned)servidor->getPeerMTU(conexao) : 0u);
}

static void processarLinha(const char* s) {
  if (strstr(s, "setTime(")) ajustesHora++;
  // Diagnóstico: tipo e tamanho de cada linha, nunca o conteúdo.
  char tipo[24];
  extrair(s, "t", tipo, sizeof(tipo));
  LOGF("RXTIPO t=%s tamanho=%u inicio=%s\n", tipo[0] ? tipo : "-", (unsigned)strlen(s),
       strncmp(s, "\x10GB(", 4) == 0 ? "GB" : (strncmp(s, "\x10", 1) == 0 ? "cmd" : "outro"));
  if (strcmp(tipo, "musicinfo") == 0) {
    extrair(s, "artist", musArtista, sizeof(musArtista));
    extrair(s, "track", musFaixa, sizeof(musFaixa));
    musInfos++;
    LOGF("MUSICA info tamanho_artista=%u tamanho_faixa=%u\n", (unsigned)strlen(musArtista), (unsigned)strlen(musFaixa));
    return;
  }
  if (strcmp(tipo, "musicstate") == 0) {
    extrair(s, "state", musEstado, sizeof(musEstado));
    musEstados++;
    LOGF("MUSICA estado=%s\n", musEstado);
    return;
  }
  // Aceita "notify" e variações ("notify-", "notify~"), com ou sem espaço após os dois-pontos.
  bool ehNotif = strncmp(tipo, "notify", 6) == 0 && strcmp(tipo, "notify-") != 0;
  if (!ehNotif) return;
  notificacoes++;
  Notif n;
  extrair(s, "src", n.origem, sizeof(n.origem));
  extrair(s, "title", n.titulo, sizeof(n.titulo));
  extrair(s, "body", n.corpo, sizeof(n.corpo));
  for (int i = 2; i > 0; i--) ultimas[i] = ultimas[i - 1];
  ultimas[0] = n;
  if (qtdUltimas < 3) qtdUltimas++;

  // No SD vai só a origem e o tamanho, nunca o conteúdo da mensagem.
  char reg[96];
  snprintf(reg, sizeof(reg), "%s,%lu,%s,%u,%u", execucao, (unsigned long)(millis() / 1000),
           n.origem[0] ? n.origem : "?", (unsigned)strlen(n.titulo), (unsigned)strlen(n.corpo));
  gravar(ARQ_NOTIF, "execucao,tempo_s,origem,tamanho_titulo,tamanho_corpo", reg);
  LOGF("NOTIF origem=%s\n", n.origem);
}

// ---------- tela ----------

static void acenderTela() {
  telaAcesa = true;
  telaAteMs = millis() + TELA_ACESA_MS;
  M5Cardputer.Display.setBrightness(60);
}

static void desenharResumo() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK);
  d.setTextColor(TFT_WHITE, TFT_BLACK);
  d.setTextSize(1);
  d.setCursor(0, 0);
  d.printf("Modo: %s  (%lu min)\n", NOME_MODO[modo], (unsigned long)(millis() / 60000));
  d.printf("Bateria: %d mV  %d%%\n", (int)M5Cardputer.Power.getBatteryVoltage(), (int)M5Cardputer.Power.getBatteryLevel());
  d.printf("BLE: %s  Wi-Fi: %s\n", conectado ? "conectado" : "-", WiFi.status() == WL_CONNECTED ? "conectado" : "-");
  d.printf("Notif: %u  Hora: %u  SD: %s\n", (unsigned)notificacoes, (unsigned)ajustesHora, sdOk ? "ok" : "ERRO");
  d.printf("RAM livre: %u KB\n", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_8BIT) / 1024));
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  d.printf("Musica: %s %s - %s\n", musEstado[0] ? musEstado : "-", musArtista, musFaixa);
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  d.println("P play/pause  N proxima  B anterior  +/- volume");
  for (int i = 0; i < qtdUltimas; i++) {
    d.setTextColor(TFT_YELLOW, TFT_BLACK);
    d.printf("\n[%s] %s\n", ultimas[i].origem, ultimas[i].titulo);
    d.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    d.printf("%s\n", ultimas[i].corpo);
  }
}

static void telaMenu() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK);
  d.setTextColor(TFT_WHITE, TFT_BLACK);
  d.setTextSize(1);
  d.setCursor(0, 0);
  d.println("Aurium POC: bateria + notificacoes\n");
  d.printf("Bateria: %d mV  SD: %s\n\n", (int)M5Cardputer.Power.getBatteryVoltage(), sdOk ? "ok" : "ERRO (sem cartao?)");
  d.println("Escolha o modo:");
  d.println(" 1  base (sem Wi-Fi e sem BT)");
  d.println(" 2  BT conectado ao celular");
  d.printf(" 3  BT + Wi-Fi%s\n", TEM_WIFI ? "" : " (sem wifi_secrets.h)");
  d.println("\nDepois tire o cabo USB.");
}

// ---------- modos ----------

static void iniciarModo(Modo m, bool retomada = false) {
  modo = m;
  if (!retomada) {
    segundosBase = 0;
    prefs.putInt("modo", (int)modo);
    prefs.putString("exec", execucao);
    prefs.putUInt("seg", 0);
  }
  if (modo == BASE) {
    WiFi.mode(WIFI_OFF);
  } else {
    if (modo == BT_WIFI && TEM_WIFI) {
#if TEM_WIFI
      WiFi.mode(WIFI_STA);
      WiFi.setAutoReconnect(true);
      WiFi.begin(WIFI_SSID, WIFI_PASS);
#endif
    } else {
      WiFi.mode(WIFI_OFF);
    }
    ligarBle();
  }
  char reg[96];
  if (retomada)
    snprintf(reg, sizeof(reg), "# retomada execucao=%s modo=%s motivo_reinicio=%d", execucao, NOME_MODO[modo], (int)esp_reset_reason());
  else
    snprintf(reg, sizeof(reg), "# inicio execucao=%s modo=%s", execucao, NOME_MODO[modo]);
  gravar(ARQ_BATERIA, "execucao,tempo_s,modo,bateria_mv,nivel_pct,ram_livre,maior_bloco,notificacoes,bytes_rx,ajustes_hora,desconexoes,ble_conectado,wifi_conectado", reg);
  LOGF("MODO %s execucao=%s\n", NOME_MODO[modo], execucao);
  acenderTela();
  desenharResumo();
}

static void registrarMinuto() {
  char reg[200];
  uint32_t tempo = segundosBase + millis() / 1000;
  prefs.putUInt("seg", tempo);  // ~1 gravação por minuto na NVS: aceitável para um teste
  snprintf(reg, sizeof(reg), "%s,%lu,%s,%d,%d,%u,%u,%u,%u,%u,%u,%d,%d",
           execucao, (unsigned long)tempo, NOME_MODO[modo],
           (int)M5Cardputer.Power.getBatteryVoltage(), (int)M5Cardputer.Power.getBatteryLevel(),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
           (unsigned)notificacoes, (unsigned)bytesRx, (unsigned)ajustesHora, (unsigned)desconexoes,
           (int)conectado, WiFi.status() == WL_CONNECTED);
  gravar(ARQ_BATERIA, "", reg);
  LOGF("LOG %s\n", reg);
}

// ---------- setup / loop ----------

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setBrightness(60);
  Serial.setTxTimeoutMs(0);  // nunca esperar pelo PC
  Serial.begin(115200);

  snprintf(execucao, sizeof(execucao), "%08lx", (unsigned long)esp_random());

  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  sdOk = SD.begin(SD_CS, SPI, 25000000);
  if (sdOk && !SD.exists("/logs")) SD.mkdir("/logs");
  LOGF("AURIUM POC bateria_notif sd=%d bateria_mv=%d motivo_reinicio=%d\n", sdOk,
       (int)M5Cardputer.Power.getBatteryVoltage(), (int)esp_reset_reason());

  prefs.begin("poc_bat", false);
  modoSalvo = prefs.getInt("modo", 0);
  if (modoSalvo >= BASE && modoSalvo <= BT_WIFI) {
    // Havia uma descarga em andamento: retoma sozinho em 10 s, a menos que se aperte 0.
    String ex = prefs.getString("exec", "");
    if (ex.length() == 8) memcpy(execucao, ex.c_str(), 9);
    segundosBase = prefs.getUInt("seg", 0) + 5;  // ~5 s perdidos no reinício
    retomarEm = millis() + 10000;
    auto& d = M5Cardputer.Display;
    d.fillScreen(TFT_BLACK);
    d.setTextColor(TFT_WHITE, TFT_BLACK);
    d.setCursor(0, 0);
    d.printf("Retomando o modo %s em 10 s.\n\n", NOME_MODO[modoSalvo]);
    d.println("Aperte 0 para cancelar e voltar ao menu.");
    d.println("Aperte 1, 2 ou 3 para comecar outro modo.");
  } else {
    telaMenu();
  }
}

void loop() {
  static uint32_t ultimoLog = 0;
  M5Cardputer.update();

  bool teclaNova = M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed();
  char tecla = 0;
  if (teclaNova) {
    auto st = M5Cardputer.Keyboard.keysState();
    if (!st.word.empty()) tecla = st.word[0];
  }
  // Pela serial também dá para escolher o modo (útil para testar plugado).
  if (Serial.available()) tecla = (char)Serial.read();
  // 'c' pela serial: despeja os arquivos do SD para o PC ler sem tirar o cartão.
  if (tecla == 'c') {
    for (const char* arq : {ARQ_BATERIA, ARQ_NOTIF}) {
      LOGF("=== INICIO %s ===\n", arq);
      File f = sdOk ? SD.open(arq, FILE_READ) : File();
      if (f) {
        while (f.available()) Serial.write(f.read());
        f.close();
      }
      LOGF("=== FIM %s ===\n", arq);
    }
    return;
  }

  if (modo == NENHUM) {
    if (tecla == '1' || tecla == '2' || tecla == '3') {
      retomarEm = 0;
      snprintf(execucao, sizeof(execucao), "%08lx", (unsigned long)esp_random());
      iniciarModo((Modo)(tecla - '0'));
    } else if (tecla == '0' && retomarEm) {
      retomarEm = 0;
      prefs.putInt("modo", 0);
      telaMenu();
    } else if (retomarEm && millis() > retomarEm) {
      retomarEm = 0;
      iniciarModo((Modo)modoSalvo, true);
    }
    delay(20);
    return;
  }

  if (teclaNova || tecla) {
    // Controle de música (só com a tela acesa, para o primeiro toque só acender).
    bool comTela = telaAcesa;
    char k = (char)tolower((unsigned char)tecla);
    if (comTela || !teclaNova) {
      if (k == 'p') comandoMusica("playpause");
      else if (k == 'n') comandoMusica("next");
      else if (k == 'b') comandoMusica("previous");
      else if (k == '=' || k == '+') comandoMusica("volumeup");
      else if (k == '-' || k == '_') comandoMusica("volumedown");
    }
    acenderTela();
    desenharResumo();
  }
  if (telaAcesa && millis() > telaAteMs) {
    telaAcesa = false;
    M5Cardputer.Display.setBrightness(0);
  }

  bool processou = false;
  while (filaIni != filaFim) {
    processarLinha(filaLinhas[filaIni]);
    filaIni = (filaIni + 1) % FILA;
    processou = true;
  }
  if (processou && telaAcesa) desenharResumo();

  uint32_t agora = millis();
  if (conectado && !parametrosPedidos && agora - conectadoEm >= ECONOMICO_APOS_MS &&
      agora - ultimoTrafego >= ECONOMICO_SILENCIO_MS && servidor) {
    parametrosPedidos = true;
    servidor->updateConnParams(conexao, 320, 400, 4, 600);  // 400-500 ms, latência 4, 6 s
    LOGF("BLE pedido modo economico\n");
  }

  if (agora - ultimoLog >= INTERVALO_LOG_MS || ultimoLog == 0) {
    ultimoLog = agora;
    registrarMinuto();
    if (conectado) enviar("{\"t\":\"status\",\"bat\":80,\"chg\":0}\n");
  }
  delay(20);
}

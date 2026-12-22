// "Sistema" da prova de conceito: barra com o X, menu, teclado, serial e as medições.
#include <M5Cardputer.h>
#include <SD.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include "camada.h"
#ifdef COM_MPY
#include "motor.h"
#include "programas.h"
#endif

SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {
constexpr size_t LIMITE = 120 * 1024;   // o mesmo dos apps em Lua
constexpr size_t PILHA = 11 * 1024;
char g_fila[32];
uint8_t g_ini = 0, g_fim = 0;
bool g_aberto = false;
int g_pedido = -1;
bool g_sd = false;
uint32_t g_pediuX = 0;

void por(char c) { g_fila[g_fim] = c; g_fim = (g_fim + 1) % sizeof g_fila; }

void barra(const char* nome) {
    auto& t = M5Cardputer.Display;
    t.clearClipRect();
    t.setFont(&fonts::DejaVu9); t.setTextSize(1);
    t.fillRect(0, 0, 240, 15, lgfx::color888(0, 0x8E, 0xB5));
    t.setTextColor(TFT_WHITE);
    t.drawString(nome, 4, 3);
    if (g_aberto) { t.drawString("Opt+Q", 188, 3); t.drawLine(228, 4, 234, 10, TFT_WHITE); t.drawLine(234, 4, 228, 10, TFT_WHITE); }
}

void memoria(const char* quando) {
    Serial.printf("[ram] %-14s livre %6u  maior bloco %6u  menor marca %6u  pilha livre %u\n", quando,
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                  (unsigned)uxTaskGetStackHighWaterMark(nullptr));
}

void menu() {
    auto& t = M5Cardputer.Display;
    barra("Teste do MicroPython");
    t.fillRect(0, 15, 240, 120, TFT_WHITE);
    t.setTextColor(TFT_BLACK);
#ifdef COM_MPY
    int y = 18;
    for (auto& p : PROGRAMAS) { t.drawString(p.nome, 10, y); y += 13; }
#endif
}

#ifdef COM_MPY
// O programa fica no SD e é lido em pedaços de 512 bytes.
struct Arquivo { fonte_t base; File f; uint8_t buf[512]; int n = 0, i = 0; };
int lerArquivo(fonte_t* s) {
    auto* a = reinterpret_cast<Arquivo*>(s);
    if (a->i >= a->n) { a->n = a->f.read(a->buf, sizeof a->buf); a->i = 0; if (a->n <= 0) return -1; }
    return a->buf[a->i++];
}
struct Texto { fonte_t base; const char* p; };
int lerTexto(fonte_t* s) { auto* t = reinterpret_cast<Texto*>(s); return *t->p ? (uint8_t)*t->p++ : -1; }

void rodar(int i) {
    if (i < 0 || i >= (int)(sizeof PROGRAMAS / sizeof PROGRAMAS[0])) return;
    const Programa& p = PROGRAMAS[i];
    Serial.printf("\n== %s (%u bytes)\n", p.nome, (unsigned)strlen(p.fonte));
    g_aberto = true; g_ini = g_fim = 0; g_pediuX = 0;
    barra(p.nome);
    auto& t = M5Cardputer.Display;
    t.fillRect(0, JANELA_Y, 240, JANELA_A, TFT_BLACK);
    t.setClipRect(0, JANELA_Y, 240, JANELA_A);
    memoria("antes");
    fim_t fim;
    constexpr const char* TMP = "/cache/.poc_mpy.py";
    if (g_sd && (SD.exists("/cache") || SD.mkdir("/cache"))) {
        { File w = SD.open(TMP, FILE_WRITE); w.print(p.fonte); }
        Arquivo* a = new Arquivo;
        a->base.ler = lerArquivo; a->f = SD.open(TMP);
        Serial.println("lendo do SD");
        fim = motor_rodar(&a->base, LIMITE, PILHA);
        a->f.close(); delete a; SD.remove(TMP);
    } else {
        Texto x{{lerTexto}, p.fonte};
        Serial.println("lendo da flash (sem SD)");
        fim = motor_rodar(&x.base, LIMITE, PILHA);
    }
    static const char* const F[] = {"terminou", "erro", "fechado pelo X", "sem memoria"};
    Serial.printf("[fim] %s; compilar %u ms; pico em uso %u bytes; RAM tomada %u bytes", F[fim], motor_compilar_ms, motor_pico, (unsigned)motor_memoria());
    if (g_pediuX) Serial.printf("; X ate fechar %u ms", (unsigned)(millis() - g_pediuX));
    Serial.println();
    g_aberto = false;
    memoria("depois");
    menu();
}
#endif
}  // namespace

int cm_tecla() {
    if (g_ini == g_fim) return 0;
    const int c = (uint8_t)g_fila[g_ini];
    g_ini = (g_ini + 1) % sizeof g_fila;
    return c;
}
void cm_erro(const char* t) { Serial.printf("[erro do app] %s\n", t); }

void sistema_volta() {
    M5Cardputer.update();
    bool x = false;
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
        auto& k = M5Cardputer.Keyboard.keysState();
        for (char c : k.word) {
            if (k.opt && (c == 'q' || c == 'Q')) x = true;
            else if (!g_aberto && c >= '1' && c <= '9') g_pedido = c - '1';
            else if (!k.opt) por(c);
        }
        if (k.del) por(8);
        if (k.enter) por(13);
    }
    // pela serial: r<n> roda, x fecha, k<letra> aperta, m mede
    while (Serial.available()) {
        const int c = Serial.read();
        if (c == 'r') { delay(5); g_pedido = Serial.read() - '1'; }
        else if (c == 'x') x = true;
        else if (c == 'k') { delay(5); por(Serial.read()); }
        else if (c == 'm') memoria("agora");
    }
#ifdef COM_MPY
    if (x && g_aberto && !g_pediuX) { g_pediuX = millis(); motor_encerrar(); }
#endif
}

void setup() {
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);
    Serial.begin(115200);
    M5Cardputer.Display.setRotation(1);
    M5Cardputer.Speaker.setVolume(60);
#ifdef COM_SD   // cria um arquivo temporário no cartão; sem isso, o programa vem da flash
    SPI.begin(40, 39, 14, 12);
    g_sd = SD.begin(12, SPI, 25000000);
#endif
    menu();
    memoria("inicio");
}

void loop() {
    sistema_volta();
#ifdef COM_MPY
    if (g_pedido >= 0) { const int p = g_pedido; g_pedido = -1; rodar(p); }
#endif
    delay(10);
}

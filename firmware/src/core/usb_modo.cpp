#include "usb_modo.h"
#include "ota.h"
#include "pacotes.h"
#include "receptor.h"

#include <Arduino.h>
#include <HWCDC.h>
#include <USB.h>
#include <USBHID.h>
#include <USBMSC.h>
#include <esp32-hal-tinyusb.h>
#include <soc/rtc_cntl_struct.h>
#include <soc/usb_serial_jtag_struct.h>
#include <soc/usb_wrap_struct.h>
#include "../hal/hal.h"
#include "m5remote.h"

namespace usb_modo {

namespace {

volatile Modo g_modo = Modo::Normal;
volatile bool g_configurado = false;  // o computador leu a configuração deste modo
bool g_iniciado = false;              // o TinyUSB já subiu (fica parado depois do desligar)
Layout g_layout = Layout::Ingles;
volatile bool g_caps = false;         // o Caps Lock do computador
uint8_t g_botoes = 0;
uint32_t g_trocou = 0;                // millis() da última troca, com o cabo ligado

volatile bool g_ejetado = false;
volatile uint32_t g_uso = 0;
SemaphoreHandle_t g_trava = nullptr;  // o cartão está sendo lido ou gravado

// --- Teclado e mouse ----------------------------------------------------------------------

const uint8_t MAPA_HID[] = {TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(HID_REPORT_ID_KEYBOARD)),
                            TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(HID_REPORT_ID_MOUSE))};

struct Entradas : USBHIDDevice {
    USBHID hid;
    void iniciar() {
        hid.addDevice(this, sizeof(MAPA_HID));
        hid.begin();
    }
    uint16_t _onGetDescriptor(uint8_t* b) override {
        memcpy(b, MAPA_HID, sizeof(MAPA_HID));
        return sizeof(MAPA_HID);
    }
    void _onOutput(uint8_t id, const uint8_t* b, uint16_t n) override {
        if (id == HID_REPORT_ID_KEYBOARD && n) g_caps = b[0] & 2;
    }
};
Entradas* g_hid = nullptr;

bool pronto() {
    if (g_modo != Modo::Entradas) return false;
    if (tud_suspended()) tud_remote_wakeup();  // o computador está dormindo: a tecla acorda
    return conectado();
}

void mandarMouse(int8_t x, int8_t y, int8_t roda) {
    const hid_mouse_report_t r = {g_botoes, x, y, roda, 0};
    if (pronto()) g_hid->hid.SendReport(HID_REPORT_ID_MOUSE, &r, sizeof(r), 50);
}

constexpr uint8_t CTRL = 0x01, SHIFT = 0x02, ALT = 0x04, ALTGR = 0x40;

void bater(uint8_t uso, uint8_t mods) {
    if (!pronto()) return;
    hid_keyboard_report_t r = {};
    r.modifier = mods;
    r.keycode[0] = uso;
    g_hid->hid.SendReport(HID_REPORT_ID_KEYBOARD, &r, sizeof(r), 50);
    r = {};
    // Solta sempre: uma tecla presa ficaria repetindo no computador.
    for (int i = 0; i < 3 && !g_hid->hid.SendReport(HID_REPORT_ID_KEYBOARD, &r, sizeof(r), 50); i++) delay(2);
}

// Onde está cada símbolo. 'morta': a tecla espera a próxima letra (acento); com um espaço depois,
// sai o próprio símbolo.
struct Simbolo { char c; uint8_t uso, mods; bool morta; };

const Simbolo INGLES[] = {
    {'!', 0x1E, SHIFT}, {'@', 0x1F, SHIFT}, {'#', 0x20, SHIFT}, {'$', 0x21, SHIFT}, {'%', 0x22, SHIFT},
    {'^', 0x23, SHIFT}, {'&', 0x24, SHIFT}, {'*', 0x25, SHIFT}, {'(', 0x26, SHIFT}, {')', 0x27, SHIFT},
    {'-', 0x2D}, {'_', 0x2D, SHIFT}, {'=', 0x2E}, {'+', 0x2E, SHIFT}, {'[', 0x2F}, {'{', 0x2F, SHIFT},
    {']', 0x30}, {'}', 0x30, SHIFT}, {'\\', 0x31}, {'|', 0x31, SHIFT}, {';', 0x33}, {':', 0x33, SHIFT},
    {'\'', 0x34}, {'"', 0x34, SHIFT}, {'`', 0x35}, {'~', 0x35, SHIFT}, {',', 0x36}, {'<', 0x36, SHIFT},
    {'.', 0x37}, {'>', 0x37, SHIFT}, {'/', 0x38}, {'?', 0x38, SHIFT}};

// ABNT2, o teclado brasileiro.
const Simbolo PORTUGUES[] = {
    {'!', 0x1E, SHIFT}, {'@', 0x1F, SHIFT}, {'#', 0x20, SHIFT}, {'$', 0x21, SHIFT}, {'%', 0x22, SHIFT},
    {'&', 0x24, SHIFT}, {'*', 0x25, SHIFT}, {'(', 0x26, SHIFT}, {')', 0x27, SHIFT}, {'-', 0x2D},
    {'_', 0x2D, SHIFT}, {'=', 0x2E}, {'+', 0x2E, SHIFT}, {'`', 0x2F, SHIFT, true}, {'[', 0x30},
    {'{', 0x30, SHIFT}, {']', 0x31}, {'}', 0x31, SHIFT}, {'~', 0x34, 0, true}, {'^', 0x34, SHIFT, true},
    {'\'', 0x35}, {'"', 0x35, SHIFT}, {',', 0x36}, {'<', 0x36, SHIFT}, {'.', 0x37}, {'>', 0x37, SHIFT},
    {';', 0x38}, {':', 0x38, SHIFT}, {'\\', 0x64}, {'|', 0x64, SHIFT}, {'/', 0x87}, {'?', 0x87, SHIFT}};

const Simbolo ESPANHOL[] = {
    {'!', 0x1E, SHIFT}, {'|', 0x1E, ALTGR}, {'"', 0x1F, SHIFT}, {'@', 0x1F, ALTGR}, {'#', 0x20, ALTGR},
    {'$', 0x21, SHIFT}, {'~', 0x21, ALTGR, true}, {'%', 0x22, SHIFT}, {'&', 0x23, SHIFT}, {'/', 0x24, SHIFT},
    {'(', 0x25, SHIFT}, {')', 0x26, SHIFT}, {'=', 0x27, SHIFT}, {'\'', 0x2D}, {'?', 0x2D, SHIFT},
    {'`', 0x2F, 0, true}, {'^', 0x2F, SHIFT, true}, {'[', 0x2F, ALTGR}, {'+', 0x30}, {'*', 0x30, SHIFT},
    {']', 0x30, ALTGR}, {'{', 0x34, ALTGR}, {'}', 0x31, ALTGR}, {'\\', 0x35, ALTGR}, {',', 0x36},
    {';', 0x36, SHIFT}, {'.', 0x37}, {':', 0x37, SHIFT}, {'-', 0x38}, {'_', 0x38, SHIFT}, {'<', 0x64},
    {'>', 0x64, SHIFT}};

const Simbolo* simbolo(char c) {
    const auto achar = [c](const Simbolo* t, size_t n) -> const Simbolo* {
        for (size_t i = 0; i < n; i++) if (t[i].c == c) return &t[i];
        return nullptr;
    };
    switch (g_layout) {
        case Layout::Portugues: return achar(PORTUGUES, sizeof(PORTUGUES) / sizeof(Simbolo));
        case Layout::Espanhol: return achar(ESPANHOL, sizeof(ESPANHOL) / sizeof(Simbolo));
        default: return achar(INGLES, sizeof(INGLES) / sizeof(Simbolo));
    }
}

void escrever(char c, uint8_t mais) {
    if (c >= 'a' && c <= 'z') { bater(0x04 + c - 'a', (g_caps && !mais ? SHIFT : 0) | mais); return; }
    if (c >= 'A' && c <= 'Z') { bater(0x04 + c - 'A', (g_caps && !mais ? 0 : SHIFT) | mais); return; }
    if (c >= '1' && c <= '9') { bater(0x1E + c - '1', mais); return; }
    if (c == '0') { bater(0x27, mais); return; }
    if (c == ' ') { bater(0x2C, mais); return; }
    const Simbolo* s = simbolo(c);
    if (!s) return;
    bater(s->uso, s->mods | mais);
    if (s->morta && !mais) bater(0x2C, 0);
}

// --- Pendrive -----------------------------------------------------------------------------
// O computador pede blocos de até 4 KB; rodam na tarefa do TinyUSB.

int32_t lerCartao(uint32_t lba, uint32_t desloc, void* b, uint32_t n) {
    xSemaphoreTake(g_trava, portMAX_DELAY);
    const bool ok = g_modo == Modo::Pendrive && !(desloc % 512) && !(n % 512) &&
                    hal::cartaoLer(lba + desloc / 512, b, n / 512);
    g_uso = millis();
    xSemaphoreGive(g_trava);
    return ok ? (int32_t)n : -1;
}

int32_t gravarCartao(uint32_t lba, uint32_t desloc, uint8_t* b, uint32_t n) {
    xSemaphoreTake(g_trava, portMAX_DELAY);
    const bool ok = g_modo == Modo::Pendrive && !(desloc % 512) && !(n % 512) &&
                    hal::cartaoGravar(lba + desloc / 512, b, n / 512);
    g_uso = millis();
    xSemaphoreGive(g_trava);
    return ok ? (int32_t)n : -1;
}

USBMSC* g_disco = nullptr;

bool aoEjetar(uint8_t, bool ligar, bool ejetar) {
    if (ejetar && !ligar) {
        g_ejetado = true;
        g_disco->mediaPresent(false);
    }
    return true;
}

// --- A troca ------------------------------------------------------------------------------

void paraSerial() {
    USB_WRAP.otg_conf.pad_enable = 0;
    RTCCNTL.usb_conf.sw_usb_phy_sel = 0;
    RTCCNTL.usb_conf.sw_hw_usb_phy_sel = 0;
    USB_SERIAL_JTAG.conf0.phy_sel = 0;
    USB_SERIAL_JTAG.conf0.pad_pull_override = 0;
    USB_SERIAL_JTAG.conf0.dp_pullup = 1;
    USB_SERIAL_JTAG.conf0.usb_pad_enable = 1;
}

}  // namespace

void aoIniciar() {
    if (RTCCNTL.usb_conf.sw_hw_usb_phy_sel) paraSerial();
}

Modo modo() { return g_modo; }

bool receptor(bool sim) {
    if (sim) {
        if (g_modo != Modo::Normal || m5remote::usbAtivo()) return false;
        Serial.println("[usb] a porta serial vai virar a do teclado e mouse USB");
        Serial.flush();
        g_modo = Modo::Receptor;
        USB_SERIAL_JTAG.conf0.usb_pad_enable = 0;
        delay(20);
        return true;
    }
    if (g_modo != Modo::Receptor) return false;
    paraSerial();
    g_modo = Modo::Normal;
    return true;
}
void semPad() { USB_SERIAL_JTAG.conf0.usb_pad_enable = 0; }
void comPad() { paraSerial(); }

bool cabo() {
    // Na troca o cabo "sai" por um instante: por 5 s vale o que era antes.
    if (g_trocou && millis() - g_trocou < 5000) return true;
    return g_modo == Modo::Normal ? HWCDC::isPlugged() : conectado();
}
bool conectado() { return g_modo != Modo::Normal && g_configurado && tud_mounted() && !tud_suspended(); }

bool ligar(Modo m) {
    if (g_modo != Modo::Normal || m == Modo::Normal || m5remote::usbAtivo()) return false;
    if (!g_trava) g_trava = xSemaphoreCreateMutex();
    if (!g_trava) return false;
    uint32_t setores = 0;
    if (m == Modo::Pendrive) { ota::pararCopia(); pacotes::pararDownload(); }  // algo pode estar sendo gravado no cartão
    if (m == Modo::Pendrive && !(setores = hal::cartaoSoltar())) return false;

    if (!g_iniciado) {  // os dois são registrados uma vez; o computador só vê o do modo (abaixo)
        g_hid = new Entradas;
        g_hid->iniciar();
        g_disco = new USBMSC;
        g_disco->vendorID("Aurium");
        g_disco->productID("Cartao SD");
        g_disco->productRevision("1");
        g_disco->onRead(lerCartao);
        g_disco->onWrite(gravarCartao);
        g_disco->onStartStop(aoEjetar);
    }
    g_disco->begin(setores, 512);
    g_disco->mediaPresent(m == Modo::Pendrive);
    g_ejetado = g_configurado = g_caps = false;
    g_botoes = 0;
    g_uso = millis();
    Serial.printf("[usb] a porta serial vai virar %s\n", m == Modo::Entradas ? "teclado e mouse" : "pendrive");
    Serial.flush();
    g_trocou = HWCDC::isPlugged() ? millis() : 0;
    g_modo = m;
    // O computador precisa ver o cabo "sair" para esquecer a serial.
    USB_SERIAL_JTAG.conf0.usb_pad_enable = 0;
    delay(300);
    if (!g_iniciado) {
        USB.manufacturerName("Aurium");
        USB.productName("Aurium Cardputer");
        if (!USB.begin()) {
            g_modo = Modo::Normal;
            paraSerial();
            if (m == Modo::Pendrive) hal::cartaoRetomar();
            return false;
        }
        g_iniciado = true;
    } else {
        USB_WRAP.otg_conf.phy_sel = 0;
        RTCCNTL.usb_conf.sw_hw_usb_phy_sel = 1;
        RTCCNTL.usb_conf.sw_usb_phy_sel = 1;
        USB_WRAP.otg_conf.pad_enable = 1;
        delay(10);
        tud_connect();
    }
    return true;
}

void desligar() {
    if (g_modo == Modo::Normal) return;
    if (g_modo == Modo::Receptor) { receptor::soltar(); return; }
    const Modo antes = g_modo;
    g_trocou = conectado() ? millis() : 0;
    if (antes == Modo::Entradas) {  // nada fica apertado no computador
        g_botoes = 0;
        mandarMouse(0, 0, 0);
    } else {
        g_disco->mediaPresent(false);
    }
    xSemaphoreTake(g_trava, portMAX_DELAY);  // termina o bloco que está sendo gravado
    g_modo = Modo::Normal;
    xSemaphoreGive(g_trava);
    tud_disconnect();
    delay(300);
    paraSerial();
    if (antes == Modo::Pendrive) hal::cartaoRetomar();
    Serial.println("[usb] de volta a serial");
}

void religarSerial() {
    if (g_modo != Modo::Normal) return;
    Serial.flush();
    USB_SERIAL_JTAG.conf0.usb_pad_enable = 0;
    delay(300);
    paraSerial();
}

Layout layout() { return g_layout; }
void definirLayout(Layout l) { g_layout = l; }

void texto(char c) { escrever(c, 0); }

void tecla(uint8_t vk, bool ctrl, bool alt) {
    const uint8_t mods = (ctrl ? CTRL : 0) | (alt ? ALT : 0);
    switch (vk) {
        case 0x08: bater(0x2A, mods); return;  // Backspace
        case 0x09: bater(0x2B, mods); return;  // Tab
        case 0x0D: bater(0x28, mods); return;  // Enter
        case 0x1B: bater(0x29, mods); return;  // Esc
        case 0x25: bater(0x50, mods); return;  // ←
        case 0x26: bater(0x52, mods); return;  // ↑
        case 0x27: bater(0x4F, mods); return;  // →
        case 0x28: bater(0x51, mods); return;  // ↓
        default: break;
    }
    // Ctrl + letra: a tecla em si, sem o Shift da maiúscula.
    escrever(vk >= 'A' && vk <= 'Z' ? vk + 32 : (char)vk, mods);
}

void mouse(int dx, int dy) {
    while (dx || dy) {  // cada aviso ao computador leva no máximo 127 px
        const int x = constrain(dx, -127, 127), y = constrain(dy, -127, 127);
        mandarMouse(x, y, 0);
        dx -= x;
        dy -= y;
    }
}

void botao(uint8_t b, uint8_t acao) {
    const uint8_t bit = b == 1 ? 1 : b == 2 ? 2 : 4;
    const auto por = [bit](bool sim) {
        g_botoes = sim ? g_botoes | bit : g_botoes & ~bit;
        mandarMouse(0, 0, 0);
    };
    if (acao <= 1) { por(acao); return; }
    for (int i = 1; i < acao; i++) {  // 2 = clique, 3 = duplo
        por(true);
        delay(12);
        por(false);
        delay(12);
    }
}

void rolar(int8_t n) { mandarMouse(0, 0, n); }

bool ejetado() { return g_ejetado; }
uint32_t paradoHa() { return millis() - g_uso; }

}  // namespace usb_modo

// --- O que o computador vê ------------------------------------------------------------------
// Estas funções trocam as do framework (lá são "weak"), que sempre mostrariam o teclado e o disco
// juntos. Cada modo é um aparelho diferente, com o próprio número, para o Windows não misturar.
// [Antes de uma versão pública: pedir números próprios à Espressif; estes são os dos exemplos.]

extern "C" uint8_t const* tud_descriptor_device_cb(void) {
    static tusb_desc_device_t d = {sizeof(tusb_desc_device_t), TUSB_DESC_DEVICE, 0x0200, 0, 0, 0,
                                   CFG_TUD_ENDPOINT0_SIZE, 0x303A, 0, 0x0100, 1, 2, 3, 1};
    d.idProduct = usb_modo::modo() == usb_modo::Modo::Pendrive ? 0x4002 : 0x4004;
    return (uint8_t const*)&d;
}

extern "C" uint8_t const* tud_descriptor_configuration_cb(uint8_t) {
    static const uint8_t entradas[] = {
        TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUD_CONFIG_DESC_LEN + TUD_HID_INOUT_DESC_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 500),
        TUD_HID_INOUT_DESCRIPTOR(0, 0, HID_ITF_PROTOCOL_NONE, sizeof(usb_modo::MAPA_HID), 0x01, 0x81, 64, 1)};
    static const uint8_t disco[] = {
        TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN, 0, 500),
        TUD_MSC_DESCRIPTOR(0, 0, 0x01, 0x81, 64)};
    usb_modo::g_configurado = true;
    return usb_modo::modo() == usb_modo::Modo::Pendrive ? disco : entradas;
}

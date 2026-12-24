#include "receptor.h"

#include "hid_mouse.h"

#include <Arduino.h>
#include <HWCDC.h>
#include <driver/gpio.h>
#include <esp_heap_caps.h>
#include <usb/usb_host.h>
#include "../hal/teclado.h"
#include "../ui/ponteiro.h"
#include "config.h"
#include "idioma.h"
#include "registro.h"
#include "usb_modo.h"

namespace receptor {

namespace {

using teclado::Evento;
using teclado::Tecla;
using teclado::Tipo;

// --- A porta: rodando numa tarefa própria, só enquanto a pecinha está ligada ----------------------

constexpr int MAX_ENTRADAS = 4;
constexpr size_t RAM_MINIMA = 40 * 1024;
struct Entrada {
    usb_transfer_t* t = nullptr;
    uint8_t interface = 0, protocolo = 0;  // 1 teclado, 2 mouse
    bool noAr = false;                     // o pedido está com a biblioteca
    hid_mouse::Mapa mapa;                  // do mouse; se não vale, está no modo simples
};
struct Relatorio { uint8_t protocolo, tam, d[8]; };

usb_host_client_handle_t g_cliente = nullptr;
usb_device_handle_t g_disp = nullptr;
Entrada g_ent[MAX_ENTRADAS];
int g_nEnt = 0;
QueueHandle_t g_fila = nullptr;
volatile uint8_t g_novo = 0;
volatile bool g_saiu = false, g_controlePronto = false, g_parar = false, g_rodando = false;
volatile bool g_teclado = false, g_mouse = false, g_rodinha = false;
bool g_reiniciar = false;

void eventos(int ms) {
    uint32_t f;
    usb_host_lib_handle_events(0, &f);
    usb_host_client_handle_events(g_cliente, pdMS_TO_TICKS(ms));
}

void aoCliente(const usb_host_client_event_msg_t* m, void*) {
    if (m->event == USB_HOST_CLIENT_EVENT_NEW_DEV) g_novo = m->new_dev.address;
    else g_saiu = true;
}

void aoDado(usb_transfer_t* t) {
    Entrada* e = (Entrada*)t->context;
    e->noAr = false;
    if (t->status != USB_TRANSFER_STATUS_COMPLETED || g_parar) return;
    if (t->actual_num_bytes > 0) {
        Relatorio r = {e->protocolo, (uint8_t)min(t->actual_num_bytes, 8), {}};
        bool serve = true;
        if (e->mapa.vale()) {
            r.tam = 4;
            serve = hid_mouse::simples(e->mapa, t->data_buffer, t->actual_num_bytes, r.d);
        } else memcpy(r.d, t->data_buffer, r.tam);
        if (serve) xQueueSend(g_fila, &r, 0);
    }
    e->noAr = usb_host_transfer_submit(t) == ESP_OK;
}

// Um pedido de controle. Com 'tam', lê até tam bytes para 'dados' e devolve quantos vieram; -1 = falhou.
int pedir(uint8_t tipo, uint8_t pedido, uint16_t valor, uint8_t interface, uint8_t* dados = nullptr, int tam = 0) {
    const int cabe = (tam + 63) / 64 * 64;  // múltiplo do pacote, seja ele de 8 ou de 64
    usb_transfer_t* t = nullptr;
    if (usb_host_transfer_alloc(sizeof(usb_setup_packet_t) + cabe + 56, 0, &t) != ESP_OK) return -1;
    usb_setup_packet_t* s = (usb_setup_packet_t*)t->data_buffer;
    s->bmRequestType = tipo;
    s->bRequest = pedido;
    s->wValue = valor;
    s->wIndex = interface;
    s->wLength = cabe;
    t->num_bytes = sizeof(usb_setup_packet_t) + cabe;
    t->device_handle = g_disp;
    t->bEndpointAddress = 0;
    t->callback = [](usb_transfer_t*) { g_controlePronto = true; };
    g_controlePronto = false;
    if (usb_host_transfer_submit_control(g_cliente, t) != ESP_OK) { usb_host_transfer_free(t); return -1; }
    for (int i = 0; i < 100 && !g_controlePronto; i++) eventos(10);
    if (!g_controlePronto) return -1;  // sem resposta, a memória ainda é da biblioteca
    int n = -1;
    if (t->status == USB_TRANSFER_STATUS_COMPLETED) {
        n = constrain(t->actual_num_bytes - (int)sizeof(usb_setup_packet_t), 0, tam);
        if (dados) memcpy(dados, t->data_buffer + sizeof(usb_setup_packet_t), n);
    }
    usb_host_transfer_free(t);
    return n;
}

// O teclado fica no modo simples, igual em todos (SET_PROTOCOL 0). Nele, a maioria dos mouses não
// manda a rodinha: o mouse fica no modo completo, se o descritor dele der para ler.
void escolherModo(Entrada& e, int tamDescritor) {
    if (e.protocolo == 2 && tamDescritor > 0 && tamDescritor <= 1024) {
        if (uint8_t* d = (uint8_t*)malloc(tamDescritor)) {
            const int n = pedir(0x81, 0x06, 0x2200, e.interface, d, tamDescritor);
            if (n > 0) e.mapa = hid_mouse::ler(d, n);
            free(d);
        }
        g_rodinha = e.mapa.vale() && e.mapa.roda.bits;
        if (e.mapa.vale()) { pedir(0x21, 0x0B, 1, e.interface); return; }
    }
    pedir(0x21, 0x0B, 0, e.interface);
}

void abrir(uint8_t endereco) {
    if (usb_host_device_open(g_cliente, endereco, &g_disp) != ESP_OK) { g_disp = nullptr; return; }
    const usb_config_desc_t* cd = nullptr;
    if (usb_host_get_active_config_descriptor(g_disp, &cd) != ESP_OK) return;
    int interface = -1, protocolo = 0, tamDescritor = 0;
    for (int i = 0; i + 1 < cd->wTotalLength && cd->val[i]; i += cd->val[i]) {
        const uint8_t* d = cd->val + i;
        if (d[1] == 4) {  // interface: só teclado (1) e mouse (2) do modo simples
            interface = d[3] == 0 && d[5] == 3 && d[6] == 1 && (d[7] == 1 || d[7] == 2) ? d[2] : -1;
            protocolo = d[7];
            tamDescritor = 0;
        } else if (d[1] == 0x21 && d[0] >= 9 && d[6] == 0x22) {
            tamDescritor = d[7] | d[8] << 8;
        } else if (d[1] == 5 && interface >= 0 && (d[2] & 0x80) && (d[3] & 3) == 3 && g_nEnt < MAX_ENTRADAS) {
            const int mps = (d[4] | d[5] << 8) & 0x7FF;
            Entrada& e = g_ent[g_nEnt];
            if (usb_host_interface_claim(g_cliente, g_disp, interface, 0) == ESP_OK) {
                e.interface = interface;
                e.protocolo = protocolo;
                e.t = nullptr;
                g_nEnt++;
                e.mapa = hid_mouse::Mapa();
                escolherModo(e, tamDescritor);
                if (usb_host_transfer_alloc(mps, 0, &e.t) == ESP_OK) {
                    e.t->device_handle = g_disp;
                    e.t->bEndpointAddress = d[2];
                    e.t->num_bytes = mps;
                    e.t->callback = aoDado;
                    e.t->context = &e;
                    e.noAr = usb_host_transfer_submit(e.t) == ESP_OK;
                    (protocolo == 1 ? g_teclado : g_mouse) = true;
                }
            }
            interface = -1;
        }
    }
}

void fechar() {
    for (int i = 0; i < g_nEnt; i++)
        if (g_ent[i].t && g_ent[i].noAr) {
            usb_host_endpoint_halt(g_disp, g_ent[i].t->bEndpointAddress);
            usb_host_endpoint_flush(g_disp, g_ent[i].t->bEndpointAddress);
        }
    for (int k = 0; k < 20; k++) {
        bool algum = false;
        for (int i = 0; i < g_nEnt; i++) algum |= g_ent[i].noAr;
        if (!algum) break;
        eventos(10);
    }
    for (int i = 0; i < g_nEnt; i++) {
        usb_host_interface_release(g_cliente, g_disp, g_ent[i].interface);
        if (g_ent[i].t && !g_ent[i].noAr) usb_host_transfer_free(g_ent[i].t);
        g_ent[i] = Entrada();
    }
    g_nEnt = 0;
    if (g_disp) usb_host_device_close(g_cliente, g_disp);
    g_disp = nullptr;
}

void tarefa(void*) {
    usb_host_config_t h = {};
    h.intr_flags = ESP_INTR_FLAG_LEVEL1;
    esp_err_t erro = usb_host_install(&h);
    if (!erro) {
        usb_host_client_config_t c = {};
        c.max_num_event_msg = 5;
        c.async.client_event_callback = aoCliente;
        erro = usb_host_client_register(&c, &g_cliente);
        const uint32_t t0 = millis();
        while (!erro && !g_parar && !g_saiu) {
            eventos(10);
            if (g_novo && !g_disp) { const uint8_t e = g_novo; g_novo = 0; abrir(e); }
            if (!g_nEnt && millis() - t0 > 6000) break;  // não é um teclado nem um mouse
        }
        g_teclado = g_mouse = false;
        if (g_cliente) {
            fechar();
            usb_host_client_deregister(g_cliente);
            g_cliente = nullptr;
        }
        // A biblioteca só sai depois de soltar tudo.
        uint32_t f = 0;
        if (usb_host_device_free_all() == ESP_ERR_NOT_FINISHED)
            for (int i = 0; i < 50 && !(f & USB_HOST_LIB_EVENT_FLAGS_ALL_FREE); i++) usb_host_lib_handle_events(pdMS_TO_TICKS(10), &f);
        if (usb_host_uninstall() != ESP_OK) g_reiniciar = true;
    } else {
        g_reiniciar = true;  // o USB já foi usado como teclado ou pendrive desde que ligou
    }
    usb_modo::receptor(false);
    g_rodando = false;
    vTaskDelete(nullptr);
}

// Uma das linhas do USB está puxada para cima por um teclado ou mouse? Um computador e um cabo solto
// deixam as duas em baixo; um carregador, as duas iguais. A serial sai por menos de 1 ms.
bool alguemNaPorta() {
    usb_modo::semPad();
    constexpr gpio_num_t DM = GPIO_NUM_19, DP = GPIO_NUM_20;
    gpio_config_t c = {};
    c.pin_bit_mask = 1ULL << DM | 1ULL << DP;
    c.mode = GPIO_MODE_INPUT;
    c.pull_down_en = GPIO_PULLDOWN_ENABLE;
    gpio_config(&c);
    int sim = 0;
    for (int i = 0; i < 4; i++) {
        delayMicroseconds(150);
        sim += gpio_get_level(DM) != gpio_get_level(DP);
    }
    c.mode = GPIO_MODE_DISABLE;
    c.pull_down_en = GPIO_PULLDOWN_DISABLE;
    gpio_config(&c);
    usb_modo::comPad();
    return sim == 4;
}

void procurar() {
    static uint32_t ultima = 0, comCabo = 0;
    static int vistas = 0;
    static bool rodava = false;
    const uint32_t agora = millis();
    if (rodava && !g_rodando) {  // acabou de sair
        rodava = false;
        ultima = agora + 1500;
        registro::evento("O teclado e o mouse USB saíram");
        teclado::soltarRemotas();
        teclado::soltarExternas();
        ponteiro::sumir();
    }
    static bool dito = false;
    if (!g_mouse) dito = false;
    else if (!dito) {
        dito = true;
        registro::evento(g_rodinha ? "Mouse USB pronto, com a rodinha" : "Mouse USB pronto, no modo simples");
    }
    if (g_rodando || g_reiniciar) return;
    if (HWCDC::isPlugged() || usb_modo::modo() != usb_modo::Modo::Normal) { comCabo = agora; vistas = 0; return; }
    if (!config::aparelho().receptorUsb || agora < 6000 || agora - comCabo < 3000 || (int32_t)(agora - ultima) < (vistas ? 100 : 1500)) return;
    ultima = agora;
    if (!alguemNaPorta()) { vistas = 0; return; }
    if (++vistas < 2) return;
    vistas = 0;
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < RAM_MINIMA) return;
    if (!g_fila) g_fila = xQueueCreate(32, sizeof(Relatorio));
    if (!g_fila || !usb_modo::receptor(true)) return;
    g_novo = 0;
    g_saiu = g_parar = false;
    g_rodando = rodava = true;
    if (xTaskCreatePinnedToCore(tarefa, "receptor", 5120, nullptr, 4, nullptr, 0) != pdPASS) {
        g_rodando = rodava = false;
        usb_modo::receptor(false);
        return;
    }
    registro::evento("Teclado ou mouse USB na porta");
}

// --- O teclado ------------------------------------------------------------------------------------
// O receptor manda a posição da tecla; o que está impresso nela depende do idioma. Cada linha: a
// posição (HID) e o caractere sozinho, com o Shift e com o AltGr. Os acentos (´ ` ~ ^ ¨) que esperam a
// próxima letra vêm somados a MORTA.

constexpr uint16_t MORTA = 0x8000;
struct Pos { uint8_t uso; uint16_t c, shift, altgr; };

const Pos INGLES[] = {
    {0x1E, '1', '!'}, {0x1F, '2', '@'}, {0x20, '3', '#'}, {0x21, '4', '$'}, {0x22, '5', '%'}, {0x23, '6', '^'},
    {0x24, '7', '&'}, {0x25, '8', '*'}, {0x26, '9', '('}, {0x27, '0', ')'}, {0x2D, '-', '_'}, {0x2E, '=', '+'},
    {0x2F, '[', '{'}, {0x30, ']', '}'}, {0x31, '\\', '|'}, {0x32, '\\', '|'}, {0x33, ';', ':'}, {0x34, '\'', '"'},
    {0x35, '`', '~'}, {0x36, ',', '<'}, {0x37, '.', '>'}, {0x38, '/', '?'}, {0x64, '\\', '|'}};

const Pos ABNT2[] = {
    {0x1E, '1', '!', 0xB9}, {0x1F, '2', '@', 0xB2}, {0x20, '3', '#', 0xB3}, {0x21, '4', '$', 0xA3},
    {0x22, '5', '%', 0xA2}, {0x23, '6', MORTA | 0xA8, 0xAC}, {0x24, '7', '&'}, {0x25, '8', '*'}, {0x26, '9', '('},
    {0x27, '0', ')'}, {0x2D, '-', '_'}, {0x2E, '=', '+', 0xA7}, {0x2F, MORTA | 0xB4, MORTA | '`'},
    {0x30, '[', '{', 0xAA}, {0x31, ']', '}', 0xBA}, {0x32, ']', '}', 0xBA}, {0x33, 0xE7, 0xC7},
    {0x34, MORTA | '~', MORTA | '^'}, {0x35, '\'', '"'}, {0x36, ',', '<'}, {0x37, '.', '>'}, {0x38, ';', ':'},
    {0x64, '\\', '|'}, {0x87, '/', '?', 0xB0}, {0x14, 'q', 'Q', '/'}, {0x1A, 'w', 'W', '?'}};

const Pos ESPANHOL[] = {
    {0x1E, '1', '!', '|'}, {0x1F, '2', '"', '@'}, {0x20, '3', 0xB7, '#'}, {0x21, '4', '$', MORTA | '~'},
    {0x22, '5', '%'}, {0x23, '6', '&', 0xAC}, {0x24, '7', '/'}, {0x25, '8', '('}, {0x26, '9', ')'}, {0x27, '0', '='},
    {0x2D, '\'', '?'}, {0x2E, 0xA1, 0xBF}, {0x2F, MORTA | '`', MORTA | '^', '['}, {0x30, '+', '*', ']'},
    {0x31, 0xE7, 0xC7, '}'}, {0x32, 0xE7, 0xC7, '}'}, {0x33, 0xF1, 0xD1}, {0x34, MORTA | 0xB4, MORTA | 0xA8, '{'},
    {0x35, 0xBA, 0xAA, '\\'}, {0x36, ',', ';'}, {0x37, '.', ':'}, {0x38, '-', '_'}, {0x64, '<', '>'}};

// Acento + letra → a letra acentuada (Latin-1), ou 0.
uint16_t juntar(uint16_t acento, uint16_t letra) {
    static const struct { uint16_t acento; const char* letras; uint8_t com[13]; } T[] = {
        {0xB4, "aeiouyAEIOUY", {0xE1, 0xE9, 0xED, 0xF3, 0xFA, 0xFD, 0xC1, 0xC9, 0xCD, 0xD3, 0xDA, 0xDD}},
        {'`', "aeiouAEIOU", {0xE0, 0xE8, 0xEC, 0xF2, 0xF9, 0xC0, 0xC8, 0xCC, 0xD2, 0xD9}},
        {'^', "aeiouAEIOU", {0xE2, 0xEA, 0xEE, 0xF4, 0xFB, 0xC2, 0xCA, 0xCE, 0xD4, 0xDB}},
        {'~', "anoANO", {0xE3, 0xF1, 0xF5, 0xC3, 0xD1, 0xD5}},
        {0xA8, "aeiouyAEIOU", {0xE4, 0xEB, 0xEF, 0xF6, 0xFC, 0xFF, 0xC4, 0xCB, 0xCF, 0xD6, 0xDC}}};
    for (const auto& t : T)
        if (t.acento == acento && letra < 0x80 && letra)
            if (const char* p = strchr(t.letras, (char)letra)) return t.com[p - t.letras];
    return 0;
}

uint8_t g_antes[8] = {};       // o último relatório do teclado
uint8_t g_novas[6];            // as teclas que ele trouxe, para depois()
int g_nNovas = 0;
uint16_t g_acento = 0;
uint8_t g_repetir = 0;
uint32_t g_repetirEm = 0;

constexpr uint8_t CTRL = 0x11, SHIFT = 0x22, ALT = 0x04, ALTGR = 0x40, WIN = 0x88;

void mandar(Tipo tipo, Tecla t, uint16_t c = 0, bool repeticao = false) {
    const uint8_t m = g_antes[0];
    Evento ev;
    ev.tipo = tipo;
    ev.tecla = t;
    if (c < 0x80) ev.c = (char)c;
    else { ev.c = (char)(0xC0 | c >> 6); ev.c2 = (char)(0x80 | (c & 0x3F)); }
    ev.shift = m & SHIFT;
    ev.ctrl = m & CTRL;
    ev.alt = m & ALT;
    // As setas e o Esc deste teclado são teclas de verdade: valem como as do Fn.
    ev.fn = t != Tecla::Caractere && t != Tecla::Espaco;
    ev.repeticao = repeticao;
    teclado::injetar(ev);
}

uint16_t caractere(uint8_t uso) {
    const uint8_t m = g_antes[0];
    const bool shift = m & SHIFT, altgr = m & ALTGR;
    const int i = idiomaDoTeclado();
    const Pos* t = i == 1 ? ABNT2 : i == 3 ? ESPANHOL : INGLES;
    const int n = i == 1 ? sizeof(ABNT2) / sizeof(Pos) : i == 3 ? sizeof(ESPANHOL) / sizeof(Pos) : sizeof(INGLES) / sizeof(Pos);
    for (int k = 0; k < n; k++) {
        if (t[k].uso != uso) continue;
        if (altgr) return t[k].altgr;
        uint16_t c = shift ? t[k].shift : t[k].c;
        if (teclado::capsLock()) {  // o Ç, o Ñ, o Q e o W também seguem o Caps Lock
            if (c >= 0xE0 && c <= 0xFE) c -= 0x20;
            else if (c >= 0xC0 && c <= 0xDE) c += 0x20;
            else if (c == 'q' || c == 'w') c -= 32;
            else if (c == 'Q' || c == 'W') c += 32;
        }
        return c;
    }
    if (uso >= 0x04 && uso <= 0x1D) return (shift != teclado::capsLock() ? 'A' : 'a') + uso - 0x04;
    // O bloco de números, sempre como números.
    static const char NUM[] = "/*-+\n1234567890.";
    if (uso >= 0x54 && uso <= 0x63 && uso != 0x58) return uso == 0x63 && i != 2 ? ',' : NUM[uso - 0x54];
    if (uso == 0x85) return '.';
    return 0;
}

bool ehEnter(uint8_t u) { return u == 0x28 || u == 0x58; }

Tecla especial(uint8_t u) {
    switch (u) {
        case 0x29: return Tecla::Esc;
        case 0x2A: case 0x4C: return Tecla::Del;
        case 0x2B: return Tecla::Tab;
        case 0x4F: return Tecla::Direita;
        case 0x50: return Tecla::Esquerda;
        case 0x51: return Tecla::Baixo;
        case 0x52: return Tecla::Cima;
        default: return Tecla::Nenhuma;
    }
}

void apertou(uint8_t u, bool repeticao) {
    const bool win = g_antes[0] & WIN;
    if (u == 0x39) { teclado::alternarCaps(); return; }
    if (u == 0x3A) { mandar(Tipo::Atalho, Tecla::Caractere, 'i'); return; }  // F1: a ajuda
    if (u == 0x46) { mandar(Tipo::Atalho, Tecla::Espaco); return; }          // Print Screen
    if (u == 0x65) { mandar(Tipo::MenuOpcoes, Tecla::Enter); return; }       // a tecla do menu
    if (const Tecla e = especial(u); e != Tecla::Nenhuma) {
        g_acento = 0;
        // Win + ↓ e Win + ← fazem o que o Opt faz com . e , no aparelho.
        if (win && (e == Tecla::Baixo || e == Tecla::Esquerda)) mandar(Tipo::Atalho, e, e == Tecla::Baixo ? '.' : ',');
        else mandar(win ? Tipo::Atalho : Tipo::Tecla, e, 0, repeticao);
        return;
    }
    if (win) {
        uint16_t c = u == 0x2C ? ' ' : caractere(u);
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c && c < 0x80) mandar(Tipo::Atalho, c == ' ' ? Tecla::Espaco : Tecla::Caractere, c);
        return;
    }
    uint16_t c = u == 0x2C ? ' ' : caractere(u);
    if (!c) return;
    if (c & MORTA) {
        const uint16_t novo = c & ~MORTA;
        if (g_acento) mandar(Tipo::Tecla, Tecla::Caractere, g_acento);  // dois seguidos: sai o acento
        g_acento = g_acento == novo ? 0 : novo;
        return;
    }
    if (g_acento) {
        const uint16_t junto = juntar(g_acento, c), acento = g_acento;
        g_acento = 0;
        if (junto) c = junto;
        else {
            mandar(Tipo::Tecla, Tecla::Caractere, acento);
            if (c == ' ') return;  // acento e espaço: só o acento
        }
    }
    mandar(Tipo::Tecla, c == ' ' ? Tecla::Espaco : Tecla::Caractere, c, repeticao);
}

// Para os jogos, que perguntam pela tecla do aparelho (teclado::apertada).
void naMatriz(uint8_t u, bool sim) {
    int x, y;
    char c = 0;
    switch (u) {
        case 0x52: c = ';'; break;
        case 0x51: c = '.'; break;
        case 0x50: c = ','; break;
        case 0x4F: c = '/'; break;
        case 0x29: c = '`'; break;
        case 0x2C: teclado::externa(13, 3, sim); return;
        case 0x2A: case 0x4C: teclado::externa(13, 0, sim); return;
        case 0x2B: teclado::externa(0, 1, sim); return;
        default:
            if (u >= 0x04 && u <= 0x1D) c = 'a' + u - 0x04;
            else if (u >= 0x1E && u <= 0x27) c = "1234567890"[u - 0x1E];
    }
    if (c && teclado::posicaoDe(c, x, y)) teclado::externa(x, y, sim);
}

void lerTeclado(const uint8_t* d) {
    if (d[2] == 1) return;  // teclas demais ao mesmo tempo: o teclado não sabe quais
    const uint8_t mudou = g_antes[0] ^ d[0];
    auto mod = [&](uint8_t bits, int x, int y) {
        if (mudou & bits) teclado::remota(x, y, d[0] & bits);
    };
    mod(CTRL, 0, 3);
    mod(SHIFT, 1, 2);
    mod(ALT, 2, 3);
    mod(WIN, 1, 3);
    auto tem = [](const uint8_t* r, uint8_t u) { return memchr(r + 2, u, 6) != nullptr; };
    for (int i = 2; i < 8; i++) {
        const uint8_t saiu = g_antes[i], entrou = d[i];
        if (saiu > 3 && !tem(d, saiu)) {
            if (ehEnter(saiu)) teclado::remota(13, 2, false);
            naMatriz(saiu, false);
            if (g_repetir == saiu) g_repetir = 0;
        }
        if (entrou > 3 && !tem(g_antes, entrou)) {
            naMatriz(entrou, true);
            if (ehEnter(entrou)) teclado::remota(13, 2, true);
            else if (g_nNovas < 6) g_novas[g_nNovas++] = entrou;
        }
    }
    memcpy(g_antes, d, 8);
    teclado::marcarAtividade();
    ponteiro::teclou();
}

void tratar(const Relatorio& r) {
    if (r.protocolo == 1 && r.tam >= 8) lerTeclado(r.d);
    else if (r.protocolo == 2 && r.tam >= 3)
        ponteiro::mover((int8_t)r.d[1], (int8_t)r.d[2], r.tam >= 4 ? (int8_t)r.d[3] : 0, r.d[0]);
}

}  // namespace

Estado estado() {
    if (g_teclado || g_mouse) return Estado::Pronto;
    if (g_rodando) return Estado::Ligando;
    if (g_reiniciar) return Estado::Reiniciar;
    return config::aparelho().receptorUsb ? Estado::Procurando : Estado::Desligado;
}
bool temTeclado() { return g_teclado; }
bool temMouse() { return g_mouse; }

int idiomaDoTeclado() {
    if (const int t = config::conta().tecladoUsb) return t;
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return 1;
        case idioma::Lingua::Es: return 3;
        default: return 2;
    }
}

void antes() {
    procurar();
    if (!g_fila) return;
    Relatorio r;
    // Uma tecla por volta: apertar e soltar no mesmo instante não se perde.
    while (!g_nNovas && xQueueReceive(g_fila, &r, 0) == pdTRUE) tratar(r);
}

void depois() {
    for (int i = 0; i < g_nNovas; i++) {
        apertou(g_novas[i], false);
        if (especial(g_novas[i]) != Tecla::Nenhuma || g_novas[i] == 0x2C || caractere(g_novas[i])) {
            g_repetir = g_novas[i];
            g_repetirEm = millis() + 400;
        }
    }
    g_nNovas = 0;
    if (g_repetir && (int32_t)(millis() - g_repetirEm) >= 0) {
        g_repetirEm = millis() + 80;
        teclado::marcarAtividade();
        if (!(g_antes[0] & WIN) && !(caractere(g_repetir) & MORTA)) apertou(g_repetir, true);
    }
}

void soltar() {
    g_parar = true;
    for (int i = 0; i < 200 && g_rodando; i++) delay(10);
}

void simular(uint8_t protocolo, const uint8_t* d, int n) {
    if (!g_fila) g_fila = xQueueCreate(32, sizeof(Relatorio));
    Relatorio r = {protocolo, (uint8_t)min(n, 8), {}};
    memcpy(r.d, d, r.tam);
    if (g_fila) xQueueSend(g_fila, &r, 0);
}

}  // namespace receptor

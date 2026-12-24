// Teste do receptor de teclado e mouse na porta USB. Até o Enter a porta continua sendo a serial
// (para gravar pelo cabo); depois ela vira a do lado que manda (host), até desligar pela chave.
#include <M5Cardputer.h>
#include <usb/usb_host.h>
#include "../../../firmware/src/recursos/gerado/fonte_roboto_14.cpp"

namespace {
constexpr uint32_t FUNDO = 0xF7F7F7u, TEXTO = 0x333333u, AZUL = 0x379DF1u, VERDE = 0x1E8E3Eu, VERMELHO = 0xBA0000u;
constexpr int MAX_ENTRADAS = 4;

struct Entrada {
    usb_transfer_t* t = nullptr;
    uint8_t interface = 0, protocolo = 0;  // 1 teclado, 2 mouse
};
struct Evento { uint8_t protocolo, tam, d[8]; };

usb_host_client_handle_t g_cliente = nullptr;
usb_device_handle_t g_disp = nullptr;
Entrada g_ent[MAX_ENTRADAS];
volatile int g_nEnt = 0;
QueueHandle_t g_fila;
volatile uint8_t g_novo = 0;
volatile bool g_saiu = false, g_controlePronto = false;
volatile int g_erro = 0;
char g_quem[32] = "";
int g_mx = 120, g_my = 105;
bool g_teclado = false, g_mouse = false;

void linha(int y, const char* s, uint32_t cor = TEXTO) {
    auto& t = M5Cardputer.Display;
    t.fillRect(0, y, 240, 17, FUNDO);
    t.setTextColor(cor, FUNDO);
    t.drawString(s, 8, y);
}

void aoCliente(const usb_host_client_event_msg_t* m, void*) {
    if (m->event == USB_HOST_CLIENT_EVENT_NEW_DEV) g_novo = m->new_dev.address;
    else g_saiu = true;
}

void aoDado(usb_transfer_t* t) {
    const Entrada* e = (const Entrada*)t->context;
    if (t->status == USB_TRANSFER_STATUS_COMPLETED && t->actual_num_bytes > 0) {
        Evento ev = {e->protocolo, (uint8_t)min(t->actual_num_bytes, 8), {}};
        memcpy(ev.d, t->data_buffer, ev.tam);
        xQueueSend(g_fila, &ev, 0);
    }
    if (t->status == USB_TRANSFER_STATUS_COMPLETED) usb_host_transfer_submit(t);
}

// Pedido de classe HID sem dados: 0x0B = SET_PROTOCOL (0 = o simples, igual em todo teclado e mouse).
void pedido(uint8_t req, uint16_t valor, uint8_t interface) {
    usb_transfer_t* t = nullptr;
    if (usb_host_transfer_alloc(64, 0, &t) != ESP_OK) return;
    usb_setup_packet_t* s = (usb_setup_packet_t*)t->data_buffer;
    s->bmRequestType = 0x21;
    s->bRequest = req;
    s->wValue = valor;
    s->wIndex = interface;
    s->wLength = 0;
    t->num_bytes = sizeof(usb_setup_packet_t);
    t->device_handle = g_disp;
    t->bEndpointAddress = 0;
    t->callback = [](usb_transfer_t*) { g_controlePronto = true; };
    g_controlePronto = false;
    if (usb_host_transfer_submit_control(g_cliente, t) != ESP_OK) { usb_host_transfer_free(t); return; }
    for (int i = 0; i < 100 && !g_controlePronto; i++) usb_host_client_handle_events(g_cliente, pdMS_TO_TICKS(10));
    if (g_controlePronto) usb_host_transfer_free(t);  // sem resposta, fica: ainda é da biblioteca
}

void abrirDispositivo(uint8_t endereco) {
    g_nEnt = 0;
    g_erro = usb_host_device_open(g_cliente, endereco, &g_disp);
    if (g_erro) return;
    const usb_device_desc_t* dd = nullptr;
    const usb_config_desc_t* cd = nullptr;
    if (usb_host_get_device_descriptor(g_disp, &dd) == ESP_OK) snprintf(g_quem, sizeof(g_quem), "%04X:%04X", dd->idVendor, dd->idProduct);
    if ((g_erro = usb_host_get_active_config_descriptor(g_disp, &cd))) return;
    int interface = -1, protocolo = 0;
    for (int i = 0; i + 1 < cd->wTotalLength && cd->val[i];) {
        const uint8_t* d = cd->val + i;
        if (d[1] == 4) {  // interface: só as de teclado (1) e mouse (2) do modo simples
            interface = d[3] == 0 && d[5] == 3 && d[6] == 1 ? d[2] : -1;
            protocolo = d[7];
        } else if (d[1] == 5 && interface >= 0 && (d[2] & 0x80) && (d[3] & 3) == 3 && g_nEnt < MAX_ENTRADAS) {
            const int mps = (d[4] | d[5] << 8) & 0x7FF;
            Entrada& e = g_ent[g_nEnt];
            e.interface = interface;
            e.protocolo = protocolo;
            g_erro = usb_host_interface_claim(g_cliente, g_disp, interface, 0);
            if (!g_erro) {
                pedido(0x0B, 0, interface);
                g_erro = usb_host_transfer_alloc(mps, 0, &e.t);
            }
            if (!g_erro) {
                e.t->device_handle = g_disp;
                e.t->bEndpointAddress = d[2];
                e.t->num_bytes = mps;
                e.t->callback = aoDado;
                e.t->context = &e;
                g_erro = usb_host_transfer_submit(e.t);
                g_nEnt = g_nEnt + 1;
            }
            interface = -1;
        }
        i += d[0];
    }
}

void tarefaBiblioteca(void*) {
    for (;;) { uint32_t f; usb_host_lib_handle_events(portMAX_DELAY, &f); }
}
void tarefaCliente(void*) {
    for (;;) {
        usb_host_client_handle_events(g_cliente, pdMS_TO_TICKS(50));
        if (g_novo && !g_disp) { const uint8_t e = g_novo; g_novo = 0; abrirDispositivo(e); }
    }
}

// O que está impresso num teclado ABNT2, pela posição da tecla.
const char* nomeAbnt2(uint8_t k) {
    static char l[2] = "";
    if (k >= 0x04 && k <= 0x1D) { l[0] = 'A' + k - 4; return l; }
    if (k >= 0x1E && k <= 0x27) { l[0] = k == 0x27 ? '0' : '1' + k - 0x1E; return l; }
    switch (k) {
        case 0x28: return "Enter"; case 0x29: return "Esc"; case 0x2A: return "Backspace"; case 0x2B: return "Tab";
        case 0x2C: return "Espaço"; case 0x2D: return "-"; case 0x2E: return "="; case 0x2F: return "´ (acento)";
        case 0x30: return "["; case 0x31: case 0x32: return "]"; case 0x33: return "Ç"; case 0x34: return "~ (til)";
        case 0x35: return "' (aspas)"; case 0x36: return ","; case 0x37: return "."; case 0x38: return ";";
        case 0x64: return "\\"; case 0x87: return "/"; case 0x39: return "Caps Lock"; case 0x4C: return "Del";
        case 0x4F: return "Direita"; case 0x50: return "Esquerda"; case 0x51: return "Baixo"; case 0x52: return "Cima";
        default: return "outra";
    }
}

void seta(bool mostrar) {
    const uint32_t c = mostrar ? TEXTO : FUNDO;
    auto& t = M5Cardputer.Display;
    t.fillTriangle(g_mx, g_my, g_mx, g_my + 11, g_mx + 8, g_my + 8, c);
}

void tratar(const Evento& ev) {
    char s[64];
    // Os bytes crus: se a pecinha não seguir o modo simples, a foto da tela já mostra.
    int n = snprintf(s, sizeof(s), "%s  %d:", g_quem, ev.protocolo);
    for (int i = 0; i < ev.tam && i < 6; i++) n += snprintf(s + n, sizeof(s) - n, " %02X", ev.d[i]);
    linha(26, s);
    if (ev.protocolo == 1) {
        g_teclado = true;
        if (ev.tam >= 3 && (ev.d[2] || ev.d[0])) {
            snprintf(s, sizeof(s), "Tecla: %s%s%s%s%s  (%02X)", ev.d[0] & 0x11 ? "Ctrl " : "", ev.d[0] & 0x22 ? "Shift " : "",
                     ev.d[0] & 0x44 ? "Alt " : "", ev.d[0] & 0x88 ? "Windows " : "", ev.d[2] ? nomeAbnt2(ev.d[2]) : "", ev.d[2]);
            linha(46, s, VERDE);
        }
    } else if (ev.protocolo == 2 && ev.tam >= 3) {
        g_mouse = true;
        seta(false);
        g_mx = constrain(g_mx + (int8_t)ev.d[1], 0, 231);
        g_my = constrain(g_my + (int8_t)ev.d[2], 84, 123);
        seta(true);
        static uint8_t antes = 0;
        static int8_t roda = 0;
        const int8_t r = ev.tam >= 4 ? (int8_t)ev.d[3] : 0;
        if (ev.d[0] != antes || r != roda || !antes) {
            snprintf(s, sizeof(s), "Mouse: %s%s%s%s", ev.d[0] & 1 ? "esquerdo " : "", ev.d[0] & 2 ? "direito " : "",
                     ev.d[0] & 4 ? "meio " : "", r > 0 ? "roda cima" : r < 0 ? "roda baixo" : ev.d[0] ? "" : "movendo");
            linha(64, s, VERDE);
        }
        antes = ev.d[0];
        roda = r;
    }
}
}  // namespace

void setup() {
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);
    auto& t = M5Cardputer.Display;
    t.setRotation(1);
    t.setBrightness(150);
    t.loadFont(fonte_roboto_14);
    t.fillScreen(FUNDO);
    linha(6, "Teste do teclado e mouse USB", AZUL);
    linha(32, "1. Tire o cabo do computador.");
    linha(52, "2. Ligue o adaptador com a pecinha.");
    linha(72, "3. Aperte Enter neste aparelho.");
    linha(110, "Para recomeçar: desligue e ligue.");
    for (;;) {
        M5Cardputer.update();
        if (M5Cardputer.Keyboard.isPressed() && M5Cardputer.Keyboard.keysState().enter) break;
        delay(10);
    }
    t.fillScreen(FUNDO);
    linha(6, "Teste do teclado e mouse USB", AZUL);
    linha(26, "Procurando a pecinha…");
    Serial.end();
    g_fila = xQueueCreate(32, sizeof(Evento));
    usb_host_config_t h = {};
    h.intr_flags = ESP_INTR_FLAG_LEVEL1;
    g_erro = usb_host_install(&h);
    if (!g_erro) {
        xTaskCreatePinnedToCore(tarefaBiblioteca, "usb", 4096, nullptr, 5, nullptr, 0);
        usb_host_client_config_t c = {};
        c.max_num_event_msg = 5;
        c.async.client_event_callback = aoCliente;
        g_erro = usb_host_client_register(&c, &g_cliente);
    }
    if (g_erro) {
        char s[48];
        snprintf(s, sizeof(s), "Erro ao ligar o USB: %s", esp_err_to_name(g_erro));
        linha(26, s, VERMELHO);
        for (;;) delay(1000);
    }
    xTaskCreatePinnedToCore(tarefaCliente, "cliente", 6144, nullptr, 4, nullptr, 0);
}

void loop() {
    static int estado = 0;  // 0 procurando, 1 nada apareceu, 2 achou, 3 saiu
    static const uint32_t inicio = millis();
    static uint32_t visto = 0;
    static bool avisou = false;
    char s[64];
    if (estado < 2 && g_quem[0]) {
        if (!visto) visto = millis();
        if (millis() - visto > 1500) {  // as interfaces já foram abertas
            snprintf(s, sizeof(s), g_nEnt ? "Achei! %s (%d entradas)" : "Ligou, mas não entendi: %s", g_quem, g_nEnt);
            linha(26, s, g_nEnt ? VERDE : VERMELHO);
            if (g_erro) { snprintf(s, sizeof(s), "Erro: %s", esp_err_to_name(g_erro)); linha(46, s, VERMELHO); }
            else if (g_nEnt) { linha(46, "Aperte teclas, também o Ç."); linha(64, "Mexa o mouse."); }
            estado = 2;
        }
    } else if (!estado && millis() - inicio > 12000) {
        linha(26, "Nada apareceu na porta.", VERMELHO);
        linha(46, "Tire e ponha a pecinha de novo.");
        estado = 1;
    }
    if (g_saiu && estado != 3) { linha(26, "A pecinha saiu. Desligue e ligue.", VERMELHO); estado = 3; }
    Evento ev;
    while (xQueueReceive(g_fila, &ev, 0) == pdTRUE) if (estado == 2) tratar(ev);
    if (g_teclado && g_mouse && !avisou) { avisou = true; linha(6, "Teclado e mouse funcionando!", VERDE); }
    delay(5);
}

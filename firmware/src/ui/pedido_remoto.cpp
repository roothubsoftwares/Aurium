#include "pedido_remoto.h"

#include <Arduino.h>
#include <SD.h>
#include "../core/idioma.h"
#include "../core/m5remote.h"
#include "../hal/hal.h"
#include "popup.h"

namespace pedido_remoto {

namespace {

constexpr const char* ARQUIVO = "/tmp/.tela_pedido.raw";
constexpr int FAIXA = 8;
bool g_mostrando = false;

const char* L(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

// Guarda a tela no SD, em faixas de 8 linhas (~3,8 KB de RAM, liberados em seguida).
bool guardar() {
    auto& t = hal::tela();
    const int W = t.width(), H = t.height();
    uint16_t* buf = (uint16_t*)malloc(W * FAIXA * 2);
    if (!buf) return false;
    SD.mkdir("/tmp");
    File f = SD.open(ARQUIVO, FILE_WRITE);
    bool ok = (bool)f;
    for (int y = 0; ok && y < H; y += FAIXA) {
        const int h = H - y < FAIXA ? H - y : FAIXA;
        t.readRect(0, y, W, h, buf);
        ok = f.write((const uint8_t*)buf, W * h * 2) == (size_t)(W * h * 2);
    }
    if (f) f.close();
    free(buf);
    return ok;
}

void restaurar() {
    auto& t = hal::tela();
    const int W = t.width(), H = t.height();
    uint16_t* buf = (uint16_t*)malloc(W * FAIXA * 2);
    File f = SD.open(ARQUIVO, FILE_READ);
    if (buf && f) {
        for (int y = 0; y < H; y += FAIXA) {
            const int h = H - y < FAIXA ? H - y : FAIXA;
            if (f.read((uint8_t*)buf, W * h * 2) != W * h * 2) break;
            t.pushImage(0, y, W, h, (const lgfx::swap565_t*)buf);
        }
    }
    if (f) f.close();
    free(buf);
    SD.remove(ARQUIVO);
}

}  // namespace

void verificar() {
    const char* id;
    const char* nome;
    if (g_mostrando || !m5remote::pedidoLocal(id, nome)) return;
    g_mostrando = true;
    char idf[12], msg[200];
    snprintf(idf, sizeof(idf), "%.3s %.3s %.3s", id, id + 3, id + 6);
    snprintf(msg, sizeof(msg),
             L("O PC \"%s\" (ID %s) quer ver a tela e controlar este aparelho pelo cabo USB. Aceitando, ele entra direto depois, pelo cabo ou pela mesma Wi-Fi. Aceitar?",
               "The PC \"%s\" (ID %s) wants to see the screen and control this device over the USB cable. If you accept, it connects directly later, over the cable or the same Wi-Fi. Accept?",
               "El PC \"%s\" (ID %s) quiere ver la pantalla y controlar este aparato por el cable USB. Si aceptas, después entra directo, por el cable o la misma Wi-Fi. ¿Aceptar?"),
             nome, idf);
    const bool guardou = guardar();
    const auto r = popup::mostrar(popup::Categoria::Decisao, L("Pedido de acesso", "Access request", "Solicitud de acceso"), msg, true);
    if (guardou) restaurar();
    m5remote::responderLocal(r == popup::Escolha::Sim);
    g_mostrando = false;
}

}  // namespace pedido_remoto

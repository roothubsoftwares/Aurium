#include "dispositivos.h"

#include <Arduino.h>
#include <WiFi.h>
#include "../hal/hal.h"
#include "../hal/teclado.h"
#include "apps.h"
#include "arquivos.h"
#include "aup.h"
#include "bluetooth.h"
#include "central.h"
#include "config.h"
#include "drives.h"
#include "ir.h"
#include "m5remote.h"
#include "ota.h"
#include "pacotes.h"
#include "radio.h"
#include "registro.h"
#include "usb_modo.h"
#include "wifi.h"

namespace dispositivos {

namespace {

// Abaixo disto o microfone devolveu um valor parado: nem o chiado de uma sala quieta apareceu.
constexpr int SOM_MINIMO = 4;

Estado g_estado[N] = {Estado::Ausente, Estado::Ok, Estado::Ok, Estado::Ok, Estado::Ok, Estado::Testar,
                      Estado::Ok, Estado::Ok, Estado::Testar, Estado::Testar, Estado::Ok};
bool g_btFalhou = false, g_semFormato = false;

Estado& de(Peca p) { return g_estado[(int)p]; }

void pararCartao() {
    ota::pararCopia();
    pacotes::pararDownload();
    registro::gravar();
}

void conferirCartao() {
    if (usb_modo::modo() == usb_modo::Modo::Pendrive) return;
    de(Peca::Cartao) = hal::sdResponde() ? Estado::Ok : hal::sdMontado() || hal::sdFalhou() || g_semFormato ? Estado::Erro : Estado::Ausente;
    if (de(Peca::Cartao) == Estado::Ok) g_semFormato = false;
}

}  // namespace

void conferir() {
    conferirCartao();
    de(Peca::Tela) = hal::telaResponde() ? Estado::Ok : Estado::Erro;
    const int mv = hal::bateriaMv();
    de(Peca::Bateria) = mv > 2500 && mv < 4600 ? Estado::Ok : Estado::Erro;
    de(Peca::Interna) = drives::cMontado() && drives::cTotal() && drives::c().exists("/config") ? Estado::Ok : Estado::Erro;
}

bool semFormato() { return g_semFormato; }

Estado estado(Peca p) {
    if (p == Peca::Wifi) {
        if (wifi::estado() == wifi::Estado::Desligado) return config::aparelho().wifiLigado && de(p) == Estado::Erro ? Estado::Erro : Estado::Desligado;
        return WiFi.getMode() == WIFI_OFF ? Estado::Erro : Estado::Ok;
    }
    if (p == Peca::Bluetooth) return bluetooth::ligado() ? Estado::Ok : g_btFalhou ? Estado::Erro : Estado::Desligado;
    return de(p);
}

void responder(Peca p, bool funcionou) {
    de(p) = funcionou ? Estado::Ok : Estado::Erro;
    if (!funcionou) registro::evento("Dispositivo %d com erro, segundo a pessoa", (int)p);
}

bool ocupada(Peca p) {
    const bool chegando = central::transferindo();  // um app ou o sistema vindo do computador
    if (p == Peca::Cartao) return chegando || usb_modo::modo() == usb_modo::Modo::Pendrive;
    return chegando && (p == Peca::Interna || p == Peca::Wifi || p == Peca::Usb);
}

void testar(Peca p) {
    if (p == Peca::Som) {
        hal::tom(880, 250);
        delay(300);
        hal::tom(1320, 350);
        delay(400);
    } else if (p == Peca::Ir) {
        // Um comando de TV sem endereço (nenhum aparelho obedece), 15 vezes: visto pela câmera do celular, pisca.
        uint16_t us[67];
        us[0] = 9000;
        us[1] = 4500;
        for (int i = 0; i < 32; i++) { us[2 + 2 * i] = 560; us[3 + 2 * i] = 560; }
        us[66] = 560;
        bool ok = true;
        for (int i = 0; i < 15 && ok; i++) { ok = ir::enviar(38000, us, 67); delay(90); }
        if (!ok) de(p) = Estado::Erro;
    } else if (p == Peca::Microfone) {
        radio::pausar(true);  // o microfone e o alto-falante dividem um pino
        const int v = hal::ouvirMicrofone();
        Serial.printf("[disp] microfone: variacao %d\n", v);
        hal::volume(config::aparelho().volume);
        radio::pausar(false);
        de(p) = v >= SOM_MINIMO ? Estado::Ok : Estado::Erro;
    }
}

void reconectar(Peca p) {
    if (ocupada(p)) return;
    registro::evento("Reconectou o dispositivo %d", (int)p);
    switch (p) {
        case Peca::Cartao:
            pararCartao();
            {
                const hal::EstadoSD r = hal::reconectarSD();
                g_semFormato = r == hal::EstadoSD::SemFormato;
                if (r == hal::EstadoSD::Montado) {
                    arquivos::prepararEstrutura();
                    aup::recuperar();
                }
                Serial.printf("[disp] cartao: %s\n", r == hal::EstadoSD::Montado ? "montado" : g_semFormato ? "sem formato FAT" : "sem resposta");
            }
            apps::recarregar();
            conferirCartao();
            break;
        case Peca::Wifi:
            wifi::desligar();
            delay(200);
            if (!config::aparelho().wifiLigado) { config::aparelho().wifiLigado = true; config::salvar(); }
            if (wifi::redesSalvas()) wifi::conectarSalvas();
            else wifi::iniciarBusca();
            de(p) = WiFi.getMode() == WIFI_OFF ? Estado::Erro : Estado::Ok;
            break;
        case Peca::Bluetooth:
            bluetooth::ligar(false);
            delay(200);
            g_btFalhou = !bluetooth::ligar(true);
            break;
        case Peca::Tela:
            hal::reiniciarTela();
            de(p) = hal::telaResponde() ? Estado::Ok : Estado::Erro;
            break;
        case Peca::Bateria:
            hal::reiniciarBateria();
            conferir();
            break;
        case Peca::Som:
            radio::pausar(true);
            hal::reiniciarSom();
            hal::volume(config::aparelho().volume);
            radio::pausar(false);
            de(p) = Estado::Testar;
            break;
        case Peca::Teclado: teclado::religar(); break;
        case Peca::Interna:
            pararCartao();
            drives::remontarC();
            conferir();
            break;
        case Peca::Ir:         // o canal é montado e desmontado a cada envio: testar já o religa
        case Peca::Microfone:  // idem
            testar(p);
            break;
        case Peca::Usb:
            if (usb_modo::modo() != usb_modo::Modo::Normal) usb_modo::desligar();
            else usb_modo::religarSerial();
            break;
    }
}

// Com o teclado travado ninguém chega ao Reconectar: o botão da lateral faz isso.
void atualizar() {
    if (!hal::tocouG0()) return;
    teclado::religar();
    teclado::marcarAtividade();
    hal::bip();
    registro::evento("Botão G0: teclado religado");
}

}  // namespace dispositivos

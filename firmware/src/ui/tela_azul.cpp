#include "tela_azul.h"

#include <Arduino.h>
#include <HWCDC.h>
#include <esp_task_wdt.h>
#include "../core/bluetooth.h"
#include "../core/idioma.h"
#include "../core/registro.h"
#include "../core/shell_serial.h"
#include "../core/wifi.h"
#include "../hal/hal.h"
#include "cores.h"
#include "janela.h"
#include "texto.h"

namespace tela_azul {

namespace {

using janela::L;
using texto::Alinha;
using texto::Fonte;

constexpr uint16_t AZUL = cor::rgb(0x1C5FA8), VERDE = cor::rgb(0x7FD14B), CLARO = cor::rgb(0xBFD6EE), BRANCO = 0xFFFF;
constexpr int TX = 80, TW = 156;                 // os textos
constexpr int CX = 40, CY = 34, CH = 62;         // a chave: centro, topo e altura
constexpr int CURSO = CH - 33;                   // quanto o botão anda
constexpr int CABO_Y = 99;

// A chave em pé, com o botão 'pos' px abaixo do On. Só o miolo muda na animação.
void chave(int pos, bool ligada) {
    auto& t = hal::tela();
    t.startWrite();
    t.fillRoundRect(CX - 13, CY + 3, 26, CH - 6, 13, ligada ? VERDE : AZUL);
    t.fillCircle(CX - 1, CY + 16 + pos, 9, BRANCO);
    t.endWrite();
}

}  // namespace

void mostrar(const char* quem, const char* detalhe) {
    registro::evento("Tela azul: %s, %s", quem ? quem : "o sistema", detalhe);
    registro::gravar();
    bluetooth::entrouConta(nullptr);  // antes de desenhar: devolve ~50 KB para os textos
    auto& t = hal::tela();
    const Fundo f = Fundo::cor(AZUL);
    t.clearClipRect();
    t.fillScreen(AZUL);
    t.fillRoundRect(CX - 16, CY, 32, CH, 16, BRANCO);
    chave(0, true);
    texto::desenhar(f, Fonte::M12, "On", CX, CY - 16, BRANCO, Alinha::Centro);
    texto::desenhar(f, Fonte::M12, "Off", CX, CY + CH + 2, BRANCO, Alinha::Centro);

    char s[80], c[80];
    snprintf(s, sizeof(s), L("%s parou", "%s stopped", "%s se detuvo"), quem ? quem : L("O Aurium", "Aurium", "Aurium"));
    const bool cabe = texto::largura(Fonte::R18, s) <= TW;  // nome comprido: letra menor
    const Fonte titulo = cabe ? Fonte::R18 : Fonte::M14;
    janela::cortar(titulo, s, c, sizeof(c), TW);
    texto::desenhar(f, titulo, c, TX, cabe ? 24 : 28, BRANCO);
    const char* const LINHAS[] = {
        L("Para continuar, desligue o", "To continue, turn the device", "Para continuar, apaga el"),
        L("aparelho e ligue de novo", "off and on again with the", "equipo y enciéndelo otra vez"),
        L("pela chave On/Off.", "On/Off switch.", "con el botón On/Off."),
    };
    for (int i = 0; i < 3; i++) texto::desenhar(f, Fonte::R12, LINHAS[i], TX, 50 + 15 * i, BRANCO);
    janela::cortar(Fonte::R12, detalhe, c, sizeof(c), TW);
    texto::desenhar(f, Fonte::R12, c, TX, 117, CLARO);
    hal::brilho(180);
    Serial.printf("[tela azul] %s: %s\n", quem ? quem : "sistema", detalhe);

    wifi::desligar();
    registro::gravar();

    // Travado aqui de propósito. O cabo USB também alimenta o aparelho: com ele, a chave não desliga.
    bool cabo = false;
    uint32_t t0 = millis();
    int fase = 0;
    for (;;) {
        esp_task_wdt_reset();
        shell_serial::atualizar();  // para quem conserta: o registro e o reboot
        const bool agora = HWCDC::isPlugged();
        if (agora != cabo) {
            cabo = agora;
            t.fillRect(TX, CABO_Y, 240 - TX, 15, AZUL);
            if (cabo) texto::desenhar(f, Fonte::M12, L("Tire antes o cabo USB.", "Unplug the USB cable first.", "Quita antes el cable USB."),
                                      TX, CABO_Y, BRANCO);
        }
        // On por 1,2 s, desce, Off por 0,8 s, sobe.
        if (fase == 0 && millis() - t0 > 1200) {
            for (int p = 0; p <= CURSO; p += 3) { chave(p, false); delay(16); }
            chave(CURSO, false);
            fase = 1; t0 = millis();
        } else if (fase == 1 && millis() - t0 > 800) {
            for (int p = CURSO; p >= 0; p -= 3) { chave(p, false); delay(16); }
            chave(0, true);
            fase = 0; t0 = millis();
        }
        delay(15);
    }
}

}  // namespace tela_azul

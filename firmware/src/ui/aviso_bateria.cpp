#include "aviso_bateria.h"

#include <Arduino.h>
#include "../core/bateria.h"
#include "../core/config.h"
#include "../core/idioma.h"
#include "../core/m5remote.h"
#include "../core/sistema.h"
#include "../hal/hal.h"
#include "popup.h"
#include "tela_guardada.h"
#include "../core/notificacoes.h"

namespace aviso_bateria {

namespace {

bool g_liberado = false;
int g_pausado = 0;
bool g_mostrando = false;
bool g_armado20 = true, g_armado80 = true;
int g_teste = 0;
uint32_t g_ultimaVez = 0;

const char* L(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

bool podeMostrar() {
    if (!g_liberado || g_pausado || g_mostrando || popup::aberto()) return false;
    if (sistema::telaApagada() || sistema::bloqueioPendente() || sistema::trocaPendente()) return false;
    const auto r = m5remote::estado();
    return r != m5remote::Estado::EmSessao && r != m5remote::Estado::Vendo;
}

void mostrar(int limite) {
    g_mostrando = true;
    const char* titulo = L("Saúde da bateria", "Battery health", "Salud de la batería");
    const char* msg = limite == 20
        ? L("A bateria chegou a 20%. Para manter a saúde da bateria, carregue o dispositivo.",
            "The battery is at 20%. To keep your battery healthy, charge your device.",
            "La batería está al 20%. Para cuidar de la batería, carga tu dispositivo.")
        : L("A bateria chegou a 80%. Para manter a saúde da bateria, desconecte o carregador.",
            "The battery is at 80%. To keep your battery healthy, unplug the charger.",
            "La batería está al 80%. Para cuidar de la batería, desconecta el cargador.");
    Serial.printf("[bateria] aviso de %d%%\n", limite);
    notificacoes::adicionar(0, "Aurium", titulo, msg);  // e fica na lista (Opt + N)
    const bool guardou = tela_guardada::guardar("aviso");
    popup::mostrar(popup::Categoria::Info, titulo, msg);
    if (guardou) tela_guardada::restaurar("aviso");
    else Serial.println("[bateria] tela nao guardada (sem espaco ou RAM)");
    g_mostrando = false;
}

}  // namespace

void liberar(bool sim) { g_liberado = sim; }
void pausar(bool sim) { g_pausado += sim ? 1 : -1; if (g_pausado < 0) g_pausado = 0; }
void testar(int limite) { g_teste = limite; }

void verificar() {
    if (g_mostrando) return;
    const uint32_t ms = millis();
    if (ms - g_ultimaVez < 1000) return;  // a carga muda devagar: uma conta por segundo
    g_ultimaVez = ms;

    const int pct = bateria::porcento();
    const bool chg = bateria::carregando();
    // Rearma: o de 20% acima de 25% ou na carga; o de 80% fora da carga.
    if (chg || pct > 25) g_armado20 = true;
    if (!chg) g_armado80 = true;

    if (g_teste) {
        if (!podeMostrar()) return;
        const int l = g_teste;
        g_teste = 0;
        mostrar(l);
        return;
    }
    if (!config::aparelho().saudeBateria || pct < 0) return;
    int limite = 0;
    if (!chg && pct <= 20 && g_armado20) limite = 20;
    else if (chg && pct >= 80 && g_armado80) limite = 80;
    if (!limite || !podeMostrar()) return;
    // Uma vez por cruzamento: só volta depois de rearmar.
    if (limite == 20) g_armado20 = false; else g_armado80 = false;
    mostrar(limite);
}

}  // namespace aviso_bateria

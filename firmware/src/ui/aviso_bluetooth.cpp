#include "aviso_bluetooth.h"

#include <Arduino.h>
#include "../core/bluetooth.h"
#include "janela.h"
#include "popup.h"
#include "tela_guardada.h"

namespace aviso_bluetooth {

void verificar() {
    static bool mostrando = false;
    uint32_t codigo;
    if (mostrando || popup::aberto() || !bluetooth::pedido(codigo)) return;
    mostrando = true;
    char msg[200];
    snprintf(msg, sizeof(msg),
             janela::L("O celular mostra este mesmo código?\n%03u %03u\nEscolha Sim aqui e confirme também no celular.",
                       "Does the phone show this same code?\n%03u %03u\nChoose Yes here and confirm on the phone too.",
                       "¿El móvil muestra este mismo código?\n%03u %03u\nElige Sí aquí y confirma también en el móvil."),
             (unsigned)(codigo / 1000), (unsigned)(codigo % 1000));
    const bool guardou = tela_guardada::guardar("bt");
    const bool sim = popup::mostrar(popup::Categoria::Decisao,
                                    janela::L("Parear o celular?", "Pair the phone?", "¿Vincular el móvil?"), msg) == popup::Escolha::Sim;
    if (guardou) tela_guardada::restaurar("bt");
    bluetooth::responder(sim);
    mostrando = false;
}

}  // namespace aviso_bluetooth

#include "pedido_remoto.h"

#include <Arduino.h>
#include "../core/idioma.h"
#include "../core/m5remote.h"
#include "popup.h"
#include "tela_guardada.h"

namespace pedido_remoto {

namespace {

bool g_mostrando = false;

const char* L(const char* pt, const char* en, const char* es) {
    switch (idioma::atual()) {
        case idioma::Lingua::Pt: return pt;
        case idioma::Lingua::Es: return es;
        default: return en;
    }
}

}  // namespace

bool perguntarSeguro(const char* nome) {
    char msg[260];
    snprintf(msg, sizeof(msg),
             L("\"%s\" é um computador seguro? Com o Sim, ele entra neste aparelho quando quiser, de qualquer lugar e sem perguntar. Para tirar, use a lista em Acessar um PC.",
               "Is \"%s\" a safe computer? With Yes, it can access this device any time, from anywhere, without asking. To remove it, use the list in Access a PC.",
               "¿\"%s\" es un equipo seguro? Con Sí, entra en este aparato cuando quiera, desde cualquier lugar y sin preguntar. Para quitarlo, usa la lista en Acceder a un PC."),
             nome && *nome ? nome : "PC");
    return popup::mostrar(popup::Categoria::Decisao, L("Computador seguro?", "Safe computer?", "¿Equipo seguro?"), msg, true) ==
           popup::Escolha::Sim;
}

void verificar() {
    const char* id;
    const char* nome;
    if (g_mostrando || !m5remote::pedidoLocal(id, nome)) return;
    g_mostrando = true;
    char idf[12], msg[200];
    snprintf(idf, sizeof(idf), "%.3s %.3s %.3s", id, id + 3, id + 6);
    snprintf(msg, sizeof(msg),
             L("O PC \"%s\" (ID %s) quer ver a tela e controlar este aparelho pelo cabo USB. Aceitar?",
               "The PC \"%s\" (ID %s) wants to see the screen and control this device over the USB cable. Accept?",
               "El PC \"%s\" (ID %s) quiere ver la pantalla y controlar este aparato por el cable USB. ¿Aceptar?"),
             nome, idf);
    const bool guardou = tela_guardada::guardar("pedido");
    const auto r = popup::mostrar(popup::Categoria::Decisao, L("Pedido de acesso", "Access request", "Solicitud de acceso"), msg, true);
    const bool sim = r == popup::Escolha::Sim;
    const bool seguro = sim && perguntarSeguro(nome);
    if (guardou) tela_guardada::restaurar("pedido");
    m5remote::responderLocal(sim, seguro);
    g_mostrando = false;
}

}  // namespace pedido_remoto

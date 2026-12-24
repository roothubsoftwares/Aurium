#include "usb_pendrive.h"

#include <Arduino.h>
#include "../core/apps.h"
#include "../core/config.h"
#include "../core/contas.h"
#include "../core/registro.h"
#include "../core/sistema.h"
#include "../core/usb_modo.h"
#include "../hal/hal.h"
#include "../recursos/gerado/recursos.h"
#include "atalho.h"
#include "barra.h"
#include "icone_alfa.h"
#include "janela.h"
#include "popup.h"
#include "seletor.h"
#include "texto.h"

namespace usb_pendrive {

using janela::L;
using teclado::Tecla;
using texto::Alinha;
using texto::Fonte;

namespace {

enum class Situacao : uint8_t { Esperando, EmUso, Livre };

const char* titulo() { return L("Cartão como pendrive", "Card as a USB drive", "Tarjeta como pendrive"); }
const char* botao() { return L("Terminar", "Finish", "Terminar"); }

void desenhar(Situacao s) {
    auto& t = hal::tela();
    const uint16_t fundo = janela::corFundo();
    t.fillRect(0, 31, 240, 104, fundo);
    icone_alfa::mascara(rm_disco_g, 40, 40, 14, 46,
                        s == Situacao::Livre ? 0x3666 : s == Situacao::EmUso ? seletor::cor() : janela::corValor(), fundo);
    const char *l0, *l1, *l2;
    switch (s) {
        case Situacao::Livre:
            l0 = L("Pode tirar o cabo", "You can unplug it", "Puedes quitar el cable");
            l1 = L("O computador já soltou", "The computer has", "El ordenador ya soltó");
            l2 = L("o cartão.", "released the card.", "la tarjeta.");
            break;
        case Situacao::EmUso:
            l0 = L("Em uso no computador", "In use by the computer", "En uso en el ordenador");
            l1 = L("Antes de terminar, use", "Before you finish, use", "Antes de terminar, usa");
            l2 = L("Ejetar no computador.", "Eject on the computer.", "Expulsar en el ordenador.");
            break;
        default:
            l0 = L("Esperando o computador", "Waiting for the computer", "Esperando el ordenador");
            l1 = L("Ele leva alguns segundos", "It takes a few seconds", "Tarda unos segundos");
            l2 = L("para achar o cartão.", "to find the card.", "en ver la tarjeta.");
            break;
    }
    janela::escrever(Fonte::M12, l0, 66, 42, janela::corTexto(), 164);
    janela::escrever(Fonte::R12, l1, 66, 58, janela::corTexto(), 164);
    janela::escrever(Fonte::R12, l2, 66, 72, janela::corTexto(), 164);
    const char* b = botao();
    const int x = 230 - texto::largura(Fonte::M12, b);
    texto::desenhar(Fundo::cor(fundo), Fonte::M12, b, x, 114, seletor::cor());
    atalho::sublinhar(Fonte::M12, b, 0, x, 114, seletor::cor());
    seletor::desenhar(x, 114, Fonte::M12, true, fundo);
}

void desenharTudo(Situacao s) {
    janela::limpar();
    janela::escrever(Fonte::M12, titulo(), 4, 15, janela::corTexto(), 226);
    hal::tela().drawFastHLine(0, 30, 240, janela::corLinha());
    desenhar(s);
}

bool administrador() {
    for (int i = 0; i < contas::quantidade(); i++)
        if (!strcmp(contas::conta(i).id, config::idConta())) return contas::conta(i).admin;
    return false;
}

}  // namespace

bool executar() {
    if (!administrador()) {
        popup::mostrar(popup::Categoria::Bloqueio, titulo(),
                       L("Só um administrador pode entregar o cartão a um computador.",
                         "Only an administrator can hand the card to a computer.",
                         "Solo un administrador puede entregar la tarjeta a un ordenador."));
        return false;
    }
    if (!usb_modo::cabo() || !hal::sdMontado()) {
        popup::mostrar(popup::Categoria::Erro, titulo(),
                       hal::sdMontado() ? L("Ligue o cabo USB num computador.", "Plug the USB cable into a computer.",
                                            "Conecta el cable USB a un ordenador.")
                                        : L("Não há um cartão SD no aparelho.", "There is no SD card in the device.",
                                            "No hay una tarjeta SD en el dispositivo."));
        return false;
    }
    if (popup::mostrar(popup::Categoria::Decisao, titulo(),
                       L("O computador vai poder ver e apagar tudo o que está no cartão, de todas as contas. Continuar?",
                         "The computer will be able to see and delete everything on the card, from all accounts. Continue?",
                         "El ordenador podrá ver y borrar todo lo que hay en la tarjeta, de todas las cuentas. ¿Continuar?"),
                       true) != popup::Escolha::Sim)
        return sistema::bloqueioPendente();
    if (sistema::bloqueioPendente()) return true;

    // Sem o cartão, o sistema não pode abrir a tela de bloqueio por cima: ela espera a volta dele.
    Situacao s = Situacao::Esperando;
    desenharTudo(s);
    if (!usb_modo::ligar(usb_modo::Modo::Pendrive)) {
        popup::mostrar(popup::Categoria::Erro, titulo(),
                       L("Não foi possível entregar o cartão.", "Could not hand over the card.", "No se pudo entregar la tarjeta."));
        return false;
    }
    registro::evento("Cartão entregue ao computador (pendrive)");
    atalho::Marca marca;
    const char* nomes[] = {botao()};
    atalho::escolher(nomes, 1, &marca);
    const janela::Atalhos letras(&marca, 1);
    const auto olhar = [&] {
        // Com o computador usando o cartão, a tela não apaga nem bloqueia.
        if (!usb_modo::ejetado() && usb_modo::conectado()) teclado::marcarAtividade();
        const Situacao agora = usb_modo::ejetado()     ? Situacao::Livre
                               : usb_modo::conectado() ? Situacao::EmUso
                                                       : Situacao::Esperando;
        if (agora != s) desenhar(s = agora);
        return false;
    };
    Tecla k;
    bool sair = false;
    for (;;) {
        if (!janela::esperar(k, olhar)) { sair = true; break; }
        if (k == Tecla::Tab || k == Tecla::Cima) {
            if (janela::naBarra(olhar)) continue;
            // Minimizar e Fechar valem como o Terminar: o cartão não fica com o PC sem esta tela.
            janela::limparPedido();
            sair = sistema::bloqueioPendente();
            if (sair) break;
            k = Tecla::Enter;
        }
        if (k != Tecla::Enter && k != Tecla::Esc && k != Tecla::Del) continue;
        if (!usb_modo::conectado() || usb_modo::ejetado()) break;
        const bool sim = popup::mostrar(popup::Categoria::Decisao, titulo(),
                                        L("O cartão não foi ejetado no computador. O que ele ainda não gravou pode se perder. Terminar assim mesmo?",
                                          "The card was not ejected on the computer. Anything it has not saved yet may be lost. Finish anyway?",
                                          "La tarjeta no se expulsó en el ordenador. Lo que aún no guardó puede perderse. ¿Terminar igualmente?"),
                                        true) == popup::Escolha::Sim;
        if (sistema::bloqueioPendente()) { sair = true; break; }
        if (sim) break;
        desenharTudo(s);
    }
    // Uma gravação em andamento termina antes (até 3 s sem parar).
    for (const uint32_t t0 = millis(); usb_modo::conectado() && !usb_modo::ejetado() && usb_modo::paradoHa() < 500 && millis() - t0 < 3000;)
        delay(20);
    usb_modo::desligar();
    registro::evento("Cartão de volta ao sistema");
    apps::recarregar();  // o computador pode ter mudado o /apps
    if (!hal::sdMontado() && !sair)
        popup::mostrar(popup::Categoria::Erro, titulo(),
                       L("O cartão não respondeu. Tire e ponha de novo e reinicie o aparelho.",
                         "The card did not respond. Take it out, put it back and restart the device.",
                         "La tarjeta no respondió. Sácala, ponla de nuevo y reinicia el dispositivo."));
    return sair;
}

}  // namespace usb_pendrive

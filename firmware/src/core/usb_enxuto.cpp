// Partes do TinyUSB que o Aurium não usa (2026-12-23): gravação por DFU, MIDI e vídeo.
// A biblioteca do framework já vem compilada com todas e reserva 4 KB de RAM só para o DFU, mesmo
// com o USB normal. Definidas aqui vazias, o ligador deixa as de lá de fora: a lista de classes do
// TinyUSB chama estas, que respondem "essa interface não é minha" (0). Só o teclado, o mouse e o
// disco (core/usb_modo) são anunciados ao computador, então nenhuma destas chega a ser pedida.
#include <tusb.h>
#include <device/usbd_pvt.h>

extern "C" {

#define CLASSE_VAZIA(nome)                                                                              \
    void nome##_init(void) {}                                                                           \
    void nome##_reset(uint8_t) {}                                                                       \
    uint16_t nome##_open(uint8_t, tusb_desc_interface_t const*, uint16_t) { return 0; }                 \
    bool nome##_control_xfer_cb(uint8_t, uint8_t, tusb_control_request_t const*) { return false; }

#define TRANSFERENCIA_VAZIA(nome) \
    bool nome##_xfer_cb(uint8_t, uint8_t, xfer_result_t, uint32_t) { return false; }

CLASSE_VAZIA(dfu_moded)
CLASSE_VAZIA(dfu_rtd)
CLASSE_VAZIA(midid)
TRANSFERENCIA_VAZIA(midid)
CLASSE_VAZIA(videod)
TRANSFERENCIA_VAZIA(videod)

}  // extern "C"

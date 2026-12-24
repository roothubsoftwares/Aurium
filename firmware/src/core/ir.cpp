#include "ir.h"

#include <Arduino.h>
#include <driver/rmt.h>
#include <vector>

namespace ir {

namespace {
constexpr gpio_num_t PINO = GPIO_NUM_44;
constexpr rmt_channel_t CANAL = RMT_CHANNEL_3;  // o último de envio: o Arduino começa pelo 0
constexpr uint16_t MAX_PULSO = 32767;           // 15 bits por pulso
}  // namespace

bool enviar(uint32_t hz, const uint16_t* us, size_t n) {
    if (!us || !n || n > MAX_DURACOES || hz < 20000 || hz > 60000) return false;

    // Dois pulsos por item. Uma duração maior que 15 bits vira dois pulsos do mesmo nível.
    std::vector<rmt_item32_t> itens;
    itens.reserve(n / 2 + 8);
    rmt_item32_t it = {};
    bool metade = false;
    auto por = [&](bool aceso, uint16_t dur) {
        if (!metade) {
            it.val = 0;
            it.level0 = aceso;
            it.duration0 = dur;
        } else {
            it.level1 = aceso;
            it.duration1 = dur;
            itens.push_back(it);
        }
        metade = !metade;
    };
    for (size_t i = 0; i < n; i++) {
        uint32_t d = us[i] ? us[i] : 1;  // 0 encerraria o envio no meio
        while (d) {
            const uint16_t p = d > MAX_PULSO ? MAX_PULSO : d;
            por(i % 2 == 0, p);
            d -= p;
        }
    }
    if (metade) por(false, 0);  // 0 = fim

    // O canal só existe durante o envio: parado, não gasta RAM nem energia.
    rmt_config_t c = RMT_DEFAULT_CONFIG_TX(PINO, CANAL);
    c.clk_div = 80;  // 1 us por passo
    c.tx_config.carrier_en = true;
    c.tx_config.carrier_freq_hz = hz;
    c.tx_config.carrier_duty_percent = 33;
    c.tx_config.carrier_level = RMT_CARRIER_LEVEL_HIGH;
    c.tx_config.idle_output_en = true;
    c.tx_config.idle_level = RMT_IDLE_LEVEL_LOW;
    if (rmt_config(&c) != ESP_OK || rmt_driver_install(CANAL, 0, 0) != ESP_OK) return false;
    const bool ok = rmt_write_items(CANAL, itens.data(), itens.size(), false) == ESP_OK &&
                    rmt_wait_tx_done(CANAL, pdMS_TO_TICKS(5000)) == ESP_OK;
    rmt_driver_uninstall(CANAL);
    pinMode(PINO, OUTPUT);  // nunca deixar o LED aceso
    digitalWrite(PINO, LOW);
    return ok;
}

}  // namespace ir

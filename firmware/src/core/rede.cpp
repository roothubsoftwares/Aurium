#include "rede.h"

#include <Arduino.h>
#include <WiFi.h>

namespace rede {

bool publico(const IPAddress& ip) {
    const uint8_t a = ip[0], b = ip[1];
    if (a == 0 || a == 10 || a == 127) return false;              // "esta rede", privada, loopback
    if (a == 100 && (b & 0xC0) == 64) return false;              // 100.64/10 (CGNAT)
    if (a == 169 && b == 254) return false;                      // link-local
    if (a == 172 && (b & 0xF0) == 16) return false;              // 172.16/12
    if (a == 192 && b == 168) return false;                      // 192.168/16
    if (a == 192 && b == 0 && (ip[2] == 0 || ip[2] == 2)) return false;  // IETF, TEST-NET-1
    if (a == 198 && (b == 18 || b == 19)) return false;          // testes de desempenho
    if (a == 198 && b == 51 && ip[2] == 100) return false;       // TEST-NET-2
    if (a == 203 && b == 0 && ip[2] == 113) return false;        // TEST-NET-3
    if (a >= 224) return false;                                  // multicast, reservado, broadcast
    return true;
}

bool mesmaSubrede(const IPAddress& ip) {
    if (publico(ip)) return false;
    const IPAddress meu = WiFi.localIP(), mascara = WiFi.subnetMask();
    for (int i = 0; i < 4; i++)
        if ((ip[i] & mascara[i]) != (meu[i] & mascara[i])) return false;
    return ip != meu;
}

bool conferirDestino(WiFiClient& cli, const char* quem) {
    const IPAddress ip = cli.remoteIP();
    if (publico(ip)) return true;
    Serial.printf("[rede] %s: recusado, o endereco nao e da internet (%s)\n", quem, ip.toString().c_str());
    cli.stop();
    return false;
}

bool lerLinha(WiFiClient& cli, char* buf, size_t max) {
    size_t n = 0;
    const uint32_t t0 = millis();
    for (;;) {
        if (!cli.available()) {
            if (!cli.connected() || millis() - t0 > 10000) { buf[n] = 0; return false; }
            delay(2);
            continue;
        }
        const int c = cli.read();
        if (c < 0) continue;
        if (c == '\n') break;
        if (c == '\r') continue;
        if (n + 1 >= max) { buf[n] = 0; return false; }  // linha comprida demais
        buf[n++] = (char)c;
    }
    buf[n] = 0;
    return true;
}

}  // namespace rede

#pragma once
// O WiFiClientSecure sem um defeito da biblioteca (arduino-esp32 2.x): o stop() dela deixa o
// número do socket em 0, e o stop() seguinte (o do destrutor, por exemplo) fecha o descritor
// 0, que é o primeiro arquivo aberto do sistema, de qualquer tarefa. Um download ou um
// documento sendo gravado parava no meio com "Bad file number" (achado em 2026-12-21).
// Usar sempre esta classe no lugar do WiFiClientSecure.

#include <WiFiClientSecure.h>

class ClienteTls : public WiFiClientSecure {
public:
    ClienteTls() { sslclient->socket = -1; }
    ~ClienteTls() override { stop(); }
    void stop() override {
        WiFiClientSecure::stop();
        sslclient->socket = -1;
    }
};

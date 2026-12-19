// Aurium OS: ponto de entrada do núcleo.
//
// Marco 0.0.4: tela de carregamento, SD com a estrutura de pastas e os wallpapers padrão,
// fontes Roboto suavizadas, contas na NVS, login (bloqueio e senha), pop-up do sistema,
// barra superior, área de trabalho (carrossel, grade e menu de energia) e o bloqueio pós-login (Opt + L ou
// tela apagada), com desbloqueio pela seta ▲ e troca de perfil (Opt + Esc).

#include <Arduino.h>
#include <SD.h>

#include "core/arquivos.h"
#include "core/config.h"
#include "core/contas.h"
#include "core/idioma.h"
#include "core/memoria.h"
#include "core/sistema.h"
#include "core/wifi.h"
#include "core/atualizacao.h"
#include "hal/hal.h"
#include "hal/teclado.h"
#include "ui/cores.h"
#include "ui/fundo.h"
#include "ui/tela_area.h"
#include "ui/tela_bloqueio.h"
#include "ui/tela_boot.h"
#include "ui/tela_login.h"
#include "ui/tela_setup.h"
#include "ui/texto.h"

namespace {
int g_motivo = 0;

// Guarda no SD a versão e o motivo de cada boot: um travamento ou reinício deixa rastro
// mesmo quando a serial não responde.
void registrarBoot() {
    if (!hal::sdMontado()) return;
    File f = SD.open("/logs/sistema.log", FILE_APPEND);
    if (!f) return;
    f.printf("boot %s motivo=%d\n", AURIUM_VERSAO, g_motivo);
    f.close();
}
}  // namespace

void setup() {
    // Espera curta pelo PC. NUNCA 0: no HWCDC do framework (Arduino 2.0.17) o contador de
    // tentativas parte desse valor e, com 0, dá a volta (0 - 1) e a escrita fica presa para
    // sempre quando o PC não lê a porta; o watchdog do loop então reinicia o aparelho.
    // Com 10 ms, se o PC não ler, a escrita desiste e o resto do log é descartado.
    Serial.setTxTimeoutMs(10);
    Serial.begin(115200);
    hal::iniciar();
    sistema::definirBrilho(80);
    tela_boot::mostrar();
    // A memória RTC tem lixo depois de ligar pela chave: só vale o pedido feito antes de um reinício.
    if (esp_reset_reason() != ESP_RST_SW) tela_setup::g_previaPedida = 0;

    // Dá um tempo para o monitor serial do PC conectar e não perder o começo do log.
    uint32_t t0 = millis();
    while (!Serial && millis() - t0 < 1500) tela_boot::animar();

    Serial.printf("\n=== Aurium OS %s (build %s %s) ===\n", AURIUM_VERSAO, __DATE__, __TIME__);
    Serial.printf("[hal] modelo: %s, tela %dx%d\n", hal::nomeModelo(), hal::tela().width(), hal::tela().height());
    memoria::imprimir("boot");
    {
        static const char* const MOTIVOS[] = {"desconhecido", "ligado", "externo", "software", "panico",
                                              "watchdog int", "watchdog tarefa", "watchdog", "sono",
                                              "queda de tensao", "SDIO"};
        g_motivo = (int)esp_reset_reason();
        Serial.printf("[boot] motivo do reinicio: %s (%d)\n", g_motivo < 11 ? MOTIVOS[g_motivo] : "?", g_motivo);
    }

    teclado::iniciar();
    tela_boot::animar();

    if (hal::montarSD()) {
        Serial.printf("[sd] montado: %.2f GB\n", SD.totalBytes() / 1e9);
        arquivos::prepararEstrutura();
        tela_boot::animar();
        arquivos::limparTmp();
        tela_boot::animar();
        fundo::instalarPadroes();
        registrarBoot();
    } else {
        Serial.println("[sd] ERRO: cartao nao montado (usando os wallpapers da flash)");
    }
    tela_boot::animar();
    idioma::carregarInstalados();  // idiomas de pacote (/system/lang/), antes do idioma salvo
    config::carregar();  // idioma e fuso do aparelho
    // Já durante a tela de carregamento (2026-12-19): se o Wi-Fi ficou ligado, começa a
    // conectar na rede salva ao alcance (9.2), e a procura de atualização (9.11) espera a
    // conexão numa tarefa à parte. O boot não espera nenhum dos dois.
    if (config::aparelho().wifiLigado) wifi::conectarSalvas();
    contas::carregar();
    if (contas::quantidade() > 0) atualizacao::iniciar();  // no setup, o passo 7 faz isso

    memoria::imprimir("pronto");
    // O mínimo de 3 s da tela de carregamento serve para o Wi-Fi ir conectando.
    while (!tela_boot::minimoCumprido()) {
        wifi::atualizar();
        tela_boot::animar();
        delay(10);
    }
    Serial.printf("[boot] pronto em %lu ms\n", millis());
    sistema::iniciarVigia();
}

void loop() {
    int conta;
    if (contas::quantidade() == 0) {
        // Primeira inicialização (seção 10). No fim abre a área de trabalho, sem pedir a senha.
        conta = tela_setup::executar();
        if (conta < 0) {
            Serial.println("[setup] ERRO ao criar a conta; reiniciando");
            delay(500);
            ESP.restart();
        }
    } else {
        if (esp_reset_reason() == ESP_RST_SW) {  // teste: "previa idioma|wifi" no shell da serial
            const int previa = tela_setup::g_previaPedida;
            tela_setup::g_previaPedida = 0;
            if (previa == 1) tela_setup::previaIdioma();
            else if (previa == 2) tela_setup::previaWifi();
            else if (previa == 3) tela_setup::previaNome();
            else if (previa == 4) tela_setup::previaSenha();
            else if (previa == 5) tela_setup::previaAparelho();
            else if (previa == 6) tela_setup::previaFuso();
            else if (previa == 7) tela_setup::previaAtualizacao();
        }
        conta = tela_login::executar();
    }
    for (;;) {
        config::entrarNaConta(contas::conta(conta).id);
        Serial.printf("[sistema] entrou: %s\n", contas::conta(conta).id);
        memoria::imprimir("login");
        sistema::limparBloqueio();
        bool trocar = tela_area::executar(conta) == tela_area::Saida::TrocarConta;
        if (!trocar) trocar = tela_bloqueio::executar(conta) == tela_bloqueio::Saida::TrocarPerfil;
        if (trocar) {
            // Sem apps abertos ainda, não há o que avisar ("Tudo o que estiver aberto será
            // salvo" vem com a suspensão de apps, seção 7). Vai para a escolha de conta.
            Serial.println("[sistema] trocar de conta");
            config::entrarNaConta(nullptr);  // a escolha de conta usa o idioma do aparelho
            conta = tela_login::executar();
        }
    }
}

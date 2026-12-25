// Aurium OS: ponto de entrada do núcleo.
//
// Marco 0.0.4: tela de carregamento, SD com a estrutura de pastas e os wallpapers padrão,
// fontes Roboto suavizadas, contas na NVS, login (bloqueio e senha), pop-up do sistema,
// barra superior, área de trabalho (carrossel, grade e menu de energia) e o bloqueio pós-login (Opt + L ou
// tela apagada), com desbloqueio pela seta ▲ e troca de perfil (Opt + Esc).

#include "core/bateria.h"
#include <Arduino.h>
#include <SD.h>
#include "core/drives.h"
#include "core/ota.h"
#include "core/ota_comum.h"

#include "core/arquivos.h"
#include "core/aup.h"
#include "core/config.h"
#include "core/contas.h"
#include "core/desempenho.h"
#include "core/idioma.h"
#include "core/inicio.h"
#include "core/memoria.h"
#include "core/sistema.h"
#include "core/usb_modo.h"
#include "core/wifi.h"
#include "core/atualizacao.h"
#include "hal/hal.h"
#include "hal/teclado.h"
#include "ui/cores.h"
#include "ui/fundo.h"
#include "ui/navegar.h"
#include "ui/ponteiro.h"
#include "ui/campo.h"
#include "ui/tela_area.h"
#include "ui/tela_azul.h"
#include "core/bluetooth.h"
#include "core/radio.h"
#include "core/registro.h"
#include "ui/tela_bloqueio.h"
#include "ui/tela_boot.h"
#include "ui/tela_energia.h"
#include "ui/tela_login.h"
#include "ui/tela_setup.h"
#include "ui/texto.h"

namespace {
int g_motivo = 0;

}  // namespace

// 10 KB em vez dos 8 KB do Arduino: as telas se chamam umas às outras (área de trabalho, pastas,
// Instalador, pop-up), e com 8 KB sobrava pouco mais de 1 KB (medido em 2026-12-21).
SET_LOOP_TASK_STACK_SIZE(12 * 1024);

void setup() {
    // Espera curta pelo PC. NUNCA 0: no HWCDC do framework (Arduino 2.0.17) o contador de
    // tentativas parte desse valor e, com 0, dá a volta (0 - 1) e a escrita fica presa para
    // sempre quando o PC não lê a porta; o watchdog do loop então reinicia o aparelho.
    // Com 10 ms, se o PC não ler, a escrita desiste e o resto do log é descartado.
    usb_modo::aoIniciar();
    Serial.setTxTimeoutMs(10);
    // O padrão (256 bytes) descarta o que chega enquanto o loop desenha: 2 KB cabem os pedaços
    // de um app ou do sistema que o PC manda pelo cabo (core/central.h).
    Serial.setRxBufferSize(2048);
    Serial.begin(115200);
    memoria::limparNoBoot();  // antes de tudo: nada do que rodou antes fica na RAM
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
    memoria::relatarBoot();
    {
        static const char* const MOTIVOS[] = {"desconhecido", "ligado", "externo", "software", "panico",
                                              "watchdog int", "watchdog tarefa", "watchdog", "sono",
                                              "queda de tensao", "SDIO"};
        g_motivo = (int)esp_reset_reason();
        Serial.printf("[boot] motivo do reinicio: %s (%d)\n", g_motivo < 11 ? MOTIVOS[g_motivo] : "?", g_motivo);
    }

    teclado::iniciar();
    tela_boot::animar();

    // C: (memória interna) e D: (cartão, opcional): docs/PLANO_ARMAZENAMENTO.md.
    // Del segurado na tela de carregamento abre a recuperação; três travamentos seguidos também.
    for (const uint32_t t = millis(); millis() - t < 60; delay(10)) { hal::atualizar(); teclado::atualizar(); }
    if (teclado::apertada(13, 0)) ota::abrirRecuperacao(ota_comum::A_PESSOA);
    ota::aoIniciar();
    drives::iniciar();
    tela_boot::animar();
    const bool sd = hal::montarSD();
    if (sd) {
        Serial.printf("[sd] montado: %.2f GB\n", SD.totalBytes() / 1e9);
    } else {
        Serial.println("[sd] cartao nao montado: o sistema segue so com o C:");
    }
    drives::migrarDoCartao();  // uma vez: o que ficava no cartão em versões antigas
    arquivos::prepararEstrutura();
    tela_boot::animar();
    arquivos::limparTmp();
    arquivos::limparSobras();
    aup::recuperar();  // uma instalação de app que a falta de energia interrompeu
    tela_boot::animar();
    idioma::carregarInstalados();  // idiomas de pacote (/system/lang/), antes do idioma salvo
    config::carregar();  // idioma e fuso do aparelho
    inicio::noBoot();    // o que a pessoa escolheu para subir ao ligar
    desempenho::iniciar();
    registro::iniciar(g_motivo);  // o registro de uso e de travamentos (C:), já com o fuso
    if (memoria::defeito()) registro::evento("A RAM falhou no teste do boot");
    // Travou: a pessoa vê o que houve e religa pela chave, para tudo começar do zero.
    if (char d[48]; registro::travamento(d, sizeof(d))) tela_azul::mostrar(nullptr, d);
    ponteiro::iniciar();          // o mouse
    navegar::iniciar();           // atalhos do sistema
    bateria::iniciar();  // o registro da bateria (C:), antes do primeiro tick
    // Já durante a tela de carregamento (2026-12-19): se o Wi-Fi ficou ligado, começa a
    // conectar na rede salva ao alcance (9.2), e a procura de atualização (9.11) espera a
    // conexão numa tarefa à parte. O boot não espera nenhum dos dois.
    if (config::aparelho().wifiLigado) wifi::conectarSalvas();
    contas::carregar();
    contas::enxugar(nullptr);  // as pastas da conta são criadas quando ela entra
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
            if (previa) tela_setup::previa(previa);
        }
        conta = tela_login::executar();
    }
    for (;;) {
        contas::criarPastas(contas::conta(conta).id);
        contas::enxugar(contas::conta(conta).id);
        config::entrarNaConta(contas::conta(conta).id);
        Serial.printf("[sistema] entrou: %s\n", contas::conta(conta).id);
        registro::usuario(contas::conta(conta).nome);
        bluetooth::entrouConta(contas::conta(conta).id);
        registro::lugar("Área de trabalho");
        registro::evento("Entrou na conta");
        ota::confirmar();  // chegou numa conta: a versão nova deu certo
        memoria::imprimir("login");
        sistema::limparBloqueio();
        // O bloqueio abre por cima da tela em que a pessoa está e volta para ela.
        sistema::definirBloqueioNoLugar(tela_bloqueio::noLugar);
        sistema::apagarParaEntrar();  // a área de trabalho entra com fade-in de 0,5 s
        bool trocar = tela_area::executar(conta) == tela_area::Saida::TrocarConta;
        sistema::definirBloqueioNoLugar(nullptr);
        if (!trocar && sistema::trocaPendente()) {
            // Trocou de perfil na tela de bloqueio: as telas já saíram. Com o "Sair", os
            // programas são fechados de novo (os apps gravaram o estado ao sair).
            trocar = true;
            if (tela_bloqueio::fechouProgramas()) tela_energia::fecharProgramas(contas::conta(conta).id);
        }
        // Bloqueio pedido de onde ele não abre no lugar (o Aurium Remote).
        if (!trocar) trocar = tela_bloqueio::executar(conta) == tela_bloqueio::Saida::TrocarPerfil;
        if (trocar) {
            // Sem apps abertos ainda, não há o que avisar ("Tudo o que estiver aberto será
            // salvo" vem com a suspensão de apps, seção 7). Vai para a escolha de conta.
            Serial.println("[sistema] trocar de conta");
            registro::evento("Saiu da conta");
            radio::parar();
            bluetooth::entrouConta(nullptr);  // o celular e as mensagens são da conta
            campo::copiar("");  // o texto copiado é da conta
            registro::usuario("");
            registro::lugar("Escolha de conta");
            config::entrarNaConta(nullptr);  // a escolha de conta usa o idioma do aparelho
            conta = tela_login::executar();
        }
    }
}

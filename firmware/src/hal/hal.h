#pragma once
// HAL do Aurium: isola as diferenças entre o Cardputer clássico e o Cardputer-Adv
// (CLAUDE.md, seção 2). O resto do sistema só fala com estas funções.

#include <M5GFX.h>

namespace hal {

enum class Modelo { Desconhecido, Classico, Adv };

// Liga tela, teclado e alto-falante. Chamar uma vez, no começo do setup().
void iniciar();

// Atualiza botões e energia. Chamar a cada volta do loop.
void atualizar();

Modelo modelo();
const char* nomeModelo();

// A tela desenha direto na GRAM do ST7789, sem framebuffer (seção 6).
LovyanGFX& tela();
// Tudo o que se desenha vai para o sprite até desviar(nullptr) (ui/gaveta). Sem tick() no meio.
void desviar(LGFX_Sprite* s);
// O mouse (ui/ponteiro): avisa antes de cada retângulo desenhado ou lido na tela. escreverCru e lerCru
// falam direto com o painel, sem avisar nem respeitar o recorte, com os bytes na ordem da tela; só
// valem dentro do aviso ou de entre(), que segura a comunicação com a tela.
void aoDesenhar(void (*aviso)(int x, int y, int w, int h, bool leitura));
void entre(void (*fazer)());
void escreverCru(int x, int y, int w, int h, const uint16_t* px);
void lerCru(int x, int y, int w, int h, uint16_t* px);
void dormirTela();
void brilho(uint8_t valor);  // 0 a 255
void volume(uint8_t porcento);  // 0 a 100 (9.8)
void bip();
// Grava ~0,6 s e devolve a maior variação do som (-1 = o microfone não ligou).
int ouvirMicrofone();
// Desligam e ligam de novo cada parte (core/dispositivos).
void reiniciarTela();   // o painel volta vazio: redesenhar depois
bool telaResponde();    // escreve um pixel, lê de volta e o restaura
void reiniciarSom();
void reiniciarBateria();
bool tocouG0();         // um toque no botão da lateral (ao soltar)
void tom(int hz, int ms);  // troca o som que estiver tocando                     // um bip curto, para a pessoa ouvir o volume

// Bateria
int bateriaPorcento();     // 0 a 100, ou -1 se não der para ler
bool carregando();
int bateriaMv();

// Cartão SD. Os pinos ficam aqui porque podem mudar entre os modelos.
bool montarSD();
bool sdMontado();
// Um cartão montado que parou de responder continua "montado": sdResponde() lê um setor de verdade.
// sdFalhou(): ele funcionou desde que o aparelho ligou e deixou de funcionar.
bool sdResponde();
bool sdFalhou();
// Solta o cartão, religa a comunicação e monta de novo, sem reiniciar o aparelho. A energia do
// cartão não dá para cortar. Quem chama antes para quem está usando (core/dispositivos).
enum class EstadoSD : uint8_t { Montado, SemResposta, SemFormato };
EstadoSD reconectarSD();
// O cartão sem o sistema de arquivos, para o modo pendrive (core/usb_modo): cartaoSoltar() desmonta
// e devolve quantos setores de 512 bytes ele tem (0 = falhou, e o cartão continua montado);
// cartaoRetomar() monta de novo.
uint32_t cartaoSoltar();
void cartaoRetomar();
bool cartaoLer(uint32_t setor, void* b, uint32_t n);
bool cartaoGravar(uint32_t setor, const void* b, uint32_t n);

}  // namespace hal

#pragma once
// Texto suavizado sem caixa de fundo (CLAUDE.md, seção 5, "Textos e fontes").
//
// A tela não devolve os pixels, então o texto é montado num buffer pequeno do tamanho
// dele: o pedaço do fundo daquela área vai para o buffer, o texto é desenhado por cima
// com antialias e o buffer vai para a tela. O buffer é liberado logo em seguida.

#include <stdint.h>
#include "fundo.h"

namespace lgfx { inline namespace v1 { struct IFont; class LGFX_Sprite; } }

namespace texto {

// Sem Roboto 10 nem Medium 8 (2026-12-19): o menor texto do sistema é Roboto 12.
enum class Fonte : uint8_t { R12, R14, R18, R40, R22, P12, M12, M8, M34, U12, UB12, M14, R16, M16, M26 };  // P12 = Poppins Medium 12; M12 = Roboto Medium 12
// M34: Roboto Medium 34 só com algarismos, ":" e "-" (a hora da tela de bloqueio).
// U12 e UB12: Ubuntu Mono 12 e o negrito, só no Terminal (2026-12-21).
// M14, R16, M16: os estilos de texto (ui/estilo.h). M26: a hora do Status, só algarismos.
// M8: Roboto Medium 8 só com "F" e "n", para o indicador "Fn" das telas com caixa de texto.
enum class Alinha : uint8_t { Esquerda, Centro, Direita };

struct Caixa {
    int x = 0, y = 0, w = 0, h = 0;
};

// A fonte carregada, para quem desenha num buffer próprio (ex.: a barra superior).
const lgfx::IFont* fonte(Fonte f);

int largura(Fonte f, const char* utf8);
int altura(Fonte f);

// Desenha o texto com o topo em y. Em Centro, x é o centro; em Direita, x é onde termina.
// Devolve a área ocupada (para apagar depois com fundo::restaurar).
Caixa desenhar(const Fundo& fundo, Fonte f, const char* utf8, int x, int y, uint16_t cor,
               Alinha alinha = Alinha::Esquerda);

// O mesmo, mas apagando antes a área antiga (quando o texto muda de tamanho).
Caixa trocar(const Fundo& fundo, const Caixa& antiga, Fonte f, const char* utf8, int x, int y,
             uint16_t cor, Alinha alinha = Alinha::Esquerda);

// O buffer de quem desenha: o reservado, se couber nele, ou um novo. Soltar com deleteSprite().
bool papel(lgfx::LGFX_Sprite& s, int w, int h);

// Guarda um buffer do tamanho da barra superior enquanto a RAM vai ficar curta e picada (ouvindo
// rádio): sem ele, a barra e os textos sumiam da tela. Só a tarefa principal desenha.
void reservarPapel(bool sim);

// Uma faixa inteira de uma vez (fundo, texto e, se 'sombra' >= 0, a sombra de 1 px): não pisca.
// Em Centro e Direita, o texto fica no centro ou no fim da faixa. 'dy' desce o texto nela.
void faixa(const Fundo& fundo, Fonte f, const char* utf8, int x, int y, int w, int h, uint16_t cor,
           Alinha alinha = Alinha::Esquerda, int32_t sombra = -1, int dy = 0);

}  // namespace texto

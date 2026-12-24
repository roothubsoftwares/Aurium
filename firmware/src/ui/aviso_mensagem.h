#pragma once
// Chegou uma mensagem que dá para responder: uma faixa de 4 s embaixo da barra, por cima de
// qualquer tela. Espera a pessoa parar de digitar, e qualquer tecla a tira e segue para a tela de
// baixo. Opt + N com ela na tela (ou logo depois) abre a conversa.

namespace aviso_mensagem {

void verificar();  // a cada volta, só com a conta aberta e nada por cima (ui/navegar)
bool abrir();      // o Opt + N: true se havia uma conversa para abrir

}  // namespace aviso_mensagem

#pragma once
// Procura de atualização do sistema (9.11): uma vez a cada boot, assim que o Wi-Fi conecta,
// numa tarefa à parte (a tela de carregamento e o login não esperam por ela). Só procura,
// não baixa nada: se houver versão nova, liga o ícone de download da barra superior.

namespace atualizacao {

// Chamar no boot. Cria a tarefa, que espera o Wi-Fi (até 2 min) e procura uma vez.
void iniciar();

bool procurando();  // a procura do boot ainda não acabou (outra conexão TLS espera por ela)
bool disponivel();
bool conferida();          // a procura deu certo desde que o aparelho ligou
const char* versaoNova();  // "" se não houver

}  // namespace atualizacao

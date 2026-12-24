#pragma once
// Os dois drives (docs/PLANO_ARMAZENAMENTO.md, etapa 2):
//   C: a memória interna, um LittleFS na parte "spiffs" da flash (2,6 MB), sempre presente;
//   D: o cartão SD, opcional.
// O sistema continua usando os caminhos de sempre (/config/..., /usuarios/<conta>/...): de()
// escolhe o drive pelo começo do caminho. Ficam no C: as configurações do aparelho, os
// pacotes de idioma e, de cada conta, config/, tmp/ e sessao/. O resto vai para o D:.

#include <FS.h>

namespace drives {

// Monta o C: (formata na primeira vez). Chamar no boot, antes de ler qualquer configuração.
bool iniciar();
bool cMontado();
bool remontarC();  // desmonta e monta de novo; nunca formata
fs::FS& c();

// Copia para o C: o que, numa versão antiga, ficava no cartão (uma vez só, sem apagar o cartão).
void migrarDoCartao();

// O drive de um caminho, e se ele está disponível agora.
bool noC(const char* caminho);
fs::FS& de(const char* caminho);
bool montado(const char* caminho);

// Se o caminho existe, sem o aviso de erro que o exists() do LittleFS imprime quando não existe.
bool existe(const char* caminho);
inline bool existe(const String& c) { return existe(c.c_str()); }

// Move um arquivo, mesmo de um drive para o outro (copia e apaga).
bool mover(const char* origem, const char* destino);
bool copiar(const char* origem, const char* destino);

// Num disco escolhido (sem a rota por caminho): os apps podem estar em qualquer um dos dois.
bool existeEm(fs::FS& fs, const char* caminho);
bool copiarPasta(fs::FS& fo, const char* origem, fs::FS& fd, const char* destino);
bool apagarPasta(fs::FS& fs, const char* caminho);

// Apaga o C: inteiro (Recuperação, 9.12).
bool formatarC();

uint64_t cTotal();
uint64_t cUsado();

}  // namespace drives

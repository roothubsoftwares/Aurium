#pragma once
// Estrutura de pastas no SD (CLAUDE.md, seção 7.1).

namespace arquivos {

// Cria as pastas que faltarem (/system, /config, /apps, /usuarios, ...).
// Devolve false se o SD não estiver montado.
bool prepararEstrutura();

// Apaga o conteúdo das pastas tmp/ de todas as contas (são apagadas no boot, seção 7).
void limparTmp();
// Apaga o que uma queda de energia deixou em /cache: telas guardadas e downloads pela metade.
void limparSobras();

// Cria a pasta e as de cima que faltarem (o SD.mkdir só cria o último nível).
bool criarPastas(const char* caminho);

// Apaga uma pasta com tudo dentro.
bool apagarRecursivo(const char* caminho);

}  // namespace arquivos

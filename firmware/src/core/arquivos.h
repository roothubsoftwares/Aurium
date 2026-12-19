#pragma once
// Estrutura de pastas no SD (CLAUDE.md, seção 7.1).

namespace arquivos {

// Cria as pastas que faltarem (/system, /config, /apps, /usuarios, ...).
// Devolve false se o SD não estiver montado.
bool prepararEstrutura();

// Apaga o conteúdo das pastas tmp/ de todas as contas (são apagadas no boot, seção 7).
void limparTmp();

// Apaga uma pasta com tudo dentro.
bool apagarRecursivo(const char* caminho);

}  // namespace arquivos

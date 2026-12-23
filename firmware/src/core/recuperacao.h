#pragma once
// Restaurar o aparelho (CLAUDE.md, 9.12 e 10; 2026-12-23): só o sistema, ou apagar tudo. Usado
// pelas Configurações → Recuperação e pela instalação, quando acha dados de antes.

namespace recuperacao {

// Chamado durante o trabalho: quanto já foi (0 a 1) e o que está acontecendo (nullptr = igual).
using Passo = void (*)(float feito, const char* texto);

// Só o sistema: confere a imagem que está rodando, volta as configurações do aparelho e as
// preferências das contas ao padrão e apaga o que é temporário. Ficam as contas e as senhas,
// os apps e os dados deles, os documentos, as redes, o idioma, o fuso e o nome do aparelho.
// Com Wi-Fi, baixa de novo os pacotes do sistema. Falso = a imagem está com defeito (nada
// mudou). Quem chama reinicia.
bool restaurarSistema(Passo p);

// Tudo: contas, redes e o ID do Aurium Remote (NVS), a memória interna inteira e as pastas do
// Aurium no cartão. Outros arquivos do cartão ficam. Quem chama reinicia.
void apagarTudo(Passo p);

// Na instalação: há contas ou apps de uma instalação anterior nos discos? 'nome' recebe o nome
// da pasta da conta se houver uma só (senão, vazio).
bool dadosAnteriores(char* nome, unsigned tam);
// E as duas respostas: tirar só o que era do sistema antigo, ou tirar tudo dos dois discos
// (sem formatar: os idiomas em uso ficam).
void manterArquivos();
void apagarArquivos(Passo p);

}  // namespace recuperacao

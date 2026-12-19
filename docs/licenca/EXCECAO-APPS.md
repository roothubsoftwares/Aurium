# Exceção para Apps do Aurium OS — versão 1.0

> Tradução em português. A versão de referência é a em inglês, `EXCEPTION-APPS.md`; se houver diferença entre as duas, vale a em inglês.
> Texto aprovado pelo mantenedor, sem revisão de advogado.

Copyright (C) <ANO> <NOME DO TITULAR>

O Aurium OS é software livre: você pode redistribuí-lo e/ou modificá-lo sob os termos da GNU General Public License publicada pela Free Software Foundation, na versão 3 da Licença ou (a seu critério) em qualquer versão posterior.

Além disso, nos termos da seção 7 da GNU GPL versão 3, o titular concede a seguinte **permissão adicional**:

## 1. Definições

- **"Sistema"**: o Aurium OS, incluindo o núcleo, o interpretador Lua embutido e as bibliotecas que acompanham o sistema.
- **"API Pública"**: o conjunto de funções, módulos e eventos disponibilizados aos apps pelo interpretador Lua do Sistema e descritos na documentação oficial de desenvolvedores do Aurium OS, incluindo as funções de ciclo de vida (`on_start`, `on_suspend`, `on_resume`, `on_close`) e o formato do manifesto (`manifest.json`).
- **"App Aurium"**: um programa que atende a **todas** as condições abaixo:
  1. é escrito inteiramente em **Lua**, acompanhado apenas de arquivos de dados (imagens, sons, textos, traduções, manifesto);
  2. é executado pelo interpretador Lua do Sistema;
  3. interage com o Sistema **exclusivamente** pela API Pública;
  4. não contém, copia nem modifica código-fonte ou código-objeto do Sistema.

  **Não** são Apps Aurium: módulos nativos (em C, C++ ou outra linguagem compilada) carregados pelo Sistema, versões modificadas do Sistema e programas que incorporem partes do Sistema.

## 2. Permissão

Você pode criar, copiar, distribuir, vender e licenciar Apps Aurium sob os **termos que escolher**, inclusive licenças proprietárias, e o fato de um App Aurium ser executado pelo Sistema ou usar a API Pública **não** faz dele uma obra derivada do Sistema para os fins da GNU GPL.

## 3. O que esta exceção não muda

- O próprio Sistema continua sob a GNU GPL versão 3 ou posterior. Quem modificar ou distribuir o Sistema (inteiro ou em parte) continua obrigado a cumprir a GPL.
- Esta exceção não concede direitos sobre a marca "Aurium OS".
- Esta exceção não dispensa o App Aurium das regras de assinatura, permissões e publicação da loja oficial, que são regras técnicas do Sistema e não termos de licença.

## 4. Versões modificadas do Sistema

Se você modificar o Sistema, pode estender esta exceção à sua versão, mas não é obrigado. Se não quiser estendê-la, remova esta declaração da sua versão.

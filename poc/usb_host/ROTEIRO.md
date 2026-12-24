# Teclado e mouse na porta USB

Pergunta: a porta do Cardputer alimenta o receptor, e ele é reconhecido?

1. Compilar aqui: `python -m platformio run`.
2. Gravar **só a parte do sistema** (contas, C:, tabela e recuperação não mudam):
   `esptool --chip esp32s3 --port COM5 --after watchdog_reset write_flash 0x10000 .pio/build/cardputer/firmware.bin`
3. No aparelho, só com a bateria: tirar o cabo, ligar o adaptador OTG com o receptor e apertar Enter.
4. Desligar e ligar pela chave devolve a serial ao cabo.
5. Voltar o Aurium: em `firmware/`, `python -m platformio run -e cardputer -t upload`.

   Ou, para devolver exatamente o que estava no aparelho em 2026-12-23: gravar `.pio/aurium_do_aparelho.bin` em 0x10000 (como no passo 2).

**Resultado (2026-12-23, Cardputer clássico, adaptador OTG do mantenedor):** o receptor foi reconhecido; teclas, Ç, botões e movimento do mouse funcionaram.

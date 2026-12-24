# PlatformIO (extra_scripts): a gravação do sistema pelo cabo leva junto o programa de recuperação.
# Compilar antes: python -m platformio run -e recuperacao
import os
Import("env")

BIN = os.path.join(env.subst("$PROJECT_BUILD_DIR"), "recuperacao", "firmware.bin")
MAXIMO = 0xC0000  # o tamanho da parte "recupera" (particoes.csv)

if env["PIOENV"] == "cardputer":
    if os.path.isfile(BIN) and os.path.getsize(BIN) <= MAXIMO:
        env.Append(FLASH_EXTRA_IMAGES=[("0x490000", BIN)])
    else:
        print("AVISO: sem o programa de recuperacao. Rode: python -m platformio run -e recuperacao")

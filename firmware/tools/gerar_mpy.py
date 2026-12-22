"""Prepara o motor MicroPython do Aurium (o que o Makefile do ports/embed faz, sem precisar
de make): copia os fontes para firmware/lib/mpy e gera os cabeçalhos.

Rodar de novo ao mudar src/app/py/*.c (nomes novos) ou o mpconfigport.h.

Uso: python tools/gerar_mpy.py <pasta do micropython v1.26.1>
(git clone --depth 1 -b v1.26.1 https://github.com/micropython/micropython.git)
"""
import pathlib
import re
import shutil
import subprocess
import sys

AQUI = pathlib.Path(__file__).resolve().parents[1]   # firmware/
PORTA = AQUI / "src/app/py"
TOPO = pathlib.Path(sys.argv[1]).resolve()
LIB = AQUI / "lib" / "mpy"
GEN = LIB / "genhdr"
GCC = pathlib.Path.home() / ".platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-gcc.exe"
EXTRAS = ["extmod/modtime.c", "extmod/modrandom.c", "extmod/modjson.c",
          "shared/runtime/gchelper_generic.c"]
FLAGS = [f"-I{PORTA}", f"-I{LIB}", "-DNO_QSTR"]


def py(script, *args, saida=None):
    r = subprocess.run([sys.executable, str(TOPO / "py" / script), *map(str, args)],
                       check=True, cwd=AQUI, stdout=subprocess.PIPE if saida else None)
    if saida:
        saida.write_bytes(r.stdout)


shutil.rmtree(LIB, ignore_errors=True)
GEN.mkdir(parents=True)
(LIB / "py").mkdir()
for f in (TOPO / "py").glob("*.[ch]"):
    shutil.copy(f, LIB / "py")
for d in ("extmod", "shared/runtime"):
    (LIB / d).mkdir(parents=True, exist_ok=True)
    for f in (TOPO / d).glob("*.h"):
        shutil.copy(f, LIB / d)
for f in EXTRAS:
    shutil.copy(TOPO / f, LIB / f)
shutil.copy(TOPO / "LICENSE", LIB)
(LIB / "library.json").write_text(
    '{"name": "mpy", "version": "1.26.1", "build": {"srcDir": ".", "includeDir": ".", '
    '"flags": ["-I../../src/app/py", "-w"]}}')

py("makeversionhdr.py", GEN / "mpversion.h")
fontes = sorted((LIB / "py").glob("*.c")) + [LIB / f for f in EXTRAS] + sorted(PORTA.glob("*.c"))
fontes = [f.relative_to(AQUI).as_posix() for f in fontes]
i = GEN / "qstr.i.last"
with i.open("wb") as saida:
    for f in fontes:
        saida.write(subprocess.run([str(GCC), "-E", *FLAGS, f], check=True, cwd=AQUI, stdout=subprocess.PIPE).stdout)
for modo, pasta, junto in (("qstr", "qstr", "qstrdefs.collected.h"),
                           ("module", "module", "moduledefs.collected"),
                           ("root_pointer", "root_pointer", "root_pointers.collected")):
    py("makeqstrdefs.py", "split", modo, i, GEN / pasta, "_")
    py("makeqstrdefs.py", "cat", modo, "_", GEN / pasta, GEN / junto)

texto = (LIB / "py/qstrdefs.h").read_text() + (GEN / "qstrdefs.collected.h").read_text()
texto = re.sub(r"(?m)^Q\(.*\)", lambda m: f'"{m.group(0)}"', texto)
pre = subprocess.run([str(GCC), "-E", *FLAGS, "-"], input=texto.encode(), check=True, cwd=AQUI,
                     stdout=subprocess.PIPE).stdout.decode()
(GEN / "qstrdefs.preprocessed.h").write_text(re.sub(r'(?m)^"(Q\(.*\))"', r"\1", pre))
py("makeqstrdata.py", GEN / "qstrdefs.preprocessed.h", saida=GEN / "qstrdefs.generated.h")
py("makemoduledefs.py", GEN / "moduledefs.collected", saida=GEN / "moduledefs.h")
py("make_root_pointers.py", GEN / "root_pointers.collected", saida=GEN / "root_pointers.h")

# só os cabeçalhos finais ficam no repositório
i.unlink()
for pasta in ("qstr", "module", "root_pointer"):
    shutil.rmtree(GEN / pasta, ignore_errors=True)
for f in [GEN / "qstrdefs.collected.h", GEN / "qstrdefs.preprocessed.h", GEN / "moduledefs.collected", GEN / "root_pointers.collected", *GEN.glob("*.hash")]:
    f.unlink(missing_ok=True)
print("pronto:", len(fontes), "fontes")

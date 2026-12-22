"""Prepara o MicroPython para a prova de conceito (o que o Makefile do ports/embed faz,
sem precisar de make): copia os fontes para lib/mpy e gera os cabeçalhos.

Uso: python gerar.py <pasta do micropython v1.26.1>
"""
import pathlib
import re
import shutil
import subprocess
import sys

AQUI = pathlib.Path(__file__).resolve().parent
TOPO = pathlib.Path(sys.argv[1]).resolve()
LIB = AQUI / "lib" / "mpy"
GEN = LIB / "genhdr"
GCC = pathlib.Path.home() / ".platformio/packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-gcc.exe"
EXTRAS = ["extmod/modtime.c", "extmod/modrandom.c", "extmod/modjson.c",
          "shared/runtime/gchelper_generic.c"]
FLAGS = ["-DCOM_MPY", f"-I{AQUI / 'src'}", f"-I{LIB}", "-DNO_QSTR"]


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
    '"flags": ["-I../../src", "-w"]}}')

py("makeversionhdr.py", GEN / "mpversion.h")
fontes = sorted((LIB / "py").glob("*.c")) + [LIB / f for f in EXTRAS] + sorted((AQUI / "src").glob("*.c"))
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

# os programas de teste vão dentro do firmware
with (AQUI / "src/programas.h").open("w", encoding="utf-8", newline="\n") as h:
    h.write("// gerado por gerar.py\nstruct Programa { const char* nome; const char* fonte; };\n"
            "static const Programa PROGRAMAS[] = {\n")
    for p in sorted((AQUI / "programas").glob("*.py")):
        h.write(f'{{"{p.stem}", R"PYTHON({p.read_text(encoding="utf-8")})PYTHON"}},\n')
    h.write("};\n")
print("pronto:", len(fontes), "fontes")

"""Abre e fecha 30 vezes (acha vazamento) e mede no PC do envio do X ate o fim. Uso: python testar_ciclos.py [porta]"""
import pathlib, re, sys, time
import serial
s = serial.Serial()
s.port, s.baudrate, s.timeout, s.dtr, s.rts = sys.argv[1] if len(sys.argv) > 1 else "COM5", 115200, 0.005, False, False
s.open()
log, tempos, livres = [], [], []
resto = ""
def ate(marca, seg):
    """Devolve ate o fim da linha que tem a marca; o que sobra fica para a proxima chamada."""
    global resto
    fim = time.time() + seg
    while time.time() < fim:
        i = resto.find(marca)
        j = resto.find("\n", i) if i >= 0 else -1
        if j >= 0:
            t, resto = resto[:j + 1], resto[j + 1:]
            log.append(t)
            return t
        resto += s.read(s.in_waiting or 1).decode("utf-8", "replace")
    return ""
time.sleep(0.3); s.reset_input_buffer()
for i in range(30):
    n = (1, 2, 3, 4)[i % 4]
    s.write(b"r%d" % n); ate("lendo", 3); time.sleep(0.5)
    t0 = time.perf_counter(); s.write(b"x")
    a = ate("[fim]", 5); tempos.append((n, round((time.perf_counter() - t0) * 1000)))
    if "[fim]" not in a: print("NAO FECHOU", n); break
    b = ate("depois", 3)
    m = re.search(r"livre\s+(\d+)\s+maior bloco\s+(\d+)", b)
    livres.append(m.groups() if m else b)
print("X visto do PC (programa, ms):", tempos)
print("RAM (livre, maior bloco):", livres)
pathlib.Path(__file__).with_name("logs").joinpath(time.strftime("ciclos-%Y%m%d-%H%M%S.log")).write_text("".join(log), encoding="utf-8")

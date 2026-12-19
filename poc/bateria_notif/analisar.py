"""Lê os registros do Cardputer pela serial e estima o consumo de cada modo.

Uso:  python analisar.py COM5 [capacidade_mAh]

Para cada descarga (execução) mostra o modo, a duração, a queda de tensão por hora e
quanto ela gasta em relação ao modo "base". Com a capacidade da bateria, estima também
a corrente média, de forma grosseira (supõe que a faixa de 4,15 V a 3,50 V corresponde
a ~90% da carga). É uma estimativa: a tensão da bateria não cai em linha reta.
"""
import csv
import io
import statistics
import sys
import time
from pathlib import Path

import serial


def baixar(porta):
    s = serial.Serial(porta, 115200, timeout=1)
    time.sleep(0.5)
    s.reset_input_buffer()
    s.write(b"c")
    arquivos, atual, fim = {}, None, time.time() + 60
    while time.time() < fim:
        l = s.readline()
        if not l:
            if len(arquivos) == 2 and atual is None:
                break
            continue
        t = l.decode("utf-8", "replace").rstrip("\r\n")
        if t.startswith("=== INICIO "):
            atual = t[len("=== INICIO "):-4]
            arquivos[atual] = []
        elif t.startswith("=== FIM "):
            atual = None
        elif atual:
            arquivos[atual].append(t)
    s.close()
    return arquivos


def mediana(vs):
    return statistics.median(vs) if vs else 0


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    capacidade = float(sys.argv[2]) if len(sys.argv) > 2 else None
    arquivos = baixar(sys.argv[1])
    pasta = Path(__file__).parent / "logs"
    pasta.mkdir(exist_ok=True)
    for nome, linhas in arquivos.items():
        (pasta / Path(nome).name).write_text("\n".join(linhas) + "\n", encoding="utf-8")
    print(f"Arquivos salvos em {pasta}")

    linhas = [l for l in arquivos.get("/logs/poc_bateria.csv", []) if l and not l.startswith("#")]
    leitor = csv.DictReader(io.StringIO("\n".join(linhas)))
    execucoes = {}
    for r in leitor:
        try:
            execucoes.setdefault(r["execucao"], []).append(r)
        except KeyError:
            continue

    resultados = []
    for ex, rs in execucoes.items():
        rs = [r for r in rs if r.get("bateria_mv", "").lstrip("-").isdigit()]
        # Corta no momento em que o USB foi plugado de volta: a tensão sobe de repente
        # (mais de 40 mV acima do menor valor visto até ali).
        menor = None
        for i, r in enumerate(rs):
            v = int(r["bateria_mv"])
            if menor is not None and v > menor + 40 and i > 5:
                rs = rs[:i]
                break
            menor = v if menor is None else min(menor, v)
        if len(rs) < 15:
            continue  # testes curtos (plugado) não servem
        t = [int(r["tempo_s"]) for r in rs]
        mv = [int(r["bateria_mv"]) for r in rs]
        horas = (t[-1] - t[0]) / 3600
        inicio, fim = mediana(mv[:5]), mediana(mv[-5:])
        queda_h = (inicio - fim) / horas if horas > 0 else 0
        r0 = rs[-1]
        resultados.append({
            "execucao": ex, "modo": rs[0]["modo"], "horas": horas, "inicio": inicio, "fim": fim,
            "queda_h": queda_h, "notificacoes": int(r0["notificacoes"]),
            "desconexoes": int(r0["desconexoes"]),
            "ble_conectado_pct": 100 * sum(int(r["ble_conectado"]) for r in rs) / len(rs),
            "wifi_pct": 100 * sum(int(r["wifi_conectado"]) for r in rs) / len(rs),
        })

    if not resultados:
        print("Nenhuma descarga com pelo menos 15 minutos registrada.")
        return
    base = next((r["queda_h"] for r in resultados if r["modo"] == "base"), None)
    notifs = arquivos.get("/logs/poc_notif.csv", [])
    print("\n===== CONSUMO ESTIMADO =====")
    for r in resultados:
        rel = f"  {r['queda_h'] / base:.2f}x a base" if base else ""
        ma = ""
        if capacidade:
            frac_h = r["queda_h"] / 650 * 0.9  # 4,15 V -> 3,50 V ~ 90% da carga
            ma = f"  ~{capacidade * frac_h:.0f} mA medios (grosseiro)"
        print(f"[{r['modo']}] {r['horas']:.1f} h, {r['inicio']:.0f} -> {r['fim']:.0f} mV, "
              f"queda {r['queda_h']:.0f} mV/h{rel}{ma}")
        print(f"    BLE conectado {r['ble_conectado_pct']:.0f}% do tempo, Wi-Fi {r['wifi_pct']:.0f}%, "
              f"{r['notificacoes']} notificacoes, {r['desconexoes']} quedas de conexao")
    print(f"\nNotificacoes registradas no total: {max(0, len(notifs) - 1)}")


if __name__ == "__main__":
    main()

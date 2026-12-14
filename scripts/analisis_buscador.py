#!/usr/bin/env python3
"""Analisis de rendimiento de la cache del Buscador SistOpe.

Lo invoca automaticamente el MENU PRINCIPAL (opcion 9) al cerrar el buscador:

    python3 scripts/analisis_buscador.py <PATH_LOG_BUSCADOR> <PATH_GRAFICOS_BUSCADOR>

Lee el log de consultas (JSONL: un objeto JSON por linea) y compara, para
cada consulta que se respondio al menos una vez desde el MOTOR y otra desde
la CACHE, el tiempo total promedio percibido por el buscador en cada caso.

Genera (sin mostrar ventanas):
    rendimiento_cache.png   barras Motor vs Cache por consulta (tiempos reales)
y muestra un resumen por pantalla.
"""

import json
import os
import sys
from collections import OrderedDict
from datetime import datetime

import matplotlib

matplotlib.use("Agg")  # solo archivos PNG, nunca abre una ventana
import matplotlib.pyplot as plt  # noqa: E402

CAMPOS = ("fecha", "pid", "query", "origen", "tiempo_cache_ms",
          "tiempo_motor_ms", "tiempo_total_ms", "cantidad_resultados")
MAX_CONSULTAS_GRAFICO = 12   # las mas recientes, para que el grafico sea legible


def normalizar(consulta):
    """Misma idea que la clave de la cache: minusculas y espacios simples."""
    return " ".join(consulta.lower().split())


def leer_log(ruta):
    registros, invalidas = [], 0
    with open(ruta, encoding="utf-8") as archivo:
        for numero, linea in enumerate(archivo, 1):
            linea = linea.strip()
            if not linea:
                continue
            try:
                r = json.loads(linea)
                if not all(c in r for c in CAMPOS):
                    raise ValueError("faltan campos")
                if r["origen"] not in ("CACHE", "MOTOR_BUSQUEDA"):
                    raise ValueError("origen desconocido")
                float(r["tiempo_total_ms"])
                registros.append(r)
            except (ValueError, TypeError) as e:
                invalidas += 1
                print(f"[ADVERTENCIA] Linea {numero} del log ignorada: {e}")
    return registros, invalidas


def promedio(valores):
    return sum(valores) / len(valores) if valores else 0.0


def main():
    if len(sys.argv) != 3:
        print("Uso: analisis_buscador.py <log_jsonl> <carpeta_graficos>")
        return 1
    ruta_log, carpeta = sys.argv[1], sys.argv[2]

    if not os.path.isfile(ruta_log):
        print(f"[ERROR] No existe el log de consultas: {ruta_log}")
        print("        Realice consultas en el buscador para generarlo.")
        return 2
    try:
        registros, invalidas = leer_log(ruta_log)
    except OSError as e:
        print(f"[ERROR] No se pudo leer el log: {e}")
        return 2
    if not registros:
        print("[ERROR] El log no tiene consultas validas todavia.")
        return 2

    # Agrupar por consulta (en orden de primera aparicion)
    grupos = OrderedDict()
    for r in registros:
        g = grupos.setdefault(normalizar(r["query"]), {"MOTOR_BUSQUEDA": [], "CACHE": []})
        g[r["origen"]].append(float(r["tiempo_total_ms"]))

    hits = sum(1 for r in registros if r["origen"] == "CACHE")
    misses = len(registros) - hits
    motor_total = [float(r["tiempo_total_ms"]) for r in registros if r["origen"] == "MOTOR_BUSQUEDA"]
    cache_total = [float(r["tiempo_total_ms"]) for r in registros if r["origen"] == "CACHE"]

    print("--------------------------------------------------")
    print(f"Log analizado      : {ruta_log}")
    print(f"Consultas          : {len(registros)}  (lineas invalidas: {invalidas})")
    print(f"CACHE HIT / MISS   : {hits} / {misses}  (tasa de acierto {100 * hits / len(registros):.1f} %)")
    print(f"Tiempo total prom. : motor {promedio(motor_total):.3f} ms | cache {promedio(cache_total):.3f} ms")

    comparables = [(q, g) for q, g in grupos.items() if g["MOTOR_BUSQUEDA"] and g["CACHE"]]
    if not comparables:
        print("No hay consultas repetidas mientras estaban en cache: repita una consulta")
        print("para poder comparar tiempos. No se genero el grafico.")
        return 0
    comparables = comparables[-MAX_CONSULTAS_GRAFICO:]

    etiquetas = [q if len(q) <= 22 else q[:20] + "…" for q, _ in comparables]
    t_motor = [promedio(g["MOTOR_BUSQUEDA"]) for _, g in comparables]
    t_cache = [promedio(g["CACHE"]) for _, g in comparables]

    os.makedirs(carpeta, exist_ok=True)
    fig, ax = plt.subplots(figsize=(max(7, 1.1 * len(comparables) + 3), 5))
    x = range(len(comparables))
    ancho = 0.38
    b1 = ax.bar([i - ancho / 2 for i in x], t_motor, ancho, label="Motor (CACHE MISS)", color="#1f77b4")
    b2 = ax.bar([i + ancho / 2 for i in x], t_cache, ancho, label="Caché (CACHE HIT)", color="#ff7f0e")
    ax.bar_label(b1, fmt="%.2f", fontsize=8, padding=2)
    ax.bar_label(b2, fmt="%.2f", fontsize=8, padding=2)
    ax.set_xlim(-0.75, len(comparables) - 0.25)   # barras de ancho razonable aunque sean pocas
    ax.set_xticks(list(x))
    ax.set_xticklabels(etiquetas, rotation=30, ha="right")
    ax.set_xlabel("Consulta")
    ax.set_ylabel("Tiempo total percibido por el buscador (ms)")
    ax.set_title("Rendimiento del buscador: motor vs caché\n"
                 f"{len(registros)} consultas registradas · generado {datetime.now():%Y-%m-%d %H:%M}")
    ax.legend()
    ax.grid(axis="y", alpha=0.3)
    fig.tight_layout()
    salida = os.path.join(carpeta, "rendimiento_cache.png")
    fig.savefig(salida, dpi=120)
    plt.close(fig)

    print(f"Consultas comparadas: {len(comparables)}")
    for q, tm, tc in zip([q for q, _ in comparables], t_motor, t_cache):
        veces = f"{tm / tc:.1f}x" if tc > 0 else "-"
        print(f"  {q[:30]:<30}  motor {tm:9.3f} ms   cache {tc:8.3f} ms   ({veces} mas rapida)")
    print(f"Grafico guardado en: {salida}")
    print("--------------------------------------------------")
    return 0


if __name__ == "__main__":
    sys.exit(main())

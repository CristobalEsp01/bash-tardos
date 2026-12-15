#!/usr/bin/env python3
"""Analisis de rendimiento del procesamiento paralelo del indice invertido.

Lo invoca automaticamente el coordinador C++ (bin/rendimiento) al terminar las
ejecuciones para CANT_THREADS = {1, 2, 4, 8, 16}:

    python3 scripts/analisis_rendimiento.py <PATH_LOG_RENDIMIENTO> <PATH_GRAFICOS_RENDIMIENTO>

Genera en la carpeta de salida (sin mostrar ventanas):
    01_tiempo_vs_threads.png         (obligatorio: Tiempo total vs. Threads)
    02_speedup_vs_threads.png        (complementario: Speedup S_p = T_1 / T_p)
    03_productividad_vs_threads.png  (complementario: Productividad = libros / T_p)
"""

import csv
import os
import sys
from datetime import datetime

import matplotlib

matplotlib.use("Agg")  # solo archivos PNG, nunca abre una ventana
import matplotlib.pyplot as plt  # noqa: E402

COLUMNAS = ("id", "inicio", "termino", "threads", "libros", "tiempo_s")


def leer_log(ruta):
    registros = []
    with open(ruta, encoding="utf-8", newline="") as archivo:
        lector = csv.DictReader(archivo, delimiter=";")
        if not lector.fieldnames or not all(col in lector.fieldnames for col in COLUMNAS):
            raise ValueError("El archivo de log no tiene las columnas esperadas.")
        for numero, fila in enumerate(lector, start=2):
            try:
                registros.append({
                    "id": int(fila["id"]),
                    "inicio": fila["inicio"].strip(),
                    "termino": fila["termino"].strip(),
                    "threads": int(fila["threads"]),
                    "libros": int(fila["libros"]),
                    "tiempo_s": float(fila["tiempo_s"]),
                })
            except (ValueError, TypeError, KeyError) as exc:
                print(f"[ADVERTENCIA] Fila {numero} ignorada: {exc}")
    registros.sort(key=lambda r: r["threads"])
    return registros


def main():
    if len(sys.argv) != 3:
        print("Uso: analisis_rendimiento.py <log_csv> <carpeta_graficos>")
        return 1

    ruta_log, carpeta = sys.argv[1], sys.argv[2]
    if not os.path.isfile(ruta_log):
        print(f"[ERROR] No existe el log de rendimiento: {ruta_log}")
        return 2

    try:
        registros = leer_log(ruta_log)
    except (OSError, ValueError) as exc:
        print(f"[ERROR] No se pudo leer el log: {exc}")
        return 2

    if not registros:
        print("[ERROR] El log de rendimiento no contiene registros validos.")
        return 2

    base = next((r for r in registros if r["threads"] == 1), registros[0])
    t_base = base["tiempo_s"]

    threads = [r["threads"] for r in registros]
    tiempos = [r["tiempo_s"] for r in registros]
    libros = [r["libros"] for r in registros]
    speedup = [(t_base / t) if t > 0 else 0.0 for t in tiempos]
    productividad = [(lib / t) if t > 0 else 0.0 for lib, t in zip(libros, tiempos)]

    os.makedirs(carpeta, exist_ok=True)
    fecha_actual = datetime.now().strftime("%Y-%m-%d %H:%M")
    etiquetas_x = [str(th) for th in threads]
    pos_x = list(range(len(threads)))

    # 1. Grafico obligatorio: Tiempo total vs Cantidad de threads
    fig, ax = plt.subplots(figsize=(8, 5))
    ax.plot(pos_x, tiempos, marker="o", linewidth=2.2, color="#1f77b4", label="Tiempo real (s)")
    for i, t in enumerate(tiempos):
        ax.annotate(f"{t:.3f} s", (pos_x[i], t), textcoords="offset points",
                    xytext=(0, 8), ha="center", fontsize=9)
    mejor_idx = min(range(len(tiempos)), key=lambda i: tiempos[i])
    ax.scatter([pos_x[mejor_idx]], [tiempos[mejor_idx]], color="#d62728", zorder=5,
               s=70, label=f"Menor tiempo ({threads[mejor_idx]} threads: {tiempos[mejor_idx]:.3f} s)")
    ax.set_xticks(pos_x)
    ax.set_xticklabels(etiquetas_x)
    ax.set_ylim(0, max(tiempos) * 1.18)
    ax.set_xlabel("Cantidad de threads (N_THREADS)")
    ax.set_ylabel("Tiempo total de construccion (s)")
    ax.set_title(f"Rendimiento del indice invertido: Tiempo vs. Threads\n"
                 f"{libros[0]} libros procesados · generado {fecha_actual}")
    ax.grid(True, alpha=0.3)
    ax.legend()
    fig.tight_layout()
    ruta_g1 = os.path.join(carpeta, "01_tiempo_vs_threads.png")
    fig.savefig(ruta_g1, dpi=120)
    plt.close(fig)

    # 2. Grafico complementario: Speedup S_p = T_1 / T_p
    fig, ax = plt.subplots(figsize=(8, 5))
    ax.plot(pos_x, speedup, marker="s", linewidth=2.2, color="#2ca02c", label="Speedup real (T1 / Tp)")
    ax.plot(pos_x, threads, linestyle="--", linewidth=1.5, color="#7f7f7f", label="Speedup lineal ideal")
    for i, sp in enumerate(speedup):
        ax.annotate(f"{sp:.2f}x", (pos_x[i], sp), textcoords="offset points",
                    xytext=(0, 8), ha="center", fontsize=9)
    ax.set_xticks(pos_x)
    ax.set_xticklabels(etiquetas_x)
    ax.set_ylim(0, max(max(speedup), max(threads)) * 1.15)
    ax.set_xlabel("Cantidad de threads (N_THREADS)")
    ax.set_ylabel("Speedup (T1 / Tp)")
    ax.set_title(f"Aceleracion (Speedup) del indice invertido\n"
                 f"Tiempo base T1 = {t_base:.3f} s · generado {fecha_actual}")
    ax.grid(True, alpha=0.3)
    ax.legend()
    fig.tight_layout()
    ruta_g2 = os.path.join(carpeta, "02_speedup_vs_threads.png")
    fig.savefig(ruta_g2, dpi=120)
    plt.close(fig)

    # 3. Grafico complementario: Productividad = libros / tiempo
    fig, ax = plt.subplots(figsize=(8, 5))
    barras = ax.bar(pos_x, productividad, width=0.5, color="#ff7f0e")
    ax.bar_label(barras, fmt="%.1f", fontsize=9, padding=3)
    ax.set_xticks(pos_x)
    ax.set_xticklabels(etiquetas_x)
    ax.set_ylim(0, max(productividad) * 1.18)
    ax.set_xlabel("Cantidad de threads (N_THREADS)")
    ax.set_ylabel("Productividad (libros / segundo)")
    ax.set_title(f"Productividad del indice invertido por cantidad de threads\n"
                 f"{libros[0]} libros procesados · generado {fecha_actual}")
    ax.grid(axis="y", alpha=0.3)
    fig.tight_layout()
    ruta_g3 = os.path.join(carpeta, "03_productividad_vs_threads.png")
    fig.savefig(ruta_g3, dpi=120)
    plt.close(fig)

    print("----------------------------------------------------------------------")
    print(f"{'Threads':>7} | {'Libros':>6} | {'Tiempo (s)':>10} | {'Speedup':>8} | {'Prod. (lib/s)':>13}")
    print("----------------------------------------------------------------------")
    for th, lib, t, sp, pr in zip(threads, libros, tiempos, speedup, productividad):
        print(f"{th:>7} | {lib:>6} | {t:>10.4f} | {sp:>7.2f}x | {pr:>13.2f}")
    print("----------------------------------------------------------------------")
    print(f"Graficos generados en: {carpeta}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
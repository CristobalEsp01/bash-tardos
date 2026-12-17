#!/usr/bin/env python3
"""Estadisticas del juego multiplayer BAJO / MEDIO / ALTO.

Lo invoca automaticamente el MENU PRINCIPAL (opcion 11):

    python3 scripts/estadisticas_juego.py <PATH_LOG_JUEGO> <PATH_GRAFICOS_JUEGO>

Lee el log que escribe bin/servidor (formato de la Entrega 4):
    id_partida;fecha_hora;jugador;equipo;evento;info
valida cada linea, identifica partidas, jugadores, equipos, acciones y
resultados, calcula las estadisticas y genera TODOS los graficos PNG en una
sola ejecucion (sin abrir ventanas):

    01_jugadores_por_equipo.png    barras agrupadas  jugadores unicos por equipo y partida
    02_partidas_ganadas.png        torta             victorias por equipo (y empates)
    03_duracion_partidas.png       lineas            duracion de cada partida y promedio
    04_jugadas.png                 barras            frecuencia de BAJO / MEDIO / ALTO por jugador
    05_tiempo_respuesta.png        violin            tiempo desde el inicio del turno hasta la jugada
    06_victorias_por_jugador.png   barras            partidas jugadas, ganadas y % de victorias
"""

import os
import sys
from collections import Counter, OrderedDict, defaultdict
from datetime import datetime

import matplotlib

matplotlib.use("Agg")  # solo archivos PNG, nunca abre una ventana
import matplotlib.pyplot as plt  # noqa: E402

ENCABEZADO = "id_partida;fecha_hora;jugador;equipo;evento;info"
EVENTOS = {"CONECTA", "ASIGNA_EQUIPO", "INICIO_PARTIDA", "TURNO", "RONDAS", "ELIGE",
           "RONDA_RESUELTA", "ESTADO", "FIN_PARTIDA", "DESCONECTA", "ERROR_CONEXION"}
JUGADAS = ("BAJO", "MEDIO", "ALTO")
EQUIPOS = ("EquipoA", "EquipoB")
COLOR_EQUIPO = {"EquipoA": "#1f77b4", "EquipoB": "#ff7f0e", "EMPATE": "#9e9e9e"}
COLOR_JUGADA = {"BAJO": "#2ca02c", "MEDIO": "#1f77b4", "ALTO": "#d62728"}


# ---------------------------------------------------------------------------
# Lectura y validacion
# ---------------------------------------------------------------------------
def leer_log(ruta):
    """Devuelve (eventos validos, lista de problemas). Cada evento es un dict."""
    eventos, problemas = [], []
    with open(ruta, encoding="utf-8") as archivo:
        for n, linea in enumerate(archivo, 1):
            linea = linea.rstrip("\r\n")
            if not linea.strip() or linea == ENCABEZADO:
                continue
            campos = linea.split(";", 5)
            if len(campos) != 6:
                problemas.append(f"linea {n}: se esperaban 6 campos (id_partida;fecha_hora;jugador;equipo;evento;info)")
                continue
            id_txt, fecha_txt, jugador, equipo, evento, info = campos
            try:
                id_partida = int(id_txt)
                fecha = datetime.strptime(fecha_txt, "%Y-%m-%d %H:%M:%S.%f")
            except ValueError:
                problemas.append(f"linea {n}: id_partida o fecha_hora invalidos")
                continue
            if evento not in EVENTOS:
                problemas.append(f"linea {n}: evento desconocido '{evento}'")
                continue
            eventos.append({"linea": n, "partida": id_partida, "fecha": fecha, "jugador": jugador,
                            "equipo": equipo, "evento": evento, "info": info})
    return eventos, problemas


def datos_clave(info):
    """'ronda=1,puntos=5,total=8,...' -> {'ronda': '1', 'puntos': '5', 'total': '8'}"""
    resultado = {}
    for parte in info.split(","):
        if "=" in parte:
            k, v = parte.split("=", 1)
            resultado[k.strip()] = v.strip()
    return resultado


def armar_partidas(eventos):
    """Agrupa los eventos por id_partida y calcula los datos de cada partida."""
    por_id = OrderedDict()
    for e in eventos:
        por_id.setdefault(e["partida"], []).append(e)

    partidas = []
    for pid, evs in por_id.items():
        p = {"id": pid, "equipos": defaultdict(set), "inicio": None, "fin": None, "ganador": None,
             "puntos": {}, "rondas_config": None, "rondas_jugadas": 0, "interrumpida": False,
             "abandono": None, "jugadas": [], "respuestas": [], "puntaje_jugador": {}}
        turno_abierto = {}       # (jugador, ronda) -> fecha del TURNO
        fin_visto = False
        for e in evs:
            ev, info = e["evento"], e["info"]
            if ev == "ASIGNA_EQUIPO" and e["equipo"] in EQUIPOS:
                p["equipos"][e["equipo"]].add(e["jugador"])
            elif ev == "INICIO_PARTIDA":
                p["inicio"] = e["fecha"]
                p["rondas_config"] = int(datos_clave(info).get("rondas", 0)) or None
            elif ev == "TURNO":
                ronda = datos_clave(info).get("ronda")
                turno_abierto[(e["jugador"], ronda)] = e["fecha"]
            elif ev == "ELIGE":
                jugada = info.split(",")[0]
                ronda = datos_clave(info).get("ronda")
                if jugada in JUGADAS:
                    p["jugadas"].append((e["jugador"], jugada))
                inicio_turno = turno_abierto.pop((e["jugador"], ronda), None)
                if inicio_turno is not None:
                    p["respuestas"].append((e["jugador"], (e["fecha"] - inicio_turno).total_seconds()))
            elif ev == "RONDA_RESUELTA":
                d = datos_clave(info)
                p["rondas_jugadas"] = max(p["rondas_jugadas"], int(d.get("ronda", 0)))
                p["puntaje_jugador"][e["jugador"]] = int(d.get("total", 0))
            elif ev == "DESCONECTA" and not fin_visto and p["inicio"] is not None:
                p["interrumpida"] = True        # se fue alguien con la partida en curso
                p["abandono"] = e["jugador"]
            elif ev == "FIN_PARTIDA":
                fin_visto = True
                p["fin"] = e["fecha"]
                d = datos_clave(info)
                p["ganador"] = d.get("ganador")
                p["puntos"] = {eq: int(d[eq]) for eq in EQUIPOS if eq in d}
        p["terminada"] = p["inicio"] is not None and p["fin"] is not None
        p["duracion"] = (p["fin"] - p["inicio"]).total_seconds() if p["terminada"] else None
        partidas.append(p)
    return partidas


# ---------------------------------------------------------------------------
# Graficos
# ---------------------------------------------------------------------------
def guardar(fig, carpeta, nombre, generados):
    ruta = os.path.join(carpeta, nombre)
    fig.tight_layout()
    fig.savefig(ruta, dpi=120)
    plt.close(fig)
    generados.append(ruta)


def etiqueta_partida(p):
    return f"#{p['id']}" + (" (int.)" if p["interrumpida"] else "")


def g1_jugadores_por_equipo(partidas, carpeta, generados):
    con_equipos = [p for p in partidas if p["equipos"]]
    if not con_equipos:
        return "faltan eventos ASIGNA_EQUIPO"
    fig, ax = plt.subplots(figsize=(max(8, 0.75 * len(con_equipos) + 3), 5))
    x = list(range(len(con_equipos)))
    ancho = 0.38
    for k, eq in enumerate(EQUIPOS):
        valores = [len(p["equipos"].get(eq, ())) for p in con_equipos]
        barras = ax.bar([i + (k - 0.5) * ancho for i in x], valores, ancho, label=eq, color=COLOR_EQUIPO[eq])
        ax.bar_label(barras, fontsize=8, padding=2)
    ax.set_xticks(x)
    ax.set_xticklabels([etiqueta_partida(p) for p in con_equipos])
    ax.set_xlabel("Partida (id_partida)")
    ax.set_ylabel("Jugadores únicos (cantidad)")
    ax.set_ylim(0, max(len(v) for p in con_equipos for v in p["equipos"].values()) + 1)
    ax.yaxis.get_major_locator().set_params(integer=True)
    ax.set_title("Estadística 1 · Jugadores por equipo y partida")
    ax.legend(title="Equipo")
    ax.grid(axis="y", alpha=0.3)
    guardar(fig, carpeta, "01_jugadores_por_equipo.png", generados)
    return None


def g2_partidas_ganadas(partidas, carpeta, generados):
    terminadas = [p for p in partidas if p["terminada"] and p["ganador"]]
    if not terminadas:
        return "no hay partidas con FIN_PARTIDA"
    conteo = Counter(p["ganador"] for p in terminadas)
    etiquetas = [k for k in ("EquipoA", "EquipoB", "EMPATE") if conteo.get(k)]
    valores = [conteo[k] for k in etiquetas]
    fig, ax = plt.subplots(figsize=(6.5, 5.5))
    ax.pie(valores, labels=[f"{k}\n{v} partidas" for k, v in zip(etiquetas, valores)],
           colors=[COLOR_EQUIPO[k] for k in etiquetas], autopct="%1.1f %%", startangle=90,
           wedgeprops={"edgecolor": "white"}, textprops={"fontsize": 10})
    interrumpidas = sum(1 for p in terminadas if p["interrumpida"])
    detalle = f" ({interrumpidas} interrumpida, decidida por puntos)" if interrumpidas else ""
    ax.set_title(f"Estadística 2 · Partidas ganadas por equipo\n{len(terminadas)} partidas con resultado{detalle}")
    ax.axis("equal")
    guardar(fig, carpeta, "02_partidas_ganadas.png", generados)
    return None


def g3_duracion(partidas, carpeta, generados):
    terminadas = [p for p in partidas if p["terminada"]]
    if not terminadas:
        return "no hay partidas con INICIO_PARTIDA y FIN_PARTIDA"
    duraciones = [p["duracion"] for p in terminadas]
    completas = [p["duracion"] for p in terminadas if not p["interrumpida"]] or duraciones
    promedio = sum(completas) / len(completas)   # las interrumpidas no representan una partida normal
    fig, ax = plt.subplots(figsize=(max(8, 0.7 * len(terminadas) + 3), 5))
    x = list(range(len(terminadas)))
    ax.plot(x, duraciones, marker="o", linewidth=2, color="#1f77b4", label="Duración de la partida")
    for i, p in enumerate(terminadas):
        ax.annotate(f"{p['duracion']:.1f} s\n{p['rondas_jugadas']} r.", (i, p["duracion"]),
                    textcoords="offset points", xytext=(0, 7), ha="center", fontsize=8)
        if p["interrumpida"]:
            ax.scatter([i], [p["duracion"]], s=110, facecolors="none", edgecolors="#d62728",
                       linewidths=2, zorder=5, label="Interrumpida (abandono)")
    ax.axhline(promedio, linestyle="--", color="#7f7f7f",
               label=f"Promedio partidas completas: {promedio:.1f} s")
    ax.set_xticks(x)
    ax.set_xticklabels([f"#{p['id']}" for p in terminadas])
    ax.set_ylim(0, max(duraciones) * 1.25)
    ax.set_xlabel("Partida (id_partida)")
    ax.set_ylabel("Duración (segundos)")
    ax.set_title("Estadística 3 · Duración de las partidas (INICIO_PARTIDA → FIN_PARTIDA)\n"
                 "r. = rondas jugadas")
    ax.legend()
    ax.grid(alpha=0.3)
    guardar(fig, carpeta, "03_duracion_partidas.png", generados)
    return None


def g4_jugadas(partidas, carpeta, generados):
    jugadas = [j for p in partidas for j in p["jugadas"]]
    if not jugadas:
        return "faltan eventos ELIGE"
    jugadores = sorted({j for j, _ in jugadas})
    por_jugador = {j: Counter(t for q, t in jugadas if q == j) for j in jugadores}
    total = Counter(t for _, t in jugadas)
    fig, ax = plt.subplots(figsize=(max(8, 1.2 * len(jugadores) + 3), 5))
    x = list(range(len(jugadores)))
    ancho = 0.27
    for k, t in enumerate(JUGADAS):
        valores = [por_jugador[j][t] for j in jugadores]
        barras = ax.bar([i + (k - 1) * ancho for i in x], valores, ancho, color=COLOR_JUGADA[t],
                        label=f"{t} (total {total[t]}, {100 * total[t] / len(jugadas):.0f} %)")
        ax.bar_label(barras, fontsize=8, padding=1)
    ax.set_xticks(x)
    ax.set_xticklabels(jugadores)
    ax.set_xlabel("Jugador")
    ax.set_ylabel("Cantidad de jugadas")
    ax.yaxis.get_major_locator().set_params(integer=True)
    ax.set_title(f"Estadística 4 · Resultados de la acción ELIGE: frecuencia de cada jugada\n"
                 f"{len(jugadas)} jugadas en {len(partidas)} partidas")
    ax.legend(title="Jugada")
    ax.grid(axis="y", alpha=0.3)
    guardar(fig, carpeta, "04_jugadas.png", generados)
    return None


def g5_tiempo_respuesta(partidas, carpeta, generados):
    respuestas = [r for p in partidas for r in p["respuestas"]]
    if not respuestas:
        return "faltan pares TURNO -> ELIGE"
    jugadores = sorted({j for j, _ in respuestas})
    datos = [[s for q, s in respuestas if q == j] for j in jugadores]
    fig, ax = plt.subplots(figsize=(max(8, 1.2 * len(jugadores) + 3), 5.2))
    partes = ax.violinplot(datos, showmedians=True, showextrema=True)
    for cuerpo in partes["bodies"]:
        cuerpo.set_facecolor("#1f77b4")
        cuerpo.set_alpha(0.45)
    for i, d in enumerate(datos, 1):
        mediana = sorted(d)[len(d) // 2]
        ax.annotate(f"med. {mediana:.2f} s\nn={len(d)}", (i, max(d)), textcoords="offset points",
                    xytext=(0, 6), ha="center", fontsize=8)
    ax.set_xticks(range(1, len(jugadores) + 1))
    ax.set_xticklabels(jugadores)
    ax.set_ylim(0, max(max(d) for d in datos) * 1.25)
    ax.set_xlabel("Jugador")
    ax.set_ylabel("Tiempo de respuesta (segundos)")
    ax.set_title("Estadística 5 · Tiempo de respuesta de los jugadores\n"
                 "(hora de ELIGE − hora de inicio de su TURNO; línea = mediana)")
    ax.grid(axis="y", alpha=0.3)
    guardar(fig, carpeta, "05_tiempo_respuesta.png", generados)
    return None


def g6_victorias_por_jugador(partidas, carpeta, generados):
    terminadas = [p for p in partidas if p["terminada"] and p["equipos"]]
    if not terminadas:
        return "no hay partidas finalizadas con equipos asignados"
    jugadas_por, ganadas_por = Counter(), Counter()
    for p in terminadas:
        for eq, miembros in p["equipos"].items():
            for j in miembros:
                jugadas_por[j] += 1
                if p["ganador"] == eq:
                    ganadas_por[j] += 1
    jugadores = sorted(jugadas_por, key=lambda j: (-ganadas_por[j] / jugadas_por[j], j))
    fig, ax = plt.subplots(figsize=(max(8, 1.2 * len(jugadores) + 3), 5))
    x = list(range(len(jugadores)))
    ancho = 0.38
    b1 = ax.bar([i - ancho / 2 for i in x], [jugadas_por[j] for j in jugadores], ancho,
                color="#c7c7c7", label="Partidas jugadas")
    b2 = ax.bar([i + ancho / 2 for i in x], [ganadas_por[j] for j in jugadores], ancho,
                color="#2ca02c", label="Partidas ganadas")
    ax.bar_label(b1, fontsize=8, padding=1)
    ax.bar_label(b2, labels=[f"{ganadas_por[j]} ({100 * ganadas_por[j] / jugadas_por[j]:.0f} %)"
                             for j in jugadores], fontsize=8, padding=1)
    ax.set_xticks(x)
    ax.set_xticklabels(jugadores)
    ax.set_ylim(0, max(jugadas_por.values()) + 1.5)
    ax.yaxis.get_major_locator().set_params(integer=True)
    ax.set_xlabel("Jugador (ordenados por % de victorias)")
    ax.set_ylabel("Cantidad de partidas")
    ax.set_title("Estadística 6 · Partidas jugadas y ganadas por jugador")
    ax.legend()
    ax.grid(axis="y", alpha=0.3)
    guardar(fig, carpeta, "06_victorias_por_jugador.png", generados)
    return None


# ---------------------------------------------------------------------------
def main():
    if len(sys.argv) != 3:
        print("Uso: estadisticas_juego.py <log_del_juego> <carpeta_graficos>")
        return 1
    ruta_log, carpeta = sys.argv[1], sys.argv[2]
    if not os.path.isfile(ruta_log):
        print(f"[ERROR] No existe el log del juego: {ruta_log}")
        return 2
    try:
        eventos, problemas = leer_log(ruta_log)
    except (OSError, UnicodeDecodeError) as e:
        print(f"[ERROR] No se pudo leer el log del juego: {e}")
        return 2
    for prob in problemas[:10]:
        print(f"[ADVERTENCIA] {prob}")
    if len(problemas) > 10:
        print(f"[ADVERTENCIA] ... y {len(problemas) - 10} lineas invalidas mas")
    if not eventos:
        print("[ERROR] El log no tiene eventos validos. Juegue partidas (opcion 3) para generar datos.")
        return 2

    partidas = armar_partidas(eventos)
    terminadas = [p for p in partidas if p["terminada"]]
    interrumpidas = [p for p in terminadas if p["interrumpida"]]
    sin_fin = [p for p in partidas if not p["terminada"]]
    jugadores = sorted({e["jugador"] for e in eventos if e["jugador"] != "-"})
    equipos = sorted({e["equipo"] for e in eventos if e["equipo"] in EQUIPOS})

    os.makedirs(carpeta, exist_ok=True)
    generados, faltantes = [], []
    estadisticas = [
        ("Jugadores por equipo y partida", g1_jugadores_por_equipo),
        ("Partidas ganadas por equipo", g2_partidas_ganadas),
        ("Duracion de las partidas", g3_duracion),
        ("Frecuencia de jugadas (BAJO/MEDIO/ALTO)", g4_jugadas),
        ("Tiempo de respuesta de los jugadores", g5_tiempo_respuesta),
        ("Partidas jugadas y ganadas por jugador", g6_victorias_por_jugador),
    ]
    for nombre, funcion in estadisticas:
        motivo = funcion(partidas, carpeta, generados)
        if motivo:
            faltantes.append(f"{nombre}: {motivo}")

    print("--------------------------------------------------------------")
    print(f"Archivo procesado : {ruta_log}")
    print(f"Eventos validos   : {len(eventos)}  (lineas invalidas: {len(problemas)})")
    print("Eventos por tipo  : " + ", ".join(f"{k}={v}" for k, v in sorted(Counter(e['evento'] for e in eventos).items())))
    print(f"Partidas          : {len(partidas)}  (finalizadas: {len(terminadas)}, "
          f"interrumpidas por abandono: {len(interrumpidas)}, sin terminar: {len(sin_fin)})")
    print(f"Jugadores         : {len(jugadores)}  ({', '.join(jugadores)})")
    print(f"Equipos           : {len(equipos)}  ({', '.join(equipos)})")
    if len(terminadas) < 10:
        print(f"[ADVERTENCIA] Solo hay {len(terminadas)} partidas finalizadas; se recomiendan al menos 10.")
    print(f"Estadisticas      : {len(estadisticas) - len(faltantes)} de {len(estadisticas)} calculadas")
    for f in faltantes:
        print(f"  [FALTAN DATOS] {f}")
    print("Graficos generados:")
    for g in generados:
        print(f"  {g}")
    print(f"Resultados en     : {carpeta}")
    print("--------------------------------------------------------------")
    return 0 if generados else 3


if __name__ == "__main__":
    sys.exit(main())

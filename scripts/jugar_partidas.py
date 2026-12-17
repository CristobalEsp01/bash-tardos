#!/usr/bin/env python3
"""Juega partidas reales del juego BAJO / MEDIO / ALTO para generar datos.

Cada partida usa los programas REALES del sistema:
  - inicia bin/servidor (que escribe el log del juego, LOG_FILE / PATH_LOG_JUEGO),
  - abre 4 procesos bin/cliente que se conectan por TCP,
  - y "teclea" por cada jugador con pexpect: su nombre, las rondas (el host)
    y una jugada cuando el cliente muestra "Es tu turno".
Nada se escribe en el log a mano: todo lo registra el servidor.

Cada jugador simulado tiene un estilo (que jugadas prefiere y cuanto tarda en
decidir), para que las estadisticas tengan diferencias reales entre jugadores.

Uso (desde la raiz del proyecto, con .env configurado y el sistema compilado):
    python3 scripts/jugar_partidas.py --partidas 3
    python3 scripts/jugar_partidas.py --partidas 1 --desconexion
Requiere: pip install pexpect
"""

import argparse
import os
import random
import subprocess
import sys
import threading
import time

try:
    import pexpect
except ImportError:
    print("[ERROR] Falta pexpect: pip install pexpect")
    sys.exit(1)

# nombre -> (pesos BAJO, MEDIO, ALTO; segundos promedio para decidir)
JUGADORES = {
    "Ana":    ((0.20, 0.60, 0.20), 1.6),   # prudente: prefiere MEDIO, piensa harto
    "Bruno":  ((0.15, 0.25, 0.60), 0.6),   # arriesgado: prefiere ALTO y decide rapido
    "Carla":  ((0.55, 0.25, 0.20), 1.1),   # busca el BAJO contra ALTO (5 puntos)
    "Diego":  ((1 / 3, 1 / 3, 1 / 3), 0.9),  # al azar
    "Elena":  ((0.30, 0.30, 0.40), 2.0),   # equilibrada, la mas lenta
    "Felipe": ((0.40, 0.40, 0.20), 1.3),   # evita el ALTO
}
JUGADAS = ("1", "2", "3")   # 1=BAJO 2=MEDIO 3=ALTO


def tiempo_para_decidir(promedio, rng):
    return min(5.0, max(0.2, rng.lognormvariate(0, 0.45) * promedio))


def jugar_cliente(cliente_bin, nombre, rng, rondas, conectado, desconectar_en_ronda, errores):
    """Un jugador: abre bin/cliente real y responde cuando es su turno."""
    pesos, promedio = JUGADORES[nombre]
    try:
        c = pexpect.spawn(cliente_bin, encoding="utf-8", timeout=60, dimensions=(40, 120))
        c.expect("Ingresa tu nombre:")
        c.sendline(nombre)
        if rondas is not None:              # el host fija las rondas en la sala de espera
            c.expect("Jugadores \\(")
            c.sendline(f"RONDAS {rondas}")
            c.expect(f"Rondas: {rondas}")
        else:
            # el resto no espera la sala: al entrar el 4to la partida empieza
            # al tiro, y su primera pantalla puede ser ya su turno
            time.sleep(0.2)
        conectado.set()
        ronda = 0
        while True:
            i = c.expect(["Ronda (\\d+)/\\d+[^\\n]*\\n(?:[^\\n]*\\n){0,3}?Es tu turno\\. Elige",
                          "=== FIN ===", pexpect.EOF])
            if i != 0:
                break
            ronda = int(c.match.group(1))
            if desconectar_en_ronda is not None and ronda >= desconectar_en_ronda:
                time.sleep(tiempo_para_decidir(promedio, rng))
                c.sendcontrol("c")          # el jugador abandona la partida (Ctrl+C)
                break
            time.sleep(tiempo_para_decidir(promedio, rng))
            c.sendline(rng.choices(JUGADAS, weights=pesos)[0])
        c.expect(pexpect.EOF, timeout=15)
    except (pexpect.TIMEOUT, pexpect.EOF) as e:
        errores.append(f"{nombre}: {type(e).__name__}")
        conectado.set()
    finally:
        try:
            c.close(force=True)
        except Exception:
            pass


def jugar_partida(args, rng, numero, con_desconexion):
    servidor = subprocess.Popen([args.servidor], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True)
    linea = servidor.stdout.readline().strip()
    if "escuchando" not in linea:
        print(f"[ERROR] El servidor no inicio: {linea}")
        servidor.kill()
        return False
    nombres = rng.sample(list(JUGADORES), 4)
    rondas = rng.randint(3, 7)
    abandona = rng.choice(nombres[1:]) if con_desconexion else None
    print(f"{linea.replace('[servidor] ', 'Partida: ')} | jugadores {', '.join(nombres)} | "
          f"rondas {rondas}" + (f" | {abandona} abandonara en la ronda 2" if abandona else ""), flush=True)

    errores, hilos = [], []
    for k, nombre in enumerate(nombres):      # se conectan en orden: el primero es el host
        conectado = threading.Event()
        h = threading.Thread(target=jugar_cliente, args=(
            args.cliente, nombre, random.Random(rng.random()), rondas if k == 0 else None,
            conectado, 2 if nombre == abandona else None, errores))
        h.start()
        hilos.append(h)
        conectado.wait(15)
    for h in hilos:
        h.join(240)
    try:
        servidor.wait(20)
    except subprocess.TimeoutExpired:
        servidor.kill()
        errores.append("el servidor no termino")
    if errores:
        print(f"  [ADVERTENCIA] {'; '.join(errores)}")
    return not errores


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--partidas", type=int, default=1)
    ap.add_argument("--desconexion", action="store_true",
                    help="en la ultima partida un jugador abandona en la ronda 2")
    ap.add_argument("--semilla", type=int, default=None)
    ap.add_argument("--servidor", default=os.environ.get("JUEGO_SERVIDOR_BIN", "bin/servidor"))
    ap.add_argument("--cliente", default=os.environ.get("JUEGO_CLIENTE_BIN", "bin/cliente"))
    args = ap.parse_args()
    for ruta in (args.servidor, args.cliente):
        if not os.access(ruta, os.X_OK):
            print(f"[ERROR] No existe o no es ejecutable: {ruta} (compile con make)")
            return 1
    rng = random.Random(args.semilla)
    ok = 0
    for n in range(1, args.partidas + 1):
        ok += jugar_partida(args, rng, n, args.desconexion and n == args.partidas)
        time.sleep(0.5)
    print(f"Partidas jugadas sin problemas: {ok} de {args.partidas}")
    return 0 if ok == args.partidas else 2


if __name__ == "__main__":
    sys.exit(main())

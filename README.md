# SistOpe — Entrega 4

**Asignatura:** INFO198 Sistemas Operativos
**Grupo:** Bash-tardos

**Integrantes:**
- Maximiliano Araya
- Cristóbal Espinoza
- Felipe Guevara
- Diego Perez de Arce

---

## 1. Propósito de la aplicación

**SistOpe** es un sistema de consola (C++17, Linux) que se construye de forma transversal durante el curso.

- **Entrega 1:** módulo **Administración de Usuarios y Perfiles** (crear, listar y eliminar usuarios y perfiles guardados en `USUARIOS.txt` y `PERFILES.txt`, usando `struct`).
- **Entrega 2:** **MENÚ PRINCIPAL** con autenticación de usuarios, argumentos de ejecución, permisos por perfil, matrices, juego y operaciones de texto.
- **Entrega 3:** índice invertido paralelo con `pthread` y semáforos; juego multijugador mediante sockets TCP.
- **Entrega 4 (actual):** buscador con memoria caché (tres procesos comunicados por pipes, log JSONL y análisis en Python, opción 9) análisis de rendimiento paralelo del índice invertido (coordinador C++, log CSV y gráficos en Python, opción 10) y estadísticas del juego multiplayer a partir de partidas reales (log con `id_partida` y seis gráficos en Python, opción 11). Las opciones anteriores siguen disponibles.

### Funcionalidades del MENÚ PRINCIPAL

Al iniciar, el sistema autentica al usuario con `-u` y `-p`. La interfaz muestra siempre el **título**, el **nombre de usuario** y su **perfil**. La consola **se limpia en cada pantalla**: cuando hay un resultado que leer, el sistema espera un ENTER antes de pasar a la siguiente. Las opciones son:

| Opción | Funcionalidad | Descripción |
|---|---|---|
| 0 | Salir | Cierra la sesión. |
| 1 | Administración de usuarios y perfiles | Exige permiso 1 y el perfil indicado por `ADMIN_PERFIL` (`ADMIN` por defecto). Ejecuta, mediante llamadas a sistema (`fork` + `execv` + `waitpid`), el programa `bin/admin` de la Entrega 1. |
| 2 | Multiplicar matrices NxM | Pide las rutas de A y B y el separador, y ejecuta el programa aparte `bin/multi` (ver más abajo). |
| 3 | Juego | Permite iniciar el servidor o conectarse como cliente en esta terminal (ver sección 1.2). |
| 4 | ¿Es palíndromo? | Permite escribir un texto y elegir **1) Validar** o **2) Cancelar**. Ignora mayúsculas, espacios, signos y tildes. |
| 5 | Calcular f(x) = x*x + 2x + 8 | Pide x (número real) y muestra el cálculo paso a paso. Tiene opción **VOLVER**. |
| 6 | Conteo sobre texto | Cuenta vocales, consonantes, caracteres especiales y palabras del archivo indicado con **`-f`**. Tiene opción **VOLVER**. |
| 7 | Conteo sobre archivo | Pide la ruta de un archivo y realiza el mismo conteo de la opción 6. |
| 8 | Crear índice invertido | Procesa los libros `.txt` de `LIBROS_DIR` con `N_THREADS` workers y genera índice y mapeo de IDs. |
| 9 | Buscador SistOpe | Busca libros por palabras: buscador → caché → motor de búsqueda, tres procesos comunicados por pipes (ver sección 1.4). |
| 10 | Análisis de rendimiento del índice invertido | Ejecuta automáticamente el generador del índice con `1, 2, 4, 8 y 16` threads, registra tiempos y genera gráficos en Python (ver sección 1.5). |
| 11 | Estadísticas del juego multiplayer | Procesa el log del juego con Python y genera seis estadísticas con sus gráficos (ver sección 1.6). |

### Arquitectura general

Todos los programas C++ son procesos independientes. El menú los lanza con `fork()` + `execv()` y los espera con `waitpid()`. Los análisis en Python también se lanzan desde C++ (el buscador y el coordinador al terminar, y la opción 11 directamente), así que nunca hay que ejecutar Python a mano. Los análisis guardan sus gráficos como PNG, sin abrir ventanas. Cada flecha numerada del menú es un proceso hijo lanzado con `fork` + `execv` (`execvp` para Python en la opción 11), salvo la opción 8, que crea el índice con threads dentro del mismo menú.

```mermaid
flowchart LR
    ENV[(".env")] --> MENU
    MENU["bin/SistOpe<br/>MENÚ PRINCIPAL"]

    subgraph E1["Opciones 1 y 2"]
        ADMIN["bin/admin"] <--> BIN[("USUARIOS.txt · PERFILES.txt<br/>(structs binarios)")]
        MULTI["bin/multi"]
    end

    subgraph JUEGO["Opciones 3 y 11 · Juego y estadísticas"]
        SERV["bin/servidor"] <-->|sockets TCP| CLI["4 × bin/cliente"]
        SERV --> LOGJ[("data/juego.log")]
        LOGJ --> PYE["estadisticas_juego.py"]
        PYE --> GE[/"resultados/estadisticas_juego/*.png"/]
    end

    subgraph IDXG["Opciones 8 y 10 · Índice invertido y rendimiento"]
        LIBROS[("data/LIBROS")]
        REND["bin/rendimiento"] -->|"fork+execv ×5<br/>N_THREADS = 1,2,4,8,16"| GEN["bin/indice<br/>pthread + semáforos"]
        LIBROS --> GEN
        GEN --> IDX[("índice invertido<br/>mapa de libros")]
        REND --> LOGR[("logs/rendimiento_indice.csv")]
        LOGR --> PYR["analisis_rendimiento.py"]
        PYR --> GR[/"resultados/rendimiento/*.png"/]
    end

    subgraph BUSG["Opción 9 · Buscador"]
        BUS["bin/buscador"] <-->|pipes| CACHE["bin/cache"]
        CACHE <-->|pipes| MOTOR["bin/motor"]
        BUS --> LOGB[("logs/buscador.jsonl")]
        LOGB --> PYB["analisis_buscador.py"]
        PYB --> GB[/"resultados/buscador/*.png"/]
    end

    MENU -->|"1"| ADMIN
    MENU -->|"2"| MULTI
    MENU -->|"3"| SERV
    MENU -->|"8 (dentro del menú)"| IDX
    MENU -->|"9"| BUS
    MENU -->|"10"| REND
    MENU -->|"11"| PYE
    IDX --> MOTOR
```

| Opción | Programas C++ | Comunicación | Archivos que lee | Archivos que escribe | Python |
|---|---|---|---|---|---|
| 1 | `bin/admin` | `fork` + `execv` | `USUARIOS.txt`, `PERFILES.txt` | los mismos | — |
| 2 | `bin/multi` | `fork` + `execv` (argumentos) | matrices `.txt` | — | — |
| 3 | `bin/servidor`, `bin/cliente` | sockets TCP | — | `data/juego.log` | — |
| 8 | (dentro del menú) | `pthread` + semáforos | `data/LIBROS/` | índice y mapa | — |
| 9 | `bin/buscador` → `bin/cache` → `bin/motor` | pipes anónimos | índice y mapa | `data/logs/buscador.jsonl` | `analisis_buscador.py` |
| 10 | `bin/rendimiento` → `bin/indice` (×5) | `fork` + `execv` + `setenv`; pipe para leer `LIBROS=` | `data/LIBROS/` | `data/logs/rendimiento_indice.csv` | `analisis_rendimiento.py` |
| 11 | — | `fork` + `execvp` | `data/juego.log` | — | `estadisticas_juego.py` |

### Permisos por perfil

Los permisos se leen desde `PERFILES.txt`. Cada perfil indica qué opciones del menú puede usar. Los perfiles de prueba son:

| Perfil | Opciones permitidas |
|---|---|
| `ADMIN` | 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 |
| `GENERAL` | 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 |

Los perfiles se crean, listan y eliminan desde la opción 1 → Gestión de Perfiles.

Si un usuario elige una opción que su perfil no tiene, el sistema muestra **ACCESO DENEGADO**. La opción 1 exige además que el nombre del perfil coincida con `ADMIN_PERFIL` (`ADMIN` por defecto), aunque otro perfil tenga el permiso 1 en su lista.

### Lectura y escritura de structs

`Usuario` y `Perfil` se leen y escriben **como struct completo**, en binario, con `write` y `read`: cada registro del archivo es una copia exacta de los bytes del struct en memoria.

```cpp
// escribir (ios::binary)
archivo.write(reinterpret_cast<const char*>(&usuario), sizeof(Usuario));

// leer todos los registros
while (archivo.read(reinterpret_cast<char*>(&usuario), sizeof(Usuario))) { ... }
```

Para que esto funcione, los structs **no usan `std::string`** (que guarda un puntero a otra zona de memoria), sino arreglos `char` de tamaño fijo:

```cpp
struct Usuario {                  // 116 bytes
    int  id;
    char nombre[50];
    char username[20];
    char password[20];
    char perfil[20];
};

struct Perfil {                   // 29 bytes
    char nombre[20];
    bool opciones[9];             // opciones[i] = true si el perfil puede usar la opcion i (0..8)
};
```

Por lo tanto, `USUARIOS.txt` y `PERFILES.txt` son **archivos binarios** (mantienen los nombres que pide el enunciado) y no se editan a mano: se modifican desde la opción 1. Al cargarlos, el sistema verifica que el tamaño del archivo sea múltiplo del tamaño del struct; si no lo es (archivo dañado o con formato antiguo), muestra un error en vez de cargar datos corruptos.

El formato binario **no cifra las contraseñas**: `Usuario.password` se guarda en claro dentro del registro. Las credenciales incluidas son solo de prueba; no usar contraseñas reales.

Largos máximos: nombre 49 caracteres; username, password y perfil 19 caracteres.

### 1.1 Programa multiplicador de matrices (`bin/multi`)

`multi` es un **programa independiente** (código en `src/matmul.cpp`). No forma parte del ejecutable del menú: el menú lo ejecuta como un proceso aparte.

#### 1. Cómo lo llama el menú (opción 2)

1. El menú pide la ruta del archivo A, la del archivo B y el separador. Si el usuario escribe una ruta relativa (`data/test_matrices/A.txt`), el menú la convierte en ruta completa, porque `multi` solo acepta rutas completas.
2. El menú ejecuta `multi` con llamadas a sistema:
  - `fork()` crea un proceso hijo, copia del menú;
  - `execv()` reemplaza ese hijo por el programa `bin/multi` (ruta `MULTI_BIN` del `.env`) y le pasa los argumentos;
  - `waitpid()` deja al menú esperando hasta que `multi` termine.
3. Al terminar, el menú lee el **código de salida** de `multi`. Si es distinto de 0, muestra "La multiplicacion no se pudo realizar (codigo N)".

`multi` hereda la terminal del menú, así que escribe directamente en la misma pantalla.

#### 2. Argumentos

```bash
./bin/multi "<ruta completa A.txt>" "<ruta completa B.txt>" "<separador>" <usuario> <perfil>

# ejemplo (desde la raíz del proyecto)
./bin/multi "$PWD/data/test_matrices/A.txt" "$PWD/data/test_matrices/B.txt" "#" MaxAR ADMIN
```

| Posición | Argumento | Uso |
|---|---|---|
| 1 | Ruta completa del archivo A | Matriz de la izquierda |
| 2 | Ruta completa del archivo B | Matriz de la derecha |
| 3 | Separador | Carácter que separa los elementos de cada fila |
| 4 | Usuario | Se muestra en el encabezado |
| 5 | Perfil | Se muestra en el encabezado |

Si no recibe exactamente 5 argumentos, muestra cómo se usa y termina con código `1`.

#### 3. Formato de los archivos

Cada archivo contiene **una matriz**: una fila por línea y los elementos separados por el separador. Los elementos pueden ser **enteros o decimales con punto**.

```
1#2.5#0
-1#3#4
```

- Se ignoran las líneas en blanco y los espacios alrededor de cada número (`1 # 2.5` es válido).
- Se aceptan archivos con saltos de línea de Windows (`\r\n`).
- Números válidos: `12`, `-3`, `+4`, `2.5`, `-0.75`, `.5`, `3.`
- Números inválidos: `12a`, `1.2.3`, `1e5`, `2,5`, `abc`, `nan`

#### 4. Qué hace `multi`, paso a paso

La función `main` sigue este orden. Si un paso falla, muestra un mensaje `[ERROR]` que dice qué está mal y dónde, y termina con su código de salida **sin multiplicar**.

| Paso | Qué hace | Si falla |
|---|---|---|
| 1 | Verifica que haya 5 argumentos y muestra el encabezado con usuario y perfil | código `1` |
| 2 | Valida el separador: un solo carácter, que no sea dígito, `+`, `-`, `.` ni salto de línea (se confundirían con los números) | código `3` |
| 3 | Valida cada archivo: ruta completa, que exista, que sea un archivo y que se pueda leer (`validarArchivo`) | código `2` |
| 4 | Lee y valida la matriz A y luego la B (`leerMatriz`, ver punto 5) | código `4` |
| 5 | Muestra ambas matrices con sus dimensiones | — |
| 6 | Verifica que se puedan multiplicar: **columnas de A = filas de B** | código `5` |
| 7 | Multiplica (`multiplicar`, ver punto 6) y verifica que ningún resultado se desborde | código `6` |
| 8 | Muestra la matriz resultado y termina con código `0` | — |

#### 5. Lectura y validación de una matriz (`leerMatriz`)

El archivo se lee **línea por línea**. Para cada línea:

1. Se quita el `\r` final (Windows). Si la línea queda vacía, se salta.
2. Se divide la línea en elementos usando el separador.
3. Para cada elemento:
  - se quitan los espacios de los extremos;
  - si quedó vacío, es un error: separador repetido (`1##2`) o al inicio de la línea;
  - se valida con `esNumero`: signo opcional, solo dígitos y como máximo un punto, con al menos un dígito;
  - se convierte a `double` con `stod`. Si el número es tan grande que no cabe en un `double`, es un error.
4. Si la línea termina con el separador (`1#2#`), es un error: falta un elemento.
5. La fila debe tener **la misma cantidad de columnas que la primera fila**. Si no, es un error que indica la línea y las columnas encontradas.

Al final, si el archivo no tenía ninguna fila, también es un error.

Como cada elemento se valida completo, un **separador equivocado** se detecta solo: si el archivo usa `#` y se indica `,`, la fila `1#2.5#0` queda como un único elemento que no es un número válido.

#### 6. El algoritmo de multiplicación (`multiplicar`)

Si **A** es de **n × k** y **B** es de **k × p**, el resultado **C = A × B** es de **n × p**. Cada elemento de C es la suma de los productos de la **fila i de A** por la **columna j de B**:

```
C[i][j] = A[i][0]·B[0][j] + A[i][1]·B[1][j] + ... + A[i][k-1]·B[k-1][j]
```

Por eso es obligatorio que las **columnas de A (k)** sean iguales a las **filas de B (k)**: cada fila de A tiene que tener tantos elementos como cada columna de B.

En el código son tres ciclos anidados:

```cpp
static bool multiplicar(const Matriz& a, const Matriz& b, Matriz& c) {
    size_t n = a.size(), k = b.size(), p = b[0].size();
    c.assign(n, vector<double>(p, 0.0));            // C de n filas y p columnas, en cero
    for (size_t i = 0; i < n; i++) {                // cada fila de A
        for (size_t j = 0; j < p; j++) {            // cada columna de B
            double suma = 0.0;
            for (size_t t = 0; t < k; t++) {        // recorre la fila i de A y la columna j de B
                suma += a[i][t] * b[t][j];
            }
            if (!isfinite(suma)) return false;      // desborde: el resultado no cabe en un double
            c[i][j] = suma;
        }
    }
    return true;
}
```

- **Tipo de dato:** las matrices son `vector<vector<double>>`, así que funcionan con enteros y decimales.
- **Desborde:** si un resultado es demasiado grande, el `double` queda como infinito. `isfinite` lo detecta y `multi` termina con código `6` en vez de mostrar un valor incorrecto.
- **Costo:** se hacen n · p · k multiplicaciones. Para dos matrices de 100 × 100 son 1.000.000.

#### 7. Ejemplo resuelto

`A.txt` (2 × 3) y `B.txt` (3 × 2), separador `#`:

```
A.txt            B.txt
1#2.5#0          2#1
-1#3#4           0.5#-2
                 3#0
```

A tiene 3 columnas y B tiene 3 filas, así que se pueden multiplicar, y el resultado es de 2 × 2:

| Celda | Fila de A · Columna de B | Cálculo | Resultado |
|---|---|---|---|
| C[0][0] | (1, 2.5, 0) · (2, 0.5, 3) | 1·2 + 2.5·0.5 + 0·3 = 2 + 1.25 + 0 | **3.25** |
| C[0][1] | (1, 2.5, 0) · (1, -2, 0) | 1·1 + 2.5·(-2) + 0·0 = 1 - 5 + 0 | **-4** |
| C[1][0] | (-1, 3, 4) · (2, 0.5, 3) | (-1)·2 + 3·0.5 + 4·3 = -2 + 1.5 + 12 | **11.5** |
| C[1][1] | (-1, 3, 4) · (1, -2, 0) | (-1)·1 + 3·(-2) + 4·0 = -1 - 6 + 0 | **-7** |

Salida de `multi`:

```
======================================
     MULTIPLICADOR DE MATRICES NxM
======================================
Usuario: MaxAR   |   Perfil: ADMIN
--------------------------------------
Archivo A: /home/usuario/A.txt
Archivo B: /home/usuario/B.txt
Separador: '#'

Matriz A (2x3):
    1  2.5    0
   -1    3    4
Matriz B (3x2):
    2    1
  0.5   -2
    3    0

Resultado A x B (2x2):
  3.25    -4
  11.5    -7
```

Cada número se muestra **sin ceros innecesarios** (`3.25`, no `3.250000`) y redondeado a 6 decimales (`formatearNumero`). Así un cálculo como `0.1·3` se muestra `0.3` y no `0.30000000000000004`, que es como lo guarda internamente un `double`. Las columnas se alinean según el número más largo de cada matriz.

#### 8. Ejemplos de errores

```
# A (2x3) por A (2x3): columnas de A (3) ≠ filas de B (2)          -> código 5
[ERROR] No es posible multiplicar: A es 2x3 y B es 2x3.
        Las columnas de A (3) deben ser iguales a las filas de B (2).

# una letra dentro de la matriz                                     -> código 4
[ERROR] Matriz A, linea 2, elemento 2: 'x' no es un numero valido (entero o decimal con punto).

# separador equivocado (el archivo usa '#', se indicó ',')          -> código 4
[ERROR] Matriz A, linea 1, elemento 1: '1#2.5#0' no es un numero valido (entero o decimal con punto).

# filas de distinto largo                                           -> código 4
[ERROR] Matriz A: la linea 2 tiene 2 columnas, pero las filas anteriores tienen 3.

# ruta relativa al ejecutar multi directamente                      -> código 2
[ERROR] La ruta del archivo A debe ser completa (absoluta): A.txt
```

#### 9. Códigos de salida

| Código | Significado |
|---|---|
| `0` | Multiplicación realizada correctamente |
| `1` | Uso incorrecto (cantidad de argumentos, usuario o perfil vacíos) |
| `2` | Archivo inválido (ruta no completa, no existe, no es archivo o no se puede leer) |
| `3` | Separador inválido |
| `4` | Formato o contenido inválido (elemento que no es número, vacío, filas de distinto largo, archivo vacío) |
| `5` | Dimensiones incompatibles (columnas de A ≠ filas de B) |
| `6` | Desborde numérico en el resultado |

#### 10. Funciones de `src/matmul.cpp`

| Función | Responsabilidad |
|---|---|
| `main` | Orquesta los pasos del punto 4 y devuelve el código de salida |
| `validarArchivo` | Ruta completa, existe, es archivo, se puede leer |
| `leerMatriz` | Lee el archivo línea por línea y valida formato y contenido |
| `esNumero` | Decide si un texto es un número entero o decimal válido |
| `multiplicar` | Calcula C = A × B con tres ciclos y detecta desborde |
| `formatearNumero` | Muestra un número sin ceros innecesarios |
| `imprimirMatriz` | Muestra una matriz alineada, con su título y dimensiones |
| `quitarEspacios`, `mostrarSeparador` | Auxiliares: limpiar espacios y mostrar el separador en los mensajes |

### 1.2 Juego multijugador por sockets

`BAJO / MEDIO / ALTO` usa arquitectura cliente-servidor: cada jugador ejecuta `bin/cliente` y se conecta por TCP a `bin/servidor`. El estado `Juego` se declara en `include/juego.h`; las reglas están implementadas en `src/juego.cpp`. El servidor valida acciones, decide turnos y envía una pantalla específica a cada jugador.

```text
clientes → sockets TCP → servidor (poll, ciclo único) → estado Juego
                             │
                             ├─ buffer de entrada y cola de salida por cliente
                             └─ log de eventos
```

El servidor usa un único ciclo `poll()` con sockets no bloqueantes. Procesa los mensajes en orden y mantiene el estado en ese ciclo; no crea un hilo por cliente ni necesita un mutex para `Juego`. Conserva los bytes pendientes de entrada/salida de cada conexión, de modo que líneas TCP parciales y envíos parciales no mezclan pantallas. El cliente usa `select()` para leer teclado y socket. Primera línea enviada: nombre; siguientes líneas: acciones. Cada pantalla recibida termina en `<<<FIN>>>` y el cliente quita ese delimitador antes de mostrarla.

#### Reglas

- **Participantes:** mínimo y máximo **4 jugadores**, repartidos en exactamente **2 equipos** de **2** (`EquipoA` y `EquipoB`). El primero que ingresa es el **host**. La sala informa cuántos jugadores hay (`1/4` a `3/4`) y empieza automáticamente al ingresar el cuarto. Se rechazan conexiones adicionales.
- **Equipos y turnos:** los equipos y rivales se sortean. Cada ronda tiene cuatro turnos: una pareja rival juega seguida de la otra. El equipo cuya pareja va primero se sortea al inicio y se mantiene; los emparejamientos pueden cambiar entre rondas. En cada pareja actúa primero el jugador de menor ID. Solo el jugador del turno puede elegir; los demás ven a quién esperan.
- **Acciones:** `1`/`BAJO`, `2`/`MEDIO` o `3`/`ALTO` (sin importar mayúsculas). El host puede escribir `RONDAS <n>` **antes** del inicio, con `1 ≤ n ≤ 50`; por defecto son **5** rondas. Una acción inválida o fuera de turno se rechaza y el error se envía solo a quien la escribió.
- **Puntos:** cada jugador aporta a su equipo según su jugada contra su rival. `BAJO` frente a `ALTO` obtiene **5** y `ALTO` obtiene **0**. En las demás combinaciones cada uno obtiene el valor de su jugada: `BAJO=1`, `MEDIO=2`, `ALTO=3`. Por ejemplo, `ALTO` frente a `ALTO` da 3 a cada jugador.
- **Final:** tras completar las rondas gana el equipo con más puntos; si empatan, se informa empate. Si alguien se desconecta durante una partida activa, esta termina con los puntos acumulados y un empate favorece al equipo del host. En espera, una desconexión libera la plaza; si sale el host, el siguiente jugador pasa a serlo. El servidor envía `FIN` a los conectados y cierra escucha, conexiones y log.
- **Límites de protocolo:** nombre de hasta **16 caracteres Unicode** (se limpian caracteres de control); cada línea de entrada acepta hasta **128 bytes** antes del salto de línea. Un cliente que no envía nombre dentro de **5 segundos** recibe error y se desconecta.

#### Inicio desde el menú

En la opción **3**, elegir **1) Iniciar servidor** o **2) Conectarse como cliente**. Cada elección ejecuta `JUEGO_SERVIDOR_BIN` o `JUEGO_CLIENTE_BIN` con `fork` + `execv` + `waitpid` y ocupa esa terminal hasta finalizar. Abrir otras **cuatro terminales** y elegir cliente en cada una, o ejecutar `./bin/cliente` directamente. No se abren ventanas de terminal automáticamente. Los comandos manuales están en [2.5](#25-ejecutar-el-juego-en-cinco-terminales).

#### Log

`LOG_FILE` (o `PATH_LOG_JUEGO`) es obligatorio **solo para el servidor**. Se abre en modo append; si falta o no se puede escribir, el servidor muestra error y no inicia la partida. No puede coincidir con los archivos de usuarios, perfiles, índice o mapeo, ni ubicarse dentro de `LIBROS_DIR`; se comprueban también alias por enlaces.

Desde la Entrega 4 cada línea tiene `id_partida;fecha_hora;jugador;equipo;evento;info`, y la primera línea del archivo es ese encabezado. `id_partida` identifica la partida (cada ejecución del servidor es una partida), la hora tiene milisegundos y `-` indica un dato no aplicable. Extracto real:

```text
id_partida;fecha_hora;jugador;equipo;evento;info
5;2026-12-17 05:47:33.466;Ana;-;CONECTA;-
5;2026-12-17 05:47:33.524;Ana;-;RONDAS;3
5;2026-12-17 05:47:34.214;Bruno;EquipoA;ASIGNA_EQUIPO;-
5;2026-12-17 05:47:34.228;-;-;INICIO_PARTIDA;rondas=3
5;2026-12-17 05:47:35.620;Ana;EquipoB;ELIGE;BAJO,ronda=1
5;2026-12-17 05:47:38.584;Diego;EquipoB;RONDA_RESUELTA;ronda=1,puntos=5,total=5,Ronda anterior: tú BAJO, rival ALTO -> 5 pts
5;2026-12-17 05:47:48.670;-;-;FIN_PARTIDA;ganador=EquipoB,EquipoA=3,EquipoB=21
```

Eventos: `CONECTA`, `ASIGNA_EQUIPO`, `INICIO_PARTIDA`, `TURNO`, `RONDAS` (si se configura), `ELIGE`, `RONDA_RESUELTA`, `ESTADO`, `FIN_PARTIDA`, `DESCONECTA` y `ERROR_CONEXION` cuando se intenta entrar a una sala llena. El registro de cada ronda incluye puntos ganados y total; `FIN_PARTIDA` incluye ganador y puntajes de ambos equipos.

### 1.3 Índice invertido paralelo

La opción **8** busca recursivamente archivos regulares `.txt` bajo `LIBROS_DIR`. Primero comprueba que la carpeta existe, se puede recorrer y contiene libros legibles. Ordena sus **rutas relativas** y asigna IDs consecutivos desde 1; dos libros llamados igual en géneros distintos reciben IDs distintos.

```text
LIBROS_DIR → cola compartida → pthread workers → conteos por libro → índice único
                    │                │                     │
              semáforo de         semáforo de         semáforo de
              trabajo disponible  extracción          integración
```

`N_THREADS` workers toman cada libro una sola vez de la cola. Un semáforo cuenta trabajo disponible; otro protege sacar de la cola. Cada worker cuenta palabras en un mapa local **fuera** de esa sección crítica y combina su conteo bajo un tercer semáforo que protege el índice. Se inserta una señal de fin por worker; el menú espera todos los `pthread_join` antes de escribir. Así el índice final contiene una sola fila por palabra y conteos por libro, independientemente de qué worker procesó cada uno.

La normalización del índice convierte letras latinas a minúsculas, elimina tildes comunes (`á`→`a`, `ñ`→`n`), conserva dígitos y separa por signos. Por ejemplo, `¡NiÑO, niño!` se cuenta como dos apariciones de `nino`. Un libro vacío conserva su ID en el mapeo, aunque no agrega palabras al índice.

**Archivos de salida:**

```text
# INDICE_INVERTIDO_PATH — palabra;(id,cantidad);...
nino;(1,2);(7,5)

# MAPEO_LIBROS_PATH — id;nombre real del libro (línea "Title:" de Project Gutenberg;
#                     si falta, el nombre del archivo)
1;Adventures of Huckleberry Finn, Complete
33;hamlet shakespeare
```

Las filas anteriores ilustran **solo el formato**; IDs y conteos son ejemplos. Palabras e IDs se ordenan para dar salida reproducible con 1 o varios workers. Los resultados se escriben en archivos temporales vecinos y se publican tras completar todos los workers; si falla la publicación del índice, se intenta restaurar el mapeo anterior.

`N_THREADS` debe ser entero positivo y como máximo **256**. Además, para `L` libros debe cumplir `N_THREADS ≤ min(256, max(4, 4×L))`; con los 63 libros incluidos, el máximo operativo es 252. Las rutas de salida deben ser distintas y tener **carpetas padre existentes y escribibles**. No pueden estar dentro de `LIBROS_DIR`, coincidir con libros o con los archivos binarios de usuarios/perfiles, ni ser enlaces simbólicos. `N_THREADS` y ambas rutas son obligatorias al elegir opción 8. Comandos en [2.4](#24-crear-el-índice).

### 1.4 Buscador SistOpe con memoria caché (opción 9)

La opción **9** abre un buscador de libros sobre el índice invertido de la opción 8. Está formado por **tres programas independientes**, uno por proceso, que se comunican con **pipes anónimos**:

```text
                   fork + execv              fork + execv              fork + execv
  bin/SistOpe ───────────────────► bin/buscador ──────────────► bin/cache ──────────────► bin/motor
  (menú, opción 9)                 PROCESO 1                    PROCESO 2                 PROCESO 3
                                   interfaz                     memoria caché             motor de búsqueda
                                       │  consulta ─pipe 1─►        │  consulta ─pipe 3─►       │
                                       │  ◄─pipe 2─ JSON            │  ◄─pipe 4─ JSON           │
                                       ▼                            ▼                           ▼
                            data/logs/buscador.jsonl      CACHE_SIZE consultas      indice_invertido.idx
                            (log de consultas)            (FIFO, en memoria)        mapeo_libros.txt (en memoria)
```

#### Validación antes de ejecutar

Antes de lanzar el buscador, el menú verifica todo y, si algo falla, muestra el motivo **sin ejecutar nada**:

- que `CACHE_SIZE` y `TOPK` sean enteros positivos;
- que existan y sean ejecutables `PATH_BUSCADOR`, `PATH_CACHE` y `PATH_MOTOR_BUSQUEDA`;
- que el índice invertido (`INDICE_INVERTIDO_PATH`) y el mapa de libros (`MAPEO_LIBROS_PATH`) existan, se puedan leer, no estén vacíos y tengan el formato correcto en su primera línea;
- que se pueda escribir el log (`PATH_LOG_BUSCADOR`); su carpeta se crea si no existe.

```text
[ERROR] INDICE_INVERTIDO_PATH: no existe el archivo data/indice_invertido.idx. Genere el indice con la opcion 8 (Crear indice invertido).
[ERROR] Configuracion del buscador: CACHE_SIZE debe ser un entero positivo (valor actual: '0').
```

Cada programa vuelve a validar lo que usa (el motor revisa `TOPK` y los archivos; la caché revisa `CACHE_SIZE`), porque también se pueden ejecutar por separado.

#### Comunicación entre procesos (IPC)

- Cada programa crea **dos pipes** con `pipe2()` y lanza al siguiente con `fork()` + `execv()`. En el hijo, `dup2()` conecta un pipe a su **entrada estándar** (consultas) y el otro a su **salida estándar** (respuestas). Los errores van a la salida de error, que se ve en la terminal.
- Cada mensaje es **una línea** de texto terminada en `\n`: el padre envía la consulta y el hijo responde con **un objeto JSON en una línea**.
- Al iniciar, cada hijo envía una línea de estado (`LISTO;105289;63;82.575;3` o `ERROR;mensaje`). Así el buscador sabe que el motor ya cargó el índice antes de pedir la primera consulta, o puede mostrar por qué no pudo.
- Los pipes se crean con `O_CLOEXEC`, para que cada programa herede **solo** los extremos que le corresponden.

El código compartido de esta parte (formato JSON, canal de líneas sobre pipes y lanzamiento de hijos) está en `include/busqueda.h` y `src/busqueda.cpp`.

#### Proceso 1: `buscador` (interfaz)

Muestra su **PID**, permite hacer **varias consultas** de una o más palabras y muestra el **JSON completo** de cada respuesta:

```text
BUSCADOR SistOpe
PID: 16
Cargando indice invertido en el motor de busqueda...
Indice cargado: 105289 palabras, 63 libros (82.575 ms). CACHE_SIZE=3, TOPK=3.
Escriba una o mas palabras por consulta. Para terminar: salir

Ingrese consulta: whale captain ship
{ ...JSON... }

Ingrese nueva consulta:
```

Mide el **tiempo total** de cada consulta, desde que la envía hasta que recibe la respuesta, y la registra en el log.

#### Proceso 2: `cache` (memoria caché)

| Caso | Qué hace |
|---|---|
| **CACHE HIT** | La consulta está guardada: responde desde memoria **sin consultar al motor**. `origen_respuesta = "CACHE"` y `tiempo_motor_ms = 0`. |
| **CACHE MISS** | Envía la consulta al motor, **guarda** su respuesta y la reenvía al buscador. `origen_respuesta = "MOTOR_BUSQUEDA"`. |

- **Clave de la caché:** las palabras de la consulta normalizadas igual que en el índice (minúsculas, sin tildes, sin signos) y separadas por un espacio. Por eso `Quijote   Sancho` y `quijóte SANCHO` son la **misma** consulta, y la segunda es un HIT. El orden de las palabras sí importa (`rojo anillo` ≠ `anillo rojo`). Una consulta sin palabras válidas, como `!!!`, se responde pero no se guarda.
- **Tamaño (`CACHE_SIZE`):** cantidad máxima de consultas **distintas** guardadas al mismo tiempo. Nunca se supera: antes de guardar una nueva con la caché llena, se expulsa una.
- **Política de reemplazo: FIFO** (*First In, First Out*). Se expulsa la consulta que lleva **más tiempo guardada**, aunque se haya usado hace poco: un HIT no cambia el orden. Se implementa con un `unordered_map` (consulta → respuesta) para buscar en tiempo constante y una `deque` con el orden de llegada (el frente es la más antigua).

Ejecución real con `CACHE_SIZE=3` y la secuencia del enunciado (columnas `entradas` y `reemplazada` del campo `cache` del JSON):

| Consulta | Resultado | Caché después (de la más antigua a la más nueva) | Expulsada |
|---|---|---|---|
| computador | MISS | computador | — |
| sistema operativo | MISS | computador, sistema operativo | — |
| memoria | MISS | computador, sistema operativo, memoria | — |
| computador | **HIT** | computador, sistema operativo, memoria | — |
| procesos | MISS | sistema operativo, memoria, procesos | computador |
| computador | MISS | memoria, procesos, computador | sistema operativo |

#### Proceso 3: `motor` (motor de búsqueda)

1. **Al iniciar** carga **una sola vez** el índice invertido y el mapa de libros en memoria y los mantiene disponibles para todas las consultas. El índice queda en un `unordered_map<palabra, [(id, apariciones)]>`; el de los 63 libros (105.289 palabras) carga en unos 80 ms.
2. **Por cada consulta** normaliza las palabras con la **misma función** que usó el generador del índice (`palabrasNormalizadas`, en `utils.h`). Las palabras repetidas en la consulta se cuentan una sola vez.
3. **Score** (algoritmo base del enunciado): para cada libro, la **suma de las apariciones** de las palabras consultadas.
4. **TOPK:** con `partial_sort` ordena solo los `TOPK` mejores, de mayor a menor score; en un empate gana el menor id. Si hay menos libros, devuelve solo los disponibles.
5. **Nombre real:** traduce cada id a su nombre con el mapa de libros. Desde esta entrega, el generador del índice guarda en el mapa el **título real** (línea `Title:` de la cabecera de Project Gutenberg). Si un libro no la tiene, usa el nombre del archivo; es el caso de 2 de los 63 libros.

Ejemplo real con `TOPK=3`, consulta `whale captain ship`:

| Libro | whale | captain | ship | Score |
|---|---|---|---|---|
| Moby Dick, or The Whale | 1232 | 329 | 518 | **2079** |
| Twenty Thousand Leagues under the Sea (slightly abridged) | 35 | 636 | 53 | **724** |
| The Mysterious Island | 17 | 321 | 61 | **399** |

#### Mensaje de respuesta (JSON)

| Campo | Tipo | Descripción |
|---|---|---|
| `query` | texto | Consulta tal como se escribió |
| `origen_respuesta` | texto | `CACHE` o `MOTOR_BUSQUEDA` |
| `tiempo_cache_ms` | número | Tiempo de trabajo **propio** de la caché (buscar la clave y, en un MISS, guardar la respuesta), **sin** contar la espera al motor |
| `tiempo_motor_ms` | número | Tiempo de procesamiento dentro del motor (normalizar, sumar scores, ordenar). `0` en un HIT |
| `tiempo_total_ms` | número | Tiempo total percibido por el buscador: desde que envía la consulta hasta que recibe la respuesta (incluye los pipes) |
| `topk` | entero | Máximo de resultados (`TOPK`) |
| `respuesta` | arreglo | Libros ordenados: `libro` (nombre real) y `score` |
| `cache` | objeto | **Campo adicional:** evento (`HIT`/`MISS`), capacidad, consultas guardadas y consulta expulsada (`null` si no hubo) |

Todos los tiempos se miden con reloj monótono (`steady_clock`), en milisegundos con decimales, y **se miden de nuevo en cada consulta**: un HIT no reutiliza los tiempos guardados.

**Respuesta desde el motor** (primera vez que se consulta; ejecución real):

```json
{
  "query": "whale captain ship",
  "origen_respuesta": "MOTOR_BUSQUEDA",
  "tiempo_cache_ms": 0.013,
  "tiempo_motor_ms": 0.038,
  "tiempo_total_ms": 0.679,
  "topk": 3,
  "respuesta": [
    {
      "libro": "Moby Dick, or The Whale",
      "score": 2079
    },
    {
      "libro": "Twenty Thousand Leagues under the Sea (slightly abridged)",
      "score": 724
    },
    {
      "libro": "The Mysterious Island",
      "score": 399
    }
  ],
  "cache": {
    "evento": "MISS",
    "capacidad": 3,
    "entradas": ["whale captain ship"],
    "reemplazada": null
  }
}
```

**Respuesta desde la caché** (la misma consulta repetida): mismos resultados, el motor no se consulta y su tiempo es 0.

```json
{
  "query": "whale captain ship",
  "origen_respuesta": "CACHE",
  "tiempo_cache_ms": 0.012,
  "tiempo_motor_ms": 0,
  "tiempo_total_ms": 0.281,
  "topk": 3,
  "respuesta": [
    {
      "libro": "Moby Dick, or The Whale",
      "score": 2079
    },
    {
      "libro": "Twenty Thousand Leagues under the Sea (slightly abridged)",
      "score": 724
    },
    {
      "libro": "The Mysterious Island",
      "score": 399
    }
  ],
  "cache": {
    "evento": "HIT",
    "capacidad": 3,
    "entradas": ["whale captain ship"],
    "reemplazada": null
  }
}
```

**Consulta sin resultados:** devuelve un arreglo vacío y ningún programa termina. En este ejemplo, como la caché estaba llena, la consulta expulsó a `love marriage`.

```json
{
  "query": "xyz123",
  "origen_respuesta": "MOTOR_BUSQUEDA",
  "tiempo_cache_ms": 0.007,
  "tiempo_motor_ms": 0.005,
  "tiempo_total_ms": 0.488,
  "topk": 3,
  "respuesta": [],
  "cache": {
    "evento": "MISS",
    "capacidad": 3,
    "entradas": ["island treasure pirate", "quijote sancho", "xyz123"],
    "reemplazada": "love marriage"
  }
}
```

#### Registro de consultas (log JSONL)

El buscador agrega una línea JSON por consulta a `PATH_LOG_BUSCADOR`, con fecha y hora (con milisegundos), PID del buscador, consulta, origen, los tres tiempos, `TOPK` y cantidad de resultados. Extracto real:

```text
{"fecha":"2026-12-14 02:17:41.558","pid":16,"query":"whale captain ship","origen":"MOTOR_BUSQUEDA","tiempo_cache_ms":0.013,"tiempo_motor_ms":0.038,"tiempo_total_ms":0.679,"topk":3,"cantidad_resultados":3}
{"fecha":"2026-12-14 02:17:41.612","pid":16,"query":"whale captain ship","origen":"CACHE","tiempo_cache_ms":0.012,"tiempo_motor_ms":0,"tiempo_total_ms":0.281,"topk":3,"cantidad_resultados":3}
{"fecha":"2026-12-14 02:17:42.211","pid":16,"query":"xyz123","origen":"MOTOR_BUSQUEDA","tiempo_cache_ms":0.007,"tiempo_motor_ms":0.005,"tiempo_total_ms":0.488,"topk":3,"cantidad_resultados":0}
```

#### Análisis de rendimiento de la caché (Python)

Al cerrar el buscador, el menú ejecuta **automáticamente** `PYTHON_BIN PATH_ANALISIS_BUSCADOR PATH_LOG_BUSCADOR PATH_GRAFICOS_BUSCADOR`; no hay que correr Python a mano. El script `scripts/analisis_buscador.py`:

1. valida cada línea del log (las inválidas se informan y se ignoran);
2. agrupa las consultas y, para las que se respondieron **al menos una vez desde el motor y otra desde la caché**, calcula el tiempo total promedio de cada caso;
3. guarda el gráfico `rendimiento_cache.png` en `PATH_GRAFICOS_BUSCADOR` (con `matplotlib` en modo `Agg`, **sin abrir ventanas**) y muestra un resumen.

Resultado real de una sesión de 13 consultas con `CACHE_SIZE=3` (6 HIT y 7 MISS):

```text
Consultas          : 13  (lineas invalidas: 0)
CACHE HIT / MISS   : 6 / 7  (tasa de acierto 46.2 %)
Tiempo total prom. : motor 0.536 ms | cache 0.270 ms
Consultas comparadas: 5
  whale captain ship              motor     0.679 ms   cache    0.276 ms   (2.5x mas rapida)
  quijote sancho                  motor     0.446 ms   cache    0.248 ms   (1.8x mas rapida)
  vampire castle night            motor     0.711 ms   cache    0.268 ms   (2.7x mas rapida)
  love marriage                   motor     0.479 ms   cache    0.274 ms   (1.7x mas rapida)
  island treasure pirate          motor     0.502 ms   cache    0.278 ms   (1.8x mas rapida)
Grafico guardado en: resultados/buscador/rendimiento_cache.png
```

![Rendimiento del buscador: motor vs caché](resultados/buscador/rendimiento_cache.png)

**Interpretación:** responder desde la caché fue entre **1,7 y 2,7 veces más rápido**. El trabajo del motor es pequeño (0,005 a 0,04 ms), porque el índice ya está en memoria y solo se suman unas pocas listas. La mayor parte del tiempo de un MISS es la **comunicación entre procesos**: la consulta hace un viaje extra por los pipes entre la caché y el motor, y el motor debe ser planificado por el sistema operativo para responder. Un HIT se ahorra ese viaje. Los tiempos son de menos de 1 ms y varían entre ejecuciones según la carga del computador.

#### Finalización controlada

Al escribir `salir` (o con Ctrl+D o Ctrl+C):

1. el buscador **cierra su pipe** hacia la caché;
2. la caché lee **fin de archivo**, cierra su pipe hacia el motor y lo espera con `waitpid`;
3. el motor lee fin de archivo, libera la memoria y termina con código 0;
4. el buscador espera a la caché con `waitpid`, cierra el log y muestra un resumen (consultas, HIT, MISS y ubicación del log).

Con Ctrl+C la señal llega a todo el grupo de procesos de la terminal. El menú la ignora mientras el buscador corre (y sigue funcionando después), y la caché y el motor también la ignoran. Solo el buscador la atiende, y cierra la cadena en orden. Si el motor muere a mitad de la sesión, la caché lo detecta (el pipe se cierra), avisa al buscador con `ERROR;...` y todo termina sin dejar procesos huérfanos.

### 1.5 Análisis de rendimiento del índice invertido (opción 10)

La opción **10** incorpora una capa de observabilidad automatizada sobre la construcción paralela del índice invertido (opción 8), ejecutando experimentos controlados para distintas cantidades de hilos y generando gráficos de rendimiento mediante Python sin intervención manual.

#### Arquitectura y flujo de ejecución

```text
                   fork + execv              fork + execv + pipe (stdout)
  bin/SistOpe ───────────────────► bin/rendimiento ─────────────────────────► bin/indice
  (menú, opción 10)                coordinador C++                            generador índice
                                   CANT_THREADS = {1,2,4,8,16}                (indiceInvModule)
                                       │                                           │
                                       ├──► data/logs/rendimiento_indice.csv       ▼
                                       │    (id;inicio;termino;threads;libros;tiempo_s)  data/indice_invertido.idx
                                       │                                           data/mapeo_libros.txt
                                       └──► python3 scripts/analisis_rendimiento.py
                                                │
                                                ▼
                                            resultados/rendimiento/
                                            ├── 01_tiempo_vs_threads.png
                                            ├── 02_speedup_vs_threads.png
                                            └── 03_productividad_vs_threads.png
```

- **Generador independiente (`bin/indice`, `src/indice.cpp`):** reutiliza exactamente la misma lógica paralela de `indiceInvModule.cpp` (`pthread` + semáforos POSIX), pero sin interfaz interactiva ni pausas por teclado, leyendo `N_THREADS` desde el entorno e informando `LIBROS=<N>` al coordinador.
- **Coordinador (`bin/rendimiento`, `src/rendimiento.cpp`):** valida ejecutables y rutas, recorre secuencialmente `CANT_THREADS = {1, 2, 4, 8, 16}`, fija `N_THREADS` mediante `setenv()`, lanza `bin/indice` con `fork()` + `execv()`, espera su término con `waitpid()` antes de pasar a la siguiente configuración y mide cada ejecución con reloj monótono (`std::chrono::steady_clock`).
- **Condiciones invariantes:** todas las corridas procesan el mismo conjunto de **63 libros** (`data/LIBROS`), en el mismo equipo, con el mismo algoritmo y formato de salida; únicamente varía `N_THREADS`.

#### Registro de ejecuciones (`PATH_LOG_RENDIMIENTO`)

Cada análisis **crea el log de nuevo** y agrega una fila por ejecución, separada por `;`, con identificador, fecha y hora de inicio y de término, cantidad de threads, libros procesados y tiempo total en segundos. Extracto de ejecución real:

```text
id;inicio;termino;threads;libros;tiempo_s
1;2026-12-14 16:00:36;2026-12-14 16:00:40;1;63;3.828968
2;2026-12-14 16:00:40;2026-12-14 16:00:42;2;63;2.048624
3;2026-12-14 16:00:42;2026-12-14 16:00:43;4;63;1.286140
4;2026-12-14 16:00:43;2026-12-14 16:00:44;8;63;1.108264
5;2026-12-14 16:00:44;2026-12-14 16:00:45;16;63;1.172007
```

#### Análisis y gráficos en Python (`scripts/analisis_rendimiento.py`)

Al finalizar las 5 ejecuciones, `bin/rendimiento` invoca automáticamente `PYTHON_BIN PATH_PYTHON_RENDIMIENTO PATH_LOG_RENDIMIENTO PATH_GRAFICOS_RENDIMIENTO`. El script usa `matplotlib` con backend `Agg` (sin abrir ventanas) y exporta tres gráficos en `PATH_GRAFICOS_RENDIMIENTO`:

1. **`01_tiempo_vs_threads.png` (obligatorio):** tiempo total de construcción ($T_p$, en segundos) frente a la cantidad de threads ($p$), destacando el punto de menor tiempo.
2. **`02_speedup_vs_threads.png` (complementario):** aceleración real $S_p = T_1 / T_p$ comparada con el speedup lineal ideal ($S_p = p$).
3. **`03_productividad_vs_threads.png` (complementario):** productividad del sistema medida como $\text{libros} / T_p$ (libros procesados por segundo).

Resultados obtenidos sobre el corpus completo (63 libros, ~62 MB):

| Threads ($p$) | Libros | Tiempo total $T_p$ (s) | Speedup ($T_1 / T_p$) | Productividad (libros/s) |
|---:|---:|---:|---:|---:|
| 1 | 63 | 3.8290 | 1.00x | 16.45 |
| 2 | 63 | 2.0486 | 1.87x | 30.75 |
| 4 | 63 | 1.2861 | 2.98x | 48.98 |
| **8** | **63** | **1.1083** | **3.45x** | **56.85** |
| 16 | 63 | 1.1720 | 3.27x | 53.75 |

![Rendimiento del índice invertido: Tiempo vs. Threads](resultados/rendimiento/01_tiempo_vs_threads.png)

![Aceleración (Speedup) del índice invertido](resultados/rendimiento/02_speedup_vs_threads.png)

![Productividad del índice invertido por cantidad de threads](resultados/rendimiento/03_productividad_vs_threads.png)

**Interpretación:** al pasar de 1 a 2 y 4 threads, el tiempo cae de **3,829 s** a **2,049 s** (`1,87x`) y **1,286 s** (`2,98x`), mostrando un escalamiento cercano al ideal porque cada worker tokeniza y cuenta su libro en un mapa local fuera de la sección crítica. El mejor rendimiento se alcanza con **8 threads** (**1,108 s**, speedup de **3,45x** y **56,85 libros/s**). Con **16 threads** el tiempo sube levemente a **1,172 s** (`3,27x`), comportamiento esperado por la Ley de Amdahl y por la sobrecarga de planificación del sistema operativo (cambios de contexto), la contención en el semáforo `mutexIndice` al fusionar los conteos locales y el cuello de botella de entrada/salida en disco y escritura secuencial del archivo `.idx` final.

### 1.6 Estadísticas del juego multiplayer (opción 11)

La opción **11** ejecuta el programa de Python `scripts/estadisticas_juego.py` (`PATH_PYTHON_ESTADISTICAS`) sobre el log del juego (`PATH_LOG_JUEGO`). En una sola ejecución calcula **seis estadísticas** y guarda **todos** los gráficos PNG en `PATH_GRAFICOS_JUEGO`, sin abrir ventanas.

```text
bin/servidor ──► data/juego.log ──► SistOpe (opción 11) ──fork+execvp──► python3 estadisticas_juego.py ──► resultados/estadisticas_juego/*.png
(partidas reales)  (id_partida;...)   valida el log antes de lanzar        valida, agrupa por partida,        01 … 06
                                                                           calcula y grafica
```

#### Origen de los datos e identificación de partidas

- **El log es el de la Entrega 3:** lo escribe `bin/servidor` en `LOG_FILE`; en esta entrega también acepta el nombre `PATH_LOG_JUEGO`.
- **Se agregó `id_partida`.** El formato anterior no permitía distinguir partidas dentro del mismo archivo. Cada ejecución del servidor juega **una** partida, así que al iniciar lee el log, toma el mayor `id_partida` registrado y le suma 1 (lo muestra como `[servidor] partida #N`).
- **La hora ahora tiene milisegundos**, para poder medir tiempos de respuesta.
- **Nuevo formato:**

```text
id_partida;fecha_hora;jugador;equipo;evento;info
5;2026-12-17 05:47:34.228;-;-;INICIO_PARTIDA;rondas=3
5;2026-12-17 05:47:34.235;Ana;EquipoB;TURNO;ronda=1
5;2026-12-17 05:47:35.620;Ana;EquipoB;ELIGE;BAJO,ronda=1
5;2026-12-17 05:47:38.034;Bruno;EquipoA;TURNO;ronda=1
5;2026-12-17 05:47:38.570;Bruno;EquipoA;ELIGE;ALTO,ronda=1
5;2026-12-17 05:47:38.577;Bruno;EquipoA;RONDA_RESUELTA;ronda=1,puntos=0,total=0,Ronda anterior: tú ALTO, rival BAJO -> 0 pts
5;2026-12-17 05:47:38.584;Diego;EquipoB;RONDA_RESUELTA;ronda=1,puntos=5,total=5,Ronda anterior: tú BAJO, rival ALTO -> 5 pts
```

**Partidas reales.** `data/juego.log` contiene **11 partidas** jugadas con el **servidor real** y **cuatro clientes reales** (`bin/cliente`) conectados por TCP: **10 completas** (de 3 a 6 rondas) y **1 interrumpida** (#11), en la que un jugador abandona en la ronda 2. Para juntar varias partidas sin coordinar a cuatro personas cada vez, el script `scripts/jugar_partidas.py` "teclea" por cada jugador con `pexpect`: escribe su nombre, las rondas (el host) y una jugada cuando el cliente muestra `Es tu turno`. Cada jugador tiene un estilo propio (qué jugadas prefiere y cuánto tarda en decidir). **Ninguna línea del log se escribió a mano:** todas las registró el servidor durante el juego. Las partidas jugadas por personas con la opción 3 se agregan al mismo log, con el `id_partida` siguiente.

#### Validación y procesamiento

1. **Validación del log:** el menú revisa que exista, que se pueda leer y que no esté vacío antes de lanzar Python. Después el script valida cada línea: 6 campos, `id_partida` entero, fecha con milisegundos y evento conocido. Las líneas inválidas se informan y se ignoran.
2. **Agrupación por partida:** agrupa los eventos por `id_partida` e identifica jugadores, equipos (`ASIGNA_EQUIPO`), acciones (`ELIGE`), resultados (`RONDA_RESUELTA`, `FIN_PARTIDA`), inicio y término.
3. **Partidas interrumpidas:** una partida es *interrumpida* si alguien se desconecta **antes** de `FIN_PARTIDA` (en las partidas normales, los `DESCONECTA` aparecen después, cuando los clientes se cierran).
4. **Datos faltantes:** si para alguna estadística faltan datos (por ejemplo, un log sin eventos `ELIGE`), la omite e informa el motivo (`[FALTAN DATOS] ...`). También advierte si hay menos de 10 partidas.

#### Las estadísticas

Los números son los del log incluido en el repositorio (11 partidas, 704 eventos, 6 jugadores).

**Estadística 1: Jugadores por equipo y partida**

| | |
|---|---|
| **Objetivo** | Verificar que cada partida se jugó con los equipos completos (regla: 4 jugadores, 2 equipos de 2). |
| **Datos** | `id_partida`, `jugador`, `equipo` de los eventos `ASIGNA_EQUIPO`. |
| **Cálculo** | Jugadores **únicos** por equipo en cada partida (conjunto de nombres). |
| **Gráfico** | Barras agrupadas: `01_jugadores_por_equipo.png`. |
| **Interpretación** | Las 11 partidas tienen exactamente 2 jugadores en `EquipoA` y 2 en `EquipoB`, incluida la interrumpida (#11): el abandono ocurrió después del reparto. Esto confirma que el servidor solo inicia una partida con la sala completa y reparte los equipos de forma equilibrada. |

![Jugadores por equipo y partida](resultados/estadisticas_juego/01_jugadores_por_equipo.png)

**Estadística 2: Partidas ganadas por equipo**

| | |
|---|---|
| **Objetivo** | Ver cómo se reparten las victorias entre los equipos. |
| **Datos** | `ganador` del evento `FIN_PARTIDA` de cada partida. |
| **Cálculo** | Cantidad y porcentaje de partidas ganadas por `EquipoA`, `EquipoB` o empatadas. |
| **Gráfico** | Torta: `02_partidas_ganadas.png`. |
| **Interpretación** | `EquipoA` ganó **5** partidas (45,5 %) y `EquipoB` **6** (54,5 %); no hubo empates. El reparto es casi parejo, lo esperable porque los jugadores se asignan a los equipos **al azar** en cada partida: la etiqueta del equipo no da ventaja. La #11 se decidió por los puntos acumulados al momento del abandono (6 contra 1). |

![Partidas ganadas por equipo](resultados/estadisticas_juego/02_partidas_ganadas.png)

**Estadística 3: Duración de las partidas**

| | |
|---|---|
| **Objetivo** | Medir cuánto dura una partida y de qué depende. |
| **Datos** | `id_partida` y las horas de `INICIO_PARTIDA` y `FIN_PARTIDA`; rondas jugadas (`RONDA_RESUELTA`). |
| **Cálculo** | Duración = hora de fin − hora de inicio (segundos). Promedio solo de las partidas completas. |
| **Gráfico** | Líneas, con la duración y las rondas de cada partida y una línea de promedio: `03_duracion_partidas.png`. |
| **Interpretación** | Las 10 partidas completas duraron en promedio **22,6 s** (entre 14,4 s y 29,4 s). La duración depende sobre todo de las **rondas configuradas**: unos **5,4 s por ronda** (4 turnos de ~1,3 s), y las de 5 y 6 rondas son las más largas. La #11 duró 6,9 s porque terminó en la ronda 2 por el abandono, y por eso no se cuenta en el promedio. |

![Duración de las partidas](resultados/estadisticas_juego/03_duracion_partidas.png)

**Estadística 4: Resultados de la acción ELIGE (frecuencia de jugadas)**

| | |
|---|---|
| **Objetivo** | Conocer qué jugadas se eligen; equivale a los "resultados del dado" del enunciado, porque este juego no usa dados. |
| **Datos** | Eventos `ELIGE` (jugador y jugada `BAJO`/`MEDIO`/`ALTO`). |
| **Cálculo** | Frecuencia de cada jugada, en total y por jugador. |
| **Gráfico** | Barras agrupadas por jugador: `04_jugadas.png`. |
| **Interpretación** | De **172** jugadas, **MEDIO** fue la más elegida (64, 37 %), seguida de **BAJO** y **ALTO** (54 cada una, 31 %). Los estilos de cada jugador se ven claramente: **Bruno** elige ALTO 20 de 33 veces (61 %) y **Carla** BAJO 16 de 28 (57 %); **Elena** reparte en partes iguales (11/11/11), y **Ana** y **Felipe** prefieren MEDIO y casi no usan ALTO. |

![Frecuencia de jugadas](resultados/estadisticas_juego/04_jugadas.png)

**Estadística 5: Tiempo de respuesta de los jugadores**

| | |
|---|---|
| **Objetivo** | Medir cuánto tarda cada jugador en decidir una vez que es su turno. |
| **Datos** | Por partida y jugador: hora de `TURNO` (inicio del turno) y hora del `ELIGE` de esa misma ronda. |
| **Cálculo** | Tiempo de respuesta = hora de `ELIGE` − hora de `TURNO` (segundos, con milisegundos). |
| **Gráfico** | Violín por jugador, con su mediana y cantidad de turnos: `05_tiempo_respuesta.png`. |
| **Interpretación** | **Bruno** es el más rápido (mediana **0,62 s**, casi todas sus respuestas bajo 1,7 s) y **Elena** la más lenta (mediana **1,83 s**). Después vienen Diego (1,03 s), Carla (1,21 s), Felipe (1,52 s) y Ana (1,59 s). La forma del violín muestra además la variabilidad: Ana y Elena tienen distribuciones más anchas, es decir, tiempos menos constantes. |

![Tiempo de respuesta](resultados/estadisticas_juego/05_tiempo_respuesta.png)

**Estadística 6: Partidas jugadas y ganadas por jugador**

| | |
|---|---|
| **Objetivo** | Ver qué jugadores ganan más y relacionarlo con su forma de jugar. |
| **Datos** | Integrantes de cada equipo (`ASIGNA_EQUIPO`) y ganador (`FIN_PARTIDA`). |
| **Cálculo** | Por jugador: partidas jugadas, partidas en que su equipo ganó y porcentaje de victorias. |
| **Gráfico** | Barras (jugadas vs. ganadas, con el %): `06_victorias_por_jugador.png`. |
| **Interpretación** | **Diego** (6 de 7, 86 %) y **Felipe** (5 de 6, 83 %) son los que más ganan, y **Bruno** el que menos (2 de 8, 25 %). Se relaciona con la estadística 4: Bruno juega mucho ALTO, que da **0 puntos** contra un BAJO (y el rival gana 5); Felipe casi no usa ALTO y no se expone a esa pérdida. La muestra es pequeña (6 a 8 partidas por jugador) y cada victoria depende también del compañero de equipo, así que es una tendencia, no una conclusión definitiva. |

![Partidas jugadas y ganadas por jugador](resultados/estadisticas_juego/06_victorias_por_jugador.png)

#### Finalización

Al terminar, el script informa el archivo procesado, los eventos por tipo, las partidas (finalizadas, interrumpidas y sin terminar), los jugadores, los equipos, las estadísticas calculadas, los gráficos generados y la carpeta de resultados. Ejecución real:

```text
Archivo procesado : data/juego.log
Eventos validos   : 704  (lineas invalidas: 0)
Eventos por tipo  : ASIGNA_EQUIPO=44, CONECTA=44, DESCONECTA=44, ELIGE=172, ESTADO=22, FIN_PARTIDA=11, INICIO_PARTIDA=11, RONDAS=11, RONDA_RESUELTA=172, TURNO=173
Partidas          : 11  (finalizadas: 11, interrumpidas por abandono: 1, sin terminar: 0)
Jugadores         : 6  (Ana, Bruno, Carla, Diego, Elena, Felipe)
Equipos           : 2  (EquipoA, EquipoB)
Estadisticas      : 6 de 6 calculadas
Graficos generados:
  resultados/estadisticas_juego/01_jugadores_por_equipo.png
  ...
  resultados/estadisticas_juego/06_victorias_por_jugador.png
Resultados en     : resultados/estadisticas_juego
```

Si el log no existe o está vacío, el menú no lanza Python y muestra, por ejemplo: `[ERROR] No existe o no se puede leer el log del juego: /no/existe.log. Juegue partidas con la opcion 3 para generarlo.`

### Carpeta de libros (`data/LIBROS`)

`data/LIBROS` contiene **más de 50 MB (≈ 62 MB, 63 libros)** en formato `.txt` (UTF-8), organizados por género. Se pueden usar en las opciones 6 y 7.

| Carpeta | Contenido |
|---|---|
| `ciencia_ficcion/` | Wells, Verne, Shelley, Bellamy |
| `fantasia/` | Carroll, Baum, Barrie, Grimm, Andersen, Malory, Don Quijote (en español) |
| `drama/` | Shakespeare, Ibsen, Wilde, Goethe, Tolstói, Hugo, Dumas, Dostoievski, Dickens… |
| `biografia/` | Franklin, Grant, Douglass, Washington, San Agustín |
| `ciencias/` | Darwin, Newton, Faraday, Adam Smith, Gibbon, Kant |
| `naturaleza/` | Thoreau, Darwin (El viaje del Beagle), Muir, White |
| `misterio/`, `aventura/`, `terror/`, `poesia/` | Conan Doyle, Collins, Stevenson, Dumas, Defoe, Twain, Stoker, Whitman, Dante, Homero |

Fuente: Project Gutenberg (dominio público).

---

## 2. Instalación, ejecución y pruebas

### 2.1 Requisitos y preparación

Usar **Linux o WSL**, `g++` con C++17, GNU `make`, Bash y Python 3 para las pruebas. Ejecutar desde la **raíz del proyecto**, porque las rutas relativas de `.env` y los datos se interpretan desde el directorio de trabajo.

```bash
git clone https://github.com/CristobalEsp01/bash-tardos.git
cd bash-tardos
cp .env.example .env
make
```

`make` **genera desde el código fuente** diez ejecutables: `bin/SistOpe`, `bin/admin`, `bin/multi`, `bin/servidor`, `bin/cliente`, `bin/buscador`, `bin/cache`, `bin/motor`, `bin/indice` y `bin/rendimiento`. `make clean` elimina objetos y esos ejecutables; después ejecutar `make` otra vez.

Los análisis en Python requieren **Python 3.8 o superior** (probado con 3.10.12) y las bibliotecas de `requirements.txt` (probado con matplotlib 3.10; `pexpect` solo lo usa `scripts/jugar_partidas.py` para generar partidas):

```bash
pip install -r requirements.txt
``` `.env` es local y no se sube; `.env.example` incluye valores de ejemplo para las variables requeridas de cada tarea.

### 2.2 Menú principal

```bash
./bin/SistOpe -u <usuario> -p <password> [-f <archivo.txt>]
```

`-u` y `-p` son obligatorios; `-f` proporciona el archivo que usa la opción **6**. Ejemplos:

```bash
./bin/SistOpe -u MaxAR -p 1001 -f data/LIBROS/drama/hamlet_shakespeare.txt
./bin/SistOpe -u maria -p 1002
make run ARGS='-u MaxAR -p 1001 -f data/LIBROS/fantasia/don_quijote_cervantes_es.txt'
```

Los datos de prueba actuales contienen `MaxAR / 1001` (ADMIN), `maria / 1002` y `pedro / 1003` (GENERAL). Con `ADMIN_PERFIL=ADMIN`, ADMIN puede usar opciones **0–8** y GENERAL puede usar **0 y 2–8**. El menú muestra `[sin permiso]` y rechaza una elección no autorizada.

### 2.3 Regresión de opciones anteriores

Tras compilar, entrar con ADMIN y GENERAL. Comprobar salida **0**, administración **1** (ADMIN; usar copias de datos si se modifican perfiles), matrices **2**, juego **3**, palíndromo **4**, función `f(x)` **5**, conteo de `-f` **6** y conteo de archivo **7**. Para probar matrices sin el menú:

```bash
./bin/multi "$PWD/data/test_matrices/A.txt" "$PWD/data/test_matrices/B.txt" "#" MaxAR ADMIN
```

`multi` necesita rutas absolutas al ejecutarse directamente; el menú convierte las rutas relativas que se ingresan en la opción 2.

### 2.4 Crear el índice

Con `.env` copiado de la plantilla y `make` ejecutado:

```bash
./bin/SistOpe -u MaxAR -p 1001
# Elegir 8: Crear indice invertido
# Salida esperada: "Utilizando 4 threads; 63 libros procesados."
#                 "Tarea finalizada con éxito."

head -n 3 data/mapeo_libros.txt
grep -E '^(the|and);' data/indice_invertido.idx
grep '^1;' data/mapeo_libros.txt
```

`head` muestra IDs y rutas relativas; `grep` busca dos palabras del índice y la ruta del libro 1. Los nombres de salida se toman de `INDICE_INVERTIDO_PATH` y `MAPEO_LIBROS_PATH`; si se cambian en `.env`, usar esas rutas al inspeccionar. Para comparar otra cantidad de workers, exportar `N_THREADS=1` o ejecutarlo en el proceso:

```bash
N_THREADS=1 ./bin/SistOpe -u MaxAR -p 1001
# Elegir 8 de nuevo: salida esperada "Utilizando 1 threads; 63 libros procesados."
```

Las rutas y `N_THREADS` no tienen valor por defecto: sin `.env`, definirlas en el entorno del proceso antes de elegir 8.

### 2.5 Ejecutar el juego en cinco terminales

También se puede usar la opción **3** del menú en cada terminal. Manualmente, iniciar servidor y luego cuatro clientes:

```bash
# Terminal 1
LOG_FILE=data/juego.log PORT=5000 BIND_ADDR=127.0.0.1 ./bin/servidor

# Terminal 2
HOST=127.0.0.1 PORT=5000 ./bin/cliente
# Terminal 3
HOST=127.0.0.1 PORT=5000 ./bin/cliente
# Terminal 4
HOST=127.0.0.1 PORT=5000 ./bin/cliente
# Terminal 5
HOST=127.0.0.1 PORT=5000 ./bin/cliente
```

Cada cliente pide un nombre. Antes de conectar el cuarto, el primero puede enviar `RONDAS 1` para una partida breve. Luego, quien vea `Es tu turno` envía `1`, `2` o `3`. Salida esperada del servidor al iniciar: `[servidor] escuchando en 127.0.0.1:5000`; al acabar: `[servidor] cerrado.`. Los clientes reciben `=== FIN ===` y terminan cuando se cierra el socket. Revisar eventos con `tail -n 20 data/juego.log`.

Para jugar en otra máquina, configurar `BIND_ADDR` con una IPv4 de escucha del servidor y `HOST` con la IPv4 alcanzable de esa máquina; ambos deben usar el mismo `PORT`.

### 2.6 Pruebas y verificación

Ejecutar en Linux/WSL desde la raíz, después de `make`. Para no modificar los logs y gráficos de evidencia del repositorio, las pruebas guardan sus logs en `/tmp` cambiando la variable de entorno solo para ese comando.

**1. Política FIFO de la caché** (la secuencia del enunciado, con capacidad 3):

```bash
export PATH_LOG_BUSCADOR=/tmp/buscador_prueba.jsonl
printf "computador\nsistema operativo\nmemoria\ncomputador\nprocesos\ncomputador\nsalir\n" \
  | CACHE_SIZE=3 ./bin/buscador | grep -E '"origen_respuesta"|"reemplazada"'
```

Resultado esperado, en orden: `MOTOR_BUSQUEDA` ×3, `CACHE` (HIT), `MOTOR_BUSQUEDA` con `"reemplazada": "computador"` y `MOTOR_BUSQUEDA` con `"reemplazada": "sistema operativo"`.

**2. HIT, MISS y consulta sin resultados:**

```bash
printf "whale captain ship\nwhale captain ship\nxyz123\nsalir\n" | ./bin/buscador \
  | grep -E '"origen_respuesta"|"tiempo_motor_ms"|"libro"|Ningun|Consultas'
```

Resultado esperado:
- La primera consulta viene del motor, con Moby Dick en primer lugar.
- La repetición viene de `CACHE`, con `"tiempo_motor_ms": 0` y los mismos libros.
- `xyz123` responde `"respuesta": []` y el buscador sigue funcionando.
- Al final aparece `Consultas realizadas: 3 (CACHE HIT: 1, MISS: 2)`.

**3. Validación de la configuración del buscador** (cada comando termina con código 2 y no lanza los procesos):

```bash
echo salir | CACHE_SIZE=0 ./bin/buscador
echo salir | TOPK=abc ./bin/buscador
echo salir | INDICE_INVERTIDO_PATH=/no/existe.idx ./bin/buscador
```

```text
[ERROR] Configuracion del buscador: CACHE_SIZE debe ser un entero positivo (valor actual: '0').
[ERROR] Configuracion del buscador: TOPK debe ser un entero positivo (valor actual: 'abc').
[ERROR] Configuracion del buscador: INDICE_INVERTIDO_PATH: no existe el archivo /no/existe.idx. Genere el indice con la opcion 8 (Crear indice invertido).
```

**4. Análisis de la caché con el log de las pruebas anteriores:**

```bash
python3 scripts/analisis_buscador.py /tmp/buscador_prueba.jsonl /tmp/graficos_buscador
```

**5. Partidas automáticas del juego** (servidor y clientes reales; requiere `pip install pexpect`):

```bash
export PATH_LOG_JUEGO=/tmp/juego_prueba.log
python3 scripts/jugar_partidas.py --partidas 2 --desconexion
python3 scripts/estadisticas_juego.py /tmp/juego_prueba.log /tmp/graficos_juego
```

Resultado esperado:
- Se juegan 2 partidas: la segunda termina cuando un jugador abandona en la ronda 2.
- El log de prueba empieza con el encabezado `id_partida;fecha_hora;...`.
- Las estadísticas informan `Partidas: 2 (finalizadas: 2, interrumpidas por abandono: 1, ...)` y `6 de 6 calculadas`, y advierten que se recomiendan al menos 10 partidas.

**6. Log del juego inexistente:**

```bash
python3 scripts/estadisticas_juego.py /no/existe.log /tmp/g    # [ERROR] No existe el log del juego (código 2)
```

Desde el menú, la opción 11 hace la misma validación antes de lanzar Python.

**7. Rendimiento del índice:** `./bin/rendimiento` ejecuta las 5 configuraciones (1 a 16 threads) en alrededor de un minuto. Sobrescribe `PATH_LOG_RENDIMIENTO` y los gráficos de `PATH_GRAFICOS_RENDIMIENTO`; para no tocar los de evidencia, se pueden redirigir:

```bash
PATH_LOG_RENDIMIENTO=/tmp/rendimiento.csv PATH_GRAFICOS_RENDIMIENTO=/tmp/graficos_rendimiento ./bin/rendimiento
```

**8. Opciones anteriores:** seguir la regresión manual de [2.3](#23-regresión-de-opciones-anteriores) (palíndromo, f(x), conteos, matrices y administración).

### 2.7 Usar el buscador (opción 9)

```bash
pip install -r requirements.txt     # una vez, para el gráfico de la caché
./bin/SistOpe -u MaxAR -p 1001
# 1) Elegir 8 para generar data/indice_invertido.idx y data/mapeo_libros.txt (si no existen)
# 2) Elegir 9 y escribir consultas, por ejemplo:
#      whale captain ship        -> MISS (lo responde el motor)
#      whale captain ship        -> HIT  (lo responde la cache)
#      xyz123                    -> respuesta vacia, el sistema sigue funcionando
#      salir                     -> cierra buscador, cache y motor
# 3) Al volver al menu se genera resultados/buscador/rendimiento_cache.png
```

Para ver la política FIFO con pocas consultas, usar `CACHE_SIZE=3`, que es el valor de `.env.example`. Las variables también se pueden cambiar para una sola ejecución:

```bash
CACHE_SIZE=100 TOPK=10 ./bin/SistOpe -u MaxAR -p 1001
```

Los tres programas también pueden ejecutarse por separado para probarlos. Por ejemplo, `./bin/motor` lee consultas desde el teclado y responde JSON en una línea, después de la línea `LISTO;...`.

### 2.8 Ejecutar el análisis de rendimiento del índice (opción 10)

Con `.env` configurado y los binarios compilados con `make`:

```bash
./bin/SistOpe -u MaxAR -p 1001
# Elegir 10: Analisis de rendimiento del indice invertido
```

El coordinador ejecuta automáticamente el generador con `1, 2, 4, 8 y 16` threads, guarda el log en `PATH_LOG_RENDIMIENTO` (`data/logs/rendimiento_indice.csv`), invoca `scripts/analisis_rendimiento.py` y guarda los tres gráficos PNG en `PATH_GRAFICOS_RENDIMIENTO` (`resultados/rendimiento/`). También puede ejecutarse directamente sin el menú mediante `./bin/rendimiento`.

### 2.9 Estadísticas del juego (opción 11)

```bash
./bin/SistOpe -u MaxAR -p 1001
# Elegir 11: Estadisticas del juego multiplayer
```

Procesa `PATH_LOG_JUEGO` (`data/juego.log`, que ya trae 11 partidas reales) y guarda los seis gráficos en `PATH_GRAFICOS_JUEGO` (`resultados/estadisticas_juego/`). También se puede ejecutar directamente con `python3 scripts/estadisticas_juego.py data/juego.log resultados/estadisticas_juego`.

**Agregar partidas:**

- **Jugadas por personas:** usar la opción 3 (servidor en una terminal y cuatro clientes en otras, ver 2.5). Cada partida se agrega al log con el `id_partida` siguiente.
- **Automáticas:** con el servidor y los clientes reales, desde la raíz del proyecto:

```bash
python3 scripts/jugar_partidas.py --partidas 3                 # tres partidas completas
python3 scripts/jugar_partidas.py --partidas 1 --desconexion   # un jugador abandona en la ronda 2
```

### Estructura del proyecto

Seguir las reglas de [`docs/convenciones.md`](docs/convenciones.md).

```text
bin/          diez ejecutables generados por make
data/         usuarios/perfiles binarios, matrices de prueba, LIBROS/, índice, logs/
include/      headers, incluidos juego.h, indiceInvModule.h y busqueda.h
src/          menú, módulos, juego, servidor, cliente, buscador, cache, motor, indice y rendimiento
scripts/      Python: analisis_buscador.py, analisis_rendimiento.py, estadisticas_juego.py y jugar_partidas.py
resultados/   gráficos generados por los análisis (buscador/, rendimiento/, estadisticas_juego/)
docs/         enunciados y convenciones
.env.example  plantilla de configuración
Makefile      compilación de los diez programas
requirements.txt  bibliotecas de Python para los análisis
```

---

## 3. Variables de entorno

`cargarConfiguracion()` lee primero los valores del **entorno del proceso**, después `.env` y, **solo para parámetros opcionales**, los valores por defecto del programa. Un valor definido como cadena vacía también tiene prioridad: la tarea que lo necesita lo rechaza si no es válido. `.env.example` muestra una configuración completa; copiarlo a `.env` o exportar las variables requeridas antes de ejecutar cada tarea. Las rutas relativas se resuelven desde el directorio de trabajo.

| Variable | Uso | Por defecto |
|---|---|---|
| `USER_FILE` | Archivo binario de usuarios. | `data/USUARIOS.txt` |
| `PERFIL_FILE` | Archivo binario de perfiles y permisos. | `data/PERFILES.txt` |
| `ADMIN_BIN` | Ejecutable de administración (opción 1). | `bin/admin` |
| `MULTI_BIN` | Ejecutable de matrices (opción 2). | `bin/multi` |
| `JUEGO_SERVIDOR_BIN` | Ejecutable que el menú lanza al iniciar servidor (opción 3). | `bin/servidor` |
| `JUEGO_CLIENTE_BIN` | Ejecutable que el menú lanza al conectarse (opción 3). | `bin/cliente` |
| `LIBROS_DIR` | Carpeta de libros `.txt` (sugerida en opción 7; entrada de opción 8). | `data/LIBROS` |
| `ADMIN_PERFIL` | Nombre de perfil con acceso exclusivo a opción 1. | `ADMIN` |
| `N_THREADS` | Workers del índice; entero positivo sujeto al límite descrito en [1.3](#13-índice-invertido-paralelo). **Obligatoria para opción 8.** | — |
| `INDICE_INVERTIDO_PATH` | Ruta de salida del índice. **Obligatoria para opción 8.** | — |
| `MAPEO_LIBROS_PATH` | Ruta de salida `id;nombre del libro`. **Obligatoria para opción 8**; el buscador (opción 9) la lee. | — |
| `LOG_FILE` | Archivo de eventos del juego en modo append. **Obligatoria para servidor** (o `PATH_LOG_JUEGO`). | — |
| `HOST` | IPv4 literal de destino del cliente. | `127.0.0.1` |
| `PORT` | Puerto TCP, entero entre **1 y 65535**, usado por servidor y clientes. | `5000` |
| `BIND_ADDR` | IPv4 literal de escucha del servidor. | `0.0.0.0` |
| `CACHE_SIZE` | Máximo de consultas distintas guardadas en la caché del buscador; entero positivo. **Obligatoria para opción 9.** | — (ejemplo: 3) |
| `TOPK` | Máximo de libros por respuesta del buscador; entero positivo. **Obligatoria para opción 9.** | — (ejemplo: 3) |
| `PATH_BUSCADOR` | Programa buscador (proceso 1, interfaz). | `bin/buscador` |
| `PATH_CACHE` | Programa caché (proceso 2). | `bin/cache` |
| `PATH_MOTOR_BUSQUEDA` | Programa motor de búsqueda (proceso 3). | `bin/motor` |
| `PATH_LOG_BUSCADOR` | Log de consultas en formato JSONL; su carpeta se crea si no existe. | `data/logs/buscador.jsonl` |
| `PATH_ANALISIS_BUSCADOR` | Script de Python que analiza el log de consultas. | `scripts/analisis_buscador.py` |
| `PATH_GRAFICOS_BUSCADOR` | Carpeta donde se guarda `rendimiento_cache.png` (se crea si no existe). | `resultados/buscador` |
| `PATH_GENERADOR_INDICE` | Programa generador del índice sin interfaz interactiva usado por el coordinador. | `bin/indice` |
| `PATH_ANALISIS_RENDIMIENTO` | Programa coordinador de análisis de rendimiento (opción 10). | `bin/rendimiento` |
| `PATH_LOG_RENDIMIENTO` | Archivo CSV donde el coordinador registra los tiempos de cada ejecución. | `data/logs/rendimiento_indice.csv` |
| `PATH_PYTHON_RENDIMIENTO` | Script de Python que procesa el log de rendimiento y genera los gráficos. | `scripts/analisis_rendimiento.py` |
| `PATH_GRAFICOS_RENDIMIENTO` | Carpeta donde se guardan los gráficos PNG de rendimiento (se crea si no existe). | `resultados/rendimiento` |
| `PATH_LOG_JUEGO` | Log del juego (nombre del enunciado). Si está definida, reemplaza a `LOG_FILE`: el servidor escribe ahí y la opción 11 lo lee. | — (ejemplo: `data/juego.log`) |
| `PATH_PYTHON_ESTADISTICAS` | Script de Python de las estadísticas del juego (opción 11). | `scripts/estadisticas_juego.py` |
| `PATH_GRAFICOS_JUEGO` | Carpeta donde se guardan los seis gráficos del juego (se crea si no existe). | `resultados/estadisticas_juego` |
| `PYTHON_BIN` | Intérprete con el que el menú y el coordinador ejecutan los análisis en Python. | `python3` |

El enunciado sugiere los nombres `PATH_INDICE_INVERTIDO` y `PATH_MAPA_LIBROS`; se mantienen `INDICE_INVERTIDO_PATH` y `MAPEO_LIBROS_PATH` de la Entrega 3 porque cumplen la misma función.

`HOST`, `PORT` y `BIND_ADDR` se validan antes de iniciar el proceso de juego correspondiente. `LOG_FILE` no bloquea el menú, el índice ni el cliente; `N_THREADS` y las dos rutas del índice no bloquean las otras opciones del menú. Las carpetas padre de los archivos de salida deben existir y permitir escritura; el programa no crea directorios faltantes.

Ejemplo sin `.env`, usando valores del proceso para el índice:

```bash
N_THREADS=4 \
INDICE_INVERTIDO_PATH=data/indice_invertido.idx \
MAPEO_LIBROS_PATH=data/mapeo_libros.txt \
./bin/SistOpe -u MaxAR -p 1001
# Elegir opción 8
```

Ejemplo de prioridad: si `.env` dice `PORT=5000`, `PORT=6000 ./bin/cliente` intenta conectarse al **6000**. Servidor y cliente lanzados desde el menú heredan el entorno y también leen `.env` desde la raíz.

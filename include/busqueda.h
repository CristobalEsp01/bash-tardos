#ifndef BUSQUEDA_H
#define BUSQUEDA_H

// =====================================================================
// Piezas compartidas por los tres programas del buscador:
//   bin/buscador (interfaz) -> bin/cache -> bin/motor (indice invertido)
//
// Comunicacion entre procesos (IPC): PIPES ANONIMOS. Cada programa lanza
// al siguiente con fork() + execv() y le conecta dos pipes:
//   padre --(pipe 1)--> stdin del hijo     (consultas)
//   padre <--(pipe 2)-- stdout del hijo    (respuestas JSON)
// Cada mensaje es UNA linea de texto terminada en '\n'.
//
// Protocolo:
//   1) Al iniciar, el hijo envia una linea de estado:
//        LISTO;<palabras>;<libros>;<ms de carga>[;<capacidad cache>]
//        ERROR;<mensaje>
//   2) Luego, por cada consulta (una linea de texto) responde una linea
//      con un objeto JSON (ver struct Respuesta).
//   3) Para terminar, el padre cierra su extremo de escritura: el hijo lee
//      fin de archivo (EOF), libera sus recursos y termina con exit(0).
// =====================================================================

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include <sys/types.h>

namespace busqueda {

struct ResultadoLibro {
    std::string libro;        // nombre real (desde el mapa de libros)
    std::uint64_t score = 0;  // suma de apariciones de las palabras consultadas
};

// Mensaje de respuesta (se envia y se muestra como JSON).
struct Respuesta {
    std::string query;
    std::string origen;                 // "CACHE" o "MOTOR_BUSQUEDA"
    double tiempoCacheMs = 0;
    double tiempoMotorMs = 0;
    double tiempoTotalMs = 0;
    int topk = 0;
    std::vector<ResultadoLibro> respuesta;

    // Campo adicional (permitido por el enunciado): estado de la cache
    // despues de la consulta, para ver la politica de reemplazo en accion.
    bool conEstadoCache = false;
    std::string eventoCache;            // "HIT" o "MISS"
    int capacidadCache = 0;
    std::vector<std::string> entradasCache;   // de la mas antigua a la mas nueva
    std::string reemplazada;            // consulta expulsada en esta operacion ("" si ninguna)
};

// JSON: legible = con saltos de linea e indentacion (pantalla);
// compacto = una sola linea (mensajes por pipe y log JSONL).
std::string aJson(const Respuesta& r, bool legible);
bool desdeJson(const std::string& texto, Respuesta& r, std::string& error);
std::string escaparJson(const std::string& texto);
std::string numeroJson(double valor);   // 0.35, 24.5, 0 (maximo 3 decimales)

// Clave de la cache: palabras normalizadas separadas por un espacio.
// "  Anillo   ROJO " y "anillo rojo" comparten clave; el orden se respeta.
std::string claveConsulta(const std::string& consulta);

// Milisegundos transcurridos (reloj monotono, con decimales)
using Reloj = std::chrono::steady_clock;
double msDesde(Reloj::time_point inicio);

// Fecha y hora local con milisegundos: "2026-12-13 23:10:05.123"
std::string fechaHoraActual();

// ---------------------------------------------------------------------
// Canal de lineas sobre dos descriptores de archivo (pipes).
// ---------------------------------------------------------------------
class Canal {
public:
    Canal() = default;
    Canal(int fdLectura, int fdEscritura) : lectura_(fdLectura), escritura_(fdEscritura) {}

    bool leerLinea(std::string& linea);              // false en EOF o error
    bool escribirLinea(const std::string& linea);    // false si el otro extremo se cerro
    void cerrarEscritura();                          // el otro proceso vera EOF
    void cerrarLectura();
    void cerrar() { cerrarEscritura(); cerrarLectura(); }

private:
    int lectura_ = -1;
    int escritura_ = -1;
    std::string pendiente_;   // bytes leidos que aun no forman una linea completa
};

// Lanza 'ejecutable' como proceso hijo con su stdin/stdout conectados a
// pipes. Devuelve false (con el motivo en error) si no pudo crearlo.
struct ProcesoHijo {
    pid_t pid = -1;
    Canal canal;
};
bool lanzarConPipes(const std::string& ejecutable, ProcesoHijo& hijo, std::string& error);

// Espera al hijo (waitpid). Devuelve su codigo de salida, o -1 si murio por
// una senal o no se pudo esperar.
int esperarHijo(pid_t pid);

}  // namespace busqueda

#endif

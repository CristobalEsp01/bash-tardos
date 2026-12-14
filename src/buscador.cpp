// =====================================================================
// buscador - BUSCADOR SistOpe (proceso 1, interfaz)
//
// Lo lanza el MENU PRINCIPAL (opcion 9). Este proceso lanza al cache,
// que a su vez lanza al motor:
//
//   SistOpe --fork/exec--> buscador --pipes--> cache --pipes--> motor
//
// - Muestra su PID y permite hacer multiples consultas.
// - Mide el tiempo total de cada consulta (lo que percibe el usuario).
// - Muestra el mensaje JSON completo.
// - Registra cada consulta en PATH_LOG_BUSCADOR (formato JSONL).
// - Termina de forma controlada con "salir", Ctrl+D o Ctrl+C: cierra el
//   pipe al cache, el cache cierra el del motor, y espera a ambos.
// =====================================================================
#include "busqueda.h"
#include "config.h"
#include "utils.h"

#include <cerrno>
#include <csignal>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include <unistd.h>

using namespace std;
using namespace busqueda;

namespace {

volatile sig_atomic_t interrumpido = 0;
void alInterrumpir(int) { interrumpido = 1; }

// Ctrl+C no mata al buscador: interrumpe la lectura y se sale ordenadamente
void instalarManejadorCtrlC() {
    struct sigaction sa{};
    sa.sa_handler = alInterrumpir;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;   // sin SA_RESTART: la lectura del teclado se interrumpe
    sigaction(SIGINT, &sa, nullptr);
}

// Quita caracteres de control (la consulta viaja como una linea por el pipe)
string limpiarConsulta(const string& texto) {
    string r;
    for (unsigned char c : texto) r += (c < 0x20 || c == 0x7F) ? ' ' : static_cast<char>(c);
    return trim(r);
}

string minusculas(string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

// Una linea JSON por consulta (JSONL)
string lineaLog(const Respuesta& r) {
    return string("{\"fecha\":\"") + fechaHoraActual() + "\"," +
           "\"pid\":" + to_string(getpid()) + "," +
           "\"query\":\"" + escaparJson(r.query) + "\"," +
           "\"origen\":\"" + r.origen + "\"," +
           "\"tiempo_cache_ms\":" + numeroJson(r.tiempoCacheMs) + "," +
           "\"tiempo_motor_ms\":" + numeroJson(r.tiempoMotorMs) + "," +
           "\"tiempo_total_ms\":" + numeroJson(r.tiempoTotalMs) + "," +
           "\"topk\":" + to_string(r.topk) + "," +
           "\"cantidad_resultados\":" + to_string(r.respuesta.size()) + "}";
}

}  // namespace

int main() {
    signal(SIGPIPE, SIG_IGN);
    instalarManejadorCtrlC();

    const Config cfg = cargarConfiguracion();
    string error;
    if (!validarConfigBuscador(cfg, error)) {
        cerr << "[ERROR] Configuracion del buscador: " << error << '\n';
        return 2;
    }

    cout << "BUSCADOR SistOpe\n";
    cout << "PID: " << getpid() << '\n';
    cout << "Cargando indice invertido en el motor de busqueda...\n" << flush;

    ProcesoHijo cache;
    if (!lanzarConPipes(cfg.cacheBin, cache, error)) {
        cerr << "[ERROR] No se pudo iniciar el cache: " << error << '\n';
        return 3;
    }

    // Primera linea: LISTO;palabras;libros;ms;capacidad  o  ERROR;mensaje
    string estado;
    if (!cache.canal.leerLinea(estado)) estado = "ERROR;El cache termino al iniciar.";
    if (estado.rfind("LISTO;", 0) != 0) {
        cerr << "[ERROR] " << (estado.size() > 6 ? estado.substr(6) : estado) << '\n';
        cache.canal.cerrar();
        esperarHijo(cache.pid);
        return 3;
    }
    vector<string> partes;
    for (size_t i = 0, j; i <= estado.size(); i = j + 1) {
        j = estado.find(';', i);
        if (j == string::npos) j = estado.size();
        partes.push_back(estado.substr(i, j - i));
    }
    if (partes.size() >= 5) {
        cout << "Indice cargado: " << partes[1] << " palabras, " << partes[2] << " libros ("
             << partes[3] << " ms). CACHE_SIZE=" << partes[4] << ", TOPK=" << cfg.topk << ".\n";
    }
    cout << "Escriba una o mas palabras por consulta. Para terminar: salir\n\n";

    ofstream log(cfg.logBuscador, ios::app);
    if (!log) cerr << "[ADVERTENCIA] No se pudo abrir el log " << cfg.logBuscador << "; se continua sin registro.\n";

    int consultas = 0, hits = 0, misses = 0, codigo = 0;
    while (!interrumpido) {
        cout << (consultas == 0 ? "Ingrese consulta: " : "\nIngrese nueva consulta: ") << flush;
        string linea;
        if (!getline(cin, linea)) break;   // Ctrl+D o Ctrl+C
        const string consulta = limpiarConsulta(linea);
        if (consulta.empty()) continue;
        if (minusculas(consulta) == "salir") break;
        if (consulta.size() > 1000) {
            cout << "[ERROR] La consulta es demasiado larga (maximo 1000 caracteres).\n";
            continue;
        }

        const auto inicio = Reloj::now();
        string mensaje;
        if (!cache.canal.escribirLinea(consulta) || !cache.canal.leerLinea(mensaje)) {
            cerr << "[ERROR] El cache dejo de responder. Se cierra el buscador.\n";
            codigo = 4;
            break;
        }
        const double total = msDesde(inicio);
        if (mensaje.rfind("ERROR;", 0) == 0) {
            cerr << "[ERROR] " << mensaje.substr(6) << '\n';
            codigo = 4;
            break;
        }
        Respuesta r;
        if (!desdeJson(mensaje, r, error)) {
            cerr << "[ERROR] Respuesta invalida del cache: " << error << '\n';
            codigo = 4;
            break;
        }
        r.tiempoTotalMs = total;
        ++consultas;
        (r.origen == "CACHE" ? hits : misses)++;

        cout << aJson(r, true) << '\n';
        if (r.respuesta.empty()) cout << "(Ningun libro contiene las palabras consultadas.)\n";
        if (log) log << lineaLog(r) << '\n' << flush;
    }
    if (interrumpido) cout << "\nCtrl+C recibido.";

    // ---- Finalizacion controlada ----
    cout << "\nCerrando buscador: se cierra el pipe al cache y se espera a los procesos...\n";
    cache.canal.cerrarEscritura();   // cache lee EOF -> cierra el pipe al motor -> motor termina
    cache.canal.cerrarLectura();
    const int salidaCache = esperarHijo(cache.pid);
    log.close();
    if (codigo == 0 && salidaCache != 0) codigo = 5;

    cout << "Consultas realizadas: " << consultas << " (CACHE HIT: " << hits << ", MISS: " << misses << ")\n";
    cout << "Registro de consultas: " << cfg.logBuscador << '\n';
    return codigo;
}

// =====================================================================
// Ejecuta el generador de indice invertido para CANT_THREADS = {1,2,4,8,16},
// mide tiempos con reloj monotonico, registra el log y ejecuta el script
// de analisis en Python.
// =====================================================================
#include "config.h"
#include "utils.h"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

using namespace std;

namespace {

constexpr int CANT_THREADS[] = {1, 2, 4, 8, 16};

string formatearTimestamp(chrono::system_clock::time_point tp) {
    const time_t tiempo = chrono::system_clock::to_time_t(tp);
    tm local{};
    localtime_r(&tiempo, &local);
    ostringstream salida;
    salida << put_time(&local, "%Y-%m-%d %H:%M:%S");
    return salida.str();
}

int ejecutarExterno(const vector<string>& argumentos) {
    const bool buscarEnPath = argumentos[0].find('/') == string::npos;
    if (!buscarEnPath && access(argumentos[0].c_str(), X_OK) != 0) {
        cerr << "[ERROR] No se encontro el ejecutable '" << argumentos[0]
             << "' o no tiene permisos de ejecucion.\n";
        return -1;
    }

    cout.flush();
    cerr.flush();
    const pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return -1;
    }
    if (pid == 0) {
        vector<char*> argv;
        argv.reserve(argumentos.size() + 1);
        for (const auto& arg : argumentos) {
            argv.push_back(const_cast<char*>(arg.c_str()));
        }
        argv.push_back(nullptr);
        if (buscarEnPath) {
            execvp(argv[0], argv.data());
        } else {
            execv(argv[0], argv.data());
        }
        perror("execv");
        _exit(127);
    }

    int estado = 0;
    pid_t esperado = 0;
    do {
        esperado = waitpid(pid, &estado, 0);
    } while (esperado < 0 && errno == EINTR);

    if (esperado < 0) {
        perror("waitpid");
        return -1;
    }
    if (WIFEXITED(estado)) {
        return WEXITSTATUS(estado);
    }
    return -1;
}

bool ejecutarGeneradorIndice(const string& rutaBinario, int threads,
                             size_t& cantidadLibros, double& tiempoSegundos,
                             string& inicioStr, string& terminoStr, string& error) {
    if (setenv("N_THREADS", to_string(threads).c_str(), 1) != 0) {
        error = "No se pudo fijar N_THREADS en el entorno: " + string(strerror(errno));
        return false;
    }

    int tuberia[2];
    if (pipe(tuberia) != 0) {
        error = "pipe: " + string(strerror(errno));
        return false;
    }

    cout.flush();
    cerr.flush();

    const auto inicioSistema = chrono::system_clock::now();
    const auto inicioMonotonico = chrono::steady_clock::now();

    const pid_t pid = fork();
    if (pid < 0) {
        error = "fork: " + string(strerror(errno));
        close(tuberia[0]);
        close(tuberia[1]);
        return false;
    }

    if (pid == 0) {
        close(tuberia[0]);
        if (dup2(tuberia[1], STDOUT_FILENO) < 0) {
            perror("dup2");
            _exit(126);
        }
        close(tuberia[1]);

        char* argv[] = {const_cast<char*>(rutaBinario.c_str()), nullptr};
        execv(argv[0], argv);
        perror("execv");
        _exit(127);
    }

    close(tuberia[1]);
    string salidaHijo;
    char buffer[256];
    ssize_t leidos = 0;
    while ((leidos = read(tuberia[0], buffer, sizeof(buffer))) > 0) {
        salidaHijo.append(buffer, static_cast<size_t>(leidos));
    }
    close(tuberia[0]);

    int estado = 0;
    pid_t esperado = 0;
    do {
        esperado = waitpid(pid, &estado, 0);
    } while (esperado < 0 && errno == EINTR);

    const auto terminoMonotonico = chrono::steady_clock::now();
    const auto terminoSistema = chrono::system_clock::now();

    if (esperado < 0) {
        error = "waitpid: " + string(strerror(errno));
        return false;
    }
    if (!WIFEXITED(estado) || WEXITSTATUS(estado) != 0) {
        const int codigo = WIFEXITED(estado) ? WEXITSTATUS(estado) : -1;
        error = "El generador del indice fallo con codigo " + to_string(codigo) +
                " usando " + to_string(threads) + " threads.";
        return false;
    }

    tiempoSegundos = chrono::duration<double>(terminoMonotonico - inicioMonotonico).count();
    inicioStr = formatearTimestamp(inicioSistema);
    terminoStr = formatearTimestamp(terminoSistema);

    const string prefijo = "LIBROS=";
    const size_t pos = salidaHijo.find(prefijo);
    if (pos == string::npos) {
        error = "No se pudo determinar la cantidad de libros procesados desde el generador.";
        return false;
    }
    const string resto = trim(salidaHijo.substr(pos + prefijo.size()));
    try {
        cantidadLibros = static_cast<size_t>(stoull(resto));
    } catch (const exception&) {
        error = "Cantidad de libros invalida reportada por el generador: '" + resto + "'";
        return false;
    }
    return true;
}

} // namespace

int main() {
    const Config cfg = cargarConfiguracion();
    string error;
    if (!validarConfigRendimiento(cfg, error)) {
        cerr << "[ERROR] Configuracion de rendimiento: " << error << "\n";
        return 1;
    }

    ofstream log(cfg.logRendimiento, ios::out | ios::trunc);
    if (!log.is_open()) {
        cerr << "[ERROR] No se pudo abrir el archivo de log: " << cfg.logRendimiento << "\n";
        return 2;
    }
    log << "id;inicio;termino;threads;libros;tiempo_s\n";

    const size_t totalEjecuciones = sizeof(CANT_THREADS) / sizeof(CANT_THREADS[0]);
    size_t librosProcesados = 0;

    cout << "Iniciando analisis de rendimiento del indice invertido...\n";
    cout << "Configuraciones de threads: ";
    for (size_t i = 0; i < totalEjecuciones; ++i) {
        cout << CANT_THREADS[i] << (i + 1 < totalEjecuciones ? ", " : "\n");
    }
    cout << "----------------------------------------------------------------------\n";

    for (size_t i = 0; i < totalEjecuciones; ++i) {
        const int threads = CANT_THREADS[i];
        const int idEjecucion = static_cast<int>(i + 1);
        size_t libros = 0;
        double tiempoSegundos = 0.0;
        string inicioStr;
        string terminoStr;

        cout << "[" << idEjecucion << "/" << totalEjecuciones << "] Ejecutando con N_THREADS="
             << threads << "... " << flush;

        if (!ejecutarGeneradorIndice(cfg.generadorIndiceBin, threads, libros,
                                     tiempoSegundos, inicioStr, terminoStr, error)) {
            cout << "FALLO\n";
            cerr << "[ERROR] " << error << "\n";
            return 3;
        }

        librosProcesados = libros;
        log << idEjecucion << ';' << inicioStr << ';' << terminoStr << ';'
            << threads << ';' << libros << ';'
            << fixed << setprecision(6) << tiempoSegundos << '\n';
        log.flush();

        cout << "OK (" << libros << " libros en "
             << fixed << setprecision(4) << tiempoSegundos << " s)\n";
    }
    log.close();

    cout << "----------------------------------------------------------------------\n";
    cout << "Ejecutando analisis y generacion de graficos en Python...\n";
    const int codigoPython = ejecutarExterno({
        cfg.pythonBin,
        cfg.pythonRendimiento,
        cfg.logRendimiento,
        cfg.graficosRendimiento
    });
    if (codigoPython != 0) {
        cerr << "[ERROR] El script Python termino con codigo " << codigoPython
             << " (revise PYTHON_BIN y pip install -r requirements.txt).\n";
        return 4;
    }

    cout << "\n=== RESUMEN DE RENDIMIENTO ===\n";
    cout << "Ejecuciones realizadas : " << totalEjecuciones << "\n";
    cout << "Libros procesados      : " << librosProcesados << "\n";
    cout << "Configuraciones        : 1, 2, 4, 8, 16 threads\n";
    cout << "Log guardado en        : " << cfg.logRendimiento << "\n";
    cout << "Graficos guardados en  : " << cfg.graficosRendimiento << "\n";
    return 0;
}
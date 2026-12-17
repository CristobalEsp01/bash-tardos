#include "config.h"
#include "utils.h"

#include <arpa/inet.h>
#include <unistd.h>

#include <charconv>
#include <filesystem>
#include <fstream>
#include <map>

using namespace std;
namespace fs = std::filesystem;

Config cargarConfiguracion(const string& rutaEnv) {
    Config cfg;
    map<string, string> valoresEnv;
    ifstream archivo(rutaEnv);
    string linea;
    while (getline(archivo, linea)) {
        linea = trim(linea);
        if (linea.empty() || linea.front() == '#') continue;
        const size_t pos = linea.find('=');
        if (pos == string::npos) continue;
        const string clave = trim(linea.substr(0, pos));
        string valor = trim(linea.substr(pos + 1));
        if (valor.size() >= 2 && (valor.front() == '"' || valor.front() == '\'') &&
            valor.back() == valor.front()) {
            valor = valor.substr(1, valor.size() - 2);
        }
        valoresEnv[clave] = valor;
    }

    auto resolver = [&](const string& clave, string& destino) {
        const char* delSistema = getenv(clave.c_str());
        if (delSistema != nullptr) {
            destino = trim(delSistema);
        } else {
            auto it = valoresEnv.find(clave);
            if (it != valoresEnv.end()) destino = it->second;
        }
    };

    resolver("USER_FILE", cfg.userFile);
    resolver("PERFIL_FILE", cfg.perfilFile);
    resolver("ADMIN_BIN", cfg.adminBin);
    resolver("MULTI_BIN", cfg.multiBin);
    resolver("JUEGO_SERVIDOR_BIN", cfg.servidorBin);
    resolver("JUEGO_CLIENTE_BIN", cfg.clienteBin);
    resolver("LIBROS_DIR", cfg.librosDir);
    resolver("ADMIN_PERFIL", cfg.adminPerfil);
    resolver("N_THREADS", cfg.nThreads);
    resolver("INDICE_INVERTIDO_PATH", cfg.indiceInvertidoPath);
    resolver("MAPEO_LIBROS_PATH", cfg.mapeoLibrosPath);
    resolver("LOG_FILE", cfg.logFile);
    resolver("PATH_LOG_JUEGO", cfg.logFile);   // nombre del enunciado (Entrega 4); si esta, manda
    resolver("HOST", cfg.host);
    resolver("BIND_ADDR", cfg.bindAddr);
    resolver("CACHE_SIZE", cfg.cacheSize);
    resolver("TOPK", cfg.topk);
    resolver("PATH_BUSCADOR", cfg.buscadorBin);
    resolver("PATH_CACHE", cfg.cacheBin);
    resolver("PATH_MOTOR_BUSQUEDA", cfg.motorBin);
    resolver("PATH_LOG_BUSCADOR", cfg.logBuscador);
    resolver("PATH_ANALISIS_BUSCADOR", cfg.analisisBuscador);
    resolver("PATH_GRAFICOS_BUSCADOR", cfg.graficosBuscador);
    resolver("PYTHON_BIN", cfg.pythonBin);
    resolver("PATH_GENERADOR_INDICE", cfg.generadorIndiceBin);
    resolver("PATH_ANALISIS_RENDIMIENTO", cfg.analisisRendimiento);
    resolver("PATH_LOG_RENDIMIENTO", cfg.logRendimiento);
    resolver("PATH_PYTHON_RENDIMIENTO", cfg.pythonRendimiento);
    resolver("PATH_GRAFICOS_RENDIMIENTO", cfg.graficosRendimiento);
    resolver("PATH_PYTHON_ESTADISTICAS", cfg.pythonEstadisticas);
    resolver("PATH_GRAFICOS_JUEGO", cfg.graficosJuego);

    string puerto = "5000";
    resolver("PORT", puerto);
    const char* comienzo = puerto.data();
    const char* fin = comienzo + puerto.size();
    int parsed = 0;
    const auto resultado = from_chars(comienzo, fin, parsed);
    if (puerto.empty() || resultado.ec != errc{} || resultado.ptr != fin || parsed < 1 || parsed > 65535) {
        cfg.portError = "PORT debe ser un entero entre 1 y 65535.";
    } else {
        cfg.port = parsed;
    }
    return cfg;
}

static bool validarRutaSalida(const string& valor, const string& clave, string& error,
                             bool requiereDirectorioEscribible) {
    if (valor.empty()) {
        error = clave + " es obligatorio y no puede estar vacio.";
        return false;
    }
    error_code ec;
    const fs::path ruta(valor);
    const fs::path padre = ruta.has_parent_path() ? ruta.parent_path() : fs::path(".");
    if (!fs::is_directory(padre, ec)) {
        error = clave + ": carpeta de salida inexistente o invalida: " + padre.string();
        return false;
    }
    const bool existe = fs::exists(ruta, ec);
    if (ec) {
        error = clave + ": no se pudo comprobar la ruta: " + ec.message();
        return false;
    }
    if (existe && (!fs::is_regular_file(ruta, ec) || access(ruta.c_str(), W_OK) != 0)) {
        error = clave + ": archivo de salida no escribible: " + valor;
        return false;
    }
    if (ec) {
        error = clave + ": no se pudo comprobar la ruta: " + ec.message();
        return false;
    }
    if ((!existe || requiereDirectorioEscribible) && access(padre.c_str(), W_OK | X_OK) != 0) {
        error = clave + ": carpeta de salida no escribible: " + padre.string();
        return false;
    }
    return true;
}

static bool validarIPv4(const string& valor, const string& clave, string& error) {
    in_addr addr{};
    if (inet_pton(AF_INET, valor.c_str(), &addr) != 1) {
        error = clave + " debe ser una direccion IPv4 valida: " + valor;
        return false;
    }
    return true;
}

bool validarConfigIndice(const Config& cfg, string& error, int* numeroThreads) {
    error.clear();
    const char* comienzo = cfg.nThreads.data();
    const char* fin = comienzo + cfg.nThreads.size();
    int parsed = 0;
    const auto resultado = from_chars(comienzo, fin, parsed);
    if (cfg.nThreads.empty() || resultado.ec != errc{} || resultado.ptr != fin || parsed <= 0) {
        error = "N_THREADS debe ser un entero positivo.";
        return false;
    }
    constexpr int limiteThreads = 256;
    if (parsed > limiteThreads) {
        error = "N_THREADS supera el limite operativo de 256 threads.";
        return false;
    }
    error_code ec;
    for (const fs::path& salida : {fs::path(cfg.indiceInvertidoPath), fs::path(cfg.mapeoLibrosPath)}) {
        ec.clear();
        const bool enlace = fs::is_symlink(salida, ec);
        if (ec && ec != std::errc::no_such_file_or_directory) {
            error = "No se pudo inspeccionar salida del indice: " + ec.message();
            return false;
        }
        if (enlace) {
            error = "Las salidas del indice no pueden ser enlaces simbolicos.";
            return false;
        }
    }
    // El indice escribe temporales hermanos y los renombra: la carpeta necesita W_OK.
    if (!validarRutaSalida(cfg.indiceInvertidoPath, "INDICE_INVERTIDO_PATH", error, true) ||
        !validarRutaSalida(cfg.mapeoLibrosPath, "MAPEO_LIBROS_PATH", error, true)) return false;
    const fs::path indice = fs::weakly_canonical(cfg.indiceInvertidoPath, ec);
    if (ec) { error = "INDICE_INVERTIDO_PATH: " + ec.message(); return false; }
    const fs::path mapeo = fs::weakly_canonical(cfg.mapeoLibrosPath, ec);
    if (ec) { error = "MAPEO_LIBROS_PATH: " + ec.message(); return false; }
    bool mismaRuta = indice == mapeo;
    if (!mismaRuta && fs::exists(indice) && fs::exists(mapeo)) {
        mismaRuta = fs::equivalent(indice, mapeo, ec);
        if (ec) { error = "No se pudieron comparar las rutas del indice: " + ec.message(); return false; }
    }
    if (mismaRuta) {
        error = "INDICE_INVERTIDO_PATH y MAPEO_LIBROS_PATH deben ser rutas distintas.";
        return false;
    }
    // Comparar tanto rutas canonicas como identidad fisica: los hardlinks
    // comparten inodo aunque tengan nombres y directorios diferentes.
    const auto contiene = [](const fs::path& carpeta, const fs::path& ruta) {
        auto a = carpeta.begin();
        auto b = ruta.begin();
        for (; a != carpeta.end() && b != ruta.end(); ++a, ++b) {
            if (*a != *b) return false;
        }
        return a == carpeta.end();
    };
    const auto alias = [&](const fs::path& salida, const fs::path& protegida) {
        const fs::path canonica = fs::weakly_canonical(protegida);
        if (salida == canonica) return true;
        return fs::exists(salida) && fs::exists(protegida) && fs::equivalent(salida, protegida);
    };
    try {
        const fs::path libros = fs::weakly_canonical(cfg.librosDir);
        for (const fs::path& salida : {indice, mapeo}) {
            if (contiene(libros, salida)) {
                error = "Las salidas del indice no pueden estar dentro de LIBROS_DIR.";
                return false;
            }
            if (alias(salida, cfg.userFile) || alias(salida, cfg.perfilFile)) {
                error = "Las salidas del indice no pueden coincidir con USER_FILE ni PERFIL_FILE.";
                return false;
            }
            if (fs::is_directory(libros)) {
                for (fs::recursive_directory_iterator it(libros), fin; it != fin; ++it) {
                    if (it->is_regular_file() && it->path().extension() == ".txt" &&
                        alias(salida, it->path())) {
                        error = "Las salidas del indice no pueden coincidir con un libro.";
                        return false;
                    }
                }
            }
        }
    } catch (const fs::filesystem_error& e) {
        error = "No se pudieron verificar rutas protegidas del indice: " + string(e.what());
        return false;
    }
    if (numeroThreads) *numeroThreads = parsed;
    return true;
}

bool validarConfigServidor(const Config& cfg, string& error) {
    error.clear();
    if (!cfg.portError.empty()) { error = cfg.portError; return false; }
    if (!validarIPv4(cfg.bindAddr, "BIND_ADDR", error) ||
        !validarRutaSalida(cfg.logFile, "LOG_FILE", error, false)) return false;

    try {
        if (fs::is_symlink(cfg.logFile)) {
            error = "LOG_FILE no puede ser un enlace simbolico.";
            return false;
        }
        const fs::path log = fs::weakly_canonical(cfg.logFile);
        const auto coincide = [&](const string& protegida) {
            if (protegida.empty()) return false;
            const fs::path destino = fs::weakly_canonical(protegida);
            return log == destino ||
                   (fs::exists(log) && fs::exists(destino) && fs::equivalent(log, destino));
        };
        for (const auto& [ruta, nombre] : {
                 pair<string, const char*>{cfg.userFile, "USER_FILE"},
                 {cfg.perfilFile, "PERFIL_FILE"},
                 {cfg.indiceInvertidoPath, "INDICE_INVERTIDO_PATH"},
                 {cfg.mapeoLibrosPath, "MAPEO_LIBROS_PATH"}}) {
            if (coincide(ruta)) {
                error = string("LOG_FILE no puede coincidir con ") + nombre + ".";
                return false;
            }
        }
        if (!cfg.librosDir.empty()) {
            const fs::path libros = fs::weakly_canonical(cfg.librosDir);
            auto carpeta = libros.begin();
            auto archivo = log.begin();
            while (carpeta != libros.end() && archivo != log.end() && *carpeta == *archivo) {
                ++carpeta;
                ++archivo;
            }
            if (carpeta == libros.end()) {
                error = "LOG_FILE no puede estar dentro de LIBROS_DIR.";
                return false;
            }
            if (fs::exists(log) && fs::is_directory(libros)) {
                for (fs::recursive_directory_iterator it(libros), fin; it != fin; ++it) {
                    if (it->is_regular_file() && it->path().extension() == ".txt" &&
                        fs::equivalent(log, it->path())) {
                        error = "LOG_FILE no puede coincidir con un libro de LIBROS_DIR.";
                        return false;
                    }
                }
            }
        }
    } catch (const fs::filesystem_error& e) {
        error = "No se pudieron verificar rutas protegidas para LOG_FILE: " + string(e.what());
        return false;
    }
    return true;
}

bool validarConfigCliente(const Config& cfg, string& error) {
    error.clear();
    if (!cfg.portError.empty()) { error = cfg.portError; return false; }
    return validarIPv4(cfg.host, "HOST", error);
}

// =====================================================================
// Buscador con cache (opcion 9)
// =====================================================================

bool leerEnteroPositivo(const string& valor, const string& clave, int maximo,
                        int& resultado, string& error) {
    const char* comienzo = valor.data();
    const char* fin = comienzo + valor.size();
    int parsed = 0;
    const auto r = from_chars(comienzo, fin, parsed);
    if (valor.empty()) {
        error = clave + " no esta definida (agreguela al .env o con export " + clave + "=...).";
        return false;
    }
    if (r.ec != errc{} || r.ptr != fin || parsed <= 0) {
        error = clave + " debe ser un entero positivo (valor actual: '" + valor + "').";
        return false;
    }
    if (parsed > maximo) {
        error = clave + " supera el maximo permitido (" + to_string(maximo) + ").";
        return false;
    }
    resultado = parsed;
    return true;
}

static bool validarEjecutable(const string& ruta, const string& clave, string& error) {
    if (ruta.empty()) { error = clave + " no puede estar vacia."; return false; }
    error_code ec;
    if (!fs::is_regular_file(ruta, ec) || access(ruta.c_str(), X_OK) != 0) {
        error = clave + ": no existe o no es ejecutable: " + ruta + " (compile con 'make').";
        return false;
    }
    return true;
}

// Revisa que el archivo exista, se pueda leer, no este vacio y que su
// primera linea tenga la forma esperada (se valida antes de lanzar el buscador).
static bool validarArchivoLectura(const string& ruta, const string& clave,
                                  bool (*lineaValida)(const string&), const string& formato,
                                  string& error) {
    if (ruta.empty()) { error = clave + " no esta definida."; return false; }
    error_code ec;
    if (!fs::exists(ruta, ec)) {
        error = clave + ": no existe el archivo " + ruta +
                ". Genere el indice con la opcion 8 (Crear indice invertido).";
        return false;
    }
    if (!fs::is_regular_file(ruta, ec)) { error = clave + ": no es un archivo: " + ruta; return false; }
    ifstream archivo(ruta, ios::binary);
    if (!archivo.is_open()) { error = clave + ": no se puede leer " + ruta + " (permisos)."; return false; }
    string primera;
    if (!getline(archivo, primera) || trim(primera).empty()) {
        error = clave + ": el archivo esta vacio: " + ruta;
        return false;
    }
    if (!lineaValida(trim(primera))) {
        error = clave + ": formato invalido en la primera linea (se esperaba " + formato + "): " + ruta;
        return false;
    }
    return true;
}

static bool lineaIndiceValida(const string& l) {
    // palabra;(id,cantidad);(id,cantidad)...
    const size_t pc = l.find(';');
    return pc != string::npos && pc > 0 && l.size() > pc + 4 && l[pc + 1] == '(' &&
           l.back() == ')' && l.find(',', pc) != string::npos;
}

static bool lineaMapaValida(const string& l) {
    // id;nombre
    const size_t pc = l.find(';');
    if (pc == string::npos || pc == 0 || pc + 1 >= l.size()) return false;
    for (size_t i = 0; i < pc; ++i) if (l[i] < '0' || l[i] > '9') return false;
    return true;
}

bool validarArchivosIndiceLectura(const Config& cfg, string& error) {
    return validarArchivoLectura(cfg.indiceInvertidoPath, "INDICE_INVERTIDO_PATH", lineaIndiceValida,
                                 "'palabra;(id,cantidad);...'", error) &&
           validarArchivoLectura(cfg.mapeoLibrosPath, "MAPEO_LIBROS_PATH", lineaMapaValida,
                                 "'id;nombre del libro'", error);
}

bool validarConfigMotor(const Config& cfg, string& error, int* topk) {
    error.clear();
    int k = 0;
    if (!leerEnteroPositivo(cfg.topk, "TOPK", 100000, k, error)) return false;
    if (!validarArchivosIndiceLectura(cfg, error)) return false;
    if (topk) *topk = k;
    return true;
}

bool validarConfigCache(const Config& cfg, string& error, int* capacidad) {
    error.clear();
    int c = 0;
    if (!leerEnteroPositivo(cfg.cacheSize, "CACHE_SIZE", 1000000, c, error)) return false;
    if (!validarEjecutable(cfg.motorBin, "PATH_MOTOR_BUSQUEDA", error)) return false;
    if (capacidad) *capacidad = c;
    return true;
}

bool validarConfigBuscador(const Config& cfg, string& error) {
    error.clear();
    if (!validarEjecutable(cfg.buscadorBin, "PATH_BUSCADOR", error) ||
        !validarEjecutable(cfg.cacheBin, "PATH_CACHE", error) ||
        !validarConfigCache(cfg, error) ||
        !validarConfigMotor(cfg, error)) return false;
    // la carpeta del log se crea si no existe; despues debe ser escribible
    if (cfg.logBuscador.empty()) { error = "PATH_LOG_BUSCADOR no puede estar vacia."; return false; }
    error_code ec;
    const fs::path padre = fs::path(cfg.logBuscador).parent_path();
    if (!padre.empty()) fs::create_directories(padre, ec);
    if (ec) { error = "PATH_LOG_BUSCADOR: no se pudo crear la carpeta " + padre.string(); return false; }
    return validarRutaSalida(cfg.logBuscador, "PATH_LOG_BUSCADOR", error, false);
}

// ========================================================
// Analisis de rendimiento del indice invertido (opcion 10)
// ========================================================

bool validarConfigRendimiento(const Config& cfg, string& error) {
    error.clear();
    if (!validarEjecutable(cfg.analisisRendimiento, "PATH_ANALISIS_RENDIMIENTO", error) ||
        !validarEjecutable(cfg.generadorIndiceBin, "PATH_GENERADOR_INDICE", error)) {
        return false;
    }

    Config copia = cfg;
    copia.nThreads = "1";
    if (!validarConfigIndice(copia, error)) {
        return false;
    }

    if (cfg.logRendimiento.empty()) {
        error = "PATH_LOG_RENDIMIENTO no puede estar vacia.";
        return false;
    }
    error_code ec;
    const bool enlace = fs::is_symlink(cfg.logRendimiento, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) {
        error = "No se pudo inspeccionar PATH_LOG_RENDIMIENTO: " + ec.message();
        return false;
    }
    if (enlace) {
        error = "PATH_LOG_RENDIMIENTO no puede ser un enlace simbolico.";
        return false;
    }
    const fs::path padreLog = fs::path(cfg.logRendimiento).parent_path();
    if (!padreLog.empty()) {
        fs::create_directories(padreLog, ec);
        if (ec) {
            error = "PATH_LOG_RENDIMIENTO: no se pudo crear la carpeta " + padreLog.string();
            return false;
        }
    }
    if (!validarRutaSalida(cfg.logRendimiento, "PATH_LOG_RENDIMIENTO", error, false)) {
        return false;
    }

    if (cfg.pythonRendimiento.empty() || !fs::is_regular_file(cfg.pythonRendimiento, ec)) {
        error = "PATH_PYTHON_RENDIMIENTO no existe o no es un archivo: " + cfg.pythonRendimiento;
        return false;
    }
    if (cfg.graficosRendimiento.empty()) {
        error = "PATH_GRAFICOS_RENDIMIENTO no puede estar vacia.";
        return false;
    }
    return true;
}

// ========================================================
// Estadisticas del juego multiplayer (opcion 11)
// ========================================================

bool validarConfigEstadisticas(const Config& cfg, string& error) {
    error.clear();
    error_code ec;
    if (cfg.logFile.empty()) {
        error = "PATH_LOG_JUEGO (o LOG_FILE) no esta definida: es el log que escribe el servidor del juego.";
        return false;
    }
    if (!fs::is_regular_file(cfg.logFile, ec) || access(cfg.logFile.c_str(), R_OK) != 0) {
        error = "No existe o no se puede leer el log del juego: " + cfg.logFile +
                ". Juegue partidas con la opcion 3 para generarlo.";
        return false;
    }
    if (fs::file_size(cfg.logFile, ec) == 0) {
        error = "El log del juego esta vacio: " + cfg.logFile + ". Juegue partidas con la opcion 3.";
        return false;
    }
    if (cfg.pythonEstadisticas.empty() || !fs::is_regular_file(cfg.pythonEstadisticas, ec)) {
        error = "PATH_PYTHON_ESTADISTICAS no existe o no es un archivo: " + cfg.pythonEstadisticas;
        return false;
    }
    if (cfg.graficosJuego.empty()) {
        error = "PATH_GRAFICOS_JUEGO no puede estar vacia.";
        return false;
    }
    return true;
}

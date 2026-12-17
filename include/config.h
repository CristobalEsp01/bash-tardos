#ifndef CONFIG_H
#define CONFIG_H

#include <string>

// ---------------------------------------------------------------------
// Configuracion: entorno del proceso > .env > defecto (solo opcionales).
// Campos vacios de tareas concretas se validan antes de ejecutarlas.
// ---------------------------------------------------------------------
struct Config {
    std::string userFile   = "data/USUARIOS.txt";  // USER_FILE
    std::string perfilFile = "data/PERFILES.txt";  // PERFIL_FILE
    std::string adminBin   = "bin/admin";          // ADMIN_BIN
    std::string multiBin   = "bin/multi";          // MULTI_BIN
    std::string servidorBin = "bin/servidor";       // JUEGO_SERVIDOR_BIN
    std::string clienteBin  = "bin/cliente";        // JUEGO_CLIENTE_BIN
    std::string librosDir  = "data/LIBROS";        // LIBROS_DIR
    std::string adminPerfil = "ADMIN";             // ADMIN_PERFIL

    std::string nThreads;                           // N_THREADS (requerido para indice)
    std::string indiceInvertidoPath;                 // INDICE_INVERTIDO_PATH
    std::string mapeoLibrosPath;                     // MAPEO_LIBROS_PATH
    std::string logFile;                             // LOG_FILE (requerido para servidor)
    std::string host = "127.0.0.1";                 // HOST, IPv4
    std::string bindAddr = "0.0.0.0";               // BIND_ADDR, IPv4
    int port = 5000;                                // PORT
    std::string portError;                          // error diferido hasta opcion 3

    // --- Buscador con cache (opcion 9) ---
    std::string cacheSize;                          // CACHE_SIZE (entero > 0, requerido)
    std::string topk;                               // TOPK (entero > 0, requerido)
    std::string buscadorBin = "bin/buscador";       // PATH_BUSCADOR
    std::string cacheBin    = "bin/cache";          // PATH_CACHE
    std::string motorBin    = "bin/motor";          // PATH_MOTOR_BUSQUEDA
    std::string logBuscador = "data/logs/buscador.jsonl";              // PATH_LOG_BUSCADOR
    std::string analisisBuscador = "scripts/analisis_buscador.py";     // PATH_ANALISIS_BUSCADOR
    std::string graficosBuscador = "resultados/buscador";              // PATH_GRAFICOS_BUSCADOR
    std::string pythonBin   = "python3";            // PYTHON_BIN (interprete de los analisis)

    // --- Analisis de rendimiento del indice (opcion 10) ---
    std::string generadorIndiceBin  = "bin/indice";                       // PATH_GENERADOR_INDICE
    std::string analisisRendimiento = "bin/rendimiento";                  // PATH_ANALISIS_RENDIMIENTO
    std::string logRendimiento      = "data/logs/rendimiento_indice.csv"; // PATH_LOG_RENDIMIENTO
    std::string pythonRendimiento   = "scripts/analisis_rendimiento.py";  // PATH_PYTHON_RENDIMIENTO
    std::string graficosRendimiento = "resultados/rendimiento";           // PATH_GRAFICOS_RENDIMIENTO

    // --- Estadisticas del juego multiplayer (opcion 11) ---
    // El log del juego es logFile (LOG_FILE o PATH_LOG_JUEGO)
    std::string pythonEstadisticas = "scripts/estadisticas_juego.py";      // PATH_PYTHON_ESTADISTICAS
    std::string graficosJuego      = "resultados/estadisticas_juego";      // PATH_GRAFICOS_JUEGO

    bool huboAdvertencias = false;
};

// Carga la configuracion. Prioridad: variable de entorno del sistema
// (getenv) > valor en el archivo .env > valor por defecto.
// Un valor vacio explicito reemplaza al de .env; validadores lo rechazan
// cuando sea requerido por la tarea solicitada.
Config cargarConfiguracion(const std::string& rutaEnv = ".env");

bool validarConfigIndice(const Config& cfg, std::string& error, int* numeroThreads = nullptr);
bool validarConfigServidor(const Config& cfg, std::string& error);
bool validarConfigCliente(const Config& cfg, std::string& error);

// Entero positivo en [1, maximo]. Usado para CACHE_SIZE y TOPK.
bool leerEnteroPositivo(const std::string& valor, const std::string& clave, int maximo,
                        int& resultado, std::string& error);

// Cada programa del buscador valida solo lo que usa:
//   motor  -> TOPK, indice y mapa legibles con formato correcto
//   cache  -> CACHE_SIZE y ejecutable del motor
//   buscador / menu -> todo lo anterior + log y ejecutables
bool validarArchivosIndiceLectura(const Config& cfg, std::string& error);
bool validarConfigMotor(const Config& cfg, std::string& error, int* topk = nullptr);
bool validarConfigCache(const Config& cfg, std::string& error, int* capacidad = nullptr);
bool validarConfigBuscador(const Config& cfg, std::string& error);
bool validarConfigRendimiento(const Config& cfg, std::string& error);
bool validarConfigEstadisticas(const Config& cfg, std::string& error);

#endif

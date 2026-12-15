// =====================================================================
// SistOpe - GENERADOR DE INDICE INVERTIDO (proceso independiente)
//
// Lee N_THREADS y rutas desde variables de entorno / .env, genera el
// indice invertido y reporta la cantidad de libros procesados.
// =====================================================================
#include "config.h"
#include "indiceInvModule.h"

#include <cstddef>
#include <iostream>
#include <string>

using namespace std;

int main() {
    const Config cfg = cargarConfiguracion();
    string error;
    int numeroThreads = 0;
    if (!validarConfigIndice(cfg, error, &numeroThreads)) {
        cerr << "[ERROR] Configuracion del indice: " << error << "\n";
        return 1;
    }

    size_t cantidadLibros = 0;
    if (!generarIndiceInvertido(cfg, numeroThreads, cantidadLibros, error)) {
        cerr << "[ERROR] " << error << "\n";
        return 2;
    }

    cout << "LIBROS=" << cantidadLibros << "\n";
    return 0;
}
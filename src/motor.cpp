// =====================================================================
// motor - MOTOR DE BUSQUEDA (proceso 3 del buscador)
//
// Lo lanza el programa cache, conectado por pipes:
//   stdin  <- consultas (una por linea)
//   stdout -> respuestas JSON (una por linea)
//   stderr -> mensajes de error (van directo a la terminal)
//
// 1) Carga UNA vez el indice invertido (INDICE_INVERTIDO_PATH) y el mapa
//    de libros (MAPEO_LIBROS_PATH) y los mantiene en memoria.
// 2) Por cada consulta: normaliza las palabras, suma sus apariciones por
//    libro (score), ordena y devuelve los TOPK mejores con su nombre real.
// 3) Termina cuando lee EOF (el cache cerro el pipe).
// =====================================================================
#include "busqueda.h"
#include "config.h"
#include "utils.h"

#include <algorithm>
#include <csignal>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace std;
using namespace busqueda;

namespace {

// palabra -> [(id libro, apariciones), ...]
using Postings = vector<pair<int, uint64_t>>;

struct Indice {
    unordered_map<string, Postings> palabras;
    unordered_map<int, string> nombres;   // id -> nombre real del libro
};

// Linea del indice: palabra;(id,cantidad);(id,cantidad)...
bool parsearLineaIndice(const string& linea, string& palabra, Postings& postings) {
    const size_t pc = linea.find(';');
    if (pc == string::npos || pc == 0) return false;
    palabra = linea.substr(0, pc);
    postings.clear();
    size_t i = pc + 1;
    while (i < linea.size()) {
        if (linea[i] != '(') return false;
        const size_t coma = linea.find(',', i);
        const size_t cierre = linea.find(')', i);
        if (coma == string::npos || cierre == string::npos || coma > cierre) return false;
        try {
            size_t usado = 0;
            const string idTxt = linea.substr(i + 1, coma - i - 1);
            const string nTxt = linea.substr(coma + 1, cierre - coma - 1);
            const int id = stoi(idTxt, &usado);
            if (usado != idTxt.size() || id <= 0) return false;
            const unsigned long long n = stoull(nTxt, &usado);
            if (usado != nTxt.size()) return false;
            postings.emplace_back(id, static_cast<uint64_t>(n));
        } catch (...) {
            return false;
        }
        i = cierre + 1;
        if (i < linea.size()) {
            if (linea[i] != ';') return false;
            ++i;
        }
    }
    return !postings.empty();
}

bool cargarIndice(const Config& cfg, Indice& indice, string& error) {
    ifstream mapa(cfg.mapeoLibrosPath, ios::binary);
    if (!mapa) { error = "No se pudo abrir MAPEO_LIBROS_PATH: " + cfg.mapeoLibrosPath; return false; }
    string linea;
    size_t numero = 0;
    while (getline(mapa, linea)) {
        ++numero;
        if (!linea.empty() && linea.back() == '\r') linea.pop_back();
        if (trim(linea).empty()) continue;
        const size_t pc = linea.find(';');
        try {
            size_t usado = 0;
            const string idTxt = linea.substr(0, pc);
            const int id = stoi(idTxt, &usado);
            if (pc == string::npos || usado != idTxt.size() || id <= 0) throw 1;
            indice.nombres[id] = linea.substr(pc + 1);
        } catch (...) {
            error = "Mapa de libros con formato invalido en la linea " + to_string(numero) +
                    " (se esperaba id;nombre).";
            return false;
        }
    }

    ifstream archivo(cfg.indiceInvertidoPath, ios::binary);
    if (!archivo) { error = "No se pudo abrir INDICE_INVERTIDO_PATH: " + cfg.indiceInvertidoPath; return false; }
    numero = 0;
    string palabra;
    Postings postings;
    while (getline(archivo, linea)) {
        ++numero;
        if (!linea.empty() && linea.back() == '\r') linea.pop_back();
        if (linea.empty()) continue;
        if (!parsearLineaIndice(linea, palabra, postings)) {
            error = "Indice invertido con formato invalido en la linea " + to_string(numero) + ".";
            return false;
        }
        indice.palabras[palabra] = postings;
    }
    if (archivo.bad()) { error = "Error al leer el indice invertido."; return false; }
    if (indice.palabras.empty()) { error = "El indice invertido no contiene palabras."; return false; }
    return true;
}

// Score = suma de apariciones de cada palabra consultada en el libro.
// Las palabras repetidas en la consulta se cuentan una vez.
// TOPK: los k libros de mayor score, en orden descendente (empate: menor id).
vector<ResultadoLibro> buscar(const Indice& indice, const string& consulta, int topk) {
    unordered_map<int, uint64_t> score;
    unordered_set<string> vistas;
    for (const string& p : palabrasNormalizadas(consulta)) {
        if (!vistas.insert(p).second) continue;
        auto it = indice.palabras.find(p);
        if (it == indice.palabras.end()) continue;
        for (const auto& [id, cantidad] : it->second) score[id] += cantidad;
    }

    vector<pair<int, uint64_t>> ranking(score.begin(), score.end());
    const size_t k = min(ranking.size(), static_cast<size_t>(topk));
    partial_sort(ranking.begin(), ranking.begin() + static_cast<long>(k), ranking.end(),
                 [](const auto& a, const auto& b) {
                     return a.second != b.second ? a.second > b.second : a.first < b.first;
                 });

    vector<ResultadoLibro> resultado;
    for (size_t i = 0; i < k; ++i) {
        auto nombre = indice.nombres.find(ranking[i].first);
        resultado.push_back({nombre != indice.nombres.end() ? nombre->second
                                                            : "Libro " + to_string(ranking[i].first),
                             ranking[i].second});
    }
    return resultado;
}

}  // namespace

int main() {
    signal(SIGPIPE, SIG_IGN);
    ios::sync_with_stdio(false);

    const Config cfg = cargarConfiguracion();
    string error;
    int topk = 0;
    if (!validarConfigMotor(cfg, error, &topk)) {
        cout << "ERROR;" << error << '\n' << flush;
        return 2;
    }

    const auto inicioCarga = Reloj::now();
    Indice indice;
    try {
        if (!cargarIndice(cfg, indice, error)) {
            cout << "ERROR;" << error << '\n' << flush;
            return 3;
        }
    } catch (const bad_alloc&) {
        cout << "ERROR;Memoria insuficiente para cargar el indice invertido.\n" << flush;
        return 3;
    }
    cout << "LISTO;" << indice.palabras.size() << ';' << indice.nombres.size() << ';'
         << numeroJson(msDesde(inicioCarga)) << '\n' << flush;

    string consulta;
    while (getline(cin, consulta)) {
        const auto inicio = Reloj::now();
        Respuesta r;
        r.query = trim(consulta);
        r.origen = "MOTOR_BUSQUEDA";
        r.topk = topk;
        r.respuesta = buscar(indice, consulta, topk);
        r.tiempoMotorMs = msDesde(inicio);
        cout << aJson(r, false) << '\n' << flush;
        if (!cout) break;   // el cache cerro el pipe
    }
    return 0;   // EOF: el cache termino la sesion; la memoria se libera al salir
}

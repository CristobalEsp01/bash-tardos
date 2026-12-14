// =====================================================================
// cache - MEMORIA CACHE (proceso 2 del buscador)
//
// Lo lanza el buscador, conectado por pipes (stdin: consultas,
// stdout: respuestas JSON). Este proceso a su vez lanza al motor.
//
//   CACHE HIT : la consulta esta guardada -> responde desde memoria,
//               sin consultar al motor (tiempo_motor_ms = 0).
//   CACHE MISS: consulta al motor, guarda su respuesta y la reenvia.
//
// Capacidad: CACHE_SIZE consultas distintas como maximo (nunca se supera).
// Politica de reemplazo: FIFO. Si la cache esta llena, se expulsa la
// consulta que lleva MAS TIEMPO guardada (la primera que entro), aunque
// se haya usado recientemente. Un HIT no cambia el orden.
// =====================================================================
#include "busqueda.h"
#include "config.h"
#include "utils.h"

#include <csignal>
#include <deque>
#include <iostream>
#include <string>
#include <unordered_map>

using namespace std;
using namespace busqueda;

namespace {

class CacheFIFO {
public:
    explicit CacheFIFO(size_t capacidad) : capacidad_(capacidad) {}

    const Respuesta* buscar(const string& clave) const {
        auto it = datos_.find(clave);
        return it == datos_.end() ? nullptr : &it->second;
    }

    // Guarda la respuesta. Si no hay espacio expulsa la mas antigua y la
    // devuelve en 'expulsada'.
    void guardar(const string& clave, const Respuesta& r, string& expulsada) {
        expulsada.clear();
        if (datos_.count(clave)) return;
        if (datos_.size() >= capacidad_) {
            expulsada = orden_.front();
            orden_.pop_front();
            datos_.erase(expulsada);
        }
        datos_[clave] = r;
        orden_.push_back(clave);
    }

    const deque<string>& orden() const { return orden_; }
    size_t capacidad() const { return capacidad_; }

private:
    size_t capacidad_;
    unordered_map<string, Respuesta> datos_;   // consulta normalizada -> respuesta del motor
    deque<string> orden_;                      // orden de llegada (frente = mas antigua)
};

void agregarEstado(Respuesta& r, const CacheFIFO& cache, const string& evento, const string& expulsada) {
    r.conEstadoCache = true;
    r.eventoCache = evento;
    r.capacidadCache = static_cast<int>(cache.capacidad());
    r.entradasCache.assign(cache.orden().begin(), cache.orden().end());
    r.reemplazada = expulsada;
}

}  // namespace

int main() {
    signal(SIGPIPE, SIG_IGN);
    ios::sync_with_stdio(false);

    const Config cfg = cargarConfiguracion();
    string error;
    int capacidad = 0;
    if (!validarConfigCache(cfg, error, &capacidad)) {
        cout << "ERROR;" << error << '\n' << flush;
        return 2;
    }

    ProcesoHijo motor;
    if (!lanzarConPipes(cfg.motorBin, motor, error)) {
        cout << "ERROR;No se pudo iniciar el motor de busqueda: " << error << '\n' << flush;
        return 3;
    }

    // Primera linea del motor: LISTO;... o ERROR;...
    string estado;
    if (!motor.canal.leerLinea(estado)) estado = "ERROR;El motor de busqueda termino al iniciar.";
    if (estado.rfind("LISTO;", 0) != 0) {
        cout << estado << '\n' << flush;
        motor.canal.cerrar();
        esperarHijo(motor.pid);
        return 3;
    }
    cout << estado << ';' << capacidad << '\n' << flush;

    CacheFIFO cache(static_cast<size_t>(capacidad));
    int codigo = 0;
    string consulta;
    while (getline(cin, consulta)) {
        const auto inicio = Reloj::now();
        const string clave = claveConsulta(consulta);
        const Respuesta* guardada = clave.empty() ? nullptr : cache.buscar(clave);

        Respuesta r;
        if (guardada) {
            // ---- CACHE HIT: no se consulta al motor ----
            r = *guardada;
            r.query = trim(consulta);
            r.origen = "CACHE";
            r.tiempoMotorMs = 0;
            r.tiempoCacheMs = msDesde(inicio);   // tiempo medido de nuevo, no el guardado
            agregarEstado(r, cache, "HIT", "");
        } else {
            // ---- CACHE MISS: se consulta al motor ----
            const double tiempoBusqueda = msDesde(inicio);   // busqueda local, sin espera del motor
            string linea;
            if (!motor.canal.escribirLinea(consulta) || !motor.canal.leerLinea(linea)) {
                cout << "ERROR;El motor de busqueda dejo de responder.\n" << flush;
                codigo = 4;
                break;
            }
            if (!desdeJson(linea, r, error)) {
                cout << "ERROR;Respuesta invalida del motor: " << error << '\n' << flush;
                codigo = 4;
                break;
            }
            const auto inicioGuardado = Reloj::now();
            string expulsada;
            // las consultas sin palabras validas (ej: "!!!") no se guardan
            if (!clave.empty()) cache.guardar(clave, r, expulsada);
            r.origen = "MOTOR_BUSQUEDA";
            r.tiempoCacheMs = tiempoBusqueda + msDesde(inicioGuardado);
            agregarEstado(r, cache, "MISS", expulsada);
        }
        if (!(cout << aJson(r, false) << '\n' << flush)) break;   // el buscador cerro el pipe
    }

    // Fin controlado: cerrar el pipe al motor (vera EOF) y esperarlo
    motor.canal.cerrar();
    const int salidaMotor = esperarHijo(motor.pid);
    if (codigo == 0 && salidaMotor != 0) codigo = 5;
    return codigo;
}

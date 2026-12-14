#include "busqueda.h"
#include "utils.h"

#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sstream>

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace busqueda {

// =====================================================================
// JSON: escritura
// =====================================================================

std::string escaparJson(const std::string& texto) {
    std::string r;
    r.reserve(texto.size() + 2);
    for (unsigned char c : texto) {
        switch (c) {
            case '"':  r += "\\\""; break;
            case '\\': r += "\\\\"; break;
            case '\n': r += "\\n"; break;
            case '\r': r += "\\r"; break;
            case '\t': r += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    r += buf;
                } else {
                    r += static_cast<char>(c);   // UTF-8 (tildes, enie) se deja tal cual
                }
        }
    }
    return r;
}

std::string numeroJson(double valor) {
    if (!std::isfinite(valor)) return "0";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.3f", valor);
    std::string s = buf;
    s.erase(s.find_last_not_of('0') + 1);
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}

std::string aJson(const Respuesta& r, bool legible) {
    const std::string nl = legible ? "\n" : "";
    const std::string sp = legible ? " " : "";
    const auto ind = [&](int n) { return legible ? std::string(2 * n, ' ') : std::string(); };
    std::ostringstream o;
    o << "{" << nl
      << ind(1) << "\"query\":" << sp << '"' << escaparJson(r.query) << "\"," << nl
      << ind(1) << "\"origen_respuesta\":" << sp << '"' << escaparJson(r.origen) << "\"," << nl
      << ind(1) << "\"tiempo_cache_ms\":" << sp << numeroJson(r.tiempoCacheMs) << "," << nl
      << ind(1) << "\"tiempo_motor_ms\":" << sp << numeroJson(r.tiempoMotorMs) << "," << nl
      << ind(1) << "\"tiempo_total_ms\":" << sp << numeroJson(r.tiempoTotalMs) << "," << nl
      << ind(1) << "\"topk\":" << sp << r.topk << "," << nl
      << ind(1) << "\"respuesta\":" << sp << "[";
    for (size_t i = 0; i < r.respuesta.size(); ++i) {
        o << (i ? "," : "") << nl
          << ind(2) << "{" << nl
          << ind(3) << "\"libro\":" << sp << '"' << escaparJson(r.respuesta[i].libro) << "\"," << nl
          << ind(3) << "\"score\":" << sp << r.respuesta[i].score << nl
          << ind(2) << "}";
    }
    if (!r.respuesta.empty()) o << nl << ind(1);
    o << "]";
    if (r.conEstadoCache) {
        o << "," << nl
          << ind(1) << "\"cache\":" << sp << "{" << nl
          << ind(2) << "\"evento\":" << sp << '"' << r.eventoCache << "\"," << nl
          << ind(2) << "\"capacidad\":" << sp << r.capacidadCache << "," << nl
          << ind(2) << "\"entradas\":" << sp << "[";
        for (size_t i = 0; i < r.entradasCache.size(); ++i)
            o << (i ? "," + sp : "") << '"' << escaparJson(r.entradasCache[i]) << '"';
        o << "]," << nl
          << ind(2) << "\"reemplazada\":" << sp;
        if (r.reemplazada.empty()) o << "null";
        else o << '"' << escaparJson(r.reemplazada) << '"';
        o << nl << ind(1) << "}";
    }
    o << nl << "}";
    return o.str();
}

// =====================================================================
// JSON: lectura (parser minimo, suficiente para los mensajes del sistema)
// =====================================================================
namespace {

struct Valor {
    enum Tipo { NULO, BOOL, NUMERO, TEXTO, ARREGLO, OBJETO } tipo = NULO;
    double numero = 0;
    bool booleano = false;
    std::string texto;
    std::vector<Valor> elementos;
    std::vector<std::pair<std::string, Valor>> campos;

    const Valor* campo(const std::string& nombre) const {
        for (const auto& c : campos) if (c.first == nombre) return &c.second;
        return nullptr;
    }
};

class Parser {
public:
    explicit Parser(const std::string& t) : t_(t) {}

    bool leer(Valor& v, std::string& error) {
        if (!valor(v, 0)) { error = error_.empty() ? "JSON invalido" : error_; return false; }
        espacios();
        if (i_ != t_.size()) { error = "Texto sobrante despues del JSON"; return false; }
        return true;
    }

private:
    const std::string& t_;
    size_t i_ = 0;
    std::string error_;

    void espacios() { while (i_ < t_.size() && std::isspace(static_cast<unsigned char>(t_[i_]))) ++i_; }
    bool falla(const std::string& m) { if (error_.empty()) error_ = m + " (posicion " + std::to_string(i_) + ")"; return false; }

    bool valor(Valor& v, int profundidad) {
        if (profundidad > 32) return falla("JSON demasiado anidado");
        espacios();
        if (i_ >= t_.size()) return falla("JSON incompleto");
        char c = t_[i_];
        if (c == '{') return objeto(v, profundidad);
        if (c == '[') return arreglo(v, profundidad);
        if (c == '"') { v.tipo = Valor::TEXTO; return texto(v.texto); }
        if (t_.compare(i_, 4, "null") == 0) { i_ += 4; v.tipo = Valor::NULO; return true; }
        if (t_.compare(i_, 4, "true") == 0) { i_ += 4; v.tipo = Valor::BOOL; v.booleano = true; return true; }
        if (t_.compare(i_, 5, "false") == 0) { i_ += 5; v.tipo = Valor::BOOL; return true; }
        return numero(v);
    }

    bool numero(Valor& v) {
        const char* inicio = t_.c_str() + i_;
        char* fin = nullptr;
        errno = 0;
        double n = std::strtod(inicio, &fin);
        if (fin == inicio || errno == ERANGE) return falla("Numero invalido");
        i_ += static_cast<size_t>(fin - inicio);
        v.tipo = Valor::NUMERO;
        v.numero = n;
        return true;
    }

    static void agregarUtf8(std::string& s, unsigned cp) {
        if (cp < 0x80) s += static_cast<char>(cp);
        else if (cp < 0x800) { s += static_cast<char>(0xC0 | (cp >> 6)); s += static_cast<char>(0x80 | (cp & 0x3F)); }
        else { s += static_cast<char>(0xE0 | (cp >> 12)); s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); s += static_cast<char>(0x80 | (cp & 0x3F)); }
    }

    bool texto(std::string& s) {
        ++i_;   // comilla inicial
        while (i_ < t_.size()) {
            char c = t_[i_++];
            if (c == '"') return true;
            if (c != '\\') { s += c; continue; }
            if (i_ >= t_.size()) break;
            char e = t_[i_++];
            switch (e) {
                case '"': s += '"'; break;
                case '\\': s += '\\'; break;
                case '/': s += '/'; break;
                case 'b': s += '\b'; break;
                case 'f': s += '\f'; break;
                case 'n': s += '\n'; break;
                case 'r': s += '\r'; break;
                case 't': s += '\t'; break;
                case 'u': {
                    if (i_ + 4 > t_.size()) return falla("Escape \\u incompleto");
                    unsigned cp = static_cast<unsigned>(std::strtoul(t_.substr(i_, 4).c_str(), nullptr, 16));
                    i_ += 4;
                    agregarUtf8(s, cp);
                    break;
                }
                default: return falla("Escape invalido en texto");
            }
        }
        return falla("Texto sin comilla de cierre");
    }

    bool arreglo(Valor& v, int profundidad) {
        v.tipo = Valor::ARREGLO;
        ++i_;
        espacios();
        if (i_ < t_.size() && t_[i_] == ']') { ++i_; return true; }
        while (true) {
            Valor e;
            if (!valor(e, profundidad + 1)) return false;
            v.elementos.push_back(std::move(e));
            espacios();
            if (i_ >= t_.size()) return falla("Arreglo sin cerrar");
            if (t_[i_] == ',') { ++i_; continue; }
            if (t_[i_] == ']') { ++i_; return true; }
            return falla("Se esperaba ',' o ']'");
        }
    }

    bool objeto(Valor& v, int profundidad) {
        v.tipo = Valor::OBJETO;
        ++i_;
        espacios();
        if (i_ < t_.size() && t_[i_] == '}') { ++i_; return true; }
        while (true) {
            espacios();
            if (i_ >= t_.size() || t_[i_] != '"') return falla("Se esperaba el nombre de un campo");
            std::string nombre;
            if (!texto(nombre)) return false;
            espacios();
            if (i_ >= t_.size() || t_[i_] != ':') return falla("Se esperaba ':'");
            ++i_;
            Valor e;
            if (!valor(e, profundidad + 1)) return false;
            v.campos.emplace_back(std::move(nombre), std::move(e));
            espacios();
            if (i_ >= t_.size()) return falla("Objeto sin cerrar");
            if (t_[i_] == ',') { ++i_; continue; }
            if (t_[i_] == '}') { ++i_; return true; }
            return falla("Se esperaba ',' o '}'");
        }
    }
};

bool campoTexto(const Valor& obj, const char* nombre, std::string& destino, std::string& error) {
    const Valor* v = obj.campo(nombre);
    if (!v || v->tipo != Valor::TEXTO) { error = std::string("Falta el campo de texto '") + nombre + "'"; return false; }
    destino = v->texto;
    return true;
}

bool campoNumero(const Valor& obj, const char* nombre, double& destino, std::string& error) {
    const Valor* v = obj.campo(nombre);
    if (!v || v->tipo != Valor::NUMERO) { error = std::string("Falta el campo numerico '") + nombre + "'"; return false; }
    destino = v->numero;
    return true;
}

}  // namespace

bool desdeJson(const std::string& texto, Respuesta& r, std::string& error) {
    Valor raiz;
    if (!Parser(texto).leer(raiz, error)) return false;
    if (raiz.tipo != Valor::OBJETO) { error = "El mensaje no es un objeto JSON"; return false; }
    Respuesta leida;
    double topk = 0;
    if (!campoTexto(raiz, "query", leida.query, error) ||
        !campoTexto(raiz, "origen_respuesta", leida.origen, error) ||
        !campoNumero(raiz, "tiempo_cache_ms", leida.tiempoCacheMs, error) ||
        !campoNumero(raiz, "tiempo_motor_ms", leida.tiempoMotorMs, error) ||
        !campoNumero(raiz, "tiempo_total_ms", leida.tiempoTotalMs, error) ||
        !campoNumero(raiz, "topk", topk, error)) return false;
    leida.topk = static_cast<int>(topk);
    const Valor* arr = raiz.campo("respuesta");
    if (!arr || arr->tipo != Valor::ARREGLO) { error = "Falta el arreglo 'respuesta'"; return false; }
    for (const Valor& e : arr->elementos) {
        if (e.tipo != Valor::OBJETO) { error = "Elemento de 'respuesta' invalido"; return false; }
        ResultadoLibro rl;
        double score = 0;
        if (!campoTexto(e, "libro", rl.libro, error) || !campoNumero(e, "score", score, error)) return false;
        if (score < 0) { error = "Score negativo"; return false; }
        rl.score = static_cast<std::uint64_t>(std::llround(score));
        leida.respuesta.push_back(std::move(rl));
    }
    if (const Valor* c = raiz.campo("cache"); c && c->tipo == Valor::OBJETO) {
        leida.conEstadoCache = true;
        double cap = 0;
        campoTexto(*c, "evento", leida.eventoCache, error);
        campoNumero(*c, "capacidad", cap, error);
        leida.capacidadCache = static_cast<int>(cap);
        if (const Valor* ent = c->campo("entradas"); ent && ent->tipo == Valor::ARREGLO)
            for (const Valor& e : ent->elementos) if (e.tipo == Valor::TEXTO) leida.entradasCache.push_back(e.texto);
        if (const Valor* rep = c->campo("reemplazada"); rep && rep->tipo == Valor::TEXTO) leida.reemplazada = rep->texto;
        error.clear();
    }
    r = std::move(leida);
    return true;
}

// =====================================================================
// Utilidades
// =====================================================================

std::string claveConsulta(const std::string& consulta) {
    std::string clave;
    for (const std::string& p : palabrasNormalizadas(consulta)) {
        if (!clave.empty()) clave += ' ';
        clave += p;
    }
    return clave;
}

double msDesde(Reloj::time_point inicio) {
    return std::chrono::duration<double, std::milli>(Reloj::now() - inicio).count();
}

std::string fechaHoraActual() {
    using namespace std::chrono;
    const auto ahora = system_clock::now();
    const std::time_t t = system_clock::to_time_t(ahora);
    const long ms = static_cast<long>(duration_cast<milliseconds>(ahora.time_since_epoch()).count() % 1000);
    std::tm local{};
    localtime_r(&t, &local);
    char buf[40];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &local);
    char final[48];
    std::snprintf(final, sizeof(final), "%s.%03ld", buf, ms);
    return final;
}

// =====================================================================
// Canal de lineas sobre pipes
// =====================================================================

bool Canal::leerLinea(std::string& linea) {
    while (true) {
        const size_t pos = pendiente_.find('\n');
        if (pos != std::string::npos) {
            linea = pendiente_.substr(0, pos);
            pendiente_.erase(0, pos + 1);
            return true;
        }
        if (lectura_ < 0) return false;
        char buf[4096];
        const ssize_t n = ::read(lectura_, buf, sizeof(buf));
        if (n > 0) { pendiente_.append(buf, static_cast<size_t>(n)); continue; }
        if (n < 0 && errno == EINTR) continue;
        // EOF (n == 0) o error: se entrega lo que quede sin '\n'
        if (!pendiente_.empty()) { linea.swap(pendiente_); pendiente_.clear(); return true; }
        return false;
    }
}

bool Canal::escribirLinea(const std::string& linea) {
    if (escritura_ < 0) return false;
    std::string datos = linea + '\n';
    size_t enviado = 0;
    while (enviado < datos.size()) {
        const ssize_t n = ::write(escritura_, datos.data() + enviado, datos.size() - enviado);
        if (n > 0) { enviado += static_cast<size_t>(n); continue; }
        if (n < 0 && errno == EINTR) continue;
        return false;   // EPIPE: el otro proceso ya no esta leyendo
    }
    return true;
}

void Canal::cerrarEscritura() {
    if (escritura_ >= 0) { ::close(escritura_); escritura_ = -1; }
}

void Canal::cerrarLectura() {
    if (lectura_ >= 0) { ::close(lectura_); lectura_ = -1; }
}

// =====================================================================
// Lanzar un hijo conectado por dos pipes
// =====================================================================

bool lanzarConPipes(const std::string& ejecutable, ProcesoHijo& hijo, std::string& error) {
    int aHijo[2], desdeHijo[2];
    // O_CLOEXEC: si este proceso lanza otros programas, no heredan estos extremos
    if (pipe2(aHijo, O_CLOEXEC) != 0) { error = std::string("pipe: ") + std::strerror(errno); return false; }
    if (pipe2(desdeHijo, O_CLOEXEC) != 0) {
        error = std::string("pipe: ") + std::strerror(errno);
        ::close(aHijo[0]); ::close(aHijo[1]);
        return false;
    }
    const pid_t pid = fork();
    if (pid < 0) {
        error = std::string("fork: ") + std::strerror(errno);
        ::close(aHijo[0]); ::close(aHijo[1]); ::close(desdeHijo[0]); ::close(desdeHijo[1]);
        return false;
    }
    if (pid == 0) {
        // Hijo: stdin <- pipe 1, stdout -> pipe 2 (dup2 quita O_CLOEXEC de 0 y 1)
        if (dup2(aHijo[0], STDIN_FILENO) < 0 || dup2(desdeHijo[1], STDOUT_FILENO) < 0) _exit(126);
        std::signal(SIGINT, SIG_IGN);   // Ctrl+C lo maneja el buscador; el hijo termina al leer EOF
        char* argv[] = {const_cast<char*>(ejecutable.c_str()), nullptr};
        execv(argv[0], argv);
        std::fprintf(stderr, "[ERROR] No se pudo ejecutar %s: %s\n", ejecutable.c_str(), std::strerror(errno));
        _exit(127);
    }
    // Padre: cierra los extremos que usa el hijo
    ::close(aHijo[0]);
    ::close(desdeHijo[1]);
    hijo.pid = pid;
    hijo.canal = Canal(desdeHijo[0], aHijo[1]);
    return true;
}

int esperarHijo(pid_t pid) {
    if (pid <= 0) return -1;
    int estado = 0;
    while (waitpid(pid, &estado, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    if (WIFEXITED(estado)) return WEXITSTATUS(estado);
    return -1;
}

}  // namespace busqueda

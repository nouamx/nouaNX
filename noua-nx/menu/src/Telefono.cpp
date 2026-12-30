#include "Telefono.hpp"
#include "Telefono_pagina.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <memory>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __SWITCH__
#include <nxui/core/ThreadPool.hpp>
#include <switch.h>
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

namespace noua {
namespace {
namespace fs = std::filesystem;
constexpr std::size_t kMaxCabeza = 8 << 10, kMaxImagen = 16 << 20, kMaxMusica = 64 << 20, kMaxClave = 128, kConexiones = 8, kTrozo = 64 << 10;
constexpr int kMaxFallos = 300; // claves equivocadas antes de dejar de escuchar

void azar(void* p, std::size_t n) {
#ifdef __SWITCH__
    randomGet(p, n);
#else
    arc4random_buf(p, n);
#endif
}
std::int64_t ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

std::string descifra(const std::string& s) { // %C3%B1 -> ñ
    std::string r;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) && std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
            r += static_cast<char>(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else r += s[i] == '+' ? ' ' : s[i];
    }
    return r;
}
// Cuántos bytes lleva la letra que empieza en i; 0: no es UTF-8.
std::size_t letra8(const std::string& s, std::size_t i) {
    const auto b = [&](std::size_t k) { return static_cast<unsigned char>(s[k]); };
    const std::size_t n = b(i) < 0x80 ? 1 : b(i) >= 0xC2 && b(i) < 0xE0 ? 2 : b(i) >= 0xE0 && b(i) < 0xF0 ? 3 : b(i) >= 0xF0 && b(i) < 0xF5 ? 4 : 0;
    if (!n || i + n > s.size()) return 0;
    for (std::size_t k = 1; k < n; ++k) if ((b(i + k) & 0xC0) != 0x80) return 0;
    return n;
}
// El nombre que trae, sin carpetas, sin extensión y sin nada que la tarjeta no acepte.
std::string limpio(std::string s) {
    s = s.substr(s.find_last_of("/\\") + 1);
    if (const auto p = s.rfind('.'); p != std::string::npos && p > 0) s.resize(p);
    std::string r;
    for (std::size_t i = 0; i < s.size() && r.size() < 80;) {
        const std::size_t n = letra8(s, i);
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (!n || c < 32 || c == 127 || std::strchr("<>:\"/\\|?*", c)) { r += '_'; ++i; continue; }
        r += s.substr(i, n);
        i += n;
    }
    while (!r.empty() && (r.back() == ' ' || r.back() == '.')) r.pop_back();
    r.erase(0, std::min(r.size(), r.find_first_not_of(" .")));
    return r.empty() ? "foto" : r;
}
// Qué es de verdad, por cómo empieza; "": no se acepta.
const char* extension(const unsigned char* d, std::size_t n, bool musica) {
    auto es = [&](std::size_t en, const char* t) { const std::size_t k = std::strlen(t); return n >= en + k && !std::memcmp(d + en, t, k); };
    if (!musica) return n > 3 && d[0] == 0xFF && d[1] == 0xD8 && d[2] == 0xFF ? ".jpg" : es(0, "\x89PNG\r\n\x1A\n") ? ".png" : "";
    if (es(0, "ID3") || (n > 2 && d[0] == 0xFF && (d[1] & 0xE6) == 0xE2)) return ".mp3";
    if (es(0, "OggS")) return es(28, "OpusHead") ? ".opus" : ".ogg";
    if (es(0, "fLaC")) return ".flac";
    if (es(0, "RIFF") && es(8, "WAVE")) return ".wav";
    return "";
}

struct Conexion {
    int fd = -1;
    enum { Cabeza, Cuerpo, Sale } va = Cabeza;
    std::string entra, sale;
    std::size_t mandado = 0, falta = 0;
    FILE* f = nullptr;
    std::string tmp, nombre, texto;
    unsigned char inicio[40]{};
    std::size_t hayInicio = 0;
    int clase = 0;
    std::int64_t ultimo = 0;
    void responde(const char* estado, const std::string& cuerpo, const char* tipo = "text/plain; charset=utf-8") {
        sale = std::string("HTTP/1.1 ") + estado + "\r\nContent-Type: " + tipo + "\r\nContent-Length: " + std::to_string(cuerpo.size())
             + "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"
               "Content-Security-Policy: default-src 'none'; img-src blob: data:; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'\r\n\r\n" + cuerpo;
        mandado = 0;
        va = Sale;
    }
    bool guardando() const { return f != nullptr; }
    void descarta() {
        if (f) { std::fclose(f); f = nullptr; }
        if (!tmp.empty()) { std::remove(tmp.c_str()); tmp.clear(); }
    }
    ~Conexion() { descarta(); if (fd >= 0) ::close(fd); }
};
std::string campo(const std::string& cabeza, const char* cual) { // de la cabecera, sin importar mayúsculas
    std::string m = cabeza;
    for (char& c : m) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::string b = std::string("\r\n") + cual + ":";
    const auto i = m.find(b);
    if (i == std::string::npos) return "";
    const auto a = cabeza.find_first_not_of(' ', i + b.size()), z = cabeza.find("\r\n", i + b.size());
    return a == std::string::npos || z == std::string::npos || a >= z ? "" : cabeza.substr(a, z - a);
}
std::string parametro(const std::string& q, const std::string& k) {
    for (std::size_t i = 0; i < q.size();) {
        const auto f = std::min(q.find('&', i), q.size());
        if (q.compare(i, k.size() + 1, k + "=") == 0) return descifra(q.substr(i + k.size() + 1, f - i - k.size() - 1));
        i = f + 1;
    }
    return "";
}
} // namespace

bool Telefono::abrir(const std::string (&carpetas)[kClases], Clase inicial, const std::string& idioma, std::uint16_t puerto) {
    cerrar();
    for (int i = 0; i < kClases; ++i) m_carpetas[i] = carpetas[i];
    static constexpr char kLetras[] = "abcdefghjkmnpqrstuvwxyz234567892"; // sin las que se confunden; son 32
    unsigned char r[6];
    azar(r, sizeof r);
    m_clave.clear();
    for (const unsigned char c : r) m_clave += kLetras[c & 31];
    m_pide = inicial == Clave;
    m_prueba = Nada;
    m_pagina = m_pide ? paginaClave(idioma) : pagina(idioma, static_cast<int>(inicial));
    for (std::size_t i; (i = m_pagina.find("@clave@")) != std::string::npos;) m_pagina.replace(i, 7, m_clave);
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    const int si = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &si, sizeof si);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(puerto);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) || ::listen(fd, 8) || ::fcntl(fd, F_SETFL, O_NONBLOCK) < 0) { ::close(fd); return false; }
    m_fd = fd;
    m_fin = false;
    m_vivo = true;
    m_recibe = 0;
    { std::lock_guard<std::mutex> lk(m_mu); m_nuevos.clear(); m_llego.clear(); }
    try { m_hilo = std::thread([this] { hilo(); }); } catch (const std::exception&) { ::close(fd); m_fd = -1; m_vivo = false; return false; }
    return true;
}
void Telefono::cerrar() {
    m_fin = true;
    if (m_hilo.joinable()) m_hilo.join();
    if (m_fd >= 0) { ::close(m_fd); m_fd = -1; }
    m_vivo = false;
    m_recibe = 0;
}
std::string Telefono::claveNueva() {
    std::lock_guard<std::mutex> lk(m_mu);
    return std::exchange(m_llego, {});
}
std::vector<Telefono::Recibido> Telefono::nuevos() {
    std::lock_guard<std::mutex> lk(m_mu);
    return std::exchange(m_nuevos, {});
}

// Un solo hilo para todas: nada espera a nadie, así una conexión que el navegador deja abierta no detiene a las demás.
void Telefono::hilo() {
#ifdef __SWITCH__
    nxui::moveToWorkerCores();
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
#endif
    std::vector<std::unique_ptr<Conexion>> cs;
    std::vector<char> b(kTrozo);
    int fallos = 0, numero = 0;

    auto termina = [&](Conexion& c) { // llegó completa: ¿es lo que dice ser?
        const bool bien = std::fclose(c.f) == 0;
        c.f = nullptr;
        const std::string ext = extension(c.inicio, c.hayInicio, c.clase == Musica);
        if (!bien || ext.empty()) { c.descarta(); return bien ? c.responde("415 Unsupported Media Type", "tipo") : c.responde("507 Insufficient Storage", "espacio"); }
        std::error_code ec;
        std::string ruta = m_carpetas[c.clase] + "/" + c.nombre + ext, nombre = c.nombre;
        for (int k = 2; fs::exists(ruta, ec) && k < 1000; ++k) { nombre = c.nombre + " " + std::to_string(k); ruta = m_carpetas[c.clase] + "/" + nombre + ext; }
        if (std::rename(c.tmp.c_str(), ruta.c_str()) != 0) { c.descarta(); return c.responde("507 Insufficient Storage", "espacio"); }
        c.tmp.clear();
        { std::lock_guard<std::mutex> lk(m_mu); m_nuevos.push_back({ruta, nombre, static_cast<Clase>(c.clase)}); }
        c.responde("200 OK", "ok");
    };
    auto cuerpo = [&](Conexion& c, const char* d, std::size_t n) {
        n = std::min(n, c.falta);
        if (c.clase == Clave) {
            c.texto.append(d, n);
            if (c.falta -= n; c.falta) return;
            std::erase_if(c.texto, [](unsigned char x) { return std::isspace(x); });
            if (c.texto.size() < 16 || c.texto.size() > 64 || !std::all_of(c.texto.begin(), c.texto.end(), [](unsigned char x) { return x < 128 && std::isalnum(x); })) return c.responde("415 Unsupported Media Type", "tipo");
            if (m_prueba.exchange(Comprobando) != Comprobando) { std::lock_guard<std::mutex> lk(m_mu); m_llego = c.texto; } // (de una en una)
            return c.responde("200 OK", "ok");
        }
        const std::size_t k = std::min(n, sizeof c.inicio - c.hayInicio);
        std::memcpy(c.inicio + c.hayInicio, d, k);
        c.hayInicio += k;
        if (n && std::fwrite(d, 1, n, c.f) != n) { c.descarta(); return c.responde("507 Insufficient Storage", "espacio"); }
        c.falta -= n;
        if (!c.falta) termina(c);
    };
    auto cabeza = [&](Conexion& c, std::size_t fin) {
        const std::string h = c.entra.substr(0, fin + 2), resto = c.entra.substr(fin + 4);
        c.entra.clear();
        const auto e1 = h.find(' '), e2 = h.find(' ', e1 + 1);
        if (e1 == std::string::npos || e2 == std::string::npos) return c.responde("400 Bad Request", "");
        const std::string metodo = h.substr(0, e1), todo = h.substr(e1 + 1, e2 - e1 - 1);
        const auto s = todo.find('?');
        const std::string ruta = todo.substr(0, s), q = s == std::string::npos ? "" : todo.substr(s + 1), base = "/" + m_clave, sube = base + (m_pide ? "/clave" : "/subir");
        if (ruta != base && ruta != base + "/" && ruta != sube && !(m_pide && ruta == base + "/estado")) { // sin la clave no hay nada que ver
            if (ruta != "/favicon.ico" && ++fallos > kMaxFallos) m_fin = true;
            return c.responde("404 Not Found", "");
        }
        if (metodo == "GET" && m_pide && ruta == base + "/estado") return c.responde("200 OK", std::to_string(m_prueba.load()));
        if (metodo == "GET" && ruta != sube) return c.responde("200 OK", m_pagina, "text/html; charset=utf-8");
        if (metodo != "POST" || ruta != sube) return c.responde("405 Method Not Allowed", "");
        c.clase = m_pide ? static_cast<int>(Clave) : std::atoi(parametro(q, "c").c_str());
        const std::string largo = campo(h, "content-length");
        if (c.clase < 0 || (!m_pide && c.clase >= kClases) || largo.empty() || largo.size() > 10 || !std::all_of(largo.begin(), largo.end(), [](unsigned char x) { return std::isdigit(x); })) return c.responde("400 Bad Request", "");
        c.falta = static_cast<std::size_t>(std::strtoull(largo.c_str(), nullptr, 10));
        if (!c.falta || c.falta > (m_pide ? kMaxClave : c.clase == Musica ? kMaxMusica : kMaxImagen)) return c.responde("413 Payload Too Large", "grande");
        if (!m_pide) {
            c.nombre = limpio(parametro(q, "n"));
            std::error_code ec;
            fs::create_directories(m_carpetas[c.clase], ec);
            c.tmp = m_carpetas[c.clase] + "/.llega-" + std::to_string(++numero) + ".tmp";
            c.f = std::fopen(c.tmp.c_str(), "wb");
            if (!c.f) { c.tmp.clear(); return c.responde("507 Insufficient Storage", "espacio"); }
        }
        c.va = Conexion::Cuerpo;
        if (!campo(h, "expect").empty()) { static const char k[] = "HTTP/1.1 100 Continue\r\n\r\n"; (void)::send(c.fd, k, sizeof k - 1, MSG_NOSIGNAL); }
        if (!resto.empty()) cuerpo(c, resto.data(), resto.size());
    };

    while (!m_fin) {
        bool algo = false;
        if (cs.size() < kConexiones) {
            sockaddr_in de{};
            socklen_t n = sizeof de;
            if (const int fd = ::accept(m_fd, reinterpret_cast<sockaddr*>(&de), &n); fd >= 0) {
                ::fcntl(fd, F_SETFL, O_NONBLOCK);
                auto c = std::make_unique<Conexion>();
                c->fd = fd;
                c->ultimo = ms();
                cs.push_back(std::move(c));
                algo = true;
            }
        }
        for (auto& p : cs) {
            Conexion& c = *p;
            bool fuera = false;
            if (c.va == Conexion::Sale) {
                const auto n = ::send(c.fd, c.sale.data() + c.mandado, std::min(c.sale.size() - c.mandado, kTrozo), MSG_NOSIGNAL);
                if (n > 0) { c.mandado += static_cast<std::size_t>(n); c.ultimo = ms(); algo = true; }
                else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) fuera = true;
                if (c.mandado >= c.sale.size()) { ::shutdown(c.fd, SHUT_WR); fuera = true; }
            } else {
                const auto n = ::recv(c.fd, b.data(), b.size(), 0);
                if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) fuera = true;
                else if (n > 0) {
                    algo = true;
                    c.ultimo = ms();
                    if (c.va == Conexion::Cuerpo) cuerpo(c, b.data(), static_cast<std::size_t>(n));
                    else {
                        c.entra.append(b.data(), static_cast<std::size_t>(n));
                        if (const auto f = c.entra.find("\r\n\r\n"); f != std::string::npos && f < kMaxCabeza) cabeza(c, f);
                        else if (c.entra.size() > kMaxCabeza) c.responde("431 Request Header Fields Too Large", "");
                    }
                }
            }
            if (fuera || ms() - c.ultimo > 20'000) p.reset();
        }
        std::erase_if(cs, [](const auto& p) { return !p; });
        m_recibe = static_cast<int>(std::count_if(cs.begin(), cs.end(), [](const auto& p) { return p->guardando(); }));
        if (!algo) std::this_thread::sleep_for(std::chrono::milliseconds(m_recibe ? 2 : 25));
    }
    cs.clear(); // lo que quedó a medias se borra
    m_recibe = 0;
    m_vivo = false;
}

} // namespace noua

// nouaNX: recibir imágenes y música del teléfono, sin cables ni apps. Mientras se ve el código QR, la consola sirve una
// página en la red de casa: el teléfono la abre, elige las fotos y se guardan en noua_nx. No sale a internet.
// También recibe así la clave de SteamGridDB, que es incómoda de escribir con el control.
// Solo contesta a quien trae la clave del código (cambia cada vez), y solo escribe imágenes y canciones en sus tres carpetas.
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace noua {

class Telefono {
public:
    enum Clase { Imagenes, Fondos, Musica, kClases, Clave = kClases }; // Clave: no es un archivo, sino el texto de la de SteamGridDB
    enum Prueba { Nada, Comprobando, Buena, Mala, SinComprobar };
    struct Recibido { std::string ruta, nombre; Clase clase = Imagenes; };
    static constexpr std::uint16_t kPuerto = 8080;

    ~Telefono() { cerrar(); }
    // carpetas: dónde va cada clase. inicial: la que trae elegida la página. false: no se pudo.
    bool abrir(const std::string (&carpetas)[kClases], Clase inicial, const std::string& idioma, std::uint16_t puerto = kPuerto);
    void cerrar();
    bool abierto() const { return m_hilo.joinable(); }
    bool vivo() const { return m_vivo; }                 // false con abierto(): dejó de escuchar
    int recibiendo() const { return m_recibe; }          // cuántas vienen en camino
    const std::string& clave() const { return m_clave; }
    std::string claveNueva();                            // la de SteamGridDB que llegó; "": ninguna
    void prueba(Prueba p) { m_prueba = p; }              // cómo salió: la página lo cuenta
    std::vector<Recibido> nuevos();                      // lo que llegó desde la última vez

private:
    void hilo();
    std::string m_carpetas[kClases], m_clave, m_pagina, m_llego;
    bool m_pide = false; // solo recibe la clave, no archivos
    int m_fd = -1;
    std::thread m_hilo;
    std::atomic<bool> m_fin{false}, m_vivo{false};
    std::atomic<int> m_recibe{0}, m_prueba{Nada};
    std::mutex m_mu;
    std::vector<Recibido> m_nuevos;
};

} // namespace noua

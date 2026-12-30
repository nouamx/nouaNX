// nouaNX: la pantalla de inicio, sin nada propio de la consola.
// Dibuja con un Lienzo y pide cosas a una Consola; así se puede ver también en una computadora.
// Licencia GPL-3.0.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "Qr.hpp"

namespace noua {

struct R { float x = 0, y = 0, w = 0, h = 0; };
struct C { float r = 1, g = 1, b = 1, a = 1; };
using Tex = const void*;
enum Fuente { F192, F40, F33, F30, F24, F21, F20, F20m, F18, F16, F14, kFuentes };

class Lienzo {
public:
    virtual ~Lienzo() = default;
    virtual void fondo(Tex a, Tex b, float mezcla, float par, float velo) = 0; // velo: cuánto se oscurece
    virtual void capa(int n) = 0; // qué copia se usa y se captura: 0 el fondo, 1 un panel, 2 una pregunta
    virtual void capturar(const R* zona = nullptr) = 0; // (zona: solo hará falta ahí) lo dibujado hasta ahora pasa a ser lo que se ve tras el cristal
    virtual void cristal(R r, float rad, float tinte, float luz, float alfa, float blanco, float claro, C tono, C tono2, float liso) = 0; // claro: 0 esmerilado, 1 transparente; liso: solo el color, sin lo de atrás
    virtual void lente(R r, float rad, float zoom, float dobla, float alfa) = 0; // una gota transparente: aumenta y dobla lo ya dibujado
    virtual void recorte(const R* r) = 0; // lo siguiente solo se ve dentro de r; nullptr: ya no
    virtual void imagen(Tex t, R r, float rad, float alfa) = 0; // recortada para llenar r
    virtual void caja(R r, C c, float rad) = 0;
    virtual void contorno(R r, C c, float rad, float grosor) = 0;
    virtual void texto(const std::string& s, float x, float cy, Fuente f, C c) = 0;
    virtual float ancho(const std::string& s, Fuente f) = 0;
    virtual void icono(const char* nombre, float cx, float cy, float t, C c) = 0;
};

enum class Bloqueo { Juego, Inicio, Color, Foto, Luces }; // lo que se ve tras la pantalla de bloqueo: se guardan en ese orden
enum class Boton { Izq, Der, Arr, Aba, A, B, X, Y, Mas, Menos, L, Rr, ZL, ZR, Home };
enum class Arte { Miniatura, Caratula, Fondo }; // lo que se puede cambiar de una tarjeta
enum class Tipo { Juego, Homebrew, Sistema, Coleccion };
enum { kJuegos, kHomebrew, kSistema, kColecciones, kPaginas }; // las pestañas

struct Elem {
    std::uint64_t id = 0;
    std::string nombre, sub;     // sub: lo que dice bajo el nombre una app
    std::string accion;          // Sistema: qué abre; Coleccion: "nueva" es la que crea otra
    std::uint64_t segundos = 0;  // jugados
    std::uint64_t ultima = 0;    // cuándo se abrió
    Tipo tipo = Tipo::Juego;
    bool fijo = false;
    bool enJuegos = false;       // un homebrew que también sale en Juegos
    bool oculto = false;         // no sale en su pestaña (un homebrew, salvo que se pidan los ocultos)
    int cartucho = 0;            // 1: necesita su cartucho y no está puesto; 2: está puesto
};
// Un tema: el cristal con un ligero color. `vidrio` es oscuro para que las letras blancas se lean.
struct Tono {
    const char* nombre;
    C muestra;          // el color como se ve al elegirlo
    C vidrio;           // a: cuánto pinta
    float claro;        // 0 esmerilado, 1 transparente
};
enum { kTransparente, kOscuro, kAutomatico, kClaro, kAdaptativo = 10, kPersonalizado = 11, kTransOscuro = 12 }; // como se guardan
const Tono& tono(int i);
C deHsv(float h, float s, float v);                                           // h, s, v: 0..1
void aHsv(C c, float& h, float& s, float& v);
bool coloresDe(const std::uint8_t* rgba, int w, int h, C out[2]);             // los dos que dominan; false: no tiene color
struct Ficha { std::string version, tam, lugar; };
struct Galeria { // las imágenes que puede llevar una tarjeta en un lugar (miniatura, carátula o fondo)
    std::vector<Tex> v;           // la primera es la original; nullptr: viene en camino
    int elegida = -1;             // la que usa ahora; -1: no se sabe cuál es
    bool buscando = false;        // todavía pueden llegar más
    std::string nada;             // por qué no hay más que la original
};
struct Usuario { std::string nombre; Tex foto = nullptr; };
struct Dato { // uno de los de la cápsula de información
    enum Clase { Temperatura, MicroSD, Consola, Ram, RamNoua, Fps, Encendida, Ip, kClases } clase = Temperatura;
    std::string texto;
    bool operator==(const Dato&) const = default;
};
struct Estado {
    std::string hora, fecha, bateria;
    bool cargando = false, wifi = true;
    int carga = 100;
    int senal = 3;                // la del Wi-Fi, de 1 a 3
    float descarga = -1;          // una actualización: de 0 a 1 mientras baja, 1 ya lista; -1 ninguna
    bool ahorro = false;          // el ahorro de batería: la pila, en amarillo
    bool nueva = false;           // hay una versión nueva, todavía sin bajar
    std::string corta;            // la fecha con el día abreviado, para la barra de arriba
    std::vector<Dato> datos;      // los de la cápsula de información, en su orden; los que no se saben no vienen
    std::string lee[Dato::kClases]; // lo último que se leyó de cada uno, para los widgets
    float ram = -1;                 // qué parte de la RAM de la consola está en uso
};

struct Fila { // una opción de un panel
    enum Clase { Accion, Barra, Interruptor, Valor, Dato } clase = Accion;
    std::string nombre, sub;
    Tex foto = nullptr;
    int tono = -1;                        // un círculo con el color de ese tema
    bool ancha = false;                   // una foto apaisada, en lugar de la redonda
    bool redonda = false, activa = false, separa = false, queda = false, grupo = false, callada = false; // callada: su acción ya suena; grupo: un Dato que encabeza a los que siguen; queda: el panel no se cierra
    std::function<int()> num;             // Barra: 0..100
    std::function<bool()> si;             // Interruptor
    std::function<std::string()> dice;    // Valor, Dato
    std::function<void(int)> cambia;      // Barra, Valor: -1 / +1
    std::function<void()> pulsa;
    const char* icono = nullptr;          // un botón cuadrado; los que van seguidos comparten renglón
    std::function<C(float)> pinta;        // Barra ancha: su color de 0 a 1
    std::function<void(float)> pon;       // y al tocarla
    bool llena = false;                   // con progreso: se llena la cápsula entera, no una barra fina
    bool roja = false;                    // cierra, borra o apaga: en vidrio rojo
    bool agarra = false;                  // Valor: A hace pulsa (tomarla para moverla) y ← → la cambian
    std::function<bool()> azul;           // el camino a una actualización: en azul, como la cápsula
    std::function<float()> progreso;      // una barra fina abajo, de 0 a 1 (1: lista); < 0, nada
    bool cabeza = false;                  // la primera, en lugar del título: nombre grande, sub abajo y su progreso ("1:24 / 3:41")
    bool fija = false;                    // las últimas: quedan abajo del panel, sin recorrerse con lo demás
    bool arriba = false;                  // las primeras: quedan arriba del panel, y lo demás se desliza abajo de ellas sin taparlas
    std::shared_ptr<const Qr> qr;         // Dato: un código para leerlo con el teléfono
    bool parrafo = false;                 // Dato: el nombre es un texto largo, en varios renglones
};

struct Widget { // un recuadro de la pantalla de bloqueo
    enum Clase { Calendario, Seguir, Musica, MasJugados, Bateria, Espacio, Rendimiento, kClases } clase = Calendario;
    struct Renglon { std::string nombre, dato; float barra = -1; Tex foto = nullptr; };
    std::string titulo, sub;      // Calendario: el mes y el día de la semana; Seguir: el juego y sus horas; Musica: la canción y por dónde va
    Tex foto = nullptr;
    float barra = -1;             // de 0 a 1
    bool activo = true;           // Musica: suena; Bateria: cargando
    int dia = 1, primero = 0, dias = 31; // Calendario: hoy, en qué día cae el 1 (0 domingo) y cuántos tiene el mes
    std::vector<Renglon> r;       // MasJugados, Espacio; Rendimiento: la RAM de la consola y la microSD (titulo: los grados)
};

class Consola {
public:
    virtual ~Consola() = default;
    virtual Tex cuadrada(const Elem& e) = 0;
    virtual Tex alta(const Elem& e) = 0;
    virtual Tex soloAlta(const Elem& e) { return alta(e); } // la carátula alta, sin caer en el icono: nullptr si no hay
    virtual Tex paisaje(const Elem& e) = 0;
    virtual Tex lucesNoua() = 0;                          // el fondo de luces de la pantalla de bloqueo
    virtual Tex foto() = 0;                               // la del usuario; nullptr: no hay o viene en camino
    virtual bool colores(const Elem& e, C out[2]) = 0;    // los de su imagen; false: todavía no se sabe o no tiene
    virtual Ficha ficha(const Elem& e) = 0;
    virtual Estado estado() = 0;
    virtual std::vector<Widget> widgets() { return {}; }  // los del bloqueo, hasta 4 y en orden; ninguno: la pantalla limpia
    virtual std::uint64_t milis() = 0;                    // el reloj del sistema, en ms: el mismo que usa la luz del botón HOME
    virtual std::uint64_t abierto() = 0;                  // la tarjeta del juego en pausa, 0 = ninguno
    virtual std::string nombreAbierto() = 0;
    virtual bool lanzar(const Elem& e) = 0;               // al terminar la animación
    virtual bool reanudar() = 0;
    virtual void cerrarJuego(std::function<void()> luego) = 0;
    virtual void abrirEncima(const Elem&) = 0; // un homebrew, sin cerrar el juego en pausa
    virtual void menos() = 0;                 // el botón −: en Homebrew, ver los ocultos; en lo demás, lo que eligió el usuario
    virtual std::string nombreMenos() = 0;    // lo que eligió
    virtual std::string puedeAbrir(const Elem& e) = 0;    // "" = sí; si no, por qué no
    // Opciones de una tarjeta
    virtual bool abrirImagenes(const Elem& e) = 0;        // empieza a buscarlas; false: ahora no se puede
    virtual Galeria imagenes(const Elem& e, Arte q) = 0;
    virtual void elegirImagen(const Elem& e, Arte q, int i) = 0; // 0: la original
    // Recortar una de esas imágenes: se abre completa en otro hilo y se guarda solo el pedazo que se eligió
    struct Entera { Tex t = nullptr; int w = 0, h = 0; bool fallo = false; };
    virtual bool abrirRecorte(const Elem&, Arte, int) { return false; } // false: ahora no se puede
    virtual Entera recorte() { return {}; }               // t nullptr: viene en camino
    virtual void guardarRecorte(R) {}                     // de 0 a 1, sobre la imagen entera
    virtual void cerrarRecorte() {}
    virtual void desdeTelefono() {}                       // pasar imágenes del teléfono a esta lista
    virtual bool quienJuega(const Elem&, std::function<void()>) { return false; } // true: lo pregunta, y al contestar sigue
    virtual void restablecer(const Elem& e) = 0;
    virtual void renombrar(const Elem& e) = 0;
    virtual void fijar(const Elem& e) = 0;
    virtual void mostrarEnJuegos(const Elem& e) = 0;
    virtual void ocultar(const Elem& e) = 0;              // o volver a mostrarlo en su pestaña
    // Colecciones
    virtual const std::vector<Elem>& deColeccion(const Elem& e) = 0; // los primeros de adentro, para su imagen
    virtual void abrirColeccion(const Elem* e) = 0;       // nullptr: de vuelta a la lista de colecciones
    virtual void opcionesColeccion(const Elem* e) = 0;    // nullptr: la que está abierta
    virtual void colecciones(const Elem& e) = 0;          // en cuáles está un juego
    virtual void desbloqueada() {}                        // se quitó la pantalla de bloqueo
    virtual void borrar(const Elem& e) = 0;
    virtual void finOpciones(const Elem& e) = 0;
    // Paneles
    virtual void refrescaRapido() {} // brillo, volumen, Wi-Fi: se leen sin detener la pantalla
    virtual std::vector<Fila> panelRapido() = 0;
    virtual void rapidoAbierto() {} // se abrió el panel rápido (con R o tocando la cápsula)
    virtual void abrirAjustes() {}                       // la burbuja del engrane, junto a la batería
    virtual std::vector<Fila> panelUsuarios() = 0;
    virtual std::string usuario() = 0;
    virtual void sonido(const char* cual) = 0;
    struct ClaveQr { std::shared_ptr<const Qr> qr; std::string url, fallo; int estado = 0; bool hay = false; }; // estado: Telefono::Prueba; hay: ya tenía una
    virtual ClaveQr claveQr() { return {}; }             // el código para poner la clave de las imágenes, al final del tutorial
    virtual void finTutorial() {}                        // se terminó o se omitió
};

struct Muelle {
    float v = 0, t = 0, s = 0;
    void paso(float dt, float k = 210.f, float z = .86f); // z = 1: sin rebote
    void fija(float x) { v = t = x; s = 0; }
    bool quieto(float e = .25f) const;
};

class Ui {
public:
    explicit Ui(Consola& c) : con(c) {}
    void listas(std::vector<Elem> juegos, std::vector<Elem> homebrew, std::vector<Elem> sistema, std::vector<Elem> colecciones);
    void entrar(std::uint64_t id);              // se abrió o se cerró una colección: sus tarjetas llegan de nuevo, en esa (o la primera)
    void elegir(std::uint64_t id, int pagina = -1); // sin animar; pagina: buscarlo solo en esa pestaña
    void volverDeJuego(std::uint64_t id);      // la imagen se encoge hasta su tarjeta
    void boton(Boton b);
    const std::string& panelAbierto() const { static const std::string no; return m_panel.abierto ? m_panel.titulo : no; }
    void tocar(float x, float y);
    // El dedo, en píxeles de la pantalla. Se queda en un toque o arrastra lo que haya debajo.
    void dedoBaja(float x, float y);
    void dedoMueve(float x, float y, float dt);
    void dedoSube();
    void paso(float dt);
    void dibujar(Lienzo& l);
    void aviso(const std::string& s);
    void jugar(const Elem& e);                // abre, continúa o pregunta antes de cerrar otro
    void abrirPanel(std::string titulo, std::vector<Fila> f, bool izquierda, std::function<void()> atras = nullptr); // atras: lo que hace B
    void abrirAjustes(std::vector<Fila> secciones);
    int filaElegida() const { return m_panel.i; }
    bool enAjustes() const { return m_panel.abierto && m_panel.grande; }
    void elegirFila(int i) { if (i >= 0 && i < static_cast<int>(m_panel.f.size())) m_panel.i = i; }
    void oscurecer() { m_panel.solo = true; } // lo que rodea al panel abierto; abrir otro lo quita
    void alTeclear(std::function<bool(Boton)> f) { m_panel.tecla = std::move(f); } // del panel abierto; abrir otro lo quita // el panel grande: las secciones a la izquierda y la elegida a la derecha
    const std::string& panel() const { static const std::string nada; return m_panel.abierto ? m_panel.titulo : nada; }
    // El teclado. `f` recibe el texto al terminar; cancelar no avisa.
    void pedirTexto(std::string titulo, std::string guia, std::string inicial, int max, std::function<void(std::string)> f);
    bool enGama() const { return m_panel.abierto && m_panel.i < static_cast<int>(m_panel.f.size()) && m_panel.f[static_cast<size_t>(m_panel.i)].pinta; }
    bool escribiendo() const { return m_tec.abierto; }
    bool hayTexto() const { return !m_tec.texto.empty(); }
    void tema(int cual, C propio = {}, bool deGolpe = false); // kTransparente, kOscuro...
    void ponVerticales(bool v) { verticales = v; colocar(); }
    void bloquear(bool suave = false);
    void desbloquear();
    bool bloqueada() const { return m_bloq; }
    bool apagar(float dt);                     // la pantalla se va a negro antes de suspender; true: ya está negra
    void encender();                           // y al despertar aparece desde el negro
    void tutorial(bool fijo = false);                           // el recorrido para aprender a usar la interfaz
    bool enTutorial() const { return m_tut.abierto; }
    bool enTutClave() const { return m_tut.abierto && m_tut.paso == kTClave; } // se ve su código
    bool rAbreRapido() const { return (!m_tut.abierto || m_tut.paso == kTAjustes) && m_lanza <= 0 && !m_bloq && !m_tec.abierto && !m_rec.abierto && !m_menu.abierto && !m_panel.abierto; } // R, aquí, abriría el panel rápido
    void preguntar(std::string titulo, std::vector<Fila> f);
    bool cerrarTodo();                         // true si había algo abierto
    void regresar();                           // no se abrió: de vuelta al menú
    bool animando() const;
    bool pideCuadro() const { return m_reloj >= m_proximo; } // sin animación, pero ya toca dibujar otra vez (cursor, destellos, texto que se recorre)
    void detras() { m_ca = nullptr; m_copiaP = m_copiaM = m_copiaT = m_copiaB = -1; m_proximo = 0; } // cambió algo que se ve: las copias para el cristal ya no sirven
    bool quieta() const { return escenaQuieta(); } // nada se desliza ni se desbloquea
    bool ocupada() const { return m_lanza > 0; }
    void refrescar() { colocar(); detras(); }            // cambió algo de lo que se muestra
    const Elem* actual() const;
    const std::vector<Elem>& pagina(int i) const { return m_pag[i]; }
    bool fotoInicio = false;                   // el fondo es la foto del usuario, no la imagen de cada juego
    int ocultos = 0;                           // cuántos homebrew están ocultos
    int juegosOcultos = 0;
    bool verOcultos = false;
    std::uint64_t elegida() const { const Elem* e = actual(); return e ? e->id : 0; }
    int enPagina() const { return m_p; }       // kJuegos, kHomebrew...
    void ponPestanas(std::vector<int> v, int principal, bool alPrincipal = false); // las que se ven, en orden; la principal, donde empieza y a donde vuelve HOME
    std::string coleccion;                     // cómo se llama la abierta; vacío: se ve la lista de colecciones
    const std::vector<Elem>& visibles() const { return m_pag[m_p]; }
    int elegido() const { return m_sel[m_p]; }
    bool enOpciones() const { return m_det; }
    bool recortando() const { return m_rec.abierto; }
    void galeriaEn(Arte q, int i) { m_galC[static_cast<int>(q)] = i; m_galLibre[static_cast<int>(q)] = false; m_proximo = 0; } // la elegida en ese renglón
    void galeriaEntra(Arte q) { if (int& c = m_galC[static_cast<int>(q)]; c > 0) ++c; m_proximo = 0; } // llegó otra junto a la original
    int brilloSim = 100;                       // solo la vista previa
    Bloqueo vista = Bloqueo::Color;            // el fondo de la pantalla de bloqueo
    bool verTiempo = true;                     // el tiempo jugado bajo el nombre de un juego
    bool verticales = false;                   // la vista del inicio: tarjetas verticales con su carátula
    bool tocaDesbloquea = true;                // tocar la pantalla de bloqueo la desbloquea
    std::string frase;                         // el texto propio bajo el reloj del bloqueo
    bool fechaBloqueo = true;                  // la fecha bajo ese reloj
    bool datosArriba = false;                  // la cápsula de información, arriba al centro
    bool datosBloqueo = false;                 // y también en la pantalla de bloqueo
    bool ampm = true;                          // a.m. o p.m. junto al reloj del bloqueo
    bool quietud = false;                      // sin animaciones

private:
    enum class Salto { No, Entra, Sale, Pega };
    struct Ficha3 { // una tarjeta en movimiento
        Muelle x, y, w, h, o, m, cw, ch, wh, a;
        Salto salto = Salto::No;
        float hx = 0;
        R cara;
        C tono{}, tono2{};            // tema adaptativo: el color de su propio juego
        std::uint64_t tonoDe = ~0ull; // de qué juego es ese color
    };
    struct Foco { Muelle x, y, w, h; bool hay = false; }; // el marco de lo elegido: se desliza de una opción a otra
    struct Panel {
        std::string titulo;
        std::vector<Fila> f;
        int i = 0;
        bool izq = false, abierto = false;
        Muelle e, b;   // 0 fuera, 1 dentro; b: lo mismo a lo alto
        R de;          // de dónde nace (las preguntas)
        Foco fo;
        float desp = 0, vel = 0, tope = 0;
        bool tirado = false;     // lo lleva el dedo hacia su orilla
        bool libre = false;      // recorrido con el dedo: no sigue a lo elegido
        std::function<void()> atras;
        std::function<bool(Boton)> tecla; // si la toma, el panel no hace lo suyo (mover una opción)
        bool solo = false;       // pide una respuesta: lo demás se oscurece
        bool grande = false;     // Ajustes: a toda la pantalla, con sus secciones a la izquierda
        bool enLado = false;     // grande: lo elegido está en las secciones
        Muelle g;                // 0 el panel de siempre, 1 grande
    };
    struct Teclado {
        bool dedo = false;  // se escribe tocando: la tecla se ilumina solo al tocarla. Las flechas o A traen de vuelta el marco
        float brilla = 0;   // lo que le queda de luz a la tecla recién tocada
        std::string titulo, guia, texto;
        int max = 64, f = 1, c = 0;
        bool abierto = false, simbolos = false;
        int mayus = 0;              // 1: solo la siguiente letra; 2: fijas
        size_t cur = 0;             // el cursor: byte de texto donde entra lo que se escribe
        std::function<void(std::string)> listo;
        Muelle e;
    };
    enum Op { Jugar, Imagenes, Nombre, Fijar, EnJuegos, EnHomebrew, Visible, EnColecciones, Restablecer, Borrar }; // Visible: un juego, en Juegos
    struct Zona { R r; std::function<void()> f; };
    struct ZonaBarra { R r; Panel* p; int i; float x, w; }; // x, w: donde va de 0 a 1
    enum class Gesto { Nada, Toque, Muerto, Barra, Lista, Panel, Dock, Fila, Todo, Galeria, Recorte };

    // El tutorial va encima de la interfaz de verdad: señala un control, espera a que se use y cuenta qué hace.
    enum PasoTut { kTHola, kTMover, kTPestanas, kTTodo, kTOpciones, kTMenos, kTRapido, kTAjustes, kTBloqueo, kTCapsula, kTClave, kTFin };
    struct Tutorial {
        bool abierto = false, hecho = false; // hecho: ya usó lo que se le pidió
        bool salto = false;                  // la tarjeta cambia de tamaño: el texto espera ya en su lugar, sin moverse con ella
        bool fijo = false;                   // no se puede omitir: solo termina al llegar al final
        int paso = 0, base = 0, pag = 0;     // base: cómo estaba al empezar el paso; pag: la pestaña en la que se practica
        std::vector<int> pasos;              // los que tocan (sin juegos, algunos no)
        float t = 0;                         // desde que cambió el texto
        Muelle e, luz, barra, x, y, w, h;    // luz: cuánto se oscurece lo demás; barra: cuánto se quita la de abajo, que le deja el lugar a la tarjeta
        R hueco, bA, bB, bH;                 // lo que se señala y los tres botones
    } m_tut;
    void pasoTutorial(int p);
    void sigueTutorial(int d = 1);           // d = -1: el paso anterior
    void cierraTutorial();
    void recogeTutorial();                   // cierra lo que se abrió en el paso
    void botonTutorial(Boton b);
    bool tutToca(float x, float y) const;    // ¿ahí se puede tocar la interfaz?
    R huecoTutorial() const;
    R tarjetaTutorial() const;
    void dibujaTutorial(Lienzo& l);
    void botonLibre(Boton b);
    float m_copiaT = -1;

    Consola& con;
    std::vector<Elem> m_pag[kPaginas];
    std::vector<int> m_pest{kJuegos, kHomebrew, kSistema}; // las pestañas que se ven
    int m_princ = kJuegos;
    int lugar(int p) const { for (size_t i = 0; i < m_pest.size(); ++i) if (m_pest[i] == p) return static_cast<int>(i); return -1; }
    bool m_respira = false;                // la cápsula de la batería respira: baja una actualización
    std::vector<Ficha3> m_t;
    int m_p = 0, m_sel[kPaginas] = {}, m_di = 0;
    bool m_todo = false, m_det = false;
    // Las imágenes de la tarjeta: ocupan el lugar de las opciones, en tres renglones que se recorren.
    bool m_gal = false, m_galBusca = false; // m_galBusca: algún renglón espera imágenes
    int m_galF = 0, m_galC[3] = {};         // el renglón elegido, y la imagen elegida en cada uno
    bool m_galLibre[3] = {};                // recorrido con el dedo: no sigue a la elegida
    float m_galTope[3] = {};
    Muelle m_galE, m_galX[3];               // m_galE: 0 las opciones, 1 las imágenes
    int m_galG = 0;                         // el renglón que lleva el dedo
    void botonGaleria(Boton b);
    // Recortar: el marco se queda quieto y la imagen se mueve y crece detrás.
    struct Recorte { bool abierto = false; Arte q = Arte::Miniatura; Consola::Entera im; Muelle e, x, y, z; } m_rec; // x, y: el centro del marco sobre la imagen (0..1); z: aumento
    R marcoRecorte() const;
    void botonRecorte(Boton b);
    void mueveRecorte(float dx, float dy, bool dedo); // en píxeles de la pantalla
    void acotaRecorte();
    void cierraRecorte();
    void dibujaRecorte(Lienzo& l);
    void dibujaGaleria(Lienzo& l, C txt, float a);
    static R renglonGaleria(int f);
    int m_cambio = 0; // 1 entra a Ver todo, 2 sale
    float m_suave = 0, m_reloj = 0, m_negro = 0; // m_negro: cuánto tapa el negro al suspender y despertar
    bool m_apaga = false;
    Muelle m_lev;            // las pestañas: 0 relleno, 1 gota que aumenta lo de abajo
    float m_dockDed = 0;     // arrastrándola: dónde va el dedo
    bool enDock() const { return (m_g == Gesto::Toque && m_gelP == 1 && m_g0y >= 638 && m_g0y < 694 && m_g0x >= 106 && m_g0x < 106 + m_dockAncho) || m_g == Gesto::Dock; }
    Foco m_foD;              // en la información de un juego
    R foco(Foco& f, R r);
    bool escenaQuieta() const; // nada se mueve detrás de un panel
    void entibiar(Lienzo& l);
    float m_tibio = 0;
    int m_tibias = 0;
    void pronto(float s) { m_proximo = std::min(m_proximo, m_reloj + s + .001f); }
    float m_proximo = 0;                // cuándo hace falta el siguiente cuadro, si nada se mueve
    std::uint32_t m_cuadro = 0;
    bool m_corrio = false;              // en este cuadro hay un texto recorriéndose
    bool m_copiaPz = false;             // la del panel es solo de su zona
    float m_copiaB = -1; Tex m_fbB = nullptr; // lo mismo para el bloqueo
    float m_copiaP = -1, m_copiaM = -1; // cuándo se copió lo de atrás (-1: hace falta)
    bool panelVisible() const { return m_panel.abierto || !m_panel.e.quieto(.0008f) || !m_panel.b.quieto(.0008f); }
    void dibujaFoco(Lienzo& l, R r, float rad, float a);
    static void pasoFoco(Foco& f, float dt);
    R m_rU, m_rE, m_rG{1172, 32, 48, 48}, m_rX, m_rY, m_rMas, m_rMenos, m_rJugar, m_rFoco; // (m_rG: la burbuja de Ajustes) // dónde quedó cada cosa: de ahí nace lo que abre
    Boton m_ult = Boton::A;
    Muelle m_gel, m_gsx, m_gsy; // el cristal que se está tocando: cuánto cede y hacia dónde
    int m_gelP = 0;          // 1: en la pantalla, 2: en un panel
    R gel(R r, int donde = 1) const;
    Muelle m_barL, m_barV;   // la gota de una barra
    Panel* m_barP = nullptr;
    int m_barI = -1;
    float m_barT = 0;
    void tocaBarra(Panel* p, int i) { if (m_barP != p || m_barI != i) m_barL.fija(0); m_barP = p; m_barI = i; m_barT = .45f; }
    static constexpr float kCasFin = .62f;
    static constexpr float kCasPFin = .84f;
    float m_casP = 0; // lo mismo, para lo de adentro de un panel
    static constexpr float kCasMFin = .6f;
    float m_casM = 0; // y para lo de adentro de una pregunta
    bool m_crece = false;  // la tarjeta va creciendo por su cuenta, con rebote
    Muelle m_tar{1, 1, 0}; // 0 la tarjeta del bloqueo, 1 la barra de abajo
    Muelle m_cap{1, 1, 0}; // las cápsulas: 0 cortas (bloqueo), 1 con su L y su R
    Muelle m_bat;     // la batería de la cápsula, en la esquina del panel rápido
    float m_cas = 0; // segundos desde que empezaron a aparecer las opciones
    Muelle m_dv, m_col, m_lx, m_ds, m_par, m_nombre;
    Tex m_fa = nullptr, m_fb = nullptr;
    float m_fm = 1;
    Panel m_panel, m_menu;
    Panel m_lado;                 // las secciones de Ajustes
    Muelle m_ladoY;               // cuánto va recorrida su lista
    bool m_foLado = false;        // dónde estaba lo elegido: en las secciones o en el panel
    Panel* m_gLista = &m_panel;   // la lista que lleva el dedo
    void alInicio(); // el panel, desde arriba y en lo primero que se elige
    bool m_entraAj = false;       // abriendo una sección: el panel sigue grande
    bool m_mudo = false;          // cambiando de sección con las flechas: sin el sonido de abrir
    R finPanel() const;           // dónde queda el panel abierto
    void abrirSeccion();
    Teclado m_tec;
    Muelle m_claro;          // 0 esmerilado, 1 transparente
    int m_cual = -1;
    C m_propio{};
    void adaptar();
    C m_tono2{}, m_tono2T{};
    C m_tono{}, m_tonoT{};   // el color del cristal: el de ahora y al que va
    bool m_bloq = false;
    Muelle m_bloqE;          // 1 bloqueada, 0 no
    std::string m_aviso;
    float m_avisoT = 0;
    Muelle m_avisoE;
    // abrir / volver
    float m_lanza = 0;   // >0: abriéndose (0..1)
    float m_vuelve = 0;  // >0: encogiéndose (1..0)
    bool m_lanzado = false, m_reanuda = false;
    Elem m_lanzaE;
    std::vector<Zona> m_zonas;
    std::vector<ZonaBarra> m_barras;
    Gesto m_g = Gesto::Nada;
    float m_g0x = 0, m_g0y = 0, m_gx = 0, m_gy = 0, m_gvx = 0, m_gvy = 0, m_gBase = 0, m_gt = 0; // m_gt: cuánto lleva puesto
    ZonaBarra m_gBarra{};
    float m_pos = 0;         // arrastrando: la tarjeta (o el renglón de Ver todo) que va al frente, con decimales
    int m_arriba = 0;        // Ver todo: el primer renglón que se ve
    void suelta() { m_gel.t = m_gsx.t = m_gsy.t = 0; if (m_g != Gesto::Nada) { m_g = Gesto::Nada; colocar(); } }
    void mantenido();        // un toque largo
    const Elem* delBloqueo() const; // el juego que se ve bloqueada
    const ZonaBarra* barraEn(float x, float y) const;
    void ponBarra(const ZonaBarra& b, float x);
    // medidas del dock, hechas al dibujar
    float m_dockW = 0, m_dockAncho = 0;    // lo que mide cada pestaña y toda la barra: se ven dos y las demás se recorren (m_ds)
    int m_dockPri = 0;                     // la primera de las que se ven
    void apuntaDock();
    bool m_dockListo = false;
    // fondo ya copiado
    Tex m_ca = nullptr, m_cb = nullptr;
    float m_cm = -1, m_cp = -9;

    std::vector<Elem>& lista() { return m_pag[m_p]; }
    int& sel() { return m_sel[m_p]; }
    void armar();
    void colocar();
    void irA(int p);
    void pagina_(int d);
    void mover(int d);
    void empezar(const Elem& e, bool reanuda);
    void pedirCierre();
    void verTodo();
    void opciones(Boton b);
    void pulsaOpcion();
    void panelBoton(Panel& p, Boton b);
    void pulsaFila(Panel& p);
    static std::vector<Op> ops(const Elem& e);
    int filas() const { const Elem* e = actual(); return e ? static_cast<int>(ops(*e).size()) : 1; }
    Op op() const { const Elem* e = actual(); return e ? ops(*e)[static_cast<size_t>(m_di)] : Jugar; }
    // El cristal según el tema: esmerilado oscuro o transparente. activa 0..1: el blanco esmerilado.
    void vidrio(Lienzo& l, R r, float rad, float tinte, float luz, float alfa, float activa = 0, float liso = 0, float hacia = 0);
    void burbuja(Lienzo& l, R g, float k, float a); // la tarjeta del bloqueo (k 0) hecha burbuja de Ajustes (k 1)
    C letra(float a = 1, float activa = 0) const; // el texto sobre ese cristal
    C realce(float a) const;                      // el relleno de lo elegido
    void teclaEn(Lienzo& l, const char* s, float cx, float cy, float d, float a, bool alargada); // sobre cristal
    void tecladoBoton(Boton b);
    void moverCursor(int d);
    void escena(Lienzo& l);
    void teclear(const std::string& s);
    void borrarLetra();
    void dibujaTeclado(Lienzo& l);
    void dibujaBloqueo(Lienzo& l);
    void dibujaWidget(Lienzo& l, const Widget& w, R r, float a);
    R tarjetaBloqueo() const;
    void mideDock(Lienzo& l);
    void dock(Lienzo& l, R r, float a);
    float controles() const; // cuánto se ven las cápsulas y los botones del inicio
    float abrir() const;
    bool esAbierto(const Elem& e) const;
    const Elem* elemAbierto() const;
    std::string horas(const Elem& e, bool siempre = false) const; // siempre: también si el usuario lo ocultó (en las opciones)
    void dibujaTarjeta(Lienzo& l, int i, float abre = 0); // abre 0..1: hasta llenar la pantalla
    void dibujaColeccion(Lienzo& l, const Elem& e, R r, float rad, float a);
    void dibujaOpciones(Lienzo& l, const Ficha3& t, C txt, float activa);
    void capsulaDatos(Lienzo& l, float a);
    void dibujaArriba(Lienzo& l);
    float capsulaUsuario(Lienzo& l, float a, float sube, float pista, bool cristal = true); // devuelve su ancho
    void capsulaEstado(Lienzo& l, float a, float sube, float pista, bool cristal = true, float bat = 1);
    void dibujaAbajo(Lienzo& l);
    void dibujaPanel(Lienzo& l);
    void dibujaMenu(Lienzo& l);
    void dibujaBoton(Lienzo& l, Panel& p, int i, R r, float a);
    void dibujaFila(Lienzo& l, Panel& p, int i, R r, float a);
    void corre(Lienzo& l, const std::string& s, float x, float cy, Fuente f, C c, float w, bool elegida, bool traduce = true);
    std::unordered_map<std::size_t, std::pair<float, std::uint32_t>> m_corren; // texto que se recorre: cuándo empezó y el último cuadro en que se vio
    void zona(R r, std::function<void()> f) { m_zonas.push_back({r, std::move(f)}); }
};

std::string textoHoras(std::uint64_t segundos); // "42 h jugadas"

// Para ordenar por nombre: sin mayúsculas, acentos ni signos al inicio; la ñ va después de la n.
std::string claveOrden(const std::string& s);

// Parte un texto en líneas que caben en `w` (la última se corta con puntos).
std::vector<std::string> renglones(Lienzo& l, const std::string& s, Fuente f, float w, int max);
std::string recorta(Lienzo& l, const std::string& s, Fuente f, float w);

// Las notas de una versión (Markdown de GitHub) en filas: los títulos, como grupo; lo demás, en párrafos.
std::vector<Fila> filasNotas(const std::string& md);

// Dos luces suaves arriba, una con el tono y otra casi neutra, que caen a negro: el fondo de Sistema, homebrew y los juegos sin fondo propio (RGBA, w*h*4).
// (pantalla: el fondo entero, que lleva un velo encima y necesita más luz)
std::vector<std::uint8_t> luces(int w, int h, float tono, float sat, bool pantalla = false);
inline constexpr float kTonoNoua = 0, kSatNoua = 0; // las luces de la pantalla de bloqueo: en grises
void tonoDeApp(const C* suyo, std::uint64_t id, float& tono, float& sat); // suyo: el color de su icono, o nullptr si no tiene

} // namespace noua

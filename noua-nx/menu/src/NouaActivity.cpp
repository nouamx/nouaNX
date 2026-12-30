// nouaNX: la pantalla en el Switch (ver NouaActivity.hpp).
#include "Arranque.hpp"
#include "DebugLog.hpp"
#include "Carpetas.hpp"
#include "Idioma.hpp"
#include "NouaActivity.hpp"
#include "Recorte.hpp"

#include <malloc.h>
#include <nxui/Application.hpp>
#include <nxui/core/GpuDevice.hpp>
#include <nxui/core/ThreadPool.hpp>
#include <nxui/third_party/stb/stb_image.h>
#include <nxui/widgets/Widget.hpp>
#include <nlohmann/json.hpp>
#include <switch.h>
#include <sys/statvfs.h>
#include <comun/activar.hpp>
#include <comun/ns_ext.hpp>
#include "BluetoothManager.hpp"
#include "ordenes.hpp"
#include <comun/ota_instalar.hpp>
#include <comun/recovery.hpp>
#include <comun/version.hpp>
#include <comun/smi_protocol.hpp>
#include <comun/time_budget.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

extern "C" size_t g_nouaHeap; // lo que se le dio al menú (main.cpp)

namespace noua {

using bib::Game;
using bib::idText;
using nxui::Color;

namespace {
constexpr const char* kClaveFalta = "Pon imágenes en la carpeta noua_nx/imagenes o tu clave de SteamGridDB en Ajustes";

template <class T> bool listo(std::future<T>& f) { return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
void aparte() { // este hilo no estorba al de la pantalla
    nxui::moveToWorkerCores();
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3B);
}
AccountUid uidNx(const bib::AccountUidLike& u) { AccountUid r{}; r.uid[0] = u.uid[0]; r.uid[1] = u.uid[1]; return r; }
std::string uidTexto(const bib::AccountUidLike& u) {
    char b[40];
    std::snprintf(b, sizeof b, "%016llX%016llX", static_cast<unsigned long long>(u.uid[0]), static_cast<unsigned long long>(u.uid[1]));
    return b;
}
bool abrirImagen(const std::vector<std::uint8_t>& d, std::vector<std::uint8_t>& px, int& w, int& h, int maxW, bool propia = false) {
    if (d.empty()) return false;
    unsigned char* p = bib::decodePicture(d.data(), static_cast<int>(d.size()), w, h, propia);
    if (!p) return false;
    px.assign(p, p + static_cast<std::size_t>(w) * h * 4);
    stbi_image_free(p);
    bib::scaleDown(px, w, h, maxW);
    return true;
}
// Las capturas que están en la memoria de la consola; las de la microSD están en Nintendo/Album.
constexpr const char* kAlbumSd = "sdmc:/Nintendo/Album";
constexpr const char* kAlbumNand = "albumnand:/";
std::mutex g_albumMu;
bool g_albumHay = false;
bool montarAlbum() {
    std::lock_guard<std::mutex> lk(g_albumMu);
    if (g_albumHay) return true;
    FsFileSystem fs{};
    if (R_FAILED(fsOpenImageDirectoryFileSystem(&fs, FsImageDirectoryId_Nand))) return false;
    if (fsdevMountDevice("albumnand", fs) < 0) return false; // (si falla, él mismo lo cierra)
    return g_albumHay = true;
}
void soltarAlbum() {
    std::lock_guard<std::mutex> lk(g_albumMu);
    if (g_albumHay) fsdevUnmountDevice("albumnand");
    g_albumHay = false;
}
const std::string kSonidos = noua::carpetas::kSonidos; // cada carpeta de aquí es un paquete
struct Suena { const char *id, *archivo, *nombre; };
constexpr Suena kAcciones[] = {{"navigation", "moverse", "Moverse"}, {"tab_transition", "pestana", "Cambiar de pestaña"}, {"activation", "elegir", "Elegir"}, {"confirm", "confirmar", "Confirmar o desbloquear"},
    {"show_modal", "abrir", "Abrir un panel"}, {"hide_modal", "cerrar", "Cerrar un panel"}, {"launch_game", "juego", "Abrir un juego"}, {"toggle_on", "encender", "Encender"}, {"toggle_off", "apagar", "Apagar"}};
constexpr const char* kWallpapers = noua::carpetas::kWallpapers; // aquí pone cada quien sus imágenes
// Cómo venía girada la foto del teléfono (EXIF): 1 derecha, 3 de cabeza, 6 y 8 de lado.
int giroExif(const std::vector<std::uint8_t>& d) {
    std::size_t i = 2;
    if (d.size() < 4 || d[0] != 0xFF || d[1] != 0xD8) return 1;
    while (i + 4 <= d.size() && d[i] == 0xFF && d[i + 1] != 0xDA) {
        const std::size_t n = d[i + 2] << 8 | d[i + 3], b = i + 10, fin = std::min(d.size(), i + 2 + n);
        if (n < 2) return 1;
        if (d[i + 1] != 0xE1 || b + 8 > fin || std::memcmp(&d[i + 4], "Exif", 4) != 0) { i += 2 + n; continue; }
        const bool le = d[b] == 'I';
        auto v = [&](std::size_t p, int k) { std::uint32_t x = 0; if (p + k <= fin) for (int q = 0; q < k; ++q) x |= std::uint32_t(d[p + q]) << 8 * (le ? q : k - 1 - q); return x; };
        const std::size_t t = b + v(b + 4, 4);
        for (std::size_t k = 0, c = t < fin ? v(t, 2) : 0; k < c && t + 2 + k * 12 + 12 <= fin; ++k)
            if (v(t + 2 + k * 12, 2) == 0x0112) return static_cast<int>(v(t + 2 + k * 12 + 8, 2));
        return 1;
    }
    return 1;
}
// Una foto derecha (las del teléfono dicen en su EXIF de qué lado va) y no más ancha que maxW.
bool abrirDerecha(const std::vector<std::uint8_t>& d, std::vector<std::uint8_t>& px, int& w, int& h, int maxW);
// Además, recortada al centro a 16:9.
bool abrirFoto(const std::string& ruta, std::vector<std::uint8_t>& px, int& w, int& h, int maxW) {
    if (ruta.rfind(kAlbumNand, 0) == 0 && !montarAlbum()) return false;
    std::error_code ec;
    const auto tam = std::filesystem::file_size(ruta, ec);
    if (ec || tam == 0 || tam > (32u << 20)) return false;
    std::vector<std::uint8_t> d(tam);
    std::ifstream in(ruta, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(d.data()), static_cast<std::streamsize>(tam))) return false;
    if (!abrirDerecha(d, px, w, h, maxW)) return false;
    const int cw = std::min(w, std::max(1, h * 16 / 9)), cH = std::min(h, std::max(1, w * 9 / 16)), x0 = (w - cw) / 2, y0 = (h - cH) / 2;
    if (cw != w || cH != h) {
        std::vector<std::uint8_t> g(static_cast<std::size_t>(cw) * cH * 4);
        for (int y = 0; y < cH; ++y) std::memcpy(&g[static_cast<std::size_t>(y) * cw * 4], &px[(static_cast<std::size_t>(y + y0) * w + x0) * 4], static_cast<std::size_t>(cw) * 4);
        px = std::move(g); w = cw; h = cH;
    }
    for (std::size_t i = 3; i < px.size(); i += 4) px[i] = 255;
    return true;
}
bool abrirDerecha(const std::vector<std::uint8_t>& d, std::vector<std::uint8_t>& px, int& w, int& h, int maxW) {
    const int giro = giroExif(d);
    const bool lado = giro == 6 || giro == 8;
    int ancho = 0, alto = 0, ch = 0;
    if (!stbi_info_from_memory(d.data(), static_cast<int>(d.size()), &ancho, &alto, &ch) || ancho < 1 || alto < 1) return false;
    // de lado, lo que será el ancho es ahora el alto
    const int tope = lado ? std::max(1, static_cast<int>(static_cast<long long>(maxW) * ancho / alto)) : maxW;
    if (!abrirImagen(d, px, w, h, tope, true)) return false;
    if (giro == 3 || lado) {
        std::vector<std::uint8_t> g(px.size());
        const int W2 = lado ? h : w, H2 = lado ? w : h;
        for (int y = 0; y < H2; ++y)
            for (int x = 0; x < W2; ++x) {
                const int sx = giro == 3 ? w - 1 - x : giro == 6 ? y : w - 1 - y, sy = giro == 3 ? h - 1 - y : giro == 6 ? h - 1 - x : x;
                std::memcpy(&g[(static_cast<std::size_t>(y) * W2 + x) * 4], &px[(static_cast<std::size_t>(sy) * w + sx) * 4], 4);
            }
        px = std::move(g); w = W2; h = H2;
    }
    return true;
}
// Lo que ocupa un juego en la consola [0] y en la microSD [1]: el juego, su actualización y sus extras.
void ocupado(std::uint64_t id, std::uint64_t (&b)[2]) {
    struct Parte { std::uint8_t donde; std::uint64_t juego, parche, extras; };
    static_assert(sizeof(Parte) * 4 == sizeof(NsApplicationOccupiedSize));
    b[0] = b[1] = 0;
    NsApplicationOccupiedSize o{};
    if (R_FAILED(nsCalculateApplicationOccupiedSize(id, &o))) return;
    Parte p[4];
    std::memcpy(p, &o, sizeof p);
    for (const Parte& q : p)
        if (const int d = q.donde == NcmStorageId_BuiltInUser ? 0 : q.donde == NcmStorageId_SdCard ? 1 : -1; d >= 0)
            for (const std::uint64_t v : {q.juego, q.parche, q.extras}) if (v < (1ull << 40)) b[d] += v;
}
std::string tamano(std::uint64_t b) {
    char t[24];
    const double mb = b / 1048576.0;
    if (mb >= 1024) std::snprintf(t, sizeof t, "%.1f GB", mb / 1024);
    else std::snprintf(t, sizeof t, mb >= 10 ? "%.0f MB" : "%.1f MB", mb);
    return t;
}
class Pintor final : public nxui::Widget {
public:
    explicit Pintor(std::function<void(nxui::Renderer&)> f) : m_f(std::move(f)) { setRect({0.f, 0.f, 1280.f, 720.f}); }
protected:
    void onRender(nxui::Renderer& r) override { m_f(r); }
private:
    std::function<void(nxui::Renderer&)> m_f;
};

constexpr const char* kHbmenu = "sdmc:/hbmenu.nro";
struct Sis { const char* accion; const char* nombre; const char* sub; float tono, sat; };

constexpr Sis kSis[] = {
    {"album", "Álbum", "Capturas y videos", .57f, .58f},
    {"ajustes", "Ajustes", "Configuración de la consola", .61f, .2f},
    {"usuarios", "Usuarios", "Perfiles y amigos", .41f, .55f},
    {"controles", "Controles", "Emparejar y ordenar", .97f, .6f},
    {"mii", "Editor de Mii", "Crea y cambia tus Mii", .72f, .58f},
};
} // namespace

// ---------------------------------------------------------------- el lienzo

class LienzoNx final : public Lienzo {
public:
    bool cargar(nxui::GpuDevice& g, nxui::Renderer& r) {
        m_g = &g;
        const std::string d = std::string(bib::kAssets) + "fonts/Inter-";
        const std::pair<int, const char*> f[kFuentes] = {{192, "600"}, {40, "600"}, {33, "700"}, {30, "600"}, {24, "700"}, {21, "700"}, {20, "700"}, {20, "600"}, {18, "600"}, {16, "500"}, {14, "700"}};
        for (int i = 0; i < kFuentes; ++i)
            if (!m_f[i].load(g, r, d + f[i].second + ".ttf", f[i].first)) return false;
        return true;
    }
    void en(nxui::Renderer& r) { m_r = &r; }
    void cuidar() { // los textos que ya no se ven dejan su memoria
        for (auto& f : m_f)
            if (f.maintenanceRequested()) f.trimCache();
    }

    void fondo(Tex a, Tex b, float mezcla, float par, float velo) override {
        m_r->drawGradientRect({0, 0, 1280, 720}, Color(.13f, .17f, .27f), Color(.05f, .07f, .12f));
        auto uno = [&](Tex t, float al) {
            const auto* x = static_cast<const nxui::Texture*>(t);
            if (!x || !x->valid() || al <= 0) return;
            nxui::Rect s = cubre(*x, 1280.f / 720.f);
            s.x += s.width * (.03f + par); s.y += s.height * .03f; s.width *= .94f; s.height *= .94f;
            m_r->drawTextureSub(x, s, {0, 0, 1280, 720}, Color(1, 1, 1, al));
        };
        if (mezcla < 1) uno(a, 1);
        uno(b, a ? mezcla : 1);
        m_r->drawGradientRect({0, 0, 1280, 720}, Color(0, 0, 0, velo), Color(0, 0, 0, velo));
        m_r->drawGradientRect({0, 0, 1280, 200}, Color(0, 0, 0, .34f), Color(0, 0, 0, 0));
        m_r->drawGradientRect({0, 504, 1280, 216}, Color(0, 0, 0, 0), Color(0, 0, 0, .42f));
    }
    void capturar(const R* z) override {
        const nxui::Rect q = z ? nx(*z) : nxui::Rect{};
        m_r->captureGlass(z ? &q : nullptr);
    }
    void capa(int n) override { m_r->setGlassLayer(n); }
    void cristal(R r, float rad, float ti, float lu, float al, float bl, float cla, C t, C t2, float liso) override { m_r->drawNouaGlass(nx(r), rad, ti, lu, al, bl, cla, nx(t), nx(t2), liso); }
    void lente(R r, float rad, float zoom, float dobla, float a) override { m_r->drawNouaLens(nx(r), rad, zoom, dobla, a); }
    void recorte(const R* r) override { if (r) m_r->pushClipRect(nx(*r)); else m_r->popClipRect(); }
    void imagen(Tex t, R r, float rad, float a) override {
        const auto* x = static_cast<const nxui::Texture*>(t);
        if (x && x->valid() && r.w > 1 && r.h > 1) m_r->drawTextureSubRounded(x, cubre(*x, r.w / r.h), nx(r), rad, Color(1, 1, 1, a));
    }
    void caja(R r, C c, float rad) override { m_r->drawRoundedRect(nx(r), nx(c), rad); }
    void contorno(R r, C c, float rad, float g) override { m_r->drawRoundedRectOutline(nx(r), nx(c), rad, g); }
    void texto(const std::string& s0, float x, float cy, Fuente f, C c) override {
        if (s0.empty() || c.a <= .004f) return;
        const std::string& s = noua::idioma::ver(s0);
        nxui::GpuDevice::EssentialScope siempre;
        m_f[f].draw(*m_r, s, {std::round(x * 2) / 2, std::round((cy - m_f[f].measure(s).y / 2) * 2) / 2}, nx(c));
    }
    float ancho(const std::string& s, Fuente f) override { return s.empty() ? 0 : m_f[f].measure(noua::idioma::ver(s)).x; }
    void icono(const char* n, float cx, float cy, float t, C c) override {
        auto [it, nuevo] = m_ic.try_emplace(n);
        if (nuevo) {
            nxui::GpuDevice::EssentialScope siempre;
            auto x = std::make_unique<nxui::Texture>();
            if (x->loadFromFile(*m_g, *m_r, std::string(bib::kAssets) + "icons/" + n + ".png", 128)) it->second = std::move(x);
        }
        if (it->second) m_r->drawTexture(it->second.get(), {cx - t / 2, cy - t / 2, t, t}, nx(c));
    }

private:
    static nxui::Rect nx(R r) { return {r.x, r.y, r.w, r.h}; }
    static Color nx(C c) { return {c.r, c.g, c.b, c.a}; }
    static nxui::Rect cubre(const nxui::Texture& t, float ra) {
        const float w = static_cast<float>(t.width()), h = static_cast<float>(t.height());
        if (w / h > ra) return {(w - h * ra) / 2, 0, h * ra, h};
        return {0, (h - w / ra) / 2, w, w / ra};
    }
    nxui::GpuDevice* m_g = nullptr;
    nxui::Renderer* m_r = nullptr;
    nxui::Font m_f[kFuentes];
    std::map<std::string, std::unique_ptr<nxui::Texture>> m_ic;
};

// ---------------------------------------------------------------- arranque y cierre

NouaActivity::NouaActivity(std::uint64_t s, bool a, bool arranque) : m_susp(s), m_corre(a), m_arranque(arranque) {}
NouaActivity::~NouaActivity() = default;

bool NouaActivity::onCreate() {
    auto& gpu = app().gpu();
    auto& ren = app().renderer();
    ren.setBoxWireframeEnabled(false);
    pdmqryInitialize();
    nifmInitialize(NifmServiceType_User);
    m_audctl = R_SUCCEEDED(audctlInitialize()); // los demás audctlInitialize solo cuentan: ya no abren el servicio
    m_lanzador.init({[this] { m_audio.play("hide_modal"); }, [this] { app().requestExit(); },
                     [this] { m_aj.guardar(); bib::flushWrites(); return R_SUCCEEDED(fsdevCommitDevice("sdmc")); }});
    m_lanzador.setStartupStatus(m_susp, m_corre);
    u64 total = 0;
    svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    nxui::GpuDevice::setImageBudget(std::clamp<u64>(total / 4, 64ull << 20, 160ull << 20));
    bib::startStep("nouaNX: arranca");
    marca("pantalla");
    std::error_code ec;
    if (!bib::g_minimo) noua::carpetas::preparar(); // todo lo tuyo, en sdmc:/noua_nx (y lo de antes se muda ahí)
    m_aj.soloLectura = bib::g_minimo;
    if (!bib::g_minimo) {
        m_aj.cargar();
        if (const std::string f = noua::carpetas::rutaNueva(m_aj.foto); f != m_aj.foto) { m_aj.foto = f; m_aj.guardar(); }
        m_pruebas = std::filesystem::exists(std::string(bib::kAssets) + "pruebas.txt", ec);
        ponerIdioma();
        noua::carpetas::guia(noua::idioma::codigo());
        quitarFondoViejo();
    } else ponerIdioma(); // modo mínimo: el de la consola
    marca("ajustes");
    m_24 = m_aj.reloj24;
    m_clave = m_aj.clave;
    ponerQuietud();
    m_ui.ampm = m_aj.ampm;
    m_ui.tocaDesbloquea = m_aj.tocarDesbloquea; m_ui.fechaBloqueo = m_aj.fechaBloqueo; m_ui.frase = m_aj.fraseBloqueo;
    m_ui.verticales = m_aj.vistaInicio == 1;
    ponPestanas(true);
    m_ui.verTiempo = m_aj.verTiempo;
    ponerDatos();

    if (!bib::g_safeStart && R_SUCCEEDED(plInitialize(PlServiceType_User)))
        for (PlSharedFontType t : {PlSharedFontType_Standard, PlSharedFontType_ChineseSimplified, PlSharedFontType_ChineseTraditional,
                                   PlSharedFontType_KO, PlSharedFontType_NintendoExt}) {
            PlFontData f{};
            if (R_SUCCEEDED(plGetSharedFontByType(&f, t))) nxui::Font::addFallback(f.address, f.size);
        }
    m_lienzo = std::make_unique<LienzoNx>();
    if (!m_lienzo->cargar(gpu, ren)) { bib::startStep("nouaNX: falta una tipografía"); return false; }
    marca("letras");

    for (const Sis& s : kSis) {
        Game g;
        g.action = s.accion;
        g.name = s.nombre;
        g.author = s.sub;
        g.id = 0xFE00000000000000ULL | (std::hash<std::string>{}(g.action) & 0x0000FFFFFFFFFFFFULL);
        m_sis.push_back(std::move(g));
    }

    // Quién juega: el elegido la última vez, o el último que abrió algo, o el primero.
    if (m_aj.uid.size() == 32) {
        m_uid.uid[0] = std::strtoull(m_aj.uid.substr(0, 16).c_str(), nullptr, 16);
        m_uid.uid[1] = std::strtoull(m_aj.uid.substr(16).c_str(), nullptr, 16);
    }
    AccountUid ids[8]{}, ultimo{};
    s32 n = 0;
    accountListAllUsers(ids, 8, &n);
    auto existe = [&](const AccountUid& u) { for (s32 i = 0; i < n; ++i) if (ids[i].uid[0] == u.uid[0] && ids[i].uid[1] == u.uid[1]) return accountUidIsValid(&u); return false; };
    if (!existe(uidNx(m_uid))) {
        if (R_SUCCEEDED(accountGetLastOpenedUser(&ultimo)) && existe(ultimo)) { m_uid.uid[0] = ultimo.uid[0]; m_uid.uid[1] = ultimo.uid[1]; }
        else if (n > 0) { m_uid.uid[0] = ids[0].uid[0]; m_uid.uid[1] = ids[0].uid[1]; }
        m_aj.usuario.clear();
    }

    const bool habia = !bib::g_minimo && bib::loadLists(m_juegos, m_apps);
    publicar();
    marca("listas");
    if (!m_susp && !m_corre) { m_aj.hbRuta.clear(); m_aj.hbPrestado.clear(); }
    if (!m_arranque) { // de vuelta de un juego: en su tarjeta
        const std::uint64_t ab = abierto();
        m_volverA = ab ? ab : std::strtoull(m_aj.ultimo.c_str(), nullptr, 16);
        if (m_volverA && !m_aj.enColeccion.empty() && coleccion(m_aj.enColeccion) && !m_aj.sinPestana.contains(noua::kColecciones)) { // se abrió desde una colección
            m_ui.coleccion = m_aj.enColeccion;
            publicar();
            m_ui.elegir(m_volverA, noua::kColecciones);
        }
        if (m_volverA) ab ? m_ui.volverDeJuego(m_volverA) : m_ui.elegir(m_volverA);
    }
    const long long ahora = static_cast<long long>(std::time(nullptr));
    m_listasEn = !habia ? 0.f : 4.f;
    m_listasOtra = !habia || m_arranque || comun::ota::leer("sdmc:").fase == "instalada" || ahora - m_aj.listas > 1800 || ahora < m_aj.listas;

    u64 px = 0;
    TimeCalendarTime ct{};
    TimeCalendarAdditionalInfo ci{};
    if (R_SUCCEEDED(timeGetCurrentTime(TimeType_Default, &px)) && R_SUCCEEDED(timeToCalendarTimeWithMyRule(px, &ct, &ci))) m_hora = ct.hour;
    ponerTema();
    m_ui.tema(m_aj.color(m_hora), colorPropio(), true);
    verFondo();
    if (m_despierta || (m_arranque && m_aj.bloqueo)) m_ui.bloquear();
    if (m_despierta) m_ui.encender();
    if (const auto e = comun::ota::leer("sdmc:"); e.fase == "lista") { m_ota = Ota::Lista; m_otaV.nombre = e.version; m_otaRapida = !comun::ota::tocaServicio("sdmc:"); }

    m_pintor = std::make_shared<Pintor>([this](nxui::Renderer& r) { dibujar(r); });
    rootBox().addChild(m_pintor);
    for (int i = 0; i < 4; ++i) m_hilos.emplace_back([this, i] { obrero(i); });
    if (m_despierta) m_seVe = true;
    m_hilos.emplace_back([this] { estadoHilo(); });
    m_creada = true;
    marca("listo");
    bib::startStep("nouaNX: lista");
    return true;
}

void NouaActivity::onDestroy() {
    m_luz.poner(noua::Luz::Apagada); // la luz solo se ve en el inicio y el bloqueo: nunca en un juego ni en un homebrew
    bib::g_cutDownloads = true;
    m_otaCorta = m_fotosCorta = m_almCorta = true;
    m_tel.cerrar();
    if (m_gal.b) m_gal.b->corta = true;
    {
        std::lock_guard<std::mutex> lk(m_mu);
        m_fin = true;
        m_pedidos.limpia();
    }
    m_cv.notify_all();
    for (auto& h : m_hilos)
        if (h.joinable()) h.join();
    auto espera = [](auto& f) { if (f.valid()) f.wait(); };
    espera(m_recJob); espera(m_corteJob); espera(m_almJob); for (auto& f : m_telJobs) espera(f);
    espera(m_listasJob); espera(m_tiemposJob); espera(m_usuariosJob); espera(m_rapidoJob); espera(m_borraJob); for (auto& f : m_galJobs) espera(f); espera(m_guarda); espera(m_otaJob); espera(m_otaLimpia);
    if (m_bt) bluetooth::Finalize();
    bib::g_cutDownloads = false; // (puede seguir otra pantalla en este proceso)
    app().gpu().waitIdle();
    std::error_code ec;
    if (!m_marcado) std::filesystem::remove(bib::kMenuArrancando, ec);
    ordenes::menuClosing();
    if (m_fotosJob.valid()) m_fotosJob.wait();
    if (m_fotoJob.valid()) m_fotoJob.wait();
    nifmExit();
    if (m_audctl) audctlExit();
    pdmqryExit();
    if (m_red) bib::stopNetwork();
    if (m_creada) {
        const auto c = canciones();
        const int p = m_audio.pista();
        m_aj.musicaPista = p >= 0 && p < static_cast<int>(c.size()) ? c[p] : std::string();
        m_aj.musicaSeg = m_audio.segundos();
        m_aj.musicaPausa = m_audio.enPausa();
        m_aj.guardar();
    }
    bib::flushWrites();
    m_audio.stop();
    soltarAlbum();
}

bool NouaActivity::wantsFullRate() const { return m_t < 2 || m_dormirEn > 0 || m_ui.animando(); }

void NouaActivity::onAfterPresent(nxui::Renderer&) {}

// ---------------------------------------------------------------- hilos

void NouaActivity::obrero(int i) {
    aparte();
    // 0 y 1: lo que está en la microSD. 2 y 3: lo que se baja; si un servidor no contesta, solo esperan estos.
    bib::redHilo().fondo = i >= 2;
    if (i == 2) { m_red = !bib::g_safeStart && bib::startNetwork(); m_redLista = true; }
    if (i == 3) while (!m_redLista && !m_fin) svcSleepThread(5'000'000ULL);
    for (;;) {
        Pedido p;
        {
            std::unique_lock<std::mutex> lk(m_mu);
            m_cv.wait(lk, [this, i] { return m_fin || (m_pedidos.hay(i) && !m_dormida && m_llegadas.size() < 6); });
            if (m_fin) break;
            p = m_pedidos.saca(i, [](const Pedido& k) { return k.que == Icono; });
        }
        Llegada l;
        l.id = p.g.id; l.que = p.que; l.gen = p.gen;
        auto& red = bib::redHilo();
        red.local = !p.red;
        red.pidio = red.fallo = false;
        try { hacer(p, l); } catch (const std::exception&) { l.px.clear(); }
        l.parcial = red.local && red.pidio;
        l.fallo = p.red && red.fallo;
        if (l.que == Icono && l.px.size() >= static_cast<std::size_t>(l.w) * l.h * 4 && l.w > 0) l.hayColor = coloresDe(l.px.data(), l.w, l.h, l.color);
        std::lock_guard<std::mutex> lk(m_mu);
        if (m_fin) break;
        if (l.parcial) { // se muestra lo que haya y se manda a buscar
            p.red = true;
            m_pedidos.pon(std::move(p), true);
            m_cv.notify_all();
        }
        m_llegadas.push_back(std::move(l));
    }
    bib::threadDone();
}

void NouaActivity::hacer(const Pedido& p, Llegada& l) {
    const Game mira = bib::forLookup(p.g);
    if (p.que == Datos) {
        l.ficha.version = p.g.version;
        if (!p.g.path.empty()) {
            std::error_code ec;
            const auto b = std::filesystem::file_size(p.g.path, ec);
            if (!ec) l.ficha.tam = tamano(b);
            l.ficha.lugar = "microSD";
            return;
        }
        std::uint64_t b[2];
        ocupado(p.g.id, b);
        if (b[0] + b[1]) l.ficha.tam = tamano(b[0] + b[1]);
        NsApplicationContentMetaStatus st[32]{};
        s32 n = 0;
        bool c = false, sd = false, ca = false;
        if (R_SUCCEEDED(nsListApplicationContentMetaStatus(p.g.id, 0, st, 32, &n)))
            for (s32 k = 0; k < std::min(n, 32); ++k) {
                c |= st[k].storageID == NcmStorageId_BuiltInUser;
                sd |= st[k].storageID == NcmStorageId_SdCard;
                ca |= st[k].storageID == NcmStorageId_GameCard;
            }
        l.ficha.lugar = c && sd ? "Ambas" : c ? "Consola" : sd ? "microSD" : ca ? "Cartucho" : "";
        return;
    }
    { // la puesta a mano en noua_nx/imagenes va antes que todo
        const char* c = p.que == Icono ? noua::carpetas::kMiniaturas : p.que == Alta ? noua::carpetas::kPortadas : noua::carpetas::kFondos;
        std::string f = noua::carpetas::manual(c, p.g.id, p.g.name, p.g.path);
        if (f.empty() && !p.g.original.empty()) f = noua::carpetas::manual(c, p.g.id, p.g.original, {});
        if (!f.empty()) {
            std::ifstream in(f, std::ios::binary);
            const std::vector<std::uint8_t> d{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
            if (abrirImagen(d, l.px, l.w, l.h, p.que == Icono ? 300 : p.que == Alta ? 500 : 1280, true)) return;
        }
    }
    if (!p.accion.empty()) {
        for (const Sis& s : kSis) {
            if (p.accion != s.accion) continue;
            l.w = p.que == Paisaje ? 640 : 288;
            l.h = p.que == Paisaje ? 360 : 288;
            l.px = noua::luces(l.w, l.h, s.tono, s.sat, p.que == Paisaje);
        }
        return;
    }
    const std::string guardada = p.que == Icono || bib::redHilo().original ? std::string() : bib::shownPath(p.g.id, std::string(p.que == Alta ? "noua-a" : "noua-f") + (m_clave.empty() ? "" : "k"));
    bib::ArtKind k = bib::ArtKind::Icon;
    if (!guardada.empty() && bib::readShown(guardada, l.px, l.w, l.h, k)) return;
    const auto& red = bib::redHilo();
    const bool nada = !guardada.empty() && bib::sinImagen(guardada); // ya se buscó y no hay
    auto noHubo = [&] { if (p.red && !red.fallo && !bib::g_cutDownloads) bib::anotaSinImagen(guardada); };
    auto icono = [&](int w) { return abrirImagen(bib::gameIcon(p.g), l.px, l.w, l.h, w); };
    if (p.que == Icono) {
        if (p.propia) {
            const auto d = bib::thumbArt(p.g);
            if (!d.empty() && abrirImagen(d, l.px, l.w, l.h, 300)) return;
        }
        icono(288);
        return;
    }
    if (p.que == Alta) {
        if (!nada && (!p.g.homebrew || p.propia)) {
            k = bib::ArtKind::Grid; // (la elegida a mano no dice qué es)
            const auto d = bib::cardArt(mira, m_clave, true, k);
            if (red.local && red.pidio) return; // falta buscarla
            if ((k == bib::ArtKind::Grid || k == bib::ArtKind::Box) && abrirImagen(d, l.px, l.w, l.h, 500)) {
                if (!guardada.empty()) bib::writeShown(guardada, l.px, l.w, l.h, k);
                return;
            }
            noHubo();
        }
        l.px.clear(); // no hay: se queda el icono recortado
        return;
    }
    const auto d = nada ? std::vector<std::uint8_t>{} : bib::backgroundArt(mira, m_clave, k);
    if (!(red.local && red.pidio) && k != bib::ArtKind::Icon && k != bib::ArtKind::Box && abrirImagen(d, l.px, l.w, l.h, 1280) && l.w > l.h) {
        if (!guardada.empty()) bib::writeShown(guardada, l.px, l.w, l.h, k);
        return;
    }
    if (!nada) noHubo();
    l.px.clear();
    const bool hay = icono(288) && coloresDe(l.px.data(), l.w, l.h, l.color); // una luz con el color de su icono
    float tono, sat;
    noua::tonoDeApp(hay ? l.color : nullptr, p.g.id, tono, sat);
    l.w = 640; l.h = 360;
    l.px = noua::luces(l.w, l.h, tono, sat, true);
}

namespace { // español, inglés y portugués
constexpr const char* dias[3][7] = {{"domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado"},
                                       {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
                                       {"domingo", "segunda-feira", "terça-feira", "quarta-feira", "quinta-feira", "sexta-feira", "sábado"}};
constexpr const char* meses[3][12] = {{"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre", "octubre", "noviembre", "diciembre"},
                                         {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"},
                                         {"janeiro", "fevereiro", "março", "abril", "maio", "junho", "julho", "agosto", "setembro", "outubro", "novembro", "dezembro"}};
constexpr const char* cortos[3][7] = {{"dom", "lun", "mar", "mié", "jue", "vie", "sáb"}, {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}, {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"}};
std::string leeGrados() { // la del procesador; vacío: no contestó
    if (hosversionBefore(10, 0, 0) || R_FAILED(tsInitialize())) return "";
    TsSession s{};
    float g = 0;
    bool bien = false;
    if (R_SUCCEEDED(tsOpenSession(&s, TsDeviceCode_LocationExternal))) {
        bien = R_SUCCEEDED(tsSessionGetTemperature(&s, &g)) && g > -20 && g < 130;
        tsSessionClose(&s);
    }
    tsExit();
    return bien ? std::to_string(std::lround(g)) + " °C" : "";
}
std::atomic<std::uint64_t> ramUsa{0}, ramTope{0};
std::string leeRam() { // la de toda la consola: la suma de lo que usan el sistema, los menús y los juegos
    if (R_FAILED(pmdmntInitialize())) return "";
    std::uint64_t suma = 0, tope = 0;
    bool bien = true;
    for (u32 g = 0; g < 3 && bien; ++g) {
        const struct { u32 grupo, recurso; } in = {g, LimitableResource_Memory};
        struct { s64 usa, tope; } out = {};
        bien = R_SUCCEEDED(serviceDispatchInOut(pmdmntGetServiceSession(), 65001, in, out)) && out.usa >= 0; // de Atmosphère: AtmosphereGetCurrentLimitInfo
        suma += static_cast<std::uint64_t>(out.usa);
        tope += static_cast<std::uint64_t>(std::max<s64>(0, out.tope));
    }
    pmdmntExit();
    ramUsa = bien ? suma : 0;
    ramTope = bien ? tope : 0;
    return bien && suma ? tamano(suma) : "";
}
std::string leeDato(int k, int fps, s64 inicio) { // vacío: no se sabe, y no sale en la cápsula
    switch (static_cast<Dato::Clase>(k)) {
        case Dato::Temperatura: return leeGrados();
        case Dato::MicroSD: {
            struct statvfs v{};
            return statvfs("sdmc:/", &v) == 0 ? tamano(static_cast<std::uint64_t>(v.f_bavail) * v.f_frsize) : "";
        }
        case Dato::Consola: {
            s64 total = 0, libre = 0;
            if (R_FAILED(nsGetFreeSpaceSize(NcmStorageId_BuiltInUser, &libre)) && R_FAILED(nsGetStorageSize(NcmStorageId_BuiltInUser, &total, &libre))) return "";
            return tamano(static_cast<std::uint64_t>(std::max<s64>(0, libre)));
        }
        case Dato::Ram: return leeRam();
        case Dato::RamNoua: return std::to_string(static_cast<size_t>(mallinfo().uordblks) >> 20) + " MB"; // la misma de Acerca de
        case Dato::Fps: return fps > 0 ? std::to_string(fps) : "";
        case Dato::Encendida: {
            const s64 ya = inicio < 0 ? -1 : comun::timebudget::steadySeconds(), encendida = ya - inicio;
            if (ya < 0 || encendida < 0) return "";
            const long m = static_cast<long>(encendida / 60), h = m / 60;
            return h >= 24 ? std::to_string(h / 24) + " d " + std::to_string(h % 24) + " h" : h ? std::to_string(h) + " h " + std::to_string(m % 60) + " min" : std::to_string(m) + " min";
        }
        case Dato::Ip: {
            u32 ip = 0;
            if (R_FAILED(nifmGetCurrentIpAddress(&ip)) || !ip) return "";
            char b[20];
            std::snprintf(b, sizeof b, "%u.%u.%u.%u", ip & 255, ip >> 8 & 255, ip >> 16 & 255, ip >> 24);
            return b;
        }
        default: return "";
    }
}
} // namespace
void NouaActivity::estadoHilo() {
    aparte();
    std::string dato[Dato::kClases];
    std::uint32_t antes = 0;
    int vuelta = 0;
    s64 inicio = -1; // cuándo se encendió, en el reloj que nadie puede mover y que también cuenta mientras duerme
    while (!m_fin) {
        m_desperto = false;
        if (!m_dormida) {
            Estado e;
            TimeCalendarTime t{};
            TimeCalendarAdditionalInfo in{};
            u64 px = 0;
            char b[64];
            if (R_SUCCEEDED(timeGetCurrentTime(TimeType_Default, &px)) && R_SUCCEEDED(timeToCalendarTimeWithMyRule(px, &t, &in))) {
                if (m_24) std::snprintf(b, sizeof b, "%02d:%02d", t.hour, t.minute);
                else std::snprintf(b, sizeof b, "%d:%02d %s", (t.hour + 11) % 12 + 1, t.minute, m_lengua == 0 ? (t.hour < 12 ? "a.m." : "p.m.") : (t.hour < 12 ? "AM" : "PM"));
                e.hora = b;
                m_hora = t.hour;
                m_dia = t.year * 10000 + t.month * 100 + t.day;
                if (in.wday < 7 && t.month >= 1 && t.month <= 12) {
                    const int g = m_lengua;
                    if (g == 1) std::snprintf(b, sizeof b, "%s, %s %d", dias[g][in.wday], meses[g][t.month - 1], t.day);
                    else std::snprintf(b, sizeof b, "%s, %d de %s", dias[g][in.wday], t.day, meses[g][t.month - 1]);
                    e.fecha = b;
                    if (g == 1) std::snprintf(b, sizeof b, "%s, %s %d", cortos[g][in.wday], meses[g][t.month - 1], t.day);
                    else std::snprintf(b, sizeof b, "%s, %d de %s", cortos[g][in.wday], t.day, meses[g][t.month - 1]);
                    e.corta = b;
                }
            }
            u32 c = 0;
            if (R_SUCCEEDED(psmGetBatteryChargePercentage(&c))) { e.carga = static_cast<int>(c); e.bateria = std::to_string(c) + "%"; }
            PsmChargerType ch = PsmChargerType_Unconnected;
            e.cargando = R_SUCCEEDED(psmGetChargerType(&ch)) && ch != PsmChargerType_Unconnected;
            NifmInternetConnectionType ty{};
            u32 s = 0;
            NifmInternetConnectionStatus st{};
            e.wifi = R_SUCCEEDED(nifmGetInternetConnectionStatus(&ty, &s, &st)) && st == NifmInternetConnectionStatus_Connected;
            e.senal = ty == NifmInternetConnectionType_WiFi ? std::clamp(static_cast<int>(s), 1, 3) : 3;
            if (inicio < 0) // una vez, recién encendida: después de dormir, el contador del procesador ya no serviría
                if (const s64 fijo = comun::timebudget::steadySeconds(); fijo >= 0) inicio = fijo - static_cast<s64>(armTicksToNs(armGetSystemTick()) / 1'000'000'000ULL);
            const std::uint32_t capsula = m_datos;
            std::uint32_t quiere = m_datosW;
            for (std::uint32_t q = capsula; q; q >>= 4) if (q & 15) quiere |= 1u << ((q & 15) - 1);
            if (!quiere || !m_seVe || quiere != antes) vuelta = 0; // sin la cápsula, o con un juego al frente, no se lee nada
            antes = quiere;
            if (quiere && m_seVe) {
                for (int k = 0; k < Dato::kClases; ++k)
                    if (quiere >> k & 1 && vuelta % (k == Dato::MicroSD || k == Dato::Consola ? 30 : k == Dato::Fps ? 1 : 5) == 0) dato[k] = leeDato(k, m_fps, inicio);
                ++vuelta;
            }
            for (std::uint32_t q = capsula; q; q >>= 4)
                if (const int k = static_cast<int>(q & 15) - 1; k >= 0 && k < Dato::kClases && !dato[k].empty()) e.datos.push_back({static_cast<Dato::Clase>(k), dato[k]});
            for (int k = 0; k < Dato::kClases; ++k) e.lee[k] = dato[k];
            if (const double tope = static_cast<double>(ramTope); tope > 0) e.ram = std::clamp(static_cast<float>(static_cast<double>(ramUsa) / tope), 0.f, 1.f);
            std::lock_guard<std::mutex> lk(m_mu);
            m_estNuevo = std::move(e);
            m_estFresco = true;
        }
        bib::saveBrightness(false);
        for (int k = 0; k < 10 && !m_fin && !m_desperto; ++k) svcSleepThread(100'000'000ULL); // al despertar mira enseguida
    }
    bib::saveBrightness(true);
}

// ---------------------------------------------------------------- imágenes

const Game* NouaActivity::juego(std::uint64_t id) const {
    for (const auto* v : {&m_juegos, &m_apps, &m_sis})
        for (const Game& g : *v)
            if (g.id == id) return &g;
    return nullptr;
}
std::string NouaActivity::llave(const Game& g) const { return g.path.empty() ? idText(g.id) : g.path; }

NouaActivity::Imagen& NouaActivity::pedir(const Elem& e, Que q) {
    Imagen& im = m_arte[e.id].i[q];
    im.usada = m_t;
    if (!bib::g_minimo && (!im.t || im.parcial) && !im.pedida && im.fallos < 3 && m_t >= im.reintenta)
        if (const Game* g = juego(e.id)) {
            im.pedida = true;
            Pedido p{*g, q, (q == Icono ? m_aj.miniaturas : m_aj.caratulas).count(llave(*g)) > 0, im.gen, g->action, im.parcial && im.t != nullptr};
            {
                std::lock_guard<std::mutex> lk(m_mu);
                // Lo que se mira ahora va antes que lo que se pidió al pasar.
                if (q == Icono || (q == Alta && m_ui.verticales)) m_pedidos.pon(std::move(p), false); // (en la vista vertical se ven varias carátulas a la vez)
                else {
                    m_pedidos.quita([&](const Pedido& k) { return k.que == q && k.g.id != e.id; },
                                    [&](const Pedido& k) { m_arte[k.g.id].i[q].pedida = false; });
                    m_pedidos.pon(std::move(p), true);
                }
            }
            m_cv.notify_all();
        }
    return im;
}
Tex NouaActivity::cuadrada(const Elem& e) {
    const auto& im = pedir(e, Icono);
    if (const Tex t = previa(e, Arte::Miniatura)) return t;
    return im.t.get();
}
Tex NouaActivity::alta(const Elem& e) {
    const auto& im = pedir(e, Alta);
    if (const Tex t = previa(e, Arte::Caratula)) return t;
    return im.t ? im.t.get() : pedir(e, Icono).t.get();
}
Tex NouaActivity::soloAlta(const Elem& e) {
    const auto& im = pedir(e, Alta);
    if (const Tex t = previa(e, Arte::Caratula)) return t;
    return im.t.get();
}
Tex NouaActivity::paisaje(const Elem& e) {
    if (e.tipo == Tipo::Coleccion) { const auto& v = deColeccion(e); return v.empty() ? nullptr : paisaje(v[0]); } // la de su primer juego
    const auto& im = pedir(e, Paisaje);
    if (const Tex t = previa(e, Arte::Fondo)) return t;
    return im.t.get();
}
bool NouaActivity::colores(const Elem& e, C out[2]) {
    if (e.tipo == Tipo::Coleccion) { const auto& v = deColeccion(e); return !v.empty() && colores(v[0], out); }
    const auto i = m_arte.find(e.id);
    if (i == m_arte.end() || !i->second.hayColor) return false;
    out[0] = i->second.color[0]; out[1] = i->second.color[1];
    return true;
}
Ficha NouaActivity::ficha(const Elem& e) {
    Artes& a = m_arte[e.id];
    if (!a.fichaPedida)
        if (const Game* g = juego(e.id)) {
            a.fichaPedida = true;
            a.ficha.version = g->version;
            std::lock_guard<std::mutex> lk(m_mu);
            m_pedidos.pon({*g, Datos, false, 0, {}}, true);
            m_cv.notify_all();
        }
    return a.ficha;
}
Estado NouaActivity::estado() {
    Estado e = m_est;
    if (m_ota == Ota::Bajando) e.descarga = std::clamp(m_otaPor.load(), 0, 99) / 100.f;
    else if (m_ota == Ota::Lista) e.descarga = 1;
    e.nueva = m_ota == Ota::Hay;
    e.ahorro = m_aj.ahorro;
    return e;
}

std::vector<noua::Widget> NouaActivity::widgets() {
    using W = noua::Widget;
    std::vector<W> r;
    auto elem = [](const Game& g) { Elem e; e.id = g.id; e.nombre = g.name; e.segundos = g.playSeconds; return e; };
    auto sale = [this](const Game& g) { return !m_aj.ocultos.count(llave(g)); }; // lo que se ocultó tampoco se ve aquí
    auto disco = [this](int d) -> W::Renglon { // lo que queda libre, con la barra de lo ocupado
        const bool hay = m_alm.hay && m_alm.total[d] > 0;
        return {d ? "microSD" : "Consola", hay ? tamano(static_cast<std::uint64_t>(std::max<std::int64_t>(0, m_alm.libre[d]))) : m_alm.hay ? "—" : "…",
                hay ? std::clamp(1 - static_cast<float>(static_cast<double>(m_alm.libre[d]) / static_cast<double>(m_alm.total[d])), 0.f, 1.f) : -1.f, nullptr};
    };
    for (const int c : m_aj.widgets) {
        W w;
        w.clase = static_cast<W::Clase>(c);
        switch (w.clase) {
            case W::Calendario: {
                if (m_dia <= 0) continue; // todavía no se lee la hora
                const int a = m_dia / 10000, m = std::clamp(m_dia / 100 % 100, 1, 12), g = std::clamp<int>(m_lengua, 0, 2);
                auto cae = [a, m](int d) { static constexpr int k[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4}; const int y = a - (m < 3); return (y + y / 4 - y / 100 + y / 400 + k[m - 1] + d) % 7; }; // 0: domingo
                auto mayus = [](std::string s) { s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0]))); return s; };
                w.dia = m_dia % 100;
                w.primero = cae(1);
                w.dias = m == 2 ? 28 + ((a % 4 == 0 && a % 100 != 0) || a % 400 == 0) : m == 4 || m == 6 || m == 9 || m == 11 ? 30 : 31;
                w.titulo = mayus(meses[g][m - 1]) + " " + std::to_string(a);
                w.sub = mayus(dias[g][cae(w.dia)]);
                break;
            }
            case W::Seguir: {
                const Game* u = nullptr;
                for (const Game& g : m_juegos) if (g.lastPlayed && sale(g) && (!u || g.lastPlayed > u->lastPlayed)) u = &g;
                if (!u) { w.titulo = "Sin juegos aún"; break; }
                w.titulo = u->name;
                if (m_aj.verTiempo) w.sub = noua::textoHoras(u->playSeconds);
                w.foto = cuadrada(elem(*u));
                break;
            }
            case W::Musica: {
                if (!m_aj.musica || !m_audio.hayMusica()) { w.titulo = "Sin música"; break; }
                auto mmss = [](double t) { const int s = std::max(0, static_cast<int>(t)); char b[16]; std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); return std::string(b); };
                const double d = m_audio.duracion(), s = m_audio.segundos();
                w.titulo = m_audio.nombrePista();
                w.activo = !m_audio.enPausa();
                w.barra = d > 0 ? std::clamp(static_cast<float>(s / d), 0.f, 1.f) : 0.f;
                w.sub = d > 0 ? mmss(std::min(s, d)) + " / " + mmss(d) : mmss(s);
                break;
            }
            case W::MasJugados: {
                std::vector<const Game*> v;
                for (const Game& g : m_juegos) if (g.playSeconds >= 60 && sale(g)) v.push_back(&g);
                const auto n = std::min<std::size_t>(3, v.size());
                std::partial_sort(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n), v.end(), [](const Game* a, const Game* b) { return a->playSeconds > b->playSeconds; });
                for (std::size_t i = 0; i < n; ++i) {
                    const std::uint64_t m = v[i]->playSeconds / 60;
                    w.r.push_back({v[i]->name, m < 60 ? std::to_string(m) + " min" : std::to_string(m / 60) + " h", -1, cuadrada(elem(*v[i]))});
                }
                break;
            }
            case W::Bateria:
                w.titulo = m_est.bateria;
                w.barra = static_cast<float>(m_est.carga) / 100.f;
                w.activo = m_est.cargando;
                w.sub = m_est.cargando ? "Cargando" : "Sin cargar";
                break;
            case W::Espacio:
                w.r = {disco(0), disco(1)};
                break;
            case W::Rendimiento:
                w.titulo = m_est.lee[noua::Dato::Temperatura].empty() ? "—" : m_est.lee[noua::Dato::Temperatura];
                w.r = {{"RAM", m_est.lee[noua::Dato::Ram].empty() ? "—" : m_est.lee[noua::Dato::Ram], m_est.ram, nullptr}, disco(1)};
                break;
            case W::kClases: continue;
        }
        r.push_back(std::move(w));
    }
    return r;
}

void NouaActivity::soltar(std::unique_ptr<nxui::Texture> t) { if (t) m_adios.emplace_back(m_t + 3.f, std::move(t)); }
void NouaActivity::olvidar(std::uint64_t id, Que q) {
    Imagen& im = m_arte[id].i[q];
    soltar(std::move(im.t));
    im.pedida = im.parcial = false;
    im.reintenta = 0;
    im.fallos = 0;
    ++im.gen;
}
void NouaActivity::recibir() {
    const int tope = m_ui.quieta() ? 2 : 1; // a media animación, una imagen por cuadro
    for (int k = 0; k < tope; ++k) {
        Llegada l;
        {
            std::lock_guard<std::mutex> lk(m_mu);
            if (m_llegadas.empty()) return;
            l = std::move(m_llegadas.front());
            m_llegadas.pop_front();
        }
        m_cv.notify_all();
        app().requestRedraw();
        if (l.que == Datos) { m_arte[l.id].ficha = l.ficha; continue; }
        Imagen& im = m_arte[l.id].i[l.que];
        if (l.gen != im.gen) continue;
        im.parcial = l.parcial || l.fallo;
        if (l.parcial) { if (l.px.empty()) continue; } // sigue pedida: ya va en la cola de internet
        else im.pedida = false;
        if (l.fallo) { // el servidor no contestó: se queda lo que hay y se intenta después
            im.reintenta = m_t + 65.f;
            if (im.t || l.px.empty()) continue;
        }
        if (l.que == Icono && !l.px.empty()) { Artes& a = m_arte[l.id]; a.hayColor = l.hayColor; a.color[0] = l.color[0]; a.color[1] = l.color[1]; }
        auto t = std::make_unique<nxui::Texture>();
        ++m_subidas;
        if (!l.px.empty() && t->loadFromPixels(app().gpu(), app().renderer(), l.px.data(), l.w, l.h)) {
            soltar(std::move(im.t));
            im.t = std::move(t);
            m_ui.detras();
        } else {
            ++im.fallos;
            im.reintenta = m_t + (l.px.empty() ? 20.f : 2.f);
        }
    }
}
void NouaActivity::limpiar() { // se quedan las que se usaron hace poco
    std::erase_if(m_adios, [this](const auto& a) { return m_t > a.first; });
    // Con memoria de sobra se guardan más, para no leerlas otra vez al volver; si falta, solo lo que se ve.
    const auto& gpu = app().gpu();
    const bool sobra = g_nouaHeap >= (256u << 20) && gpu.imageMemoryUsed() < gpu.imageMemoryBudget() * 7 / 10;
    const std::size_t tope[3] = {90, m_ui.verticales ? (sobra ? 24u : 14u) : (sobra ? 10u : 3u), sobra ? 10u : 5u};
    for (int q = 0; q < 3; ++q) {
        std::vector<std::pair<float, Imagen*>> v;
        for (auto& [id, a] : m_arte)
            if (a.i[q].t) v.emplace_back(a.i[q].usada, &a.i[q]);
        if (v.size() <= tope[q]) continue;
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (std::size_t k = 0; k + tope[q] < v.size(); ++k)
            if (m_t - v[k].first > 2.f) soltar(std::move(v[k].second->t));
    }
}

// ---------------------------------------------------------------- listas

namespace { std::uint64_t idColeccion(const std::string& nombre) { return 0xFD00000000000000ULL | (std::hash<std::string>{}(nombre) & 0x0000FFFFFFFFFFFFULL); } }

void NouaActivity::publicar() {
    auto poner = [this](std::vector<Elem>& r, Game& g, Tipo t, bool enJuegos, bool siempre = false) {
        const std::string k = llave(g);
        const bool oculto = m_aj.ocultos.count(k) > 0;
        if (!siempre) {
            const auto seQueda = [&] { return abierto() == g.id || (m_ui.enOpciones() && m_ui.elegida() == g.id); };
            if (oculto && t == Tipo::Juego) {
                ++m_ui.juegosOcultos;
                if (!seQueda()) return;
            }
            if (oculto && !enJuegos && t == Tipo::Homebrew) { // el abierto y el que tiene sus opciones en pantalla no se quitan
                ++m_ui.ocultos;
                if (!m_ui.verOcultos && !seQueda()) return;
            }
        }
        const auto n = m_aj.nombres.find(k);
        if (n != m_aj.nombres.end() && g.original.empty() && n->second != g.name) { g.original = g.name; g.name = n->second; }
        Elem e;
        e.id = g.id;
        e.nombre = g.name;
        e.sub = enJuegos ? "" : g.author; // en Juegos, las horas
        e.accion = g.action;
        e.segundos = g.playSeconds;
        e.ultima = g.lastPlayed;
        e.tipo = t;
        e.fijo = m_aj.fijos.count(k) > 0;
        e.oculto = oculto;
        if (t == Tipo::Juego && (g.flags & comun::ns::AppViewFlag_IsGameCard)) e.cartucho = g.flags & comun::ns::AppViewFlag_IsGameCardInserted ? 2 : 1;
        e.enJuegos = t == Tipo::Homebrew && m_aj.enJuegos.count(k) > 0;
        r.push_back(std::move(e));
    };
    std::stable_sort(m_juegos.begin(), m_juegos.end(), [](const Game& a, const Game& b) { return a.lastPlayed != b.lastPlayed ? a.lastPlayed > b.lastPlayed : a.order < b.order; });
    m_ui.ocultos = m_ui.juegosOcultos = 0;
    std::vector<Elem> j, h, s, c;
    for (Game& g : m_juegos) poner(j, g, Tipo::Juego, true);
    for (Game& g : m_apps) {
        poner(h, g, Tipo::Homebrew, false);
        if (m_aj.enJuegos.count(llave(g))) poner(j, g, Tipo::Homebrew, true);
    }
    for (Game& g : m_sis) poner(s, g, Tipo::Sistema, false);
    auto ordena = [](std::vector<Elem>& v, bool alfabetico) { // los fijos, primero
        std::map<std::uint64_t, std::string> k;
        if (alfabetico) for (const Elem& e : v) k[e.id] = claveOrden(e.nombre);
        std::stable_sort(v.begin(), v.end(), [&](const Elem& a, const Elem& b) { return a.fijo != b.fijo ? a.fijo : alfabetico ? k[a.id] < k[b.id] : a.ultima > b.ultima; });
    };
    ordena(j, m_aj.alfabetico);
    ordena(h, m_aj.alfabeticoHb);
    m_dentro.clear();
    if (!coleccion(m_ui.coleccion)) m_ui.coleccion.clear();
    for (const auto& [nombre, lleva] : m_aj.colecciones) { // también lo que está oculto en su pestaña
        std::vector<Elem> v;
        for (Game& g : m_juegos) if (lleva.contains(llave(g))) poner(v, g, Tipo::Juego, true, true);
        for (Game& g : m_apps) if (lleva.contains(llave(g))) poner(v, g, Tipo::Homebrew, true, true);
        ordena(v, m_aj.alfabetico);
        if (nombre == m_ui.coleccion) { c = std::move(v); break; }
        if (!m_ui.coleccion.empty()) continue;
        Elem e;
        e.id = idColeccion(nombre);
        e.nombre = nombre;
        e.sub = v.empty() ? "Vacía" : v.size() == 1 ? "1 juego" : std::to_string(v.size()) + " juegos";
        e.tipo = Tipo::Coleccion;
        if (v.size() > 4) v.resize(4);
        m_dentro[e.id] = std::move(v);
        c.push_back(std::move(e));
    }
    if (m_ui.coleccion.empty()) {
        Elem e;
        e.id = idColeccion("");
        e.nombre = "Nueva colección";
        e.sub = "Junta los juegos que quieras";
        e.accion = "nueva";
        e.tipo = Tipo::Coleccion;
        c.push_back(std::move(e));
    }
    std::stable_partition(h.begin(), h.end(), [q = m_ui.enOpciones() ? m_ui.elegida() : 0](const Elem& e) { return !e.oculto || e.id == q; }); // los ocultos, al final
    if (!m_ui.ocultos) m_ui.verOcultos = false;
    m_ui.listas(std::move(j), std::move(h), std::move(s), std::move(c));
    app().requestRedraw();
}
void NouaActivity::pedirListas(bool todo) {
    if (m_listasJob.valid()) { m_listasOtra |= todo; m_listasEn = 2; return; }
    const std::uint64_t antes = todo ? 0 : m_aj.huellaNro;
    const bool seguro = bib::g_safeStart;
    m_listasJob = std::async(std::launch::async, [antes, seguro, mias = m_apps] {
        aparte();
        Listas l;
        try {
            for (Game& g : bib::listGames()) (g.homebrew ? l.apps : l.juegos).push_back(std::move(g));
            if (!seguro) {
                l.hash = bib::homebrewHash();
                if (!antes || l.hash != antes) {
                    auto n = bib::listHomebrew();
                    l.apps.insert(l.apps.begin(), std::make_move_iterator(n.begin()), std::make_move_iterator(n.end()));
                    l.ok = true;
                }
            }
        } catch (const std::exception&) {
        }
        if (!l.ok) { // los .nro no cambiaron, sus horas quizá sí
            for (const Game& g : mias) if (!g.path.empty()) l.apps.push_back(g);
            bib::loadHomebrewPlaytime(l.apps);
        }
        bib::loadLastPlayed(l.juegos, l.apps);
        bib::threadDone();
        return l;
    });
}
void NouaActivity::pedirTiempos() {
    if (m_tiemposJob.valid()) return;
    std::vector<std::uint64_t> ids;
    for (const Game& g : m_juegos) ids.push_back(g.id);
    m_tiemposJob = std::async(std::launch::async, [this, u = m_uid, ids = std::move(ids)] {
        aparte();
        std::map<std::uint64_t, bib::PlayTotal> r;
        bib::playTotals(u, bib::onlyProfile(), ids, r, &m_fin);
        bib::threadDone();
        return r;
    });
}
void NouaActivity::pedirUsuarios() {
    if (m_usuariosJob.valid()) return;
    m_usuariosJob = std::async(std::launch::async, [] {
        aparte();
        std::vector<UsuarioPx> r;
        for (bib::User& u : bib::listUsers()) {
            UsuarioPx x;
            abrirImagen(u.picture, x.px, x.w, x.h, 96);
            u.picture.clear();
            x.u = std::move(u);
            r.push_back(std::move(x));
        }
        bib::threadDone();
        return r;
    });
}

// ---------------------------------------------------------------- abrir y cerrar

std::uint64_t NouaActivity::abierto() {
    const std::uint64_t id = m_lanzador.suspendedTitleId();
    if (id && !m_aj.hbRuta.empty() && idText(id) == m_aj.hbPrestado) return bib::nroId(m_aj.hbRuta);
    return id;
}
std::string NouaActivity::nombreAbierto() {
    const Game* g = juego(abierto());
    return g ? g->name : "el programa abierto";
}
void NouaActivity::ponerEstado(std::uint64_t id, std::uint32_t flags) {
    for (Game& g : m_juegos)
        if (g.id == id && g.flags != flags) { g.flags = flags; m_repasa = true; }
}
// Los juegos en cartucho se vuelven a mirar cada 2 s: así se nota al ponerlo o quitarlo aunque el aviso de la consola no llegue.
void NouaActivity::pasoCartuchos(float dt) {
    if (listo(m_cartuchoJob))
        for (const auto& [id, f] : m_cartuchoJob.get()) ponerEstado(id, f);
    if (m_cartuchoJob.valid() || !app().renderEnabled() || (m_cartuchoEn -= dt) > 0) return;
    m_cartuchoEn = 2;
    std::vector<std::uint64_t> ids;
    for (const Game& g : m_juegos)
        if (g.path.empty() && (g.flags & comun::ns::AppViewFlag_IsGameCard)) ids.push_back(g.id);
    if (ids.empty()) return;
    m_cartuchoJob = std::async(std::launch::async, [ids = std::move(ids)] {
        aparte();
        std::vector<std::pair<std::uint64_t, std::uint32_t>> r;
        std::vector<comun::ns::ExtApplicationView> v(ids.size());
        if (R_SUCCEEDED(comun::ns::queryApplicationViews(ids.data(), static_cast<int>(ids.size()), v.data())))
            for (std::size_t i = 0; i < ids.size(); ++i) r.emplace_back(ids[i], v[i].flags);
        return r;
    });
}
std::string NouaActivity::puedeAbrir(const Elem& e) {
    const Game* g = juego(e.id);
    if (!g) return "Ya no está en la consola";
    if (g->path.empty() && g->action.empty() && g->flags && !(g->flags & comun::ns::AppViewFlag_CanLaunch)) { // antes de decir que no, cómo está ahora
        comun::ns::ExtApplicationView v{};
        if (R_SUCCEEDED(comun::ns::queryApplicationViews(&g->id, 1, &v))) ponerEstado(g->id, v.flags);
    }
    if (!g->path.empty() || !g->action.empty() || !g->flags || (g->flags & comun::ns::AppViewFlag_CanLaunch)) return {};
    using namespace comun::ns;
    if ((g->flags & AppViewFlag_IsGameCard) && !(g->flags & AppViewFlag_IsGameCardInserted)) return "Pon el cartucho para jugar " + g->name;
    if (g->flags & AppViewFlag_NeedsUpdate) return g->name + " necesita actualizarse";
    if (g->flags & AppViewFlag_IsDownloading) return g->name + " todavía se está descargando";
    return g->name + " no se puede abrir ahora";
}

std::uint64_t NouaActivity::anfitrion() const { // el juego cuya memoria se presta a un .nro
    using namespace comun::ns;
    for (bool oficial : {true, false})
        for (const Game& g : m_juegos)
            if (g.path.empty() && (!oficial || (g.id >> 56) == 0x01)
                && (!g.flags || ((g.flags & AppViewFlag_CanLaunch) && !(g.flags & AppViewFlag_IsGameCard))))
                return g.id;
    for (const Game& g : m_juegos) // solo hay cartuchos: el que está puesto
        if (g.path.empty() && (g.flags & AppViewFlag_IsGameCard) && (g.flags & AppViewFlag_IsGameCardInserted) && (g.flags & AppViewFlag_CanLaunch))
            return g.id;
    return 0;
}

void NouaActivity::usado(std::uint64_t id) { // pasa a ser el más reciente
    for (auto* v : {&m_juegos, &m_apps})
        for (Game& x : *v)
            if (x.id == id) x.lastPlayed = static_cast<std::uint64_t>(std::time(nullptr));
    bib::saveLists(m_juegos, m_apps);
}

void NouaActivity::abrirNro(const std::string& ruta, bool applet) {
    const std::uint64_t h = applet ? 0 : anfitrion();
    usado(bib::nroId(ruta));
    if (!applet) { m_aj.hbRuta = ruta; m_aj.hbPrestado = idText(h); }
    m_aj.guardar();
    if (!m_lanzador.launchNro(ruta == kHbmenu ? std::string("hbmenu") : ruta, h, uidNx(m_uid),
                              applet ? AppletLauncher::NroMode::Applet : AppletLauncher::NroMode::Default)) {
        if (!applet) { m_aj.hbRuta.clear(); m_aj.hbPrestado.clear(); }
        m_ui.regresar();
        m_ui.aviso("No se pudo abrir");
    }
}

bool NouaActivity::lanzar(const Elem& e) {
    const Game* pg = juego(e.id);
    if (!pg) return false;
    const Game g = *pg;
    if (!g.action.empty()) {
        if (g.action == "ajustes") { ajustes(); return true; }
        if (g.action == "usuarios") m_lanzador.launchUserPage(uidNx(m_uid));
        else if (g.action == "album") m_lanzador.launchAlbum();
        else if (g.action == "controles") m_lanzador.launchControllerPairing();
        else if (g.action == "mii") m_lanzador.launchMiiEditor();
        return true;
    }
    m_aj.ultimo = idText(g.id);
    m_aj.enColeccion = m_ui.enPagina() == noua::kColecciones ? m_ui.coleccion : "";
    if (!g.path.empty()) { abrirNro(g.path, false); return true; }
    usado(g.id);
    m_aj.hbRuta.clear();
    m_aj.hbPrestado.clear();
    m_aj.guardar();
    if (m_lanzador.requestLaunch(g.id, uidNx(m_uid))) { m_lanzador.closeForLaunch(); return true; }
    m_ui.aviso(g.name + " no se abrió. Inténtalo otra vez");
    return false;
}
bool NouaActivity::reanudar() {
    if (m_lanzador.resumeApplication()) return true;
    m_ui.aviso("No se pudo volver al juego");
    return false;
}
void NouaActivity::cerrarJuego(std::function<void()> luego) {
    m_alCerrar = std::move(luego);
    m_lanzador.terminateApplication(); // avisa con ApplicationExited
}
void NouaActivity::abrirEncima(const Elem& e) {
    if (const Game* g = juego(e.id); g && !g->path.empty()) abrirNro(std::string(g->path), true);
}
const Game* NouaActivity::elegidoMenos() const {
    for (const auto* v : {&m_juegos, &m_apps, &m_sis})
        for (const Game& g : *v)
            if (llave(g) == m_aj.menos) return &g;
    return nullptr;
}
std::string NouaActivity::nombreMenos() { // (en cada cuadro: sin buscar en las listas)
    if (m_aj.menos.empty()) return "Homebrew";
    const auto n = m_aj.nombres.find(m_aj.menos);
    return n != m_aj.nombres.end() ? n->second : m_aj.menosNombre;
}
void NouaActivity::menos() {
    if (m_ui.enPagina() == noua::kHomebrew) { // en Homebrew: ver los ocultos, o dejar de verlos
        if (!m_ui.ocultos) { m_ui.aviso("No hay homebrew ocultos. Se ocultan desde sus opciones, con +"); return; }
        const bool ver = m_ui.verOcultos = !m_ui.verOcultos;
        if (ver) m_antesOcultos = m_ui.elegida();
        sonido(ver ? "toggle_on" : "toggle_off");
        publicar();
        std::uint64_t id = m_antesOcultos;
        if (ver) for (const Elem& e : m_ui.pagina(1)) if (e.oculto) { id = e.id; break; } // van al final: directo al primero
        m_ui.elegir(id, 1); // sin cambiar de pestaña, aunque también esté en Juegos
        return;
    }
    if (m_aj.menos.empty()) return menuHomebrew();
    const Game* g = elegidoMenos();
    if (!g) { m_ui.aviso("No encontré " + nombreMenos() + ". Elige otra cosa en Ajustes > Botones y accesos"); return; }
    if (g->path == kHbmenu && abierto() && abierto() != g->id) { hbConJuego(g->path, g->name); return; } // como Sphaira
    Elem e;
    e.id = g->id;
    e.nombre = g->name;
    e.accion = g->action;
    e.tipo = !g->action.empty() ? Tipo::Sistema : !g->path.empty() ? Tipo::Homebrew : Tipo::Juego;
    m_ui.jugar(e); // igual que desde su tarjeta: continúa si ya está abierto y pregunta antes de cerrar otro
}
void NouaActivity::menuHomebrew() { // hbmenu.nro es el menú que cada quien tiene: el de siempre, o Sphaira si lo puso en su lugar
    const Game* g = nullptr;
    for (const Game& x : m_apps)
        if (x.path == kHbmenu) g = &x;
    if (!g) // sin ese archivo, Sphaira si está en la carpeta switch
        for (const Game& x : m_apps)
            if (!g && !x.path.empty() && (x.name.rfind("sphaira", 0) == 0 || x.name.rfind("Sphaira", 0) == 0)) g = &x;
    if (!g) { m_ui.aviso("No encontré hbmenu.nro en la tarjeta SD"); return; }
    sonido("activation");
    const bool hay = abierto() != 0;
    if (hay && abierto() == g->id) { reanudar(); return; }
    if (hay) { hbConJuego(g->path, g->name); return; }
    abrirNro(g->path, false);
}
void NouaActivity::hbConJuego(const std::string& ruta, const std::string& nombre) {
    Fila nada{.nombre = "Cancelar"}, sin{.nombre = "Abrir sin cerrarlo"},
         cierra{.nombre = "Cerrar y abrir", .roja = true};
    sin.pulsa = [this, ruta] { sonido("activation"); abrirNro(ruta, true); };
    cierra.pulsa = [this, ruta] { cerrarJuego([this, ruta] { sonido("activation"); abrirNro(ruta, false); }); };
    m_ui.preguntar("¿Cerrar " + nombreAbierto() + " para abrir " + nombre + "?", {cierra, sin, nada});
}

// ---------------------------------------------------------------- opciones de una tarjeta

Tex NouaActivity::previa(const Elem& e, Arte q) const {
    if (m_gal.id != e.id || !e.id) return nullptr;
    const Renglon& r = m_gal.r[static_cast<int>(q)];
    return r.previa < 0 ? nullptr : r.previa == 0 ? r.original.get() : r.t[static_cast<std::size_t>(r.previa - 1)].get();
}
void NouaActivity::soltarImagenes() {
    if (m_gal.b) m_gal.b->corta = true;
    for (Renglon& r : m_gal.r) {
        soltar(std::move(r.original));
        for (auto& t : r.t) soltar(std::move(t));
    }
    m_gal = {};
}
static std::string rutaRecorte(std::uint64_t id, int q) { return std::string(bib::kConfig) + "recortes/" + idText(id) + "-" + std::to_string(q) + ".png"; }
bool NouaActivity::abrirImagenes(const Elem& e) { // las tres listas a la vez
    if (m_gal.id == e.id && m_gal.b) return true;
    const bool falta = std::any_of(std::begin(m_gal.r), std::end(m_gal.r), [](const Renglon& r) { return r.sucia; });
    if (m_guarda.valid() || falta) { m_ui.aviso("Espera a que se guarde la imagen"); return false; }
    const Game* g = juego(e.id);
    if (!g) return false;
    soltarImagenes();
    m_gal.id = e.id;
    m_gal.b = std::make_shared<Buzon>();
    const std::string k = llave(*g);
    const bool propia[3] = {m_aj.miniaturas.count(k) > 0, m_aj.caratulas.count(k) > 0, bib::fondoElegido(e.id)};
    for (int q = 0; q < 3; ++q) m_gal.r[q].elegida = propia[q] ? -1 : 0;
    // Las tuyas (noua_nx/imagenes) son las mismas en los tres renglones: se abren una vez
    const auto mias = std::make_shared<std::shared_future<std::vector<bib::TitleChoice>>>(std::async(std::launch::async, [] {
        aparte();
        std::vector<bib::TitleChoice> v;
        try { v = bib::myPictures(16); } catch (const std::exception&) {}
        bib::threadDone();
        return v;
    }).share());
    for (int q = 0; q < 3; ++q)
        m_galJobs.push_back(std::async(std::launch::async, [this, q, b = m_gal.b, g = *g, mias, clave = m_clave] {
            aparte();
            auto manda = [&](bib::TitleChoice&& c, bool original) {
                if (b->corta) return false;
                std::lock_guard<std::mutex> lk(b->mu);
                b->v.push_back({q, original, std::move(c)});
                return true;
            };
            try {
                Llegada l;
                auto& red = bib::redHilo();
                red.original = true;
                hacer({g, static_cast<Que>(q), false, 0, g.action, false}, l);
                if (l.px.empty() && q == Alta) hacer({g, Icono, false, 0, g.action, false}, l); // sin carátula se ve su icono
                red.original = false;
                if (!l.px.empty() && l.w > 0) {
                    bib::TitleChoice c;
                    c.rgba = std::move(l.px);
                    c.w = l.w; c.h = l.h;
                    bib::scaleDown(c.rgba, c.w, c.h, q == Paisaje ? 320 : 200);
                    manda(std::move(c), true);
                }
                bool sigue = true;
                if (std::error_code ec; std::filesystem::exists(rutaRecorte(g.id, q), ec)) // la que recortaste, primero
                    if (bib::TitleChoice c; bib::pictureChoice(rutaRecorte(g.id, q), c)) sigue = manda(std::move(c), false);
                for (const auto& c : mias->get()) if (sigue) sigue = manda(bib::TitleChoice(c), false);
                const bib::Recibe f = [&](bib::TitleChoice&& c) { return manda(std::move(c), false); };
                const Game mira = bib::forLookup(g);
                if (!sigue || b->corta) {}
                else if (q == Paisaje) bib::heroChoices(mira, clave, 15, {}, f);
                else if (q == Alta) bib::coverChoices(mira, clave, 20, {}, f);
                else bib::thumbChoices(mira, clave, 20, f);
            } catch (const std::exception&) {
            }
            bib::redHilo().original = false;
            b->listo[q] = true;
            bib::threadDone();
        }));
    return true;
}
noua::Galeria NouaActivity::imagenes(const Elem& e, Arte q) {
    noua::Galeria g;
    if (m_gal.id != e.id || !m_gal.b) return g;
    const Renglon& r = m_gal.r[static_cast<int>(q)];
    g.v.reserve(r.t.size() + 1);
    g.v.push_back(r.original.get());
    for (const auto& t : r.t) g.v.push_back(t.get());
    g.elegida = r.elegida;
    g.buscando = !m_gal.b->listo[static_cast<int>(q)];
    if (r.t.empty() && !g.buscando) g.nada = m_clave.empty() ? kClaveFalta : !m_red ? "No hay conexión a internet" : "SteamGridDB no tiene otras para este";
    return g;
}
void NouaActivity::elegirImagen(const Elem& e, Arte q, int i) {
    if (m_gal.id != e.id) return;
    Renglon& r = m_gal.r[static_cast<int>(q)];
    if (i == r.elegida || i < 0 || i > static_cast<int>(r.v.size())) return;
    if (!r.sucia) r.antes = r.elegida;
    r.elegida = i;
    r.previa = i;
    r.sucia = true;
    guardarImagen();
}
void NouaActivity::guardarImagen() { // de una en una
    if (m_guarda.valid()) return;
    for (int n = 0; n < 3; ++n) {
        Renglon& r = m_gal.r[n];
        if (!r.sucia) continue;
        r.sucia = false;
        const Game* g = juego(m_gal.id);
        if (!g) continue;
        const Arte q = static_cast<Arte>(n);
        const bool original = r.elegida == 0;
        bib::TitleChoice c;
        if (!original) { const auto& v = r.v[static_cast<std::size_t>(r.elegida - 1)]; c.url = v.url; c.file = v.file; }
        m_guardaId = g->id;
        m_guardaCual = q;
        m_guardaDe = c.file.empty() ? c.url : c.file;
        m_guarda = std::async(std::launch::async, [g = *g, c, original, q] {
            aparte();
            const auto* p = original ? nullptr : &c;
            bool ok = false;
            try { ok = q == Arte::Fondo ? bib::chooseHeroArt(g, p) : q == Arte::Caratula ? bib::chooseCoverArt(g, p) : bib::chooseThumbArt(g, p); } catch (const std::exception&) {}
            bib::forgetShown(g.id);
            std::error_code ec;
            for (const char* s : {"noua-a", "noua-ak", "noua-f", "noua-fk"}) std::filesystem::remove(bib::shownPath(g.id, s), ec);
            bib::threadDone();
            return ok;
        });
        return;
    }
}
void NouaActivity::pasoImagenes() {
    std::erase_if(m_galJobs, [](std::future<void>& f) { return listo(f); });
    if (m_gal.b) { // hasta dos por cuadro, que no se atore la pantalla
        for (int k = 0; k < 2; ++k) {
            Buzon::Carta c;
            {
                std::lock_guard<std::mutex> lk(m_gal.b->mu);
                if (m_gal.b->v.empty()) break;
                c = std::move(m_gal.b->v.front());
                m_gal.b->v.erase(m_gal.b->v.begin());
            }
            app().requestRedraw();
            auto t = std::make_unique<nxui::Texture>();
            if (c.c.rgba.empty() || !t->loadFromPixels(app().gpu(), app().renderer(), c.c.rgba.data(), c.c.w, c.c.h)) continue;
            Renglon& r = m_gal.r[c.q];
            if (c.original) { r.original = std::move(t); continue; }
            c.c.rgba = {};
            if (c.telefono) { junto(c.q, std::move(c.c), std::move(t)); m_ui.galeriaEn(static_cast<Arte>(c.q), 1); continue; }
            r.v.push_back(std::move(c.c));
            r.t.push_back(std::move(t));
            if (r.elegida < 0) // ¿es la que ya tenía?
                if (const Game* g = juego(m_gal.id))
                    if (const auto i = m_aj.imagenes.find(llave(*g) + "|" + std::to_string(c.q)); i != m_aj.imagenes.end() && !i->second.empty() && (i->second == r.v.back().url || i->second == r.v.back().file))
                        r.elegida = static_cast<int>(r.v.size());
        }
    }
    if (listo(m_guarda)) {
        const bool ok = m_guarda.get();
        const int q = static_cast<int>(m_guardaCual);
        Renglon* r = m_gal.id == m_guardaId ? &m_gal.r[q] : nullptr;
        app().requestRedraw();
        if (const Game* g = juego(m_guardaId); g && ok) {
            const std::string k = llave(*g);
            const bool original = m_guardaDe.empty();
            if (q < 2) { auto& m = q == 1 ? m_aj.caratulas : m_aj.miniaturas; if (original) m.erase(k); else m.insert(k); }
            if (original) m_aj.imagenes.erase(k + "|" + std::to_string(q)); else m_aj.imagenes[k + "|" + std::to_string(q)] = m_guardaDe;
            m_aj.guardar();
        }
        if (ok) { olvidar(m_guardaId, que(m_guardaCual)); if (r) r->antes = r->sucia ? r->antes : r->elegida; }
        else {
            m_ui.aviso("No se pudo guardar esa imagen");
            if (r && !r->sucia) { r->elegida = r->antes; r->previa = -1; }
        }
    }
    pasoRecorte();
    guardarImagen();
    if (!m_gal.id) return;
    bool falta = m_guarda.valid() || m_corteJob.valid();
    for (int q = 0; q < 3; ++q) {
        Renglon& r = m_gal.r[q];
        if (r.previa >= 0 && !r.sucia && !(m_guarda.valid() && static_cast<int>(m_guardaCual) == q)) {
            const Imagen& im = m_arte[m_gal.id].i[q];
            if ((im.t && !im.pedida) || im.fallos >= 3) { r.previa = -1; app().requestRedraw(); } // ya está la buena
        }
        falta |= r.sucia || (q == Icono && r.previa >= 0); // (la miniatura se carga al volver a verla)
    }
    if (!m_ui.enOpciones() && !falta) soltarImagenes();
}
void NouaActivity::junto(int q, bib::TitleChoice&& c, std::unique_ptr<nxui::Texture> t) {
    Renglon& r = m_gal.r[q];
    r.v.insert(r.v.begin(), std::move(c));
    r.t.insert(r.t.begin(), std::move(t));
    for (int* i : {&r.elegida, &r.antes, &r.previa}) if (*i > 0) ++*i; // las demás se recorren un lugar
    m_ui.galeriaEntra(static_cast<Arte>(q));
}
bool NouaActivity::abrirRecorte(const Elem& e, Arte q, int i) {
    if (m_recJob.valid() || m_corteJob.valid()) { m_ui.aviso("Espera a que se guarde la imagen"); return false; }
    const Game* g = juego(e.id);
    if (!g || m_gal.id != e.id || !m_gal.b) return false;
    const Renglon& r = m_gal.r[static_cast<int>(q)];
    if (i < 0 || i > static_cast<int>(r.v.size())) return false;
    bib::TitleChoice c;
    if (i) { c.url = r.v[static_cast<std::size_t>(i - 1)].url; c.file = r.v[static_cast<std::size_t>(i - 1)].file; }
    m_recId = e.id;
    m_recQ = static_cast<int>(q);
    m_recAbierto = true;
    m_recFallo = false;
    m_recJob = std::async(std::launch::async, [this, g = *g, c, i, q] {
        aparte();
        Cruda o;
        try {
            if (!i) { // la original
                Llegada l;
                auto& red = bib::redHilo();
                red.original = true;
                hacer({g, que(q), false, 0, g.action, false}, l);
                if (l.px.empty() && q == Arte::Caratula) hacer({g, Icono, false, 0, g.action, false}, l);
                red.original = false;
                o.px = std::move(l.px); o.w = l.w; o.h = l.h;
            } else {
                const auto d = bib::choiceBytes(c);
                int w = 0, h = 0, ch = 0;
                constexpr int lado = 1600; // de sobra para el fondo, aun acercando
                if (!d.empty() && stbi_info_from_memory(d.data(), static_cast<int>(d.size()), &w, &h, &ch) && w > 0 && h > 0) {
                    const int g2 = giroExif(d);
                    if (g2 == 6 || g2 == 8) std::swap(w, h);
                    if (!abrirDerecha(d, o.px, o.w, o.h, h > w ? std::max(1, static_cast<int>(static_cast<long long>(lado) * w / h)) : lado)) o.px.clear();
                }
            }
        } catch (const std::exception&) { o.px.clear(); }
        bib::redHilo().original = false;
        bib::threadDone();
        return o;
    });
    return true;
}
Consola::Entera NouaActivity::recorte() { return {m_recTex.get(), m_recPx ? m_recPx->w : 0, m_recPx ? m_recPx->h : 0, m_recFallo}; }
void NouaActivity::cerrarRecorte() {
    m_recAbierto = false;
    m_recFallo = false;
    soltar(std::move(m_recTex));
    m_recPx.reset();
}
void NouaActivity::guardarRecorte(noua::R r) {
    if (!m_recPx || m_corteJob.valid()) return;
    m_corteJob = std::async(std::launch::async, [px = m_recPx, r, q = m_recQ, ruta = rutaRecorte(m_recId, m_recQ)] {
        aparte();
        Cortada o;
        try {
            static constexpr int T[3][2] = {{512, 512}, {600, 900}, {1280, 720}};
            int w = 0, h = 0;
            auto p = noua::pedazo(px->px, px->w, px->h, r.x, r.y, r.w, r.h, T[q][0], T[q][1], w, h);
            const auto d = noua::aPng(p, w, h);
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(ruta).parent_path(), ec);
            const std::string nuevo = ruta + ".part";
            bool bien = false;
            if (!d.empty()) {
                std::ofstream f(nuevo, std::ios::binary | std::ios::trunc);
                f.write(reinterpret_cast<const char*>(d.data()), static_cast<std::streamsize>(d.size()));
                f.close();
                bien = f.good();
            }
            if (bien) {
                std::filesystem::remove(ruta, ec); // (la tarjeta no deja renombrar encima de otro)
                ec.clear();
                std::filesystem::rename(nuevo, ruta, ec);
                bien = !ec;
            }
            if (bien) {
                bib::scaleDown(p, w, h, q == 2 ? 320 : 200);
                o.c.file = ruta;
                o.c.rgba = std::move(p);
                o.c.w = w; o.c.h = h;
                o.ok = true;
            } else std::filesystem::remove(nuevo, ec);
        } catch (const std::exception&) {}
        bib::threadDone();
        return o;
    });
}
void NouaActivity::pasoRecorte() {
    if (listo(m_recJob)) {
        Cruda c = m_recJob.get();
        app().requestRedraw();
        if (m_recAbierto) {
            auto t = std::make_unique<nxui::Texture>();
            if (!c.px.empty() && t->loadFromPixels(app().gpu(), app().renderer(), c.px.data(), c.w, c.h)) {
                m_recTex = std::move(t);
                m_recPx = std::make_shared<const Cruda>(std::move(c));
            } else m_recFallo = true;
        }
    }
    if (!listo(m_corteJob) || m_guarda.valid()) return; // (de una en una)
    Cortada c = m_corteJob.get();
    app().requestRedraw();
    auto t = std::make_unique<nxui::Texture>();
    if (!c.ok || m_gal.id != m_recId || !t->loadFromPixels(app().gpu(), app().renderer(), c.c.rgba.data(), c.c.w, c.c.h)) { m_ui.aviso("No se pudo guardar esa imagen"); return; }
    c.c.rgba = {};
    Renglon& r = m_gal.r[m_recQ];
    int i = 0;
    for (std::size_t k = 0; k < r.v.size(); ++k) if (r.v[k].file == c.c.file) i = static_cast<int>(k) + 1; // la que ya habías recortado
    if (i) { soltar(std::move(r.t[static_cast<std::size_t>(i - 1)])); r.t[static_cast<std::size_t>(i - 1)] = std::move(t); }
    else { junto(m_recQ, std::move(c.c), std::move(t)); i = 1; }
    if (!r.sucia) r.antes = r.elegida;
    r.elegida = r.previa = i;
    r.sucia = true;
    m_ui.galeriaEn(static_cast<Arte>(m_recQ), i);
}
void NouaActivity::finOpciones(const Elem&) { guardarImagen(); }
void NouaActivity::restablecer(const Elem& e) {
    if (m_guarda.valid()) { m_ui.aviso("Espera a que se guarde la imagen"); return; }
    const Game* g = juego(e.id);
    if (!g) return;
    soltarImagenes();
    for (const char* q : {"|0", "|1", "|2"}) m_aj.imagenes.erase(llave(*g) + q);
    m_aj.caratulas.erase(llave(*g));
    m_aj.miniaturas.erase(llave(*g));
    m_aj.guardar();
    bib::chooseHeroArt(*g, nullptr);
    bib::chooseCoverArt(*g, nullptr);
    bib::chooseThumbArt(*g, nullptr); // (al último: quitar la carátula le deja una copia)
    for (const Que q : {Icono, Alta, Paisaje}) olvidar(e.id, q);
    m_ui.aviso("Se restauraron las tres imágenes");
}
void NouaActivity::renombrar(const Elem& e) {
    const Game* g = juego(e.id);
    if (!g) return;
    const std::string k = llave(*g), real = g->original.empty() ? g->name : g->original;
    m_ui.pedirTexto("Cambiar nombre", "Vacío: vuelve a " + real, g->name, 64, [this, k, real](std::string t) {
        while (!t.empty() && t.back() == ' ') t.pop_back();
        if (t.empty() || t == real) m_aj.nombres.erase(k);
        else m_aj.nombres[k] = t;
        for (auto* v : {&m_juegos, &m_apps})
            for (Game& x : *v)
                if (llave(x) == k) {
                    const std::string antes = x.name;
                    x.name = t.empty() || t == real ? real : t;
                    x.original = x.name == real ? "" : real;
                    if (x.name == antes) continue;
                    bib::forgetArt(x.id); // se buscan otra vez con el nombre nuevo (las elegidas a mano se quedan; si no hay, vuelven las de antes)
                    olvidar(x.id, Alta);
                    olvidar(x.id, Paisaje);
                }
        m_aj.guardar();
        publicar();
    });
}
void NouaActivity::fijar(const Elem& e) {
    const Game* g = juego(e.id);
    if (!g) return;
    const std::string k = llave(*g);
    if (!m_aj.fijos.erase(k)) m_aj.fijos.insert(k);
    m_aj.guardar();
    publicar();
}
void NouaActivity::mostrarEnJuegos(const Elem& e) {
    const Game* g = juego(e.id);
    if (!g) return;
    const std::string k = llave(*g);
    if (!m_aj.enJuegos.erase(k)) m_aj.enJuegos.insert(k);
    m_aj.guardar();
    publicar();
}
void NouaActivity::ocultar(const Elem& e) {
    const Game* g = juego(e.id);
    if (!g) return;
    const std::string k = llave(*g);
    if (!m_aj.ocultos.erase(k)) m_aj.ocultos.insert(k);
    m_aj.guardar();
    m_repasa = true; // se va de la lista al cerrar sus opciones
    publicar();
}
// Al subir este número, el tutorial sale otra vez a todos, sin poder omitirse. La 1.9.0 lo enseña a quien ya usaba nouaNX;
// las de prueba (1.8.x) llevan otro, para que haberlo visto en ellas no cuente.
static constexpr int kTandaTutorial = std::string_view(comun::kVersion).starts_with("1.8.") ? 189 : 190;
void NouaActivity::finTutorial() {
    if (m_aj.tutorialVisto >= kTandaTutorial) return;
    m_aj.tutorialVisto = kTandaTutorial;
    m_aj.guardar();
}
void NouaActivity::desbloqueada() { // se suspendió jugando: de vuelta al juego
    m_tocaDiaria = true; // el primer desbloqueo del día busca actualización
    if (!m_despierta) return;
    m_despierta = false;
    if (m_lanzador.suspendedTitleId()) m_ui.boton(Boton::Home);
}
void NouaActivity::borrar(const Elem& e) {
    const Game* pg = juego(e.id);
    if (!pg) return;
    const Game g = *pg;
    if (m_borraJob.valid()) { m_ui.aviso("Todavía se está borrando " + m_borraNombre); return; }
    if (m_lanzador.suspendedTitleId() == g.id) { m_ui.aviso("Cierra " + g.name + " antes de borrarlo"); return; }
    m_borraId = g.id;
    m_borraNombre = g.name;
    m_ui.aviso("Borrando " + g.name + "…");
    m_borraJob = std::async(std::launch::async, [id = g.id, ruta = g.path] {
        aparte();
        if (ruta.empty()) return static_cast<std::uint32_t>(nsDeleteApplicationCompletely(id));
        std::error_code ec;
        return std::filesystem::remove(ruta, ec) && !ec ? 0u : 1u;
    });
}

// ---------------------------------------------------------------- paneles

void NouaActivity::refrescaRapido() {
    if (m_rapidoJob.valid()) return;
    m_toquesJob = m_toques;
    m_rapidoJob = std::async(std::launch::async, [] {
        aparte();
        Rapido r;
        r.q = bib::readQuickStatus();
        if (R_SUCCEEDED(audctlInitialize())) {
            if (R_FAILED(audctlGetActiveOutputTarget(&r.sal))) audctlGetDefaultTarget(&r.sal);
            s32 v = 0, mx = 15;
            audctlGetTargetVolumeMax(&mx);
            r.tope = mx;
            r.vol = R_SUCCEEDED(audctlGetTargetVolume(&v, r.sal)) && mx > 0 ? static_cast<int>(std::lround(v * 100.f / mx)) : -1;
            audctlExit();
        }
        bib::threadDone();
        return r;
    });
}
void NouaActivity::oirVolumen(float dt) { // los botones de la consola lo mueven por su cuenta: la barra los sigue mientras se ve
    const std::string& t = m_ui.panelAbierto();
    if ((t != "Panel rápido" && t != "Sonido y música") || m_rapidoJob.valid()) { m_volEn = 0; return; }
    if ((m_volEn -= dt) > 0) return;
    m_volEn = .12f;
    if (R_FAILED(audctlInitialize())) return;
    AudioTarget sal = m_volSal;
    s32 v = 0, mx = 0;
    if (R_SUCCEEDED(audctlGetActiveOutputTarget(&sal))) m_volSal = sal;
    if (R_SUCCEEDED(audctlGetTargetVolumeMax(&mx)) && mx > 0 && R_SUCCEEDED(audctlGetTargetVolume(&v, m_volSal))) {
        m_volTope = mx;
        const int p = static_cast<int>(std::lround(v * 100.f / mx));
        if (p != m_volumen) { m_volumen = p; app().requestRedraw(); }
    }
    audctlExit();
}
Fila NouaActivity::filaVolumen() { // el de la consola: es el único
    Fila b;
    b.clase = Fila::Barra;
    b.nombre = "Volumen";
    b.num = [this] { return std::max(0, m_volumen); };
    b.cambia = [this](int d) {
        ++m_toques;
        const AudioTarget sal = m_volSal;
        if (R_FAILED(audctlInitialize())) return;
        s32 v = 0, mx = 15;
        audctlGetTargetVolumeMax(&mx);
        if (mx > 0 && R_SUCCEEDED(audctlGetTargetVolume(&v, sal))) {
            v = std::clamp(v + d, 0, mx);
            if (R_SUCCEEDED(audctlSetTargetVolume(sal, v))) m_volumen = static_cast<int>(std::lround(v * 100.f / mx));
        }
        audctlExit();
    };
    b.pon = [this](float q) {
        ++m_toques;
        const AudioTarget sal = m_volSal;
        const s32 tope = m_volTope;
        const s32 v = static_cast<s32>(std::lround(q * tope));
        const int p = tope > 0 ? static_cast<int>(std::lround(v * 100.f / tope)) : m_volumen;
        if (p == m_volumen || R_FAILED(audctlInitialize())) return;
        if (R_SUCCEEDED(audctlSetTargetVolume(sal, v))) m_volumen = p;
        audctlExit();
    };
    return b;
}
namespace {
// Lo que puede ir en el panel rápido. tipo 0: botón, acceso u oculto; 1: barra u oculta; 2: siempre está, botón o acceso.
struct OpRapida { const char* k; const char* nombre; const char* icono; int tipo; };
constexpr OpRapida kRapidas[] = {
    {"brillo", "Brillo", nullptr, 1}, {"volumen", "Volumen", nullptr, 1}, {"wifi", "Wi-Fi", "wifi", 0}, {"avion", "Modo avión", "avion", 0},
    {"sonidos", "Sonidos del menú", "sonido", 0}, {"reiniciar", "Reiniciar", "reinicio", 0}, {"tema", "Tema", "tema", 0}, {"orden", "Orden de la pestaña", "orden", 0}, {"tarjetas", "Tipo de tarjetas", "tarjetas", 0}, {"homebrew", "Pestaña de homebrew", "pestanas", 0},
    {"bluetooth", "Bluetooth", "bluetooth", 0}, {"animaciones", "Animaciones", "animaciones", 0}, {"ahorro", "Ahorro de batería", "ahorro", 0}, {"audifonos", "Audífonos Bluetooth", "audifonos", 0}, {"musica", "Música", "musica", 0},
    {"album", "Álbum", "photo", 0}, {"controles", "Controles", "pad", 0}, {"telefono", "Pasar del teléfono", "telefono", 0}, {"actualizaciones", "Actualizaciones", "actualizaciones", 0}, {"ajustes", "Ajustes", "gear", 0},
    {"suspender", "Suspender", "suspender", 0}, {"desarrollador", "Modo desarrollador", "codigo", 0}, {"acerca", "Acerca de", "acerca", 0}, {"apagar", "Apagar", "apagar", 2}};
constexpr int kAccesos = 5; // los que caben
const OpRapida* opRapida(const std::string& k) {
    for (const auto& q : kRapidas)
        if (k == q.k) return &q;
    return nullptr;
}
} // namespace

// El orden guardado, con lo que falte (algo nuevo de una versión más reciente) donde iría de fábrica.
std::vector<std::string> NouaActivity::ordenRapido() const {
    std::vector<std::string> o;
    for (const auto& k : m_aj.rapidoOrden)
        if (opRapida(k) && std::find(o.begin(), o.end(), k) == o.end()) o.push_back(k);
    std::string antes;
    for (const auto& q : kRapidas) {
        if (!std::strcmp(q.k, "desarrollador") && !m_pruebas) continue; // solo en la versión de prueba
        if (std::find(o.begin(), o.end(), q.k) == o.end()) {
            const auto ant = std::find(o.begin(), o.end(), antes);
            o.insert(antes.empty() || ant == o.end() ? o.begin() : ant + 1, q.k);
        }
        antes = q.k;
    }
    return o;
}

Fila NouaActivity::filaRapida(const std::string& k) {
    auto inter = [](const char* n, std::function<bool()> si, std::function<void()> f) {
        Fila x;
        x.clase = Fila::Interruptor; x.nombre = n; x.si = std::move(si); x.pulsa = std::move(f);
        return x;
    };
    auto accion = [](const char* n, std::function<void()> f) { Fila x; x.nombre = n; x.pulsa = std::move(f); return x; };
    auto abre = [this](std::string a) { return [this, a] { for (const Elem& e : m_ui.pagina(2)) if (e.accion == a) { lanzar(e); return; } }; };
    if (k == "brillo") return filaBrillo();
    if (k == "volumen") return filaVolumen();
    if (k == "wifi") return inter("Wi-Fi", [this] { return m_rapido.wifi && !m_rapido.airplane; }, [this] {
        ++m_toques;
        const bool on = !(m_rapido.wifi && !m_rapido.airplane);
        if (bib::setWifi(on)) { m_rapido.wifi = on; if (on) m_rapido.airplane = false; }
        else m_ui.aviso("El Wi-Fi no cambió");
    });
    if (k == "avion") return inter("Avión", [this] { return m_rapido.airplane; }, [this] {
        ++m_toques;
        if (bib::setAirplaneMode(!m_rapido.airplane)) m_rapido.airplane = !m_rapido.airplane;
        else m_ui.aviso("El modo avión no cambió");
    });
    if (k == "sonidos") return inter("Sonidos", [this] { return m_aj.sonidos; }, [this] {
        m_aj.sonidos = !m_aj.sonidos;
        m_audio.setSounds(m_aj.sonidos);
        m_aj.guardar();
    });
    if (k == "reiniciar") return accion("Reiniciar", [this] { reiniciar(); });
    if (k == "tema") return filaTema([this] { m_ui.boton(Boton::Rr); });
    if (k == "orden") return filaOrden(m_ui.enPagina() == 1); // el de la pestaña que se está viendo
    if (k == "bluetooth") return inter("Bluetooth", [this] { return m_rapido.bluetooth; }, [this] {
        ++m_toques;
        if (bib::setBluetooth(!m_rapido.bluetooth)) m_rapido.bluetooth = !m_rapido.bluetooth;
        else m_ui.aviso("El Bluetooth no cambió");
    });
    if (k == "animaciones") return inter("Animaciones", [this] { return m_aj.movimiento; }, [this] { cambiarAnimaciones(); });
    if (k == "ahorro") return filaAhorro();
    if (k == "telefono") return accion("Pasar del teléfono", [this] { abrirTelefono(noua::Telefono::Imagenes, [this] { abrirRapido("Pasar del teléfono"); }); });
    if (k == "audifonos") return accion("Audífonos Bluetooth", [this] { ajAudifonos(); });
    if (k == "album") return accion("Álbum", abre("album"));
    if (k == "controles") return accion("Controles", abre("controles"));
    if (k == "actualizaciones") return accion("Actualizaciones", [this] { m_actRapido = "Actualizaciones"; ajActualizar(); });
    if (k == "musica") return inter("Música", [this] { return m_aj.musica; }, [this] {
        m_aj.musica = !m_aj.musica;
        m_aj.guardar();
        ponerMusica();
        if (m_aj.musica && canciones().empty()) m_ui.aviso("Pon canciones en la carpeta noua_nx/musica");
        abrirRapido("Música"); // aparece o se va de las notificaciones
    });
    if (k == "tarjetas") {
        Fila f;
        f.clase = Fila::Valor;
        f.nombre = "Tipo de tarjetas";
        f.dice = [this] { return std::string(m_aj.vistaInicio == 1 ? "Verticales" : "Horizontales"); };
        f.cambia = [this](int) { m_aj.vistaInicio = m_aj.vistaInicio == 1 ? 0 : 1; m_aj.guardar(); m_ui.ponVerticales(m_aj.vistaInicio == 1); };
        f.pulsa = [c = f.cambia] { c(1); };
        f.queda = true;
        return f;
    }
    if (k == "homebrew") return inter("Pestaña de homebrew", [this] { return !m_aj.sinPestana.contains(noua::kHomebrew); }, [this] { verPestana(noua::kHomebrew); });
    if (k == "ajustes") return accion("Ajustes", [this] { ajustes(); });
    if (k == "desarrollador") return inter("Modo desarrollador", [this] { return m_aj.desarrollador; }, [this] { ponerDesarrollador(!m_aj.desarrollador); });
    if (k == "suspender") return accion("Suspender", [this] { m_lanzador.enterSleep(); });
    if (k == "acerca") return accion("Acerca de", [this] { m_acercaRapido = true; ajAcerca(); });
    Fila f = accion("Apagar", [this] { energia(); });
    f.roja = true;
    return f;
}

std::vector<std::string> NouaActivity::personalizables() const {
    std::vector<std::string> o;
    for (const auto& k : ordenRapido()) if (opRapida(k)->tipo == 0) o.push_back(k);
    return o;
}
void NouaActivity::limitarRapido() { // (de versiones anteriores podían quedar más)
    int botones = 0, accesos = 0;
    bool cambio = false;
    for (const auto& k : personalizables()) {
        if (!m_aj.rapido.contains(k)) continue;
        int& n = m_aj.rapidoBoton.contains(k) ? botones : accesos;
        if (n < (&n == &botones ? 4 : kAccesos)) { ++n; continue; }
        m_aj.rapido.erase(k);
        cambio = true;
    }
    if (cambio) m_aj.guardar();
}

// Arriba el brillo y el volumen; luego tus botones (hasta 4) y tus accesos (hasta 5), primero los que se encienden y apagan; Apagar;
// y abajo de Apagar, las notificaciones: la canción que suena y cómo va la actualización.
void NouaActivity::rapidoAbierto() { // cada vez que se abre, busca actualización sin avisar (la del día lleva su propia cuenta)
    if (m_ota != Ota::Nada || bib::g_minimo) return;
    otaBuscar(true);
    m_otaAcerca = true;
}
std::vector<Fila> NouaActivity::panelRapido() {
    limitarRapido();
    std::vector<Fila> r;
    r.push_back(filaRapida("brillo"));
    r.push_back(filaRapida("volumen"));
    for (const int vuelta : {0, 1, 2}) // los botones; luego los interruptores; luego los accesos (cada grupo, en tu orden)
        for (const auto& k : personalizables()) {
            const bool botones = vuelta == 0;
            if (!m_aj.rapido.contains(k) || m_aj.rapidoBoton.contains(k) != botones) continue;
            if (k == "orden" && m_ui.enPagina() >= 2) continue;
            Fila f = filaRapida(k);
            if (!botones && (f.clase == Fila::Interruptor) != (vuelta == 1)) continue;
            f.icono = botones ? opRapida(k)->icono : nullptr;
            r.push_back(std::move(f));
        }
    r.push_back(filaRapida("apagar"));
    std::vector<Fila> av;
    m_cancionPanel = m_aj.musica && m_audio.hayMusica() ? m_audio.nombrePista() : std::string();
    if (!m_cancionPanel.empty()) {
        Fila m;
        m.nombre = m_cancionPanel;
        m.progreso = [this] { const double d = m_audio.duracion(); return d > 0 ? std::clamp(static_cast<float>(m_audio.segundos() / d), 0.f, 1.f) : 0.f; };
        m.dice = [this] {
            auto mmss = [](double t) { const int s = std::max(0, static_cast<int>(t)); char b[16]; std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); return std::string(b); };
            const double d = m_audio.duracion();
            return d > 0 ? mmss(std::min(m_audio.segundos(), d)) + " / " + mmss(d) : mmss(m_audio.segundos());
        };
        m.pulsa = [this] { abrirMusica([this] { abrirRapido(m_cancionPanel); }); }; // A: el reproductor
        m.queda = true;
        av.push_back(std::move(m));
    }
    if (m_ota == Ota::Hay) { // la encontró: A lleva a descargarla
        Fila d;
        d.nombre = "nouaNX " + m_otaV.nombre;
        d.sub = "Versión nueva";
        d.pulsa = [this, n = d.nombre] { m_actRapido = n; ajActualizar(); };
        d.azul = camino(); // el camino azul empieza aquí y acaba en "Descargar e instalar"
        av.push_back(std::move(d));
    }
    if (m_ota == Ota::Bajando || m_ota == Ota::Lista) { // cómo va la descarga
        Fila d;
        d.nombre = "nouaNX " + m_otaV.nombre;
        d.pulsa = [this, n = d.nombre] { m_actRapido = n; ajActualizar(); };
        d.azul = camino();
        d.progreso = [this] { return m_ota == Ota::Lista ? 1.f : m_ota == Ota::Bajando ? std::clamp(m_otaPor.load(), 0, 99) / 100.f : -1.f; };
        d.llena = true;
        av.push_back(std::move(d));
    }
    if (!av.empty()) {
        Fila g;
        g.clase = Fila::Dato;
        g.grupo = true;
        g.nombre = "Notificaciones";
        r.push_back(std::move(g));
        for (auto& f : av) r.push_back(std::move(f));
    }
    return r;
}

std::vector<Fila> NouaActivity::filasPersonas() const {
    std::vector<Fila> r;
    for (const Persona& p : m_personas) {
        Fila f;
        f.nombre = p.nombre;
        f.foto = p.foto.get();
        f.redonda = true;
        f.activa = p.uid.uid[0] == m_uid.uid[0] && p.uid.uid[1] == m_uid.uid[1];
        if (f.activa) f.sub = "Usuario activo";
        r.push_back(std::move(f));
    }
    return r;
}
std::vector<Fila> NouaActivity::panelUsuarios() {
    std::vector<Fila> r = filasPersonas();
    for (size_t i = 0; i < r.size(); ++i)
        if (const Persona& p = m_personas[i]; !r[i].activa) r[i].pulsa = [this, uid = p.uid, n = p.nombre] { ponerUsuario(uid, n); m_ui.aviso("Ahora juega " + n); };
    Fila a;
    a.separa = true;
    a.nombre = "Agregar usuario";
    a.pulsa = [this] {
        m_lanzador.launchUserCreator();
    };
    r.push_back(a);
    Fila p;
    p.nombre = "Administrar perfiles";
    p.pulsa = [this] {
        m_lanzador.launchUserPage(uidNx(m_uid));
    };
    r.push_back(p);
    return r;
}
void NouaActivity::ponerUsuario(bib::AccountUidLike uid, const std::string& n) {
    m_uid = uid;
    m_aj.usuario = n;
    m_aj.uid = uidTexto(uid);
    m_aj.guardar();
    for (Game& g : m_juegos) g.playSeconds = 0; // las horas son de cada quien
    publicar();
    m_t = std::max(m_t, 2.f);
    pedirTiempos();
}

// ---------------------------------------------------------------- ajustes

namespace {
// Cuánto espera la pantalla de bloqueo sin que la toquen para suspender la consola (0: nunca)
constexpr struct { const char* n; float s; } kTiempoBloqueo[7] = {{"15 s", 15}, {"30 s", 30}, {"1 min", 60}, {"2 min", 120}, {"5 min", 300}, {"10 min", 600}, {"Nunca", 0}};
struct Filas { // para armar un panel sin repetir
    std::vector<Fila> r;
    Fila& accion(std::string n, std::function<void()> f, std::string sub = "") { Fila x; x.nombre = std::move(n); x.sub = std::move(sub); x.pulsa = std::move(f); r.push_back(std::move(x)); return r.back(); }
    void dato(std::string n, std::function<std::string()> v) { Fila x; x.clase = Fila::Dato; x.nombre = std::move(n); x.dice = std::move(v); r.push_back(std::move(x)); }
    void dato(std::string n, std::string v) { dato(std::move(n), [v = std::move(v)] { return v; }); }
    Fila& inter(std::string n, std::function<bool()> si, std::function<void()> f) { Fila x; x.clase = Fila::Interruptor; x.nombre = std::move(n); x.si = std::move(si); x.pulsa = std::move(f); r.push_back(std::move(x)); return r.back(); }
    void grupo(std::string n) { dato(std::move(n), ""); r.back().grupo = true; }
    void valor(std::string n, std::function<std::string()> v, std::function<void(int)> f) { Fila x; x.clase = Fila::Valor; x.nombre = std::move(n); x.dice = std::move(v); x.cambia = std::move(f); r.push_back(std::move(x)); }
    void barra(std::string n, std::function<int()> v, std::function<void(int)> f) { Fila x; x.clase = Fila::Barra; x.nombre = std::move(n); x.num = std::move(v); x.cambia = std::move(f); r.push_back(std::move(x)); }
};
int gira(int v, int d, int lo, int hi) { v += d; return v > hi ? lo : v < lo ? hi : v; }
std::string dos(int v) { char b[16]; std::snprintf(b, sizeof b, "%02d", v); return b; }
} // namespace

void NouaActivity::ponerTema() { m_ui.tema(m_aj.color(m_hora), colorPropio()); }
C NouaActivity::colorPropio() const { return deHsv(m_aj.matiz / 360.f, m_aj.saturacion / 100.f, m_aj.brillo / 100.f); }
Fila NouaActivity::filaTema(std::function<void()> atras) {
    Fila f;
    f.clase = Fila::Valor;
    f.nombre = "Tema";
    f.dice = [this] { return std::string(noua::tono(m_aj.tema).nombre); };
    f.pulsa = [this, atras] { elegirTema(atras); };
    return f;
}
void NouaActivity::elegirTema(std::function<void()> atras) {
    using namespace noua;
    std::vector<Fila> r;
    for (const int t : {kTransparente, kClaro, kOscuro, kAutomatico, kTransOscuro, kAdaptativo, kPersonalizado}) {
        Fila f;
        f.nombre = tono(t).nombre;
        f.tono = t;
        f.queda = true;
        f.activa = m_aj.tema == t;
        f.pulsa = [this, t, atras] {
            m_aj.tema = t;
            ponerTema();
            m_aj.guardar();
            if (t == kAutomatico) m_ui.aviso("Claro desde las 8 a. m. y oscuro desde las 8 p. m.");
            if (t == kTransOscuro) m_ui.aviso("Transparente desde las 8 a. m. y oscuro desde las 8 p. m.");
            if (t == kPersonalizado) ajColor([this, atras] { elegirTema(atras); });
            else elegirTema(atras);
        };
        if (t == kAutomatico) f.sub = "Claro de día, oscuro de noche";
        if (t == kTransOscuro) f.sub = "De noche cambia a oscuro";
        if (t == kAdaptativo) f.sub = "Toma el color del juego";
        if (t == kPersonalizado) f.sub = "Elige tu color";
        r.push_back(std::move(f));
    }
    m_ui.abrirPanel("Color del tema", std::move(r), false, atras);
}
void NouaActivity::ajColor(std::function<void()> atras) {
    using namespace noua;
    auto aplica = [this] { ponerTema(); m_aj.guardar(); };
    Filas f;
    Fila m;
    m.clase = Fila::Dato;
    m.tono = kPersonalizado;
    m.nombre = "Tu color";
    m.dice = [this] {
        const C c = colorPropio();
        char b[16];
        std::snprintf(b, sizeof b, "#%02X%02X%02X", static_cast<int>(std::lround(c.r * 255)), static_cast<int>(std::lround(c.g * 255)), static_cast<int>(std::lround(c.b * 255)));
        return std::string(b);
    };
    f.r.push_back(m);
    auto barra = [&](const char* n, int* v, int tope, int paso, std::function<C(float)> pinta) {
        Fila b;
        b.clase = Fila::Barra;
        b.nombre = n;
        b.num = [v, tope] { return static_cast<int>(std::lround(*v * 100.f / tope)); };
        if (tope == 100) b.dice = [v] { return std::to_string(*v) + "%"; };
        b.cambia = [v, tope, paso, aplica](int d) { // el matiz da la vuelta
            *v = tope == 100 ? std::clamp(*v + d * paso, 0, tope) : (*v + d * paso + tope + 1) % (tope + 1);
            aplica();
        };
        b.pon = [v, tope, aplica](float q) { *v = std::clamp(static_cast<int>(std::lround(q * tope)), 0, tope); aplica(); };
        b.pinta = std::move(pinta);
        f.r.push_back(std::move(b));
    };
    barra("Color", &m_aj.matiz, 359, 3, [](float q) { return deHsv(q * .997f, .9f, 1); });
    barra("Intensidad", &m_aj.saturacion, 100, 2, [this](float q) { return deHsv(m_aj.matiz / 360.f, q, std::max(.35f, m_aj.brillo / 100.f)); });
    barra("Brillo", &m_aj.brillo, 100, 2, [this](float q) { return deHsv(m_aj.matiz / 360.f, m_aj.saturacion / 100.f, q); });
    m_ui.abrirPanel("Tema personalizado", std::move(f.r), false, atras);
}
Fila NouaActivity::filaBrillo() {
    Fila b;
    b.clase = Fila::Barra;
    b.nombre = "Brillo";
    b.num = [this] { return static_cast<int>(std::lround(std::max(0.f, m_rapido.brightness) * 100)); };
    b.cambia = [this](int d) {
        if (m_rapido.brightness < 0) return;
        ++m_toques;
        m_rapido.brightness = std::clamp(m_rapido.brightness + d * .05f, .05f, 1.f);
        bib::setBrightness(m_rapido.brightness);
    };
    b.pon = [this](float q) {
        const float v = std::clamp(std::round(q * 100) / 100, .05f, 1.f);
        if (m_rapido.brightness < 0 || std::fabs(v - m_rapido.brightness) < .005f) return;
        ++m_toques;
        bib::setBrightness(m_rapido.brightness = v);
    };
    return b;
}
Fila NouaActivity::filaOrden(bool homebrew) {
    Fila f;
    f.clase = Fila::Valor;
    f.nombre = homebrew ? "Orden de homebrew" : "Orden de los juegos";
    bool& cual = homebrew ? m_aj.alfabeticoHb : m_aj.alfabetico;
    f.dice = [&cual] { return std::string(cual ? "Alfabético" : "Recientes"); };
    f.cambia = [this, &cual](int) { cual = !cual; m_aj.guardar(); publicar(); };
    return f;
}
void NouaActivity::reiniciar() {
    Fila s{.nombre = "Reiniciar el sistema"}, h{.nombre = "Reiniciar en hekate"}, n{.nombre = "Cancelar"};
    s.pulsa = [this] { m_lanzador.reboot(); };
    h.pulsa = [this] { if (!m_lanzador.rebootToHekate()) m_ui.aviso("No se pudo entrar a hekate"); };
    m_ui.preguntar(abierto() ? "Reiniciar. Se cierra " + nombreAbierto() + " y se pierde lo que no hayas guardado." : "Reiniciar", {s, h, n});
}

void NouaActivity::desactivar() { // vuelve el menú de Nintendo; noua-nx.nro lo reactiva
    if (!std::filesystem::exists("sdmc:/switch/noua-nx/noua-nx.nro")) { m_ui.aviso("Falta noua-nx.nro para poder volver. Actualiza nouaNX primero"); return; }
    if (!std::filesystem::exists("sdmc:/hbmenu.nro") && !std::filesystem::exists("sdmc:/hbmenu.nro.noua-original")) { m_ui.aviso("Falta hbmenu.nro en la tarjeta SD: sin él no podrías volver a nouaNX"); return; }
    if (comun::ota::leer("sdmc:").fase == "lista") { m_ui.aviso("Termina primero de instalar la actualización"); return; }
    Fila no{.nombre = "Cancelar"}, si{.nombre = "Desactivar y reiniciar", .roja = true};
    si.pulsa = [this] {
        AppletLauncher::restoreHbmenu(); // el Álbum abre el menú homebrew de siempre
        if (comun::activar::desactivar("sdmc:") != comun::activar::Fue::Bien) { m_ui.aviso("No se pudo desactivar. Todo sigue igual"); return; }
        m_lanzador.reboot();
    };
    m_ui.preguntar("¿Desactivar nouaNX? La consola se reinicia con el menú de Nintendo." + std::string(abierto() ? " Se cierra " + nombreAbierto() + "." : "")
        + " Para volver, abre nouaNX desde el menú homebrew.", {no, si});
}

void NouaActivity::ajustes() {
    m_mueve.clear();
    m_cs = bib::readConsoleSettings();
    Filas f;
    f.grupo("Menú de inicio"); // cómo se ve y cómo se usa nouaNX
    f.accion("Apariencia", [this] { ajPantalla(); });
    f.accion("Pestañas y juegos", [this] { ajJuegos(); });
    f.accion("Pantalla de bloqueo", [this] { ajBloqueo(); });
    f.accion("Botones y accesos", [this] { ajBotones(); });
    f.accion("Sonido y música", [this] { ajSonido(); });
    f.grupo("Consola"); // lo de la Switch
    f.accion("Internet y Bluetooth", [this] { ajRed(); });
    f.accion("Pantalla y energía", [this] { ajEnergia(); });
    f.accion("Controles", [this] { ajControles(); });
    f.accion("Fecha y hora", [this] { ajFecha(); });
    f.accion("Usuarios", [this] {
        auto r = panelUsuarios();
        Filas x;
        Fila& p = x.inter("Preguntar quién juega", [this] { return m_aj.preguntaUsuario; }, [this] { m_aj.preguntaUsuario = !m_aj.preguntaUsuario; m_aj.guardar(); });
        p.sub = m_personas.size() < 2 ? "Cada vez que abras algo de la pestaña Juegos, cuando haya más de un usuario" : "Cada vez que abras algo de la pestaña Juegos";
        p.separa = true;
        r.push_back(std::move(x.r.front()));
        m_ui.abrirPanel("Usuarios", std::move(r), true);
    });
    f.accion("Pasar del teléfono", [this] { ajPasar(); });
    f.grupo("Sistema");
    f.accion("Actualizaciones", [this] { m_actRapido.clear(); ajActualizar(); }).azul = camino();
    f.accion("Acerca de", [this] { m_acercaRapido = false; ajAcerca(); });
    m_ui.abrirAjustes(std::move(f.r));
}

void NouaActivity::verFondo() {
    m_ui.vista = static_cast<noua::Bloqueo>(m_aj.vistaBloqueo);
    m_ui.fotoInicio = m_aj.fotoInicio && !m_aj.foto.empty() && !bib::g_minimo;
    const bool falta = !m_foto && !m_aj.foto.empty() && !bib::g_minimo && (m_aj.fotoInicio || m_ui.vista == noua::Bloqueo::Foto);
    if (!falta || m_fotoJob.valid()) return;
    m_fotoNueva = false;
    m_fotoJob = std::async(std::launch::async, [de = m_aj.foto] {
        aparte();
        Cruda c;
        bib::ArtKind k;
        try {
            if (bib::readShown(bib::kFondo, c.px, c.w, c.h, k)) return c;
            if (abrirFoto(de, c.px, c.w, c.h, 1280)) bib::writeShown(bib::kFondo, c.px, c.w, c.h, bib::ArtKind::Banner);
            else c.px.clear();
        } catch (const std::exception&) { c.px.clear(); }
        return c;
    });
}
// Hasta la 1.8.82 nouaNX traía su propio wallpaper y lo copiaba a la carpeta wallpapers: se quita una vez, si sigue siendo ese.
void NouaActivity::quitarFondoViejo() {
    if (!m_aj.fondoNoua) return;
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string a = std::string(kWallpapers) + "/noua.jpg";
    const auto tam = fs::file_size(a, ec);
    if (!ec && (tam == 302625 || tam == 758967)) {
        fs::remove(a, ec);
        if (m_aj.foto == a) {
            m_aj.foto.clear();
            m_aj.fotoInicio = false;
            if (m_aj.vistaBloqueo == static_cast<int>(noua::Bloqueo::Foto)) m_aj.vistaBloqueo = static_cast<int>(noua::Bloqueo::Luces);
            fs::remove(bib::kFondo, ec);
        }
    }
    ec.clear();
    fs::remove_all(std::string(bib::kAssets) + "wallpapers", ec); // la copia que venía en el zip
    m_aj.fondoNoua = false;
    m_aj.guardar();
}
Tex NouaActivity::lucesNoua() { // es un degradado: basta chico
    if (!m_luces) {
        const auto px = noua::luces(320, 180, noua::kTonoNoua, noua::kSatNoua, true);
        auto t = std::make_unique<nxui::Texture>();
        if (t->loadFromPixels(app().gpu(), app().renderer(), px.data(), 320, 180)) m_luces = std::move(t);
    }
    return m_luces.get();
}
void NouaActivity::usarFoto(bool inicio) { // ya hay una elegida: solo decir dónde va
    if (inicio) {
        m_aj.fotoInicio = true;
        if (m_aj.vistaBloqueo == static_cast<int>(noua::Bloqueo::Color)) m_aj.vistaBloqueo = static_cast<int>(noua::Bloqueo::Foto); // que el bloqueo muestre la misma
    } else m_aj.vistaBloqueo = static_cast<int>(noua::Bloqueo::Foto);
    m_aj.guardar();
    verFondo();
}
void NouaActivity::ponerFoto(const std::string& ruta, bool inicio) {
    if (m_fotoJob.valid()) return m_ui.aviso("Espera a que termine la foto anterior");
    m_ui.aviso("Preparando la foto…");
    m_fotoNueva = true;
    m_fotoInicio = inicio;
    m_fotoJob = std::async(std::launch::async, [ruta] {
        aparte();
        Cruda c;
        c.ruta = ruta;
        try {
            if (abrirFoto(ruta, c.px, c.w, c.h, 1280)) bib::writeShown(bib::kFondo, c.px, c.w, c.h, bib::ArtKind::Banner);
            else c.px.clear();
        } catch (const std::exception&) { c.px.clear(); }
        return c;
    });
}
void NouaActivity::ajFotos(bool inicio) {
    m_fotosPara = inicio;
    if (m_fotosVistas && m_ui.panel() != "Elegir foto") { // se volvió a abrir antes de soltar lo anterior
        m_fotosCorta = true;
        if (m_fotosJob.valid()) m_fotosJob.get();
        for (Foto& x : m_fotos) soltar(std::move(x.t));
        m_fotos.clear();
        m_fotosVistas = false;
    }
    if (!m_fotosVistas) { // primero los nombres y luego, una por una, sus miniaturas
        if (m_fotosJob.valid()) m_fotosJob.wait();
        m_fotosVistas = true;
        m_fotosCorta = false;
        m_fotosListas = false;
        m_fotosNuevas.clear(); m_fotosPx.clear();
        m_fotosJob = std::async(std::launch::async, [this] {
            aparte();
            namespace fs = std::filesystem;
            std::error_code ec;
            auto sirve = [](const fs::path& p) { // (las que empiezan con punto las deja la Mac y no son imágenes)
                std::string x = p.extension().string();
                for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                return p.filename().string()[0] != '.' && (x == ".jpg" || x == ".jpeg" || x == ".png");
            };
            std::vector<Foto> v;
            for (fs::recursive_directory_iterator it(kWallpapers, ec), fin; !ec && it != fin && !m_fotosCorta; it.increment(ec))
                if (sirve(it->path())) v.push_back({it->path().string(), it->path().stem().string(), false, nullptr});
            std::sort(v.begin(), v.end(), [](const Foto& a, const Foto& b) { return a.nombre < b.nombre; });
            if (v.size() > 120) v.resize(120);
            std::vector<std::string> cap;
            const bool nand = montarAlbum();
            for (const char* raiz : {kAlbumSd, kAlbumNand}) {
                if (raiz == kAlbumNand && !nand) continue;
                ec.clear();
                for (fs::recursive_directory_iterator it(raiz, ec), fin; !ec && it != fin && !m_fotosCorta; it.increment(ec))
                    if (sirve(it->path())) cap.push_back(it->path().string());
            }
            std::sort(cap.begin(), cap.end(), [](const std::string& a, const std::string& b) { return a.substr(a.rfind('/') + 1) > b.substr(b.rfind('/') + 1); }); // empiezan por su fecha
            if (cap.size() > 80) cap.resize(80);
            static const char* const mes[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};
            for (const std::string& c : cap) { // 2026121518420000-….jpg
                const std::string n = c.substr(c.rfind('/') + 1);
                std::string bonito = n;
                if (n.size() > 12 && std::all_of(n.begin(), n.begin() + 12, [](char q) { return q >= '0' && q <= '9'; })) {
                    const int m = std::atoi(n.substr(4, 2).c_str());
                    if (m >= 1 && m <= 12) bonito = std::to_string(std::atoi(n.substr(6, 2).c_str())) + " " + mes[m - 1] + " " + n.substr(0, 4) + ", " + n.substr(8, 2) + ":" + n.substr(10, 2);
                }
                v.push_back({c, bonito, true, nullptr});
            }
            std::vector<std::string> rutas;
            for (const Foto& x : v) rutas.push_back(x.ruta);
            { std::lock_guard<std::mutex> lk(m_mu); m_fotosNuevas = std::move(v); m_fotosListas = true; }
            for (const std::string& q : rutas) {
                if (m_fotosCorta) return;
                Cruda c;
                c.ruta = q;
                try { if (!abrirFoto(q, c.px, c.w, c.h, 192)) continue; } catch (const std::exception&) { continue; }
                std::lock_guard<std::mutex> lk(m_mu);
                m_fotosPx.push_back(std::move(c));
            }
        });
    }
    Filas f;
    bool buscando;
    { std::lock_guard<std::mutex> lk(m_mu); buscando = !m_fotosListas || !m_fotosNuevas.empty(); }
    f.accion("Pasar del teléfono", [this, inicio] { abrirTelefono(noua::Telefono::Fondos, [this, inicio] { ajFotos(inicio); }); }).queda = true;
    f.grupo("Carpeta noua_nx/wallpapers de la microSD");
    if (m_fotos.empty() || m_fotos.front().captura) f.dato(buscando ? "Buscando…" : "Vacía: agrega JPG o PNG", "");
    bool capturas = false;
    for (const Foto& x : m_fotos) {
        if (x.captura && !capturas) { capturas = true; f.grupo("Capturas del Álbum"); }
        Fila& q = f.accion(x.nombre, [this, r = x.ruta, inicio] { ponerFoto(r, inicio); });
        q.queda = true;
        q.ancha = true;
        q.foto = x.t.get();
        q.activa = x.ruta == m_aj.foto;
    }
    m_ui.abrirPanel("Elegir foto", std::move(f.r), false, [this, inicio] { inicio ? ajPantalla() : ajBloqueo(); });
}
void NouaActivity::pasoFotos() { // en cada cuadro
    if (listo(m_fotoJob)) {
        Cruda c = m_fotoJob.get();
        auto t = std::make_unique<nxui::Texture>();
        const bool bien = !c.px.empty() && t->loadFromPixels(app().gpu(), app().renderer(), c.px.data(), c.w, c.h);
        if (bien) { soltar(std::move(m_foto)); m_foto = std::move(t); }
        if (m_fotoNueva) {
            if (bien) {
                m_aj.foto = c.ruta;
                usarFoto(m_fotoInicio);
                m_ui.aviso(m_fotoInicio ? "Tu foto ya es el fondo de pantalla" : "Tu foto ya sale en el bloqueo");
            } else m_ui.aviso("No se pudo abrir esa imagen");
        } else if (!bien) { m_ui.fotoInicio = false; } // se borró: la imagen de cada juego
        if (m_ui.panel() == "Elegir foto") ajFotos(m_fotosPara);
        app().requestRedraw();
    }
    if (!m_fotosVistas) return;
    if (m_ui.panel() != "Elegir foto") { // se cerró: ya no hacen falta
        m_fotosCorta = true;
        if (m_fotosJob.valid() && !listo(m_fotosJob)) return;
        if (m_fotosJob.valid()) m_fotosJob.get();
        for (Foto& x : m_fotos) soltar(std::move(x.t));
        m_fotos.clear();
        m_fotosPx.clear(); m_fotosNuevas.clear();
        m_fotosVistas = false;
        return;
    }
    bool cambio = false;
    Cruda c;
    {
        std::lock_guard<std::mutex> lk(m_mu);
        if (m_fotosListas && m_fotos.empty() && !m_fotosNuevas.empty()) { m_fotos = std::move(m_fotosNuevas); m_fotosNuevas.clear(); cambio = true; }
        else if (m_fotosListas && m_fotos.empty() && !m_fotosCorta) { cambio = true; m_fotosCorta = true; } // no hay ninguna
        if (!m_fotosPx.empty()) { c = std::move(m_fotosPx.front()); m_fotosPx.pop_front(); }
    }
    if (!c.px.empty())
        for (Foto& x : m_fotos)
            if (x.ruta == c.ruta) {
                auto t = std::make_unique<nxui::Texture>();
                if (t->loadFromPixels(app().gpu(), app().renderer(), c.px.data(), c.w, c.h)) { x.t = std::move(t); cambio = true; }
                break;
            }
    if (cambio) { ajFotos(m_fotosPara); app().requestRedraw(); }
}

static const char* const kNombrePestana[noua::kPaginas] = {"Juegos", "Homebrew", "Sistema", "Colecciones"};
constexpr int kMinPestanas = 2; // siempre se ven dos o más
void NouaActivity::ponPestanas(bool alPrincipal) {
    std::vector<int> o; // cada una, una sola vez; las que falten, al final
    for (int p : m_aj.ordenPestana) if (p >= 0 && p < noua::kPaginas && std::find(o.begin(), o.end(), p) == o.end()) o.push_back(p);
    for (int p = 0; p < noua::kPaginas; ++p) if (std::find(o.begin(), o.end(), p) == o.end()) o.push_back(p);
    m_aj.ordenPestana = o;
    auto& no = m_aj.sinPestana;
    std::erase_if(no, [](int p) { return p < 0 || p >= noua::kPaginas; });
    while (noua::kPaginas - static_cast<int>(no.size()) < kMinPestanas) no.erase(no.begin());
    if (m_aj.principal < 0 || m_aj.principal >= noua::kPaginas) m_aj.principal = 0;
    while (no.contains(m_aj.principal)) m_aj.principal = (m_aj.principal + 1) % noua::kPaginas;
    std::erase_if(o, [&](int p) { return no.contains(p); });
    m_ui.ponPestanas(std::move(o), m_aj.principal, alPrincipal);
}
void NouaActivity::verPestana(int p) {
    auto& no = m_aj.sinPestana;
    if (!no.erase(p)) {
        if (noua::kPaginas - static_cast<int>(no.size()) <= kMinPestanas) { m_ui.aviso("Debe haber al menos dos pestañas"); return; }
        no.insert(p);
    }
    ponPestanas();
    m_aj.guardar();
}
void NouaActivity::moverPestana(int p, int a) { // p pasa al lugar de a (las demás se recorren)
    auto& o = m_aj.ordenPestana;
    const auto de = std::find(o.begin(), o.end(), p), en = std::find(o.begin(), o.end(), a);
    if (de == o.end() || en == o.end() || de == en) return;
    if (de < en) std::rotate(de, de + 1, en + 1); else std::rotate(en, de, de + 1);
    ponPestanas();
    m_aj.guardar();
}

// Las pestañas (A toma una para moverla con ↑ ↓, como en el panel rápido; ← → la muestra o la oculta) y lo que llevan.
void NouaActivity::ajJuegos() {
    static const char* const titulo = "Pestañas y juegos";
    if (m_ui.panel() != titulo) m_pestMueve = -1;
    Filas f;
    f.grupo("Pestañas: A para moverlas, ← → para mostrarlas u ocultarlas");
    int elegida = -1;
    for (const int p : m_aj.ordenPestana) {
        Fila x;
        x.clase = Fila::Valor;
        x.nombre = kNombrePestana[p];
        x.agarra = x.queda = x.callada = true;
        x.dice = [this, p] { return std::string(m_aj.sinPestana.contains(p) ? "Oculta" : "Visible"); };
        x.cambia = [this, p](int) { if (m_pestMueve < 0) { verPestana(p); m_audio.play("navigation"); } };
        x.pulsa = [this, p] {
            if (m_pestMueve < 0) { m_pestMueve = p; m_audio.play("activation"); }
            else { if (m_pestMueve != p) moverPestana(m_pestMueve, p); m_pestMueve = -1; m_audio.play("confirm"); }
            ajJuegos();
        };
        if (p == m_pestMueve) { x.activa = true; x.sub = "Muévela con ↑ ↓ y déjala con A"; elegida = static_cast<int>(f.r.size()); }
        f.r.push_back(std::move(x));
    }
    f.valor("Principal", [this] { return std::string(kNombrePestana[m_aj.principal]); }, [this](int d) {
        do m_aj.principal = gira(m_aj.principal, d < 0 ? -1 : 1, 0, noua::kPaginas - 1); while (m_aj.sinPestana.contains(m_aj.principal));
        m_aj.guardar();
        ponPestanas(true);
    });
    f.grupo("Juegos y homebrew");
    f.r.push_back(filaOrden(false));
    f.r.push_back(filaOrden(true));
    f.accion("Juegos ocultos", [this] { ajOcultos(); }).queda = true;
    f.accion("Carátulas", [this] { ajCaratulas(); });
    m_ui.abrirPanel(titulo, std::move(f.r), false, [this] { m_pestMueve = -1; ajustes(); });
    if (elegida >= 0) m_ui.elegirFila(elegida);
    m_ui.alTeclear(m_pestMueve < 0 ? std::function<bool(Boton)>() : [this](Boton b) {
        const auto& o = m_aj.ordenPestana;
        const int n = static_cast<int>(std::find(o.begin(), o.end(), m_pestMueve) - o.begin()), a = n + (b == Boton::Aba ? 1 : -1);
        if (b == Boton::Arr || b == Boton::Aba) {
            if (a >= 0 && a < static_cast<int>(o.size())) { moverPestana(m_pestMueve, o[static_cast<size_t>(a)]); m_audio.play("navigation"); }
            ajJuegos();
            return true;
        }
        if (b == Boton::B) { m_pestMueve = -1; m_audio.play("confirm"); ajJuegos(); return true; }
        return b == Boton::Izq || b == Boton::Der;
    });
}
// Lo que hace cada botón y a dónde llega.
void NouaActivity::ajBotones() {
    Filas f;
    f.accion("Panel rápido", [this] { ajRapido(); }, "Qué opciones lleva y en qué orden").queda = true;
    f.accion("Botón −", [this] { ajMenos(); }, "Abre " + nombreMenos()).queda = true;
    f.inter("Luz del botón HOME", [this] { return m_aj.luzHome; }, [this] {
        m_aj.luzHome = !m_aj.luzHome;
        m_aj.guardar();
        m_ui.aviso(m_aj.luzHome ? "La luz de HOME avisará de las actualizaciones" : "La luz de HOME se queda apagada");
    });
    f.accion("Ver el tutorial", [this] { m_ui.tutorial(); }, "Un recorrido corto por la interfaz").separa = true;
    m_ui.abrirPanel("Botones y accesos", std::move(f.r), false, [this] { ajustes(); });
}

// ---------------------------------------------------------------- colecciones

const std::vector<Elem>& NouaActivity::deColeccion(const Elem& e) {
    static const std::vector<Elem> nada;
    const auto i = m_dentro.find(e.id);
    return i == m_dentro.end() ? nada : i->second;
}
std::set<std::string>* NouaActivity::coleccion(const std::string& nombre) {
    for (auto& [n, lleva] : m_aj.colecciones) if (n == nombre) return &lleva;
    return nullptr;
}
void NouaActivity::abrirColeccion(const Elem* e) {
    if (e && e->accion == "nueva") return nuevaColeccion("");
    const std::string antes = m_ui.coleccion;
    m_ui.coleccion = e ? e->nombre : "";
    publicar();
    m_ui.entrar(e ? 0 : idColeccion(antes));
}
// Pide un nombre que no tenga otra. f recibe el ya revisado.
static std::string sinOrillas(std::string t) {
    while (!t.empty() && t.back() == ' ') t.pop_back();
    t.erase(0, std::min(t.size(), t.find_first_not_of(' ')));
    return t;
}
void NouaActivity::nuevaColeccion(const std::string& k) {
    m_ui.pedirTexto("Nueva colección", "Por ejemplo: Para jugar en familia", "", 40, [this, k](std::string t) {
        t = sinOrillas(std::move(t));
        if (t.empty()) return;
        if (coleccion(t)) { m_ui.aviso("Ya tienes una colección con ese nombre"); return; }
        m_aj.colecciones.emplace_back(t, k.empty() ? std::set<std::string>{} : std::set<std::string>{k});
        m_aj.guardar();
        publicar();
        if (!k.empty()) { m_ui.aviso("Se agregó a " + t); return; }
        m_ui.elegir(idColeccion(t), noua::kColecciones);
        ajColeccion(t);
    });
}
void NouaActivity::opcionesColeccion(const Elem* e) {
    if (e && e->accion == "nueva") return;
    opcionesColeccion(e ? e->nombre : m_ui.coleccion);
}
void NouaActivity::opcionesColeccion(const std::string& nombre) {
    Fila juegos{.nombre = "Elegir juegos"}, cambia{.nombre = "Cambiar nombre"}, quita{.nombre = "Eliminar colección", .roja = true}, nada{.nombre = "Cancelar"};
    juegos.pulsa = [this, nombre] { ajColeccion(nombre); };
    cambia.pulsa = [this, nombre] {
        m_ui.pedirTexto("Cambiar nombre", "El de la colección", nombre, 40, [this, nombre](std::string t) {
            t = sinOrillas(std::move(t));
            if (t.empty() || t == nombre) return;
            if (coleccion(t)) { m_ui.aviso("Ya tienes una colección con ese nombre"); return; }
            for (auto& c : m_aj.colecciones) if (c.first == nombre) c.first = t;
            if (m_ui.coleccion == nombre) m_ui.coleccion = t;
            m_aj.guardar();
            publicar();
            if (m_ui.coleccion.empty()) m_ui.elegir(idColeccion(t), noua::kColecciones);
        });
    };
    quita.pulsa = [this, nombre] {
        Fila si{.nombre = "Eliminar", .roja = true}, no{.nombre = "Cancelar"};
        si.pulsa = [this, nombre] {
            std::erase_if(m_aj.colecciones, [&](const auto& c) { return c.first == nombre; });
            m_aj.guardar();
            publicar();
        };
        m_ui.preguntar("¿Eliminar " + nombre + "? Sus juegos se conservan.", {si, no});
    };
    m_ui.preguntar(nombre, {juegos, cambia, quita, nada});
}
void NouaActivity::ajColeccion(const std::string& nombre) {
    Filas f;
    for (const auto* v : {&m_juegos, &m_apps}) {
        std::vector<const Game*> o;
        for (const Game& g : *v) o.push_back(&g);
        if (o.empty()) continue;
        std::sort(o.begin(), o.end(), [](const Game* a, const Game* b) { return claveOrden(a->name) < claveOrden(b->name); });
        f.grupo(v == &m_juegos ? "Juegos" : "Homebrew");
        for (const Game* g : o) {
            const std::string k = llave(*g);
            f.inter(g->name, [this, nombre, k] { const auto* c = coleccion(nombre); return c && c->contains(k); }, [this, nombre, k] {
                auto* c = coleccion(nombre);
                if (!c) return;
                if (!c->erase(k)) c->insert(k);
                m_aj.guardar();
                publicar();
            });
        }
    }
    if (f.r.empty()) { m_ui.aviso("Todavía no hay juegos para agregar"); return; }
    m_ui.abrirPanel(nombre, std::move(f.r), false);
}
void NouaActivity::colecciones(const Elem& e) { // desde las opciones de un juego
    const Game* g = juego(e.id);
    if (!g) return;
    const std::string k = llave(*g);
    if (m_aj.colecciones.empty()) return nuevaColeccion(k);
    Filas f;
    for (const auto& c : m_aj.colecciones)
        f.inter(c.first, [this, n = c.first, k] { const auto* v = coleccion(n); return v && v->contains(k); }, [this, n = c.first, k] {
            auto* v = coleccion(n);
            if (!v) return;
            if (!v->erase(k)) v->insert(k);
            m_aj.guardar();
            m_repasa = true; // al salir de las opciones: si se quita de la que está abierta, su tarjeta se va
        });
    f.accion("Nueva colección", [this, k] { nuevaColeccion(k); }).separa = true;
    m_ui.abrirPanel("Colecciones", std::move(f.r), false);
}

// Los juegos que no salen en Juegos: desde aquí se abren o vuelven a salir.
void NouaActivity::ajOcultos() {
    std::vector<const Game*> v;
    for (const Game& g : m_juegos) if (m_aj.ocultos.contains(llave(g))) v.push_back(&g);
    if (v.empty()) { m_ui.aviso("No hay juegos ocultos. Se ocultan desde sus opciones, con +"); ajJuegos(); return; }
    std::sort(v.begin(), v.end(), [](const Game* a, const Game* b) { return claveOrden(a->name) < claveOrden(b->name); });
    Filas f;
    for (const Game* g : v) {
        Elem e;
        e.id = g->id;
        e.nombre = g->name;
        e.tipo = Tipo::Juego;
        e.oculto = true;
        f.accion(g->name, [this, e] {
            Fila jugar{.nombre = "Jugar"}, sale{.nombre = "Mostrar en Juegos"}, nada{.nombre = "Cancelar"};
            jugar.pulsa = [this, e] { m_ui.jugar(e); };
            sale.pulsa = [this, e] {
                ocultar(e);
                m_ui.aviso(e.nombre + " vuelve a salir en Juegos");
                if (m_ui.juegosOcultos) ajOcultos();
                else ajJuegos();
            };
            nada.pulsa = [this] { ajOcultos(); };
            m_ui.preguntar(e.nombre, {jugar, sale, nada});
        });
    }
    m_ui.abrirPanel("Juegos ocultos", std::move(f.r), false, [this] { ajJuegos(); });
}

void NouaActivity::ajMenos() {
    Filas f;
    f.grupo("En Juegos y Sistema");
    f.dato("Abre", [this] { return nombreMenos(); });
    auto pon = [this](std::string k, std::string n) { m_aj.menos = std::move(k); m_aj.menosNombre = std::move(n); m_aj.guardar(); ajMenos(); };
    Fila& s = f.accion("Menú de homebrew", [pon] { pon("", ""); });
    s.queda = true; s.separa = true; s.activa = m_aj.menos.empty();
    const char* const t[3] = {"Elegir un juego", "Elegir un homebrew", "Elegir algo de Sistema"};
    for (int p = 0; p < 3; ++p)
        if (!m_ui.pagina(p).empty() || (p == 1 && m_ui.ocultos) || (p == 0 && m_ui.juegosOcultos)) { Fila& x = f.accion(t[p], [this, p] { ajMenosDe(p); }); x.queda = true; }
    m_ui.abrirPanel("Botón −", std::move(f.r), false, [this] { ajBotones(); });
}
void NouaActivity::ajMenosDe(int pagina) {
    Filas f;
    std::set<std::uint64_t> ya;
    auto una = [&](const Game& g, const std::string& nombre) {
        const std::string k = llave(g);
        if (!ya.insert(g.id).second) return;
        Fila& x = f.accion(nombre, [this, k, nombre] { m_aj.menos = k; m_aj.menosNombre = nombre; m_aj.guardar(); ajMenos(); });
        x.queda = true;
        x.activa = m_aj.menos == k;
    };
    for (const Elem& e : m_ui.pagina(pagina))
        if (const Game* g = juego(e.id)) una(*g, e.nombre);
    if (pagina < 2) // los ocultos también se pueden elegir
        for (const Game& g : pagina ? m_apps : m_juegos)
            if (m_aj.ocultos.contains(llave(g))) una(g, g.name);
    static const char* const t[3] = {"Un juego para −", "Un homebrew para −", "Algo de Sistema para −"};
    m_ui.abrirPanel(t[pagina], std::move(f.r), false, [this] { ajMenos(); });
}

// Tu panel rápido: cada opción como botón, acceso (o barra) u oculta, en el orden que quieras.
// A toma una opción para moverla con ↑ ↓ (o tocando otra), y A otra vez la deja.
void NouaActivity::ajRapido() {
    limitarRapido();
    const std::vector<std::string> orden = personalizables(); // el brillo, el volumen y Apagar van siempre
    Filas f;
    f.grupo("Hasta 4 botones y 5 accesos");
    int elegida = -1;
    for (size_t n = 0; n < orden.size(); ++n) {
        const std::string k = orden[n];
        const OpRapida& q = *opRapida(k);
        Fila x;
        x.clase = Fila::Valor;
        x.nombre = q.nombre;
        x.agarra = true;
        x.queda = true;
        x.callada = true;
        x.dice = [this, k] {
            if (!m_aj.rapido.contains(k)) return std::string("Oculto");
            return std::string(m_aj.rapidoBoton.contains(k) ? "Botón" : "Acceso");
        };
        x.cambia = [this, k](int d) { // acceso → botón → oculto, y de vuelta; sin pasar de 4 botones ni de 5 accesos
            if (m_mueve.size()) return;
            const int ahora = !m_aj.rapido.contains(k) ? 2 : m_aj.rapidoBoton.contains(k) ? 1 : 0;
            auto lleno = [this, &k](int e) {
                if (e == 2) return false;
                int n = 0;
                for (const auto& o : personalizables()) n += o != k && m_aj.rapido.contains(o) && m_aj.rapidoBoton.contains(o) == (e == 1);
                return n >= (e == 1 ? 4 : kAccesos);
            };
            int sig = ahora;
            std::string ya;
            for (int v = 0; v < 3; ++v) {
                sig = (sig + (d < 0 ? -1 : 1) + 3) % 3;
                if (!lleno(sig)) break;
                if (ya.empty()) ya = sig == 1 ? "Ya hay 4 botones" : "Ya hay 5 accesos";
            }
            if (!ya.empty()) m_ui.aviso(ya);
            if (sig == 2) m_aj.rapido.erase(k); else m_aj.rapido.insert(k);
            if (sig == 1) m_aj.rapidoBoton.insert(k); else m_aj.rapidoBoton.erase(k);
            m_aj.guardar();
            m_audio.play("navigation");
        };
        x.pulsa = [this, k] {
            if (m_mueve.empty()) { m_mueve = k; m_audio.play("activation"); }
            else if (m_mueve != k) { moverRapida(m_mueve, k); m_mueve.clear(); m_audio.play("confirm"); }
            else { m_mueve.clear(); m_audio.play("confirm"); }
            ajRapido();
        };
        if (k == m_mueve) { x.activa = true; x.sub = "Muévela con ↑ ↓ y déjala con A"; elegida = static_cast<int>(n) + 1; }
        f.r.push_back(std::move(x));
    }
    f.accion("Dejar como venía", [this] {
        const bib::Ajustes d;
        m_aj.rapido = d.rapido; m_aj.rapidoBoton = d.rapidoBoton; m_aj.rapidoOrden.clear();
        m_mueve.clear();
        m_aj.guardar();
        ajRapido();
    }).queda = true;
    f.r.back().separa = true;
    m_ui.abrirPanel("Tu panel rápido", std::move(f.r), false, [this] { m_mueve.clear(); ajBotones(); });
    if (elegida >= 0) m_ui.elegirFila(elegida);
    m_ui.alTeclear(m_mueve.empty() ? std::function<bool(Boton)>() : [this](Boton b) {
        const auto o = personalizables();
        const auto it = std::find(o.begin(), o.end(), m_mueve);
        if (it == o.end()) return false;
        const size_t n = static_cast<size_t>(it - o.begin());
        if (b == Boton::Arr || b == Boton::Aba) {
            const bool baja = b == Boton::Aba;
            if ((baja && n + 1 < o.size()) || (!baja && n > 0)) { moverRapida(m_mueve, o[baja ? n + 1 : n - 1]); m_audio.play("navigation"); }
            ajRapido();
            return true;
        }
        if (b == Boton::B) { m_mueve.clear(); m_audio.play("confirm"); ajRapido(); return true; }
        return b == Boton::Izq || b == Boton::Der;
    });
}
// La opción k pasa al lugar de a (las demás se recorren).
void NouaActivity::moverRapida(const std::string& k, const std::string& a) {
    auto o = ordenRapido();
    const auto de = std::find(o.begin(), o.end(), k), en = std::find(o.begin(), o.end(), a);
    if (de == o.end() || en == o.end() || de == en) return;
    const size_t i = static_cast<size_t>(de - o.begin()), j = static_cast<size_t>(en - o.begin());
    o.erase(o.begin() + static_cast<std::ptrdiff_t>(i));
    o.insert(o.begin() + static_cast<std::ptrdiff_t>(j), k);
    m_aj.rapidoOrden = o;
    m_aj.guardar();
}

void NouaActivity::ajRed() {
    ++m_toques;
    m_rapido = bib::readQuickStatus();
    Filas f;
    f.grupo("Internet");
    f.inter("Wi-Fi", [this] { return m_rapido.wifi && !m_rapido.airplane; }, [this] {
        const bool on = !(m_rapido.wifi && !m_rapido.airplane);
        if (bib::setWifi(on)) { m_rapido.wifi = on; if (on) m_rapido.airplane = false; }
        else m_ui.aviso("El Wi-Fi no cambió");
    });
    f.inter("Modo avión", [this] { return m_rapido.airplane; }, [this] {
        if (bib::setAirplaneMode(!m_rapido.airplane)) m_rapido.airplane = !m_rapido.airplane;
        else m_ui.aviso("El modo avión no cambió");
    });
    f.accion("Elegir red", [this] { m_lanzador.launchNetConnect(); });
    f.dato("Red", m_cs.network.empty() ? "Sin conexión" : m_cs.network);
    if (!m_cs.ip.empty()) f.dato("Dirección IP", m_cs.ip);
    f.grupo("Bluetooth");
    f.inter("Bluetooth", [this] { return m_rapido.bluetooth; }, [this] {
        if (bib::setBluetooth(!m_rapido.bluetooth)) m_rapido.bluetooth = !m_rapido.bluetooth;
        else m_ui.aviso("El Bluetooth no cambió");
    });
    f.accion("Audífonos Bluetooth", [this] { ajAudifonos(); });
    m_ui.abrirPanel("Internet y Bluetooth", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::ajAudifonos() {
    if (!m_bt) { bluetooth::Initialize(); m_bt = true; }
    Filas f;
    const auto con = bluetooth::GetConnectedAudioDevice();
    const bool hay = bluetooth::IsDeviceValid(con);
    const auto mios = bluetooth::ListPairedAudioDevices();
    for (const auto& d : mios) {
        const bool si = hay && bluetooth::AddressesEqual(d.addr, con.addr);
        Fila& x = f.accion(bluetooth::DeviceName(d), [this, d, si] {
            Fila c{.nombre = si ? "Desconectar" : "Conectar"}, o{.nombre = "Olvidar", .roja = true}, n{.nombre = "Cancelar"};
            if (si) c.roja = true;
            c.pulsa = [this, d, si] {
                const Result rc = si ? bluetooth::DisconnectAudioDevice(d) : bluetooth::ConnectAudioDevice(d);
                m_ui.aviso(R_FAILED(rc) ? "No se pudo" : si ? "Desconectado" : "Conectando…");
            };
            o.pulsa = [this, d] { bluetooth::UnpairAudioDevice(d); ajAudifonos(); };
            m_ui.preguntar(bluetooth::DeviceName(d), {c, o, n});
        }, si ? "Conectado" : "Guardado");
        x.queda = true;
    }
    const bool busca = bluetooth::IsDiscovering();
    if (busca)
        for (const auto& d : bluetooth::ListDiscoveredAudioDevices()) {
            if (std::any_of(mios.begin(), mios.end(), [&](const auto& m) { return bluetooth::AddressesEqual(m.addr, d.addr); })) continue;
            f.accion(bluetooth::DeviceName(d), [this, d] { m_ui.aviso(R_FAILED(bluetooth::ConnectAudioDevice(d)) ? "No se pudo conectar" : "Conectando…"); }, "Nuevo").queda = true;
        }
    Fila& b = f.accion(busca ? "Detener la búsqueda" : "Buscar audífonos", [this] {
        if (bluetooth::IsDiscovering()) bluetooth::StopDiscovery();
        else { bluetooth::StartDiscovery(); m_ui.aviso("Pon tus audífonos en modo de emparejar"); }
        ajAudifonos();
    });
    b.queda = true;
    if (busca) b.roja = true;
    b.separa = f.r.size() > 1;
    m_ui.abrirPanel("Audífonos Bluetooth", std::move(f.r), false, [this] { ajRed(); });
}

void NouaActivity::ajPantalla() {
    Filas f;
    f.r.push_back(filaTema([this] { ajPantalla(); }));
    f.inter("Animaciones", [this] { return m_aj.movimiento; }, [this] { cambiarAnimaciones(); });
    if (dev()) f.valor("Idioma", [this] {
        return m_aj.idioma == "es" ? std::string("Español") : m_aj.idioma == "en" ? std::string("English") : m_aj.idioma == "pt" ? std::string("Português") : std::string("El de la consola");
    }, [this](int d) {
        static const char* const v[] = {"", "es", "en", "pt"};
        int i = 0;
        for (int k = 0; k < 4; ++k) if (m_aj.idioma == v[k]) i = k;
        m_aj.idioma = v[(i + d + 4) % 4];
        m_aj.guardar();
        ponerIdioma();
    });
    f.grupo("Fondo de pantalla");
    Fila& a = f.accion("Imagen de cada juego", [this] { m_aj.fotoInicio = false; m_aj.guardar(); verFondo(); ajPantalla(); });
    a.queda = true; a.activa = !m_aj.fotoInicio;
    Fila& b = f.accion("Tu foto", [this] { if (m_aj.foto.empty()) return ajFotos(true); usarFoto(true); ajPantalla(); });
    b.queda = true; b.activa = m_aj.fotoInicio;
    if (!m_aj.foto.empty()) f.accion("Cambiar foto", [this] { ajFotos(true); }).queda = true;
    f.grupo("Tarjetas");
    for (int v = 0; v < 2; ++v) {
        Fila& x = f.accion(v ? "Tarjetas verticales" : "Tarjetas horizontales", [this, v] {
            m_aj.vistaInicio = v;
            m_aj.guardar();
            m_ui.ponVerticales(v == 1);
            ajPantalla();
        }, v ? "Con su carátula, el nombre, el tiempo y el botón abajo" : "Una tarjeta grande y las demás cuadradas");
        x.queda = true;
        x.activa = m_aj.vistaInicio == v;
    }
    f.inter("Mostrar el tiempo de juego", [this] { return m_aj.verTiempo; }, [this] { m_ui.verTiempo = m_aj.verTiempo = !m_aj.verTiempo; m_aj.guardar(); });
    f.accion("Cápsula de información", [this] { ajCapsula(); }, "Temperatura, espacio libre, RAM y más, arriba al centro").queda = true;
    m_ui.abrirPanel("Apariencia", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::ponerDatos() {
    m_ui.datosArriba = m_aj.datosArriba;
    m_ui.datosBloqueo = m_aj.datosBloqueo;
    std::uint32_t v = 0;
    if (m_aj.datosArriba) for (size_t i = 0; i < m_aj.datos.size() && i < 4; ++i) v |= static_cast<std::uint32_t>(m_aj.datos[i] + 1) << (4 * i);
    m_datos = v;
    m_desperto = true; // que se lean enseguida
}
void NouaActivity::ajCapsula() {
    static constexpr const char* n[Dato::kClases][2] = {{"Temperatura", "La del procesador"}, {"Espacio en la microSD", "Lo que queda libre"}, {"Espacio en la consola", "Lo que queda libre"}, {"RAM de la consola", "La que usa todo el sistema"},
                                                       {"RAM de nouaNX", "La que usa solo el menú"}, {"FPS de nouaNX", "Solo del menú, no de tus juegos"}, {"Tiempo encendida", "Desde el último inicio"}, {"Dirección IP", "En tu red Wi-Fi"}};
    Filas f;
    f.inter("Mostrar la cápsula", [this] { return m_aj.datosArriba; }, [this] { m_aj.datosArriba = !m_aj.datosArriba; m_aj.guardar(); ponerDatos(); ajCapsula(); }).sub = "Arriba, al centro";
    if (m_aj.datosArriba) {
        f.inter("También en el bloqueo", [this] { return m_aj.datosBloqueo; }, [this] { m_aj.datosBloqueo = !m_aj.datosBloqueo; m_aj.guardar(); ponerDatos(); }).sub = "En el mismo lugar";
        f.grupo("Qué muestra: hasta 4 datos");
        for (int i = 0; i < Dato::kClases; ++i)
            f.inter(n[i][0], [this, i] { return std::find(m_aj.datos.begin(), m_aj.datos.end(), i) != m_aj.datos.end(); }, [this, i] {
                if (!std::erase(m_aj.datos, i)) {
                    if (m_aj.datos.size() >= 4) return m_ui.aviso("Ya hay 4 datos");
                    m_aj.datos.push_back(i);
                }
                m_aj.guardar();
                ponerDatos();
            }).sub = n[i][1];
    }
    m_ui.abrirPanel("Cápsula de información", std::move(f.r), false, [this] { ajPantalla(); });
}

void NouaActivity::ajBloqueo() {
    Filas f;
    f.inter("Usar pantalla de bloqueo", [this] { return m_aj.bloqueo; }, [this] { m_aj.bloqueo = !m_aj.bloqueo; m_aj.guardar(); ajBloqueo(); });
    if (m_aj.bloqueo) {
        f.grupo("Al presionar el botón de bloqueo");
        for (const bool solo : {false, true}) {
            Fila& x = f.accion(solo ? "Bloquear sin apagar" : "Apagar la pantalla", [this, solo] { m_aj.soloBloquea = solo; m_aj.guardar(); ajBloqueo(); }, solo ? "Otra vez para apagarla" : "");
            x.queda = true;
            x.activa = m_aj.soloBloquea == solo;
        }
        f.grupo("En la pantalla de bloqueo");
        f.accion("Widgets", [this] { ajWidgets(); }, "Calendario, música, tus juegos y más").queda = true;
        f.inter("Mostrar la fecha", [this] { return m_aj.fechaBloqueo; }, [this] { m_ui.fechaBloqueo = m_aj.fechaBloqueo = !m_aj.fechaBloqueo; m_aj.guardar(); });
        f.accion("Frase", [this] {
            m_ui.pedirTexto("Frase", "Se ve bajo el reloj del bloqueo. Vacío: sin frase", m_aj.fraseBloqueo, 35, [this](std::string t) {
                m_ui.frase = m_aj.fraseBloqueo = sinOrillas(std::move(t));
                m_aj.guardar();
                ajBloqueo();
            });
        }, m_aj.fraseBloqueo.empty() ? "Un texto tuyo, bajo el reloj" : m_aj.fraseBloqueo).queda = true;
        f.valor("Tiempo de bloqueo", [this] { return std::string(kTiempoBloqueo[std::clamp(m_aj.tiempoBloqueo, 0, 6)].n); },
                [this](int d) { m_aj.tiempoBloqueo = gira(m_aj.tiempoBloqueo, d, 0, 6); m_aj.guardar(); m_quieta = 0; });
        f.inter("Desbloquear al tocar", [this] { return m_aj.tocarDesbloquea; }, [this] { m_ui.tocaDesbloquea = m_aj.tocarDesbloquea = !m_aj.tocarDesbloquea; m_aj.guardar(); });
    }
    static const char* const n[5] = {"Juego actual", "Pantalla de inicio", "Color del tema", "Tu foto", "Luces de noua"}; // como se guardan
    f.grupo("Fondo");
    for (const int i : {4, 0, 1, 2, 3}) {
        Fila& x = f.accion(n[i], [this, i] {
            if (i == 3 && m_aj.foto.empty()) return ajFotos(false);
            m_aj.vistaBloqueo = i;
            m_aj.guardar();
            verFondo();
            ajBloqueo();
        });
        x.queda = true;
        x.activa = m_aj.vistaBloqueo == i;
    }
    if (!m_aj.foto.empty()) f.accion("Cambiar foto", [this] { ajFotos(false); }).queda = true;
    f.accion("Ver cómo queda", [this] { m_ui.bloquear(true); }).separa = true;
    m_ui.abrirPanel("Pantalla de bloqueo", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::ajWidgets() {
    static constexpr const char* n[noua::Widget::kClases][2] = {{"Calendario", "El mes, con el día de hoy"}, {"Seguir jugando", "El último juego que abriste"}, {"Música", "La canción que suena"},
                                            {"Más jugados", "Tus tres juegos con más horas"}, {"Batería", "Cuánta queda y si está cargando"}, {"Espacio libre", "El de la consola y la microSD"},
                                            {"Sistema", "Temperatura, RAM y microSD"}};
    Filas f;
    f.grupo("Hasta 4. Apágalos todos para una pantalla limpia");
    for (int i = 0; i < noua::Widget::kClases; ++i) {
        f.inter(n[i][0], [this, i] { return conWidget(static_cast<noua::Widget::Clase>(i)); }, [this, i] {
            if (!std::erase(m_aj.widgets, i)) {
                if (m_aj.widgets.size() >= 4) return m_ui.aviso("Ya hay 4 widgets");
                m_aj.widgets.push_back(i);
            }
            m_aj.guardar();
        });
        f.r.back().sub = n[i][1];
    }
    f.accion("Ver cómo queda", [this] { m_ui.bloquear(true); }).separa = true;
    m_ui.abrirPanel("Widgets", std::move(f.r), false, [this] { ajBloqueo(); });
}

void NouaActivity::ajSonido() {
    refrescaRapido();
    Filas f;
    f.grupo("Sonido");
    f.r.push_back(filaVolumen());
    auto aplica = [this] { m_audio.setSounds(m_aj.sonidos); m_aj.guardar(); };
    f.inter("Sonidos del menú", [this] { return m_aj.sonidos; }, [this, aplica] { m_aj.sonidos = !m_aj.sonidos; aplica(); });
    f.accion("Elegir sonidos", [this] { buscarPaquetes(); ajPaquetes(); }).queda = true;
    f.grupo("Música de fondo");
    {
        const std::size_t n = canciones().size();
        Fila& m = f.inter("Música de fondo", [this] { return m_aj.musica; }, [this] { m_aj.musica = !m_aj.musica; m_aj.guardar(); ponerMusica(); });
        m.sub = n == 0 ? "Pon canciones en la carpeta noua_nx/musica" : n == 1 ? "1 canción en noua_nx/musica" : std::to_string(n) + " canciones en noua_nx/musica";
    }
    f.barra("Volumen de la música", [this] { return m_aj.volMusica; }, [this](int d) { m_aj.volMusica = std::clamp(m_aj.volMusica + d * 5, 0, 100); m_audio.volumenMusica(m_aj.volMusica); m_aj.guardar(); });
    f.accion("Lista de canciones", [this] { abrirMusica([this] { ajSonido(); }); }).queda = true;
    m_ui.abrirPanel("Sonido y música", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::ponerIdioma() { // el elegido en Apariencia, o el de la consola
    std::string c = dev() ? m_aj.idioma : std::string(); // la versión pública siempre toma el de la consola
    if (c.empty()) {
        u64 lc = 0;
        if (R_SUCCEEDED(setInitialize())) {
            setGetSystemLanguage(&lc);
            setExit();
        }
        char b[9]{};
        std::memcpy(b, &lc, 8);
        c = noua::idioma::deConsola(b);
    }
    noua::idioma::poner(c, std::string(bib::kAssets) + "idiomas/");
    m_lengua = noua::idioma::codigo() == "en" ? 1 : noua::idioma::codigo() == "pt" ? 2 : 0;
}
std::vector<std::string> NouaActivity::canciones() const {
    std::vector<std::string> v;
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(noua::carpetas::kMusica, ec), fin; !ec && it != fin; it.increment(ec)) {
        std::string x = it->path().extension().string();
        for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (x == ".mp3" || x == ".ogg" || x == ".flac" || x == ".wav" || x == ".opus") v.push_back(it->path().string());
        if (v.size() >= 500) break;
    }
    std::sort(v.begin(), v.end());
    return v;
}
void NouaActivity::ponerMusica() {
    if (!m_aj.musica) { m_audio.musica({}, -1, 0); return; }
    const auto c = canciones();
    const auto i = std::find(c.begin(), c.end(), m_aj.musicaPista);
    m_audio.musica(c, i == c.end() ? -1 : static_cast<int>(i - c.begin()), m_aj.musicaSeg);
    m_aj.musicaSeg = 0; // (solo la primera vez: después, cada canción desde el principio)
    if (m_aj.musicaPausa) { m_audio.pausa(true); m_aj.musicaPausa = false; } // (igual: la pausa de antes de abrir un juego)
}

std::string NouaActivity::firmaMusica() const {
    return std::to_string(m_aj.musica) + "|" + std::to_string(m_audio.pista()) + "|" + std::to_string(m_audio.enPausa()) + "|" + std::to_string(m_audio.leidas()) + "|" + std::to_string(m_audio.pistas().size());
}

// El reproductor: arriba la canción, su artista y cuánto va; los botones; la lista; y fijos abajo, el volumen y la música
void NouaActivity::abrirMusica(std::function<void()> atras) {
    if (atras) m_musicaAtras = std::move(atras);
    const bool nuevo = m_ui.panel() != "Música";
    const auto c = canciones();
    m_audio.conocer(c);
    m_firmaMusica = firmaMusica();
    const auto& ps = m_audio.pistas();
    const int p = m_audio.pista();
    const std::string ruta = m_aj.musica && p >= 0 && p < static_cast<int>(ps.size()) ? ps[static_cast<size_t>(p)] : std::string();
    auto enciende = [this] { // sin música, cualquier botón la enciende
        if (m_aj.musica) return false;
        m_aj.musica = true;
        m_aj.guardar();
        m_audio.pausa(false);
        ponerMusica();
        return true;
    };
    std::vector<Fila> r;
    Fila h;
    h.clase = Fila::Dato;
    h.cabeza = h.arriba = true; // la canción, su barra y los botones quedan arriba: la lista se desliza abajo
    if (!ruta.empty()) {
        h.nombre = m_audio.titulo(ruta);
        h.sub = m_audio.artista(ruta);
        h.progreso = [this] { const double d = m_audio.duracion(); return d > 0 ? std::clamp(static_cast<float>(m_audio.segundos() / d), 0.f, 1.f) : 0.f; };
        h.dice = [this] {
            auto mmss = [](double t) { const int s = std::max(0, static_cast<int>(t)); char b[16]; std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); return std::string(b); };
            const double d = m_audio.duracion();
            return d > 0 ? mmss(std::min(m_audio.segundos(), d)) + " / " + mmss(d) : mmss(m_audio.segundos());
        };
    } else {
        h.nombre = c.empty() ? "Sin canciones" : m_aj.musica ? "Música" : "Música apagada";
        h.sub = c.empty() ? "Pon canciones en la carpeta noua_nx/musica" : m_aj.musica ? "" : "Elige una canción o enciéndela abajo";
    }
    r.push_back(std::move(h));
    auto boton = [&](const char* n, const char* ic, std::function<void()> f) {
        Fila b;
        b.nombre = n;
        b.icono = ic;
        b.queda = b.arriba = true;
        b.pulsa = [this, f = std::move(f), enciende] { if (!enciende()) f(); abrirMusica(); };
        r.push_back(std::move(b));
    };
    const int juega = static_cast<int>(r.size()) + 1;
    boton("Anterior", "anterior", [this] { m_audio.anterior(); });
    const bool pausada = m_audio.enPausa() || ruta.empty();
    boton(pausada ? "Reproducir" : "Pausa", pausada ? "play" : "pausa", [this] { m_audio.pausa(!m_audio.enPausa()); });
    boton("Siguiente", "siguiente", [this] { m_audio.otra(); });
    if (!c.empty()) {
        Fila g;
        g.clase = Fila::Dato;
        g.grupo = true;
        g.nombre = "Canciones";
        g.arriba = true;
        r.push_back(std::move(g));
    }
    for (size_t i = 0; i < c.size(); ++i) {
        Fila s;
        s.nombre = m_audio.titulo(c[i]);
        s.activa = c[i] == ruta;
        s.queda = true;
        s.pulsa = [this, q = c[i]] {
            if (!m_aj.musica) { m_aj.musicaPista = q; m_aj.musicaSeg = 0; m_aj.musica = true; m_aj.guardar(); m_audio.pausa(false); ponerMusica(); } // empieza por esa
            else {
                const auto& v = m_audio.pistas();
                const auto k = std::find(v.begin(), v.end(), q);
                if (k != v.end()) m_audio.tocar(static_cast<int>(k - v.begin()));
            }
            abrirMusica();
        };
        r.push_back(std::move(s));
    }
    Fila v;
    v.clase = Fila::Barra;
    v.nombre = "Volumen";
    v.fija = v.separa = true;
    v.num = [this] { return m_aj.volMusica; };
    v.cambia = [this](int d) { m_aj.volMusica = std::clamp(m_aj.volMusica + d * 5, 0, 100); m_audio.volumenMusica(m_aj.volMusica); m_aj.guardar(); };
    r.push_back(std::move(v));
    Fila m;
    m.clase = Fila::Interruptor;
    m.nombre = "Música";
    m.fija = true;
    m.queda = true;
    m.si = [this] { return m_aj.musica; };
    m.pulsa = [this] {
        m_aj.musica = !m_aj.musica;
        m_aj.guardar();
        if (m_aj.musica) m_audio.pausa(false);
        ponerMusica();
        if (m_aj.musica && canciones().empty()) m_ui.aviso("Pon canciones en la carpeta noua_nx/musica");
        abrirMusica();
    };
    r.push_back(std::move(m));
    m_ui.abrirPanel("Música", std::move(r), false, m_musicaAtras);
    if (nuevo && !m_ui.enAjustes()) m_ui.elegirFila(juega); // entra en reproducir/pausa
}
std::string NouaActivity::paquete(const std::string& a) const {
    const auto i = m_aj.sonido.find(a);
    return i == m_aj.sonido.end() || i->second.empty() || (i->second == "wiiu" && !dev()) ? "seco" : i->second;
}
bib::Audio::Rutas NouaActivity::rutasSonido(const std::string& solo) const {
    bib::Audio::Rutas r;
    const std::string base = std::string(bib::kAssets) + "sonidos/";
    for (const Suena& a : kAcciones) {
        if (!solo.empty() && solo != a.id) continue;
        const std::string p = paquete(a.id);
        auto& v = r[a.id];
        if (p.rfind("sd:", 0) == 0) v = {kSonidos + p.substr(3) + "/" + a.archivo + ".wav", kSonidos + p.substr(3) + "/" + a.id + ".wav"};
        else v = {base + p + "/" + a.id + ".wav"};
        v.push_back(base + "seco/" + a.id + ".wav"); // si a ese paquete le falta
    }
    return r;
}
void NouaActivity::buscarPaquetes() {
    m_paquetes = {{"vidrio", "Vidrio"}, {"seco", "Seco"}};
    std::error_code ec;
    if (dev() && std::filesystem::is_directory(std::string(bib::kAssets) + "sonidos/wiiu", ec)) m_paquetes.emplace_back("wiiu", "Wii U"); // no viene en el paquete público: es de Nintendo
    std::vector<std::string> v;
    for (std::filesystem::directory_iterator it(kSonidos, ec), fin; !ec && it != fin; it.increment(ec)) {
        std::error_code e;
        const std::string n = it->path().filename().string();
        if (!n.empty() && n[0] != '.' && it->is_directory(e)) v.push_back(n);
    }
    std::sort(v.begin(), v.end());
    if (v.size() > 12) v.resize(12);
    for (const std::string& n : v) m_paquetes.emplace_back("sd:" + n, n);
}
void NouaActivity::ajPaquetes() {
    Filas f;
    f.grupo("Paquete completo");
    for (const auto& [k, n] : m_paquetes) {
        Fila& x = f.accion(n, [this, k = k] {
            for (const Suena& a : kAcciones) m_aj.sonido[a.id] = k;
            m_aj.guardar();
            m_audio.elegir(rutasSonido());
            m_audio.probar("confirm");
            ajPaquetes();
        });
        x.queda = x.callada = true;
        x.activa = std::all_of(std::begin(kAcciones), std::end(kAcciones), [&, k = k](const Suena& a) { return paquete(a.id) == k; });
    }
    f.grupo("Uno por uno");
    for (const Suena& a : kAcciones) {
        f.valor(a.nombre, [this, id = std::string(a.id)] {
            const std::string p = paquete(id);
            for (const auto& [k, n] : m_paquetes) if (k == p) return n;
            return p.rfind("sd:", 0) == 0 ? p.substr(3) : p;
        }, [this, id = std::string(a.id)](int d) {
            const std::string p = paquete(id);
            int i = 0;
            for (std::size_t q = 0; q < m_paquetes.size(); ++q) if (m_paquetes[q].first == p) i = static_cast<int>(q);
            m_aj.sonido[id] = m_paquetes[static_cast<std::size_t>(gira(i, d, 0, static_cast<int>(m_paquetes.size()) - 1))].first;
            m_aj.guardar();
            m_audio.elegir(rutasSonido(id));
            m_audio.probar(id);
            ajPaquetes();
        });
        f.r.back().callada = true;
    }
    m_ui.abrirPanel("Sonidos del menú", std::move(f.r), false, [this] { ajSonido(); });
}

void NouaActivity::ajControles() {
    Filas f;
    f.accion("Emparejar y ordenar", [this] { m_lanzador.launchControllerPairing(); });
    f.accion("Cambiar los botones", [this] { m_lanzador.launchControllerRemapping(); });
    f.barra("Vibración", [this] { return static_cast<int>(std::lround(m_cs.vibration * 100)); },
            [this](int d) { m_cs.vibration = std::clamp(m_cs.vibration + d * .1f, 0.f, 1.f); bib::writeConsoleSettings(m_cs); });
    f.inter("Control Pro por cable", [this] { return m_cs.proWired; }, [this] { m_cs.proWired = !m_cs.proWired; bib::writeConsoleSettings(m_cs); });
    m_ui.abrirPanel("Controles", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::pedirClave() {
    m_ui.pedirTexto("Clave de SteamGridDB", "Da carátulas y fondos. Se obtiene gratis en steamgriddb.com", m_clave, 64, [this](std::string k) {
        std::erase_if(k, [](char c) { return c == ' '; });
        ponClave(k);
    });
}
void NouaActivity::ponClave(const std::string& k) {
    const bool primera = m_clave.empty() && !k.empty();
    m_aj.clave = k;
    m_aj.guardar();
    {
        std::lock_guard<std::mutex> lk(m_mu);
        m_pedidos.limpia();
        m_clave = k;
    }
    if (primera && m_red) bajarOtraVez(); // lo bajado sin clave taparía lo de SteamGridDB
    for (auto& [id, a] : m_arte)
        for (int q = 0; q < 3; ++q) if (q != Icono) olvidar(id, static_cast<Que>(q)); else a.i[q].pedida = false;
}
void NouaActivity::bajarOtraVez() { // conforme se vean; las elegidas a mano se quedan
    for (const auto* v : {&m_juegos, &m_apps})
        for (const Game& g : *v) {
            bib::forgetArt(g.id);
            olvidar(g.id, Alta);
            olvidar(g.id, Paisaje);
        }
}
void NouaActivity::ajCaratulas() {
    Filas f;
    f.accion("Clave de SteamGridDB", [this] { pedirClave(); }, m_clave.empty() ? "Sin clave" : "Guardada").queda = true;
    f.accion("Poner la clave con el teléfono", [this] { abrirTelefono(noua::Telefono::Clave, [this] { ajCaratulas(); }); }, "Escanea un código y pégala ahí").queda = true;
    f.accion("Descargar todo otra vez", [this] {
        bajarOtraVez();
        m_ui.aviso("Las imágenes se bajan conforme las mires");
    }, "Conserva las que elegiste");
    m_ui.abrirPanel("Carátulas", std::move(f.r), false, [this] { ajJuegos(); });
}

void NouaActivity::ajFecha() {
    if (m_ui.panel() != "Fecha y hora") {
        m_fecha.sola = bib::autoClock();
        u64 px = 0;
        TimeCalendarTime t{};
        TimeCalendarAdditionalInfo in{};
        if (R_SUCCEEDED(timeGetCurrentTime(TimeType_Default, &px)) && R_SUCCEEDED(timeToCalendarTimeWithMyRule(px, &t, &in))) {
            m_fecha.anio = t.year; m_fecha.mes = t.month; m_fecha.dia = t.day; m_fecha.hora = t.hour; m_fecha.minuto = t.minute;
        }
    }
    auto dias = [this] { static const int n[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}; const int a = m_fecha.anio; return m_fecha.mes == 2 && ((a % 4 == 0 && a % 100) || a % 400 == 0) ? 29 : n[m_fecha.mes - 1]; };
    Filas f;
    f.inter("Reloj de 24 horas", [this] { return m_aj.reloj24; }, [this] { m_aj.reloj24 = !m_aj.reloj24; m_24 = m_aj.reloj24; m_aj.guardar(); ajFecha(); });
    if (!m_aj.reloj24) // con el de 24 horas no hay nada que mostrar
        f.inter("Mostrar a.m. y p.m.", [this] { return m_aj.ampm; }, [this] { m_ui.ampm = m_aj.ampm = !m_aj.ampm; m_aj.guardar(); });
    f.inter("Poner sola por internet", [this] { return m_fecha.sola; }, [this] {
        if (R_SUCCEEDED(ordenes::setInternetTimeSync(!m_fecha.sola))) m_fecha.sola = !m_fecha.sola;
        else m_ui.aviso("No se pudo cambiar");
        ajFecha();
    });
    if (!m_fecha.sola) {
        f.valor("Día", [this] { return std::to_string(m_fecha.dia); }, [this, dias](int d) { m_fecha.dia = gira(m_fecha.dia, d, 1, dias()); });
        f.valor("Mes", [this] { return std::to_string(m_fecha.mes); }, [this, dias](int d) { m_fecha.mes = gira(m_fecha.mes, d, 1, 12); m_fecha.dia = std::min(m_fecha.dia, dias()); });
        f.valor("Año", [this] { return std::to_string(m_fecha.anio); }, [this, dias](int d) { m_fecha.anio = gira(m_fecha.anio, d, 2020, 2060); m_fecha.dia = std::min(m_fecha.dia, dias()); });
        f.valor("Hora", [this] { return dos(m_fecha.hora); }, [this](int d) { m_fecha.hora = gira(m_fecha.hora, d, 0, 23); });
        f.valor("Minuto", [this] { return dos(m_fecha.minuto); }, [this](int d) { m_fecha.minuto = gira(m_fecha.minuto, d, 0, 59); });
        f.accion("Guardar", [this] {
            comun::smi::ManualDateTimeArgs a{};
            a.year = static_cast<u32>(m_fecha.anio); a.month = static_cast<u32>(m_fecha.mes); a.day = static_cast<u32>(m_fecha.dia);
            a.hour = static_cast<u32>(m_fecha.hora); a.minute = static_cast<u32>(m_fecha.minuto);
            m_ui.aviso(R_SUCCEEDED(ordenes::setManualDateTime(a)) ? "Fecha y hora guardadas" : "No se pudieron guardar la fecha y la hora");
        });
    }
    m_ui.abrirPanel("Fecha y hora", std::move(f.r), false, [this] { ajustes(); });
}

void NouaActivity::energia() { // el botón rojo del panel rápido
    Fila s{.nombre = "Reiniciar la consola"}, h{.nombre = "Reiniciar en hekate"}, a{.nombre = "Apagar", .roja = true};
    s.pulsa = [this] { m_lanzador.reboot(); };
    h.pulsa = [this] { if (!m_lanzador.rebootToHekate()) m_ui.aviso("No se pudo entrar a hekate"); };
    a.pulsa = [this] { m_lanzador.shutdown(); };
    m_ui.preguntar(abierto() ? "Se cierra " + nombreAbierto() + " y se pierde lo que no hayas guardado." : "Apagar", {s, h, a});
}
void NouaActivity::apagar() {
    Fila si{.nombre = "Apagar", .roja = true}, no{.nombre = "Cancelar"};
    si.pulsa = [this] { m_lanzador.shutdown(); };
    m_ui.preguntar(abierto() ? "¿Apagar la consola? Se cierra " + nombreAbierto() + " y se pierde lo que no hayas guardado." : "¿Apagar la consola?", {no, si});
}
void NouaActivity::ajEnergia() {
    static const char* const plan[] = {"1 min", "3 min", "5 min", "10 min", "30 min", "Nunca"};
    refrescaRapido();
    Filas f;
    f.grupo("Pantalla");
    f.r.push_back(filaBrillo());
    f.inter("Brillo automático", [this] { return m_cs.autoBrightness; }, [this] { m_cs.autoBrightness = !m_cs.autoBrightness; bib::writeConsoleSettings(m_cs); });
    f.grupo("Energía");
    f.valor("Suspender sola", [this] { return std::string(plan[std::clamp(m_cs.handheldSleep, 0, 5)]); },
            [this](int d) { m_cs.handheldSleep = gira(m_cs.handheldSleep, d, 0, 5); bib::writeConsoleSettings(m_cs); ordenes::applyIdlePolicy(); });
    f.r.push_back(filaAhorro());
    f.r.back().sub = "Menos brillo, sin animaciones y se suspende antes";
    f.accion("Suspender", [this] { m_lanzador.enterSleep(); }).separa = true;
    f.accion("Reiniciar", [this] { reiniciar(); });
    f.accion("Apagar", [this] { apagar(); }).roja = true;
    m_ui.abrirPanel("Pantalla y energía", std::move(f.r), false, [this] { ajustes(); });
}

static size_t enUso() { return static_cast<size_t>(mallinfo().uordblks) >> 20; } // lo pedido de verdad, no lo apartado
void NouaActivity::medir() { // una vez por segundo, y solo mientras se ve
    const std::uint64_t ya = armGetSystemTick(), ns = armTicksToNs(ya - m_medT);
    if (ns < 1'000'000'000ULL) return;
    m_medFps = std::to_string(std::lround((app().presentedFrames() - m_medC) * 1e9 / ns));
    m_medMem = std::to_string(enUso()) + " MB";
    m_medT = ya; m_medC = app().presentedFrames();
}
// ---------------------------------------------------------------- almacenamiento

Fila NouaActivity::filaAlmacen(int d) {
    Fila f;
    f.nombre = d ? "microSD" : "Memoria de la consola";
    f.queda = true;
    f.progreso = [this, d] { return m_alm.total[d] > 0 ? std::clamp(1 - static_cast<float>(static_cast<double>(m_alm.libre[d]) / m_alm.total[d]), 0.f, 1.f) : 0.f; };
    f.dice = [this, d] {
        if (!m_alm.hay) return std::string("Calculando…");
        if (m_alm.total[d] <= 0) return std::string("No se pudo leer");
        return tamano(static_cast<std::uint64_t>(std::max<std::int64_t>(0, m_alm.libre[d]))) + " libres de " + tamano(static_cast<std::uint64_t>(m_alm.total[d]));
    };
    f.pulsa = [this] { abrirAlmacen(); };
    return f;
}
void NouaActivity::abrirAlmacen() { m_almPide = 2; ajAlmacen(); }
void NouaActivity::pasoAlmacen() {
    if (listo(m_almJob)) m_almJob.get();
    if (m_almPide && !m_almJob.valid()) {
        const bool todo = m_almPide == 2;
        m_almPide = 0;
        m_almCorta = false;
        m_almJob = std::async(std::launch::async, [this, todo, juegos = m_juegos, apps = m_apps] {
            aparte();
            Almacen a;
            auto manda = [&] { std::lock_guard<std::mutex> lk(m_mu); m_almNuevo = a; m_almFresco = true; };
            s64 t = 0, l = 0;
            if ((R_SUCCEEDED(nsGetTotalSpaceSize(NcmStorageId_BuiltInUser, &t)) && R_SUCCEEDED(nsGetFreeSpaceSize(NcmStorageId_BuiltInUser, &l))) || R_SUCCEEDED(nsGetStorageSize(NcmStorageId_BuiltInUser, &t, &l))) { a.total[0] = t; a.libre[0] = l; }
            struct statvfs v{};
            if (statvfs("sdmc:/", &v) == 0) { a.total[1] = static_cast<std::int64_t>(v.f_blocks) * static_cast<std::int64_t>(v.f_frsize); a.libre[1] = static_cast<std::int64_t>(v.f_bavail) * static_cast<std::int64_t>(v.f_frsize); }
            a.hay = true;
            manda();
            if (!todo) return;
            try {
                std::error_code ec;
                for (const Game& g : juegos) {
                    if (m_almCorta) return;
                    if (g.homebrew || !g.path.empty()) continue;
                    std::uint64_t b[2];
                    ocupado(g.id, b);
                    for (int d = 0; d < 2; ++d) if (b[d]) a.juegos[d].push_back({g.id, g.name, b[d]});
                }
                std::set<std::string> ya;
                for (const auto* q : {&apps, &juegos})
                    for (const Game& g : *q)
                        if (!g.path.empty() && ya.insert(g.path).second)
                            if (const auto n = std::filesystem::file_size(g.path, ec); !ec) a.homebrew.push_back({g.id, g.name, n});
                auto carpeta = [&](const std::string& c) {
                    std::uint64_t n = 0;
                    std::error_code e1, e2;
                    for (std::filesystem::recursive_directory_iterator it(c, e1), fin; !e1 && it != fin && !m_almCorta; it.increment(e1))
                        if (it->is_regular_file(e2)) if (const auto k = it->file_size(e2); !e2) n += k;
                    return n;
                };
                a.album = carpeta(kAlbumSd);
                a.propias = carpeta(noua::carpetas::kRaiz) + carpeta(bib::kConfig);
                auto mayor = [](const Ocupa& x, const Ocupa& y) { return x.bytes > y.bytes; };
                for (auto* q : {&a.juegos[0], &a.juegos[1], &a.homebrew}) std::sort(q->begin(), q->end(), mayor);
            } catch (const std::exception&) {}
            if (m_almCorta) return;
            a.detalle = true;
            manda();
        });
    }
    bool fresco = false;
    {
        std::lock_guard<std::mutex> lk(m_mu);
        if (m_almFresco) { m_almFresco = false; fresco = true; if (m_almNuevo.detalle || !m_alm.detalle) m_alm = m_almNuevo; else for (int d = 0; d < 2; ++d) { m_alm.total[d] = m_almNuevo.total[d]; m_alm.libre[d] = m_almNuevo.libre[d]; } }
    }
    if (!fresco) return;
    if (m_ui.panel() == "Almacenamiento") ajAlmacen();
    app().requestRedraw();
}
void NouaActivity::ajAlmacen() { // cada lugar con lo suyo, de lo que más ocupa a lo que menos
    Filas f;
    for (int d = 0; d < 2; ++d) {
        f.grupo(d ? "microSD" : "Memoria de la consola");
        Fila b = filaAlmacen(d);
        b.clase = Fila::Dato;
        b.nombre = "Espacio";
        b.pulsa = nullptr;
        f.r.push_back(std::move(b));
        if (!m_alm.detalle) { f.dato("Calculando lo que ocupa cada juego…", ""); continue; }
        std::uint64_t suma = 0;
        auto lista = [&](const std::vector<Ocupa>& v, bool hb) {
            for (const Ocupa& o : v) {
                suma += o.bytes;
                Fila& x = f.accion(o.nombre, [this, o, hb] {
                    std::uint64_t todo = 0; // puede estar repartido entre los dos lugares
                    if (hb) todo = o.bytes;
                    else for (const auto& q : m_alm.juegos) for (const Ocupa& z : q) if (z.id == o.id) todo += z.bytes;
                    Fila no{.nombre = "Cancelar"}, si{.nombre = "Borrar", .roja = true};
                    si.pulsa = [this, o] { Elem e; e.id = o.id; e.nombre = o.nombre; borrar(e); };
                    m_ui.preguntar(hb ? "¿Borrar " + o.nombre + " de la tarjeta SD?" : "¿Borrar " + o.nombre + "? Ocupa " + tamano(todo) + ". Tus partidas guardadas se conservan.", {no, si});
                });
                x.queda = true;
                x.progreso = [p = m_alm.total[d] > 0 ? static_cast<float>(static_cast<double>(o.bytes) / m_alm.total[d]) : 0.f] { return p; };
                x.dice = [t = tamano(o.bytes)] { return t; };
            }
        };
        if (m_alm.juegos[d].empty()) f.dato("No hay juegos aquí", "");
        lista(m_alm.juegos[d], false);
        if (d && !m_alm.homebrew.empty()) { f.grupo("Homebrew"); lista(m_alm.homebrew, true); }
        const std::int64_t usado = m_alm.total[d] - m_alm.libre[d];
        if (d) {
            f.grupo("Lo demás en la microSD");
            f.dato("Capturas y videos", tamano(m_alm.album));
            f.dato("Imágenes, música y ajustes de nouaNX", tamano(m_alm.propias));
            suma += m_alm.album + m_alm.propias;
        }
        if (usado > static_cast<std::int64_t>(suma)) f.dato(d ? "Otros archivos" : "Partidas guardadas y otros", tamano(static_cast<std::uint64_t>(usado) - suma));
    }
    m_ui.abrirPanel("Almacenamiento", std::move(f.r), false, [this] { ajAcerca(); });
}

// ---------------------------------------------------------------- ahorro de batería y quién juega

constexpr float kBrilloAhorro = .4f;
void NouaActivity::ponerAhorro(bool si) { // el brillo también cuenta dentro de los juegos; lo demás, solo aquí
    m_aj.ahorro = si;
    if (si) {
        m_aj.ahorroAntes = m_rapido.brightness > kBrilloAhorro ? m_rapido.brightness : 0;
        if (m_aj.ahorroAntes > 0) { ++m_toques; bib::setBrightness(m_rapido.brightness = kBrilloAhorro); }
    } else {
        if (m_aj.ahorroAntes > 0 && std::fabs(m_rapido.brightness - kBrilloAhorro) < .02f) { ++m_toques; bib::setBrightness(m_rapido.brightness = m_aj.ahorroAntes); } // si lo moviste, se queda como lo dejaste
        m_aj.ahorroAntes = 0;
    }
    ponerQuietud();
    m_aj.guardar();
    m_ui.detras();
}
Fila NouaActivity::filaAhorro() {
    Fila f;
    f.clase = Fila::Interruptor;
    f.nombre = "Ahorro de batería";
    f.si = [this] { return m_aj.ahorro; };
    f.pulsa = [this] { ponerAhorro(!m_aj.ahorro); m_ui.aviso(m_aj.ahorro ? "Ahorro de batería encendido" : "Ahorro de batería apagado"); };
    return f;
}
void NouaActivity::cambiarAnimaciones() {
    m_aj.movimiento = !m_aj.movimiento;
    ponerQuietud();
    m_aj.guardar();
    if (m_aj.movimiento && m_aj.ahorro) m_ui.aviso("Se verán al apagar el ahorro de batería");
}
bool NouaActivity::quienJuega(const Elem& e, std::function<void()> sigue) {
    // Todo lo que está en Juegos: los juegos y los homebrew que se agregaron ahí
    if (!m_aj.preguntaUsuario || !(e.tipo == noua::Tipo::Juego || (e.tipo == noua::Tipo::Homebrew && e.enJuegos)) || m_personas.size() < 2) return false;
    std::vector<Fila> r = filasPersonas();
    for (size_t i = 0; i < r.size(); ++i) {
        const Persona& p = m_personas[i];
        r[i].pulsa = [this, ya = r[i].activa, uid = p.uid, n = p.nombre, sigue] { if (!ya) ponerUsuario(uid, n); sigue(); };
    }
    m_ui.abrirPanel("¿Quién juega?", std::move(r), true); // el de L, sin lo de administrarlos
    m_ui.oscurecer();
    return true;
}

// ---------------------------------------------------------------- del teléfono

void NouaActivity::desdeTelefono() { abrirTelefono(noua::Telefono::Imagenes, nullptr); }
void NouaActivity::ajPasar() {
    Filas f;
    Fila p;
    p.clase = Fila::Dato;
    p.parrafo = true;
    p.nombre = "Escanea un código con tu teléfono y elige las fotos o canciones. Sin cables ni apps: solo deben estar en la misma red Wi-Fi.";
    f.r.push_back(p);
    const auto v = [this] { ajPasar(); };
    f.accion("Imágenes para tus juegos", [this, v] { abrirTelefono(noua::Telefono::Imagenes, v); }, "Salen al cambiar la miniatura, la carátula o el fondo").queda = true;
    f.accion("Fondo de pantalla", [this, v] { abrirTelefono(noua::Telefono::Fondos, v); }, "Salen en Elegir foto").queda = true;
    f.accion("Música", [this, v] { abrirTelefono(noua::Telefono::Musica, v); }, "Para la música de fondo").queda = true;
    m_ui.abrirPanel("Pasar del teléfono", std::move(f.r), false, [this] { ajustes(); });
}
void NouaActivity::abrirTelefono(noua::Telefono::Clase c, std::function<void()> atras) {
    m_telClase = c;
    m_telAtras = std::move(atras);
    m_telN = 0;
    prenderTelefono();
    ajTelefono();
}
void NouaActivity::prenderTelefono() {
    m_tel.cerrar();
    m_telQr.reset();
    m_telUrl.clear();
    m_telVan = 0;
    m_claveEstado = 0;
    m_telDesde = armGetSystemTick();
    u32 ip = 0; // en orden de red
    if (bib::g_safeStart) m_telFallo = "En modo seguro no hay internet. Reinicia la consola";
    else if (!m_red || R_FAILED(nifmGetCurrentIpAddress(&ip)) || !ip) m_telFallo = "Conecta la consola a tu Wi-Fi y vuelve a intentarlo.";
    else if (!m_tel.abrir({noua::carpetas::kImagenes, noua::carpetas::kWallpapers, noua::carpetas::kMusica}, m_telClase, noua::idioma::codigo())) m_telFallo = "No se pudo preparar el código. Inténtalo otra vez.";
    else {
        m_telUrl = "http://" + std::to_string(ip & 255) + "." + std::to_string(ip >> 8 & 255) + "." + std::to_string(ip >> 16 & 255) + "." + std::to_string(ip >> 24)
                 + ":" + std::to_string(noua::Telefono::kPuerto) + "/" + m_tel.clave();
        m_telQr = std::make_shared<const noua::Qr>(noua::hacerQr(m_telUrl));
        m_telFallo.clear();
    }
}
void NouaActivity::ajTelefono() {
    Filas f;
    auto parrafo = [&](std::string t) { Fila p; p.clase = Fila::Dato; p.parrafo = true; p.nombre = std::move(t); f.r.push_back(std::move(p)); };
    if (m_telUrl.empty()) {
        parrafo(m_telFallo);
        f.accion("Intentar de nuevo", [this] { prenderTelefono(); ajTelefono(); }).queda = true;
    } else {
        parrafo("Apunta la cámara de tu teléfono al código. Debe estar en la misma red Wi-Fi.");
        Fila q;
        q.clase = Fila::Dato;
        q.qr = m_telQr;
        f.r.push_back(std::move(q));
        parrafo("O abre " + m_telUrl + " en su navegador");
        if (m_telClase == noua::Telefono::Clave) f.dato("Clave", [this] { return std::string(m_claveEstado == noua::Telefono::Comprobando ? "Comprobando la clave…" : m_clave.empty() ? "Sin clave" : "Guardada"); });
        else f.dato("Recibidos", [this] { return m_tel.recibiendo() ? std::string("Recibiendo…") : std::to_string(m_telN); });
        Fila& l = f.accion("Listo", [this] { if (m_telAtras) m_telAtras(); });
        l.fija = true; // así el código queda a la vista
        l.queda = m_telAtras != nullptr;
    }
    m_ui.abrirPanel("Desde el teléfono", std::move(f.r), false, m_telAtras);
}
NouaActivity::ClaveQr NouaActivity::claveQr() {
    return {m_telUrl.empty() ? nullptr : m_telQr, m_telUrl, m_telFallo, m_claveEstado, !m_clave.empty()};
}
void NouaActivity::pasoClave() { // la que llega del teléfono se guarda solo si sirve, o si no hay cómo saberlo
    using T = noua::Telefono;
    auto queda = [this](T::Prueba p) { m_claveEstado = p; m_tel.prueba(p); app().requestRedraw(); };
    if (std::string k = m_tel.claveNueva(); !k.empty() && !m_claveJob.valid()) {
        m_claveLlega = k;
        queda(T::Comprobando);
        m_claveJob = std::async(std::launch::async, [k] {
            aparte();
            int r = -1;
            try { r = bib::steamGridDbKeyStatus(k); } catch (const std::exception&) {}
            bib::threadDone();
            return r;
        });
    }
    if (!m_claveJob.valid() || !listo(m_claveJob)) return;
    const int r = m_claveJob.get();
    if (r != 0) ponClave(m_claveLlega);
    m_claveLlega.clear();
    m_audio.play(r ? "confirm" : "hide_modal");
    queda(r > 0 ? T::Buena : r == 0 ? T::Mala : T::SinComprobar);
    if (!m_ui.enTutClave()) m_ui.aviso(r > 0 ? "¡Listo! La clave ya está guardada" : r == 0 ? "Esa clave no sirve. Cópiala otra vez" : "Clave guardada, sin comprobar");
}
void NouaActivity::pasoTelefono() { // el servidor vive solo mientras se ve su panel
    std::erase_if(m_telJobs, [](std::future<void>& f) { return listo(f); });
    pasoClave();
    const bool tut = m_ui.enTutClave();
    const bool ve = (tut || m_ui.panel() == "Desde el teléfono") && !m_ui.bloqueada() && !m_ui.ocupada() && app().renderEnabled();
    const auto v = m_tel.nuevos();
    for (const auto& x : v) {
        ++m_telN;
        m_telMusica |= x.clase == noua::Telefono::Musica;
        if (x.clase == noua::Telefono::Imagenes && m_gal.b) // está eligiendo imagen: sale de una vez junto a la original
            m_telJobs.push_back(std::async(std::launch::async, [b = m_gal.b, ruta = x.ruta] {
                aparte();
                try {
                    if (bib::TitleChoice c; !b->corta && bib::pictureChoice(ruta, c)) {
                        std::lock_guard<std::mutex> lk(b->mu);
                        for (int q = 0; q < 3; ++q) b->v.push_back({q, false, c, true});
                    }
                } catch (const std::exception&) {}
                bib::threadDone();
            }));
    }
    if (!v.empty()) {
        m_audio.play("confirm");
        m_ui.aviso(v.size() == 1 ? "Llegó " + v.front().nombre : "Llegaron " + std::to_string(v.size()) + " archivos");
    }
    if (ve && tut) { // el final del tutorial: si no hay código, lo intenta cada tanto (la red puede tardar)
        const std::uint64_t ya = armGetSystemTick();
        if ((m_telUrl.empty() || !m_tel.vivo()) && ya >= m_telOtra) {
            m_telClase = noua::Telefono::Clave;
            m_telAtras = nullptr;
            prenderTelefono();
            if (m_telUrl.empty()) m_telFallo = "Conecta la consola a tu Wi-Fi para ver aquí un código. Con él pones, desde tu teléfono, la clave gratuita de SteamGridDB que descarga los fondos y las carátulas.";
            m_telOtra = ya + armNsToTicks(2'000'000'000ULL);
            app().requestRedraw();
        }
        return;
    }
    m_telOtra = 0;
    if (ve) {
        if (!m_telUrl.empty() && !m_tel.vivo()) { // se durmió, o dejó de escuchar
            m_tel.cerrar();
            m_telUrl.clear();
            m_telFallo = "El código ya no sirve. Pide otro.";
            ajTelefono();
        } else if (!v.empty()) ajTelefono();
        if (const int n = m_tel.recibiendo(); n != m_telVan) { m_telVan = n; app().requestRedraw(); }
        return;
    }
    if (m_tel.abierto()) { m_tel.cerrar(); m_telUrl.clear(); }
    if (m_telMusica) { // si no había canciones, empieza a sonar
        m_telMusica = false;
        if (m_aj.musica && !m_audio.hayMusica()) ponerMusica();
    }
}

void NouaActivity::ajAcerca() {
    m_cs = bib::readConsoleSettings(); // se puede llegar sin pasar por Ajustes
    Filas f;
    f.grupo("Consola");
    f.dato("Sistema", m_cs.firmware);
    if (!m_cs.atmosphere.empty()) f.dato("Atmosphère", m_cs.atmosphere);
    f.dato("N.º de serie", m_cs.serial.empty() ? "—" : m_cs.serial);
    f.dato("Dirección IP", m_cs.ip.empty() ? "Sin conexión" : m_cs.ip);
    f.grupo("Almacenamiento: A para ver qué ocupa espacio");
    m_almPide = std::max(m_almPide, 1);
    f.r.push_back(filaAlmacen(0));
    f.r.push_back(filaAlmacen(1));
    f.grupo("nouaNX");
    f.dato("Versión", comun::kVersion);
    m_medT = armGetSystemTick(); m_medC = app().presentedFrames();
    m_medFps = "…";
    m_medMem = std::to_string(enUso()) + " MB";
    f.dato("RAM", [this] { medir(); return m_medMem; });
    f.dato("Carátulas", [this] { return std::to_string(app().gpu().imageMemoryUsed() >> 20) + " MB"; });
    f.dato("FPS", [this] { medir(); return m_medFps; });
    Fila& d = f.accion("Desactivar nouaNX", [this] { desactivar(); });
    d.roja = d.separa = true;
    m_ui.abrirPanel("Acerca de", std::move(f.r), false, [this] { if (m_acercaRapido) abrirRapido("Acerca de"); else ajustes(); }); // vuelve a donde se vino
}

// ---------------------------------------------------------------- actualizaciones

void NouaActivity::otaBuscar(bool callada) {
    if (m_otaJob.valid() || bib::g_safeStart) return;
    m_ota = Ota::Buscando;
    m_otaCorta = false;
    m_otaCallada = callada;
    m_otaAcerca = false; // la de Acerca lo pone después
    m_otaMsg.clear();
    m_otaJob = std::async(std::launch::async, [this, f = otaFuente()]() mutable {
        aparte();
        while (!m_redLista && !m_otaCorta) svcSleepThread(20'000'000ULL);
        if (!m_red) return std::string("No hay conexión a internet");
        if (f.empty()) {
            u32 ip = 0, masc = 0, gw = 0, d1 = 0, d2 = 0; // en orden de red
            std::string red;
            if (R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&ip, &masc, &gw, &d1, &d2)) && ip) {
                const u32 b = ip | ~masc;
                red = std::to_string(b & 255) + "." + std::to_string(b >> 8 & 255) + "." + std::to_string(b >> 16 & 255) + "." + std::to_string(b >> 24);
            }
            f = ota::computadora(red, &m_otaCorta);
            if (f.empty()) return std::string("No encontré tu computadora. Debe estar en la misma red y con la actualización abierta");
        }
        try { return ota::buscar(f, {"sdmc:", std::string(bib::kAssets) + "certs/", &m_otaCorta}, m_otaV); } catch (const std::exception&) { return std::string("No se pudo buscar"); }
    });
}
std::string NouaActivity::otaFuente() const { // sin la clave, ninguna computadora puede mandarle nada: GitHub
    std::error_code ec;
    if (!dev()) return ota::kGitHub; // la versión pública (o la de prueba sin el modo desarrollador): siempre del repositorio oficial
    return m_aj.fuente.empty() && !std::filesystem::exists(std::string("sdmc:") + ota::kClave, ec) ? ota::kGitHub : m_aj.fuente;
}
void NouaActivity::ponerDesarrollador(bool si) { // apagado: como la ve quien la baja de GitHub
    m_aj.desarrollador = si;
    m_aj.guardar();
    ponerIdioma();
    buscarPaquetes();
    m_audio.elegir(rutasSonido());
    if (m_ota == Ota::Hay && !m_otaJob.valid()) m_ota = Ota::Nada; // la encontró en otro lado: que se busque de nuevo
    m_ui.aviso(si ? "Modo desarrollador activado" : "Modo desarrollador desactivado: así la ve un usuario normal");
}
void NouaActivity::otaBajar() {
    if (m_otaJob.valid()) return;
    m_ota = Ota::Bajando;
    m_otaPor = 0;
    m_otaCorta = false;
    m_otaJob = std::async(std::launch::async, [this, v = m_otaV] {
        aparte();
        try { return ota::bajar(v, {"sdmc:", std::string(bib::kAssets) + "certs/", &m_otaCorta}, m_otaPor); } catch (const std::exception&) { return std::string("No se pudo preparar la actualización"); }
    });
}
void NouaActivity::otaPaso() {
    m_luz.poner(!m_aj.luzHome ? noua::Luz::Apagada : m_ota == Ota::Hay ? noua::Luz::Nueva : m_ota == Ota::Bajando ? noua::Luz::Bajando : m_ota == Ota::Lista ? noua::Luz::Lista : noua::Luz::Apagada);
    if (m_ota == Ota::Bajando && m_otaVisto != m_otaPor) { m_otaVisto = m_otaPor; app().requestRedraw(); }
    if (!listo(m_otaJob)) return;
    const std::string mal = m_otaJob.get();
    const bool viendo = m_ui.panel() == "Actualizaciones";
    if (m_ota == Ota::Buscando) {
        const bool nueva = mal.empty() && ota::masNueva(m_otaV.nombre, comun::kVersion);
        m_ota = nueva ? Ota::Hay : Ota::Nada;
        m_otaMsg = !mal.empty() ? mal : nueva ? "" : "Tienes la versión más reciente";
        const bool enRapido = m_ui.panel() == "Panel rápido";
        if (nueva && enRapido && !m_ui.ocupada()) { // sale en sus notificaciones
            const int i = m_ui.filaElegida();
            m_ui.abrirPanel("Panel rápido", panelRapido(), false);
            m_ui.elegirFila(i);
        } else if (nueva && !viendo) m_ui.aviso("Hay una versión nueva de nouaNX en Ajustes > Actualizaciones");
        else if (!nueva && !m_otaCallada) m_ui.aviso(m_otaMsg);
        if (m_otaCallada && !m_otaAcerca) { // la búsqueda del día: si falla, otra vez en 10 minutos, hasta 3 veces; luego, solo a mano
            m_aj.fallosBusqueda = mal.empty() ? 0 : m_aj.fallosBusqueda + 1;
            m_aj.guardar();
            m_otaOtraVez = m_t + 600;
        }
    } else if (m_ota == Ota::Bajando) {
        m_ota = mal.empty() ? Ota::Lista : Ota::Hay;
        m_otaMsg = mal;
        m_otaRapida = mal.empty() && !comun::ota::tocaServicio("sdmc:");
        m_ui.aviso(!mal.empty() ? mal : m_otaRapida ? "Actualización lista para instalar" : "Actualización lista. Se instala al reiniciar la consola");
    }
    if (viendo) ajActualizar();
    app().requestRedraw();
}
void NouaActivity::ajActualizar() {
    Filas f;
    f.dato("Instalada", comun::kVersion);
    if (m_ota == Ota::Hay || m_ota == Ota::Bajando || m_ota == Ota::Lista) f.dato("Nueva", m_otaV.nombre);
    switch (m_ota) {
        case Ota::Nada: f.accion("Buscar actualización", [this] { otaBuscar(false); ajActualizar(); }).queda = true; break;
        case Ota::Buscando: f.dato("Buscando…", ""); break;
        case Ota::Hay: { Fila& b = f.accion("Descargar e instalar", [this] { otaBajar(); ajActualizar(); }, tamano(m_otaV.tam)); b.queda = true; b.azul = camino(); break; }
        case Ota::Bajando: {
            Fila d;
            d.clase = Fila::Dato;
            d.nombre = "Descargando";
            d.progreso = [this] { return std::clamp(m_otaPor.load(), 0, 99) / 100.f; };
            d.llena = true;
            f.r.push_back(std::move(d));
            f.accion("Detener", [this] { m_otaCorta = true; }).queda = true;
            f.r.back().roja = true;
            break;
        }
        case Ota::Lista:
            if (m_otaRapida) f.accion("Instalar ahora", [this] { m_luz.poner(noua::Luz::Apagada); m_lanzador.installUpdate(); }, "Solo se reinicia nouaNX");
            else f.accion("Reiniciar para instalar", [this] { m_luz.poner(noua::Luz::Apagada); m_lanzador.reboot(); }, "Esta versión necesita reiniciar la consola");
            f.r.back().azul = camino(); // el final del camino
            break;
    }
    if (dev()) { // de dónde se descarga: solo con el modo desarrollador
        Fila& o = f.accion("Descargar desde", [this] {
            m_ui.pedirTexto("Descargar desde", "Vacío: tu computadora. También su IP, o usuario/repositorio de GitHub", m_aj.fuente, 60, [this](std::string t) {
                std::erase_if(t, [](char c) { return c == ' '; });
                if (!t.empty() && ota::direccion(t).empty()) { m_ui.aviso("Escríbelo como 192.168.1.20 o usuario/repositorio"); return; }
                m_aj.fuente = t;
                m_aj.guardar();
                if (m_ota == Ota::Hay) m_ota = Ota::Nada;
                ajActualizar();
            });
        }, m_aj.fuente.empty() ? otaFuente().empty() ? "Tu computadora" : "GitHub" : m_aj.fuente);
        o.queda = true;
        o.separa = true;
    }
    if ((m_ota == Ota::Hay || m_ota == Ota::Bajando || m_ota == Ota::Lista) && !m_otaV.notas.empty()) { // las novedades, abajo
        Fila g;
        g.clase = Fila::Dato;
        g.grupo = true;
        g.nombre = "Novedades";
        g.separa = true;
        f.r.push_back(std::move(g));
        for (Fila& d : filasNotas(m_otaV.notas)) f.r.push_back(std::move(d));
    }
    m_ui.abrirPanel("Actualizaciones", std::move(f.r), false, [this] { if (!m_actRapido.empty()) abrirRapido(m_actRapido); else ajustes(); });
}

// ---------------------------------------------------------------- cada cuadro

void NouaActivity::bombear() {
    AppletStorage st;
    while (R_SUCCEEDED(appletPopInteractiveInData(&st))) {
        comun::smi::DaemonNotification n{};
        s64 tam = 0;
        appletStorageGetSize(&st, &tam);
        if (tam >= static_cast<s64>(sizeof n)) appletStorageRead(&st, 0, &n, sizeof n);
        appletStorageClose(&st);
        if (n.magic != comun::smi::kNotifyMagic) continue;
        app().requestRedraw();
        using M = comun::smi::MenuMessage;
        switch (n.msg) {
            case M::HomeRequest:
                if (m_dormida || m_ui.ocupada()) break;
                if (!m_ui.cerrarTodo()) m_ui.boton(Boton::Home);
                break;
            case M::ApplicationExited: {
                m_lanzador.setAppRunning(false);
                m_lanzador.setAppHasForeground(false);
                m_lanzador.setSuspendedTitleId(0);
                m_aj.hbRuta.clear();
                m_aj.hbPrestado.clear();
                m_repasa = true;
                m_ui.refrescar();
                auto f = std::move(m_alCerrar);
                m_alCerrar = nullptr;
                if (f) f();
                break;
            }
            case M::ApplicationSuspended:
                m_lanzador.setAppRunning(true);
                m_lanzador.setAppHasForeground(false);
                m_lanzador.setSuspendedTitleId(n.app_id);
                m_ui.refrescar();
                break;
            case M::AppRecordsChanged: m_listasEn = 1; break;
            case M::AppViewFlagsUpdate: ponerEstado(n.app_id, n.payload); break;
            case M::SleepSequence:
                m_dormida = true;
                m_tel.cerrar();
                m_quieta = 0;
                m_luz.poner(noua::Luz::Apagada);
                m_dormirEn = 3; // se apaga poco a poco (el servicio espera un momento) y el último cuadro es negro:
                app().requestRedraw(); // es lo que se ve al despertar, antes de que aparezca la pantalla
                break;
            case M::LockRequest: // el botón de bloqueo, si primero solo bloquea
                if (m_dormida) break;
                if (m_despertoEn && armTicksToNs(armGetSystemTick() - m_despertoEn) < 1'500'000'000ULL) { // el mismo botón que la despertó
                    ordenes::sendSimple(comun::smi::SystemMessage::LockFramePresented); // sin respuesta, el servicio la dormía al segundo
                    break;
                }
                if (m_ui.bloqueada()) { m_lanzador.enterSleep(); break; }
                m_ui.bloquear(true);
                ordenes::sendSimple(comun::smi::SystemMessage::LockFramePresented);
                break;
            case M::WakeUp:
                m_dormida = false;
                m_desperto = true;
                m_dormirEn = 0;
                m_despertoEn = armGetSystemTick();
                if (!m_aj.bloqueo) m_tocaDiaria = true; // sin bloqueo, despertar cuenta como desbloquear
                m_quieta = 0; // el tiempo dormida no cuenta como quieta: si no, al despertar ya bloqueada se volvía a suspender
                m_cv.notify_all();
                app().setSleeping(false);
                app().requestRedraw();
                if (m_aj.bloqueo) m_ui.bloquear();
                m_ui.encender();
                m_listasEn = std::max(m_listasEn, 6.f); // cuando ya se desbloqueó y se mueve fluida
                m_cartuchoEn = 0;
                break;
            case M::OperationFailed: {
                char b[64];
                std::snprintf(b, sizeof b, "No se pudo hacer eso (0x%X)", n.payload);
                m_alCerrar = nullptr;
                m_ui.regresar();
                m_ui.aviso(b);
                break;
            }
            default: break;
        }
    }
}

void NouaActivity::entradas(float dt) {
    auto& in = app().input();
    using B = nxui::Button;
    in.mergeRightStick();
    static const struct { B a, b; Boton n; } dir[] = {{B::DLeft, B::LStickL, Boton::Izq}, {B::DRight, B::LStickR, Boton::Der}, {B::DUp, B::LStickU, Boton::Arr}, {B::DDown, B::LStickD, Boton::Aba}};
    int held = -1;
    for (int i = 0; i < 4; ++i) {
        if (in.isDown(dir[i].a) || in.isDown(dir[i].b)) { m_ui.boton(dir[i].n); m_repiteB = i; m_repite = m_ui.recortando() ? .2f : .38f; }
        if (in.isHeld(dir[i].a) || in.isHeld(dir[i].b)) { if (i == m_repiteB) held = i; }
    }
    if (held < 0) m_repiteB = -1;
    else if ((m_repite -= dt) <= 0) { m_repite = m_ui.recortando() || (m_ui.enGama() && held < 2) ? .035f : .11f; m_ui.boton(dir[held].n); }
    const bool rInicio = m_ui.rAbreRapido(); // antes de los botones: si R cierra el panel, no debe volver a abrirlo al soltarla
    static const struct { B b; Boton n; } bot[] = {{B::A, Boton::A}, {B::B, Boton::B}, {B::X, Boton::X}, {B::Y, Boton::Y}, {B::Plus, Boton::Mas}, {B::Minus, Boton::Menos}, {B::L, Boton::L}, {B::R, Boton::Rr}, {B::ZL, Boton::ZL}, {B::ZR, Boton::ZR}};
    for (const auto& x : bot)
        if (in.isDown(x.b) && !(x.b == B::R && rInicio)) { m_ui.boton(x.n); break; } // R en el inicio: abajo decide
    // R en el inicio: un toque abre el panel rápido (al soltarla); mantenida, abre Ajustes sin pasar por el panel
    if (in.isDown(B::R) && rInicio) { m_rMantiene = true; m_rLleva = 0; }
    if (m_rMantiene) {
        if (!m_ui.rAbreRapido()) m_rMantiene = false; // otra cosa tomó la pantalla
        else if (!in.isHeld(B::R)) { m_rMantiene = false; m_ui.boton(Boton::Rr); }
        else if ((m_rLleva += dt) >= .45f) { m_rMantiene = false; sonido("activation"); ajustes(); }
    }
    if (m_ui.escribiendo() && in.isHeld(B::B)) { // borrar seguido
        if (in.isDown(B::B)) m_borra = .45f;
        else if ((m_borra -= dt) <= 0) { m_borra = .07f; if (m_ui.hayTexto()) m_ui.boton(Boton::B); }
    } else if (m_ui.escribiendo() && in.isHeld(B::L) != in.isHeld(B::R)) { // y mover el cursor seguido
        if (in.isDown(B::L) || in.isDown(B::R)) m_borra = .4f;
        else if ((m_borra -= dt) <= 0) { m_borra = .06f; m_ui.boton(in.isHeld(B::L) ? Boton::L : Boton::Rr); }
    }
    if (m_ui.recortando() && in.isHeld(B::L) != in.isHeld(B::R)) { // acercar y alejar seguido
        if (in.isDown(B::L) || in.isDown(B::R)) m_borra = .25f;
        else if ((m_borra -= dt) <= 0) { m_borra = .04f; m_ui.boton(in.isHeld(B::L) ? Boton::L : Boton::Rr); }
    }
    if (in.touchDown()) m_ui.dedoBaja(in.touchX(), in.touchY());
    else if (in.isTouching()) m_ui.dedoMueve(in.touchX(), in.touchY(), dt);
    if (in.touchUp()) m_ui.dedoSube();
}

// Mientras se ve nouaNX, ella lleva los tiempos: fuera del bloqueo, el de "Suspender sola" de la consola, que al cumplirse
// bloquea (con la pantalla encendida); en el bloqueo, el tiempo de bloqueo, que suspende. Con un juego delante manda la consola.
void NouaActivity::tiempoDeBloqueo() {
    const bool ve = app().renderEnabled() && !bib::g_minimo && !m_dormida, bl = m_ui.bloqueada();
    if (ve != m_sinAutoSuspender) {
        m_sinAutoSuspender = ve;
        m_quieta = 0;
        const Result rc = appletSetAutoSleepDisabled(ve);
        DebugLog::log("[bloqueo] suspensión de la consola %s rc=0x%X", ve ? "apagada" : "de vuelta", rc);
    }
    if (bl != m_quietaBloq) { m_quietaBloq = bl; m_quieta = 0; } // al bloquear empieza a contar el tiempo de bloqueo
    const std::uint64_t ya = armGetSystemTick();
    if (!ve || !m_quieta || app().input().hasUserActivity() || app().input().anyHeld() || m_tel.recibiendo()
        || (m_tel.abierto() && m_telClase == noua::Telefono::Clave && armTicksToNs(ya - m_telDesde) < 600'000'000'000ULL)) { m_quieta = ya; return; }
    static constexpr float kPlan[6] = {60, 180, 300, 600, 1800, 0}; // los de la consola; 0: nunca
    float lim = bl ? kTiempoBloqueo[std::clamp(m_aj.tiempoBloqueo, 0, 6)].s : kPlan[std::clamp(m_cs.handheldSleep, 0, 5)];
    if (m_aj.ahorro && !m_est.cargando) { const float corto = bl ? 30.f : 120.f; lim = lim <= 0 ? corto : std::min(lim, corto); }
    if (lim <= 0 || armTicksToNs(ya - m_quieta) < static_cast<std::uint64_t>(lim * 1e9)) return;
    m_quieta = ya;
    if (bl || !m_aj.bloqueo) { // sin pantalla de bloqueo, "Suspender sola" suspende como siempre
        DebugLog::log("[bloqueo] %.0f s sin tocarla: a suspender", lim);
        m_lanzador.enterSleep();
        return;
    }
    DebugLog::log("[bloqueo] %.0f s sin tocarla: a la pantalla de bloqueo", lim);
    m_ui.bloquear(true);
}

void NouaActivity::onUpdate(float dt) {
    if (const std::uint64_t n = app().presentedFrames(); n != m_fpsN) { // los cuadros seguidos; un hueco es que estaba quieto
        const std::uint64_t ya = armGetSystemTick(), ns = armTicksToNs(ya - m_fpsT);
        if (ns < 150'000'000ULL) { m_fpsSuma += ns; m_fpsC += static_cast<int>(n - m_fpsN); } else m_fpsSuma = 0, m_fpsC = 0;
        if (m_fpsSuma >= 500'000'000ULL) { m_fps = static_cast<int>(std::lround(m_fpsC * 1e9 / static_cast<double>(m_fpsSuma))); m_fpsSuma = 0; m_fpsC = 0; }
        m_fpsN = n; m_fpsT = ya;
    }
    m_cuadro0 = armGetSystemTick();
    m_subidas = 0;
    if (m_dormirEn > 0) { // a negro, y dos cuadros más para que el negro llegue a la pantalla
        if (m_ui.apagar(std::min(dt, 1.f / 30.f)) && --m_dormirEn == 0) {
            if (m_aj.bloqueo) m_ui.bloquear(); // así despierta ya bloqueada
            app().setSleeping(true);
        } else app().requestRedraw();
    }
    dt = std::min(dt, 1.f / 30.f);
    comun::timebudget::poll();
    medir(dt);
    if (!m_marcado && m_t > 3.f) { // arrancó bien: HOME no tiene que protegerse
        m_marcado = true;
        std::error_code ec;
        std::filesystem::remove(bib::kMenuArrancando, ec);
        bib::startLogEnd();
        if (const auto e = comun::ota::leer("sdmc:"); e.fase == "instalada" || e.fase == "deshecha") {
            m_ui.aviso(e.fase == "instalada" ? "nouaNX se actualizó a " + e.version : "La versión " + e.version + " no se pudo instalar. Sigue la anterior");
            m_otaLimpia = std::async(std::launch::async, [] { aparte(); comun::ota::confirmar("sdmc:"); });
        } else if (e.fase.empty()) { // un respaldo que se quedó a medio borrar estorbaría a la siguiente actualización
            m_otaLimpia = std::async(std::launch::async, [] { aparte(); comun::ota::borrar(std::string("sdmc:") + comun::ota::kCarpeta + "/respaldo"); });
        }
        if (bib::g_safeStart && (bib::g_minimo || !std::filesystem::exists(bib::kMenuSeguro, ec))) {
            if (!comun::recovery::enabled()) std::ofstream(bib::kMenuSeguro, std::ios::trunc) << (bib::g_minimo ? 2 : 1); // así siguen los demás arranques
            m_ui.aviso(bib::g_minimo ? "nouaNX arrancó en modo mínimo, sin imágenes ni ajustes, hasta reiniciar" : "nouaNX arrancó en modo seguro, sin internet, hasta reiniciar");
        }
    }
    bombear();
    app().setHalfRate(m_aj.ahorro && m_t > 2 && m_dormirEn <= 0);
    m_seVe = app().renderEnabled();
    if (m_dormida) return;
    tiempoDeBloqueo();
    const float antes = m_t;
    m_t += dt;
    auto cruza = [&](float s) { return antes < s && m_t >= s; };
    if (!m_audioOn && m_t > .3f) {
        m_audioOn = true;
        if (!bib::g_safeStart) m_audio.start(rutasSonido());
        m_audio.setSounds(m_aj.sonidos);
        m_audio.volumenMusica(m_aj.volMusica);
        if (!bib::g_safeStart && !bib::g_minimo) ponerMusica();
    }
    if (m_audioOn) {
        if (m_ui.ocupada()) m_audio.callarMusica(700); // se abre un juego: la música se apaga con la animación
        else if (app().renderEnabled()) m_audio.seguir(); // (no se abrió: sigue donde iba)
        m_audio.pausarMusica(!app().renderEnabled());
        m_audio.update();
        if (m_ui.panel() == "Música" && !m_ui.ocupada() && firmaMusica() != m_firmaMusica) abrirMusica(); // otra canción, o llegaron sus etiquetas
        if (m_ui.panel() == "Panel rápido" && !m_ui.ocupada()) { // pasó a otra canción: el panel la dice
            const std::string c = m_aj.musica && m_audio.hayMusica() ? m_audio.nombrePista() : std::string();
            if (c != m_cancionPanel) {
                const int i = m_ui.filaElegida();
                refrescaRapido();
                m_ui.abrirPanel("Panel rápido", panelRapido(), false);
                m_ui.elegirFila(i);
            }
        }
    }
    if (cruza(.4f)) { pedirUsuarios(); refrescaRapido(); }
    if (cruza(6.f)) pedirTiempos();
    // Una vez al día: en el primer desbloqueo de ese día (sin bloqueo: al abrirse o despertar). Si falla, hasta 3 intentos.
    if (!m_aj.bloqueo && cruza(1.f)) m_tocaDiaria = true;
    if (m_t > 9.f && !bib::g_safeStart && !bib::g_minimo && m_ota == Ota::Nada && m_dia > 0) {
        const bool nuevoDia = m_tocaDiaria && m_dia != m_aj.ultimaBusqueda;
        m_tocaDiaria = false;
        const bool reintento = !nuevoDia && m_aj.fallosBusqueda > 0 && m_aj.fallosBusqueda < 3 && m_t >= m_otaOtraVez;
        if (nuevoDia || reintento) {
            if (nuevoDia) { m_aj.ultimaBusqueda = m_dia; m_aj.fallosBusqueda = 0; }
            m_aj.guardar();
            m_otaOtraVez = m_t + 600; // mientras busca no se repite
            otaBuscar(true);
        }
    }
    otaPaso();
    ponerTema();
    if (m_bt && m_ui.panel() == "Audífonos Bluetooth" && (bluetooth::HasPairedChanges() | bluetooth::HasConnectedChanges() | bluetooth::HasDiscoveredChanges())) ajAudifonos();
    if (m_bt && bluetooth::IsDiscovering() && m_ui.panel() != "Audífonos Bluetooth") bluetooth::StopDiscovery();
    if (m_ui.verOcultos && m_ui.enPagina() != 1) { m_ui.verOcultos = false; m_repasa = true; } // al salir de Homebrew se vuelven a ocultar
    pasoFotos();
    // Lo que llega de la SD rehace las tarjetas: espera a que acabe la animación (desbloquear, abrir, deslizar), hasta 3 s.
    m_calma = m_ui.quieta() ? 0 : m_calma + dt;
    const bool calma = m_calma == 0 || m_calma > 3.f;
    pasoCartuchos(dt);
    if (m_repasa && calma && !m_ui.enOpciones()) { m_repasa = false; publicar(); }
    if (m_listasEn >= 0 && calma && (m_listasEn -= dt) < 0) { const bool t = m_listasOtra; m_listasOtra = false; pedirListas(t); }

    {
        std::lock_guard<std::mutex> lk(m_mu);
        if (m_estFresco) {
            m_estFresco = false;
            if (m_estNuevo.hora != m_est.hora || m_estNuevo.bateria != m_est.bateria || m_estNuevo.wifi != m_est.wifi || m_estNuevo.senal != m_est.senal
                || m_estNuevo.carga != m_est.carga || m_estNuevo.cargando != m_est.cargando || m_estNuevo.fecha != m_est.fecha
                || m_estNuevo.datos != m_est.datos || (m_datosW && !std::equal(std::begin(m_estNuevo.lee), std::end(m_estNuevo.lee), std::begin(m_est.lee)))) {
                m_est = m_estNuevo;
                m_ui.detras();
                app().requestRedraw();
            }
        }
    }
    if (listo(m_rapidoJob)) {
        const Rapido r = m_rapidoJob.get();
        if (m_toques == m_toquesJob) ponerRapido(r);
        app().requestRedraw();
    }
    if (calma && listo(m_listasJob)) {
        Listas l = m_listasJob.get();
        std::map<std::uint64_t, std::uint64_t> seg;
        for (const auto& g : m_juegos) seg[g.id] = g.playSeconds;
        for (Game& g : l.juegos) if (const auto s = seg.find(g.id); s != seg.end()) g.playSeconds = s->second;
        std::map<std::uint64_t, std::uint64_t> uso; // el sistema no dice cuándo se usó cada uno: se conserva lo que ya se sabía
        for (const auto* v : {&m_juegos, &m_apps}) for (const Game& g : *v) uso[g.id] = g.lastPlayed;
        for (auto* v : {&l.juegos, &l.apps})
            for (Game& g : *v) if (const auto u = uso.find(g.id); u != uso.end()) g.lastPlayed = std::max(g.lastPlayed, u->second);
        for (auto* v : {&l.juegos, &l.apps}) // un nombre cambiado se vuelve a poner en publicar()
            for (Game& g : *v) if (!g.original.empty()) { g.name = g.original; g.original.clear(); }
        auto firma = [](const std::vector<Game>& j, const std::vector<Game>& a) { // todo lo que se guarda o se ve
            std::map<std::string, std::string> r;
            for (const auto* v : {&j, &a})
                for (const Game& g : *v)
                    r[std::to_string(g.id) + "|" + g.path] = (g.original.empty() ? g.name : g.original) + "\n" + g.version + "\n" + g.author + "\n" + std::to_string(g.homebrew) + "|" + std::to_string(g.lastPlayed) + "|"
                        + std::to_string(g.playSeconds) + "|" + std::to_string(g.launches) + "|" + std::to_string(g.flags) + "|" + std::to_string(g.order);
            return r;
        };
        const bool igual = l.juegos.size() == m_juegos.size() && l.apps.size() == m_apps.size() && firma(l.juegos, l.apps) == firma(m_juegos, m_apps);
        const long long ahora = static_cast<long long>(std::time(nullptr));
        const bool guarda = !igual || (l.hash && l.hash != m_aj.huellaNro) || ahora - m_aj.listas > 1200;
        if (!igual) {
            m_juegos = std::move(l.juegos);
            m_apps = std::move(l.apps);
        }
        if (l.hash) m_aj.huellaNro = l.hash;
        if (!igual) { // sin cambios no se rehacen las tarjetas ni se escribe en la SD
            publicar();
            bib::saveLists(m_juegos, m_apps);
        }
        if (guarda) { m_aj.listas = ahora; m_aj.guardar(); }
        pedirTiempos();
    }
    if (calma && listo(m_tiemposJob)) {
        const auto t = m_tiemposJob.get();
        if (!t.empty()) {
            bool cambio = false;
            for (Game& g : m_juegos) if (const auto i = t.find(g.id); i != t.end() && g.playSeconds != i->second.seconds) { g.playSeconds = i->second.seconds; cambio = true; }
            if (cambio) {
                publicar();
                bib::saveLists(m_juegos, m_apps);
            }
        }
    }
    if (calma && listo(m_usuariosJob)) {
        for (Persona& p : m_personas) soltar(std::move(p.foto));
        m_personas.clear();
        for (UsuarioPx& u : m_usuariosJob.get()) {
            Persona p{u.u.uid, u.u.name, nullptr};
            auto t = std::make_unique<nxui::Texture>();
            nxui::GpuDevice::EssentialScope siempre;
            if (!u.px.empty() && t->loadFromPixels(app().gpu(), app().renderer(), u.px.data(), u.w, u.h)) p.foto = std::move(t);
            if (u.u.uid.uid[0] == m_uid.uid[0] && u.u.uid.uid[1] == m_uid.uid[1] && m_aj.usuario != u.u.name) { m_aj.usuario = u.u.name; m_aj.guardar(); }
            m_personas.push_back(std::move(p));
        }
        app().requestRedraw();
    }
    if (listo(m_borraJob)) {
        const std::uint32_t rc = m_borraJob.get();
        if (rc) m_ui.aviso(m_borraNombre + " no se pudo borrar");
        else {
            for (auto* v : {&m_juegos, &m_apps}) std::erase_if(*v, [this](const Game& g) { return g.id == m_borraId; });
            publicar();
            bib::saveLists(m_juegos, m_apps);
            m_ui.aviso(m_borraNombre + " se borró");
            if (m_ui.panel() == "Almacenamiento") m_almPide = 2;
        }
    }
    pasoImagenes();
    {
        std::uint32_t q = 0;
        if (m_ui.bloqueada() && conWidget(noua::Widget::Rendimiento)) q |= 1u << Dato::Temperatura | 1u << Dato::Ram;
        if (m_datosW.exchange(q) != q && q) m_desperto = true; // que se lean enseguida
    }
    if (!m_ui.bloqueada()) m_almBloq = false;
    else if (!m_almBloq && m_t > 2 && (conWidget(noua::Widget::Espacio) || conWidget(noua::Widget::Rendimiento))) { m_almBloq = true; m_almPide = std::max(m_almPide, 1); } // al bloquear, el espacio al día
    pasoAlmacen();
    pasoTelefono();
    if (m_aj.tutorialVisto < kTandaTutorial && m_t > 1.5f && calma && !bib::g_minimo && !bib::g_safeStart && !m_ui.enTutorial() && m_ui.rAbreRapido() && !m_ui.enOpciones()
        && m_listasEn < 0 && !m_listasJob.valid() && !m_lanzador.suspendedTitleId()) m_ui.tutorial(true); // la primera vez, ya sin bloqueo y con los juegos en su lugar
    recibir();
    if (cruza(std::floor(m_t))) limpiar();
    entradas(dt);
    oirVolumen(dt);
    m_ui.paso(dt);
    if (const std::string& p = m_ui.panelAbierto(); p == "Música" || p == "Panel rápido" || (m_ui.bloqueada() && m_seVe && m_aj.musica && conWidget(noua::Widget::Musica))) // el tiempo de la canción, cada segundo
        if (const int s = static_cast<int>(m_audio.segundos()); s != m_segVisto) { m_segVisto = s; app().requestRedraw(); }
    if (m_ui.animando() || m_ui.pideCuadro()) app().requestRedraw();
}

void NouaActivity::dibujar(nxui::Renderer& r) {
    const std::uint64_t d0 = armGetSystemTick();
    m_lienzo->en(r);
    m_ui.dibujar(*m_lienzo);
    m_lienzo->cuidar();
    if (!m_primerCuadro) { m_primerCuadro = true; marca("primer cuadro"); }
    const std::uint64_t d1 = armGetSystemTick();
    const float espera = app().gpu().takeWaitStats().frameMs; // a que la gráfica (o la pantalla) suelte un cuadro
    if (m_cuadro0 && d0 >= m_cuadro0) {
        const float antes = armTicksToNs(d0 - m_cuadro0) / 1e6f, dib = armTicksToNs(d1 - d0) / 1e6f;
        lento(std::max(0.f, antes - espera), dib, espera);
    }
    m_cuadro0 = 0;
}
// ---------------------------------------------------------------- arranque rápido

void NouaActivity::marca(const char* que) {
    char b[64];
    std::snprintf(b, sizeof b, " %s=%.0f", que, noua::arranque::ms());
    m_medidas += b;
}

bool NouaActivity::sinPendientes() {
    std::lock_guard<std::mutex> lk(m_mu);
    return m_pedidos.vacia() && m_llegadas.empty();
}

// Hasta que las imágenes llegaron y nada se mueve; entonces se anota el arranque (los últimos 80).
void NouaActivity::medir(float) {
    if (m_medido || !m_primerCuadro) return;
    if (m_imagenesEn < 0 && sinPendientes()) { m_imagenesEn = noua::arranque::ms(); marca("imagenes"); }
    if (m_imagenesEn >= 0 && m_quietaEn < 0 && m_ui.quieta()) { m_quietaEn = noua::arranque::ms(); marca("quieta"); }
    if (m_quietaEn < 0 && m_t < 15) return;
    m_medido = true;
    if (bib::g_minimo) return;
    std::remove("sdmc:/config/noua-nx/inicio.foto"); // la imagen del inicio de la 1.8.38 ya no se usa
    const std::string r = std::string(noua::carpetas::kRegistro) + "/arranque.txt";
    std::string todo;
    if (FILE* f = std::fopen(r.c_str(), "rb")) {
        char b[4096];
        for (std::size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) todo.append(b, n);
        std::fclose(f);
    }
    std::size_t lineas = 0;
    for (std::size_t i = todo.size(); i-- > 0;)
        if (todo[i] == '\n' && ++lineas > 80) { todo.erase(0, i + 1); break; }
    const std::time_t ahora = std::time(nullptr);
    char fecha[32] = "";
    if (const std::tm* t = std::localtime(&ahora)) std::strftime(fecha, sizeof fecha, "%Y-%m-%d %H:%M", t);
    char cab[160];
    std::snprintf(cab, sizeof cab, "%s %s %s (en ms desde que arrancó el proceso, %.2f s tras encender):", fecha, comun::kVersion,
                  m_arranque ? "al encender" : m_despierta ? "al despertar" : "de vuelta", static_cast<double>(armTicksToNs(noua::arranque::g_t0)) / 1e9);
    todo += cab + m_medidas + "\n";
    bib::writeLater(r, todo);
}

// Un cuadro que tardó más de 25 ms en el hilo de la pantalla se anota con lo que pasaba (sdmc:/noua_nx/registro/lentos.txt),
// para encontrar los tirones que no se ven en el simulador.
void NouaActivity::lento(float msUpd, float msDib, float msGpu) {
    if (msUpd + msDib + msGpu < 25 || m_t < 1) return;
    char b[200];
    const bool hb = abierto() && !m_aj.hbRuta.empty(); // un homebrew con toda la memoria, en pausa
    std::snprintf(b, sizeof b, "%s t=%.1f: %.0f ms (actualizar %.0f, esperar la gráfica %.0f, dibujar %.0f) panel=\"%s\" bloqueada=%d quieta=%d subidas=%d abierto=%s\n",
                  comun::kVersion, m_t, msUpd + msDib + msGpu, msUpd, msGpu, msDib, m_ui.panelAbierto().c_str(), m_ui.bloqueada() ? 1 : 0, m_ui.quieta() ? 1 : 0, m_subidas,
                  abierto() ? (hb ? "homebrew" : "juego") : "nada");
    // Un homebrew en pausa que no se detiene sigue usando el procesador y traba el menú: se avisa una vez cómo cerrarlo.
    if (abierto() && !m_avisoLento) {
        if (m_t - m_lentoDesde > 4) { m_lentoDesde = m_t; m_lentoN = 0; }
        if (++m_lentoN >= 45) {
            m_avisoLento = true;
            m_ui.aviso(nombreAbierto() + " sigue trabajando en segundo plano y hace lento el menú. Ciérralo con X");
        }
    }
    m_lentos.emplace_back(b);
    if (m_lentos.size() > 300) m_lentos.erase(m_lentos.begin(), m_lentos.begin() + 100);
    if (m_t < m_lentosEn) return;
    m_lentosEn = m_t + 3; // se escribe aparte, a lo más cada 3 s
    std::string todo;
    for (const auto& l : m_lentos) todo += l;
    bib::writeLater(std::string(noua::carpetas::kRegistro) + "/lentos.txt", todo);
}

} // namespace noua

// Vista previa de nouaNX en la Mac: mismo Ui.cpp y mismo cristal que en la consola, con juegos de mentira.
// uso: vista <raíz noua-nx> <carpeta de salida> <guion>; guion: "A.5 foto:nombre der x ..." (número = segundos)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <chrono>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>
#include "../noua-nx/menu/src/Ui.hpp"
#include "../noua-nx/menu/src/Idioma.hpp"
#include <regex>
#include <set>
// En otro idioma, lo que se dibuja todavía en español (para completar las traducciones).
static void falta(const std::string& de, const std::string& a) {
    static std::set<std::string> vistos;
    if (noua::idioma::codigo() == "es" || de != a) return;
    static const std::regex es("[áéíóúñ¿¡]|\\b(de|del|la|las|los|el|en|un|una|no|sin|con|para|que|se|tu|su|hay|al|y|o)\\b", std::regex::icase);
    if (std::regex_search(de, es) && vistos.insert(de).second) std::fprintf(stderr, "FALTA\t%s\n", de.c_str());
}
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
using namespace noua;
static std::string RAIZ;
struct T { GLuint id = 0; int w = 0, h = 0; };
static GLuint shader(GLenum t, std::string s) {
    GLuint o = glCreateShader(t); const char* p = s.c_str(); glShaderSource(o, 1, &p, nullptr); glCompileShader(o);
    GLint ok; glGetShaderiv(o, GL_COMPILE_STATUS, &ok); if (!ok) { char b[2000]; glGetShaderInfoLog(o, 2000, nullptr, b); std::puts(b); std::exit(1); } return o; }
static GLuint prog(const char* vs, std::string fs) { GLuint p = glCreateProgram(); glAttachShader(p, shader(GL_VERTEX_SHADER, vs)); glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs)); glLinkProgram(p); GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { char b[2000]; glGetProgramInfoLog(p, 2000, nullptr, b); std::puts(b); std::exit(1); } return p; }
static std::string leer(const std::string& f) { std::ifstream i(f); std::stringstream s; s << i.rdbuf(); return s.str(); }
static void quita(std::string& s, const std::string& a, const std::string& b) { size_t p; while ((p = s.find(a)) != std::string::npos) s.replace(p, a.size(), b); }
static T* textura(const void* px, int w, int h) { auto* t = new T{0, w, h}; glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    for (auto k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_LINEAR); for (auto k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, k, GL_CLAMP_TO_EDGE); return t; }
static CFStringRef cf(const std::string& s) { return CFStringCreateWithCString(nullptr, s.c_str(), kCFStringEncodingUTF8); }
static const char* VS = "#version 410\nuniform vec4 q,uvq;uniform vec2 pant;layout(location=0) out vec2 fragUV;layout(location=1) out vec4 fragColor;uniform vec4 col;layout(location=2) out vec2 px;void main(){vec2 c=vec2(gl_VertexID&1,gl_VertexID>>1);px=q.xy+c*q.zw;fragUV=uvq.xy+c*uvq.zw;fragColor=col;gl_Position=vec4(px/pant*vec2(2,-2)+vec2(-1,1),0,1);}";

struct L : Lienzo {
    GLuint pB, pG, pD, fb[8], tx[8], ubo; CTFontRef f[kFuentes]; std::map<std::string, T*> txt, ico;
    L() {
        for (int i = 0; i < 8; ++i) { glGenFramebuffers(1, &fb[i]); tx[i] = textura(nullptr, i ? 640 : 1280, i ? 360 : 720)->id; glBindFramebuffer(GL_FRAMEBUFFER, fb[i]); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tx[i], 0); }
        pB = prog(VS, "#version 410\nlayout(location=0) in vec2 fragUV;layout(location=1) in vec4 fragColor;layout(location=2) in vec2 px;out vec4 o;uniform sampler2D t;uniform int us;uniform vec4 r;uniform vec2 rg;uniform vec4 col2;uniform int grad;float sd(vec2 p){float k=min(rg.x,min(r.z,r.w)*.5);vec2 q=abs(p)-r.zw*.5+k;return length(max(q,0.))+min(max(q.x,q.y),0.)-k;}void main(){vec4 c=fragColor;if(grad==1)c=mix(fragColor,col2,fragUV.y);if(us==1)c*=texture(t,fragUV);if(rg.x>0.){float d=sd(px-r.xy-r.zw*.5);if(rg.y>0.)c.a*=1.-smoothstep(-1.,1.,abs(d+rg.y*.5)-rg.y*.5);else c.a*=1.-smoothstep(-1.,1.,d);}o=c;}");
        pD = prog(VS, "#version 410\nlayout(location=0) in vec2 fragUV;out vec4 o;uniform sampler2D t;uniform vec2 paso;void main(){float w[5]=float[](.227027,.194946,.121622,.054054,.016216);vec4 c=texture(t,fragUV)*w[0];for(int i=1;i<5;i++){c+=texture(t,fragUV+paso*i)*w[i];c+=texture(t,fragUV-paso*i)*w[i];}o=vec4(c.rgb,1);}");
        std::string g = leer(RAIZ + "/shaders/noua_glass_fsh.glsl"); g = g.substr(g.find("#version")); quita(g, "#version 460", "#version 410"); quita(g, "layout (binding = 0) ", ""); quita(g, "layout (binding = 1) ", ""); quita(g, "std140, binding = 1", "std140"); quita(g, "return clamp(p / vec2(1280.0, 720.0)", "p.y = 720. - p.y; return clamp( p / vec2(1280.0, 720.0)");
        pG = prog(VS, g); glUseProgram(pG); glUniform1i(glGetUniformLocation(pG, "tex"), 0); glUniform1i(glGetUniformLocation(pG, "nitida"), 1); glUniformBlockBinding(pG, glGetUniformBlockIndex(pG, "FsUniforms"), 1); glGenBuffers(1, &ubo);
        GLuint v; glGenVertexArrays(1, &v); glBindVertexArray(v); glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        const std::pair<int, int> t[] = {{192, 600}, {40, 600}, {33, 700}, {30, 600}, {24, 700}, {21, 700}, {20, 700}, {20, 600}, {18, 600}, {16, 500}, {14, 700}};
        for (int i = 0; i < kFuentes; ++i) { CFStringRef s = cf(RAIZ + "/recursos/fonts/Inter-" + std::to_string(t[i].second) + ".ttf"); CFURLRef u = CFURLCreateWithFileSystemPath(nullptr, s, kCFURLPOSIXPathStyle, false); CFArrayRef a = CTFontManagerCreateFontDescriptorsFromURL(u); f[i] = CTFontCreateWithFontDescriptor((CTFontDescriptorRef)CFArrayGetValueAtIndex(a, 0), t[i].first * 2, nullptr); }
    }
    void quad(GLuint p, R r, R uv, C c, float W = 1280, float H = 720) { glUniform4f(glGetUniformLocation(p, "q"), r.x, r.y, r.w, r.h); glUniform4f(glGetUniformLocation(p, "uvq"), uv.x, uv.y, uv.w, uv.h); glUniform4f(glGetUniformLocation(p, "col"), c.r, c.g, c.b, c.a); glUniform2f(glGetUniformLocation(p, "pant"), W, H); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); }
    void base(GLuint t, R r, R uv, C c, float rad, float gr, C* c2 = nullptr) { glUseProgram(pB); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t); glUniform1i(glGetUniformLocation(pB, "us"), t ? 1 : 0); glUniform4f(glGetUniformLocation(pB, "r"), r.x, r.y, r.w, r.h); glUniform2f(glGetUniformLocation(pB, "rg"), rad, gr); glUniform1i(glGetUniformLocation(pB, "grad"), c2 ? 1 : 0); if (c2) glUniform4f(glGetUniformLocation(pB, "col2"), c2->r, c2->g, c2->b, c2->a); quad(pB, r, uv, c); }
    static R cubre(const T* t, R r) { float ta = float(t->w) / t->h, ra = r.w / r.h; if (ta > ra) { float w = ra / ta; return {(1 - w) / 2, 0, w, 1}; } float h = ta / ra; return {0, (1 - h) / 2, 1, h}; }
    void fondo(Tex a, Tex b, float m, float par, float velo) override { glClearColor(.1, .12, .18, 1); glClear(GL_COLOR_BUFFER_BIT); int i = 0; for (Tex q : {a, b}) if (auto* t = (const T*)q) { R u = cubre(t, {0, 0, 1280, 720}); u.x += u.w * (.03f + par); u.y += u.h * .03f; u.w *= .94f; u.h *= .94f; base(t->id, {0, 0, 1280, 720}, u, {1, 1, 1, i++ ? m : 1}, 0, 0); } else ++i;
        base(0, {0, 0, 1280, 720}, {0, 0, 1, 1}, {0, 0, 0, velo}, 0, 0); C z{0, 0, 0, 0}, ab{0, 0, 0, .42}; base(0, {0, 0, 1280, 200}, {0, 0, 1, 1}, {0, 0, 0, .34}, 0, 0, &z); base(0, {0, 504, 1280, 216}, {0, 0, 1, 1}, z, 0, 0, &ab); }
    int cd = 1, cn = 3, copias = 0; void capa(int n) override { cd = n ? 2 + n * 2 : 1; cn = n ? 3 + n * 2 : 3; }
    void capturar(const R* z = nullptr) override { int zx = 0, zy = 0, zw = 640, zh = 360; if (z) { zx = std::max(0.f, std::floor((z->x - 110) / 2)); zy = std::max(0.f, std::floor((z->y - 110) / 2)); zw = std::min(640.f, std::ceil((z->x + z->w + 110) / 2)) - zx; zh = std::min(360.f, std::ceil((z->y + z->h + 110) / 2)) - zy; if (zw <= 0 || zh <= 0) return; }
        const bool corta = glIsEnabled(GL_SCISSOR_TEST); GLint sc[4]; glGetIntegerv(GL_SCISSOR_BOX, sc); if (z) { glEnable(GL_SCISSOR_TEST); glScissor(zx, 360 - zy - zh, zw, zh); }
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[0]); ++copias; for (int d : {cd, cn}) { glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb[d]); glBlitFramebuffer(0, 0, 1280, 720, 0, 0, 640, 360, GL_COLOR_BUFFER_BIT, GL_LINEAR); }
        glDisable(GL_BLEND); glViewport(0, 0, 640, 360); glUseProgram(pD); glActiveTexture(GL_TEXTURE0); for (int p = 0; p < 2; ++p) for (int h = 0; h < 2; ++h) { glBindFramebuffer(GL_FRAMEBUFFER, fb[h ? cd : 2]); glBindTexture(GL_TEXTURE_2D, tx[h ? 2 : cd]); glUniform2f(glGetUniformLocation(pD, "paso"), h ? 0 : 2.5f / 640, h ? 2.5f / 360 : 0); quad(pD, {0, 0, 640, 360}, {0, 1, 1, -1}, {}, 640, 360); }
        glEnable(GL_BLEND); glViewport(0, 0, 1280, 720); if (z) { glScissor(sc[0], sc[1], sc[2], sc[3]); if (!corta) glDisable(GL_SCISSOR_TEST); } glBindFramebuffer(GL_FRAMEBUFFER, fb[0]); }
    void cristal(R r, float rad, float ti, float lu, float al, float bl, float cla, C to, C to2, float liso) override { if (al < .005f) return; glUseProgram(pG); struct { int u; float a, l, b; R r; float f[4]; C to, to2; } d{1, al, lu, bl, r, {std::min(rad, std::min(r.w, r.h) / 2), ti, cla, liso}, to, to2}; glBindBuffer(GL_UNIFORM_BUFFER, ubo); glBufferData(GL_UNIFORM_BUFFER, sizeof d, &d, GL_STREAM_DRAW); glBindBufferBase(GL_UNIFORM_BUFFER, 1, ubo); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, tx[cn]); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tx[cd]); R q{r.x - 44, r.y - 44, r.w + 88, r.h + 96}; quad(pG, q, q, {}); }
    std::vector<R> m_recortes; // se anidan, como en la consola
    void recorte(const R* r) override {
        if (r) {
            R c = *r;
            if (!m_recortes.empty()) {
                const R& p = m_recortes.back();
                const float x0 = std::max(c.x, p.x), y0 = std::max(c.y, p.y), x1 = std::min(c.x + c.w, p.x + p.w), y1 = std::min(c.y + c.h, p.y + p.h);
                c = {x0, y0, std::max(0.f, x1 - x0), std::max(0.f, y1 - y0)};
            }
            m_recortes.push_back(c);
        } else if (!m_recortes.empty()) m_recortes.pop_back();
        if (m_recortes.empty()) { glDisable(GL_SCISSOR_TEST); return; }
        const R& c = m_recortes.back();
        glEnable(GL_SCISSOR_TEST);
        glScissor(c.x, 720 - c.y - c.h, c.w, c.h);
    }
    GLuint pL = 0, fbL = 0, txL = 0;
    void lente(R r, float rad, float zoom, float dobla, float a) override {
        if (!pL) { std::string g = leer(RAIZ + "/shaders/noua_lente_fsh.glsl"); g = g.substr(g.find("#version")); quita(g, "#version 460", "#version 410"); quita(g, "layout (binding = 0) ", ""); quita(g, "std140, binding = 1", "std140"); quita(g, "vec3 ver(vec2 p) {", "vec3 ver( vec2 p) { p.y = 2. * region.y + region.w - p.y;");
            pL = prog(VS, g); glUniformBlockBinding(pL, glGetUniformBlockIndex(pL, "FsUniforms"), 1); txL = textura(nullptr, 640, 360)->id; glGenFramebuffers(1, &fbL); glBindFramebuffer(GL_FRAMEBUFFER, fbL); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, txL, 0); }
        const float rw = 1280 / 3.f, rh = 240; const R re{std::clamp(r.x + r.w / 2 - rw / 2, 0.f, 1280 - rw), std::clamp(r.y + r.h / 2 - rh / 2, 0.f, 720 - rh), rw, rh};
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fb[0]); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbL); const bool sc = glIsEnabled(GL_SCISSOR_TEST); glDisable(GL_SCISSOR_TEST); glBlitFramebuffer(re.x, 720 - re.y - rh, re.x + rw, 720 - re.y, 0, 0, 640, 360, GL_COLOR_BUFFER_BIT, GL_LINEAR); glBindFramebuffer(GL_FRAMEBUFFER, fb[0]); if (sc) glEnable(GL_SCISSOR_TEST);
        struct { int u; float a, z, d; R r, re; float f[4]; } d{1, a, zoom, dobla, r, re, {std::min(rad, std::min(r.w, r.h) / 2)}};
        glUseProgram(pL); glUniform1i(glGetUniformLocation(pL, "tex"), 0); glBindBuffer(GL_UNIFORM_BUFFER, ubo); glBufferData(GL_UNIFORM_BUFFER, sizeof d, &d, GL_STREAM_DRAW); glBindBufferBase(GL_UNIFORM_BUFFER, 1, ubo); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, txL);
        const R q{r.x - 24, r.y - 24, r.w + 48, r.h + 56}; quad(pL, q, q, {});
    }
    void imagen(Tex t, R r, float rad, float a) override { auto* x = (const T*)t; base(x->id, r, cubre(x, r), {1, 1, 1, a}, rad, 0); }
    void caja(R r, C c, float rad) override { base(0, r, {0, 0, 1, 1}, c, rad, 0); }
    void contorno(R r, C c, float rad, float g) override { base(0, r, {0, 0, 1, 1}, c, rad, g); }
    CTLineRef linea(const std::string& s, Fuente fu) { CFStringRef k[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName}; const void* v[] = {f[fu], kCFBooleanTrue}; CFDictionaryRef d = CFDictionaryCreate(nullptr, (const void**)k, v, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); CFStringRef c = cf(s); CFAttributedStringRef a = CFAttributedStringCreate(nullptr, c, d); CTLineRef l = CTLineCreateWithAttributedString(a); CFRelease(a); CFRelease(c); CFRelease(d); return l; }
    float ancho(const std::string& s0, Fuente fu) override { const std::string& s = noua::idioma::ver(s0); static std::map<std::string, float> m; auto& x = m[std::to_string(fu) + s]; if (!x && !s.empty()) { CTLineRef l = linea(s, fu); x = CTLineGetTypographicBounds(l, 0, 0, 0) / 2; CFRelease(l); } return x; }
    void texto(const std::string& s0, float x, float cy, Fuente fu, C c) override { if (s0.empty() || c.a <= 0) return; const std::string& s = noua::idioma::ver(s0); falta(s0, s); auto*& t = txt[std::to_string(fu) + s]; CGFloat as = CTFontGetAscent(f[fu]), de = CTFontGetDescent(f[fu]); if (!t) { int w = std::ceil(ancho(s, fu) * 2) + 4, h = std::ceil(as + de) + 2; std::vector<unsigned char> p(w * h * 4); CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); CGContextRef g = CGBitmapContextCreate(p.data(), w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast); CGContextSetRGBFillColor(g, 1, 1, 1, 1); CGContextSetTextPosition(g, 0, de + 1); CTLineRef l = linea(s, fu); CTLineDraw(l, g); CFRelease(l); CGContextRelease(g); CGColorSpaceRelease(cs); for (size_t i = 0; i < p.size(); i += 4) p[i] = p[i + 1] = p[i + 2] = 255; t = textura(p.data(), w, h); }
        base(t->id, {x, cy - t->h / 4.f, t->w / 2.f, t->h / 2.f}, {0, 0, 1, 1}, c, 0, 0); }
    void icono(const char* n, float cx, float cy, float ta, C c) override { auto*& t = ico[n]; if (!t) { CFStringRef s = cf(RAIZ + "/recursos/icons/" + n + ".png"); CFURLRef u = CFURLCreateWithFileSystemPath(nullptr, s, kCFURLPOSIXPathStyle, false); CGImageSourceRef src = CGImageSourceCreateWithURL(u, nullptr); if (!src) { std::printf("falta icono %s\n", n); return; } CGImageRef im = CGImageSourceCreateImageAtIndex(src, 0, nullptr); int w = CGImageGetWidth(im), h = CGImageGetHeight(im); std::vector<unsigned char> p(w * h * 4); CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); CGContextRef g = CGBitmapContextCreate(p.data(), w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast); CGContextDrawImage(g, CGRectMake(0, 0, w, h), im); for (size_t i = 0; i < p.size(); i += 4) if (p[i + 3]) for (int k = 0; k < 3; ++k) p[i + k] = std::min(255, p[i + k] * 255 / p[i + 3]); t = textura(p.data(), w, h); } base(t->id, {cx - ta / 2, cy - ta / 2, ta, ta}, {0, 0, 1, 1}, c, 0, 0); }
    void foto(const std::string& ruta) { std::vector<unsigned char> p(1280 * 720 * 4), q(p.size()); glBindFramebuffer(GL_FRAMEBUFFER, fb[0]); glReadPixels(0, 0, 1280, 720, GL_RGBA, GL_UNSIGNED_BYTE, p.data()); for (int y = 0; y < 720; ++y) std::memcpy(&q[y * 5120], &p[(719 - y) * 5120], 5120); for (size_t i = 3; i < q.size(); i += 4) q[i] = 255; CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); CGContextRef g = CGBitmapContextCreate(q.data(), 1280, 720, 8, 5120, cs, kCGImageAlphaPremultipliedLast); CGImageRef im = CGBitmapContextCreateImage(g); CFStringRef s = cf(ruta); CFURLRef u = CFURLCreateWithFileSystemPath(nullptr, s, kCFURLPOSIXPathStyle, false); CGImageDestinationRef d = CGImageDestinationCreateWithURL(u, CFSTR("public.png"), 1, nullptr); CGImageDestinationAddImage(d, im, nullptr); CGImageDestinationFinalize(d); }
};

// Una portada de muestra: tres colores que se funden, con un círculo (nada de esto va en la consola).
static std::vector<std::uint8_t> muestra(int w, int h, std::uint32_t o, std::uint32_t m, std::uint32_t c, int n) {
    std::vector<std::uint8_t> px(size_t(w) * h * 4); const float cx = w * (.35f + .1f * (n % 4)), cy = h * .46f, r = std::min(w, h) * .24f;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const float t = std::clamp((x / float(w) + y / float(h)) / 2, 0.f, 1.f), k = std::clamp(r - std::hypot(x - cx, y - cy) + .5f, 0.f, 1.f) * .9f;
        for (int i = 0; i < 3; ++i) { const int s = 16 - 8 * i; const float a = (o >> s) & 255, b = (m >> s) & 255, d = (c >> s) & 255; const float f = a + (b - a) * t; px[(size_t(y) * w + x) * 4 + i] = std::uint8_t(f + (d - f) * k); } px[(size_t(y) * w + x) * 4 + 3] = 255; }
    return px;
}

struct K : Consola {
    Ui* ui; std::uint64_t ab = 0; int senal = getenv("SENAL") ? atoi(getenv("SENAL")) : 3, yo = 0, bri = 85, vol = 40; bool alf = false, wifi = true, avion = false, son = true; std::string reg; std::map<std::string, T*> arte; std::map<std::uint64_t, int> var[3]; std::vector<Elem> j, h, s;
    T* gen(const Elem& e, int w, int hh, int v) { auto*& t = arte[std::to_string(e.id) + "/" + std::to_string(w) + "/" + std::to_string(v)]; if (!t) { static const std::uint32_t P[][3] = {{0x123a7a, 0x3f7fc4, 0xffb886}, {0x1a0b3b, 0x6b1f8f, 0xff5f8a}, {0x274b7d, 0x8fb4d9, 0xffd9b8}, {0x07081c, 0x1b1650, 0xff8a5c}, {0x0b2f35, 0x3f8f86, 0xd7ecc0}, {0x3b1d5e, 0xc2447a, 0xffb057}}; auto& p = P[(e.id + v) % 6]; auto px = muestra(w, hh, p[0], p[1], p[2], int(e.id) + v); t = textura(px.data(), w, hh); } return t; }
    Tex lucesNoua() override { static T* t = nullptr; if (!t) { auto px = luces(320, 180, kTonoNoua, kSatNoua, true); t = textura(px.data(), 320, 180); } return t; }
    Tex foto() override { static T* t = nullptr; static bool ya = false; if (!ya) { ya = true; if (const char* r = getenv("FOTO")) { CFStringRef q = cf(r); CFURLRef u = CFURLCreateWithFileSystemPath(nullptr, q, kCFURLPOSIXPathStyle, false); CGImageSourceRef src = CGImageSourceCreateWithURL(u, nullptr); CGImageRef im = src ? CGImageSourceCreateImageAtIndex(src, 0, nullptr) : nullptr; if (im) { int w = CGImageGetWidth(im), hh = CGImageGetHeight(im); std::vector<unsigned char> p(w * hh * 4); CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB(); CGContextRef c = CGBitmapContextCreate(p.data(), w, hh, 8, w * 4, cs, kCGImageAlphaPremultipliedLast); CGContextDrawImage(c, CGRectMake(0, 0, w, hh), im); t = textura(p.data(), w, hh); } } } return t; }
    std::map<std::string, T*> murales; // Sistema y homebrew: su luz de color, como en la consola
    T* luz(const Elem& e, int w, int hh) { auto*& t = murales[e.nombre + std::to_string(w)]; if (!t) { float tono = 0, sat = 0; if (e.tipo == Tipo::Sistema) { const float K[][2] = {{.57f, .58f}, {.61f, .2f}, {.41f, .55f}, {.97f, .6f}, {.72f, .58f}}; auto& q = K[e.accion == "album" ? 0 : e.accion == "ajustes" ? 1 : e.accion == "usuarios" ? 2 : e.accion == "controles" ? 3 : 4]; tono = q[0]; sat = q[1]; } else { C c[2]; const bool hay = colores(e, c); tonoDeApp(hay ? c : nullptr, e.id, tono, sat); } auto px = luces(w, hh, tono, sat, w == 640); t = textura(px.data(), w, hh); } return t; }
    Tex cuadrada(const Elem& e) override { return e.tipo == Tipo::Sistema ? luz(e, 288, 288) : e.nombre == "Niebla" ? nullptr : gen(e, 256, 256, var[0][e.id]); }
    Tex alta(const Elem& e) override { return gen(e, 400, 600, var[1][e.id]); }
    Tex paisaje(const Elem& e) override { if (e.tipo == Tipo::Coleccion) { auto& v = dentro[e.id]; return v.empty() ? nullptr : paisaje(v[0]); } return e.tipo == Tipo::Juego && var[2][e.id] ? gen(e, 640, 360, var[2][e.id]) : luz(e, 640, 360); }
    int hsvp[3] = {205, 75, 85}; bool carg = false; int bat = 95; C prop() { return deHsv(hsvp[0] / 360.f, hsvp[1] / 100.f, hsvp[2] / 100.f); }
    bool colores(const Elem& e, C o[2]) override { static const std::uint32_t P[][3] = {{0x123a7a, 0x3f7fc4, 0xffb886}, {0x1a0b3b, 0x6b1f8f, 0xff5f8a}, {0x274b7d, 0x8fb4d9, 0xffd9b8}, {0x07081c, 0x1b1650, 0xff8a5c}, {0x0b2f35, 0x3f8f86, 0xd7ecc0}, {0x3b1d5e, 0xc2447a, 0xffb057}}; auto& p = P[(e.id + var[0][e.id]) % 6]; auto px = muestra(96, 96, p[0], p[1], p[2], int(e.id)); return coloresDe(px.data(), 96, 96, o); }
    Ficha ficha(const Elem&) override { return {"1.2.0", "6.4 GB", "microSD"}; }
    float desc = -1;
    std::uint64_t milis() override { return std::uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
    Estado estado() override { Estado e{getenv("HORA") ? getenv("HORA") : "18:42", "martes, 15 de diciembre", std::to_string(bat) + "%", carg, wifi && senal, bat, senal}; e.descarga = desc; e.nueva = nueva; e.ahorro = ahorro; e.corta = getenv("CORTA") ? getenv("CORTA") : "mar, 29 de diciembre"; static const Dato D[] = {{Dato::Temperatura, "42 °C"}, {Dato::MicroSD, "118 GB"}, {Dato::Consola, "12.4 GB"}, {Dato::Ram, "2.1 GB"}, {Dato::RamNoua, "210 MB"}, {Dato::Fps, "60"}, {Dato::Encendida, "3 h 12 min"}, {Dato::Ip, "192.168.1.20"}}; for (int i : dat) e.datos.push_back(D[i]); return e; }
    std::vector<int> dat{0, 1};
    void ajCapsula() { // la cápsula de información (maqueta)
        std::vector<Fila> r;
        auto in = [&](const char* n, const char* s, std::function<bool()> si, std::function<void()> p) { Fila f{.nombre = n, .sub = s}; f.clase = Fila::Interruptor; f.si = si; f.pulsa = p; r.push_back(f); };
        in("Mostrar la cápsula", "Arriba, al centro", [this] { return ui->datosArriba; }, [this] { ui->datosArriba = !ui->datosArriba; ajCapsula(); });
        if (ui->datosArriba) {
            in("También en el bloqueo", "En el mismo lugar", [this] { return ui->datosBloqueo; }, [this] { ui->datosBloqueo = !ui->datosBloqueo; });
            Fila g{.nombre = "Qué muestra: hasta 4 datos"}; g.clase = Fila::Dato; g.grupo = true; r.push_back(g);
            const char* n[][2] = {{"Temperatura", "La del procesador"}, {"Espacio en la microSD", "Lo que queda libre"}, {"Espacio en la consola", "Lo que queda libre"}, {"RAM de la consola", "La que usa todo el sistema"}, {"RAM de nouaNX", "La que usa solo el menú"}, {"FPS de nouaNX", "Solo del menú, no de tus juegos"}, {"Tiempo encendida", "Desde el último inicio"}, {"Dirección IP", "En tu red Wi-Fi"}};
            for (int i = 0; i < 8; ++i) in(n[i][0], n[i][1], [this, i] { return std::count(dat.begin(), dat.end(), i) > 0; }, [this, i] { if (std::erase(dat, i)) return; if (dat.size() >= 4) return ui->aviso("Ya hay 4 datos"); dat.push_back(i); });
        }
        ui->abrirPanel("Cápsula de información", r, false, [this] { ajustes(); });
    }

    bool nueva = false; std::function<bool()> camino() { return [this] { return nueva || desc >= 0; }; }
    std::uint64_t abierto() override { return ab; }
    std::string nombreAbierto() override { for (auto* l : {&j, &h}) for (auto& e : *l) if (e.id == ab) return e.nombre; return ""; }
    bool lanzar(const Elem& e) override { reg += "lanzar:" + e.nombre + " "; if (e.tipo != Tipo::Sistema) { ab = e.id; ui->regresar(); ui->volverDeJuego(e.id); } return true; }
    bool reanudar() override { reg += "reanudar "; ui->regresar(); return true; }
    void abrirEncima(const Elem& e) override { reg += "encima:" + e.nombre + " "; }
    void cerrarJuego(std::function<void()> f) override { reg += "cerrar "; ab = 0; if (f) f(); }
    std::uint64_t antesOc = 0;
    // Colecciones (maqueta de las de NouaActivity)
    std::vector<std::pair<std::string, std::set<std::uint64_t>>> cols; std::map<std::uint64_t, std::vector<Elem>> dentro;
    std::set<std::uint64_t>* col(const std::string& n) { for (auto& c : cols) if (c.first == n) return &c.second; return nullptr; }
    static std::uint64_t idCol(const std::string& n) { return 0xFD00000000000000ULL | (std::hash<std::string>{}(n) & 0xFFFFFFFFFFFFULL); }
    std::vector<Elem> porColecciones() {
        std::vector<Elem> r; dentro.clear(); if (!col(ui->coleccion)) ui->coleccion.clear();
        for (auto& [n, ids] : cols) { std::vector<Elem> v; for (auto* l : {&j, &h}) for (auto& e : *l) if (ids.count(e.id)) v.push_back(e); if (n == ui->coleccion) return v; Elem e; e.id = idCol(n); e.nombre = n; e.sub = v.empty() ? "Vacía" : v.size() == 1 ? "1 juego" : std::to_string(v.size()) + " juegos"; e.tipo = Tipo::Coleccion; if (v.size() > 4) v.resize(4); dentro[e.id] = v; r.push_back(e); }
        Elem e; e.id = idCol(""); e.nombre = "Nueva colección"; e.sub = "Junta los juegos que quieras"; e.accion = "nueva"; e.tipo = Tipo::Coleccion; r.push_back(e); return r;
    }
    const std::vector<Elem>& deColeccion(const Elem& e) override { return dentro[e.id]; }
    void abrirColeccion(const Elem* e) override { if (e && e->accion == "nueva") return nueva_(0); auto antes = ui->coleccion; ui->coleccion = e ? e->nombre : ""; pon(); ui->entrar(e ? 0 : idCol(antes)); }
    void nueva_(std::uint64_t i) { ui->pedirTexto("Nueva colección", "Por ejemplo: Para jugar en familia", "", 40, [this, i](std::string t) { if (t.empty()) return; if (col(t)) return ui->aviso("Ya tienes una colección con ese nombre"); cols.emplace_back(t, i ? std::set<std::uint64_t>{i} : std::set<std::uint64_t>{}); pon(); if (i) return ui->aviso("Se agregó a " + t); ui->elegir(idCol(t), kColecciones); elige(t); }); }
    void elige(const std::string& n) { std::vector<Fila> r; for (auto* l : {&j, &h}) { Fila g{.nombre = l == &j ? "Juegos" : "Homebrew"}; g.clase = Fila::Dato; g.grupo = true; r.push_back(g); for (auto& e : *l) { Fila f{.nombre = e.nombre}; f.clase = Fila::Interruptor; f.si = [this, n, i = e.id] { return col(n) && col(n)->count(i); }; f.pulsa = [this, n, i = e.id] { auto* c = col(n); if (c && !c->erase(i)) c->insert(i); pon(); }; r.push_back(f); } } ui->abrirPanel(n, r, false); }
    void opcionesColeccion(const Elem* e) override { if (e && e->accion == "nueva") return; const std::string n = e ? e->nombre : ui->coleccion; Fila a{.nombre = "Elegir juegos"}, b{.nombre = "Cambiar nombre"}, c{.nombre = "Eliminar colección", .roja = true}, d{.nombre = "Cancelar"}; a.pulsa = [this, n] { elige(n); }; c.pulsa = [this, n] { Fila si{.nombre = "Eliminar", .roja = true}, no{.nombre = "Cancelar"}; si.pulsa = [this, n] { std::erase_if(cols, [&](auto& q) { return q.first == n; }); pon(); }; ui->preguntar("¿Eliminar " + n + "? Sus juegos se conservan.", {si, no}); }; ui->preguntar(n, {a, b, c, d}); }
    void colecciones(const Elem& e) override { if (cols.empty()) return nueva_(e.id); std::vector<Fila> r; for (auto& c : cols) { Fila f{.nombre = c.first}; f.clase = Fila::Interruptor; f.si = [this, n = c.first, i = e.id] { return col(n) && col(n)->count(i); }; f.pulsa = [this, n = c.first, i = e.id] { auto* q = col(n); if (q && !q->erase(i)) q->insert(i); sobra = true; }; r.push_back(f); } Fila n{.nombre = "Nueva colección"}; n.separa = true; n.pulsa = [this, i = e.id] { nueva_(i); }; r.push_back(n); ui->abrirPanel("Colecciones", r, false); }
    void pon() { std::vector<Elem> q; ui->ocultos = 0; for (auto& e : h) { ui->ocultos += e.oculto; if (!e.oculto || ui->verOcultos || ab == e.id || (ui->enOpciones() && ui->elegida() == e.id)) q.push_back(e); } std::stable_partition(q.begin(), q.end(), [w = ui->enOpciones() ? ui->elegida() : 0](auto& e) { return !e.oculto || e.id == w; }); if (!ui->ocultos) ui->verOcultos = false; std::vector<Elem> jj; ui->juegosOcultos = 0; for (auto& e : j) { const bool oc = e.oculto && e.tipo == Tipo::Juego; ui->juegosOcultos += oc; if (!oc || ab == e.id || (ui->enOpciones() && ui->elegida() == e.id)) jj.push_back(e); } ui->listas(jj, q, s, porColecciones()); }
    void ocultosJ() { std::vector<Fila> r; for (auto& e : j) if (e.oculto && e.tipo == Tipo::Juego) { Fila f{.nombre = e.nombre}; f.pulsa = [this, e] { Fila a{.nombre = "Jugar"}, b{.nombre = "Mostrar en Juegos"}, c{.nombre = "Cancelar"}; a.pulsa = [this, e] { ui->jugar(e); }; b.pulsa = [this, e] { ocultar(e); ui->aviso(e.nombre + " vuelve a salir en Juegos"); if (ui->juegosOcultos) ocultosJ(); }; c.pulsa = [this] { ocultosJ(); }; ui->preguntar(e.nombre, {a, b, c}); }; r.push_back(f); } ui->abrirPanel("Juegos ocultos", r, false, [this] { ajustes(); }); }
    void ocultar(const Elem& e) override { for (auto* l : {&h, &j}) for (auto& x : *l) if (x.id == e.id) x.oculto = !x.oculto; sobra = true; pon(); }
    bool sobra = false;
    void paso() { ++galT; if (ui->verOcultos && ui->enPagina() != 1) { ui->verOcultos = false; sobra = true; } if (sobra && !ui->enOpciones()) { sobra = false; pon(); } }
    std::string nombreMenos() override { return getenv("MENOS") ? getenv("MENOS") : "Homebrew"; }
    void menos() override {
        if (ui->enPagina() != 1) { reg += "menos "; ui->aviso("Se abriría " + nombreMenos()); return; }
        if (!ui->ocultos) { ui->aviso("No hay homebrew ocultos. Se ocultan desde sus opciones, con +"); return; }
        const bool ver = ui->verOcultos = !ui->verOcultos; if (ver) antesOc = ui->elegida(); pon(); std::uint64_t id = antesOc;
        if (ver) for (auto& e : ui->pagina(1)) if (e.oculto) { id = e.id; break; } ui->elegir(id);
    }
    std::string puedeAbrir(const Elem&) override { return ""; }
    int galT = 999; bool sinClave = getenv("SINCLAVE");
    bool abrirImagenes(const Elem&) override { galT = 0; return true; }
    Galeria imagenes(const Elem& e, Arte q) override { Galeria g; const int f = int(q), n = sinClave ? 1 : f == 0 ? 15 : f == 1 ? 21 : 12, ya = std::min(n, galT / 7); g.elegida = var[f][e.id]; g.buscando = ya < n; if (sinClave && !g.buscando) g.nada = "Pon imágenes en la carpeta noua_nx/imagenes o tu clave de SteamGridDB en Ajustes"; for (int i = 0; i < std::max(1, ya); ++i) g.v.push_back(!ya ? nullptr : f == 0 ? gen(e, 256, 256, i) : f == 1 ? gen(e, 400, 600, i) : i ? gen(e, 640, 360, i) : luz(e, 640, 360)); return g; }
    void elegirImagen(const Elem& e, Arte q, int i) override { var[int(q)][e.id] = i; }
    int recT = 0; Entera rec; bool pregunta = getenv("QUIEN"), ahorro = false; int recibidas = 0;
    bool abrirRecorte(const Elem& e, Arte q, int i) override { recT = 0; rec = {}; const int w = q == Arte::Miniatura ? 1200 : q == Arte::Caratula ? 900 : 1100, hh = q == Arte::Miniatura ? 800 : q == Arte::Caratula ? 900 : 1300; Elem x = e; if (e.tipo != Tipo::Juego) return false; rec = {gen(x, w, hh, i), w, hh, false}; return true; }
    Entera recorte() override { return ++recT > 8 ? rec : Entera{}; }
    void guardarRecorte(R r) override { char b[96]; std::snprintf(b, sizeof b, "recorte:%.3f,%.3f,%.3f,%.3f ", r.x, r.y, r.w, r.h); reg += b; std::puts(b); }
    bool quienJuega(const Elem& e, std::function<void()> f) override { if (!pregunta || !(e.tipo == Tipo::Juego || (e.tipo == Tipo::Homebrew && e.enJuegos))) return false; auto v = panelUsuarios(); v.resize(4); for (int i = 0; i < 4; ++i) v[i].pulsa = [this, i, f] { yo = i; f(); }; ui->abrirPanel("¿Quién juega?", v, true); ui->oscurecer(); return true; }
    std::vector<int> wid; // los widgets del bloqueo, en el orden en que se encendieron
    std::vector<Widget> widgets() override {
        std::vector<Widget> r;
        for (int c : wid) { Widget w; w.clase = static_cast<Widget::Clase>(c); switch (w.clase) {
            case Widget::Calendario: w.titulo = "Diciembre 2026"; w.sub = "Martes"; w.dia = 15; w.primero = 2; w.dias = 31; break;
            case Widget::Seguir: w.titulo = j[2].nombre; w.sub = "128 h jugadas"; w.foto = gen(j[2], 256, 256, 0); break;
            case Widget::Musica: w.titulo = "Lluvia de verano"; w.sub = "1:24 / 3:41"; w.barra = .38f; w.activo = !getenv("PAUSA"); break;
            case Widget::MasJugados: { const char* t[] = {"128 h", "42 h", "36 h"}; const int q[] = {2, 0, 1}; for (int i = 0; i < 3; ++i) w.r.push_back({j[q[i]].nombre, t[i], -1, gen(j[q[i]], 256, 256, 0)}); break; }
            case Widget::Bateria: { const Estado e = estado(); w.titulo = e.bateria; w.barra = e.carga / 100.f; w.activo = e.cargando; w.sub = e.cargando ? "Cargando" : "Sin cargar"; break; }
            case Widget::Espacio: w.r = {{"Consola", "15.1 GB", .41f}, {"microSD", "90.4 GB", .62f}}; break;
            case Widget::Rendimiento: w.titulo = getenv("VACIO") ? "—" : "42 °C"; w.r = {{"RAM", "2.1 GB", .52f}, {"microSD", "90.4 GB", .62f}}; break;
        }
            if (getenv("VACIO")) { w.foto = nullptr; w.r.clear(); if (c == 1) { w.titulo = "Sin juegos aún"; w.sub = ""; } if (c == 2) { w.titulo = "Sin música"; w.sub = ""; w.barra = -1; } if (c == 6) w.r = {{"RAM", "—", -1}, {"microSD", "…", -1}}; if (c == 5) w.r = {{"Consola", "…", -1}, {"microSD", "…", -1}}; if (c == 0) { w.titulo = "Septiembre 2028"; w.sub = "Miércoles"; w.primero = 6; w.dia = 31; w.dias = 31; } }
            r.push_back(w); }
        return r;
    }
    void ajWidgets() {
        std::vector<Fila> r; Fila g{.nombre = "Hasta 4. Apágalos todos para una pantalla limpia"}; g.clase = Fila::Dato; g.grupo = true; r.push_back(g);
        const std::pair<const char*, const char*> n[] = {{"Calendario", "El mes, con el día de hoy"}, {"Seguir jugando", "El último juego que abriste"}, {"Música", "La canción que suena"}, {"Más jugados", "Tus tres juegos con más horas"}, {"Batería", "Cuánta queda y si está cargando"}, {"Espacio libre", "El de la consola y la microSD"}, {"Sistema", "Temperatura, RAM y microSD"}};
        for (int i = 0; i < 7; ++i) { Fila f{.nombre = n[i].first, .sub = n[i].second}; f.clase = Fila::Interruptor; f.si = [this, i] { return std::count(wid.begin(), wid.end(), i) > 0; }; f.pulsa = [this, i] { if (std::erase(wid, i)) return; if (wid.size() >= 4) return ui->aviso("Ya hay 4 widgets"); wid.push_back(i); }; r.push_back(f); }
        Fila v{.nombre = "Ver cómo queda"}; v.separa = true; v.pulsa = [this] { ui->bloquear(true); }; r.push_back(v);
        ui->abrirPanel("Widgets", r, false, [this] { ajustes(); });
    }
    ClaveQr claveQr() override { if (getenv("SINRED")) return {nullptr, "", "Conecta la consola a tu Wi-Fi para ver aquí un código. Con él pones, desde tu teléfono, la clave gratuita de SteamGridDB que descarga los fondos y las carátulas.", 0, false}; static auto q = std::make_shared<const Qr>(hacerQr("http://192.168.100.125:8080/k7f3qx")); return {q, "http://192.168.100.125:8080/k7f3qx", "", claveEst, claveHay}; }
    int claveEst = 0; bool claveHay = false;
    void desdeTelefono() override { telefono(nullptr); }
    void telefono(std::function<void()> atras) {
        std::vector<Fila> r; auto pa = [&](const char* t) { Fila p{.nombre = t}; p.clase = Fila::Dato; p.parrafo = true; r.push_back(p); };
        pa("Apunta la cámara de tu teléfono al código. Debe estar en la misma red Wi-Fi."); Fila q; q.clase = Fila::Dato; q.qr = std::make_shared<const Qr>(hacerQr("http://192.168.1.20:8080/k7f3qx")); r.push_back(q);
        pa("O abre http://192.168.1.20:8080/k7f3qx en su navegador"); Fila d{.nombre = "Recibidos"}; d.clase = Fila::Dato; d.dice = [] { return std::string("2"); }; r.push_back(d);
        Fila l{.nombre = "Listo"}; l.fija = true; l.queda = atras != nullptr; l.pulsa = [atras] { if (atras) atras(); }; r.push_back(l); ui->abrirPanel("Desde el teléfono", r, false, atras);
    }
    void pasar() { std::vector<Fila> r; Fila p{.nombre = "Escanea un código con tu teléfono y elige las fotos o canciones. Sin cables ni apps: solo deben estar en la misma red Wi-Fi."}; p.clase = Fila::Dato; p.parrafo = true; r.push_back(p); for (auto [n, d] : {std::pair{"Imágenes para tus juegos", "Salen al cambiar la miniatura, la carátula o el fondo"}, {"Fondo de pantalla", "Salen en Elegir foto"}, {"Música", "Para la música de fondo"}}) { Fila f{.nombre = n, .sub = d}; f.queda = true; f.pulsa = [this] { telefono([this] { pasar(); }); }; r.push_back(f); } ui->abrirPanel("Pasar del teléfono", r, false, [this] { ajustes(); }); }
    Fila disco(int d) { Fila f{.nombre = d ? "microSD" : "Memoria de la consola"}; f.queda = true; f.progreso = [d] { return d ? .62f : .41f; }; f.dice = [d] { return std::string(d ? "90.4 GB libres de 238.3 GB" : "15.1 GB libres de 25.6 GB"); }; f.pulsa = [this] { almacen(); }; return f; }
    void acerca() { std::vector<Fila> r; auto g = [&](const char* n) { Fila f{.nombre = n}; f.clase = Fila::Dato; f.grupo = true; r.push_back(f); }; auto da = [&](const char* n, const char* d) { Fila f{.nombre = n}; f.clase = Fila::Dato; f.dice = [d] { return std::string(d); }; r.push_back(f); };
        g("Consola"); da("Sistema", "23.0.1"); da("Atmosphère", "1.12.1"); da("N.º de serie", "XJE00000000000"); da("Dirección IP", "192.168.1.20"); g("Almacenamiento: A para ver qué ocupa espacio"); r.push_back(disco(0)); r.push_back(disco(1)); g("nouaNX"); da("Versión", "1.8.92"); da("RAM", "210 MB"); da("Carátulas", "48 MB"); da("FPS", "60"); Fila d{.nombre = "Desactivar nouaNX", .roja = true}; d.separa = true; r.push_back(d); ui->abrirPanel("Acerca de", r, false, [this] { ajustes(); }); }
    void almacen() { std::vector<Fila> r; auto g = [&](const char* n) { Fila f{.nombre = n}; f.clase = Fila::Dato; f.grupo = true; r.push_back(f); }; auto da = [&](const char* n, const char* d) { Fila f{.nombre = n}; f.clase = Fila::Dato; f.dice = [d] { return std::string(d); }; r.push_back(f); };
        auto ju = [&](const std::string& n, const char* t, float p, bool hb = false) { Fila f{.nombre = n}; f.queda = true; f.progreso = [p] { return p; }; f.dice = [t] { return std::string(t); }; f.pulsa = [this, n, t, hb] { ui->preguntar(hb ? "¿Borrar " + n + " de la tarjeta SD?" : "¿Borrar " + n + "? Ocupa " + t + ". Tus partidas guardadas se conservan.", {{.nombre = "Cancelar"}, {.nombre = "Borrar", .roja = true}}); }; r.push_back(f); };
        for (int d = 0; d < 2; ++d) { g(d ? "microSD" : "Memoria de la consola"); Fila b = disco(d); b.clase = Fila::Dato; b.nombre = "Espacio"; r.push_back(b); if (!d) { ju(j[0].nombre, "7.2 GB", .28f); ju(j[4].nombre, "812 MB", .03f); da("Partidas guardadas y otros", "2.5 GB"); } else { ju(j[2].nombre, "16.3 GB", .07f); ju(j[1].nombre, "13.8 GB", .058f); ju(j[3].nombre, "6.1 GB", .026f); g("Homebrew"); ju("RetroArch", "310 MB", .002f, true); ju("Sphaira", "14 MB", 0, true); g("Lo demás en la microSD"); da("Capturas y videos", "1.9 GB"); da("Imágenes, música y ajustes de nouaNX", "240 MB"); da("Otros archivos", "38.6 GB"); } }
        ui->abrirPanel("Almacenamiento", r, false, [this] { acerca(); }); }
    Fila filaAhorro() { Fila f{.nombre = "Ahorro de batería"}; f.clase = Fila::Interruptor; f.si = [this] { return ahorro; }; f.pulsa = [this] { ahorro = !ahorro; ui->quietud = ahorro; ui->aviso(ahorro ? "Ahorro de batería encendido" : "Ahorro de batería apagado"); ui->detras(); }; return f; }
    void restablecer(const Elem& e) override { var[0][e.id] = var[1][e.id] = var[2][e.id] = 0; ui->aviso("Se restauraron la carátula y el fondo"); }
    void renombrar(const Elem& e) override { ui->pedirTexto("Cambiar nombre", "Vacío: vuelve a " + e.nombre, e.nombre, 64, [this](std::string t) { reg += "nombre:" + t + " "; }); }
    void fijar(const Elem& e) override { for (auto& x : j) if (x.id == e.id) x.fijo = !x.fijo; std::stable_sort(j.begin(), j.end(), [](auto& a, auto& b) { return a.fijo > b.fijo; }); pon(); }
    void mostrarEnJuegos(const Elem& e) override { bool si = !e.enJuegos; std::uint64_t i = e.id; std::erase_if(j, [&](auto& x) { return x.id == i; }); for (auto& x : h) if (x.id == i) { x.enJuegos = si; if (si) { Elem y = x; y.sub.clear(); y.segundos = 7200; j.insert(j.begin(), y); } } pon(); }
    void desbloqueada() override { reg += "desbloqueada "; }
    void borrar(const Elem& e) override { reg += "borrar:" + e.nombre + " "; std::erase_if(j, [&](auto& x) { return x.id == e.id; }); pon(); ui->aviso(e.nombre + " se borró"); }
    void finOpciones(const Elem&) override {}
    void color() { std::vector<Fila> r; Fila m; m.clase = Fila::Dato; m.tono = kPersonalizado; m.nombre = "Tu color"; m.dice = [] { return std::string("#3699D9"); }; r.push_back(m); int k = 0; for (auto n : {"Color", "Intensidad", "Brillo"}) { Fila b; b.clase = Fila::Barra; b.nombre = n; int* v = &hsvp[k]; int tope = k ? 100 : 359; b.num = [v, tope] { return int(std::lround(*v * 100.f / tope)); }; if (k) b.dice = [v] { return std::to_string(*v) + "%"; }; b.cambia = [this, v, tope](int d) { *v = tope == 100 ? std::clamp(*v + d * 2, 0, 100) : (*v + d * 3 + 360) % 360; ui->tema(kPersonalizado, prop()); }; b.pon = [this, v, tope](float q) { *v = int(q * tope); ui->tema(kPersonalizado, prop()); }; b.pinta = k == 0 ? std::function<C(float)>([](float q) { return deHsv(q * .997f, .9f, 1); }) : k == 1 ? std::function<C(float)>([this](float q) { return deHsv(hsvp[0] / 360.f, q, std::max(.35f, hsvp[2] / 100.f)); }) : std::function<C(float)>([this](float q) { return deHsv(hsvp[0] / 360.f, hsvp[1] / 100.f, q); }); r.push_back(b); ++k; } ui->abrirPanel("Tema personalizado", r, false, [this] { temas(); }); }
    int tem = 1; void temas() { std::vector<Fila> r; for (int t : {kTransparente, kClaro, kOscuro, kAutomatico, kTransOscuro, kAdaptativo, kPersonalizado}) { Fila f{.nombre = tono(t).nombre}; f.tono = t; f.queda = true; f.activa = t == tem; if (t == kAdaptativo) f.sub = "Toma el color del juego"; if (t == kTransOscuro) f.sub = "De noche cambia a oscuro"; if (t == kPersonalizado) f.sub = "Elige tu color"; if (t == kAutomatico) f.sub = "Claro de día, oscuro de noche"; f.pulsa = [this, t] { tem = t; ui->tema(t, prop()); if (t == kPersonalizado) color(); else temas(); }; r.push_back(f); } ui->abrirPanel("Color del tema", r, false, [this] { ui->boton(Boton::Rr); }); }
    // El reproductor (maqueta del de NouaActivity::abrirMusica)
    std::vector<std::pair<std::string, std::string>> mCan{{"Lluvia de verano", "Los Faros"}, {"Marea alta", "Ana Lucía"}, {"Camino al norte", ""}, {"Noche de ciudad", "Neón"}, {"Un viaje larguísimo por las montañas del sur, con nombre muy largo", "Orquesta del Valle"}, {"Brisa", "Ana Lucía"}, {"Domingo", "Los Faros"}};
    int mIdx = 0, mVol = 60; bool mPausa = false, mOn = true;
    void reproductor() {
        const bool nuevo = ui->panel() != "Música";
        std::vector<Fila> r;
        Fila h; h.clase = Fila::Dato; h.cabeza = h.arriba = true;
        if (mOn) { h.nombre = mCan[mIdx].first; h.sub = mCan[mIdx].second; h.progreso = [] { return .38f; }; h.dice = [] { return std::string("1:24 / 3:41"); }; }
        else { h.nombre = "Música apagada"; h.sub = "Elige una canción o enciéndela abajo"; }
        r.push_back(h);
        auto bo = [&](const char* n, const char* ic, std::function<void()> f) { Fila b{.nombre = n}; b.icono = ic; b.queda = b.arriba = true; b.pulsa = [this, f] { if (!mOn) mOn = true; else f(); reproductor(); }; r.push_back(b); };
        bo("Anterior", "anterior", [this] { mIdx = (mIdx + int(mCan.size()) - 1) % int(mCan.size()); mPausa = false; });
        const bool pa = mPausa || !mOn;
        bo(pa ? "Reproducir" : "Pausa", pa ? "play" : "pausa", [this] { mPausa = !mPausa; });
        bo("Siguiente", "siguiente", [this] { mIdx = (mIdx + 1) % int(mCan.size()); mPausa = false; });
        { Fila g{.nombre = "Canciones"}; g.clase = Fila::Dato; g.grupo = g.arriba = true; r.push_back(g); }
        for (int i = 0; i < int(mCan.size()); ++i) { Fila c{.nombre = mCan[i].first}; c.activa = mOn && i == mIdx; c.queda = true; c.pulsa = [this, i] { mIdx = i; mOn = true; mPausa = false; reproductor(); }; r.push_back(c); }
        { Fila v{.nombre = "Volumen"}; v.clase = Fila::Barra; v.fija = v.separa = true; v.num = [this] { return mVol; }; v.cambia = [this](int d) { mVol = std::clamp(mVol + d * 5, 0, 100); }; r.push_back(v); }
        { Fila m{.nombre = "Música"}; m.clase = Fila::Interruptor; m.fija = true; m.queda = true; m.si = [this] { return mOn; }; m.pulsa = [this] { mOn = !mOn; reproductor(); }; r.push_back(m); }
        ui->abrirPanel("Música", r, false, [this] { ui->abrirPanel("Panel rápido", panelRapido(), false); });
        if (nuevo) ui->elegirFila(2);
    }
    std::vector<Fila> panelRapido() override { auto b = [](const char* n, int* v) { Fila f; f.clase = Fila::Barra; f.nombre = n; f.num = [v] { return *v; }; f.cambia = [v](int d) { *v = std::clamp(*v + d * 5, 0, 100); }; f.pon = [v](float q) { *v = int(std::lround(q * 100)); }; return f; }; auto i = [](const char* n, const char* ic, bool* v) { Fila f; f.icono = ic; f.clase = Fila::Interruptor; f.nombre = n; f.si = [v] { return *v; }; f.pulsa = [v] { *v = !*v; }; return f; }; std::vector<Fila> r{b("Brillo", &bri), b("Volumen", &vol), i("Wi-Fi", "wifi", &wifi), i("Avión", "avion", &avion), devBoton ? i("Modo desarrollador", "codigo", &dev) : i("Sonidos", "sonido", &son)}; if (getenv("AHORRO")) { Fila q = filaAhorro(); q.icono = "ahorro"; r.push_back(q); Fila t{.nombre = "Pasar del teléfono"}; t.icono = "telefono"; t.pulsa = [this] { telefono(nullptr); }; r.push_back(t); } { Fila q{.nombre = "Reiniciar"}; q.icono = "reinicio"; q.pulsa = [this] { ui->preguntar("Reiniciar", {{.nombre = "Reiniciar el sistema"}, {.nombre = "Reiniciar en hekate"}, {.nombre = "Cancelar"}}); }; r.push_back(q); } { Fila d; d.clase = Fila::Interruptor; d.nombre = "Modo desarrollador"; d.si = [this] { return dev; }; d.pulsa = [this] { dev = !dev; ui->aviso(dev ? "Modo desarrollador activado" : "Modo desarrollador desactivado: así la ve un usuario normal"); }; r.push_back(d); } { Fila d; d.clase = Fila::Interruptor; d.nombre = "Animaciones"; d.si = [this] { return anim; }; d.pulsa = [this] { anim = !anim; }; r.push_back(d); } { Fila t; t.clase = Fila::Valor; t.nombre = "Tema"; t.dice = [this] { return std::string(tono(tem).nombre); }; t.pulsa = [this] { temas(); }; r.push_back(t); } { Fila t; t.clase = Fila::Valor; t.nombre = "Orden de los juegos"; t.dice = [this] { return std::string(alf ? "Alfabético" : "Recientes"); }; t.cambia = [this](int) { alf = !alf; if (alf) std::stable_sort(j.begin(), j.end(), [](auto& a, auto& b) { return claveOrden(a.nombre) < claveOrden(b.nombre); }); else std::stable_sort(j.begin(), j.end(), [](auto& a, auto& b) { return a.id < b.id; }); pon(); }; r.push_back(t); } { Fila t; t.clase = Fila::Valor; t.nombre = "Tipo de tarjetas"; t.dice = [this] { return std::string(ui->verticales ? "Verticales" : "Horizontales"); }; t.cambia = [this](int) { ui->ponVerticales(!ui->verticales); }; t.pulsa = [c = t.cambia] { c(1); }; t.queda = true; r.push_back(t); } for (auto n : {"Controles", "Suspender", "Acerca de la consola"}) { Fila q{.nombre = n}; r.push_back(q); } { Fila q{.nombre = "Apagar", .roja = true}; q.pulsa = [this] { ui->preguntar("Apagar", {{.nombre = "Reiniciar la consola"}, {.nombre = "Reiniciar en hekate"}, {.nombre = "Apagar", .roja = true}}); }; r.push_back(q); } { Fila g{.nombre = "Notificaciones"}; g.clase = Fila::Dato; g.grupo = true; r.push_back(g); } { Fila m{.nombre = mCan[mIdx].first}; m.progreso = [] { return .38f; }; m.dice = [] { return std::string("1:24 / 3:41"); }; m.queda = true; m.pulsa = [this] { reproductor(); }; r.push_back(m); } if (nueva && desc < 0) { Fila d{.nombre = "nouaNX v1.8.65", .sub = "Versión nueva"}; d.azul = camino(); d.pulsa = [this] { maqueta(8); }; r.push_back(d); } if (desc >= 0) { Fila d{.nombre = "nouaNX 1.8.31"}; d.azul = camino(); d.progreso = [this] { return desc; }; d.llena = true; r.push_back(d); } return r; }
    void abrirAjustes() override { ajustes(); }
    bool bt = true, anim = false, dev = true, devBoton = false;
    void editor() {
        std::vector<Fila> r;
        for (auto [n, d] : std::vector<std::pair<const char*, const char*>>{{"Brillo", "Barra"}, {"Volumen", "Barra"}, {"Wi-Fi", "Botón"}, {"Modo avión", "Botón"}, {"Sonidos del menú", "Botón"}, {"Reiniciar", "Botón"}, {"Tema", "Acceso"}, {"Orden de la pestaña", "Acceso"}, {"Bluetooth", "Oculto"}, {"Ajustes", "Acceso"}, {"Acerca de la consola", "Acceso"}, {"Apagar", "Botón"}}) {
            Fila f{.nombre = n}; f.clase = Fila::Valor; f.agarra = true; f.queda = true; std::string v = d; f.dice = [v] { return v; }; f.cambia = [](int) {}; f.pulsa = [] {};
            if (std::string(n) == "Tema") { f.activa = true; f.sub = "Muévela con ↑ ↓ y déjala con A"; }
            r.push_back(f);
        }
        Fila x{.nombre = "Dejar como venía"}; x.separa = true; r.push_back(x);
        ui->abrirPanel("Tu panel rápido", r, false, [this] { ajustes(); });
    }
    std::vector<int> orden{0, 1, 2, 3}; std::set<int> sinP; int princ = 0, mueve = -1; // las pestañas, con las reglas de NouaActivity
    void ponP(bool a = false) { std::vector<int> q; for (int p : orden) if (!sinP.count(p)) q.push_back(p); while (sinP.count(princ)) princ = (princ + 1) % 4; ui->ponPestanas(q, princ, a); }
    void moverP(int p, int a) { auto de = std::find(orden.begin(), orden.end(), p), en = std::find(orden.begin(), orden.end(), a); if (de < en) std::rotate(de, de + 1, en + 1); else std::rotate(en, de, de + 1); ponP(); }
    void ajPest() {
        static const char* const N[] = {"Juegos", "Homebrew", "Sistema", "Colecciones"}; if (ui->panel() != "Pestañas y juegos") mueve = -1;
        std::vector<Fila> r; int el = -1; Fila g{.nombre = "Pestañas: A para moverlas, ← → para mostrarlas u ocultarlas"}; g.clase = Fila::Dato; g.grupo = true; r.push_back(g);
        for (int p : orden) { Fila f{.nombre = N[p]}; f.clase = Fila::Valor; f.agarra = f.queda = f.callada = true; f.dice = [this, p] { return std::string(sinP.count(p) ? "Oculta" : "Visible"); };
            f.cambia = [this, p](int) { if (mueve >= 0) return; if (!sinP.erase(p)) { if (4 - int(sinP.size()) <= 2) return ui->aviso("Debe haber al menos dos pestañas"); sinP.insert(p); } ponP(); };
            f.pulsa = [this, p] { if (mueve < 0) mueve = p; else { if (mueve != p) moverP(mueve, p); mueve = -1; } ajPest(); };
            if (p == mueve) { f.activa = true; f.sub = "Muévela con ↑ ↓ y déjala con A"; el = int(r.size()); } r.push_back(f); }
        Fila pr{.nombre = "Principal"}; pr.clase = Fila::Valor; pr.dice = [this] { return std::string(N[princ]); }; pr.cambia = [this](int d) { do princ = (princ + (d < 0 ? 3 : 1)) % 4; while (sinP.count(princ)); ponP(true); }; r.push_back(pr);
        g.nombre = "Juegos y homebrew"; r.push_back(g); for (auto [n, v] : {std::pair{"Orden de los juegos", "Recientes"}, {"Orden de homebrew", "Alfabético"}}) { Fila f{.nombre = n}; f.clase = Fila::Valor; f.dice = [v = v] { return std::string(v); }; f.cambia = [](int) {}; r.push_back(f); } for (auto n : {"Juegos ocultos", "Carátulas"}) { Fila f{.nombre = n}; f.queda = true; r.push_back(f); }
        ui->abrirPanel("Pestañas y juegos", r, false, [this] { mueve = -1; ajustes(); }); if (el >= 0) ui->elegirFila(el);
        ui->alTeclear(mueve < 0 ? std::function<bool(Boton)>() : [this](Boton b) { int n = int(std::find(orden.begin(), orden.end(), mueve) - orden.begin()), a = n + (b == Boton::Aba ? 1 : -1); if (b == Boton::Arr || b == Boton::Aba) { if (a >= 0 && a < 4) moverP(mueve, orden[a]); ajPest(); return true; } if (b == Boton::B) { mueve = -1; ajPest(); return true; } return b == Boton::Izq || b == Boton::Der; });
    }
    void ajustes() {
        std::vector<Fila> s; auto g = [&](const char* t) { Fila f{.nombre = t}; f.clase = Fila::Dato; f.grupo = true; s.push_back(f); };
        auto x = [&](const char* t, std::function<void()> h) { Fila f{.nombre = t}; f.pulsa = h; s.push_back(f); };
        auto val = [](const char* n, const char* d) { Fila f{.nombre = n}; f.clase = Fila::Valor; f.dice = [d] { return std::string(d); }; f.cambia = [](int) {}; return f; };
        auto gr = [](const char* n) { Fila f{.nombre = n}; f.clase = Fila::Dato; f.grupo = true; return f; };
        auto ac = [](const char* n, const char* sub = "", bool act = false) { Fila f{.nombre = n, .sub = sub}; f.queda = true; f.activa = act; return f; };
        auto in = [](const char* n) { Fila f{.nombre = n}; f.clase = Fila::Interruptor; f.si = [] { return true; }; return f; };
        auto ba = [](const char* n) { Fila f{.nombre = n}; f.clase = Fila::Barra; f.num = [] { return 60; }; f.cambia = [](int) {}; return f; };
        auto da = [](const char* n, const char* d) { Fila f{.nombre = n}; f.clase = Fila::Dato; f.dice = [d] { return std::string(d); }; return f; };
        auto pan = [this](const char* n, std::vector<Fila> r) { return [this, n, r] { ui->abrirPanel(n, r, false, [this] { ajustes(); }); }; };
        Fila tu = ac("Ver el tutorial", "Un recorrido corto por la interfaz"); tu.separa = true; tu.queda = false; tu.pulsa = [this] { ui->tutorial(); };
        g("Menú de inicio");
        Fila caps = ac("Cápsula de información", "Temperatura, espacio libre, RAM y más, arriba al centro"); caps.pulsa = [this] { ajCapsula(); };
        x("Apariencia", pan("Apariencia", {val("Tema", "Oscuro"), in("Animaciones"), gr("Fondo de pantalla"), ac("Imagen de cada juego", "", true), ac("Tu foto"), gr("Tarjetas"), ac("Tarjetas horizontales", "Una tarjeta grande y las demás cuadradas", true), ac("Tarjetas verticales", "Con su carátula, el nombre, el tiempo y el botón abajo"), in("Mostrar el tiempo de juego"), caps}));
        x("Pestañas y juegos", [this] { ajPest(); });
        Fila fech = in("Mostrar la fecha"); fech.si = [this] { return ui->fechaBloqueo; }; fech.pulsa = [this] { ui->fechaBloqueo = !ui->fechaBloqueo; };
        Fila widg = ac("Widgets", "Calendario, música, tus juegos y más"); widg.pulsa = [this] { ajWidgets(); };
        Fila fras = ac("Frase", "Un texto tuyo, bajo el reloj"); if (!ui->frase.empty()) fras.sub = ui->frase; fras.pulsa = [this] { ui->pedirTexto("Frase", "Se ve bajo el reloj del bloqueo. Vacío: sin frase", ui->frase, 35, [this](std::string t) { ui->frase = t; }); };
        x("Pantalla de bloqueo", pan("Pantalla de bloqueo", {in("Usar pantalla de bloqueo"), gr("Al presionar el botón de bloqueo"), ac("Apagar la pantalla", "", true), ac("Bloquear sin apagar", "Otra vez para apagarla"), gr("En la pantalla de bloqueo"), widg, fech, fras, val("Tiempo de bloqueo", "1 min"), in("Desbloquear al tocar"), gr("Fondo"), ac("Luces de noua", "", true), ac("Juego actual"), ac("Pantalla de inicio"), ac("Color del tema"), ac("Tu foto")}));
        x("Botones y accesos", pan("Botones y accesos", {ac("Panel rápido", "Qué opciones lleva y en qué orden"), ac("Botón −", "Abre Homebrew"), in("Luz del botón HOME"), tu}));
        x("Sonido y música", pan("Sonido y música", {gr("Sonido"), ba("Volumen"), in("Sonidos del menú"), ac("Elegir sonidos"), gr("Música de fondo"), in("Música de fondo"), ba("Volumen de la música"), ac("Lista de canciones")}));
        g("Consola");
        x("Internet y Bluetooth", pan("Internet y Bluetooth", {gr("Internet"), in("Wi-Fi"), in("Modo avión"), ac("Elegir red"), gr("Bluetooth"), in("Bluetooth"), ac("Audífonos Bluetooth")}));
        Fila apaga = ac("Apagar"); apaga.roja = true;
        Fila ahorroS = filaAhorro(); ahorroS.sub = "Menos brillo, sin animaciones y se suspende antes";
        x("Pantalla y energía", pan("Pantalla y energía", {gr("Pantalla"), ba("Brillo"), in("Brillo automático"), gr("Energía"), val("Suspender sola", "5 min"), ahorroS, ac("Suspender"), ac("Reiniciar"), apaga}));
        x("Controles", pan("Controles", {ac("Emparejar y ordenar"), ac("Cambiar los botones"), ba("Vibración"), in("Control Pro por cable")}));
        x("Fecha y hora", pan("Fecha y hora", {in("Reloj de 24 horas"), in("Mostrar a.m. y p.m."), in("Poner sola por internet")}));
        { auto u = panelUsuarios(); Fila q{.nombre = "Preguntar quién juega", .sub = "Cada vez que abras algo de la pestaña Juegos"}; q.clase = Fila::Interruptor; q.separa = true; q.si = [this] { return pregunta; }; q.pulsa = [this] { pregunta = !pregunta; }; u.push_back(q); x("Usuarios", pan("Usuarios", u)); }
        x("Pasar del teléfono", [this] { pasar(); });
        g("Sistema");
        x("Actualizaciones", [this] { maqueta(8); }); s.back().azul = camino();
        Fila des = ac("Desactivar nouaNX"); des.roja = des.separa = true;
        x("Acerca de", [this] { acerca(); });
        ui->abrirAjustes(s);
    }
    void maqueta(int n) { std::vector<Fila> r; auto g = [&](const char* t) { Fila f{.nombre = t}; f.clase = Fila::Dato; f.grupo = true; r.push_back(f); }; auto x = [&](const char* t, bool si = false, const char* sub = "") { Fila f{.nombre = t, .sub = sub}; f.queda = true; f.activa = si; r.push_back(f); }; auto val = [&](const char* t, const char* d) { Fila f{.nombre = t}; f.clase = Fila::Valor; f.dice = [d] { return std::string(d); }; r.push_back(f); }; auto in = [&](const char* t) { Fila f{.nombre = t}; f.clase = Fila::Interruptor; f.si = [] { return true; }; r.push_back(f); };
        if (n == 1) { in("Usar pantalla de bloqueo"); g("Al presionar el botón de bloqueo"); x("Apagar la pantalla"); x("Bloquear sin apagar", true, "Otra vez para apagarla"); g("Fondo"); x("Juego actual"); x("Pantalla de inicio"); x("Color del tema"); x("Tu foto", true); x("Cambiar foto"); x("Ver cómo queda"); r.back().separa = true; ui->abrirPanel("Pantalla de bloqueo", r, false, [this] { ajustes(); }); }
        if (n == 2) { g("Carpeta wallpapers de la microSD"); x("Playa", true); r.back().ancha = true; r.back().foto = foto(); int k = 0; for (auto t : {"Montañas", "Nieve"}) { x(t); r.back().ancha = true; r.back().foto = paisaje(j[k++]); } g("Capturas del Álbum"); for (auto t : {"14 dic 2026, 21:07", "12 dic 2026, 18:30"}) { x(t); r.back().ancha = true; r.back().foto = paisaje(j[k++ % 3]); } ui->abrirPanel("Elegir foto", r, false); }
        if (n == 8) { auto da = [&](const char* t, const char* d) { Fila f{.nombre = t}; f.clase = Fila::Dato; f.dice = [d] { return std::string(d); }; r.push_back(f); }; da("Instalada", "1.8.60"); da("Nueva", "v1.8.61"); x("Descargar e instalar", false); r.back().sub = ""; r.back().azul = camino(); Fila o{.nombre = "Descargar desde"}; o.clase = Fila::Valor; o.dice = [] { return std::string("GitHub"); }; o.separa = true; r.push_back(o); Fila g{.nombre = "Novedades"}; g.clase = Fila::Dato; g.grupo = true; g.separa = true; r.push_back(g); std::ifstream in(std::string(RAIZ) + "/../publicar/notas.md"); std::stringstream ss; ss << in.rdbuf(); for (auto& f : noua::filasNotas(ss.str())) r.push_back(f); ui->abrirPanel("Actualizaciones", r, false, [this] { ajustes(); }); }
        if (n == 6 || n == 7) { auto da = [&](const char* t, const char* d) { Fila f{.nombre = t}; f.clase = Fila::Dato; f.dice = [d] { return std::string(d); }; r.push_back(f); }; da("Instalada", "1.8.9"); da("Nueva", "v1.9.0"); if (n == 6) x("Instalar ahora", false, "Solo se reinicia nouaNX"); else x("Reiniciar para instalar", false, "Esta versión necesita reiniciar la consola"); x("Descargar desde", false, "Tu computadora"); r.back().separa = true; ui->abrirPanel("Actualizaciones", r, false); }
        if (n == 4 || n == 5) { static int q[9] = {}, modo = 0; if (modo != n) { modo = n; for (int i = 0; i < 9; ++i) q[i] = n == 4 ? 1 : i % 4; } static std::vector<std::string> pq; pq = {"Vidrio", "Seco", "Wii U"}; if (n == 5) pq.push_back("Wii");
            g("Paquete completo"); for (size_t k = 0; k < pq.size(); ++k) { x(pq[k].c_str(), std::all_of(q, q + 9, [&](int z) { return z == int(k); })); r.back().callada = true; r.back().pulsa = [this, n, k] { for (int& z : q) z = int(k); maqueta(n); }; }
            g("Uno por uno"); int i = 0; for (auto t : {"Moverse", "Cambiar de pestaña", "Elegir", "Confirmar o desbloquear", "Abrir un panel", "Cerrar un panel", "Abrir un juego", "Encender", "Apagar"}) { Fila f{.nombre = t}; f.clase = Fila::Valor; f.callada = true; f.dice = [i] { return pq[q[i]]; }; f.cambia = [this, n, i](int d) { q[i] = (q[i] + d + int(pq.size())) % int(pq.size()); maqueta(n); }; r.push_back(f); ++i; }
            ui->abrirPanel("Sonidos del menú", r, false); }
        if (n == 3) { g("Carpeta wallpapers de la microSD"); Fila f{.nombre = "Vacía: agrega JPG o PNG"}; f.clase = Fila::Dato; r.push_back(f); g("Capturas del Álbum"); x("14 dic 2026, 21:07"); r.back().ancha = true; r.back().foto = paisaje(j[0]); ui->abrirPanel("Elegir foto", r, false); } }
    std::vector<Fila> panelUsuarios() override { std::vector<Fila> r; int i = 0; for (auto n : {"noua", "Vale", "Leo", "Invitado"}) { Fila f{.nombre = n}; Elem e; e.id = 40 + i; f.foto = gen(e, 96, 96, 0); f.activa = i == yo; if (f.activa) f.sub = "Usuario activo"; f.pulsa = [this, i] { yo = i; }; r.push_back(f); ++i; } Fila a{.nombre = "Agregar usuario"}; a.separa = true; r.push_back(a); r.push_back({.nombre = "Administrar perfiles"}); return r; }
    std::string usuario() override { static const char* n[] = {"noua", "Vale", "Leo", "Invitado"}; return n[yo]; }
    void sonido(const char*) override {}
};
// Las pantallas de noua-nx.nro (activador/): se guardan en PNG y en bruto para comprimirlas.
static void pantallaNro(L& l, const std::string& cual, const std::string& a) {
    struct P { const char *t, *s1, *s2; bool dos; };
    static const std::map<std::string, P> ps{{"activado", {"nouaNX está activado", "Reinicia la consola para usarlo como menú de inicio.", "", true}},
        {"ya", {"nouaNX ya estaba activado", "Si todavía ves el menú de Nintendo, reinicia la consola.", "", true}},
        {"falta", {"No se encontró nouaNX", "Faltan archivos en la tarjeta SD.", "Vuelve a copiar la carpeta atmosphere de nouaNX.", false}},
        {"fallo", {"No se pudo activar nouaNX", "La tarjeta SD no dejó cambiar los archivos. No se modificó nada.", "Reinicia la consola y vuelve a intentarlo.", false}},
        {"amano", {"Reinicia la consola a mano", "nouaNX ya quedó activado, pero no se pudo reiniciar sola.", "Mantén presionado el botón de encendido.", false}}};
    const P& p = ps.at(cual);
    auto px = muestra(1280, 720, 0x0b1030, 0x33307a, 0xe0568a, 7); T* f = textura(px.data(), 1280, 720);
    CFStringRef s = cf(RAIZ + "/../herramientas/icono/icono-1024.png"); CFURLRef u = CFURLCreateWithFileSystemPath(nullptr, s, kCFURLPOSIXPathStyle, false); CGImageRef im = CGImageSourceCreateImageAtIndex(CGImageSourceCreateWithURL(u, nullptr), 0, nullptr);
    std::vector<unsigned char> q(384 * 384 * 4); CGContextRef g = CGBitmapContextCreate(q.data(), 384, 384, 8, 384 * 4, CGColorSpaceCreateDeviceRGB(), kCGImageAlphaPremultipliedLast); CGContextSetInterpolationQuality(g, kCGInterpolationHigh); CGContextDrawImage(g, CGRectMake(0, 0, 384, 384), im); T* ic = textura(q.data(), 384, 384);
    glBindFramebuffer(GL_FRAMEBUFFER, l.fb[0]); glViewport(0, 0, 1280, 720);
    l.fondo(f, f, 1, 0, .30f); l.capturar();
    l.cristal({260, 80, 760, 560}, 44, .42f, .02f, 1, 0, 0, {.20f, .24f, .36f, .4f}, {.35f, .20f, .40f, .4f}, 0);
    l.imagen(ic, {544, 122, 192, 192}, 44, 1);
    auto centro = [&](const std::string& t, float cy, Fuente fu, C c) { l.texto(t, (1280 - l.ancho(t, fu)) / 2, cy, fu, c); };
    centro(p.t, 366, F33, {1, 1, 1, 1}); centro(p.s1, 420, F20m, {1, 1, 1, .92f}); centro(p.s2, 452, F20m, {1, 1, 1, .92f});
    auto boton = [&](float cx, const char* k, const std::string& t, bool lleno) { const float w = 11 + 32 + 12 + l.ancho(t, F20) + 24, x = cx - w / 2; const C tinta{.043f, .059f, .086f, 1}, b{1, 1, 1, 1}; l.caja({x, 533, w, 54}, lleno ? b : C{1, 1, 1, .17f}, 27); l.caja({x + 11, 544, 32, 32}, lleno ? tinta : b, 16); l.texto(k, x + 27 - l.ancho(k, F16) / 2, 560, F16, lleno ? b : tinta); l.texto(t, x + 55, 560, F20, lleno ? tinta : b); };
    if (p.dos) { boton(520, "A", "Reiniciar ahora", true); boton(760, "B", "Después", false); } else boton(640, "B", "Salir", true);
    l.foto(a + "/nro-" + cual + ".png");
    std::vector<unsigned char> r(1280 * 720 * 4); glReadPixels(0, 0, 1280, 720, GL_RGBA, GL_UNSIGNED_BYTE, r.data()); std::ofstream o(a + "/" + cual + ".raw", std::ios::binary); for (int y = 719; y >= 0; --y) for (int x = 0; x < 1280; ++x) { char* z = (char*)&r[(y * 1280 + x) * 4]; z[3] = -1; o.write(z, 4); }
}
// La ventana para usarlo en la Mac (ventana.mm): el teclado son los botones y el ratón, el dedo.
bool ventanaAbre(CGLContextObj x);
bool ventanaPaso(GLuint fb, std::function<void(int, bool, bool)> tecla, std::function<void(int, float, float)> dedo); // false: se cerró
static void enVivo(K& k, Ui& ui, L& l, CGLContextObj x, const std::function<void(float)>& cuadro) {
    static const std::map<int, Boton> T{{'a', Boton::A}, {13, Boton::A}, {'b', Boton::B}, {27, Boton::B}, {'x', Boton::X}, {'y', Boton::Y}, {'l', Boton::L}, {'q', Boton::ZL}, {'e', Boton::ZR}, {'+', Boton::Mas}, {'=', Boton::Mas}, {'-', Boton::Menos}, {'h', Boton::Home},
        {0xF702, Boton::Izq}, {0xF703, Boton::Der}, {0xF700, Boton::Arr}, {0xF701, Boton::Aba}};
    if (!ventanaAbre(x)) return;
    bool rMan = false; float rT = 0, dt = 1 / 60.f, dx = 0, dy = 0; bool ded = false;
    auto antes = std::chrono::steady_clock::now();
    auto tecla = [&](int t, bool baja, bool repite) {
        if (t == 'r') { // un toque, el panel rápido; mantenida, Ajustes: como en la consola
            if (baja && !repite) { if (ui.rAbreRapido()) { rMan = true; rT = 0; } else ui.boton(Boton::Rr); }
            else if (!baja && rMan) { rMan = false; ui.boton(Boton::Rr); }
            return;
        }
        if (!baja) return;
        if (t == 'u' && !repite) return ui.bloqueada() ? ui.desbloquear() : ui.bloquear(true);
        const auto i = T.find(t);
        if (i == T.end() || (repite && t < 0xF700)) return;
        if (i->second == Boton::Home) { if (!ui.cerrarTodo()) ui.boton(Boton::Home); } else ui.boton(i->second);
    };
    auto dedo = [&](int q, float a, float b) { dx = a; dy = b; if (q == 0) { ded = true; ui.dedoBaja(a, b); } else if (q == 2) { ded = false; ui.dedoSube(); } };
    while (ventanaPaso(l.fb[0], tecla, dedo)) {
        const auto ya = std::chrono::steady_clock::now();
        dt = std::min(.05f, std::chrono::duration<float>(ya - antes).count()); antes = ya;
        if (ded) ui.dedoMueve(dx, dy, dt);
        if (rMan && (rT += dt) >= .45f) { rMan = false; if (ui.rAbreRapido()) k.ajustes(); }
        cuadro(dt);
    }
}
int main(int c, char** v) {
    if (c < 4) return 1; RAIZ = v[1];
    CGLPixelFormatAttribute at[] = {kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute)kCGLOGLPVersion_GL4_Core, kCGLPFAColorSize, (CGLPixelFormatAttribute)24, (CGLPixelFormatAttribute)0}; CGLPixelFormatObj pf; GLint n; CGLContextObj x; CGLChoosePixelFormat(at, &pf, &n); if (CGLCreateContext(pf, nullptr, &x)) { std::puts("sin GL"); return 1; } CGLSetCurrentContext(x);
    L l; K k; Ui ui(k); k.ui = &ui; std::uint64_t id = 1; int hs = 42;
    for (auto q : {"Marea Alta", "Neón 88", "The Legend of Zelda: Tears of the Kingdom", "Última Órbita", "Bosque Adentro", "Kilómetro Cero", "Costa Verde", "Pico Rojo", "Anillo Azul", "Distrito 9PM", "Niebla", "Ruta Norte", "Faro Sur", "Cobre", "Nueve Lunas", "Valle", "Delta", "Prisma", "Eco", "Trece", "Vela"}) { k.j.push_back({.id = id, .nombre = q, .segundos = std::uint64_t(hs) * 3600}); ++id; hs = hs * 7 % 61; }
    k.j[0].cartucho = k.j[2].cartucho = 2; k.j[1].cartucho = 1;
    for (auto q : {"Sphaira", "RetroArch", "JKSV"}) k.h.push_back({.id = id++, .nombre = q, .sub = "App homebrew", .tipo = Tipo::Homebrew});
    for (auto q : {std::pair{"Álbum", "album"}, {"Ajustes", "ajustes"}, {"Usuarios", "usuarios"}, {"Controles", "controles"}, {"Editor de Mii", "mii"}}) k.s.push_back({.id = id++, .nombre = q.first, .sub = "De la consola", .accion = q.second, .tipo = Tipo::Sistema});
    k.pon();
    std::map<std::string, Boton> B{{"izq", Boton::Izq}, {"der", Boton::Der}, {"arr", Boton::Arr}, {"aba", Boton::Aba}, {"a", Boton::A}, {"b", Boton::B}, {"x", Boton::X}, {"y", Boton::Y}, {"+", Boton::Mas}, {"-", Boton::Menos}, {"l", Boton::L}, {"r", Boton::Rr}, {"zl", Boton::ZL}, {"zr", Boton::ZR}, {"home", Boton::Home}};
    auto cuadro = [&](float dt = 1 / 60.f) { k.paso(); ui.paso(dt); glBindFramebuffer(GL_FRAMEBUFFER, l.fb[0]); glViewport(0, 0, 1280, 720); ui.dibujar(l); };
    float ax = 0, ay = 0; float &mx = ax, &my = ay; k.tem = kTransOscuro; ui.tema(kTransparente, k.prop(), true); std::stringstream g(v[3]); std::string o; while (g >> o) { if (o.rfind("frase:", 0) == 0) { ui.frase = o.substr(6); std::replace(ui.frase.begin(), ui.frase.end(), '_', ' '); continue; } if (o.rfind("clave:", 0) == 0) { k.claveEst = o[6] - '0'; k.claveHay = o.size() > 7; continue; } if (o == "capsula") { k.ajCapsula(); continue; } if (o == "datbloq") { ui.datosBloqueo = !ui.datosBloqueo; continue; } if (o.rfind("dat:", 0) == 0) { k.dat.clear(); for (char z : o.substr(4)) k.dat.push_back(z - '0'); continue; } if (o == "datos") { ui.datosArriba = !ui.datosArriba; continue; } if (o == "sinfecha") { ui.fechaBloqueo = !ui.fechaBloqueo; continue; } if (o.rfind("wid:", 0) == 0) { k.wid.clear(); for (char z : o.substr(4)) k.wid.push_back(z - '0'); continue; } if (o.rfind("foto:", 0) == 0) { cuadro(); l.foto(std::string(v[2]) + "/" + o.substr(5) + ".png"); } else if (o == "ocultos") k.ocultosJ(); else if (o.rfind("pest:", 0) == 0) { std::vector<int> q; for (char z : o.substr(5)) q.push_back(z - '0'); k.orden = q; for (int p = 0; p < 4; ++p) if (std::find(q.begin(), q.end(), p) == q.end()) { k.orden.push_back(p); k.sinP.insert(p); } else k.sinP.erase(p); k.princ = q[0]; k.ponP(true); } else if (o == "col") { k.cols = {{"Para jugar en familia", {1, 2, 3, 4, 5, 6}}, {"Terminados", {7, 8}}, {"Uno solo", {9}}, {"Pendientes", {}}}; k.pon(); } else if (o.rfind("toca:", 0) == 0) { float a, b; std::sscanf(o.c_str(), "toca:%f,%f", &a, &b); cuadro(); ui.tocar(a, b); } else if (B.count(o)) ui.boton(B[o]); else if (std::isdigit(o[0]) || o[0] == '.') { for (int i = 0; i < std::stof(o) * 60; ++i) cuadro(); } else if (o.rfind("tema:", 0) == 0) { k.tem = std::stoi(o.substr(5)); ui.tema(k.tem == kTransOscuro ? kTransparente : k.tem, k.prop()); } else if (o == "nueva") k.nueva = true; else if (o.rfind("idioma:", 0) == 0) noua::idioma::poner(o.substr(7), std::string(v[1]) + "/recursos/idiomas/"); else if (o.rfind("desc:", 0) == 0) k.desc = std::stof(o.substr(5)); else if (o.rfind("bat:", 0) == 0) { k.bat = std::abs(std::stoi(o.substr(4))); k.carg = o[4] == '-'; } else if (o.rfind("hsv:", 0) == 0) { std::sscanf(o.c_str(), "hsv:%d,%d,%d", &k.hsvp[0], &k.hsvp[1], &k.hsvp[2]); ui.tema(k.tem, k.prop()); } else if (o.rfind("baja:", 0) == 0 || o.rfind("mueve:", 0) == 0) {  float a, b; std::sscanf(o.c_str() + o.find(':') + 1, "%f,%f", &a, &b); cuadro(); if (o[0] == 'b') ui.dedoBaja(a, b); else for (int i = 1; i <= 12; ++i) { ui.dedoMueve(ax + (a - ax) * i / 12, ay + (b - ay) * i / 12, 1 / 60.f); cuadro(); } ax = a; ay = b; } else if (o == "copias") { std::printf("copias=%d\n", l.copias); l.copias = 0; } else if (o == "quieto") { for (int i = 0; i < 12; ++i) cuadro(); } else if (o == "sube") ui.dedoSube(); else if (o.rfind("vista:", 0) == 0) ui.vista = static_cast<Bloqueo>(o[6] - '0'); else if (o == "abpanel") { std::vector<Fila> r; Fila s; s.clase = Fila::Interruptor; s.nombre = "Usar pantalla de bloqueo"; s.si = [] { return true; }; r.push_back(s); for (auto [a, b] : {std::pair{"Juego actual", "Su imagen, esmerilada"}, {"Pantalla de inicio", "Tal cual, esmerilada"}, {"Color del tema", "Sin imágenes"}}) { Fila f{.nombre = a, .sub = b}; f.queda = true; f.separa = r.size() == 1; f.activa = r.size() == 2; r.push_back(f); } Fila v{.nombre = "Ver cómo queda"}; v.separa = true; r.push_back(v); ui.abrirPanel("Pantalla de bloqueo", r, false); } else if (o == "manten") { for (int i = 0; i < 40; ++i) { ui.dedoMueve(mx, my, 1 / 60.f); cuadro(); } } else if (o.rfind("nro:", 0) == 0) { pantallaNro(l, o.substr(4), v[2]); } else if (o == "apaga") { ui.preguntar("¿Desactivar nouaNX? La consola se reinicia con el menú de Nintendo. Se cierra The Legend of Zelda: Tears of the Kingdom. Para volver, abre nouaNX desde el menú homebrew.", {{.nombre = "Cancelar"}, {.nombre = "Desactivar y reiniciar", .roja = true}}); } else if (o == "largo") { std::vector<Fila> r; for (int i = 1; i <= 20; ++i) { Fila f{.nombre = "Opción " + std::to_string(i)}; f.pulsa = [&k, i] { k.reg += "opcion" + std::to_string(i) + " "; }; f.queda = true; r.push_back(f); } ui.abrirPanel("Lista larga", r, false); } else if (o == "tuto") ui.tutorial(); else if (o == "tutofijo") ui.tutorial(true); else if (o == "viva") enVivo(k, ui, l, x, cuadro); else if (o == "ajustes") k.ajustes(); else if (o == "vert") ui.ponVerticales(!ui.verticales); else if (o == "mantenR") { for (int i = 0; i < 27; ++i) cuadro(); if (ui.rAbreRapido()) k.ajustes(); } else if (o == "devboton") k.devBoton = true; else if (o == "musica") { k.mOn = true; k.ui->abrirPanel("Panel rápido", k.panelRapido(), false); k.reproductor(); } else if (o == "duerme") { while (!ui.apagar(1 / 60.f)) { cuadro(); } } else if (o == "despierta") { ui.bloquear(); ui.encender(); } else if (o == "teclado") ui.pedirTexto("Cambiar nombre", "Escribe el nombre que verás en el menú", "Marea Añil", 40, [](std::string t) { std::printf("texto=%s\n", t.c_str()); }); else if (o == "tiempo") ui.verTiempo = !ui.verTiempo; else if (o == "bloq") ui.bloquear(); else if (o == "candado") ui.bloquear(true); else if (o == "fondo:foto") ui.fotoInicio = true; else if (o == "fondo:juego") ui.fotoInicio = false; else if (o.rfind("aj:", 0) == 0) k.maqueta(o[3] - '0'); else if (o == "cierra") ui.cerrarTodo(); else if (o == "estado") std::printf("det=%d bri=%d vol=%d bloq=%d panel=%s pag=%d sel=%s abierto=%llu animando=%d [%s]\n", ui.enOpciones(), k.bri, k.vol, ui.bloqueada(), ui.panel().c_str(), int(&ui.visibles() - &ui.pagina(0)), ui.actual() ? ui.actual()->nombre.c_str() : "-", k.ab, ui.animando(), k.reg.c_str()); else std::printf("? %s\n", o.c_str()); }
    if (GLenum e = glGetError()) std::printf("GL error %x\n", e);
}

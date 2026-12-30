// nouaNX: un código QR para un texto corto (una dirección de la red de casa, hasta 53 letras).
// Versiones 2 y 3 en modo de bytes: un solo bloque de corrección, sin lo que solo llevan las grandes.
#pragma once
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace noua {

struct Qr {
    int n = 0;                        // módulos por lado; 0: el texto no cabe
    std::vector<std::uint8_t> m;      // 1: oscuro
    bool en(int x, int y) const { return m[static_cast<std::size_t>(y * n + x)] != 0; }
};

namespace qr {
inline std::uint8_t por(std::uint8_t a, std::uint8_t b) { // en GF(2^8), con el polinomio del QR
    int z = 0;
    for (int i = 7; i >= 0; --i) { z = (z << 1) ^ ((z >> 7) * 0x11D); z ^= ((b >> i) & 1) * a; }
    return static_cast<std::uint8_t>(z);
}
inline std::vector<std::uint8_t> correccion(const std::vector<std::uint8_t>& d, int grado) {
    std::vector<std::uint8_t> g(static_cast<std::size_t>(grado)), r(static_cast<std::size_t>(grado));
    g.back() = 1;
    std::uint8_t raiz = 1;
    for (int i = 0; i < grado; ++i) {
        for (int j = 0; j < grado; ++j) { g[j] = por(g[j], raiz); if (j + 1 < grado) g[j] ^= g[j + 1]; }
        raiz = por(raiz, 2);
    }
    for (const std::uint8_t b : d) {
        const std::uint8_t f = b ^ r.front();
        r.erase(r.begin()); r.push_back(0);
        for (int j = 0; j < grado; ++j) r[j] ^= por(g[j], f);
    }
    return r;
}
inline bool mascara(int k, int x, int y) {
    switch (k) {
        case 0: return (x + y) % 2 == 0;
        case 1: return y % 2 == 0;
        case 2: return x % 3 == 0;
        case 3: return (x + y) % 3 == 0;
        case 4: return (x / 3 + y / 2) % 2 == 0;
        case 5: return x * y % 2 + x * y % 3 == 0;
        case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
        default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}
inline int castigo(const Qr& q) { // qué tan difícil sería de leer
    int p = 0, oscuros = 0;
    const int n = q.n;
    for (int eje = 0; eje < 2; ++eje)
        for (int a = 0; a < n; ++a) {
            int igual = 0;
            unsigned fila = 0;
            for (int b = 0; b < n; ++b) {
                const bool v = eje ? q.en(a, b) : q.en(b, a), antes = b && (eje ? q.en(a, b - 1) : q.en(b - 1, a));
                igual = b && v == antes ? igual + 1 : 1;
                if (igual == 5) p += 3; else if (igual > 5) ++p;
                fila = (fila << 1 | v) & 0x7FF;
                if (b >= 10 && (fila == 0x05D || fila == 0x5D0)) p += 40;
            }
        }
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            oscuros += q.en(x, y);
            if (x + 1 < n && y + 1 < n && q.en(x, y) == q.en(x + 1, y) && q.en(x, y) == q.en(x, y + 1) && q.en(x, y) == q.en(x + 1, y + 1)) p += 3;
        }
    return p + std::abs(oscuros * 20 - n * n * 10) / (n * n) * 10;
}
} // namespace qr

inline Qr hacerQr(const std::string& s) {
    struct V { int v, datos, ecc, nivel; }; // nivel: 0 M, 1 L
    static constexpr V vs[] = {{2, 28, 16, 0}, {3, 44, 26, 0}, {3, 55, 15, 1}};
    const V* v = nullptr;
    for (const V& x : vs) if (!v && static_cast<int>(s.size()) + 2 <= x.datos) v = &x;
    Qr q;
    if (!v) return q;
    std::vector<std::uint8_t> d;
    { // 4 bits de modo, 8 de largo, el texto y ceros
        std::uint8_t resto = 4;
        auto pon = [&](std::uint8_t b) { d.push_back(static_cast<std::uint8_t>(resto << 4 | b >> 4)); resto = b & 15; };
        pon(static_cast<std::uint8_t>(s.size()));
        for (const char c : s) pon(static_cast<std::uint8_t>(c));
        d.push_back(static_cast<std::uint8_t>(resto << 4));
        for (std::uint8_t r = 0xEC; static_cast<int>(d.size()) < v->datos; r ^= 0xEC ^ 0x11) d.push_back(r);
    }
    const auto e = qr::correccion(d, v->ecc);
    d.insert(d.end(), e.begin(), e.end());
    const int n = q.n = 17 + 4 * v->v;
    std::vector<std::uint8_t> fijo(static_cast<std::size_t>(n * n));
    q.m.assign(static_cast<std::size_t>(n * n), 0);
    auto pon = [&](int x, int y, bool o) { if (x < 0 || y < 0 || x >= n || y >= n) return; q.m[static_cast<std::size_t>(y * n + x)] = o; fijo[static_cast<std::size_t>(y * n + x)] = 1; };
    for (int i = 0; i < n; ++i) { pon(6, i, i % 2 == 0); pon(i, 6, i % 2 == 0); }
    for (const auto& [cx, cy] : {std::pair{3, 3}, {n - 4, 3}, {3, n - 4}})
        for (int y = -4; y <= 4; ++y)
            for (int x = -4; x <= 4; ++x) { const int r = std::max(std::abs(x), std::abs(y)); pon(cx + x, cy + y, r != 2 && r != 4); }
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x) pon(n - 7 + x, n - 7 + y, std::max(std::abs(x), std::abs(y)) != 1);
    auto formato = [&](int k) {
        const int dato = v->nivel << 3 | k;
        int r = dato;
        for (int i = 0; i < 10; ++i) r = (r << 1) ^ ((r >> 9) * 0x537);
        const int b = (dato << 10 | r) ^ 0x5412;
        auto bit = [&](int i) { return (b >> i & 1) != 0; };
        for (int i = 0; i <= 5; ++i) pon(8, i, bit(i));
        pon(8, 7, bit(6)); pon(8, 8, bit(7)); pon(7, 8, bit(8));
        for (int i = 9; i < 15; ++i) pon(14 - i, 8, bit(i));
        for (int i = 0; i < 8; ++i) pon(n - 1 - i, 8, bit(i));
        for (int i = 8; i < 15; ++i) pon(8, n - 15 + i, bit(i));
        pon(8, n - 8, true);
    };
    formato(0);
    std::size_t i = 0;
    for (int der = n - 1; der >= 1; der -= 2) { // en zigzag, de abajo a la derecha hacia la izquierda
        if (der == 6) der = 5;
        for (int k = 0; k < n; ++k)
            for (int j = 0; j < 2; ++j) {
                const int x = der - j, y = ((der + 1) & 2) == 0 ? n - 1 - k : k;
                if (fijo[static_cast<std::size_t>(y * n + x)] || i >= d.size() * 8) continue;
                q.m[static_cast<std::size_t>(y * n + x)] = d[i >> 3] >> (7 - (i & 7)) & 1;
                ++i;
            }
    }
    Qr mejor;
    int menos = 1 << 30;
    const Qr base = q;
    const auto ya = fijo;
    for (int k = 0; k < 8; ++k) {
        q = base;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) if (!ya[static_cast<std::size_t>(y * n + x)]) q.m[static_cast<std::size_t>(y * n + x)] ^= qr::mascara(k, x, y);
        formato(k);
        if (const int c = qr::castigo(q); c < menos) { menos = c; mejor = q; }
    }
    return mejor;
}

} // namespace noua

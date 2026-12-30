// nouaNX: sacar un pedazo de una imagen y guardarlo en PNG.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <zlib.h>

namespace noua {

// El pedazo x, y, an, al (de 0 a 1 sobre la imagen) a no más de maxW x maxH, sin estirarlo si trae menos.
inline std::vector<std::uint8_t> pedazo(const std::vector<std::uint8_t>& px, int w, int h, float x, float y, float an, float al, int maxW, int maxH, int& sw, int& sh) {
    an = std::clamp(an, 1.f / w, 1.f); al = std::clamp(al, 1.f / h, 1.f);
    x = std::clamp(x, 0.f, 1 - an) * w; y = std::clamp(y, 0.f, 1 - al) * h;
    an *= w; al *= h;
    const float k = std::min({1.f, an / maxW, al / maxH}); // chica: se queda como viene, con su proporción
    sw = std::max(1, static_cast<int>(std::lround(maxW * k)));
    sh = std::max(1, static_cast<int>(std::lround(maxH * k)));
    std::vector<std::uint8_t> o(static_cast<std::size_t>(sw) * sh * 4);
    const float ex = an / sw, ey = al / sh;
    const int n = std::clamp(static_cast<int>(std::ceil(std::max(ex, ey))), 1, 6); // muestras por lado en cada punto
    for (int j = 0; j < sh; ++j)
        for (int i = 0; i < sw; ++i) {
            float s[4]{};
            for (int b = 0; b < n; ++b)
                for (int a = 0; a < n; ++a) {
                    const float u = std::clamp(x + (i + (a + .5f) / n) * ex - .5f, 0.f, w - 1.f), v = std::clamp(y + (j + (b + .5f) / n) * ey - .5f, 0.f, h - 1.f);
                    const int u0 = static_cast<int>(u), v0 = static_cast<int>(v), u1 = std::min(u0 + 1, w - 1), v1 = std::min(v0 + 1, h - 1);
                    const float fu = u - u0, fv = v - v0;
                    const std::uint8_t *p = &px[(static_cast<std::size_t>(v0) * w + u0) * 4], *q = &px[(static_cast<std::size_t>(v0) * w + u1) * 4],
                                       *r = &px[(static_cast<std::size_t>(v1) * w + u0) * 4], *t = &px[(static_cast<std::size_t>(v1) * w + u1) * 4];
                    for (int c = 0; c < 4; ++c) s[c] += (p[c] * (1 - fu) + q[c] * fu) * (1 - fv) + (r[c] * (1 - fu) + t[c] * fu) * fv;
                }
            for (int c = 0; c < 4; ++c) o[(static_cast<std::size_t>(j) * sw + i) * 4 + c] = static_cast<std::uint8_t>(std::lround(s[c] / (n * n)));
        }
    return o;
}

// Vacío: no se pudo.
inline std::vector<std::uint8_t> aPng(const std::vector<std::uint8_t>& px, int w, int h) {
    bool alfa = false;
    for (std::size_t i = 3; i < px.size() && !alfa; i += 4) alfa = px[i] != 255;
    const int c = alfa ? 4 : 3;
    std::vector<std::uint8_t> crudo, antes(static_cast<std::size_t>(w) * c), fila(antes.size());
    crudo.reserve((antes.size() + 1) * h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) for (int k = 0; k < c; ++k) fila[static_cast<std::size_t>(x) * c + k] = px[(static_cast<std::size_t>(y) * w + x) * 4 + k];
        crudo.push_back(4); // Paeth: el que mejor le va a una foto
        for (std::size_t i = 0; i < fila.size(); ++i) {
            const int a = i >= static_cast<std::size_t>(c) ? fila[i - c] : 0, b = antes[i], d = i >= static_cast<std::size_t>(c) ? antes[i - c] : 0;
            const int p = a + b - d, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - d);
            crudo.push_back(static_cast<std::uint8_t>(fila[i] - (pa <= pb && pa <= pc ? a : pb <= pc ? b : d)));
        }
        antes = fila;
    }
    uLongf n = compressBound(crudo.size());
    std::vector<std::uint8_t> z(n), o{0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    if (compress2(z.data(), &n, crudo.data(), crudo.size(), 5) != Z_OK) return {};
    z.resize(n);
    auto u32 = [&](std::uint32_t v) { for (int s = 24; s >= 0; s -= 8) o.push_back(static_cast<std::uint8_t>(v >> s)); };
    auto parte = [&](const char* t, const std::vector<std::uint8_t>& d) {
        u32(static_cast<std::uint32_t>(d.size()));
        const std::size_t i = o.size();
        o.insert(o.end(), t, t + 4);
        o.insert(o.end(), d.begin(), d.end());
        u32(static_cast<std::uint32_t>(crc32(0, &o[i], static_cast<uInt>(o.size() - i))));
    };
    std::vector<std::uint8_t> ih;
    for (const int v : {w, h}) for (int s = 24; s >= 0; s -= 8) ih.push_back(static_cast<std::uint8_t>(v >> s));
    ih.insert(ih.end(), {8, static_cast<std::uint8_t>(alfa ? 6 : 2), 0, 0, 0});
    parte("IHDR", ih);
    parte("IDAT", z);
    parte("IEND", {});
    return o;
}

} // namespace noua

#pragma once
// La cola de imágenes, en dos partes: lo que está en la microSD (carril 0 y 1) y lo que hay que
// bajar (carriles 2 y 3). Así un servidor lento no detiene las imágenes que ya están guardadas.
// Sin candado propio: quien la usa ya tiene el suyo.
#include <deque>
#include <utility>

namespace noua {
template <class P> struct Cola {
    std::deque<P> cerca, red;
    static constexpr int kRed = 2;

    bool hay(int carril) const { return !(carril >= kRed ? red : cerca).empty(); }
    bool vacia() const { return cerca.empty() && red.empty(); }
    void limpia() { cerca.clear(); red.clear(); }
    void pon(P p, bool primero) {
        auto& c = p.red ? red : cerca;
        if (primero) c.push_front(std::move(p)); else c.push_back(std::move(p));
    }
    // El carril 1 hace primero lo que diga antes().
    template <class F> P saca(int carril, F antes) {
        auto& c = carril >= kRed ? red : cerca;
        auto it = c.begin();
        if (carril == 1)
            for (auto k = c.begin(); k != c.end(); ++k) if (antes(*k)) { it = k; break; }
        P p = std::move(*it);
        c.erase(it);
        return p;
    }
    // Quita los que cumplan sobra(), avisando de cada uno.
    template <class F, class G> void quita(F sobra, G aviso) {
        for (auto* c : {&cerca, &red})
            for (auto it = c->begin(); it != c->end();)
                if (sobra(*it)) { aviso(*it); it = c->erase(it); } else ++it;
    }
};
} // namespace noua

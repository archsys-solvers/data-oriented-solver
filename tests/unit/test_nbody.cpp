// The particle layouts must compute the same physics, including a last AoSoA
// tile that is only partly filled.
#include "dos/solvers/nbody.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace dos;

// Largest difference between two runs, per field, relative to the largest
// magnitude of that field, so that components near zero do not fail spuriously.
template<class A, class B>
double max_scaled_diff(const A& a, const B& b) {
    ParticleState scale{}, diff{};
    for (std::size_t i = 0; i < a.size(); ++i) {
        const ParticleState x = a.state(i), y = b.state(i);
        for (std::size_t k = 0; k < x.size(); ++k) {
            if (!std::isfinite(x[k]) || !std::isfinite(y[k]))
                return std::numeric_limits<double>::infinity();
            scale[k] = std::max({scale[k], std::abs(x[k]), std::abs(y[k])});
            diff[k] = std::max(diff[k], std::abs(x[k] - y[k]));
        }
    }
    double worst = 0;
    for (std::size_t k = 0; k < diff.size(); ++k)
        worst = std::max(worst, scale[k] > 0 ? diff[k] / scale[k] : diff[k]);
    return worst;
}

template<class L>
void simulate(L& s) {
    for (int step = 0; step < 3; ++step) { GravityForce{}(s); SymplecticEuler{}(s, 1e-3); }
    GravityForce{}(s);
}

// Two unit masses at distance 1 on the x axis attract each other with
// a = 1 / (1 + eps^2)^(3/2); the self term has d = 0 and adds nothing.
template<class L>
bool two_body(L& s, void (*place)(L&, std::size_t, double)) {
    place(s, 0, 0.0);
    place(s, 1, 1.0);
    GravityForce{}(s);
    const double expected = 1.0 / std::pow(1.0 + GravityForce{}.softening2, 1.5);
    const ParticleState a = s.state(0), b = s.state(1);
    const bool force_ok = std::abs(a[6] - expected) < 1e-14 && std::abs(b[6] + expected) < 1e-14 &&
           a[7] == 0 && a[8] == 0 && b[7] == 0 && b[8] == 0;
    const double dt = 0.5;
    SymplecticEuler{}(s, dt);
    const auto updated = s.state(0);
    const double velocity = a[3] + expected * dt;
    return force_ok && std::abs(updated[3] - velocity) < 1e-14 &&
           std::abs(updated[0] - (a[0] + velocity * dt)) < 1e-14;
}

int main() {
    if (sizeof(ParticleRecord) != 112 || sizeof(ParticleTile<8>) != 640) return 2;

    ParticlesAoS aos(2);
    ParticlesSoA soa(2, true);
    ParticlesAoSoA<8> aosoa8(2, true);
    ParticlesAoSoA<4> aosoa4(2);
    const bool analytic =
        two_body<ParticlesAoS>(aos, [](ParticlesAoS& s, std::size_t i, double x) {
            ParticleRecord& p = s.data()[i]; p.x = x; p.y = p.z = 0; p.m = 1;
        }) &&
        two_body<ParticlesSoA>(soa, [](ParticlesSoA& s, std::size_t i, double x) {
            s.data(ParticlesSoA::x)[i] = x; s.data(ParticlesSoA::y)[i] = 0;
            s.data(ParticlesSoA::z)[i] = 0; s.data(ParticlesSoA::m)[i] = 1;
        }) &&
        two_body<ParticlesAoSoA<8>>(aosoa8, [](ParticlesAoSoA<8>& s, std::size_t i, double x) {
            auto& t = s.data()[0]; t.x[i] = x; t.y[i] = t.z[i] = 0; t.m[i] = 1;
        }) &&
        two_body<ParticlesAoSoA<4>>(aosoa4, [](ParticlesAoSoA<4>& s, std::size_t i, double x) {
            auto& t = s.data()[0]; t.x[i] = x; t.y[i] = t.z[i] = 0; t.m[i] = 1;
        });
    if (!analytic) return 3;

    for (double invalid : {0.0, -1.0, std::numeric_limits<double>::infinity(),
                           std::numeric_limits<double>::quiet_NaN()}) {
        try {
            (void)GravityForce{invalid};
            return 4;
        } catch (const std::invalid_argument&) {}
    }
    aos.data()[0].ax = std::numeric_limits<double>::quiet_NaN();
    if (std::isfinite(max_scaled_diff(aos, soa))) return 5;

    int failures = 0;
    for (std::size_t n : {1u, 7u, 8u, 9u, 1000u, 1003u}) {
        for (bool split : {false, true}) {
            ParticlesAoS a(n, split);
            ParticlesSoA s(n, split);
            ParticlesAoSoA<8> t(n, split);
            ParticlesAoSoA<4> u(n, split);
            simulate(a); simulate(s); simulate(t); simulate(u);
            const double d_soa = max_scaled_diff(a, s), d_aosoa8 = max_scaled_diff(a, t),
                         d_aosoa4 = max_scaled_diff(a, u);
            const bool ok = d_soa < 1e-9 && d_aosoa8 < 1e-9 && d_aosoa4 < 1e-9;
            std::printf("n=%-5zu split=%d  soa %.2e  aosoa8 %.2e  aosoa4 %.2e  %s\n", n, split ? 1 : 0,
                        d_soa, d_aosoa8, d_aosoa4, ok ? "ok" : "FAIL");
            failures += !ok;
        }
    }
    return failures ? 1 : 0;
}

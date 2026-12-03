#pragma once

#include "dos/core/platform.hpp"
#include "dos/layout/particle_layouts.hpp"
#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace dos {
// m / (|d|^2 + eps^2)^(3/2): the factor of d in the acceleration one particle
// of mass m at distance d gives another.
inline double gravity_factor(double dx, double dy, double dz, double m, double softening2) noexcept {
    const double inv = 1.0 / std::sqrt(dx * dx + dy * dy + dz * dz + softening2);
    return m * inv * inv * inv;
}

// All-pairs gravity with Plummer softening (G = 1): writes a = sum_j m_j d / |d|^3
// for every particle. O(N^2) in particle pairs; it reads x y z m only.
// The reductions vectorize only when the compiler may reassociate them
// (-fassociative-math and the flags it needs, see dos_nbody_math in
// CMakeLists.txt). Without them, as with MSVC, SoA and AoS sum in scalar order
// while AoSoA still vectorizes its explicit per-lane sums.
struct GravityForce {
    explicit GravityForce(double value = 1e-3) : softening2(value) {
        if (!std::isfinite(value) || value <= 0.0)
            throw std::invalid_argument("softening2 must be finite and positive");
    }
    const double softening2;

    void operator()(ParticlesAoS& s) const noexcept {
        ParticleRecord* IZEM_RESTRICT p = s.data();
        const std::size_t n = s.size();
        for (std::size_t i = 0; i < n; ++i) {
            const double xi = p[i].x, yi = p[i].y, zi = p[i].z;
            double ax = 0, ay = 0, az = 0;
            for (std::size_t j = 0; j < n; ++j) {
                const double dx = p[j].x - xi, dy = p[j].y - yi, dz = p[j].z - zi;
                const double f = gravity_factor(dx, dy, dz, p[j].m, softening2);
                ax += dx * f; ay += dy * f; az += dz * f;
            }
            p[i].ax = ax; p[i].ay = ay; p[i].az = az;
        }
    }

    void operator()(ParticlesSoA& s) const noexcept {
        using F = ParticlesSoA;
        const double* IZEM_RESTRICT x = s.data(F::x);
        const double* IZEM_RESTRICT y = s.data(F::y);
        const double* IZEM_RESTRICT z = s.data(F::z);
        const double* IZEM_RESTRICT m = s.data(F::m);
        double* IZEM_RESTRICT oax = s.data(F::ax);
        double* IZEM_RESTRICT oay = s.data(F::ay);
        double* IZEM_RESTRICT oaz = s.data(F::az);
        const std::size_t n = s.size();
        for (std::size_t i = 0; i < n; ++i) {
            const double xi = x[i], yi = y[i], zi = z[i];
            double ax = 0, ay = 0, az = 0;
            for (std::size_t j = 0; j < n; ++j) {
                const double dx = x[j] - xi, dy = y[j] - yi, dz = z[j] - zi;
                const double f = gravity_factor(dx, dy, dz, m[j], softening2);
                ax += dx * f; ay += dy * f; az += dz * f;
            }
            oax[i] = ax; oay[i] = ay; oaz[i] = az;
        }
    }

    // One partial sum per lane, so the loop over l is element-wise; the lanes
    // are summed once per particle i.
    template<std::size_t W>
    void operator()(ParticlesAoSoA<W>& s) const noexcept {
        using Tile = ParticleTile<W>;
        Tile* IZEM_RESTRICT t = s.data();
        const std::size_t n = s.size(), nt = s.tiles();
        for (std::size_t ti = 0; ti < nt; ++ti) {
            for (std::size_t li = 0; li < W && ti * W + li < n; ++li) {
                const double xi = t[ti].x[li], yi = t[ti].y[li], zi = t[ti].z[li];
                double px[W] = {}, py[W] = {}, pz[W] = {};
                for (std::size_t tj = 0; tj < nt; ++tj) {
                    const Tile& b = t[tj];
                    for (std::size_t l = 0; l < W; ++l) {
                        const double dx = b.x[l] - xi, dy = b.y[l] - yi, dz = b.z[l] - zi;
                        const double f = gravity_factor(dx, dy, dz, b.m[l], softening2);
                        px[l] += dx * f; py[l] += dy * f; pz[l] += dz * f;
                    }
                }
                double ax = 0, ay = 0, az = 0;
                for (std::size_t l = 0; l < W; ++l) { ax += px[l]; ay += py[l]; az += pz[l]; }
                t[ti].ax[li] = ax; t[ti].ay[li] = ay; t[ti].az[li] = az;
            }
        }
    }
};

// Semi-implicit Euler step: v += a dt, then x += v dt. O(N) and streaming:
// 9 reads and 6 writes of doubles per particle.
struct SymplecticEuler {
    void operator()(ParticlesAoS& s, double dt) const noexcept {
        ParticleRecord* IZEM_RESTRICT p = s.data();
        const std::size_t n = s.size();
        for (std::size_t i = 0; i < n; ++i) {
            p[i].vx += p[i].ax * dt; p[i].vy += p[i].ay * dt; p[i].vz += p[i].az * dt;
            p[i].x += p[i].vx * dt;  p[i].y += p[i].vy * dt;  p[i].z += p[i].vz * dt;
        }
    }

    void operator()(ParticlesSoA& s, double dt) const noexcept {
        using F = ParticlesSoA;
        step(s.data(F::x), s.data(F::y), s.data(F::z), s.data(F::vx), s.data(F::vy), s.data(F::vz),
             s.data(F::ax), s.data(F::ay), s.data(F::az), s.size(), dt);
    }

    template<std::size_t W>
    void operator()(ParticlesAoSoA<W>& s, double dt) const noexcept {
        ParticleTile<W>* IZEM_RESTRICT t = s.data();
        const std::size_t nt = s.tiles();
        for (std::size_t ti = 0; ti < nt; ++ti)
            for (std::size_t l = 0; l < W; ++l) {
                t[ti].vx[l] += t[ti].ax[l] * dt; t[ti].vy[l] += t[ti].ay[l] * dt;
                t[ti].vz[l] += t[ti].az[l] * dt;
                t[ti].x[l] += t[ti].vx[l] * dt;  t[ti].y[l] += t[ti].vy[l] * dt;
                t[ti].z[l] += t[ti].vz[l] * dt;
            }
    }

private:
    // GCC 13 leaves the loop scalar when the restrict pointers are locals
    // initialized from the layout ("no vectype for stmt"); as parameters, it
    // vectorizes it.
    static void step(double* IZEM_RESTRICT x, double* IZEM_RESTRICT y, double* IZEM_RESTRICT z,
                     double* IZEM_RESTRICT vx, double* IZEM_RESTRICT vy, double* IZEM_RESTRICT vz,
                     const double* IZEM_RESTRICT ax, const double* IZEM_RESTRICT ay,
                     const double* IZEM_RESTRICT az, std::size_t n, double dt) noexcept {
        for (std::size_t i = 0; i < n; ++i) {
            vx[i] += ax[i] * dt; vy[i] += ay[i] * dt; vz[i] += az[i] * dt;
            x[i] += vx[i] * dt;  y[i] += vy[i] * dt;  z[i] += vz[i] * dt;
        }
    }
};
} // namespace dos

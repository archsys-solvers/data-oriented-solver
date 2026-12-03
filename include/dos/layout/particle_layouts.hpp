#pragma once

#include "dos/core/memory_pool.hpp"
#include "dos/core/platform.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace dos {
// One particle holds 14 doubles (112 B), the size of AoSCell, so the n-body
// layouts can be compared with the grid layouts:
//   gravity reads      x y z m                      (32 B)
//   integration uses   x y z vx vy vz ax ay az     (9 reads, 6 writes, 120 B)
//   cold, never read   id charge radius tag        (32 B)
inline constexpr std::size_t particle_tile_width = 8; // 8 doubles fill one 64 B line

struct ParticleInit {
    double x, y, z, vx, vy, vz, m;
};

// Deterministic initial state, identical for every layout: positions in
// [-1, 1)^3, small velocities and masses in [0.5, 1.5), from splitmix64.
inline ParticleInit initial_particle(std::size_t i) noexcept {
    auto mix = [](std::uint64_t z) {
        z += 0x9E3779B97F4A7C15ull;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    };
    auto uniform = [&](std::uint64_t k) {
        return static_cast<double>(mix(static_cast<std::uint64_t>(i) * 8 + k) >> 11) *
               (1.0 / 9007199254740992.0);
    };
    return {uniform(0) * 2 - 1,          uniform(1) * 2 - 1,          uniform(2) * 2 - 1,
            (uniform(3) - 0.5) * 0.1,    (uniform(4) - 0.5) * 0.1,    (uniform(5) - 0.5) * 0.1,
            0.5 + uniform(6)};
}

// x y z vx vy vz ax ay az of one particle, for comparisons between layouts.
using ParticleState = std::array<double, 9>;

struct ParticleRecord {
    double x, y, z, vx, vy, vz, m, ax, ay, az;
    double cold[4];
};
static_assert(sizeof(ParticleRecord) == 112);

// Array of structures. The cold fields always travel with the hot ones.
class ParticlesAoS {
public:
    static constexpr const char* name = "aos";
    // split is accepted so that the three layouts share a constructor; the
    // cold fields of AoS live inside the record and cannot be left out.
    explicit ParticlesAoS(std::size_t n, bool /*split*/ = false) : p_(n) {
        for (std::size_t i = 0; i < n; ++i) {
            const ParticleInit s = initial_particle(i);
            p_[i] = {s.x, s.y, s.z, s.vx, s.vy, s.vz, s.m, 0, 0, 0, {static_cast<double>(i), 0, 0, 0}};
        }
    }
    std::size_t size() const noexcept { return p_.size(); }
    std::size_t memory_bytes() const noexcept { return size() * sizeof(ParticleRecord); }
    ParticleRecord* data() noexcept { return p_.data(); }
    const ParticleRecord* data() const noexcept { return p_.data(); }
    ParticleState state(std::size_t i) const noexcept {
        const ParticleRecord& q = p_[i];
        return {q.x, q.y, q.z, q.vx, q.vy, q.vz, q.ax, q.ay, q.az};
    }

private:
    std::vector<ParticleRecord, AlignedAllocator<ParticleRecord>> p_;
};

// Structure of arrays, one aligned array per field. With split, the four cold
// fields are not allocated (hot/cold split).
class ParticlesSoA {
public:
    static constexpr const char* name = "soa";
    enum Field : std::size_t { x, y, z, vx, vy, vz, m, ax, ay, az, hot_fields };
    static constexpr std::size_t cold_fields = 4;

    explicit ParticlesSoA(std::size_t n, bool split = false) : n_(n), cold_allocated_(!split) {
        for (auto& f : hot_) f.resize(n);
        if (!split)
            for (auto& f : cold_) f.resize(n);
        for (std::size_t i = 0; i < n; ++i) {
            const ParticleInit s = initial_particle(i);
            hot_[x][i] = s.x;   hot_[y][i] = s.y;   hot_[z][i] = s.z;
            hot_[vx][i] = s.vx; hot_[vy][i] = s.vy; hot_[vz][i] = s.vz;
            hot_[m][i] = s.m;
            if (!split) cold_[0][i] = static_cast<double>(i);
        }
    }
    std::size_t size() const noexcept { return n_; }
    std::size_t memory_bytes() const noexcept {
        return n_ * sizeof(double) * (hot_fields + (cold_allocated_ ? cold_fields : 0));
    }
    double* data(Field f) noexcept { return hot_[f].data(); }
    const double* data(Field f) const noexcept { return hot_[f].data(); }
    ParticleState state(std::size_t i) const noexcept {
        return {hot_[x][i],  hot_[y][i],  hot_[z][i],  hot_[vx][i], hot_[vy][i],
                hot_[vz][i], hot_[ax][i], hot_[ay][i], hot_[az][i]};
    }

private:
    std::size_t n_;
    bool cold_allocated_;
    AlignedBuffer hot_[hot_fields];
    AlignedBuffer cold_[cold_fields];
};

// Tiles of W particles; inside a tile each field is an array of W doubles.
// Unused lanes of the last tile have m = 0 and add nothing to the forces.
// The cold fields live in separate tiles, so a hot tile stays 10 * W doubles
// (640 B for W = 8); with split they are not allocated.
template<std::size_t W = particle_tile_width>
struct alignas(tile_alignment) ParticleTile {
    static_assert(W > 0);
    double x[W], y[W], z[W], vx[W], vy[W], vz[W], m[W], ax[W], ay[W], az[W];
};

template<std::size_t W = particle_tile_width>
struct alignas(tile_alignment) ParticleColdTile {
    double cold[4][W];
};

template<std::size_t W = particle_tile_width>
class ParticlesAoSoA {
public:
    static constexpr const char* name = "aosoa";
    static constexpr std::size_t width = W;
    using Tile = ParticleTile<W>;

    explicit ParticlesAoSoA(std::size_t n, bool split = false)
        : n_(n), hot_(n / W + (n % W != 0)), cold_(split ? 0 : hot_.size()) {
        for (std::size_t i = 0; i < n; ++i) {
            const ParticleInit s = initial_particle(i);
            Tile& t = hot_[i / W];
            const std::size_t l = i % W;
            t.x[l] = s.x;   t.y[l] = s.y;   t.z[l] = s.z;
            t.vx[l] = s.vx; t.vy[l] = s.vy; t.vz[l] = s.vz;
            t.m[l] = s.m;
            if (!split) cold_[i / W].cold[0][l] = static_cast<double>(i);
        }
    }
    std::size_t size() const noexcept { return n_; }
    std::size_t tiles() const noexcept { return hot_.size(); }
    std::size_t memory_bytes() const noexcept {
        return hot_.size() * sizeof(Tile) + cold_.size() * sizeof(ParticleColdTile<W>);
    }
    Tile* data() noexcept { return hot_.data(); }
    const Tile* data() const noexcept { return hot_.data(); }
    ParticleState state(std::size_t i) const noexcept {
        const Tile& t = hot_[i / W];
        const std::size_t l = i % W;
        return {t.x[l], t.y[l], t.z[l], t.vx[l], t.vy[l], t.vz[l], t.ax[l], t.ay[l], t.az[l]};
    }

private:
    std::size_t n_;
    std::vector<Tile, AlignedAllocator<Tile>> hot_;
    std::vector<ParticleColdTile<W>, AlignedAllocator<ParticleColdTile<W>>> cold_;
};
} // namespace dos

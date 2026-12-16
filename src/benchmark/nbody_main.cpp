// One n-body measurement per process, so perf, cachegrind or an LD_PRELOAD
// heap tracer can wrap it without seeing the other layouts:
//   nbody_benchmark --layout aos|soa|aosoa --kernel force|integrate --n N
//                   [--reps R] [--split] [--header]
// Prints one CSV row on stdout.
#include "dos/solvers/nbody.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;

template<class L>
int run(bool force, std::size_t n, int reps, bool split) {
    L s(n, split);
    auto step = [&] {
        if (force) dos::GravityForce{}(s);
        else dos::SymplecticEuler{}(s, 1e-3);
    };
    step(); // warm-up: first touch of the pages, caches
    std::vector<double> t(static_cast<std::size_t>(reps));
    for (auto& seconds : t) {
        const auto start = Clock::now();
        step();
        seconds = std::chrono::duration<double>(Clock::now() - start).count();
    }
    std::sort(t.begin(), t.end());
    const double best = t.front();
    if (best <= 0.0) {
        std::fputs("Sample below clock resolution. Increase --n.\n", stderr);
        return 1;
    }
    const auto middle = t.size() / 2;
    const double median = (t[(t.size() - 1) / 2] + t[middle]) * 0.5;

    // Work and bytes per call. "useful" counts the bytes the kernel needs;
    // "layout" models full-record traffic for AoS (one 112 B
    // record for AoS, 224 B for integrate with its read-modify-write).
    const double N = static_cast<double>(n);
    const bool aos = std::string_view(L::name) == "aos";
    const double work = force ? N * N : N;
    const double useful = force ? N * N * 32.0 : N * 120.0;
    const double layout = force ? N * N * (aos ? 112.0 : 32.0) : N * (aos ? 224.0 : 120.0);

    double checksum = 0; // keeps the result alive and lets runs be compared
    for (std::size_t i = 0; i < n; ++i) {
        const auto st = s.state(i);
        checksum += force ? std::abs(st[6]) + std::abs(st[7]) + std::abs(st[8]) : st[0] + st[1] + st[2];
    }
    std::printf("%s,%s,%zu,%d,%d,%.6e,%.6e,%.4f,%.4f,%.4f,%zu,%.12e\n", L::name,
                force ? "force" : "integrate", n, reps, (!aos && split) ? 1 : 0, best, median,
                work / best * 1e-9, useful / best * 1e-9, layout / best * 1e-9,
                s.memory_bytes(), checksum);
    return 0;
}

// Whole decimal number with nothing after it, or false.
template<class T>
bool parse(std::string_view text, T& value) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc() && end == text.data() + text.size();
}

int usage(const char* message) {
    std::fprintf(stderr, "%s\nnbody_benchmark --layout aos|soa|aosoa --kernel force|integrate --n N"
                         " [--reps R] [--split] [--header]\n", message);
    return 2;
}
} // namespace

int main(int argc, char** argv) {
    std::string layout = "aos", kernel = "force";
    std::size_t n = 4096;
    int reps = 5;
    bool split = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        const bool has_value = i + 1 < argc;
        if (arg == "--help") {
            std::puts("nbody_benchmark --layout aos|soa|aosoa --kernel force|integrate --n N"
                      " [--reps R] [--split] [--header]");
            return 0;
        }
        if (arg == "--header") {
            std::puts("layout,kernel,n,reps,split,best_s,median_s,g_work_per_s,useful_gb_s,"
                      "modeled_layout_gb_s,resident_bytes,checksum");
            return 0;
        }
        if (arg == "--split") split = true;
        else if (arg == "--layout" && has_value) layout = argv[++i];
        else if (arg == "--kernel" && has_value) kernel = argv[++i];
        else if (arg == "--n" && has_value) { if (!parse(argv[++i], n)) return usage("--n needs a whole number"); }
        else if (arg == "--reps" && has_value) { if (!parse(argv[++i], reps)) return usage("--reps needs a whole number"); }
        else return usage("Invalid argument");
    }
    if (kernel != "force" && kernel != "integrate") return usage("Unknown kernel");
    if (n == 0 || reps < 1) return usage("--n and --reps must be positive");
    const bool force = kernel == "force";
    if (layout == "aos") return run<dos::ParticlesAoS>(force, n, reps, split);
    else if (layout == "soa") return run<dos::ParticlesSoA>(force, n, reps, split);
    else if (layout == "aosoa") return run<dos::ParticlesAoSoA<>>(force, n, reps, split);
    return usage("Unknown layout");
}

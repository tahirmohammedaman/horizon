#include "simd.h"

#include <algorithm>
#include <atomic>

#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#define HORIZON_X86 1
#endif

namespace horizon::nnue {

namespace {

// ---------------------------------------------------------------------------
// Scalar -- the reference
// ---------------------------------------------------------------------------
void update_scalar(std::int16_t* out, const std::int16_t* in, const std::int16_t* const* adds,
                   int nAdd, const std::int16_t* const* subs, int nSub) {
    for (int i = 0; i < HIDDEN; ++i) {
        int v = in[i];
        for (int k = 0; k < nAdd; ++k) v += adds[k][i];
        for (int k = 0; k < nSub; ++k) v -= subs[k][i];
        // Modular since C++20, which is what `add_epi16` does.
        out[i] = std::int16_t(v);
    }
}

std::int32_t screlu_dot_scalar(const std::int16_t* acc, const std::int16_t* w) {
    std::uint32_t sum = 0;  // unsigned, so wrap-around is defined
    for (int i = 0; i < HIDDEN; ++i) {
        const int v = std::clamp<int>(acc[i], 0, QA);
        const std::int16_t p = std::int16_t(v * w[i]);  // mullo_epi16
        sum += std::uint32_t(std::int32_t(p) * v);
    }
    return std::int32_t(sum);
}

#ifdef HORIZON_X86

// ---------------------------------------------------------------------------
// AVX2 -- 16 lanes
// ---------------------------------------------------------------------------
__attribute__((target("avx2"))) void update_avx2(std::int16_t* out, const std::int16_t* in,
                                                 const std::int16_t* const* adds, int nAdd,
                                                 const std::int16_t* const* subs, int nSub) {
    for (int i = 0; i < HIDDEN; i += 16) {
        __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(in + i));
        for (int k = 0; k < nAdd; ++k)
            v = _mm256_add_epi16(
                v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(adds[k] + i)));
        for (int k = 0; k < nSub; ++k)
            v = _mm256_sub_epi16(
                v, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(subs[k] + i)));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(out + i), v);
    }
}

__attribute__((target("avx2"))) std::int32_t screlu_dot_avx2(const std::int16_t* acc,
                                                             const std::int16_t* w) {
    const __m256i zero = _mm256_setzero_si256();
    const __m256i qa = _mm256_set1_epi16(QA);
    __m256i sum = _mm256_setzero_si256();

    for (int i = 0; i < HIDDEN; i += 16) {
        __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(acc + i));
        v = _mm256_min_epi16(_mm256_max_epi16(v, zero), qa);
        const __m256i wi = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(w + i));
        const __m256i p = _mm256_mullo_epi16(v, wi);
        sum = _mm256_add_epi32(sum, _mm256_madd_epi16(p, v));
    }

    __m128i s = _mm_add_epi32(_mm256_castsi256_si128(sum), _mm256_extracti128_si256(sum, 1));
    s = _mm_add_epi32(s, _mm_shuffle_epi32(s, 0x4E));
    s = _mm_add_epi32(s, _mm_shuffle_epi32(s, 0xB1));
    return _mm_cvtsi128_si32(s);
}

// ---------------------------------------------------------------------------
// AVX-512 (F + BW) -- 32 lanes
//
// Not exercisable on the i7-1360P the engine is developed on, which has no
// AVX-512. The Zen 4 training machine has it, and the parity test must be
// run there before a strength measurement taken on that machine is trusted.
// ---------------------------------------------------------------------------
__attribute__((target("avx512f,avx512bw"))) void update_avx512(
    std::int16_t* out, const std::int16_t* in, const std::int16_t* const* adds, int nAdd,
    const std::int16_t* const* subs, int nSub) {
    for (int i = 0; i < HIDDEN; i += 32) {
        __m512i v = _mm512_loadu_si512(in + i);
        for (int k = 0; k < nAdd; ++k) v = _mm512_add_epi16(v, _mm512_loadu_si512(adds[k] + i));
        for (int k = 0; k < nSub; ++k) v = _mm512_sub_epi16(v, _mm512_loadu_si512(subs[k] + i));
        _mm512_storeu_si512(out + i, v);
    }
}

__attribute__((target("avx512f,avx512bw"))) std::int32_t screlu_dot_avx512(
    const std::int16_t* acc, const std::int16_t* w) {
    const __m512i zero = _mm512_setzero_si512();
    const __m512i qa = _mm512_set1_epi16(QA);
    __m512i sum = _mm512_setzero_si512();

    for (int i = 0; i < HIDDEN; i += 32) {
        __m512i v = _mm512_loadu_si512(acc + i);
        v = _mm512_min_epi16(_mm512_max_epi16(v, zero), qa);
        const __m512i p = _mm512_mullo_epi16(v, _mm512_loadu_si512(w + i));
        sum = _mm512_add_epi32(sum, _mm512_madd_epi16(p, v));
    }

    return _mm512_reduce_add_epi32(sum);
}

#endif  // HORIZON_X86

static_assert(HIDDEN % 32 == 0, "the vector paths assume whole registers");

constexpr Kernels Scalar{update_scalar, screlu_dot_scalar};
#ifdef HORIZON_X86
constexpr Kernels Avx2{update_avx2, screlu_dot_avx2};
constexpr Kernels Avx512{update_avx512, screlu_dot_avx512};
#endif

const Kernels* table(Simd s) {
    switch (s) {
#ifdef HORIZON_X86
        case Simd::Avx512:
            return &Avx512;
        case Simd::Avx2:
            return &Avx2;
#endif
        default:
            return &Scalar;
    }
}

std::atomic<Simd>& active() {
    static std::atomic<Simd> path{best_supported()};
    return path;
}

}  // namespace

const char* name(Simd s) {
    switch (s) {
        case Simd::Avx512:
            return "avx512";
        case Simd::Avx2:
            return "avx2";
        default:
            return "scalar";
    }
}

bool supported(Simd s) {
#ifdef HORIZON_X86
    switch (s) {
        case Simd::Avx512:
            return __builtin_cpu_supports("avx512f") && __builtin_cpu_supports("avx512bw");
        case Simd::Avx2:
            return __builtin_cpu_supports("avx2");
        default:
            return true;
    }
#else
    return s == Simd::Scalar;
#endif
}

std::vector<Simd> supported_paths() {
    std::vector<Simd> out;
    for (Simd s : {Simd::Scalar, Simd::Avx2, Simd::Avx512})
        if (supported(s)) out.push_back(s);
    return out;
}

Simd best_supported() {
    for (Simd s : {Simd::Avx512, Simd::Avx2})
        if (supported(s)) return s;
    return Simd::Scalar;
}

void set_simd(Simd s) { active().store(supported(s) ? s : Simd::Scalar); }

Simd active_simd() { return active().load(); }

const Kernels& kernels() { return *table(active_simd()); }

}  // namespace horizon::nnue

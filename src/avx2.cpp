#include "bellfoundry/bell.hpp"

#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>

namespace bellfoundry {

// Four independent chains of four oscillators hide the latency of the
// recurrence. Keep a block's state in registers; only the output reduction
// changes addition order. No -march=native requirement on the rest of the app.
__attribute__((target("avx2")))
void Bell::advanceAVX2(const std::uint16_t* indices, std::size_t count,
                       float* out, std::size_t frames) noexcept {
    while (count >= 16) {
        alignas(32) double a[16], b[16], y[16], z[16];
        for (unsigned k = 0; k < 16; ++k) {
            const auto& r = modes_[indices[k]];
            a[k] = r.a;
            b[k] = r.b;
            y[k] = r.y1;
            z[k] = r.y2;
        }
        __m256d Y[4], Z[4], A[4], B[4];
        for (unsigned k = 0; k < 4; ++k) {
            Y[k] = _mm256_load_pd(y + 4*k);
            Z[k] = _mm256_load_pd(z + 4*k);
            A[k] = _mm256_load_pd(a + 4*k);
            B[k] = _mm256_load_pd(b + 4*k);
        }
        for (std::size_t j = 0; j < frames; ++j) {
            for (unsigned k = 0; k < 4; ++k) {
                const auto next = _mm256_sub_pd(_mm256_mul_pd(A[k], Y[k]), _mm256_mul_pd(B[k], Z[k]));
                Z[k] = Y[k];
                Y[k] = next;
            }
            const auto s = _mm256_add_pd(_mm256_add_pd(Y[0], Y[1]), _mm256_add_pd(Y[2], Y[3]));
            const auto h = _mm_add_pd(_mm256_castpd256_pd128(s), _mm256_extractf128_pd(s, 1));
            out[j] += static_cast<float>(_mm_cvtsd_f64(_mm_add_sd(h, _mm_unpackhi_pd(h, h))));
        }
        for (unsigned k = 0; k < 4; ++k) {
            _mm256_store_pd(y + 4*k, Y[k]);
            _mm256_store_pd(z + 4*k, Z[k]);
        }
        for (unsigned k = 0; k < 16; ++k) {
            auto& r = modes_[indices[k]];
            r.y1 = y[k];
            r.y2 = z[k];
        }
        indices += 16;
        count -= 16;
    }
    for (std::size_t k = 0; k < count; ++k) {
        auto& r = modes_[indices[k]];
        double y = r.y1, z = r.y2;
        for (std::size_t j = 0; j < frames; ++j) {
            const double next = r.a * y - r.b * z;
            z = y;
            y = next;
            out[j] += static_cast<float>(y);
        }
        r.y1 = y;
        r.y2 = z;
    }
}
} // namespace bellfoundry
#endif

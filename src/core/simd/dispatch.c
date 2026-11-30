#include <stdlib.h>
#include <string.h>

#include "scan_impl.h"
#include "vibetype/simd.h"

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <intrin.h>
#include <immintrin.h>
#define VT_X86_MSVC 1
#elif (defined(__GNUC__) || defined(__clang__)) && \
    (defined(__x86_64__) || defined(__i386__))
#define VT_X86_GNU 1
#endif

static const char *const k_names[VT_SIMD_COUNT] = {"scalar", "sse4.1", "avx2",
                                                   "neon"};

static int cpu_has(vt_simd_level level) {
  switch (level) {
    case VT_SIMD_SCALAR:
      return 1;
#if defined(VT_X86_GNU)
    case VT_SIMD_SSE41:
      __builtin_cpu_init();
      return __builtin_cpu_supports("sse4.1") != 0;
    case VT_SIMD_AVX2:
      __builtin_cpu_init();
      return __builtin_cpu_supports("avx2") != 0;
#elif defined(VT_X86_MSVC)
    case VT_SIMD_SSE41: {
      int info[4];
      __cpuid(info, 1);
      return (info[2] & (1 << 19)) != 0;
    }
    case VT_SIMD_AVX2: {
      int info[4];
      __cpuid(info, 0);
      if (info[0] < 7) return 0;
      __cpuid(info, 1);
      /* OSXSAVE and AVX, and the OS saves YMM state. */
      if ((info[2] & (1 << 27)) == 0 || (info[2] & (1 << 28)) == 0) return 0;
      if ((_xgetbv(0) & 6) != 6) return 0;
      __cpuidex(info, 7, 0);
      return (info[1] & (1 << 5)) != 0;
    }
#endif
#if defined(VT_HAVE_NEON)
    case VT_SIMD_NEON:
      return 1; /* baseline on AArch64 */
#endif
    default:
      return 0;
  }
}

static vt_scan_fn fn_for(vt_simd_level level) {
  switch (level) {
#if defined(VT_HAVE_SSE41)
    case VT_SIMD_SSE41: return vt_scan_sse41;
#endif
#if defined(VT_HAVE_AVX2)
    case VT_SIMD_AVX2: return vt_scan_avx2;
#endif
#if defined(VT_HAVE_NEON)
    case VT_SIMD_NEON: return vt_scan_neon;
#endif
    case VT_SIMD_SCALAR: return vt_chord_index_scan_scalar;
    default: return NULL;
  }
}

static int g_ready = 0;
static vt_simd_level g_level = VT_SIMD_SCALAR;
static vt_scan_fn g_fn = vt_chord_index_scan_scalar;

int vt_simd_available(vt_simd_level level) {
  if ((unsigned)level >= VT_SIMD_COUNT) return 0;
  return fn_for(level) != NULL && cpu_has(level);
}

const char *vt_simd_name(vt_simd_level level) {
  if ((unsigned)level >= VT_SIMD_COUNT) return "unknown";
  return k_names[level];
}

static void init_once(void) {
  static const vt_simd_level prefer[] = {VT_SIMD_AVX2, VT_SIMD_NEON,
                                         VT_SIMD_SSE41, VT_SIMD_SCALAR};
  const char *env;
  size_t i;
  if (g_ready) return;
  g_ready = 1;
  env = getenv("VIBETYPE_SIMD");
  if (env) {
    for (i = 0; i < VT_SIMD_COUNT; i++) {
      if (strcmp(env, k_names[i]) == 0 && vt_simd_available((vt_simd_level)i)) {
        g_level = (vt_simd_level)i;
        g_fn = fn_for(g_level);
        return;
      }
    }
  }
  for (i = 0; i < sizeof(prefer) / sizeof(prefer[0]); i++) {
    if (vt_simd_available(prefer[i])) {
      g_level = prefer[i];
      g_fn = fn_for(g_level);
      return;
    }
  }
}

vt_simd_level vt_simd_active(void) {
  init_once();
  return g_level;
}

int vt_simd_select(vt_simd_level level) {
  init_once();
  if (!vt_simd_available(level)) return -1;
  g_level = level;
  g_fn = fn_for(level);
  return 0;
}

void vt_chord_index_scan_level(vt_simd_level level, const vt_chord_index *ix,
                               const vt_keyset *query, vt_scan_result *out) {
  vt_scan_fn f = fn_for(level);
  if (!f) f = vt_chord_index_scan_scalar;
  f(ix, query, out);
}

void vt_chord_index_scan(const vt_chord_index *ix, const vt_keyset *query,
                         vt_scan_result *out) {
  if (!g_ready) init_once();
  g_fn(ix, query, out);
}

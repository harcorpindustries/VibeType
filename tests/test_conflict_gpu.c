/* The compute shader must agree exactly with the CPU reference. */
#include <stdlib.h>

#include "conflict_gpu.h"
#include "gpu.h"
#include "vibetype/conflict.h"
#include "vibetype/keys.h"
#include "vt_test.h"

int main(void) {
  const char *req = getenv("VT_UI_REQUIRED");
  vt_gpu gpu;
  vt_corpus c;
  char err[512];
  enum { N = 600 };
  uint64_t *masks = (uint64_t *)calloc(N, sizeof(uint64_t));
  vt_conflict *cpu = (vt_conflict *)calloc(N, sizeof(vt_conflict));
  vt_conflict *gpuo = (vt_conflict *)calloc(N, sizeof(vt_conflict));
  unsigned rng = 12345u, i, hits = 0;

  if (!masks || !cpu || !gpuo) return 1;
  if (vt_gpu_init(&gpu, NULL, 0, err, sizeof(err)) != 0) {
    fprintf(stderr, "skipping: %s\n", err);
    return (req && *req) ? 1 : 77;
  }
  printf("adapter: %s\n", gpu.adapter_name);
  VT_CHECK_EQ_INT(vt_corpus_builtin(&c), 0);

  /* Random 2-4 letter chords, biased to common letters so many hit. */
  for (i = 0; i < N; i++) {
    static const char common[] = "etaoinshrdlucmfwypgb";
    unsigned k = 2 + (rng >> 16) % 3, j;
    for (j = 0; j < k; j++) {
      rng = rng * 1103515245u + 12345u;
      masks[i] |= (uint64_t)1 << (VT_KEY_A + (common[(rng >> 16) % 20] - 'a'));
    }
    rng = rng * 1103515245u + 12345u;
  }
  masks[N - 1] = 0; /* not typeable */

  vt_conflict_cpu(&c, masks, N, cpu);
  VT_CHECK_EQ_INT(vt_conflict_gpu(&gpu, &c, masks, N, gpuo), 0);
  for (i = 0; i < N; i++) {
    if (cpu[i].score != gpuo[i].score || cpu[i].example != gpuo[i].example) {
      fprintf(stderr, "mismatch at %u: cpu %u/%d gpu %u/%d\n", i, cpu[i].score, cpu[i].example,
              gpuo[i].score, gpuo[i].example);
      VT_CHECK(0);
      break;
    }
    if (cpu[i].score) hits++;
  }
  printf("%u of %u chords conflict with common words\n", hits, (unsigned)N);
  VT_CHECK(hits > 50);
  VT_CHECK(gpu.error[0] == '\0');

  vt_corpus_free(&c);
  vt_gpu_shutdown(&gpu);
  free(masks);
  free(cpu);
  free(gpuo);
  VT_TEST_MAIN_END();
}

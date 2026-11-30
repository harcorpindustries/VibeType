#include <stdlib.h>

#include "vibetype/conflict.h"
#include "vibetype/packs.h"
#include "vt_test.h"

int main(void) {
  const vt_pack *p;
  vt_corpus corpus;
  vt_dict d;
  char err[256], desc[128];
  int n_packs = 0;
  size_t i, from_pack = 0;
  const char *user =
      "[settings]\npacks = [\"english-core\", \"python\"]\n"
      "[[chord]]\nkeys = \"t+h+;\"\noutput = \"THE\"\n";

  VT_CHECK_EQ_INT(vt_corpus_builtin(&corpus), 0);
  for (p = vt_builtin_packs; p->name; p++, n_packs++) {
    vt_dict pd;
    uint64_t *masks;
    vt_conflict *out;
    vt_dict_init(&pd);
    if (vt_dict_load_string(&pd, p->text, p->len, err, sizeof(err)) != 0) {
      fprintf(stderr, "pack %s: %s\n", p->name, err);
      VT_CHECK(0);
      continue;
    }
    VT_CHECK(pd.n_entries >= 8);
    VT_CHECK(vt_pack_description(p, desc, sizeof(desc))[0] != '\0');
    /* Every pack chord must be safe to keep on while typing normally. */
    masks = (uint64_t *)calloc(pd.n_entries, sizeof(uint64_t));
    out = (vt_conflict *)calloc(pd.n_entries, sizeof(vt_conflict));
    for (i = 0; i < pd.n_entries; i++) masks[i] = vt_chord_mask64(&pd.entries[i].keys);
    vt_conflict_cpu(&corpus, masks, (uint32_t)pd.n_entries, out);
    for (i = 0; i < pd.n_entries; i++) {
      if (out[i].score != 0) {
        fprintf(stderr, "pack %s: %s may fire while typing \"%s\"\n", p->name,
                pd.entries[i].keys_spec, corpus.words[out[i].example]);
        VT_CHECK(0);
      }
    }
    free(masks);
    free(out);
    vt_dict_free(&pd);
  }
  VT_CHECK(n_packs >= 4);
  VT_CHECK(vt_pack_find("english-core") != NULL);
  VT_CHECK(vt_pack_find("klingon") == NULL);

  /* The user's chord wins over the pack's chord with the same keys. */
  vt_dict_init(&d);
  VT_CHECK_EQ_INT(vt_dict_load_string(&d, user, strlen(user), err, sizeof(err)), 0);
  VT_CHECK_EQ_INT(d.settings.n_packs, 2);
  VT_CHECK_EQ_INT(vt_dict_apply_packs(&d, err, sizeof(err)), 0);
  {
    vt_keyset ks;
    long idx;
    vt_parse_chord_keys("t+h+;", &ks);
    idx = vt_dict_find_chord(&d, &ks);
    VT_CHECK(idx == 0);
    if (idx >= 0) {
      VT_CHECK_EQ_STR(d.entries[idx].payload, "THE");
      VT_CHECK(d.entries[idx].pack == NULL);
    }
  }
  for (i = 0; i < d.n_entries; i++)
    if (d.entries[i].pack) from_pack++;
  VT_CHECK(from_pack > 100);
  VT_CHECK_EQ_INT(d.entries[1].pack != NULL, 1);
  VT_CHECK_EQ_STR(d.entries[1].pack, "english-core");
  vt_dict_free(&d);

  vt_dict_init(&d);
  {
    const char *bad = "[settings]\npacks = [\"nope\"]\n";
    VT_CHECK_EQ_INT(vt_dict_load_string(&d, bad, strlen(bad), err, sizeof(err)), 0);
  }
  VT_CHECK_EQ_INT(vt_dict_apply_packs(&d, err, sizeof(err)), -1);
  VT_CHECK_EQ_STR(err, "unknown chord pack 'nope'");
  vt_dict_free(&d);

  vt_corpus_free(&corpus);
  VT_TEST_MAIN_END();
}

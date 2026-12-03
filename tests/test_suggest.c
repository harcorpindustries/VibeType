/* Chord suggestions: only words on the built-in list are counted, the
 * counts are saved and loaded, and suggested keys never clash with your
 * chords. */
#include <stdlib.h>
#include <time.h>

#include "vibetype/dict.h"
#include "vibetype/keys.h"
#include "vibetype/keyset.h"
#include "vibetype/stats.h"
#include "vibetype/suggest.h"
#include "vt_test.h"

static vt_corpus g_c;

/* Types text into the tracker (letters, space and punctuation; '#' is a
 * Backspace, '1' a digit) and counts the words it reports in s. */
static int type(vt_wordtrack *t, vt_stats *s, const char *text) {
  int words = 0;
  for (; *text; text++) {
    char ch = *text;
    uint8_t k = VT_KEY_NONE;
    int shift = 0, w;
    if (ch >= 'a' && ch <= 'z') k = (uint8_t)(VT_KEY_A + (ch - 'a'));
    else if (ch >= 'A' && ch <= 'Z') {
      k = (uint8_t)(VT_KEY_A + (ch - 'A'));
      shift = 1;
    } else if (ch == ' ') k = VT_KEY_SPACE;
    else if (ch == '.') k = VT_KEY_PERIOD;
    else if (ch == ',') k = VT_KEY_COMMA;
    else if (ch == '\n') k = VT_KEY_ENTER;
    else if (ch == '#') k = VT_KEY_BACKSPACE;
    else if (ch == '1') k = VT_KEY_1;
    if (shift) vt_wordtrack_key(t, &g_c, VT_KEY_LSHIFT, 1);
    w = vt_wordtrack_key(t, &g_c, k, 1);
    vt_wordtrack_key(t, &g_c, k, 0);
    if (shift) vt_wordtrack_key(t, &g_c, VT_KEY_LSHIFT, 0);
    if (w >= 0) {
      vt_stats_add_word(s, g_c.words[w]);
      words++;
    }
  }
  return words;
}

static uint64_t count_of(const vt_stats *s, const char *w) {
  size_t i;
  for (i = 0; i < s->n_words; i++)
    if (!strcmp(s->words[i].word, w)) return s->words[i].count;
  return 0;
}

static void keyset_of(const vt_suggestion *sg, vt_keyset *ks) {
  int i;
  vt_keyset_clear(ks);
  for (i = 0; i < sg->n_keys; i++) vt_keyset_add(ks, sg->keys[i]);
}

static const vt_suggestion *find(const vt_suggestion *sg, size_t n, const char *w) {
  size_t i;
  for (i = 0; i < n; i++)
    if (!strcmp(sg[i].word, w)) return &sg[i];
  return NULL;
}

int main(void) {
  vt_wordtrack t;
  vt_stats s, r;
  vt_dict d;
  vt_suggestion sg[5], sg2[5];
  const vt_suggestion *fn;
  char path[512], err[256];
  const char *tmp = getenv("TEMP") ? getenv("TEMP") : "/tmp";
  static const char *cfg = "[settings]\nauto_space = true\n"
                           "[[chord]]\nkeys = \"t+h+;\"\noutput = \"the\"\n";
  size_t n, n2, i;
  int k;

  VT_CHECK_EQ_INT(vt_corpus_builtin(&g_c), 0);
  vt_wordtrack_reset(&t);
  vt_stats_init(&s);

  /* Listed words count; anything else leaves no trace. */
  VT_CHECK_EQ_INT(type(&t, &s, "the people, the function.\n"), 4);
  VT_CHECK_EQ_INT(count_of(&s, "the"), 2);
  VT_CHECK_EQ_INT(count_of(&s, "people"), 1);
  VT_CHECK_EQ_INT(count_of(&s, "function"), 1);
  VT_CHECK_EQ_INT(type(&t, &s, "zqxv hunter2 secretword "), 0);
  VT_CHECK_EQ_INT(s.n_words, 3); /* nothing else was stored */
  /* Capitals are the same word; Backspace fixes a typo. */
  VT_CHECK_EQ_INT(type(&t, &s, "The thw#e "), 2);
  VT_CHECK_EQ_INT(count_of(&s, "the"), 4);
  /* A digit, a shortcut or Backspace into the last word: not plain typing. */
  VT_CHECK_EQ_INT(type(&t, &s, "the1 "), 0);
  VT_CHECK_EQ_INT(type(&t, &s, "#the "), 0);
  vt_wordtrack_key(&t, &g_c, VT_KEY_T, 1);
  vt_wordtrack_key(&t, &g_c, VT_KEY_LCTRL, 1);
  vt_wordtrack_key(&t, &g_c, VT_KEY_A, 1);
  vt_wordtrack_key(&t, &g_c, VT_KEY_LCTRL, 0);
  VT_CHECK_EQ_INT(type(&t, &s, "he "), 0);
  /* and the next word after any of them counts again */
  VT_CHECK_EQ_INT(type(&t, &s, "the "), 1);
  /* Too long for any listed word. */
  VT_CHECK_EQ_INT(type(&t, &s, "thethethethethethethe the "), 1);
  VT_CHECK_EQ_INT(count_of(&s, "the"), 6);
  /* only listed words can be added, and only short ones */
  vt_stats_add_word(&s, "averyveryverylongword");
  VT_CHECK_EQ_INT(count_of(&s, "averyveryverylongword"), 0);

  /* Saved and loaded with the rest. */
  snprintf(path, sizeof(path), "%s/vt-suggest-%u.tsv", tmp, (unsigned)time(NULL));
  for (k = 0; k < 40; k++) vt_stats_add_word(&s, "function");
  for (k = 0; k < 20; k++) vt_stats_add_word(&s, "people");
  for (k = 0; k < 3; k++) vt_stats_add_word(&s, "and"); /* too few to suggest */
  VT_CHECK_EQ_INT(vt_stats_save(&s, path), 0);
  vt_stats_init(&r);
  VT_CHECK_EQ_INT(vt_stats_load(&r, path), 0);
  VT_CHECK_EQ_INT(count_of(&r, "function"), 41);
  VT_CHECK_EQ_INT(count_of(&r, "people"), 21);
  VT_CHECK_EQ_INT(count_of(&r, "the"), 6);
  remove(path);

  /* Suggestions: not "the" (it has a chord), not "and" (too few). */
  vt_dict_init(&d);
  VT_CHECK_EQ_INT(vt_dict_load_string(&d, cfg, strlen(cfg), err, sizeof(err)), 0);
  n = vt_suggest(&g_c, &r, &d, 5, sg, 5);
  VT_CHECK_EQ_INT(n, 2);
  VT_CHECK(find(sg, n, "the") == NULL);
  VT_CHECK(find(sg, n, "and") == NULL);
  fn = find(sg, n, "function");
  VT_CHECK(fn != NULL);
  VT_CHECK(find(sg, n, "people") != NULL);
  VT_CHECK_EQ_STR(sg[0].word, "function"); /* the most saved first */
  for (i = 0; i < n; i++) {
    vt_keyset ks, mine;
    long e;
    size_t len = strlen(sg[i].word);
    VT_CHECK(sg[i].n_keys >= 2 && sg[i].n_keys <= 3);
    VT_CHECK(sg[i].spec[0] != '\0');
    /* its keys come from the word's own letters */
    for (k = 0; k < sg[i].n_keys; k++) {
      char ch = (char)('a' + (sg[i].keys[k] - VT_KEY_A));
      VT_CHECK(strchr(sg[i].word, ch) != NULL);
    }
    VT_CHECK_EQ_INT(sg[i].saved, sg[i].count * (len + 1 - (size_t)sg[i].n_keys));
    /* the spec parses back to the same keys, and no chord uses them */
    VT_CHECK(vt_parse_chord_keys(sg[i].spec, &ks) == sg[i].n_keys);
    keyset_of(&sg[i], &mine);
    VT_CHECK(vt_keyset_eq(&ks, &mine));
    e = vt_dict_find_chord(&d, &mine);
    VT_CHECK_EQ_INT(e, -1);
  }
  /* the two suggestions do not share keys */
  if (n == 2) {
    vt_keyset k0, k1;
    keyset_of(&sg[0], &k0);
    keyset_of(&sg[1], &k1);
    VT_CHECK(!vt_keyset_eq(&k0, &k1));
  }

  /* Taking the suggested keys for another chord: a different suggestion. */
  if (fn) {
    char more[256];
    snprintf(more, sizeof(more), "[[chord]]\nkeys = \"%s\"\noutput = \"fun\"\n", fn->spec);
    VT_CHECK_EQ_INT(vt_dict_load_string(&d, more, strlen(more), err, sizeof(err)), 0);
    n2 = vt_suggest(&g_c, &r, &d, 5, sg2, 5);
    VT_CHECK(find(sg2, n2, "function") != NULL);
    if (find(sg2, n2, "function")) VT_CHECK(strcmp(find(sg2, n2, "function")->spec, fn->spec) != 0);
  }
  /* A chord typing the word: no longer suggested. */
  {
    static const char *fc = "[[chord]]\nkeys = \"f+u+c\"\noutput = \"Function \"\n";
    VT_CHECK_EQ_INT(vt_dict_load_string(&d, fc, strlen(fc), err, sizeof(err)), 0);
    n2 = vt_suggest(&g_c, &r, &d, 5, sg2, 5);
    VT_CHECK(find(sg2, n2, "function") == NULL);
    VT_CHECK_EQ_INT(n2, 1);
  }
  /* Nothing counted yet: nothing suggested. */
  vt_stats_free(&s);
  vt_stats_init(&s);
  VT_CHECK_EQ_INT(vt_suggest(&g_c, &s, &d, 5, sg2, 5), 0);

  vt_dict_free(&d);
  vt_stats_free(&s);
  vt_stats_free(&r);
  vt_corpus_free(&g_c);
  VT_TEST_MAIN_END();
}

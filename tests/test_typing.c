/* The speed test engine: modes end where they should, letters are judged
 * right, and the numbers match hand-worked examples. */
#include <math.h>
#include <string.h>

#include "vibetype/typing.h"
#include "vt_test.h"

static vt_typing g_t;

static void type_str(vt_typing *t, const char *s, double *time, double step) {
  for (; *s; s++) {
    vt_tt_char(t, *s, *time, 0);
    *time += step;
  }
}

static int approx(double a, double b, double tol) { return fabs(a - b) <= tol; }

static void custom(const char *text) {
  vt_tt_options o;
  memset(&o, 0, sizeof(o));
  o.mode = VT_TT_CUSTOM;
  o.custom = text;
  VT_CHECK_EQ_INT(vt_tt_start(&g_t, &o), 0);
}

int main(void) {
  vt_tt_options o;
  vt_tt_result r;
  double t;
  int i;

  /* Words mode: 25 words from the list, no repeats in a row. */
  memset(&o, 0, sizeof(o));
  o.mode = VT_TT_WORDS;
  o.length = 25;
  o.seed = 7;
  VT_CHECK_EQ_INT(vt_tt_start(&g_t, &o), 0);
  VT_CHECK_EQ_INT(g_t.n, 25);
  for (i = 1; i < g_t.n; i++) VT_CHECK(strcmp(g_t.w[i].target, g_t.w[i - 1].target) != 0);

  /* A perfect run: "the cat" typed in 2 s = 7 characters (no space after
   * the last word) -> 7/5 words per 2 s = 42 WPM, 100 % accurate. */
  custom("the cat");
  t = 10.0;
  vt_tt_char(&g_t, 't', t, 0);
  t = 10.0 + 2.0 / 6.0;
  type_str(&g_t, "he cat", &t, 2.0 / 6.0);
  VT_CHECK(g_t.done); /* the last word typed right ends it */
  r = vt_tt_result_of(&g_t, 20.0);
  VT_CHECK(approx(r.seconds, 2.0, 1e-6));
  VT_CHECK(approx(r.wpm, 42.0, 0.01));
  VT_CHECK(approx(r.accuracy, 100.0, 1e-9));
  VT_CHECK_EQ_INT(r.correct, 6);
  VT_CHECK_EQ_INT(r.incorrect + r.extra + r.missed, 0);
  VT_CHECK_EQ_INT(r.words, 2);

  /* Mistakes: "teh" for "the" is 2 wrong letters; "catt" one extra;
   * then a missed word. */
  custom("the cat dog end");
  t = 0.0;
  type_str(&g_t, "teh catt do ", &t, 0.1);
  VT_CHECK(!g_t.done);
  VT_CHECK_EQ_INT(g_t.cur, 3);
  r = vt_tt_result_of(&g_t, t);
  VT_CHECK_EQ_INT(r.correct, 1 + 3 + 2);
  VT_CHECK_EQ_INT(r.incorrect, 2);
  VT_CHECK_EQ_INT(r.extra, 1);
  VT_CHECK_EQ_INT(r.missed, 1); /* the g of dog */
  /* keystrokes: 12, wrong: e,h (2) + extra t + the spaces after the
   * three wrong words (3) = 6 */
  VT_CHECK(approx(r.accuracy, 100.0 * 6.0 / 12.0, 1e-9));
  {
    char m[100];
    vt_tt_mistakes(&g_t, m, sizeof(m));
    VT_CHECK_EQ_STR(m, "the cat dog");
  }

  /* Backspace: can go back into a wrong word, not into a right one. */
  custom("one two three");
  t = 0.0;
  type_str(&g_t, "one twx ", &t, 0.1);
  VT_CHECK_EQ_INT(g_t.cur, 2);
  vt_tt_backspace(&g_t, 0, t); /* back over the space into "twx" */
  VT_CHECK_EQ_INT(g_t.cur, 1);
  vt_tt_backspace(&g_t, 0, t);
  VT_CHECK_EQ_STR(g_t.w[1].typed, "tw");
  type_str(&g_t, "o ", &t, 0.1);
  VT_CHECK_EQ_INT(g_t.cur, 2);
  vt_tt_backspace(&g_t, 0, t); /* "two" is right: stays */
  VT_CHECK_EQ_INT(g_t.cur, 2);
  type_str(&g_t, "thr", &t, 0.1);
  vt_tt_backspace(&g_t, 1, t); /* whole word */
  VT_CHECK_EQ_STR(g_t.w[2].typed, "");
  vt_tt_char(&g_t, ' ', t, 0); /* a space before anything is ignored */
  VT_CHECK_EQ_INT(g_t.cur, 2);
  type_str(&g_t, "three", &t, 0.1);
  VT_CHECK(g_t.done);

  /* Time mode: ends exactly at the time, words keep coming. */
  memset(&o, 0, sizeof(o));
  o.mode = VT_TT_TIME;
  o.length = 15;
  o.seed = 3;
  VT_CHECK_EQ_INT(vt_tt_start(&g_t, &o), 0);
  t = 100.0;
  for (i = 0; i < 2000 && !g_t.done; i++) {
    const char *w = g_t.w[g_t.cur].target;
    size_t k = strlen(g_t.w[g_t.cur].typed);
    vt_tt_char(&g_t, w[k] ? w[k] : ' ', t, 0);
    t += 0.05; /* 20 keys a second: 240 WPM */
    vt_tt_tick(&g_t, t);
  }
  VT_CHECK(g_t.done);
  r = vt_tt_result_of(&g_t, t + 5.0);
  VT_CHECK(approx(r.seconds, 15.0, 1e-6));
  VT_CHECK(r.wpm > 220.0 && r.wpm < 250.0);
  VT_CHECK(approx(r.accuracy, 100.0, 1e-9));
  VT_CHECK_EQ_INT(g_t.n_s, 15); /* a chart point a second */
  VT_CHECK(r.consistency > 90.0); /* an even pace */
  for (i = 0; i < g_t.n_s; i++) VT_CHECK(approx(g_t.s[i].raw, 240.0, 12.1));

  /* Uneven pace (fast, then slow): lower consistency. */
  custom("a b c d e f g h i j k l m n o p q r s t u v w x y z");
  t = 0.0;
  for (i = 0; i < 26; i++) {
    vt_tt_char(&g_t, (char)('a' + i), t, 0);
    t += i < 13 ? 0.05 : 0.5;
    if (i < 25) vt_tt_char(&g_t, ' ', t, 0);
    t += i < 13 ? 0.05 : 0.5;
  }
  r = vt_tt_result_of(&g_t, t);
  VT_CHECK(r.consistency < 90.0);

  /* Chords: the text a chord types counts, and the word is marked. */
  custom("the and you");
  t = 0.0;
  vt_tt_chord(&g_t, "the ", t);
  type_str(&g_t, "and ", &t, 0.1);
  vt_tt_chord(&g_t, "you", t);
  VT_CHECK(g_t.done);
  r = vt_tt_result_of(&g_t, t);
  VT_CHECK_EQ_INT(r.chord_words, 2);
  VT_CHECK_EQ_INT(r.chord_chars, 6);
  VT_CHECK(g_t.w[0].chorded && !g_t.w[1].chorded && g_t.w[2].chorded);

  /* Zen: anything is right; ends when you say so. */
  memset(&o, 0, sizeof(o));
  o.mode = VT_TT_ZEN;
  VT_CHECK_EQ_INT(vt_tt_start(&g_t, &o), 0);
  t = 0.0;
  type_str(&g_t, "hello there friend", &t, 0.1);
  VT_CHECK(!g_t.done);
  vt_tt_finish(&g_t, t);
  r = vt_tt_result_of(&g_t, t);
  VT_CHECK_EQ_INT(r.words, 3);
  VT_CHECK_EQ_INT(r.incorrect + r.extra + r.missed, 0);

  /* Punctuation and numbers change the words. */
  memset(&o, 0, sizeof(o));
  o.mode = VT_TT_WORDS;
  o.length = 200;
  o.punctuation = 1;
  o.numbers = 1;
  o.seed = 11;
  VT_CHECK_EQ_INT(vt_tt_start(&g_t, &o), 0);
  {
    int caps = 0, digits = 0, stops = 0;
    for (i = 0; i < g_t.n; i++) {
      const char *w = g_t.w[i].target;
      size_t l = strlen(w);
      if (w[0] >= 'A' && w[0] <= 'Z') caps++;
      if (w[0] >= '0' && w[0] <= '9') digits++;
      if (l && (w[l - 1] == '.' || w[l - 1] == ',')) stops++;
    }
    VT_CHECK(caps > 5 && digits > 5 && stops > 10);
    VT_CHECK(g_t.w[0].target[0] < 'a' || g_t.w[0].target[0] > 'z'); /* starts a sentence */
  }

  /* Quotes, code words, chords mode, restart, names. */
  memset(&o, 0, sizeof(o));
  o.mode = VT_TT_QUOTE;
  o.length = 2;
  VT_CHECK_EQ_INT(vt_tt_start(&g_t, &o), 0);
  VT_CHECK(g_t.n > 25);
  o.mode = VT_TT_WORDS;
  o.length = 10;
  o.list = VT_TT_CODE;
  VT_CHECK_EQ_INT(vt_tt_start(&g_t, &o), 0);
  {
    static const char *const cw[] = {"the", "and"};
    o.mode = VT_TT_CHORDS;
    o.chord_words = cw;
    o.n_chord_words = 2;
    VT_CHECK_EQ_INT(vt_tt_start(&g_t, &o), 0);
    for (i = 0; i < g_t.n; i++)
      VT_CHECK(!strcmp(g_t.w[i].target, "the") || !strcmp(g_t.w[i].target, "and"));
    o.n_chord_words = 0;
    VT_CHECK_EQ_INT(vt_tt_start(&g_t, &o), -1); /* no chords: nothing to type */
  }
  custom("again please");
  t = 0.0;
  type_str(&g_t, "agian ", &t, 0.1);
  vt_tt_restart(&g_t);
  VT_CHECK(!g_t.started && g_t.cur == 0 && g_t.w[0].typed[0] == '\0');
  VT_CHECK_EQ_STR(g_t.w[1].target, "please");
  {
    vt_tt_options e;
    memset(&e, 0, sizeof(e));
    e.mode = VT_TT_CUSTOM;
    e.custom = "   ";
    VT_CHECK_EQ_INT(vt_tt_start(&g_t, &e), -1);
  }
  VT_CHECK_EQ_INT(vt_tt_mode_from_name(vt_tt_mode_name(VT_TT_ZEN)), VT_TT_ZEN);
  VT_CHECK_EQ_INT(vt_tt_list_from_name("code"), VT_TT_CODE);
  VT_CHECK_EQ_INT(vt_tt_mode_from_name("marathon"), -1);
  vt_tt_free(&g_t);
  VT_TEST_MAIN_END();
}

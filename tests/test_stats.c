#include <stdlib.h>

#include "vibetype/dict.h"
#include "vibetype/keys.h"
#include "vibetype/stats.h"
#include "vt_test.h"

int main(void) {
  vt_stats s, r;
  vt_dict d;
  vt_speed_result sp[3], got[3];
  char path[512], spath[512], err[256];
  const char *tmp = getenv("TEMP") ? getenv("TEMP") : "/tmp";
  time_t day1 = 1764500000, day2 = day1 + 86400;
  vt_stats_day *t;
  size_t n, i;

  snprintf(path, sizeof(path), "%s/vt-stats-%u.tsv", tmp, (unsigned)time(NULL));
  snprintf(spath, sizeof(spath), "%s/vt-speed-%u.tsv", tmp, (unsigned)time(NULL));
  remove(path);
  remove(spath);

  vt_stats_init(&s);
  vt_stats_add_key(&s, VT_KEY_A, day1);
  vt_stats_add_key(&s, VT_KEY_A, day1);
  vt_stats_add_key(&s, VT_KEY_T, day2);
  vt_stats_add_chord(&s, "t+h+;", "the ", 4, 3, day1);
  vt_stats_add_chord(&s, "y+u", "you\tthere", 3, 2, day2);
  vt_stats_add_chord(&s, "y+u", "you\tthere", 3, 2, day2);
  vt_stats_add_chord(&s, "a+b", "a", 1, 2, day2); /* longer than its output: saves nothing */
  VT_CHECK_EQ_INT(s.key_counts[VT_KEY_A], 2);
  VT_CHECK_EQ_INT(s.n_days, 2);
  VT_CHECK(strcmp(s.days[0].date, s.days[1].date) < 0);
  VT_CHECK_EQ_INT(s.days[0].keys, 2);
  VT_CHECK_EQ_INT(s.days[0].saved, 1);
  VT_CHECK_EQ_INT(s.days[1].chords, 3);
  VT_CHECK_EQ_INT(s.days[1].saved, 2);
  VT_CHECK_EQ_INT(vt_stats_total_saved(&s), 3);
  VT_CHECK(s.dirty);

  VT_CHECK_EQ_INT(vt_stats_save(&s, path), 0);
  VT_CHECK(!s.dirty);
  vt_stats_init(&r);
  VT_CHECK_EQ_INT(vt_stats_load(&r, path), 0);
  VT_CHECK_EQ_INT(r.key_counts[VT_KEY_A], 2);
  VT_CHECK_EQ_INT(r.key_counts[VT_KEY_T], 1);
  VT_CHECK_EQ_INT(r.n_days, 2);
  VT_CHECK_EQ_INT(vt_stats_total_saved(&r), 3);
  VT_CHECK_EQ_INT(r.n_chords, 3);
  vt_stats_sort_chords(&r);
  VT_CHECK_EQ_STR(r.chords[0].spec, "y+u");
  VT_CHECK_EQ_INT(r.chords[0].count, 2);
  VT_CHECK_EQ_STR(r.chords[0].output, "you there"); /* tabs cleaned */
  /* An earlier day added later lands in date order. */
  t = vt_stats_day_for(&r, day1 - 86400 * 3);
  VT_CHECK(t == &r.days[0]);
  vt_stats_free(&r);
  vt_stats_free(&s);

  VT_CHECK_EQ_INT(vt_speed_load(spath, got, 3), 0);
  for (i = 0; i < 3; i++) {
    sp[i].when = day1 + (time_t)i;
    sp[i].wpm = 40.0 + 10.0 * (double)i;
    sp[i].accuracy = 95.0;
    sp[i].chords = (int)i;
    VT_CHECK_EQ_INT(vt_speed_append(spath, &sp[i]), 0);
  }
  n = vt_speed_load(spath, got, 2); /* keeps the most recent */
  VT_CHECK_EQ_INT(n, 2);
  VT_CHECK(got[0].wpm > 49.0 && got[0].wpm < 51.0);
  VT_CHECK_EQ_INT(got[1].chords, 2);

  vt_dict_init(&d);
  VT_CHECK_EQ_INT(d.settings.stats_enabled, 0); /* off unless asked for */
  {
    const char *cfg = "[settings]\nstats = true\n";
    VT_CHECK_EQ_INT(vt_dict_load_string(&d, cfg, strlen(cfg), err, sizeof(err)), 0);
  }
  VT_CHECK_EQ_INT(d.settings.stats_enabled, 1);
  vt_dict_free(&d);

  remove(path);
  remove(spath);
  VT_TEST_MAIN_END();
}

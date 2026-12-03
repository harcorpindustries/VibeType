#include "vibetype/dict.h"
#include "vibetype/keysound.h"
#include "vibetype/typing.h"
#include "vibetype/keys.h"
#include "vt_test.h"

static int load(vt_dict *d, const char *src, char *err) {
  return vt_dict_load_string(d, src, strlen(src), err, 256);
}

static void expect_err(const char *src, const char *expected) {
  vt_dict d;
  char err[256];
  vt_dict_init(&d);
  VT_CHECK_EQ_INT(load(&d, src, err), -1);
  VT_CHECK_EQ_STR(err, expected);
  VT_CHECK_EQ_INT(d.n_entries, 0);
  vt_dict_free(&d);
}

int main(void) {
  vt_dict d;
  vt_keyset ks;
  uint8_t seq[VT_MAX_SEQ];
  char err[256];
  vt_entry e;
  const char *src =
      "[settings]\n"
      "window_ms = 40\n"
      "min_overlap_ms = 20\n"
      "undo = false\n"
      "\n"
      "[[chord]]\n"
      "keys = \"t + h + e\"\n"
      "output = \"the\"\n"
      "\n"
      "[[chord]]\n"
      "keys = \"f+n\"\n"
      "action = \"text\"\n"
      "app = \"code\"\n"
      "window_ms = 70\n"
      "output = '''\n"
      "function $1() {\n"
      "  $0\n"
      "}'''\n"
      "\n"
      "[[chord]]\n"
      "keys = \"b+r\"\n"
      "action = \"launch\"\n"
      "target = \"firefox\"\n"
      "\n"
      "[[sequence]]\n"
      "keys = \"space j k\"\n"
      "action = \"media\"\n"
      "output = \"play_pause\"\n";

  VT_CHECK_EQ_INT(vt_parse_chord_keys("a+s", &ks), 2);
  VT_CHECK(vt_keyset_has(&ks, VT_KEY_A) && vt_keyset_has(&ks, VT_KEY_S));
  VT_CHECK_EQ_INT(vt_parse_chord_keys(" ; + , ", &ks), 2);
  VT_CHECK_EQ_INT(vt_parse_chord_keys("a+a", &ks), -1);
  VT_CHECK_EQ_INT(vt_parse_chord_keys("a+", &ks), -1);
  VT_CHECK_EQ_INT(vt_parse_chord_keys("a+bogus", &ks), -1);
  VT_CHECK_EQ_INT(vt_parse_sequence_keys("space j j", seq, VT_MAX_SEQ), 3);
  VT_CHECK_EQ_INT(seq[2], VT_KEY_J);
  VT_CHECK_EQ_INT(vt_parse_sequence_keys("a, b", seq, VT_MAX_SEQ), 2);
  VT_CHECK_EQ_INT(vt_parse_sequence_keys("   ", seq, VT_MAX_SEQ), -1);
  VT_CHECK_EQ_INT(vt_parse_sequence_keys("a b c", seq, 2), -1);

  vt_dict_init(&d);
  VT_CHECK_EQ_INT(d.settings.window_ms, 50);
  VT_CHECK_EQ_INT(load(&d, src, err), 0);
  VT_CHECK_EQ_INT(d.n_entries, 4);
  VT_CHECK_EQ_INT(d.settings.window_ms, 40);
  VT_CHECK_EQ_INT(d.settings.min_overlap_ms, 20);
  VT_CHECK_EQ_INT(d.settings.undo_enabled, 0);
  VT_CHECK_EQ_INT(d.entries[0].kind, VT_ENTRY_CHORD);
  VT_CHECK_EQ_INT(vt_keyset_count(&d.entries[0].keys), 3);
  VT_CHECK_EQ_STR(d.entries[0].payload, "the");
  VT_CHECK(d.entries[0].app == NULL);
  VT_CHECK_EQ_STR(d.entries[1].payload, "function $1() {\n  $0\n}");
  VT_CHECK_EQ_STR(d.entries[1].app, "code");
  VT_CHECK_EQ_INT(d.entries[1].window_ms, 70);
  VT_CHECK_EQ_INT(d.entries[2].action, VT_ACTION_LAUNCH);
  VT_CHECK_EQ_STR(d.entries[2].payload, "firefox");
  VT_CHECK_EQ_INT(d.entries[3].kind, VT_ENTRY_SEQUENCE);
  VT_CHECK_EQ_INT(d.entries[3].seq_len, 3);
  VT_CHECK_EQ_INT(d.entries[3].seq[0], VT_KEY_SPACE);
  VT_CHECK_EQ_INT(d.entries[3].action, VT_ACTION_MEDIA);

  vt_parse_chord_keys("h+t+e", &ks);
  VT_CHECK_EQ_INT(vt_dict_find_chord(&d, &ks), 0);

  /* A failed load leaves earlier entries and settings untouched. */
  VT_CHECK_EQ_INT(load(&d, "[settings]\nwindow_ms = 99\n[[chord]]\nkeys=\"x+y\"\n", err), -1);
  VT_CHECK_EQ_INT(d.n_entries, 4);
  VT_CHECK_EQ_INT(d.settings.window_ms, 40);

  /* Same keys are allowed in different apps but not twice globally. */
  memset(&e, 0, sizeof(e));
  e.kind = VT_ENTRY_CHORD;
  vt_parse_chord_keys("t+h+e", &e.keys);
  e.payload = "dup";
  VT_CHECK_EQ_INT(vt_dict_add(&d, &e), -1);
  e.app = "terminal";
  VT_CHECK_EQ_INT(vt_dict_add(&d, &e), 0);
  VT_CHECK_EQ_INT(d.n_entries, 5);
  VT_CHECK_EQ_STR(d.entries[4].app, "terminal");
  vt_dict_free(&d);

  expect_err("[[chord]]\nkeys = \"a\"\noutput=\"x\"\n",
             "line 2: a chord needs at least 2 keys: a");
  expect_err("[[chord]]\nkeys = \"a+zz\"\noutput=\"x\"\n",
             "line 2: invalid chord keys a+zz");
  expect_err("[[chord]]\nkeys = \"a+b\"\n", "line 1: entry is missing 'output' (or target/command)");
  expect_err("[[chord]]\noutput = \"x\"\n", "line 1: entry is missing 'keys'");
  expect_err("[[chord]]\nkeys=\"a+b\"\noutput=\"1\"\n[[chord]]\nkeys=\"b+a\"\noutput=\"2\"\n",
             "line 4: duplicate keys; first defined at line 1");
  expect_err("[[chord]]\nkeys=\"a+b\"\ncolour=\"red\"\n", "line 3: unknown field colour");
  expect_err("[[chord]]\nkeys=\"a+b\"\naction=\"explode\"\n", "line 3: unknown action explode");
  expect_err("[[chord]]\nkeys=\"a+b\"\noutput=\"1\"\ntarget=\"2\"\n",
             "line 4: entry already has an output/target/command: target");
  expect_err("[settings]\nwindow_ms = -1\n", "line 2: expected a number 0..60000 for window_ms");
  expect_err("[settings]\nspeed = 1\n", "line 2: unknown setting speed");
  expect_err("[macros]\n", "line 1: unknown table macros");
  expect_err("[settings]\npopup = 1\n", "line 2: expected true/false for popup");
  expect_err("[settings]\nsound_profile = \"banjo\"\n",
             "line 2: expected \"clicky\", \"tactile\", \"linear\" or \"thocky\" for sound_profile");
  expect_err("[settings]\nsound_volume = 101\n",
             "line 2: expected a volume from 0 to 100 for sound_volume");
  expect_err("[settings]\nsound = 1\n", "line 2: expected true/false for sound");
  expect_err("[settings]\nspeed_mode = \"marathon\"\n", "line 2: unknown value for speed_mode");
  expect_err("[settings]\nspeed_time = 0\n", "line 2: expected a number from 1 for speed_time");
  expect_err("[settings]\ntransparency = 101\n",
             "line 2: expected a percentage from 0 to 100 for transparency");
  expect_err("[settings]\nfinger_guide = \"yes\"\n",
             "line 2: expected true/false for finger_guide");
  {
    /* Chord files from before 0.4 had a pause chord: it is dropped quietly. */
    vt_dict o;
    vt_dict_init(&o);
    VT_CHECK_EQ_INT(load(&o,
                         "[[chord]]\nkeys = \"z+q\"\naction = \"control\"\noutput = \"toggle\"\n"
                         "[[chord]]\nkeys = \"a+b\"\noutput = \"ab\"\n"
                         "[[chord]]\nkeys = \"r+l\"\naction = \"control\"\noutput = \"reload\"\n",
                         err),
                    0);
    VT_CHECK_EQ_INT(o.n_entries, 2);
    VT_CHECK_EQ_STR(o.entries[0].payload, "ab");
    VT_CHECK_EQ_STR(o.entries[1].payload, "reload");
    vt_dict_free(&o);
  }
  expect_err("[settings]\nkeyboard_layout = \"de; rm\"\n",
             "line 2: invalid keyboard layout de; rm");
  {
    vt_dict s;
    vt_dict_init(&s);
    VT_CHECK_EQ_INT(s.settings.popup, 0);
    VT_CHECK_EQ_INT(s.settings.finger_guide, 1);
    VT_CHECK_EQ_INT(s.settings.see_through, 1);
    VT_CHECK_EQ_INT((int)s.settings.transparency, 25);
    VT_CHECK_EQ_INT(s.settings.sound, 0);
    VT_CHECK_EQ_INT((int)s.settings.sound_volume, 50);
    VT_CHECK_EQ_INT(s.settings.sound_profile, VT_SOUND_TACTILE);
    VT_CHECK_EQ_INT(s.settings.sound_release, 1);
    VT_CHECK_EQ_INT(s.settings.speed_mode, VT_TT_TIME);
    VT_CHECK_EQ_INT((int)s.settings.speed_time, 30);
    VT_CHECK_EQ_INT(s.settings.speed_live, 1);
    VT_CHECK_EQ_INT(s.settings.animate, 1);
    VT_CHECK_EQ_STR(s.settings.keyboard_layout, "");
    VT_CHECK_EQ_INT(load(&s,
                         "[settings]\npopup = true\nsee_through = false\nstats = true\nanimate = false\n"
                         "transparency = 60\n"
                         "sound = true\nsound_volume = 80\nsound_profile = \"thocky\"\n"
                         "sound_release = false\n"
                         "speed_mode = \"quote\"\nspeed_quote = \"long\"\nspeed_list = \"code\"\n"
                         "speed_count = 50\nspeed_caret = \"block\"\nspeed_numbers = true\n"
                         "sidebar_collapsed = true\n"
                         "keyboard_layout = \"fr(bepo)\"\n",
                         err),
                    0);
    VT_CHECK_EQ_INT(s.settings.popup, 1);
    VT_CHECK_EQ_INT(s.settings.see_through, 0);
    VT_CHECK_EQ_INT((int)s.settings.transparency, 60);
    VT_CHECK_EQ_INT(s.settings.sound, 1);
    VT_CHECK_EQ_INT((int)s.settings.sound_volume, 80);
    VT_CHECK_EQ_INT(s.settings.sound_profile, VT_SOUND_THOCKY);
    VT_CHECK_EQ_INT(s.settings.sound_release, 0);
    VT_CHECK_EQ_INT(s.settings.speed_mode, VT_TT_QUOTE);
    VT_CHECK_EQ_INT(s.settings.speed_quote, 2);
    VT_CHECK_EQ_INT(s.settings.speed_list, VT_TT_CODE);
    VT_CHECK_EQ_INT((int)s.settings.speed_count, 50);
    VT_CHECK_EQ_INT(s.settings.speed_caret, 1);
    VT_CHECK_EQ_INT(s.settings.speed_numbers, 1);
    VT_CHECK_EQ_INT(s.settings.sidebar_collapsed, 1);
    VT_CHECK_EQ_INT(s.settings.animate, 0);
    VT_CHECK_EQ_INT(s.settings.stats_enabled, 1);
    VT_CHECK_EQ_STR(s.settings.keyboard_layout, "fr(bepo)");
    vt_dict_free(&s);
  }
  expect_err("stray = 1\n", "line 1: value outside of a table: stray");
  expect_err("[[sequence]]\nkeys=\"space\"\noutput=\"x\"\n",
             "line 2: a sequence needs at least 2 keys: space");
  VT_TEST_MAIN_END();
}

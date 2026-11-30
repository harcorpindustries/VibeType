/* Trace-driven engine tests.
 *
 * A trace is a list of tokens "<ms>:<op>" where op is:
 *   +name / -name   key press / release
 *   tick            run timers at that time
 *   pause / resume  toggle pause
 *   app=NAME        set the focused app ("app=" clears it)
 *
 * The result is what the OS would see: passed and replayed key events as
 * "+a"/"-a", fired entries as "[payload]" ("^[payload]" when shifted) and
 * undos as "<undo:payload>". */
#include <stdlib.h>

#include "vibetype/dict.h"
#include "vibetype/engine.h"
#include "vibetype/keys.h"
#include "vt_test.h"

static const char *k_dict =
    "[settings]\n"
    "window_ms = 50\n"
    "min_overlap_ms = 30\n"
    "sequence_timeout_ms = 500\n"
    "undo_window_ms = 1000\n"
    "[[chord]]\nkeys = \"t+h\"\noutput = \"the\"\n"
    "[[chord]]\nkeys = \"t+h+e\"\noutput = \"there\"\n"
    "[[chord]]\nkeys = \"a+s\"\noutput = \"as\"\n"
    "[[chord]]\nkeys = \"a+s\"\napp = \"code\"\noutput = \"AS-CODE\"\n"
    "[[chord]]\nkeys = \"j+k\"\napp = \"code\"\noutput = \"jk-code\"\n"
    "[[chord]]\nkeys = \"q+w\"\nwindow_ms = 200\noutput = \"slow\"\n"
    "[[chord]]\nkeys = \"z+x\"\naction = \"control\"\noutput = \"toggle\"\n"
    "[[sequence]]\nkeys = \"space j k\"\noutput = \"leader-jk\"\n"
    "[[sequence]]\nkeys = \"space j l\"\noutput = \"leader-jl\"\n";

static vt_dict g_dict;
static char g_out[2048];

static void append(const char *s) {
  size_t n = strlen(g_out);
  snprintf(g_out + n, sizeof(g_out) - n, "%s%s", n ? " " : "", s);
}

static void append_event(const vt_key_event *ev) {
  char tmp[64];
  const char *name = vt_key_name(ev->key);
  snprintf(tmp, sizeof(tmp), "%c%s", ev->dir == VT_DOWN ? '+' : '-',
           name ? name : "?");
  append(tmp);
}

static void on_output(void *ud, const vt_output *o) {
  char tmp[256];
  (void)ud;
  switch (o->kind) {
    case VT_OUT_REPLAY:
      append_event(&o->ev);
      break;
    case VT_OUT_FIRE:
      snprintf(tmp, sizeof(tmp), "%s[%s]", (o->flags & VT_FIRE_SHIFT) ? "^" : "",
               g_dict.entries[o->entry].payload);
      append(tmp);
      break;
    case VT_OUT_UNDO:
      snprintf(tmp, sizeof(tmp), "<undo:%s>", g_dict.entries[o->entry].payload);
      append(tmp);
      break;
  }
}

static void run_timers_until(vt_engine *e, uint64_t t) {
  uint64_t dl;
  while ((dl = vt_engine_deadline(e)) != 0 && dl <= t)
    vt_engine_tick(e, dl, on_output, NULL);
}

static const char *run(const char *trace) {
  vt_engine *e = vt_engine_create(&g_dict);
  const char *p = trace;
  g_out[0] = '\0';
  if (!e) return "(engine create failed)";
  while (*p) {
    char op[64];
    unsigned long ms;
    int consumed = 0;
    uint64_t t;
    while (*p == ' ') p++;
    if (!*p) break;
    if (sscanf(p, "%lu:%63s%n", &ms, op, &consumed) != 2) {
      vt_engine_destroy(e);
      return "(bad trace)";
    }
    p += consumed;
    t = (uint64_t)ms * 1000u;
    run_timers_until(e, t);
    if (strcmp(op, "tick") == 0) {
      vt_engine_tick(e, t, on_output, NULL);
    } else if (strcmp(op, "pause") == 0) {
      vt_engine_set_paused(e, 1, on_output, NULL);
    } else if (strcmp(op, "resume") == 0) {
      vt_engine_set_paused(e, 0, on_output, NULL);
    } else if (strncmp(op, "app=", 4) == 0) {
      vt_engine_set_app(e, op[4] ? op + 4 : NULL, on_output, NULL);
    } else {
      vt_key_event ev;
      ev.t_us = t;
      ev.dir = (uint8_t)(op[0] == '+' ? VT_DOWN : VT_UP);
      ev.key = vt_key_from_name(op + 1, strlen(op + 1));
      if (ev.key == VT_KEY_NONE) {
        vt_engine_destroy(e);
        return "(bad key)";
      }
      if (vt_engine_feed(e, &ev, on_output, NULL) == VT_PASS) append_event(&ev);
    }
  }
  run_timers_until(e, ~(uint64_t)0);
  vt_engine_destroy(e);
  return g_out;
}

#define EXPECT(trace, expected)                                    \
  do {                                                             \
    const char *got_ = run(trace);                                 \
    VT_CHECK_EQ_STR(got_, expected);                               \
  } while (0)

int main(void) {
  char err[256];
  vt_dict_init(&g_dict);
  if (vt_dict_load_string(&g_dict, k_dict, strlen(k_dict), err, sizeof(err))) {
    fprintf(stderr, "dict: %s\n", err);
    return 1;
  }

  /* Keys that are in no chord pass straight through. */
  EXPECT("0:+x 10:-x", "+x -x");

  /* A held chord fires once all keys overlapped long enough. */
  EXPECT("0:+a 10:+s 80:-a 90:-s", "[as]");
  /* Release order does not matter. */
  EXPECT("0:+s 10:+a 80:-s 90:-a", "[as]");
  /* Released before the overlap time: ordinary typing roll-over. */
  EXPECT("0:+a 10:+s 20:-a 30:-s", "+a +s -a -s");
  /* Released after the overlap time, before the timer ran: still a chord. */
  EXPECT("0:+a 10:+s 40:-a 45:-s", "[as]");

  /* A lone chord key is delayed, then replayed unchanged. */
  EXPECT("0:+a 20:-a", "+a -a");
  EXPECT("0:+a 200:-a", "+a -a");
  EXPECT("0:+a 10:+y 20:-a 30:-y", "+a +y -a -y");

  /* t+h is a prefix of t+h+e: wait for the window, then fire t+h. */
  EXPECT("0:+t 10:+h 70:-t 75:-h", "[the]");
  EXPECT("0:+t 10:+h 20:+e 100:-t 101:-h 102:-e", "[there]");
  /* Third key arrives too late to join; t+h already fired. */
  EXPECT("0:+t 10:+h 60:+e 100:-t 101:-h 102:-e", "[the] +e -e");
  /* Keys too far apart: no chord. */
  EXPECT("0:+t 70:+h 75:-t 80:-h", "+t -t +h -h");
  /* Per-chord window: q+w allows 200 ms between presses. */
  EXPECT("0:+q 150:+w 250:-q 260:-w", "[slow]");

  /* Holding Ctrl/Alt/Meta means a shortcut, never a chord. */
  EXPECT("0:+lctrl 10:+a 20:+s 80:-s 85:-a 90:-lctrl",
         "+lctrl +a +s -s -a -lctrl");
  /* Shift is reported so the host can capitalise. */
  EXPECT("0:+lshift 10:+a 20:+s 90:-a 95:-s 100:-lshift",
         "+lshift ^[as] -lshift");

  /* Auto-repeat of chord keys after firing is swallowed. */
  EXPECT("0:+a 10:+s 50:+a 60:+a 100:-a 101:-s", "[as]");
  /* Auto-repeat while undecided is dropped. */
  EXPECT("0:+a 5:+a 20:-a", "+a -a");

  /* Backspace right after a chord undoes it. */
  EXPECT("0:+a 10:+s 60:-a 65:-s 200:+backspace 210:-backspace",
         "[as] <undo:as>");
  EXPECT("0:+a 10:+s 60:-a 65:-s 2000:+backspace 2010:-backspace",
         "[as] +backspace -backspace");
  EXPECT("0:+a 10:+s 60:-a 65:-s 200:+x 210:-x 300:+backspace 310:-backspace",
         "[as] +x -x +backspace -backspace");

  /* Sequences: leader then ordered keys. */
  EXPECT("0:+space 10:-space 100:+j 110:-j 200:+k 210:-k", "[leader-jk]");
  EXPECT("0:+space 10:-space 100:+j 110:-j 200:+l 210:-l", "[leader-jl]");
  EXPECT("0:+space 10:-space 100:+x 110:-x", "+space -space +x -x");
  EXPECT("0:+space 10:-space", "+space -space");
  EXPECT("0:+space 10:-space 100:+j 110:-j 900:+k 910:-k",
         "+space -space +j -j +k -k");

  /* Pause passes everything; resume restores chords. */
  EXPECT("0:pause 1:+a 10:+s 80:-a 90:-s", "+a +s -a -s");
  EXPECT("0:pause 1:resume 2:+a 12:+s 80:-a 90:-s", "[as]");
  /* Control chords keep working while paused; nothing else does. */
  EXPECT("0:pause 1:+z 10:+x 80:-z 90:-x", "[toggle]");
  EXPECT("0:pause 1:+space 10:-space 100:+j 110:-j 200:+k 210:-k",
         "+space -space +j -j +k -k");
  EXPECT("0:+z 10:+x 80:-z 90:-x", "[toggle]");
  /* Pausing mid-chord replays what was held back. */
  EXPECT("0:+a 10:pause 20:-a", "+a -a");

  /* App profiles: app entries override global ones; others stay hidden. */
  EXPECT("0:+j 10:+k 80:-j 90:-k", "+j +k -j -k");
  EXPECT("0:app=code 1:+j 10:+k 80:-j 90:-k", "[jk-code]");
  EXPECT("0:app=code 1:+a 10:+s 80:-a 90:-s", "[AS-CODE]");
  EXPECT("0:app=code 1:app= 2:+a 10:+s 80:-a 90:-s", "[as]");
  EXPECT("0:app=code 1:+t 10:+h 70:-t 75:-h", "[the]");

  vt_dict_free(&g_dict);
  VT_TEST_MAIN_END();
}

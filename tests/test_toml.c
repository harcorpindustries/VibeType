#include <stdlib.h>

#include "vibetype/toml.h"
#include "vt_test.h"

/* Records everything the parser reports as "table|key=value" lines. */
static char g_log[4096];

static void logf_append(const char *s) {
  size_t n = strlen(g_log);
  snprintf(g_log + n, sizeof(g_log) - n, "%s", s);
}

static int on_table(void *ud, const char *name, int is_array, int line,
                    char *err, size_t errlen) {
  char tmp[256];
  (void)ud; (void)line; (void)err; (void)errlen;
  snprintf(tmp, sizeof(tmp), "%s%s%s\n", is_array ? "[[" : "[", name,
           is_array ? "]]" : "]");
  logf_append(tmp);
  return 0;
}

static int on_value(void *ud, const char *key, const vt_toml_value *v,
                    int line, char *err, size_t errlen) {
  char tmp[1024];
  size_t i;
  (void)ud; (void)line; (void)err; (void)errlen;
  switch (v->type) {
    case VT_TOML_STRING: snprintf(tmp, sizeof(tmp), "%s=s<%s>\n", key, v->str); break;
    case VT_TOML_INT: snprintf(tmp, sizeof(tmp), "%s=i<%lld>\n", key, v->i); break;
    case VT_TOML_FLOAT: snprintf(tmp, sizeof(tmp), "%s=f<%.2f>\n", key, v->f); break;
    case VT_TOML_BOOL: snprintf(tmp, sizeof(tmp), "%s=b<%d>\n", key, v->b); break;
    case VT_TOML_STRING_ARRAY:
      snprintf(tmp, sizeof(tmp), "%s=a<", key);
      for (i = 0; i < v->n_items; i++) {
        size_t n = strlen(tmp);
        snprintf(tmp + n, sizeof(tmp) - n, "%s%s", i ? "," : "", v->items[i]);
      }
      strcat(tmp, ">\n");
      break;
  }
  logf_append(tmp);
  return 0;
}

static int parse(const char *src, char *err, size_t errlen) {
  vt_toml_handler h;
  h.on_table = on_table;
  h.on_value = on_value;
  g_log[0] = '\0';
  return vt_toml_parse(src, strlen(src), &h, NULL, err, errlen);
}

static void expect_ok(const char *src, const char *expected) {
  char err[256];
  int rc = parse(src, err, sizeof(err));
  VT_CHECK_EQ_INT(rc, 0);
  if (rc) fprintf(stderr, "  error: %s\n", err);
  VT_CHECK_EQ_STR(g_log, expected);
}

static void expect_err(const char *src, const char *expected_err) {
  char err[256];
  VT_CHECK_EQ_INT(parse(src, err, sizeof(err)), -1);
  VT_CHECK_EQ_STR(err, expected_err);
}

int main(void) {
  expect_ok("", "");
  expect_ok("# only a comment\n\n", "");
  expect_ok("a = 1\nb = -20\nc = 1_000\n", "a=i<1>\nb=i<-20>\nc=i<1000>\n");
  expect_ok("x = 1.5\n", "x=f<1.50>\n");
  expect_ok("t = true\nf = false # trailing\n", "t=b<1>\nf=b<0>\n");
  expect_ok("[settings]\nwindow_ms = 40\n", "[settings]\nwindow_ms=i<40>\n");
  expect_ok("[[chord]]\nkeys = \"t+h\"\n[[chord]]\nkeys = 'a+s'\n",
            "[[chord]]\nkeys=s<t+h>\n[[chord]]\nkeys=s<a+s>\n");
  expect_ok("s = \"tab\\there \\\"q\\\" \\u00e9\"\n",
            "s=s<tab\there \"q\" \xc3\xa9>\n");
  expect_ok("s = 'C:\\path\\no\\escape'\n", "s=s<C:\\path\\no\\escape>\n");
  expect_ok("s = \"\"\"\nline1\nline2\n\"\"\"\n", "s=s<line1\nline2\n>\n");
  expect_ok("s = \"\"\"a \\\n    b\"\"\"\n", "s=s<a b>\n");
  expect_ok("s = '''\ndef f():\n    return \"x\"\n'''\n",
            "s=s<def f():\n    return \"x\"\n>\n");
  expect_ok("s = \"\"\"she said \"hi\\\"\"\"\"\n", "s=s<she said \"hi\">\n");
  expect_ok("s = \"\"\"x\r\ny\"\"\"\r\n", "s=s<x\ny>\n");
  expect_ok("arr = [\"a\", 'b',\n  \"c\", # c\n]\n", "arr=a<a,b,c>\n");
  expect_ok("arr = []\n", "arr=a<>\n");
  expect_ok("\"quoted key\" = 1\n", "quoted key=i<1>\n");
  expect_ok("\xEF\xBB\xBFk = 1\n", "k=i<1>\n");

  expect_err("a = \n", "line 1: missing value for key 'a'");
  expect_err("\n\na = \"open\n", "line 3: unterminated string");
  expect_err("a = 1 2\n", "line 1: unexpected '2' after value");
  expect_err("a.b = 1\n", "line 1: dotted keys are not supported");
  expect_err("a = {x = 1}\n", "line 1: inline tables are not supported");
  expect_err("a = [1, 2]\n", "line 1: only arrays of strings are supported");
  expect_err("[tbl\n", "line 1: expected ']'");
  expect_err("a = \"\\q\"\n", "line 1: invalid escape '\\q'");
  expect_err("a = 12abc\n", "line 1: unexpected 'a' after value");
  expect_err("s = \"\"\"never closed\n", "line 2: unterminated multi-line string");
  expect_err("a = \"\\uD800\"\n", "line 1: invalid unicode code point");
  VT_TEST_MAIN_END();
}

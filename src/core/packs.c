#include "vibetype/packs.h"

#include <stdio.h>
#include <string.h>

const vt_pack *vt_pack_find(const char *name) {
  const vt_pack *p;
  for (p = vt_builtin_packs; p->name; p++)
    if (strcmp(p->name, name) == 0) return p;
  return NULL;
}

const char *vt_pack_description(const vt_pack *p, char *buf, size_t cap) {
  const char *s = p->text, *nl;
  size_t n;
  if (cap == 0) return "";
  buf[0] = '\0';
  if (s[0] != '#') return buf;
  s++;
  while (*s == ' ') s++;
  nl = strchr(s, '\n');
  n = nl ? (size_t)(nl - s) : strlen(s);
  if (n >= cap) n = cap - 1;
  memcpy(buf, s, n);
  buf[n] = '\0';
  return buf;
}

int vt_dict_apply_packs(vt_dict *d, char *err, size_t errlen) {
  int i;
  for (i = 0; i < d->settings.n_packs; i++) {
    const char *name = d->settings.packs[i];
    const vt_pack *p = vt_pack_find(name);
    vt_dict tmp;
    size_t k;
    if (!p) {
      (void)snprintf(err, errlen, "unknown chord pack '%s'", name);
      return -1;
    }
    vt_dict_init(&tmp);
    if (vt_dict_load_string(&tmp, p->text, p->len, err, errlen) != 0) {
      vt_dict_free(&tmp);
      return -1;
    }
    for (k = 0; k < tmp.n_entries; k++) {
      vt_entry e = tmp.entries[k];
      e.pack = (char *)(void *)name;
      vt_dict_add(d, &e); /* fails (and is skipped) when the keys exist */
    }
    vt_dict_free(&tmp);
  }
  return 0;
}

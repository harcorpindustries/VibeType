/* Reading numbers from VibeType's own tab-separated files (progress,
 * statistics). Unlike sscanf and atoi, these report bad or out-of-range
 * input (SEI CERT C ERR34-C). */
#ifndef VIBETYPE_NUM_H
#define VIBETYPE_NUM_H

#ifdef __cplusplus
extern "C" {
#endif

/* Each reads one decimal number at *s (leading spaces allowed), which must
 * end at a tab or at the end of the string. On success it stores the value,
 * moves *s past the number and its tab, and returns 1. Otherwise it returns 0
 * and changes nothing. */
int vt_read_int(const char **s, int *out);
int vt_read_i64(const char **s, long long *out);
int vt_read_double(const char **s, double *out);

#ifdef __cplusplus
}
#endif

#endif

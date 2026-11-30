#ifndef VT_CLI_H
#define VT_CLI_H

#include <stddef.h>

/* Appends a chord or sequence to the config file after validating it.
 * kind: "chord" or "sequence"; action: NULL for text. Returns 0 or -1. */
int vt_cli_add_entry(const char *config_path, const char *kind,
                     const char *keys, const char *action,
                     const char *payload, const char *app, char *err,
                     size_t errlen);

/* Entry point shared by the vibetype executable. */
int vt_cli_main(int argc, char **argv);

#endif

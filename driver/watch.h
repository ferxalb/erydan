#ifndef ERYDAN_DRIVER_WATCH_H
#define ERYDAN_DRIVER_WATCH_H
/* Watches the entry file's directory (and ery.toml for a project), rebuilds on
   changes, keeps the previous process running if a rebuild fails, and restarts
   cleanly on success or stops cleanly on SIGINT/SIGTERM. */
#include "start.h"
#include <stdbool.h>
typedef struct {
  const char *entry; /* path of the entry file */
  bool project;      /* also watch ery.toml */
  void *context;
  /* Rebuilds into `out` (with `reload_manifest` true after the initial build).
     Updates `given` and `*entry_out` on success. Prints diagnostics and returns
     false on failure. */
  bool (*build)(void *context, const char *out, bool reload_manifest,
                Given *given, const char **entry_out);
} WatchSpec;
int watch_run(const WatchSpec *, char **arguments, int count);
#endif

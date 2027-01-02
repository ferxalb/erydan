#ifndef ERYDAN_DRIVER_AMBIENT_H
#define ERYDAN_DRIVER_AMBIENT_H
/* Random bytes, the time of day and the settings of this process, as far as a
   person permitted them (ADR 039). */
#include "erydan/ery.h"
#include <string.h>
/* The names in one ery.toml, and the most that can be permitted at once: those
   and as many on a command line. */
enum { SETTING_NAMES = 32, SETTINGS_ALLOWED = 2 * SETTING_NAMES };
/* The names are kept by reference. */
typedef struct {
  bool random, time;
  unsigned settings;
  const char *setting[SETTINGS_ALLOWED];
} Allowed;
static inline bool setting_allowed(const Allowed *a, const char *name) {
  for (unsigned k = 0; k < a->settings; k++)
    if (!strcmp(a->setting[k], name))
      return true;
  return false;
}
/* False for what names no setting, for a name that is there and for one too
   many. */
static inline bool allow_setting(Allowed *a, const char *name) {
  if (a->settings == SETTINGS_ALLOWED || setting_allowed(a, name) ||
      !is_setting((const unsigned char *)name, strlen(name)))
    return false;
  a->setting[a->settings++] = name;
  return true;
}
/* The functions for what is permitted, which read `allowed` in each call. */
Ambient host_facts(const Allowed *);
#endif

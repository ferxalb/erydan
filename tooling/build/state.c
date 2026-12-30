/* What ery-build recorded of earlier runs, in `state` in the output directory.
   It is derived and only ever makes a build leave something out: whatever does
   not read back as it was written is dropped as a whole, and everything is made
   again. It authenticates nothing. Who may write the output directory could
   write the products as well, which is why only its owner may. */
#include "build.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HEAD "erydan-build 1\n"
static bool hexadecimal(const char *s, Digest *d) {
  *d = (Digest){{0}};
  for (unsigned k = 0; k < 64; k++) {
    const char c = s[k];
    const int v = c >= '0' && c <= '9'   ? c - '0'
                  : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                         : -1;
    if (v < 0)
      return false;
    d->w[k / 16] = d->w[k / 16] << 4 | (uint64_t)v;
  }
  return true;
}
/* A product that a record names must lie below the output directory. */
static bool safe(const char *path) {
  if (!strncmp(path, "@/", 2)) {
    path += 2;
    if (!*path || path[0] == '/')
      return false;
    for (const char *s = path; s; s = strchr(s, '/')) {
      if (*s == '/')
        s++;
      if (!strcmp(s, "..") || !strncmp(s, "../", 3))
        return false;
    }
  }
  return *path != 0;
}
/* A line `TAG PATH` or `TAG DIGEST PATH`. */
static bool entry(Build *b, char *line, bool product, Seen *seen) {
  if (strlen(line) < 66 || line[64] != ' ' || !hexadecimal(line, &seen->digest))
    return false;
  const char *path = line + 65;
  if (!safe(path) || (product && strncmp(path, "@/", 2)))
    return false;
  if (b->npaths == PATHS || strlen(path) >= ARENA - b->used)
    return false;
  seen->path = path_of(b, path);
  return true;
}
static bool tool_line(char *line, Tool *t) {
  int at = 0;
  if (sscanf(line, "%lld %lld %lld %n", &t->size, &t->seconds, &t->nanoseconds,
             &at) != 3 ||
      !at || line[at] != '/' || strlen(line + at) >= sizeof t->path)
    return false;
  strcpy(t->path, line + at);
  return true;
}
static bool text_line(const char *line, char *to) {
  if (strlen(line) >= 1024)
    return false;
  strcpy(to, line);
  return true;
}
static bool parse(Build *b, char *text) {
  Toolchain *t = &b->tools;
  Record *r = NULL;
  unsigned tools = 0;
  for (char *line = text, *end; (end = strchr(line, '\n')); line = end + 1) {
    *end = 0;
    if (!line[0] || line[1] != ' ')
      return false;
    char *rest = line + 2;
    switch (line[0]) {
    case 'c':
      tools += tool_line(rest, &t->cc);
      break;
    case 'a':
      tools += tool_line(rest, &t->ar);
      break;
    case 'l':
      tools += tool_line(rest, &t->ld);
      break;
    case 's':
      tools += text_line(rest, t->sdk);
      break;
    case 'x':
      tools += text_line(rest, t->selected);
      break;
    case 'd':
      tools += text_line(rest, t->developer);
      break;
    case 'k':
      tools += strlen(rest) == 64 && hexadecimal(rest, &t->sdk_settings);
      break;
    case 'r': {
      Seen name;
      if (b->nrecords == ACTIONS || !entry(b, rest, true, &name))
        return false;
      r = &b->record[b->nrecords++];
      *r = (Record){.name = name.path, .rule = name.digest, .in = b->nseen};
      break;
    }
    case 'i':
    case 'o': {
      const bool made = line[0] == 'o';
      if (!r || b->nseen == INPUTS || (!made && r->nout) ||
          !entry(b, rest, made, &b->seen[b->nseen]))
        return false;
      b->nseen++;
      if (made)
        r->nout++;
      else
        r->nin++;
      break;
    }
    default:
      return false;
    }
  }
  b->have_tools = tools == 7;
  return true;
}
void load_state(Build *b) {
  char path[4096];
  size_t n;
  snprintf(path, sizeof path, "%s/state", b->out);
  char *text = (char *)load(path, STATE_BYTES, &n);
  /* The last line is the digest of what stands before it, so that a file that
     was cut or damaged says nothing. */
  Digest stated, found;
  const size_t tail = 2 + 64 + 1;
  if (text && n > sizeof HEAD - 1 + tail &&
      !memcmp(text, HEAD, sizeof HEAD - 1) &&
      !memcmp(text + n - tail, "= ", 2) &&
      hexadecimal(text + n - tail + 2, &stated)) {
    found = digest_of(text, n - tail);
    text[n - tail] = 0;
    if (strlen(text) == n - tail && !memcmp(&found, &stated, sizeof found) &&
        !parse(b, text + sizeof HEAD - 1)) {
      b->nrecords = b->nseen = 0;
      b->have_tools = false;
      memset(&b->tools, 0, sizeof b->tools);
    }
  }
  free(text);
}
typedef struct {
  char *at;
  size_t used;
  bool full;
} Text;
__attribute__((format(printf, 2, 3))) static void say(Text *t,
                                                      const char *format, ...) {
  va_list args;
  va_start(args, format);
  const int n = vsnprintf(t->at + t->used, STATE_BYTES - t->used, format, args);
  va_end(args);
  if (n < 0 || (size_t)n >= STATE_BYTES - t->used)
    t->full = true;
  else
    t->used += (size_t)n;
}
static void digest_line(Text *t, char tag, const Digest *d, const char *path) {
  say(t, "%c %016" PRIx64 "%016" PRIx64 "%016" PRIx64 "%016" PRIx64 "%s%s\n",
      tag, d->w[0], d->w[1], d->w[2], d->w[3], path ? " " : "",
      path ? path : "");
}
static void tool_says(Text *t, char tag, const Tool *tool) {
  say(t, "%c %lld %lld %lld %s\n", tag, tool->size, tool->seconds,
      tool->nanoseconds, tool->path);
}
bool save_state(Build *b) {
  Text t = {.at = malloc(STATE_BYTES)};
  if (!t.at)
    return failed("no memory", "state");
  say(&t, "%s", HEAD);
  if (b->have_tools) {
    tool_says(&t, 'c', &b->tools.cc);
    tool_says(&t, 'a', &b->tools.ar);
    tool_says(&t, 'l', &b->tools.ld);
    say(&t, "s %s\nx %s\nd %s\n", b->tools.sdk, b->tools.selected,
        b->tools.developer);
    digest_line(&t, 'k', &b->tools.sdk_settings, NULL);
  }
  for (uint32_t k = 0; k < b->nrecords; k++) {
    const Record *r = &b->record[k];
    digest_line(&t, 'r', &r->rule, b->path[r->name]);
    for (uint32_t j = 0; j < r->nin + r->nout; j++) {
      const Seen *s = &b->seen[r->in + j];
      digest_line(&t, j < r->nin ? 'i' : 'o', &s->digest, b->path[s->path]);
    }
  }
  const Digest d = digest_of(t.at, t.used);
  digest_line(&t, '=', &d, NULL);
  char path[4096];
  snprintf(path, sizeof path, "%s/state", b->out);
  const bool ok = !t.full && store(b, path, t.at, t.used);
  free(t.at);
  return ok;
}

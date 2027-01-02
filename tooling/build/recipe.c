/* Makes the graph from product.txt and what it includes. The files are of the
   sources that are being built and are trusted as those are; every count is
   still held to its bound. */
#include "build.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LINES = 1024, TOKENS = 64, FLAGS = 64 };
typedef struct {
  const char *group, *path;
} Member;
typedef struct {
  const char *wrapper, *root;
  const char *module[8];
  unsigned nmodules;
  uint32_t action;
} Part;
typedef struct {
  const char *who, *value;
  bool define;
} Flag;
typedef struct {
  const char *name, *member[TOKENS];
  unsigned nmembers;
  bool archive;
} Product;
/* A file of C that holds files as bytes. With `as` its compile has the settings
   of that group and it holds the files of the `starter` lines, and otherwise
   the standard library. */
typedef struct {
  const char *group, *out, *in, *as;
} Template;
typedef struct {
  Member source[LINES];
  Member starter[TOKENS];
  Template template[2];
  unsigned nstarters, ntemplates;
  Part part[FLAGS];
  Flag flag[FLAGS];
  Product product[16];
  unsigned nsources, nparts, nflags, nproducts, nstd, ngoals;
  const char *cflag[TOKENS], *std[TOKENS], *goal[16];
  unsigned ncflags, nframeworks, nlibraries;
  const char *framework[16], *library[16], *apart;
  const char *version, *keys, *maker;
  char version_text[32], keys_text[320];
} Recipe;

const char *keep(Build *b, const char *text, size_t n) {
  if (n >= ARENA - b->used) {
    failed("too many names", "recipe");
    exit(2);
  }
  char *at = b->arena + b->used;
  memcpy(at, text, n);
  at[n] = 0;
  b->used += n + 1;
  return at;
}
uint32_t path_of(Build *b, const char *path) {
  for (uint32_t k = 0; k < b->npaths; k++)
    if (!strcmp(b->path[k], path))
      return k;
  if (b->npaths == PATHS) {
    failed("too many files", "recipe");
    exit(2);
  }
  b->path[b->npaths] = keep(b, path, strlen(path));
  return b->npaths++;
}
static bool read_version(Recipe *r, const char *text) {
  static const char head[] = "project(erydan VERSION ";
  const char *at = strstr(text, head);
  if (!at)
    return false;
  at += sizeof head - 1;
  const size_t n = strspn(at, "0123456789.");
  if (!n || n >= sizeof r->version_text)
    return false;
  memcpy(r->version_text, at, n);
  return true;
}
/* As cmake/identity.cmake reads them. */
static bool read_keys(Recipe *r, char *text) {
  size_t used = 0;
  for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
    if (!strncmp(line, "untrusted comment: ", 19))
      continue;
    if (strlen(line) != 56 || strncmp(line, "RW", 2) ||
        strspn(line, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
                     "0123456789+/") != 56 ||
        used + 57 >= 229)
      return false;
    used += (size_t)snprintf(r->keys_text + used, sizeof r->keys_text - used,
                             "%s ", line);
  }
  return true;
}
static bool read_lines(Build *, Recipe *, const char *file, unsigned depth);
/* Whether a line holds here, without the word that says where it does. */
static bool of_this_host(const Build *b, char **line) {
  static const char *const words[] = {"macos ", "linux ", "openssl "};
  const bool holds[] = {b->macos, !b->macos, b->openssl};
  for (unsigned k = 0; k < 3; k++)
    if (!strncmp(*line, words[k], strlen(words[k]))) {
      *line += strlen(words[k]);
      return holds[k];
    }
  return true;
}
static bool one_line(Build *b, Recipe *r, char *line, unsigned depth) {
  char *token[TOKENS];
  unsigned n = 0;
  if (!of_this_host(b, &line))
    return true;
  /* The value of a definition is the rest of the line, blanks and all. */
  if (!strncmp(line, "define ", 7)) {
    char *who = line + 7, *value = strchr(who, ' ');
    if (!value || r->nflags == FLAGS)
      return false;
    *value++ = 0;
    r->flag[r->nflags++] =
        (Flag){keep(b, who, strlen(who)), keep(b, value, strlen(value)), true};
    return true;
  }
  for (char *s = strtok(line, " \t"); s; s = strtok(NULL, " \t")) {
    if (n == TOKENS)
      return false;
    token[n++] = (char *)keep(b, s, strlen(s));
  }
  if (!n)
    return true;
  const char *verb = token[0];
  if (!strcmp(verb, "include") && n == 2)
    return depth < 2 && read_lines(b, r, token[1], depth + 1);
  if (!strcmp(verb, "source") && n == 3 && r->nsources < LINES) {
    r->source[r->nsources++] = (Member){token[1], token[2]};
    return true;
  }
  if (!strcmp(verb, "part") && n >= 3 && n <= 10 && r->nparts < FLAGS) {
    Part *p = &r->part[r->nparts++];
    p->wrapper = token[1];
    p->root = token[2];
    for (unsigned k = 3; k < n; k++)
      p->module[p->nmodules++] = token[k];
    return true;
  }
  if (!strcmp(verb, "std")) {
    for (unsigned k = 1; k < n; k++)
      r->std[r->nstd++ % TOKENS] = token[k];
    return r->nstd <= TOKENS;
  }
  if (!strcmp(verb, "cflags")) {
    for (unsigned k = 1; k < n && r->ncflags < TOKENS; k++)
      r->cflag[r->ncflags++] = token[k];
    return true;
  }
  if (!strcmp(verb, "flags") && n == 3 && r->nflags < FLAGS) {
    r->flag[r->nflags++] = (Flag){token[1], token[2], false};
    return true;
  }
  if (!strcmp(verb, "starter") && n == 3 && r->nstarters < TOKENS) {
    r->starter[r->nstarters++] = (Member){token[1], token[2]};
    return true;
  }
  if (!strcmp(verb, "template") && (n == 4 || n == 5) && r->ntemplates < 2) {
    r->template[r->ntemplates++] =
        (Template){token[1], token[2], token[3], n == 5 ? token[4] : NULL};
    return true;
  }
  if (!strcmp(verb, "version") && n == 2) {
    r->version = token[1];
    return true;
  }
  if (!strcmp(verb, "keys") && n == 2) {
    r->keys = token[1];
    return true;
  }
  if (!strcmp(verb, "maker") && n == 2) {
    r->maker = token[1];
    return true;
  }
  if ((!strcmp(verb, "program") || !strcmp(verb, "archive")) && n >= 3 &&
      r->nproducts < 16) {
    Product *p = &r->product[r->nproducts++];
    p->name = token[1];
    p->archive = verb[0] == 'a';
    for (unsigned k = 2; k < n; k++)
      p->member[p->nmembers++] = token[k];
    return true;
  }
  if (!strcmp(verb, "frameworks")) {
    if (n - 1 > 16 - r->nframeworks)
      return false;
    for (unsigned k = 1; k < n; k++)
      r->framework[r->nframeworks++] = token[k];
    return true;
  }
  if (!strcmp(verb, "libraries")) {
    if (n - 1 > 16 - r->nlibraries)
      return false;
    for (unsigned k = 1; k < n; k++)
      r->library[r->nlibraries++] = token[k];
    return true;
  }
  if (!strcmp(verb, "apart") && n == 2 && !r->apart) {
    r->apart = token[1];
    return true;
  }
  if (!strcmp(verb, "goal")) {
    if (n - 1 > 16 - r->ngoals)
      return false;
    for (unsigned k = 1; k < n; k++)
      r->goal[r->ngoals++] = token[k];
    return true;
  }
  return false;
}
static bool read_lines(Build *b, Recipe *r, const char *file, unsigned depth) {
  char path[4096];
  size_t n;
  unsigned char *text = resolve(b, file, path) ? load(path, 1 << 16, &n) : NULL;
  if (!text)
    return failed("cannot be read", file);
  bool ok = true;
  char *at = (char *)text;
  while (ok && at) {
    char *end = strchr(at, '\n');
    if (end)
      *end = 0;
    if (*at != '#')
      ok = one_line(b, r, at, depth);
    at = end ? end + 1 : NULL;
  }
  free(text);
  return ok || failed("has a line that is not understood", file);
}
/* The value of a flag or definition with what @name@ stands for. */
static const char *filled(Build *b, const Recipe *r, const char *value,
                          const char *before) {
  char text[1024];
  size_t used = (size_t)snprintf(text, sizeof text, "%s", before);
  while (*value && used + 1 < sizeof text) {
    const char *with = NULL;
    size_t skip = 0;
    if (!strncmp(value, "@arch@", 6))
      with = b->arch, skip = 6;
    else if (!strncmp(value, "@target@", 8))
      with = b->target, skip = 8;
    else if (!strncmp(value, "@version@", 9))
      with = r->version_text, skip = 9;
    else if (!strncmp(value, "@keys@", 6))
      with = r->keys_text, skip = 6;
    if (with) {
      used += (size_t)snprintf(text + used, sizeof text - used, "%s", with);
      value += skip;
    } else {
      text[used++] = *value++;
    }
  }
  return keep(b, text, used < sizeof text ? used : sizeof text - 1);
}
static bool add_word(Build *b, const char *word) {
  if (b->nwords == WORDS)
    return false;
  b->words[b->nwords++] = word;
  return true;
}
static bool add_input(Build *b, uint32_t path) {
  if (b->ninputs == INPUTS)
    return false;
  b->inputs[b->ninputs++] = path;
  return true;
}
static Action *add_action(Build *b, Kind kind) {
  if (b->nactions == ACTIONS)
    return NULL;
  Action *a = &b->action[b->nactions++];
  *a = (Action){.kind = kind, .in = b->ninputs, .flag = b->nwords};
  return a;
}
static bool input(Build *b, Action *a, const char *path) {
  a->nin++;
  return add_input(b, path_of(b, path));
}
static void output(Build *b, Action *a, const char *path) {
  a->out[a->nout++] = path_of(b, path);
}
/* Whether `name` is one of the comma-separated names of `who`. */
static bool among(const char *who, const char *name) {
  const size_t n = strlen(name);
  for (const char *s = who; s; s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL)
    if (!strncmp(s, name, n) && (s[n] == ',' || !s[n]))
      return true;
  return false;
}
static const Part *part_of(const Recipe *r, const char *wrapper) {
  for (unsigned k = 0; k < r->nparts; k++)
    if (!strcmp(r->part[k].wrapper, wrapper))
      return &r->part[k];
  return NULL;
}
/* The compile of a source, made once however many programs have it, and once
   more for the group that is apart. */
static bool compile_of(Build *b, const Recipe *r, const char *source,
                       const char *group, uint32_t *object) {
  char name[1024];
  const bool product = !strncmp(source, "@/", 2);
  const bool apart = r->apart && !strcmp(r->apart, group);
  snprintf(name, sizeof name, "@/obj/%s%s%s.o", apart ? group : "",
           apart ? "/" : "", product ? source + 2 : source);
  const uint32_t before = b->npaths;
  *object = path_of(b, name);
  if (*object < before)
    return true;
  Action *a = add_action(b, COMPILE);
  if (!a || !input(b, a, source))
    return false;
  output(b, a, name);
  const Part *p = part_of(r, source);
  if (p) {
    snprintf(name, sizeof name, "@/made/%s_part.h", p->root);
    if (!input(b, a, name) || !add_word(b, "-DERYDAN_NATIVE_PARTS"))
      return false;
  }
  for (unsigned k = 0; k < r->nflags; k++) {
    const Flag *f = &r->flag[k];
    if (!among(f->who, group) && !among(f->who, source))
      continue;
    if (!add_word(b, filled(b, r, f->value, f->define ? "-D" : "")))
      return false;
  }
  a->nflag = b->nwords - a->flag;
  return true;
}
typedef struct {
  uint32_t path[LINES];
  unsigned n;
} Objects;
static bool take(Build *b, const Recipe *r, Objects *o, const char *source,
                 const char *group) {
  if (o->n + 2 > LINES || !compile_of(b, r, source, group, &o->path[o->n]))
    return false;
  o->n++;
  const Part *p = part_of(r, source);
  if (p) {
    char name[1024];
    snprintf(name, sizeof name, "@/made/%s_part.o", p->root);
    o->path[o->n++] = path_of(b, name);
  }
  return true;
}
static bool members(Build *b, const Recipe *r, const Product *p, Objects *o) {
  for (unsigned k = 0; k < p->nmembers; k++) {
    const char *member = p->member[k];
    const Template *t = NULL;
    for (unsigned j = 0; j < r->ntemplates; j++)
      if (!strcmp(member, r->template[j].group))
        t = &r->template[j];
    if (t) {
      char name[1024];
      snprintf(name, sizeof name, "@/made/%s", t->out);
      if (!take(b, r, o, keep(b, name, strlen(name)), t->as ? t->as : member))
        return false;
      continue;
    }
    if (!strncmp(member, "@/", 2)) {
      if (o->n == LINES)
        return false;
      o->path[o->n++] = path_of(b, member);
      continue;
    }
    if (strchr(member, '/')) {
      if (!take(b, r, o, member, "builder"))
        return false;
      continue;
    }
    bool any = false;
    for (unsigned j = 0; j < r->nsources; j++)
      if (!strcmp(r->source[j].group, member)) {
        any = true;
        if (!take(b, r, o, r->source[j].path, member))
          return false;
      }
    if (!any)
      return failed("no source of this group", member);
  }
  return true;
}
static bool graph_of(Build *b, Recipe *r) {
  char path[1024];
  for (unsigned t = 0; t < r->ntemplates; t++) {
    const Template *made = &r->template[t];
    Action *a = add_action(b, TEMPLATE);
    if (!a || !input(b, a, made->in))
      return false;
    for (unsigned k = 0; k < (made->as ? r->nstarters : r->nstd); k++) {
      const char *name = made->as ? r->starter[k].group : r->std[k];
      if (made->as)
        snprintf(path, sizeof path, "%s", r->starter[k].path);
      else
        snprintf(path, sizeof path, "compiler/std/%s.ery", name);
      if (!input(b, a, path) || !add_word(b, name))
        return false;
    }
    a->nflag = b->nwords - a->flag;
    snprintf(path, sizeof path, "@/made/%s", made->out);
    output(b, a, path);
  }
  for (unsigned k = 0; k < r->nparts; k++) {
    const Part *p = &r->part[k];
    Action *a = add_action(b, PART);
    char maker[1024];
    snprintf(maker, sizeof maker, "@/%s", r->maker);
    if (!a || !input(b, a, b->maker ? b->maker : maker))
      return false;
    for (unsigned j = 0; j <= p->nmodules; j++) {
      snprintf(path, sizeof path, "tooling/erydan/%s.ery",
               j ? p->module[j - 1] : p->root);
      if (!input(b, a, path))
        return false;
    }
    if (!add_word(b, b->target))
      return false;
    a->nflag = 1;
    snprintf(path, sizeof path, "@/made/%s_part.o", p->root);
    output(b, a, path);
    snprintf(path, sizeof path, "@/made/%s_part.h", p->root);
    output(b, a, path);
  }
  for (unsigned k = 0; k < r->nproducts; k++) {
    const Product *p = &r->product[k];
    Objects o = {.n = 0};
    if (!members(b, r, p, &o))
      return false;
    Action *a = add_action(b, p->archive ? ARCHIVE : LINK);
    if (!a)
      return false;
    for (unsigned j = 0; j < o.n; j++) {
      a->nin++;
      if (!add_input(b, o.path[j]))
        return false;
    }
    bool network = false;
    for (unsigned j = 0; j < p->nmembers; j++)
      network |= !strcmp(p->member[j], "@/libery_netx.a");
    for (unsigned j = 0; !p->archive && network && j < r->nframeworks; j++)
      if (!add_word(b, "-framework") || !add_word(b, r->framework[j]))
        return false;
    for (unsigned j = 0; !p->archive && network && j < r->nlibraries; j++)
      if (!add_word(b, filled(b, r, r->library[j], "-l")))
        return false;
    a->nflag = b->nwords - a->flag;
    snprintf(path, sizeof path, "@/%s", p->name);
    output(b, a, path);
  }
  for (unsigned k = 0; k < r->ngoals; k++) {
    snprintf(path, sizeof path, "@/%s", r->goal[k]);
    b->goal[b->ngoals++] = path_of(b, path);
  }
  return true;
}
bool read_recipe(Build *b, const char *file) {
  Recipe *r = calloc(1, sizeof *r);
  if (!r)
    return failed("no memory", file);
  bool ok = read_lines(b, r, file, 0);
  char path[4096];
  size_t n;
  if (ok && r->version) {
    unsigned char *text =
        resolve(b, r->version, path) ? load(path, 1 << 20, &n) : NULL;
    ok = text && read_version(r, (char *)text);
    free(text);
    ok = ok || failed("has no version", r->version);
  }
  if (ok && r->keys && resolve(b, r->keys, path)) {
    /* Without the file the driver has no key and refuses to update. */
    unsigned char *text = load(path, 1 << 14, &n);
    ok = !text || read_keys(r, (char *)text) || failed("not keys", r->keys);
    free(text);
  }
  if (ok && b->maker)
    r->maker = "";
  ok = ok && (graph_of(b, r) || failed("has no graph", file));
  /* The flags of every compile come last. */
  b->cflag = b->nwords;
  for (unsigned j = 0; ok && j < r->ncflags; j++)
    ok = add_word(b, r->cflag[j]);
  b->ncflag = b->nwords - b->cflag;
  free(r);
  return ok;
}

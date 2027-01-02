/* Carries out the graph. What runs, in which order and why is decided by the
   planner, tooling/erydan/plan.ery: here are the digests that it compares and
   the actions that it asks for.

   The planner takes actions numbered 0 to n - 1, and the actions that `k`
   needs as deps[start[k]..start[k + 1]].
     plan_order writes every action that a goal needs, each after all that it
       needs, and gives how many. With a cycle it gives n + 1 + an action on
       it, and with rows that are no graph 2 * n + 1. `mark` starts as zeros.
     plan_stale takes what was recorded and what is there: four words for the
       rule, four for each input and four for each of the last `outputs`
       products. A digest of zeros is a file that is not there. It gives 0 for
       nothing to do, 1 never ran, 2 rule changed, 3 an input, 4 a product.
     plan_reach takes 1 for each action that has to run and gives 2 to each
       that needs one of those, which runs only if a product that it reads
       turns out different. It is what --plan shows. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include "build.h"
#include "plan_part.h"

#include "part.h" /* behind the header of a part, which names EryTrap */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define NONE UINT32_MAX
enum { ARG_BYTES = 1 << 17 };
typedef struct {
  char *arg[MOST_ARGS + 1];
  char bytes[ARG_BYTES];
  unsigned n;
  size_t used;
  bool full;
} Args;
__attribute__((format(printf, 2, 3))) static void add(Args *a,
                                                      const char *format, ...) {
  va_list list;
  va_start(list, format);
  const int n =
      vsnprintf(a->bytes + a->used, ARG_BYTES - a->used, format, list);
  va_end(list);
  if (n < 0 || (size_t)n >= ARG_BYTES - a->used || a->n == MOST_ARGS) {
    a->full = true;
    return;
  }
  a->arg[a->n++] = a->bytes + a->used;
  a->arg[a->n] = NULL;
  a->used += (size_t)n + 1;
}
/* A file of the graph as a tool gets it, which runs among the sources. */
static void add_path(Args *a, const Build *b, uint32_t path, const char *out) {
  const char *s = b->path[path];
  if (!strncmp(s, "@/", 2))
    add(a, "%s/%s", out, s + 2);
  else
    add(a, "%s", s);
}
static const char *base_name(const char *path) {
  const char *slash = strrchr(path, '/');
  return slash ? slash + 1 : path;
}
/* The command of an action, with these names for the three directories. With
   names that stand for them it is what the rule of the action is made of. */
static void command(const Build *b, const Action *x, const char *root,
                    const char *out, const char *work, Args *a) {
  a->n = 0;
  a->used = 0;
  a->full = false;
  a->arg[0] = NULL;
  const uint32_t *in = b->inputs + x->in;
  const char *const *flag = b->words + x->flag;
  const char *first = base_name(b->path[x->out[0]]);
  switch (x->kind) {
  case COMPILE:
    add(a, "%s", b->tools.cc.path);
    if (b->macos) {
      add(a, "-isysroot");
      add(a, "%s", b->tools.sdk);
    }
    for (uint32_t k = 0; k < b->ncflag; k++)
      add(a, "%s", b->words[b->cflag + k]);
    add(a, "-ffile-prefix-map=%s=.", root);
    add(a, "-Iinclude");
    add(a, "-Icompiler");
    add(a, "-Itooling/erydan");
    add(a, "-I%s/made", out);
    for (uint32_t k = 0; k < x->nflag; k++)
      add(a, "%s", flag[k]);
    add(a, "-MMD");
    add(a, "-MF");
    add(a, "%s/dep", work);
    add(a, "-c");
    add_path(a, b, in[0], out);
    add(a, "-o");
    add(a, "%s/%s", work, first);
    break;
  case LINK:
    add(a, "%s", b->tools.cc.path);
    if (b->macos) {
      add(a, "-isysroot");
      add(a, "%s", b->tools.sdk);
    }
    add(a, "-O3");
    if (b->macos) {
      add(a, "-Wl,-search_paths_first");
      add(a, "-Wl,-headerpad_max_install_names");
    }
    for (uint32_t k = 0; k < x->nin; k++)
      add_path(a, b, in[k], out);
    for (uint32_t k = 0; k < x->nflag; k++)
      add(a, "%s", flag[k]);
    add(a, "-o");
    add(a, "%s/%s", work, first);
    break;
  case ARCHIVE:
    add(a, "%s", b->tools.ar.path);
    /* Objects of one name are all kept, as CMake keeps them. With D no time and
       no user gets into the archive, which ZERO_AR_DATE says on macOS. */
    add(a, "qcs%s", b->macos ? "" : "D");
    add(a, "%s/%s", work, first);
    for (uint32_t k = 0; k < x->nin; k++)
      add_path(a, b, in[k], out);
    break;
  case PART:
    add_path(a, b, in[0], out);
    add(a, "--native");
    add(a, "%s", flag[0]);
    add(a, "%s/%s", work, first);
    add(a, "%s/%s", work, base_name(b->path[x->out[1]]));
    for (uint32_t k = 1; k < x->nin; k++)
      add_path(a, b, in[k], out);
    break;
  case TEMPLATE:
    add(a, "template 1");
    for (uint32_t k = 0; k < x->nflag; k++)
      add(a, "%s", flag[k]);
    break;
  }
}
/* The C of the standard library, as configure_file of CMake makes it: each
   @NAME_BYTES@ is the bytes of compiler/std/NAME.ery. */
static bool fill_template(Build *b, const Action *x, const char *to) {
  char path[4096];
  size_t n;
  unsigned char *in = resolve(b, b->path[b->inputs[x->in]], path)
                          ? load(path, FILE_BYTES, &n)
                          : NULL;
  FILE *out = in ? fopen(to, "wbx") : NULL;
  bool ok = out != NULL;
  for (const char *s = (const char *)in; ok && *s;) {
    uint32_t k = 0;
    for (; *s == '@' && k < x->nflag; k++) {
      const char *name = b->words[x->flag + k];
      const size_t length = strlen(name);
      if (!strncmp(s + 1, name, length) &&
          !strncmp(s + 1 + length, "_BYTES@", 7))
        break;
    }
    if (*s != '@' || k == x->nflag) {
      ok = fputc(*s++, out) != EOF;
      continue;
    }
    size_t size;
    unsigned char *bytes = resolve(b, b->path[b->inputs[x->in + 1 + k]], path)
                               ? load(path, FILE_BYTES, &size)
                               : NULL;
    ok = bytes != NULL;
    for (size_t j = 0; ok && j < size; j++)
      ok = fprintf(out, "0x%02x,", bytes[j]) > 0;
    free(bytes);
    s += 1 + strlen(b->words[x->flag + k]) + 7;
  }
  if (out && fclose(out))
    ok = false;
  free(in);
  return ok || failed("cannot be made", b->path[x->out[0]]);
}
static Digest digest(Build *b, uint32_t path) {
  if (!b->read[path]) {
    char host[4096];
    b->digest[path] = (Digest){{0}};
    if (resolve(b, b->path[path], host))
      b->digest[path] = file_digest(host);
    b->read[path] = true;
  }
  return b->digest[path];
}
static bool absent(const Digest *d) {
  return !(d->w[0] | d->w[1] | d->w[2] | d->w[3]);
}
static Record *record_of(Build *b, uint32_t name) {
  for (uint32_t k = 0; k < b->nrecords; k++)
    if (b->record[k].name == name)
      return &b->record[k];
  return NULL;
}
static void put_digest(uint64_t *to, size_t *n, Digest d) {
  memcpy(to + *n, d.w, sizeof d.w);
  *n += 4;
}
typedef struct {
  Args args;
  uint64_t then[4 * 1024], now[4 * 1024];
  uint32_t start[ACTIONS + 1], deps[INPUTS], goals[ACTIONS];
  uint32_t mark[ACTIONS], stack[ACTIONS], cursor[ACTIONS], order[ACTIONS];
  uint32_t dirty[ACTIONS], producer[PATHS];
  Digest rule;
  char depfile[1 << 16];
} Plan;
/* The reason, as plan_stale numbers it, or NONE if an input is missing. */
static uint32_t stale(Build *b, Plan *w, const Action *x) {
  for (uint32_t k = 0; k < x->nin; k++) {
    const uint32_t path = b->inputs[x->in + k];
    const Digest d = digest(b, path);
    if (absent(&d) && w->producer[path] == NONE) {
      failed("a file that the build needs is missing", b->path[path]);
      return NONE;
    }
  }
  command(b, x, "@root", "@out", "@work", &w->args);
  /* The command and the names of what goes in and comes out, one by one. */
  size_t used = w->args.used;
  char *text = w->args.bytes;
  for (uint32_t k = 0; k < x->nin + x->nout; k++) {
    const char *name =
        b->path[k < x->nin ? b->inputs[x->in + k] : x->out[k - x->nin]];
    const size_t n = strlen(name) + 1;
    if (n > ARG_BYTES - used) {
      w->args.full = true;
      break;
    }
    memcpy(text + used, name, n);
    used += n;
  }
  if (x->kind == COMPILE || x->kind == LINK || x->kind == ARCHIVE) {
    char tools[512];
    const Toolchain *t = &b->tools;
    const int n =
        snprintf(tools, sizeof tools,
                 "%lld %lld %lld %lld %lld %lld %lld %lld %lld %016llx%016llx",
                 t->cc.size, t->cc.seconds, t->cc.nanoseconds, t->ar.size,
                 t->ar.seconds, t->ar.nanoseconds, t->ld.size, t->ld.seconds,
                 t->ld.nanoseconds, (unsigned long long)t->sdk_settings.w[0],
                 (unsigned long long)t->sdk_settings.w[1]);
    if (n > 0 && (size_t)n < sizeof tools && (size_t)n < ARG_BYTES - used) {
      memcpy(text + used, tools, (size_t)n);
      used += (size_t)n;
    } else {
      w->args.full = true;
    }
  }
  if (w->args.full) {
    failed("the command is too long", b->path[x->out[0]]);
    return NONE;
  }
  w->rule = digest_of(text, used);
  const Record *r = record_of(b, x->out[0]);
  size_t then = 0, now = 0;
  put_digest(w->now, &now, w->rule);
  if (r && r->nout == x->nout && r->nin + r->nout < 1023) {
    put_digest(w->then, &then, r->rule);
    for (uint32_t k = 0; k < r->nin + r->nout; k++) {
      const Seen *s = &b->seen[r->in + k];
      put_digest(w->then, &then, s->digest);
      put_digest(w->now, &now, digest(b, s->path));
    }
  }
  uint64_t reason = 0;
  ran(ery_plan_stale(w->then, then, w->now, now, x->nout, &reason));
  return (uint32_t)reason;
}
/* What was modified while the tool ran may not be what the tool read. */
static bool newer(const Build *b, uint32_t path, struct timespec since) {
  char host[4096];
  struct stat st;
  if (!resolve(b, b->path[path], host) || stat(host, &st))
    return true;
#ifdef __APPLE__
  const struct timespec at = st.st_mtimespec;
#else
  const struct timespec at = st.st_mtim;
#endif
  return at.tv_sec > since.tv_sec ||
         (at.tv_sec == since.tv_sec && at.tv_nsec >= since.tv_nsec);
}
static bool keep_input(Build *b, uint32_t path, Digest d) {
  if (b->nseen == INPUTS)
    return failed("too many inputs", b->path[path]);
  b->seen[b->nseen++] = (Seen){path, d};
  return true;
}
/* The headers that the compiler says it read, beside those of the recipe. */
static bool discovered(Build *b, Plan *w, const Action *x,
                       struct timespec since, uint32_t *count) {
  char host[4096];
  snprintf(host, sizeof host, "%s/dep", b->scratch);
  size_t n;
  char *text = (char *)load(host, sizeof w->depfile - 1, &n);
  if (!text)
    return failed("the compiler named no inputs", b->path[x->out[0]]);
  const char *s = strstr(text, ": ");
  const size_t outlen = strlen(b->out), rootlen = strlen(b->root);
  bool ok = s != NULL;
  for (s = ok ? s + 2 : ""; ok && *s;) {
    if (*s == ' ' || *s == '\n' || (*s == '\\' && s[1] == '\n')) {
      s++;
      continue;
    }
    char name[4096];
    size_t m = 0;
    while (*s && *s != ' ' && *s != '\n' && m + 3 < sizeof name) {
      if (*s == '\\' && s[1] == '\n')
        break;
      if (*s == '\\' && (s[1] == ' ' || s[1] == '#' || s[1] == '\\'))
        s++;
      name[m++] = *s++;
    }
    name[m] = 0;
    char path[4100];
    if (!strncmp(name, b->out, outlen) && name[outlen] == '/')
      snprintf(path, sizeof path, "@/%s", name + outlen + 1);
    else if (!strncmp(name, b->root, rootlen) && name[rootlen] == '/')
      snprintf(path, sizeof path, "%s", name + rootlen + 1);
    else
      snprintf(path, sizeof path, "%s",
               !strncmp(name, "./", 2) ? name + 2 : name);
    const uint32_t id = path_of(b, path);
    bool known = false;
    for (uint32_t k = 0; k < x->nin; k++)
      known |= b->inputs[x->in + k] == id;
    if (known)
      continue;
    const bool before = b->read[id];
    Digest d = digest(b, id);
    if (!before && newer(b, id, since))
      d = (Digest){{0}}; /* it is looked at again next time */
    ok = keep_input(b, id, d);
    ++*count;
  }
  unlink(host);
  free(text);
  return ok;
}
static bool act(Build *b, Plan *w, const Action *x) {
  struct timespec since;
  clock_gettime(CLOCK_REALTIME, &since);
  /* As they are before the tool reads them. */
  Digest before[1024];
  if (x->nin > 1024)
    return failed("too many inputs", b->path[x->out[0]]);
  for (uint32_t k = 0; k < x->nin; k++)
    before[k] = digest(b, b->inputs[x->in + k]);
  for (uint32_t k = 0; k < x->nout; k++)
    if (!make_directories(b, b->path[x->out[k]]))
      return false;
  char made[4096], to[4096];
  if (x->kind == TEMPLATE) {
    snprintf(made, sizeof made, "%s/%s", b->scratch,
             base_name(b->path[x->out[0]]));
    if (!fill_template(b, x, made))
      return false;
  } else {
    command(b, x, b->root, b->out, b->scratch, &w->args);
    if (w->args.full || !run_tool(b, w->args.arg, NULL, 0))
      return failed(interrupted() ? "was interrupted" : "was not built",
                    b->path[x->out[0]]);
  }
  const uint32_t first = b->nseen;
  uint32_t inputs = x->nin;
  for (uint32_t k = 0; k < x->nin; k++)
    if (!keep_input(b, b->inputs[x->in + k], before[k]))
      return false;
  if (x->kind == COMPILE && !discovered(b, w, x, since, &inputs))
    return false;
  for (uint32_t k = 0; k < x->nout; k++) {
    snprintf(made, sizeof made, "%s/%s", b->scratch,
             base_name(b->path[x->out[k]]));
    if (!resolve(b, b->path[x->out[k]], to) ||
        !publish(made, to, x->kind == LINK))
      return false;
    b->read[x->out[k]] = false;
    if (!keep_input(b, x->out[k], digest(b, x->out[k])))
      return false;
  }
  Record *r = record_of(b, x->out[0]);
  if (!r) {
    if (b->nrecords == ACTIONS)
      return failed("too many records", b->path[x->out[0]]);
    r = &b->record[b->nrecords++];
  }
  *r = (Record){x->out[0], w->rule, first, inputs, x->nout};
  return true;
}
/* Removes the products of actions that the graph no longer has, so that what is
   kept does not grow with what was once built. */
static void forget(Build *b, const Plan *w) {
  uint32_t kept = 0;
  for (uint32_t k = 0; k < b->nrecords; k++) {
    const Record r = b->record[k];
    if (w->producer[r.name] != NONE) {
      b->record[kept++] = r;
      continue;
    }
    for (uint32_t j = r.nin; j < r.nin + r.nout; j++) {
      const uint32_t path = b->seen[r.in + j].path;
      char host[4096];
      if (w->producer[path] == NONE && !strncmp(b->path[path], "@/", 2) &&
          resolve(b, b->path[path], host))
        unlink(host);
    }
  }
  b->nrecords = kept;
}
/* The graph as the rows that the planner reads, and its order. */
static bool order(Build *b, Plan *w, const char *const *goals, unsigned ngoals,
                  uint64_t *count) {
  for (uint32_t k = 0; k < PATHS; k++)
    w->producer[k] = NONE;
  for (uint32_t k = 0; k < b->nactions; k++)
    for (uint32_t j = 0; j < b->action[k].nout; j++) {
      if (w->producer[b->action[k].out[j]] != NONE)
        return failed("is made twice", b->path[b->action[k].out[j]]);
      w->producer[b->action[k].out[j]] = k;
    }
  uint32_t n = 0;
  for (uint32_t k = 0; k < b->nactions; k++) {
    w->start[k] = n;
    for (uint32_t j = 0; j < b->action[k].nin; j++) {
      const uint32_t from = w->producer[b->inputs[b->action[k].in + j]];
      if (from != NONE)
        w->deps[n++] = from;
    }
  }
  w->start[b->nactions] = n;
  uint32_t wanted = 0;
  for (unsigned k = 0; k < ngoals && wanted < ACTIONS; k++) {
    char path[4096];
    snprintf(path, sizeof path, "@/%s", goals[k]);
    const uint32_t from = w->producer[path_of(b, path)];
    if (from == NONE)
      return failed("is no product of this build", goals[k]);
    w->goals[wanted++] = from;
  }
  for (uint32_t k = 0; !ngoals && k < b->ngoals; k++)
    w->goals[wanted++] = w->producer[b->goal[k]];
  memset(w->mark, 0, sizeof w->mark);
  const size_t a = b->nactions;
  ran(ery_plan_order(w->start, a + 1, w->deps, n, w->goals, wanted, w->mark, a,
                     w->stack, a, w->cursor, a, w->order, a, count));
  if (*count > a)
    return *count <= 2 * a ? failed("needs itself",
                                    b->path[b->action[*count - a - 1].out[0]])
                           : failed("has no order", "the graph");
  return true;
}
static bool say_plan(Build *b, Plan *w, uint64_t count) {
  static const char *const why[] = {"", "never built", "rule changed",
                                    "input changed", "product changed"};
  memset(w->dirty, 0, sizeof w->dirty);
  for (uint64_t k = 0; k < count; k++) {
    const uint32_t a = w->order[k];
    const uint32_t reason = stale(b, w, &b->action[a]);
    if (reason == NONE)
      return false;
    w->dirty[a] = reason ? 1 : 0;
    if (reason)
      printf("run %s: %s\n", b->path[b->action[a].out[0]] + 2, why[reason]);
  }
  uint64_t reach = 0;
  ran(ery_plan_reach(w->start, b->nactions + 1, w->deps, w->start[b->nactions],
                     w->order, (size_t)count, w->dirty, b->nactions, &reach));
  for (uint64_t k = 0; k < count; k++)
    if (w->dirty[w->order[k]] == 2)
      printf("may run %s\n", b->path[b->action[w->order[k]].out[0]] + 2);
  printf("%llu of %llu actions can be affected\n", (unsigned long long)reach,
         (unsigned long long)count);
  return true;
}
static void say_commands(Build *b, Plan *w, uint64_t count) {
  for (uint64_t k = 0; k < count; k++) {
    command(b, &b->action[w->order[k]], b->root, b->out, "@work", &w->args);
    for (unsigned j = 0; j < w->args.n; j++)
      printf("%s%s", j ? "\t" : "", w->args.arg[j]);
    printf("\n");
  }
}
bool run_graph(Build *b, const char *const *goals, unsigned ngoals, bool plan,
               bool explain) {
  Plan *w = calloc(1, sizeof *w);
  if (!w)
    return failed("no memory", "plan");
  uint64_t count = 0;
  bool ok = order(b, w, goals, ngoals, &count);
  if (ok && b->commands) {
    say_commands(b, w, count);
  } else if (ok && plan) {
    ok = say_plan(b, w, count);
  } else if (ok) {
    forget(b, w);
    for (uint64_t k = 0; ok && k < count; k++) {
      const Action *x = &b->action[w->order[k]];
      uint32_t reason = stale(b, w, x);
      if (reason && reason != NONE && !b->confirmed)
        reason = find_tools(b, true) ? stale(b, w, x) : NONE;
      if (reason == NONE || interrupted()) {
        ok = false;
      } else if (!reason) {
        b->fresh++;
      } else {
        if (explain)
          printf("run %s (%u)\n", b->path[x->out[0]] + 2, reason);
        fflush(stdout);
        ok = act(b, w, x);
        b->ran += ok;
      }
    }
  }
  free(w);
  return ok;
}

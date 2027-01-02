/* The command line, whose rules are in Erydan, against the same rules in C.
   Every sequence of a few words behind each beginning, and longer ones that a
   seed chooses, have to be taken or refused alike and mean the same. */
#include "../../driver/command.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* The target of the system that this driver was built for, whether there is a
   backend for it or not. A system that is none of these has no name, and asking
   for it says so. */
#if defined(__linux__)
#define HOST_SYSTEM "linux"
#elif defined(__APPLE__)
#define HOST_SYSTEM "macos"
#else
#define HOST_SYSTEM "other"
#endif
#if defined(__x86_64__)
#define HOST_NAME "x86_64-" HOST_SYSTEM
#elif defined(__aarch64__)
#define HOST_NAME "aarch64-" HOST_SYSTEM
#else
#define HOST_NAME "other-" HOST_SYSTEM
#endif
/* How many words permit something at k, or 0: each permission at most once, and
   the name of a setting behind its own word. */
static int permission(int argc, char **argv, int k, bool *files, bool *net,
                      bool *store, Allowed *a) {
  const char *const word = argv[k];
  if (!strcmp(word, "--allow-setting")) {
    const char *const name = k + 1 < argc ? argv[k + 1] : "";
    const size_t n = strlen(name);
    if (!n || n > 64 || (*name >= '0' && *name <= '9') ||
        strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != n ||
        !strncmp(name, "ERYDAN_", 7))
      return 0;
    for (unsigned j = 0; j < a->settings; j++)
      if (!strcmp(a->setting[j], name))
        return 0;
    a->setting[a->settings++] = name;
    return 2;
  }
  bool *which = !strcmp(word, "--allow-files")    ? files
                : !strcmp(word, "--allow-net")    ? net
                : !strcmp(word, "--allow-store")  ? store
                : !strcmp(word, "--allow-random") ? &a->random
                : !strcmp(word, "--allow-time")   ? &a->time
                                                  : NULL;
  if (!which || *which)
    return 0;
  *which = true;
  return 1;
}
/* Options after the output of a build, each at most once. Only the C compiler
   has levels. */
static bool options(int argc, char **argv, int k, Build *b) {
  bool chosen = false;
  for (int used; k < argc; k++) {
    if (!strcmp(argv[k], "--json") && !b->record)
      b->record = true;
    else if (!strcmp(argv[k], "--no-linker") && b->direct && !b->alone)
      b->alone = true;
    else if (!strcmp(argv[k], "--app") && b->mode == MODE_RESULT)
      b->mode = MODE_APPLICATION;
    else if ((used = permission(argc, argv, k, &b->files, &b->net, &b->store,
                                &b->allowed)) > 0)
      k += used - 1;
    else if (!strcmp(argv[k], "--opt") && !b->direct && !chosen &&
             k + 1 < argc) {
      chosen = true;
      ++k;
      if (!strcmp(argv[k], "0"))
        b->level = "-O0";
      else if (strcmp(argv[k], "2"))
        return false;
    } else
      return false;
  }
  return (!b->files && !b->net && !b->store && !b->allowed.random &&
          !b->allowed.time && !b->allowed.settings) ||
         b->mode == MODE_APPLICATION;
}
/* --library, --object or --dynamic, --out and a path, --header and a path, and
   maybe --json. */
static bool library(int argc, char **argv, int k, Build *b) {
  if (argc < k + 5 || strcmp(argv[k + 1], "--out") ||
      strcmp(argv[k + 3], "--header"))
    return false;
  b->object = !strcmp(argv[k], "--object");
  b->dynamic = !strcmp(argv[k], "--dynamic");
  b->out = argv[k + 2];
  b->header = argv[k + 4];
  b->record = argc == k + 6 && !strcmp(argv[k + 5], "--json");
  return argc == k + 5 || b->record;
}
/* build <file>, then a backend in full, --native, which is machine code for
   x86_64-linux on every host, or --host, which is that for the host itself.
   Then the output and the options. --app may stand before the output too, and
   permissions after it. */
static bool build(int argc, char **argv, Build *b) {
  int k = 5;
  if (argc < 4)
    return false;
  if (!strcmp(argv[3], "--native") || !strcmp(argv[3], "--host")) {
    b->direct = true;
    b->target = !strcmp(argv[3], "--host") ? HOST_NAME : "x86_64-linux";
    k = 4;
  } else if (argc < 5 || strcmp(argv[3], "--backend"))
    return false;
  else if (!strcmp(argv[4], "native")) {
    if (argc < 7 || strcmp(argv[5], "--target"))
      return false;
    b->direct = true;
    b->target = argv[6];
    k = 7;
  } else if (!strcmp(argv[4], "wasm")) {
    b->wasm = true;
    b->target = argc > 6 ? argv[6] : "";
    b->out = argc > 8 ? argv[8] : NULL;
    b->record = argc == 10 && !strcmp(argv[9], "--json");
    return (argc == 9 || b->record) && !strcmp(argv[5], "--target") &&
           !strcmp(argv[7], "--out");
  } else if (strcmp(argv[4], "c"))
    return false;
  if (argc > k && b->direct &&
      (!strcmp(argv[k], "--library") || !strcmp(argv[k], "--object") ||
       !strcmp(argv[k], "--dynamic")))
    return library(argc, argv, k, b);
  if (argc > k && !strcmp(argv[k], "--app")) {
    b->mode = MODE_APPLICATION;
    k++;
    for (int used = 1; argc > k && used; k += used)
      used = permission(argc, argv, k, &b->files, &b->net, &b->store,
                        &b->allowed);
  }
  if (argc < k + 2 || strcmp(argv[k], "--out"))
    return false;
  b->out = argv[k + 1];
  return options(argc, argv, k + 2, b);
}
/* run <file> --app, then permissions, then `--` and whatever the program is
   given. */
static bool application_run(int argc, char **argv, Request *r) {
  int k = 4;
  r->application = true;
  for (int used = 1; k < argc && used; k += used)
    used = permission(argc, argv, k, &r->files, &r->net, &r->store,
                      &r->allowed);
  if (k == argc)
    return true;
  r->arguments = argv + k + 1;
  r->count = argc - k - 1;
  return !strcmp(argv[k], "--");
}
static bool expected(int argc, char **argv, Request *r) {
  *r = (Request){.build = {.level = "-O2"}, .version = 1};
  if (argc < 4)
    return false;
  if (!strcmp(argv[1], "build"))
    return build(argc, argv, &r->build);
  bool inspects = !strcmp(argv[1], "inspect"), runs = !strcmp(argv[1], "run");
  if (runs && !strcmp(argv[3], "--app"))
    return application_run(argc, argv, r);
  if (strcmp(argv[3], "--json"))
    return false;
  if (argc == 4)
    return inspects || runs || !strcmp(argv[1], "check");
  /* Inspection stays at version 1 unless a caller asks for a later one. */
  if (argc != 6 || !inspects || strcmp(argv[4], "--schema"))
    return false;
  if (!strcmp(argv[5], "10")) {
    r->version = 10;
    return true;
  }
  if (strlen(argv[5]) != 1 || !strchr("23456789", argv[5][0]))
    return false;
  r->version = (unsigned)(argv[5][0] - '0');
  return true;
}
static bool same_text(const char *a, const char *b) {
  return a == b || (a && b && !strcmp(a, b));
}
static bool same_facts(const Allowed *a, const Allowed *b) {
  bool same = a->random == b->random && a->time == b->time &&
              a->settings == b->settings;
  for (unsigned k = 0; same && k < a->settings; k++)
    same = a->setting[k] == b->setting[k];
  return same;
}
static unsigned long tried, taken;
static void compare(int argc, char **argv) {
  Request a, b;
  const bool want = expected(argc, argv, &a);
  const bool got = read_command(argc, argv, &b);
  bool same = want == got;
  if (same && want) {
    const Build *x = &a.build, *y = &b.build;
    same = a.version == b.version && a.application == b.application &&
           a.files == b.files && a.net == b.net && a.store == b.store &&
           a.arguments == b.arguments && a.count == b.count &&
           same_text(x->out, y->out) && same_text(x->level, y->level) &&
           same_text(x->target, y->target) && same_text(x->header, y->header) &&
           x->record == y->record && x->direct == y->direct &&
           x->alone == y->alone && x->mode == y->mode && x->files == y->files &&
           x->net == y->net && x->store == y->store && x->object == y->object &&
           x->dynamic == y->dynamic && x->wasm == y->wasm &&
           same_facts(&a.allowed, &b.allowed) &&
           same_facts(&x->allowed, &y->allowed);
  }
  tried++;
  taken += want;
  if (same)
    return;
  fprintf(stderr, "expected %d, got %d:", want, got);
  for (int k = 0; k < argc; k++)
    fprintf(stderr, " %s", argv[k]);
  fputc('\n', stderr);
  exit(1);
}
static char *vocabulary[] = {
    "--json", "--app", "--allow-files", "--allow-net", "--allow-store",
    "--allow-random", "--allow-time", "--allow-setting", "PORT", "--out",
    "--opt", "--no-linker", "--library", "--object", "--dynamic", "--header",
    "--target", "--schema", "--", "wasm", "0", "2", "8", "9", "10", "", "--jso",
    "--json ", "_A9", "9A", "ERYDAN_X",
    /* 31, 32 and 33 bytes, of which the last begins like an option */
    "abcdefghijklmnopqrstuvwxyz01234", "abcdefghijklmnopqrstuvwxyz012345",
    "--out-abcdefghijklmnopqrstuvwxyz0"};
enum { SHORT = 19, ALL = sizeof vocabulary / sizeof *vocabulary, MOST = 40 };
static char *line[MOST + 1] = {"erydan"};
static void behind(int at, int more) {
  compare(at, line);
  for (int k = 0; more && k < (more > 2 ? SHORT : ALL); k++) {
    line[at] = vocabulary[k];
    behind(at + 1, more - 1);
  }
}
int main(void) {
  static char *const starts[][8] = {
      {"check", "f"}, {"inspect", "f"}, {"run", "f"}, {"other", "f"},
      {"run", "f", "--app"}, {"inspect", "f", "--json", "--schema"},
      {"build", "f"}, {"build", "f", "--native"}, {"build", "f", "--host"},
      {"build", "f", "--backend"}, {"build", "f", "--backend", "c"},
      {"build", "f", "--backend", "c", "--out", "o"},
      {"build", "f", "--native", "--out", "o"},
      {"build", "f", "--host", "--app", "--out", "o"},
      {"build", "f", "--host", "--library", "--out", "o", "--header"},
      {"build", "f", "--backend", "native", "--target"},
      {"build", "f", "--backend", "native", "--target", "t"},
      {"build", "f", "--backend", "wasm", "--target"},
      {"build", "f", "--backend", "wasm", "--target", "t", "--out"}};
  enum { STARTS = sizeof starts / sizeof *starts };
  int counts[STARTS];
  line[1] = "build", line[2] = "f", line[3] = "--native";
  for (int n = 1; n < 4; n++)
    compare(n, line);
  for (int s = 0; s < STARTS; s++) {
    for (counts[s] = 0; counts[s] < 8 && starts[s][counts[s]]; counts[s]++)
      line[1 + counts[s]] = starts[s][counts[s]];
    behind(1 + counts[s], 4);
  }
  uint32_t seed = 1;
  for (int n = 0; n < 1000000; n++) {
    int s = 0, at = 0;
    for (int k = 0; k < 2; k++) {
      seed = seed * 1103515245 + 12345;
      *(k ? &at : &s) = (int)(seed >> 16);
    }
    s %= STARTS;
    const int whole = 1 + counts[s] + at % 12;
    memcpy(line + 1, starts[s], (size_t)counts[s] * sizeof *line);
    for (int k = 1 + counts[s]; k < whole; k++) {
      seed = seed * 1103515245 + 12345;
      line[k] = vocabulary[(seed >> 16) % ((unsigned)n % 2 ? ALL : 6)];
    }
    compare(whole, line);
  }
  /* The most words that a cell is made for, and more: they are all for the
     application, or refused. */
  for (int k = 0; k < MOST; k++)
    line[k] = "x";
  line[0] = "erydan", line[1] = "run", line[3] = "--app";
  for (int n = 5; n <= MOST; n++) {
    line[4] = "x";
    compare(n, line);
    line[4] = "--";
    compare(n, line);
  }
  printf("command lines: %lu, taken: %lu\n", tried, taken);
  return taken > 1000 ? 0 : 1;
}

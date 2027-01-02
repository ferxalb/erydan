/* ery-build [--root DIR] [--out DIR] [--recipe FILE] [--maker PATH]
             [--plan] [--commands] [--explain] [GOAL...]
   Makes the product of the sources in ROOT below OUT, which only its owner may
   write. Without a goal, those of the recipe. --plan says what would run and
   runs nothing, --commands what each action would call. --maker has another
   program make the parts, for tests. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include "build.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

int main(int argc, char **argv) {
  const char *root = ".", *out = "build-native";
  const char *recipe = "tooling/build/product.txt", *maker = NULL;
  static Build b;
  const char *goals[16];
  unsigned ngoals = 0;
  bool plan = false, explain = false;
  for (int k = 1; k < argc; k++) {
    const char *a = argv[k];
    const bool more = k + 1 < argc;
    if (!strcmp(a, "--root") && more)
      root = argv[++k];
    else if (!strcmp(a, "--out") && more)
      out = argv[++k];
    else if (!strcmp(a, "--recipe") && more)
      recipe = argv[++k];
    else if (!strcmp(a, "--maker") && more)
      maker = argv[++k];
    else if (!strcmp(a, "--plan"))
      plan = true;
    else if (!strcmp(a, "--commands"))
      plan = b.commands = true;
    else if (!strcmp(a, "--explain"))
      explain = true;
    else if (a[0] != '-' && ngoals < 16)
      goals[ngoals++] = a;
    else {
      fputs("usage: ery-build [--root DIR] [--out DIR] [--recipe FILE]"
            " [--maker PATH] [--plan] [--commands] [--explain] [GOAL...]\n",
            stderr);
      return 2;
    }
  }
#if defined(__APPLE__) && defined(__x86_64__)
  b.arch = "x86_64";
  b.target = "x86_64-macos";
  b.macos = true;
#elif defined(__APPLE__) && defined(__aarch64__)
  b.arch = "arm64";
  b.target = "aarch64-macos";
  b.macos = true;
#elif defined(__linux__) && defined(__x86_64__)
  b.arch = "x86_64";
  b.target = "x86_64-linux";
#else
  failed("builds on macOS and on Linux on x86-64 only", "this host");
  return 1;
#endif
  b.openssl = has_openssl();
  watch_signals();
  char full[PATH_MAX], made_by[PATH_MAX];
  if (!realpath(root, full) || strlen(full) >= sizeof b.root)
    return !failed("is no directory of sources", root);
  memcpy(b.root, full, strlen(full) + 1);
  if (maker) {
    if (!realpath(maker, made_by))
      return !failed("cannot be used to make parts", maker);
    b.maker = made_by;
  }
  if (!read_recipe(&b, recipe))
    return 1;
  if (!open_output(&b, out)) {
    close_output(&b);
    return 1;
  }
  load_state(&b);
  bool ok =
      find_tools(&b, false) && run_graph(&b, goals, ngoals, plan, explain);
  if (!plan)
    ok = save_state(&b) && ok;
  close_output(&b);
  if (!plan && ok)
    printf("%u built, %u up to date, %u processes\n", b.ran, b.fresh,
           b.processes);
  return interrupted() ? 130 : ok ? 0 : 1;
}

#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "project.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef ERYDAN_NATIVE_PARTS
#include "manifest_part.h"
#include "part.h"
#define ASK(result, name, ...) ran(ery_manifest_##name(__VA_ARGS__, &(result)))
#else
#include "manifest_part.c"
#define ASK(result, name, ...) (result) = erydan_manifest_##name(__VA_ARGS__)
#endif
enum { MANIFEST_BYTES = 16384 };
/* The cells of `to` in the part. A text has two, its start and its end. */
enum {
  WRONG,
  NAME = 4,
  VERSION = 6,
  EDITION = 8,
  ENTRY = 10,
  TARGET = 12,
  NETWORK = 14,
  FILES = 15,
  MODULE_COUNT = 17,
  MODULE = 18,
  STORE = MODULE + 2 * CLASSIC_MODULES,
  RANDOM,
  TIME,
  SETTING_COUNT = TIME + 2,
  SETTING,
  CELLS = SETTING + 2 * SETTING_NAMES
};
static void text_of(const unsigned char *text, const uint32_t *cell, char *out,
                    size_t room) {
  size_t n = cell[1] - cell[0];
  if (n >= room)
    n = room - 1;
  memcpy(out, text + cell[0], n);
  out[n] = 0;
}
bool open_project(Project *p, unsigned char **text, size_t *bytes, Error *e) {
  *e = (Error){18, {0, 0}, "no ery.toml here or above", 0};
  *text = NULL;
  *bytes = 0;
  *p = (Project){.edition = EDITION_2026};
  int fd;
  while ((fd = open("ery.toml", O_RDONLY | O_NOFOLLOW | O_NONBLOCK |
                                    O_CLOEXEC)) < 0) {
    struct stat here, above;
    if (errno != ENOENT || stat(".", &here) || stat("..", &above) ||
        (here.st_dev == above.st_dev && here.st_ino == above.st_ino) ||
        chdir(".."))
      return false;
  }
  struct stat st;
  unsigned char *all = malloc(MANIFEST_BYTES + 1);
  size_t n = 0;
  ssize_t got = -1;
  if (all && !fstat(fd, &st) && S_ISREG(st.st_mode))
    while (n <= MANIFEST_BYTES &&
           (got = read(fd, all + n, MANIFEST_BYTES + 1 - n)) > 0)
      n += (size_t)got;
  close(fd);
  *e = (Error){18, {0, 0}, "ery.toml cannot be read", 0};
  if (got < 0 || n > MANIFEST_BYTES) {
    free(all);
    return false;
  }
  *text = all;
  *bytes = n;
  uint32_t cell[CELLS] = {0};
  uint64_t fine = 0;
  ASK(fine, read, all, n, cell, CELLS);
  if (!fine) {
    *e = (Error){18,
                 {cell[WRONG], cell[WRONG + 1]},
                 cell[WRONG + 1] ? "ery.toml does not allow this"
                                 : "ery.toml needs a name, edition and entry",
                 0};
    return false;
  }
  char word[16];
  text_of(all, cell + NAME, p->name, sizeof p->name);
  text_of(all, cell + VERSION, p->version, sizeof p->version);
  text_of(all, cell + ENTRY, p->entry, sizeof p->entry);
  text_of(all, cell + EDITION, word, sizeof word);
  p->edition = strcmp(word, "classic") ? EDITION_2026 : EDITION_CLASSIC;
  text_of(all, cell + TARGET, word, sizeof word);
  p->wasm = !strcmp(word, "wasm");
  p->net = cell[NETWORK] == 2;
  p->files = cell[FILES] == 2;
  p->store = cell[STORE] == 2;
  p->random = cell[RANDOM] == 2;
  p->time = cell[TIME] == 2;
  /* A name that is none, or is there twice, is wrong where it stands. */
  Allowed named = {0};
  for (; p->settings < cell[SETTING_COUNT]; p->settings++) {
    const uint32_t *at = cell + SETTING + 2 * p->settings;
    char *name = p->setting[p->settings];
    text_of(all, at, name, sizeof p->setting[0]);
    if (at[1] - at[0] > SETTING_NAME_BYTES || !allow_setting(&named, name)) {
      *e = (Error){18, {at[0], at[1]}, "ery.toml does not allow this", 0};
      return false;
    }
  }
  p->nclassic = cell[MODULE_COUNT];
  for (unsigned k = 0; k < p->nclassic; k++)
    text_of(all, cell + MODULE + 2 * k, p->classic[k], sizeof p->classic[k]);
  return true;
}
bool project_name(const char *from, char out[65]) {
  size_t n = 0;
  for (; *from; from++) {
    char c = *from;
    if (c >= 'A' && c <= 'Z')
      c = (char)(c - 'A' + 'a');
    const bool letter = c >= 'a' && c <= 'z';
    if (n == 64 || (!letter && (!n || !((c >= '0' && c <= '9') || c == '-' ||
                                        c == '_'))))
      return false;
    out[n++] = c;
  }
  out[n] = 0;
  return n > 0;
}
/* The files of templates/, as driver/starter.c.in has them. */
extern const unsigned char starter_cli_readme[], starter_cli_main[],
    starter_cli_module[], starter_cli_test[], starter_web_readme[],
    starter_web_main[], starter_web_module[], starter_web_test[],
    starter_api_readme[], starter_api_main[], starter_api_module[],
    starter_api_store[], starter_api_test[], starter_tool_readme[],
    starter_tool_main[], starter_tool_module[], starter_tool_test[],
    starter_wasm_readme[], starter_wasm_main[], starter_wasm_module[],
    starter_wasm_test[];
enum { STARTER_FILES = 4 };
struct Starter {
  const char *name, *about, *ignored;
  bool wasm, net, files, store;
  const unsigned char *readme;
  struct {
    const char *path;
    const unsigned char *text;
  } file[STARTER_FILES];
};
static const Starter starters[] = {
    {.name = "cli",
     .about = "a program with a module and its test",
     .ignored = "/build/\n",
     .readme = starter_cli_readme,
     .file = {{"src/main.ery", starter_cli_main},
              {"src/greeting.ery", starter_cli_module},
              {"tests/main_test.ery", starter_cli_test}}},
    {.name = "web",
     .about = "a web server with routes and their tests",
     .ignored = "/build/\n",
     .net = true,
     .readme = starter_web_readme,
     .file = {{"src/main.ery", starter_web_main},
              {"src/routes.ery", starter_web_module},
              {"tests/main_test.ery", starter_web_test}}},
    {.name = "api",
     .about = "a JSON API that keeps, updates and deletes notes",
     .ignored = "/build/\n",
     .net = true,
     .store = true,
     .readme = starter_api_readme,
     .file = {{"src/main.ery", starter_api_main},
              {"src/notes.ery", starter_api_module},
              {"src/store.ery", starter_api_store},
              {"tests/main_test.ery", starter_api_test}}},
    {.name = "tool",
     .about = "a command that takes arguments and reads a file",
     .ignored = "/build/\n",
     .files = true,
     .readme = starter_tool_readme,
     .file = {{"src/main.ery", starter_tool_main},
              {"src/measure.ery", starter_tool_module},
              {"tests/main_test.ery", starter_tool_test}}},
    {.name = "wasm",
     .about = "functions for a WebAssembly module",
     .ignored = "/build/\n",
     .wasm = true,
     .readme = starter_wasm_readme,
     .file = {{"src/main.ery", starter_wasm_main},
              {"src/math.ery", starter_wasm_module},
              {"tests/main_test.ery", starter_wasm_test}}},
};
const Starter *starter_named(const char *name) {
  for (size_t k = 0; k < sizeof starters / sizeof *starters; k++)
    if (!strcmp(starters[k].name, name))
      return &starters[k];
  return NULL;
}
void list_starters(FILE *out) {
  for (size_t k = 0; k < sizeof starters / sizeof *starters; k++)
    fprintf(out, "  %-6s %s\n", starters[k].name, starters[k].about);
}
/* A new file from the parts, or true if there is one already, which is said. */
static bool write_new(const char *path, const char *const *part) {
  int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                0666);
  if (fd < 0) {
    if (errno != EEXIST)
      return false;
    printf("kept %s, which was there\n", path);
    return true;
  }
  bool ok = true;
  for (; ok && *part; part++) {
    size_t n = strlen(*part), done = 0;
    while (ok && done < n) {
      ssize_t put = write(fd, *part + done, n - done);
      if (put > 0)
        done += (size_t)put;
      else
        ok = put < 0 && errno == EINTR;
    }
  }
  return !close(fd) && ok;
}
static bool directory(const char *path) {
  struct stat st;
  return !mkdir(path, 0777) ||
         (errno == EEXIST && !lstat(path, &st) && S_ISDIR(st.st_mode));
}
/* A .gitignore that was there lacks what the kind keeps out, perhaps. */
static bool write_ignored(const char *lines) {
  bool there = !access(".gitignore", F_OK);
  if (!write_new(".gitignore", (const char *[]){lines, NULL}))
    return false;
  if (there)
    printf("add these lines to .gitignore if they are missing:\n%s", lines);
  return true;
}
/* A program that was there gets the permissions too, so they are said. */
static bool say_permissions(const Starter *s) {
  if (s->net || s->files || s->store) {
    printf("ery.toml allows the program:");
    bool any = false;
    if (s->net) {
      printf(" network");
      any = true;
    }
    if (s->files) {
      printf("%s files", any ? "," : "");
      any = true;
    }
    if (s->store)
      printf("%s store", any ? "," : "");
    putchar('\n');
  }
  return true;
}
bool write_project(const char *name, const Starter *s) {
  const char *const manifest[] = {"name = \"",
                                  name,
                                  "\"\n"
                                  "version = \"0.1.0\"\n"
                                  "edition = \"2026\"\n"
                                  "entry = \"src/main.ery\"\n"
                                  "target = ",
                                  s->wasm ? "\"wasm\"\n" : "\"native\"\n",
                                  "\n"
                                  "[permissions]\n"
                                  "network = ",
                                  s->net ? "true\n" : "false\n",
                                  "files = ",
                                  s->files ? "true\n" : "false\n",
                                  "store = ",
                                  s->store ? "true\n" : "false\n",
                                  NULL};
  const char *const readme[] = {
      "# ",
      name,
      "\n\n```sh\nery run            # build what changed and run it\n"
      "ery test           # the tests in tests/\n"
      "ery fmt            # one layout for all sources\n"
      "ery build --release\n```\n",
      (const char *)s->readme,
      "\nSkills that teach a coding agent Erydan:\n\n"
      "```sh\nnpx skills add ferxalb/erydan\n```\n",
      NULL};
  bool ok = directory("src") && directory("tests");
  for (unsigned k = 0; ok && k < STARTER_FILES && s->file[k].path; k++)
    ok = write_new(
        s->file[k].path,
        (const char *[]){(const char *)s->file[k].text, NULL});
  return ok && write_new("README.md", readme) &&
         write_ignored(s->ignored) && write_new("ery.toml", manifest) &&
         say_permissions(s);
}

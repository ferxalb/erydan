#ifndef ERY_BUILD_H
#define ERY_BUILD_H
/* ery-build, the build of Erydan's own product. recipe.c makes a graph of
   actions from tooling/build/product.txt, graph.c asks the planner
   (tooling/erydan/plan.ery) what has to happen and carries it out, state.c
   keeps what was done, and host.c is all that touches the host. Every table is
   one array with a fixed bound, and an action or a file is its number. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
  PATHS = 4096,   /* files that a build knows */
  ACTIONS = 1024, /* that it can carry out */
  INPUTS = 1 << 16,
  WORDS = 1 << 16, /* of members, flags and definitions */
  ARENA = 1 << 21, /* bytes of names */
  MOST_ARGS = 600, /* of one tool */
  STATE_BYTES = 1 << 22,
  FILE_BYTES = 1 << 26,
  TOOL_SECONDS = 300
};
/* The SHA-256 of a file. All zeros: there is no such file. */
typedef struct {
  uint64_t w[4];
} Digest;
typedef enum { TEMPLATE, COMPILE, PART, ARCHIVE, LINK } Kind;
typedef struct {
  Kind kind;
  uint32_t out[2], nout; /* paths */
  uint32_t in, nin;      /* a range of `inputs`, the static ones */
  uint32_t flag, nflag;  /* a range of `words` */
} Action;
/* What was done when an action last ran. */
typedef struct {
  uint32_t name; /* its first product */
  Digest rule;
  uint32_t in, nin, nout; /* a range of the record pool: inputs, then outputs */
} Record;
typedef struct {
  uint32_t path;
  Digest digest;
} Seen;
/* A tool of the host: where it is, and what was there. */
typedef struct {
  char path[1024];
  long long size, seconds, nanoseconds;
} Tool;
typedef struct {
  Tool cc, ar, ld;
  char sdk[1024], selected[1024], developer[1024];
  Digest sdk_settings;
} Toolchain;

typedef struct {
  /* Paths relative to the sources, or "@/" and relative to the output. */
  const char *path[PATHS];
  uint32_t npaths;
  Action action[ACTIONS];
  uint32_t nactions;
  uint32_t inputs[INPUTS], ninputs;
  const char *words[WORDS];
  uint32_t nwords, cflag, ncflag; /* the flags of every compile */
  uint32_t goal[ACTIONS], ngoals;
  char arena[ARENA];
  size_t used;
  /* Of this run: what each file has, if it was read. */
  Digest digest[PATHS];
  bool read[PATHS];
  Record record[ACTIONS];
  uint32_t nrecords;
  Seen seen[INPUTS];
  uint32_t nseen;
  Toolchain tools;
  bool have_tools, confirmed, commands;
  char root[2048], out[2048], scratch[2304];
  const char *arch, *target, *maker; /* `maker` in place of the built one */
  bool macos,
      openssl; /* the system, and whether Linux can compile with OpenSSL */
  uint32_t ran, fresh, processes;
} Build;

/* host.c. Messages of a failure go to stderr. */
bool failed(const char *what, const char *of);
/* The path of a file of the graph on the host. */
bool resolve(const Build *, const char *path, char out[4096]);
/* A regular file of at most `most` bytes, with a null behind it, or NULL. */
unsigned char *load(const char *path, size_t most, size_t *n);
/* Replaces `path` atomically unless it has these bytes already. */
bool store(const Build *, const char *path, const void *bytes, size_t n);
/* Moves a product of a tool from the scratch directory, unless the file in its
   place is the same. */
bool publish(const char *made, const char *to, bool runs);
Digest digest_of(const void *bytes, size_t n);
Digest file_digest(const char *path);
/* Makes the output directory, which only its owner may write, locks it and
   makes a scratch directory in it. */
bool open_output(Build *, const char *out);
void close_output(Build *);
bool make_directories(const Build *, const char *product);
/* Runs a tool with these arguments in the directory of the sources, with a
   fixed environment and a deadline. `said` takes what it writes to standard
   output, for one line. */
bool run_tool(Build *, char *const *args, char *said, size_t room);
bool interrupted(void);
void watch_signals(void);
/* The compiler, linker and SDK of this host, or on Linux the C library in place
   of an SDK. On macOS no process is started without `confirm` while those of
   the record are still there, which only says what the rules are made of.
   Before anything runs they are asked of xcrun again, so that no path read from
   the output directory is ever executed. Linux has them in fixed places. */
bool find_tools(Build *, bool confirm);
/* Whether the files that a program with OpenSSL is compiled and linked with are
   where Linux has them. */
bool has_openssl(void);

/* recipe.c */
uint32_t path_of(Build *, const char *path);
const char *keep(Build *, const char *text, size_t n);
bool read_recipe(Build *, const char *file);

/* state.c */
void load_state(Build *);
bool save_state(Build *);

/* graph.c. `plan` says what would run and runs nothing, or with `commands` the
   command of every action, its arguments separated by tabs. */
bool run_graph(Build *, const char *const *goals, unsigned ngoals, bool plan,
               bool explain);
#endif

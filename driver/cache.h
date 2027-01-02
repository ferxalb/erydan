#ifndef ERYDAN_DRIVER_CACHE_H
#define ERYDAN_DRIVER_CACHE_H
/* What a project is built to, in its directory build. Only that directory is
   written, and only what is made here is removed from it. No build is kept for
   a later one: nothing in that directory is believed. */
#include "ambient.h"
#include "modules.h"
typedef enum { BACKEND_AUTO, BACKEND_NATIVE, BACKEND_C, BACKEND_WASM } Backend;
typedef enum { PROFILE_DEBUG, PROFILE_RELEASE } Profile;
typedef struct {
  Backend backend; /* explicit selection, or BACKEND_AUTO */
  Profile profile; /* optimization profile, independent of backend */
  bool files, net, store; /* what the program may use */
  Allowed allowed;        /* and these facts of the host */
  unsigned test;   /* of the entry, or 0 */
} Plan;
typedef struct {
  char backend[16];      /* "native", "c" or "wasm" */
  char target[32];       /* resolved target name */
  char profile[16];      /* "debug" or "release" */
  char flags[16];        /* "-O0", "-O2" or "-" */
  char runtime[32];      /* an archive, "libSystem", "c-host", "none" */
  char verification[32]; /* "witness+image", "wasm-check" or "c-compiler" */
  char sha256[65];       /* SHA-256 of the verified output artifact */
  size_t bytes;          /* byte size of the verified output artifact */
  bool fallback;         /* true only if BACKEND_AUTO could not use native */
} BuildInfo;
/* Builds a program as a new file. Populates `info` when non-NULL. */
bool make_program(const Program *, const Plan *, const Source *,
                  const char *out, BuildInfo *info, Error *);
/* Builds a program as build/KIND/NAME, which replaces an earlier file
   atomically. `unchanged` if that file already held exactly what was built, and
   then it is not written. One build or clean of a project runs at a time. */
bool build_project(const Program *, const Plan *, const Source *,
                   const char *kind, const char *name, char out[4096],
                   bool *unchanged, BuildInfo *info, Error *);
/* Removes everything that was made in build and nothing else. False if build is
   not of this project. */
bool clean_build(void);
#endif

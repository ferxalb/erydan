#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "cache.h"
#include "build.h"
#include "sha256.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static const char marker[] = "build/.erydan";
static const char *const kinds[] = {"debug", "release", "wasm", "staging",
                                    "cache"};
enum { KINDS = 5, MOST = 1 << 28 };
static unsigned char *whole_file(const char *path, size_t *n) {
  int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  struct stat st;
  unsigned char *all = NULL;
  *n = 0;
  if (fd >= 0 && !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size >= 0 &&
      st.st_size <= MOST && (all = malloc((size_t)st.st_size + 1)))
    while (*n < (size_t)st.st_size) {
      const ssize_t got = read(fd, all + *n, (size_t)st.st_size - *n);
      if (got < 0 && errno == EINTR)
        continue;
      if (got <= 0) {
        free(all);
        all = NULL;
        break;
      }
      *n += (size_t)got;
    }
  if (fd >= 0)
    close(fd);
  return all;
}
static bool digest_file(const char *path, char out[65], size_t *size_out) {
  size_t n;
  unsigned char *all = whole_file(path, &n);
  if (!all)
    return false;
  sha256_hex(all, n, out);
  if (size_out)
    *size_out = n;
  free(all);
  return true;
}
static const char *profile_name(Profile prof) {
  return prof == PROFILE_RELEASE ? "release" : "debug";
}
static const char *c_flags(Profile prof) {
  return prof == PROFILE_RELEASE ? "-O2" : "-O0";
}
static bool host_has_native(void) {
#if defined(HOST_LD) || defined(HOST_MACOS_TOOLCHAIN)
  return true;
#else
  return false;
#endif
}
static const char *runtime_of(const Program *p, Backend actual) {
  if (actual == BACKEND_WASM)
    return "none";
  if (actual == BACKEND_C) {
#if defined(__APPLE__)
    return uses_netx(p) ? "c-darwin-tls" : "c-host";
#elif defined(HOST_TLS_OPENSSL)
    return uses_netx(p) ? "c-openssl" : "c-host";
#else
    return "c-host";
#endif
  }
#ifdef HOST_MACOS_TOOLCHAIN
  return uses_netx(p) ? "libery_netx.a" : "libSystem";
#else
  return uses_netx(p) ? "libery_netx_linux.a" : "linux-static";
#endif
}
static const char *verification_of(Backend actual) {
  return actual == BACKEND_WASM     ? "wasm-check"
         : actual == BACKEND_NATIVE ? "witness+image"
                                    : "c-compiler";
}
static const char *backend_name(Backend actual) {
  return actual == BACKEND_WASM     ? "wasm"
         : actual == BACKEND_NATIVE ? "native"
                                    : "c";
}
static const char *target_of(Backend actual) {
  if (actual == BACKEND_WASM)
    return "wasm32-core";
  if (actual == BACKEND_C)
    return "host";
#ifdef HOST_TARGET
  return HOST_TARGET;
#else
  return "unsupported";
#endif
}
/* Separates optimization profile from backend selection. Explicit requests
   never silently fall back. BACKEND_AUTO defaults compatible projects to native
   in both debug and release profiles. */
static bool resolve_backend(const Program *p, const Plan *plan, Backend *actual,
                            bool *fallback, Error *e) {
  *fallback = false;
  if (plan->backend == BACKEND_WASM) {
    *actual = BACKEND_WASM;
    return true;
  }
  if (plan->backend == BACKEND_C) {
    *actual = BACKEND_C;
    return true;
  }
  if (plan->backend == BACKEND_NATIVE) {
    if (!host_has_native()) {
      *e = (Error){503, {0, 0}, "no native backend for this host target", 0};
      return false;
    }
    *actual = BACKEND_NATIVE;
    return true;
  }
  /* BACKEND_AUTO */
  if (!host_has_native()) {
    *actual = BACKEND_C;
    *fallback = true;
    return true;
  }
#if defined(HOST_LD)
  /* Names of hosts and TLS are only in the C of this system. */
  if (uses_netx(p) && needs_names(p)) {
    *actual = BACKEND_C;
    *fallback = true;
    return true;
  }
#else
  (void)p;
#endif
  *actual = BACKEND_NATIVE;
  return true;
}
static void fill_info(const Program *p, const Plan *plan, Backend actual,
                      bool fallback, BuildInfo *info) {
  if (!info)
    return;
  memset(info, 0, sizeof *info);
  snprintf(info->backend, sizeof info->backend, "%s", backend_name(actual));
  snprintf(info->target, sizeof info->target, "%s", target_of(actual));
  snprintf(info->profile, sizeof info->profile, "%s",
           profile_name(plan->profile));
  snprintf(info->flags, sizeof info->flags, "%s",
           actual == BACKEND_C ? c_flags(plan->profile) : "-");
  snprintf(info->runtime, sizeof info->runtime, "%s", runtime_of(p, actual));
  snprintf(info->verification, sizeof info->verification, "%s",
           verification_of(actual));
  info->fallback = fallback;
}
/* Verifies the actual file produced on disk: regular, non-empty, executable
   bit for native/C binaries, and WASM magic header for WebAssembly modules. */
static bool verify_artifact(const char *path, Backend actual, BuildInfo *info) {
  struct stat st;
  if (lstat(path, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0)
    return false;
  if (actual != BACKEND_WASM && !(st.st_mode & 0111))
    return false;
  if (actual == BACKEND_WASM) {
    unsigned char magic[4] = {0};
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
      return false;
    const ssize_t got = read(fd, magic, 4);
    close(fd);
    if (got != 4 || magic[0] != 0 || magic[1] != 'a' || magic[2] != 's' ||
        magic[3] != 'm')
      return false;
  }
  if (info)
    return digest_file(path, info->sha256, &info->bytes);
  return true;
}
bool make_program(const Program *p, const Plan *plan, const Source *sources,
                  const char *out, BuildInfo *info, Error *e) {
  Backend actual = BACKEND_C;
  bool fallback = false;
  if (!resolve_backend(p, plan, &actual, &fallback, e))
    return false;
  if (actual != BACKEND_WASM && !plan->files &&
      (uses_effect(p, EFFECT_READ_FILE) ||
       uses_effect(p, EFFECT_CREATE_FILE))) {
    *e = (Error){16, {0, 0}, "program needs permission for files", 0};
    return false;
  }
  if (actual != BACKEND_WASM && !plan->net && uses_network(p)) {
    *e = (Error){17, {0, 0}, "program needs permission for the network", 0};
    return false;
  }
  if (actual != BACKEND_WASM && !plan->store && uses_store(p)) {
    *e = (Error){29, {0, 0}, "program needs permission for the store", 0};
    return false;
  }
  if (actual != BACKEND_WASM) {
    const Ambient facts = host_facts(&plan->allowed);
    if (!ambient_permitted(p, &facts, e))
      return false;
  }
  if (actual == BACKEND_C && uses_ambient(p)) {
    *e = (Error){504, {0, 0}, "program needs the native backend", 0};
    return false;
  }
  if (fallback)
    fprintf(stderr,
            "note: auto backend selected c (%s) because native does not "
            "support this program on %s\n",
            c_flags(plan->profile), target_of(BACKEND_NATIVE));
  fill_info(p, plan, actual, fallback, info);
  Object o;
  bool ok = false;
  if (actual == BACKEND_WASM) {
    if (!emit_wasm(p, sources, &o, e))
      return false;
    ok = publish_bytes(&o, out);
    free_object(&o);
  } else if (actual == BACKEND_NATIVE) {
#if defined(HOST_LD) || defined(HOST_MACOS_TOOLCHAIN)
    const Target *t = find_target(HOST_TARGET);
    *e = (Error){503, {0, 0}, "native target is unknown", 0};
    if (!t || !emit_native_mode(p, t, MODE_APPLICATION, &o, e))
      return false; /* NEVER fall back to C when native was selected */
    const Linked linked = link_native(&o, out, uses_netx(p));
    free_object(&o);
    if (linked == LINK_REFUSED) {
      *e = (Error){
          505, {0, 0}, "linked program failed its independent check", 0};
      return false;
    }
    ok = linked == LINK_DONE;
#else
    *e = (Error){503, {0, 0}, "no native backend for this host target", 0};
    return false;
#endif
  } else {
    char *lvl = (char *)(plan->profile == PROFILE_RELEASE ? "-O2" : "-O0");
    ok = native(p, MODE_APPLICATION, out, lvl);
    if (!ok && !host_cc_available()) {
      *e = (Error){502, {0, 0}, "no C compiler on this host", 0};
      return false;
    }
  }
  if (!ok) {
    *e = (Error){501, {0, 0}, "native build failed or destination exists", 0};
    return false;
  }
  if (!verify_artifact(out, actual, info)) {
    unlink(out);
    *e = (Error){505, {0, 0}, "built artifact failed verification", 0};
    return false;
  }
  return true;
}
static bool make_directory(const char *path) {
  struct stat st;
  return !mkdir(path, 0777) ||
         (errno == EEXIST && !lstat(path, &st) && S_ISDIR(st.st_mode));
}
static bool ours(void) {
  struct stat st;
  return !lstat("build", &st) && S_ISDIR(st.st_mode) && !lstat(marker, &st) &&
         S_ISREG(st.st_mode);
}
static bool own_build(void) {
  if (ours())
    return true;
  /* Only a directory that is new here can become one of this kind. */
  if (!mkdir("build", 0777)) {
    int fd = open(marker, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
    return fd >= 0 && !close(fd);
  }
  /* A build that started at the same time may not have made its mark yet. */
  const struct timespec pause = {0, 10000000};
  for (unsigned k = 0; errno == EEXIST && k < 100; k++) {
    nanosleep(&pause, NULL);
    if (ours())
      return true;
    errno = EEXIST;
  }
  return false;
}
/* One writer of this project's build at a time. The lock goes with the process.
   The descriptor to close, or -1. */
static int lock_build(void) {
  int fd = open(marker, O_RDWR | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0)
    return -1;
  struct flock all = {.l_type = F_WRLCK, .l_whence = SEEK_SET};
  int got;
  do
    got = fcntl(fd, F_SETLKW, &all);
  while (got && errno == EINTR);
  /* Not the mark of a directory that was removed while this one waited. */
  struct stat held, there;
  if (!got && !fstat(fd, &held) && !lstat(marker, &there) &&
      held.st_dev == there.st_dev && held.st_ino == there.st_ino)
    return fd;
  close(fd);
  return -1;
}
static bool hexadecimal(const char *s, size_t n) {
  for (size_t k = 0; k < n; k++)
    if (!((s[k] >= '0' && s[k] <= '9') || (s[k] >= 'a' && s[k] <= 'f')))
      return false;
  return true;
}
/* A name that only this file gives, or gave: versions up to 0.0.1 kept builds
   in build/cache. For what was delivered it is any plain file in the directory
   of its kind. */
static bool made_here(const char *kind, const char *name) {
  if (!strcmp(kind, "staging"))
    return !strcmp(name, "program");
  if (strcmp(kind, "cache") != 0)
    return true;
  const size_t n = strlen(name);
  return n >= 64 && hexadecimal(name, 64) &&
         (n == 64 || !strcmp(name + 64, ".sum") ||
          !strcmp(name + 64, ".sum.new"));
}
/* The private directory of a build that was stopped. No link is followed. */
static void clean_scratch(int parent, const char *name) {
  int fd =
      openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  DIR *d = fd < 0 ? NULL : fdopendir(fd);
  if (!d) {
    if (fd >= 0)
      close(fd);
    return;
  }
  struct dirent *entry;
  while ((entry = readdir(d)) != NULL)
    if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
      unlinkat(fd, entry->d_name, 0);
  closedir(d);
  unlinkat(parent, name, AT_REMOVEDIR);
}
/* Removes what was made in build/KIND, and the directory if nothing is left. */
static void empty_kind(int build, const char *kind) {
  int fd = openat(build, kind, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  DIR *d = fd < 0 ? NULL : fdopendir(fd);
  if (!d) {
    if (fd >= 0)
      close(fd);
    return;
  }
  struct dirent *entry;
  struct stat st;
  while ((entry = readdir(d)) != NULL) {
    if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..") ||
        fstatat(fd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW))
      continue;
    if (S_ISDIR(st.st_mode) && !strncmp(entry->d_name, ".ery-", 5) &&
        strlen(entry->d_name) == 11)
      clean_scratch(fd, entry->d_name);
    else if (S_ISREG(st.st_mode) && made_here(kind, entry->d_name))
      unlinkat(fd, entry->d_name, 0);
  }
  closedir(d);
  unlinkat(build, kind, AT_REMOVEDIR); /* unless something is left */
}
/* Whether `out` is a file that can be used and holds exactly these bytes. */
static bool already(const char *out, const char *fresh, bool runs) {
  struct stat st;
  if (lstat(out, &st) || !S_ISREG(st.st_mode) || (runs && !(st.st_mode & 0100)))
    return false;
  size_t n, m;
  unsigned char *old = whole_file(out, &n), *made = whole_file(fresh, &m);
  const bool same = old && made && n == m && !memcmp(old, made, n);
  free(old);
  free(made);
  return same;
}
bool build_project(const Program *p, const Plan *plan, const Source *sources,
                   const char *kind, const char *name, char out[4096],
                   bool *unchanged, BuildInfo *info, Error *e) {
  static const char fresh[] = "build/staging/program";
  char directory[64];
  const Error unusable = {20, {0, 0}, "the directory build cannot be used", 0};
  *unchanged = false;
  *e = unusable;
  if (!own_build())
    return false;
  const int lock = lock_build();
  if (lock < 0)
    return false;
  bool ok = false;
  const int build =
      open("build", O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (build >= 0) {
    /* Under the lock, what is there was left by a build that was stopped. */
    empty_kind(build, "staging");
    empty_kind(build, "cache");
    snprintf(directory, sizeof directory, "build/%s", kind);
    snprintf(out, 4096, "build/%s/%s", kind, name);
    if (make_directory("build/staging") && make_directory(directory) &&
        make_program(p, plan, sources, fresh, info, e)) {
      *unchanged = already(out, fresh, strcmp(kind, "wasm") != 0);
      ok = *unchanged || !rename(fresh, out);
      if (!ok)
        *e = unusable;
    }
    empty_kind(build, "staging");
    close(build);
  }
  close(lock);
  return ok;
}
bool clean_build(void) {
  struct stat st;
  if (lstat("build", &st))
    return errno == ENOENT;
  if (!ours())
    return false;
  const int lock = lock_build();
  if (lock < 0)
    return false;
  int build = open("build", O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (build < 0) {
    close(lock);
    return false;
  }
  for (unsigned k = 0; k < KINDS; k++)
    empty_kind(build, kinds[k]);
  close(build);
  /* With anything else in it the directory stays, and stays ours. */
  DIR *d = opendir("build");
  unsigned left = 0;
  if (d) {
    while (readdir(d))
      left++;
    closedir(d);
  }
  const bool ok = left != 3 || (!unlink(marker) && !rmdir("build"));
  close(lock);
  return ok;
}

#ifndef ERYDAN_DRIVER_START_H
#define ERYDAN_DRIVER_START_H
/* Starting a program that was built here, with an argument vector and a small
   environment: a fixed one, and what a program was given. */
#include "ambient.h"
#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
/* What a program finds of the environment of this process: ERYDAN_STORE_DIR, and
   the settings that are named. Never more. */
typedef struct {
  bool store;
  const Allowed *allowed; /* or NULL */
} Given;
/* Starts `path` without waiting, with the streams of this process and the
   environment from `given`. With `once`, a private directory holding only the
   program, both are removed once exec finishes (or on failure). If `child_mask`
   is non-NULL, it is restored in the child before execve. If `own_group` is
   true, the child starts its own process group. Returns the pid or -1. */
pid_t start_program(const char *path, char **arguments, int count,
                    const char *once, const Given *, const sigset_t *child_mask,
                    bool own_group);
/* Runs it with the streams of this process and gives its exit status, or 121 if
   a signal ended it. With `once`, a private directory that holds only the
   program, both are removed as soon as it has started. */
int run_program(const char *path, char **arguments, int count,
                const char *once, const Given *);
typedef enum { RAN, RAN_OUT_OF_TIME, RAN_NOT, RAN_TOO_MUCH } Ran;
/* A program that runs without input until a deadline, and everything that it
   started ends with it. */
typedef struct {
  char **arguments;      /* the first is its path, and NULL is behind the last */
  const char *directory; /* where it runs, or NULL for this one */
  unsigned milliseconds;
  char *output; /* what it prints, up to `room` bytes */
  size_t room;
  /* Only its standard output is kept, and one byte more than there is room for
     ends it. Otherwise its errors are kept too, and the rest is lost. */
  bool exact;
  Given given;
} Job;
Ran run_job(const Job *, size_t *n, int *status);
/* The same for a program without arguments. */
Ran run_limited(const char *path, unsigned milliseconds, char *output,
                size_t room, size_t *n, int *status, const Given *);
#endif

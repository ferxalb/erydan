#ifndef ERYDAN_DRIVER_STORE_H
#define ERYDAN_DRIVER_STORE_H
/* Snapshot store host implementation backed by ERYDAN_STORE_DIR (ADR 038). */
#include "erydan/ery.h"
/* Opens ERYDAN_STORE_DIR once with O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC.
   Always populates `out` with valid callbacks; if the variable is unset,
   empty, or not a real directory, operations fail closed with STORE_FAILED. */
void open_store_env(Store *out, int *dirfd);
void close_store_env(int *dirfd);
#endif

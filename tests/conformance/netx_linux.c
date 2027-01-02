/* What the runtime of native programs on x86_64-linux has in place of a C
   library, against the C library of the host: the same text, the same answers
   and the same errors. The functions are compiled here under names of their
   own. That the kernel is asked rightly is also what netx_native shows. */
#define _POSIX_C_SOURCE 200809L
#include "../../runtime/netx/netx_internal.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static int *host_errno(void) { return &errno; }
/* A structure can have the name of a function, so these need their brackets. */
#define __errno_location own_errno_location
#define __sysv_signal(...) own_signal(__VA_ARGS__)
#define memcpy(...) own_memcpy(__VA_ARGS__)
#define memset(...) own_memset(__VA_ARGS__)
#define memmove(...) own_memmove(__VA_ARGS__)
#define memcmp(...) own_memcmp(__VA_ARGS__)
#define open(...) own_open(__VA_ARGS__)
#define getrandom(...) own_getrandom(__VA_ARGS__)
#define strlen(...) own_strlen(__VA_ARGS__)
#define strcmp(...) own_strcmp(__VA_ARGS__)
#define free(...) own_free(__VA_ARGS__)
#define realloc(...) own_realloc(__VA_ARGS__)
#define read(...) own_read(__VA_ARGS__)
#define write(...) own_write(__VA_ARGS__)
#define close(...) own_close(__VA_ARGS__)
#define pipe(...) own_pipe(__VA_ARGS__)
#define fcntl(...) own_fcntl(__VA_ARGS__)
#define ioctl(...) own_ioctl(__VA_ARGS__)
#define socket(...) own_socket(__VA_ARGS__)
#define bind(...) own_bind(__VA_ARGS__)
#define listen(...) own_listen(__VA_ARGS__)
#define accept(...) own_accept(__VA_ARGS__)
#define connect(...) own_connect(__VA_ARGS__)
#define shutdown(...) own_shutdown(__VA_ARGS__)
#define getsockname(...) own_getsockname(__VA_ARGS__)
#define setsockopt(...) own_setsockopt(__VA_ARGS__)
#define getsockopt(...) own_getsockopt(__VA_ARGS__)
#define poll(...) own_poll(__VA_ARGS__)
#define epoll_create1(...) own_epoll_create1(__VA_ARGS__)
#define epoll_ctl(...) own_epoll_ctl(__VA_ARGS__)
#define epoll_wait(...) own_epoll_wait(__VA_ARGS__)
#define eventfd(...) own_eventfd(__VA_ARGS__)
#define clock_gettime(...) own_clock_gettime(__VA_ARGS__)
#define nanosleep(...) own_nanosleep(__VA_ARGS__)
#define fork own_fork
#define waitpid(...) own_waitpid(__VA_ARGS__)
#define kill(...) own_kill(__VA_ARGS__)
#define sigemptyset(...) own_sigemptyset(__VA_ARGS__)
#define sigaction(...) own_sigaction(__VA_ARGS__)
#define atexit(...) own_atexit(__VA_ARGS__)
#define fflush(...) own_fflush(__VA_ARGS__)
#define snprintf(...) own_snprintf(__VA_ARGS__)
#define inet_pton(...) own_inet_pton(__VA_ARGS__)
#define inet_ntop(...) own_inet_ntop(__VA_ARGS__)
#undef stdout
#undef stderr
#define stdout own_stdout
#define stderr own_stderr
/* The library may have these as macros, and the host is asked by other means.
 */
#undef htons
#undef ntohs
#undef htonl
#define htons own_htons
#define ntohs own_ntohs
#define htonl own_htonl
#define in6addr_any own_any
#define in6addr_loopback own_loopback
#include "../../runtime/netx/netx_linux.c"
#undef stderr
#undef stdout
extern FILE *stdout, *stderr;
#undef htons
#undef ntohs
#undef htonl
#undef in6addr_any
#undef in6addr_loopback
#undef memcpy
#undef memset
#undef memmove
#undef memcmp
#undef strlen
#undef strcmp
#undef snprintf
#undef inet_pton
#undef inet_ntop
#undef __errno_location
#undef free
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static unsigned long compared, read_as;
/* An address that is read, or refused, must be so by both. */
static void address(const char *text) {
  for (unsigned k = 0; k < 2; k++) {
    const int family = k ? AF_INET6 : AF_INET;
    unsigned char a[20], b[20];
    memset(a, 0xa5, sizeof a);
    memset(b, 0xa5, sizeof b);
    const int one = own_inet_pton(family, text, a),
              two = inet_pton(family, text, b);
    if (one != two || memcmp(a, b, sizeof a)) {
      fprintf(stderr, "address `%s`: %d and %d\n", text, one, two);
      exit(1);
    }
    compared++;
    read_as += (unsigned)one;
  }
}
/* The first byte in memory is the highest one, for every number of 16 bits and
   for each of 32 bits with one bit set. */
static void order(void) {
  unsigned char at[4];
  for (uint32_t v = 0; v <= UINT16_MAX; v++) {
    const uint16_t there = own_htons((uint16_t)v);
    memcpy(at, &there, 2);
    REQUIRE((uint32_t)at[0] << 8 == (v & 0xff00) && at[1] == (v & 0xff) &&
            own_ntohs(there) == v);
  }
  for (unsigned bit = 0; bit < 32; bit++) {
    const uint32_t v = UINT32_C(1) << bit, there = own_htonl(v);
    memcpy(at, &there, 4);
    for (unsigned k = 0; k < 4; k++)
      REQUIRE(at[k] == (v >> (24 - 8 * k) & 0xff));
  }
}
static uint32_t state = 1;
static uint32_t random_of(uint32_t n) {
  state = state * 1664525u + 1013904223u;
  return (state >> 8) % n;
}
static void addresses(void) {
  static const char *const known[] = {"",
                                      "0.0.0.0",
                                      "127.0.0.1",
                                      "255.255.255.255",
                                      "256.0.0.1",
                                      "1.2.3",
                                      "1.2.3.4.5",
                                      "01.2.3.4",
                                      "1.2.3.",
                                      ".1.2.3",
                                      "1..2.3",
                                      "1.2.3.4 ",
                                      " 1.2.3.4",
                                      "0x1.2.3.4",
                                      "::",
                                      "::1",
                                      ":::",
                                      ":",
                                      "1::",
                                      "::1::",
                                      "1:2:3:4:5:6:7:8",
                                      "1:2:3:4:5:6:7:8:9",
                                      "1:2:3:4:5:6:7",
                                      "1:2:3:4:5:6:7::",
                                      "::2:3:4:5:6:7:8",
                                      "::1:2:3:4:5:6:7:8",
                                      "1:2:3:4::5:6:7:8",
                                      "1:2:3:4:5:6:7:8::",
                                      "12345::",
                                      "fFfF::AbCd",
                                      "::ffff:1.2.3.4",
                                      "::1.2.3",
                                      "::1.2.3.4:5",
                                      "1:2:3:4:5:6:1.2.3.4",
                                      "1:2:3:4:5:6:7:1.2.3.4",
                                      "::1.2.3.04",
                                      "1:",
                                      ":1",
                                      "1:2:",
                                      "g::",
                                      "::%lo",
                                      "localhost",
                                      "1:2:3:4:5::1.2.3.4",
                                      "1:2:3:4:5:6::1.2.3.4"};
  for (unsigned k = 0; k < sizeof known / sizeof *known; k++)
    address(known[k]);
  /* Anything over the bytes that addresses are of, and addresses with a byte
     changed. */
  static const char any[] = "0123456789abcdefABCDEF::::....gx% ";
  for (unsigned k = 0; k < 200000; k++) {
    char text[64];
    if (k % 2) {
      const unsigned n = random_of(20);
      for (unsigned i = 0; i < n; i++)
        text[i] = any[random_of(sizeof any - 1)];
      text[n] = 0;
    } else {
      unsigned char raw[16];
      for (unsigned i = 0; i < 16; i++)
        raw[i] = (unsigned char)(random_of(3) ? 0 : random_of(256));
      REQUIRE(inet_ntop(k % 4 ? AF_INET : AF_INET6, raw, text, sizeof text));
      if (random_of(2))
        text[random_of((uint32_t)strlen(text))] =
            any[random_of(sizeof any - 1)];
    }
    address(text);
  }
  REQUIRE(read_as > 20000);
}
/* An address is written as the host does, and only where there is room. */
static void written(void) {
  for (unsigned k = 0; k < 400000; k++) {
    const int family = k % 4 ? AF_INET6 : AF_INET;
    const size_t size = family == AF_INET ? 4 : 16;
    unsigned char raw[16] = {0};
    const unsigned first = random_of(9) * 2; /* zeros, as in ::ffff:1.2.3.4 */
    for (unsigned i = k % 8 > 4 ? first : 0; i < size; i++)
      raw[i] = (unsigned char)(random_of(3) ? random_of(256) : random_of(2));
    if (k % 8 == 5) {
      memset(raw, 0, 10);
      memset(raw + 10, random_of(2) ? 255 : 0, 2);
    }
    for (unsigned i = 0; k % 8 == 6 && i < 4; i++)
      memset(raw + 2 * random_of(8), 0, 2);
    char a[48], b[48];
    memset(a, 7, sizeof a);
    memset(b, 7, sizeof b);
    REQUIRE(own_inet_ntop(family, raw, a, sizeof a) == a &&
            inet_ntop(family, raw, b, sizeof b));
    if (memcmp(a, b, sizeof a)) {
      fprintf(stderr, "written `%s` and `%s`\n", a, b);
      exit(1);
    }
    const socklen_t n = (socklen_t)strlen(b);
    REQUIRE(!own_inet_ntop(family, raw, a, n) &&
            *own_errno_location() == ENOSPC &&
            own_inet_ntop(family, raw, a, n + 1));
  }
}
static void texts(void) {
  char a[64], b[64];
  static const unsigned long long value[] = {
      0, 1, 9, 10, 99, 4294967295u, 18446744073709551615u};
  for (size_t room = 0; room <= sizeof a; room++)
    for (unsigned k = 0; k < sizeof value / sizeof *value; k++) {
      memset(a, 7, sizeof a);
      memset(b, 7, sizeof b);
      REQUIRE(own_snprintf(a, room, "<%s> %u:%d %llu\n", "worker",
                           (unsigned)value[k], (int)value[k], value[k]) ==
              snprintf(b, room, "<%s> %u:%d %llu\n", "worker",
                       (unsigned)value[k], (int)value[k], value[k]));
      REQUIRE(!memcmp(a, b, sizeof a));
      REQUIRE(own_snprintf(a, room, "%d", INT32_MIN) == 11);
    }
  REQUIRE(own_snprintf(a, sizeof a, "%x", 1) == -1); /* not one of the four */
  REQUIRE(own_strlen("") == 0 && own_strlen("abc") == 3);
  REQUIRE(!own_strcmp("::", "::") && own_strcmp("a", "b") < 0 &&
          own_strcmp("a\xff", "a") > 0 && own_strcmp("", "a") < 0);
}
static void memory(void) {
  /* Bytes that move over themselves, either way. */
  for (unsigned from = 0; from < 12; from++)
    for (unsigned to = 0; to < 12; to++)
      for (unsigned n = 0; n < 12; n++) {
        unsigned char a[24], b[24];
        for (unsigned k = 0; k < sizeof a; k++)
          a[k] = b[k] = (unsigned char)k;
        REQUIRE(own_memmove(a + to, a + from, n) == a + to);
        memmove(b + to, b + from, n);
        REQUIRE(!memcmp(a, b, sizeof a));
      }
  REQUIRE(!own_memcmp("ab", "ac", 1) && own_memcmp("ab", "ac", 2) < 0 &&
          own_memcmp("\xff", "a", 1) > 0);
  /* It grows as the table does and keeps what was there. */
  unsigned char *p = NULL;
  size_t had = 0;
  for (size_t n = 24; n < 4000000; n = n * 2 + 24) {
    unsigned char *q = own_realloc(p, n);
    REQUIRE(q && !((uintptr_t)q % 16));
    for (size_t k = 0; k < had; k++)
      REQUIRE(q[k] == (unsigned char)(k * 7));
    for (size_t k = 0; k < n; k++)
      q[k] = (unsigned char)(k * 7);
    p = q;
    had = n;
  }
  p = own_realloc(p, 10);
  REQUIRE(p && p[9] == 63);
  own_free(p);
  own_free(NULL);
  REQUIRE(!own_realloc(NULL, SIZE_MAX) && !own_realloc(NULL, SIZE_MAX - 64));
}
static volatile sig_atomic_t heard;
static void hear(int sig) { heard += sig; }
static void kernel(void) {
  /* An error is the number that the host has for it. */
  REQUIRE(own_close(-1) == -1 && *own_errno_location() == EBADF);
  *host_errno() = 0;
  int ends[2], status = 0;
  char byte = 0;
  REQUIRE(!own_pipe(ends) && own_write(ends[1], "x", 1) == 1 &&
          own_read(ends[0], &byte, 1) == 1 && byte == 'x');
  REQUIRE(!own_fcntl(ends[0], F_SETFL, O_NONBLOCK) &&
          own_read(ends[0], &byte, 1) == -1 && *own_errno_location() == EAGAIN);
  /* A handler hears a signal more than once and comes back. */
  REQUIRE(own_signal(SIGUSR1, hear) == SIG_DFL);
  REQUIRE(!raise(SIGUSR1) && !raise(SIGUSR1) && heard == 2 * SIGUSR1);
  struct sigaction was;
  REQUIRE(!own_sigaction(SIGUSR1, NULL, &was) && was.sa_handler == hear &&
          was.sa_flags == SA_RESTART);
  REQUIRE(own_signal(SIGUSR1, SIG_DFL) == hear);
  REQUIRE(own_signal(1000, hear) == SIG_ERR && *own_errno_location() == EINVAL);
  const pid_t child = own_fork();
  REQUIRE(child >= 0);
  if (!child)
    _exit(own_write(ends[1], "c", 1) == 1 ? 7 : 8);
  REQUIRE(own_waitpid(child, &status, 0) == child && WIFEXITED(status) &&
          WEXITSTATUS(status) == 7);
  struct pollfd ready = {.fd = ends[0], .events = POLLIN};
  REQUIRE(own_poll(&ready, 1, 0) == 1 && ready.revents == POLLIN);
  REQUIRE(!own_close(ends[0]) && !own_close(ends[1]));
  struct timespec a, b;
  REQUIRE(!own_clock_gettime(CLOCK_MONOTONIC, &a) &&
          !(clock_gettime)(CLOCK_MONOTONIC, &b));
  REQUIRE(b.tv_sec - a.tv_sec >= 0 && b.tv_sec - a.tv_sec < 5);
  const int file = own_open("/dev/zero", O_RDONLY);
  REQUIRE(file >= 0 && own_read(file, &byte, 1) == 1 && !byte &&
          !own_close(file));
  REQUIRE(own_open("/none", O_RDONLY) == -1 && *own_errno_location() == ENOENT);
  uint64_t one = 0, two = 0;
  REQUIRE(own_getrandom(&one, 8, 0) == 8 && own_getrandom(&two, 8, 0) == 8 &&
          one != two);
}
int main(void) {
  order();
  addresses();
  written();
  texts();
  memory();
  kernel();
  printf("addresses compared: %lu, read: %lu\n", compared, read_as);
  return 0;
}

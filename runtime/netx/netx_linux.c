/* What the runtime of std::netx has in place of a C library, for native
   programs of x86_64-linux. Such a program is entered by the code of Erydan and
   nothing prepares a library for it: no thread storage, no table of addresses
   and nobody who runs what atexit was given.

   The other files of the archive and the part of netx_tls.c for a
   system without TLS are compiled a second time for
   libery_netx_linux.a. Every name that they take from the system is here, with
   the meaning that POSIX gives it as far as they use it, over the calls of the
   kernel. The headers are those of the host, so the compiler checks each
   signature and the structures are the ones that the kernel reads, but for the
   one of rt_sigaction.

   Names of hosts are found by netx_names.c. There is no TLS: a connection with
   it is NET_FAILED, as it is without a library for it. */
#if !defined(__linux__) || !defined(__x86_64__)
#error "this file is for x86_64-linux"
#endif
#define _POSIX_C_SOURCE 200809L
#include "netx_internal.h"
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

/* One thread, so one place. */
static int nx_errno;
int *__errno_location(void);
int *__errno_location(void) { return &nx_errno; }

static long nx_call(long n, long a, long b, long c, long d, long e, long f) {
  long result;
  register long r10 __asm__("r10") = d;
  register long r8 __asm__("r8") = e;
  register long r9 __asm__("r9") = f;
  __asm__ volatile("syscall"
                   : "=a"(result)
                   : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
                   : "rcx", "r11", "memory");
  return result;
}
/* The kernel answers with the number of an error below 0. */
static long nx_answer(long result) {
  if (result < 0 && result >= -4095) {
    nx_errno = (int)-result;
    return -1;
  }
  return result;
}
#define ASK(n, a, b, c, d, e)                                                  \
  nx_answer(                                                                   \
      nx_call(n, (long)(a), (long)(b), (long)(c), (long)(d), (long)(e), 0))

/* Memory. The compiler may call the first four for what it makes itself. */
void *memcpy(void *restrict to, const void *restrict from, size_t n) {
  void *at = to;
  __asm__ volatile("rep movsb" : "+D"(at), "+S"(from), "+c"(n) : : "memory");
  return to;
}
void *memset(void *to, int byte, size_t n) {
  void *at = to;
  __asm__ volatile("rep stosb" : "+D"(at), "+c"(n) : "a"(byte) : "memory");
  return to;
}
void *memmove(void *to, const void *from, size_t n) {
  void *at = to;
  if ((uintptr_t)to - (uintptr_t)from >= n)
    return memcpy(to, from, n);
  at = (unsigned char *)at + n - 1;
  from = (const unsigned char *)from + n - 1;
  __asm__ volatile("std; rep movsb; cld"
                   : "+D"(at), "+S"(from), "+c"(n)
                   :
                   : "memory", "cc");
  return to;
}
int memcmp(const void *a, const void *b, size_t n) {
  const unsigned char *x = a, *y = b;
  for (size_t k = 0; k < n; k++)
    if (x[k] != y[k])
      return x[k] - y[k];
  return 0;
}
size_t strlen(const char *t) {
  size_t n = 0;
  while (t[n])
    n++;
  return n;
}
int strcmp(const char *a, const char *b) {
  while (*a && *a == *b)
    a++, b++;
  return (unsigned char)*a - (unsigned char)*b;
}
/* Only the table of sockets is allocated, and it doubles from 64 places, so
   each is a mapping of its own with its length in front. */
enum { NX_FRONT = 64 };
void free(void *p) {
  if (!p)
    return;
  unsigned char *whole = (unsigned char *)p - NX_FRONT;
  size_t n;
  memcpy(&n, whole, sizeof n);
  (void)ASK(SYS_munmap, whole, n, 0, 0, 0);
}
void *realloc(void *p, size_t n) {
  if (n > SIZE_MAX - NX_FRONT)
    return NULL;
  n += NX_FRONT;
  const long at =
      nx_answer(nx_call(SYS_mmap, 0, (long)n, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | 0x20 /* MAP_ANONYMOUS */, -1, 0));
  if (at == -1)
    return NULL;
  unsigned char *made = (unsigned char *)at;
  memcpy(made, &n, sizeof n);
  if (p) {
    size_t had;
    memcpy(&had, (unsigned char *)p - NX_FRONT, sizeof had);
    memcpy(made + NX_FRONT, p, (had < n ? had : n) - NX_FRONT);
    free(p);
  }
  return made + NX_FRONT;
}

/* The order of bytes in a packet. Headers have these as macros or put them in
   place only when they optimize, so the names stand in brackets. */
uint16_t(htons)(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }
uint16_t(ntohs)(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }
uint32_t(htonl)(uint32_t v) {
  return v << 24 | (v & 0xff00) << 8 | (v >> 8 & 0xff00) | v >> 24;
}

/* Calls of the kernel that are what their names say. */
ssize_t read(int fd, void *to, size_t n) {
  return ASK(SYS_read, fd, to, n, 0, 0);
}
ssize_t write(int fd, const void *from, size_t n) {
  return ASK(SYS_write, fd, from, n, 0, 0);
}
int open(const char *path, int flags, ...) { /* nothing is ever created */
  return (int)ASK(SYS_open, path, flags, 0, 0, 0);
}
ssize_t getrandom(void *to, size_t n, unsigned flags) {
  return ASK(SYS_getrandom, to, n, flags, 0, 0);
}
int close(int fd) { return (int)ASK(SYS_close, fd, 0, 0, 0, 0); }
int pipe(int ends[2]) { return (int)ASK(SYS_pipe, ends, 0, 0, 0, 0); }
int fcntl(int fd, int command, ...) {
  va_list more;
  va_start(more, command);
  const long value = va_arg(more, int);
  va_end(more);
  return (int)ASK(SYS_fcntl, fd, command, value, 0, 0);
}
int ioctl(int fd, unsigned long request, ...) {
  va_list more;
  va_start(more, request);
  void *value = va_arg(more, void *);
  va_end(more);
  return (int)ASK(SYS_ioctl, fd, request, value, 0, 0);
}
int socket(int family, int type, int protocol) {
  return (int)ASK(SYS_socket, family, type, protocol, 0, 0);
}
int bind(int fd, const struct sockaddr *at, socklen_t n) {
  return (int)ASK(SYS_bind, fd, at, n, 0, 0);
}
int listen(int fd, int waiting) {
  return (int)ASK(SYS_listen, fd, waiting, 0, 0, 0);
}
int accept(int fd, struct sockaddr *restrict from, socklen_t *restrict n) {
  return (int)ASK(SYS_accept, fd, from, n, 0, 0);
}
int connect(int fd, const struct sockaddr *to, socklen_t n) {
  return (int)ASK(SYS_connect, fd, to, n, 0, 0);
}
int shutdown(int fd, int how) {
  return (int)ASK(SYS_shutdown, fd, how, 0, 0, 0);
}
int getsockname(int fd, struct sockaddr *restrict to, socklen_t *restrict n) {
  return (int)ASK(SYS_getsockname, fd, to, n, 0, 0);
}
int setsockopt(int fd, int level, int name, const void *value, socklen_t n) {
  return (int)ASK(SYS_setsockopt, fd, level, name, value, n);
}
int getsockopt(int fd, int level, int name, void *restrict value,
               socklen_t *restrict n) {
  return (int)ASK(SYS_getsockopt, fd, level, name, value, n);
}
int poll(struct pollfd *all, nfds_t n, int ms) {
  return (int)ASK(SYS_poll, all, n, ms, 0, 0);
}
int epoll_create1(int flags) {
  return (int)ASK(SYS_epoll_create1, flags, 0, 0, 0, 0);
}
int epoll_ctl(int at, int what, int fd, struct epoll_event *event) {
  return (int)ASK(SYS_epoll_ctl, at, what, fd, event, 0);
}
int epoll_wait(int at, struct epoll_event *events, int most, int ms) {
  return (int)ASK(SYS_epoll_wait, at, events, most, ms, 0);
}
int eventfd(unsigned int count, int flags) {
  return (int)ASK(SYS_eventfd2, count, flags, 0, 0, 0);
}
int clock_gettime(clockid_t clock, struct timespec *now) {
  return (int)ASK(SYS_clock_gettime, clock, now, 0, 0, 0);
}
int nanosleep(const struct timespec *time, struct timespec *left) {
  return (int)ASK(SYS_nanosleep, time, left, 0, 0, 0);
}
pid_t fork(void) { return (pid_t)ASK(SYS_fork, 0, 0, 0, 0, 0); }
pid_t waitpid(pid_t child, int *status, int options) {
  return (pid_t)ASK(SYS_wait4, child, status, options, 0, 0);
}
int kill(pid_t process, int sig) {
  return (int)ASK(SYS_kill, process, sig, 0, 0, 0);
}

/* Signals. A handler returns to code that leaves it, which the kernel wants to
   be told. */
void nx_leave_handler(void);
__asm__(".text\n"
        ".type nx_leave_handler, @function\n"
        "nx_leave_handler:\n"
        "  mov $15, %eax\n" /* rt_sigreturn */
        "  syscall\n"
        ".size nx_leave_handler, . - nx_leave_handler\n");
typedef struct {
  void (*handler)(int);
  unsigned long flags;
  void (*leave)(void);
  unsigned long mask;
} NxKernelAction;
enum { NX_HAS_LEAVE = 0x04000000 };
int sigemptyset(sigset_t *set) {
  memset(set, 0, sizeof *set);
  return 0;
}
int sigaction(int sig, const struct sigaction *restrict now,
              struct sigaction *restrict before) {
  NxKernelAction to = {0}, from = {0};
  if (now) {
    to.handler = now->sa_handler;
    to.flags = (unsigned long)(unsigned)now->sa_flags | NX_HAS_LEAVE;
    to.leave = nx_leave_handler;
    memcpy(&to.mask, &now->sa_mask, sizeof to.mask);
  }
  if (ASK(SYS_rt_sigaction, sig, now ? &to : NULL, before ? &from : NULL,
          sizeof to.mask, 0))
    return -1;
  if (before) {
    memset(before, 0, sizeof *before);
    before->sa_handler = from.handler;
    before->sa_flags = (int)(from.flags & ~(unsigned long)NX_HAS_LEAVE);
    memcpy(&before->sa_mask, &from.mask, sizeof from.mask);
  }
  return 0;
}
/* The handler stays, so that a second signal does not end a program that asked
   to hear of them. The headers give `signal` another name in strict C. */
void (*__sysv_signal(int sig, void (*handler)(int)))(int);
void (*__sysv_signal(int sig, void (*handler)(int)))(int) {
  struct sigaction now = {.sa_handler = handler, .sa_flags = SA_RESTART},
                   before;
  return sigaction(sig, &now, &before) ? SIG_ERR : before.sa_handler;
}

/* The end of the process closes what is open. */
int atexit(void (*handler)(void)) {
  (void)handler;
  return 0;
}
/* Nothing is held back that a new process could write twice. */
FILE *stdout, *stderr;
int fflush(FILE *stream) {
  (void)stream;
  return 0;
}
/* The conversions that the lines of the supervisor have: %s, %d, %u and %llu.
 */
int snprintf(char *restrict to, size_t room, const char *restrict form, ...) {
  va_list more;
  size_t n = 0;
  va_start(more, form);
#define PUT(c)                                                                 \
  do {                                                                         \
    const char put = (c);                                                      \
    if (n + 1 < room)                                                          \
      to[n] = put;                                                             \
    n++;                                                                       \
  } while (0)
  for (; *form; form++) {
    if (*form != '%') {
      PUT(*form);
      continue;
    }
    form++;
    if (*form == 's') {
      for (const char *t = va_arg(more, const char *); *t; t++)
        PUT(*t);
      continue;
    }
    unsigned long long value;
    if (*form == 'd') {
      const int given = va_arg(more, int);
      value = given < 0 ? 0ull - (unsigned long long)given
                        : (unsigned long long)given;
      if (given < 0)
        PUT('-');
    } else if (*form == 'u')
      value = va_arg(more, unsigned);
    else if (form[0] == 'l' && form[1] == 'l' && form[2] == 'u') {
      value = va_arg(more, unsigned long long);
      form += 2;
    } else {
      va_end(more);
      return -1;
    }
    char digit[20];
    unsigned k = 0;
    do
      digit[k++] = (char)('0' + value % 10);
    while (value /= 10);
    while (k)
      PUT(digit[--k]);
  }
#undef PUT
  va_end(more);
  if (room)
    to[n < room ? n : room - 1] = 0;
  return (int)n;
}

/* Addresses as text, read as strictly as the C library does. */
const struct in6_addr in6addr_any = {{{0}}};
const struct in6_addr in6addr_loopback = {
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}}};
static int nx_ipv4(const char *t, unsigned char out[4]) {
  for (unsigned part = 0; part < 4; part++) {
    unsigned value = 0, digits = 0;
    for (; *t >= '0' && *t <= '9'; t++, digits++)
      if ((digits && !value) ||
          (value = value * 10 + (unsigned)(*t - '0')) > 255)
        return 0;
    if (!digits || *t != (part < 3 ? '.' : 0))
      return 0;
    out[part] = (unsigned char)value;
    t++;
  }
  return 1;
}
static int nx_hex(char c) {
  return c >= '0' && c <= '9'   ? c - '0'
         : c >= 'a' && c <= 'f' ? c - 'a' + 10
         : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                : -1;
}
static int nx_ipv6(const char *t, unsigned char out[16]) {
  unsigned char part[16] = {0};
  unsigned n = 0, gap = 17; /* where `::` stands, if there is one */
  if (t[0] == ':' && *++t != ':')
    return 0;
  while (*t) {
    if (*t == ':') { /* the second of two */
      if (gap != 17)
        return 0;
      gap = n;
      if (!*++t)
        break;
      continue;
    }
    const char *from = t;
    unsigned value = 0, digits = 0;
    for (int h; (h = nx_hex(*t)) >= 0; t++) {
      if (++digits > 4)
        return 0;
      value = value << 4 | (unsigned)h;
    }
    if (*t == '.') { /* the last four bytes as IPv4 */
      if (n > 12 || !nx_ipv4(from, part + n))
        return 0;
      n += 4;
      break;
    }
    if (!digits || n > 14)
      return 0;
    part[n++] = (unsigned char)(value >> 8);
    part[n++] = (unsigned char)value;
    if (!*t)
      break;
    if (*t++ != ':' || !*t)
      return 0;
  }
  if (gap == 17 ? n != 16 : n == 16)
    return 0;
  if (gap == 17)
    gap = n;
  memset(out, 0, 16);
  memcpy(out, part, gap);
  memcpy(out + 16 - (n - gap), part + gap, n - gap);
  return 1;
}
int inet_pton(int family, const char *restrict text, void *restrict out) {
  unsigned char is[16];
  const size_t n = family == AF_INET ? 4 : 16;
  if (!(family == AF_INET ? nx_ipv4 : nx_ipv6)(text, is))
    return 0;
  memcpy(out, is, n);
  return 1;
}
/* The other way, as RFC 5952 has it: the first of the longest runs of two or
   more zeros is `::`, and what begins as an address of IPv4 inside of IPv6 ends
   as one. */
static char *nx_dotted(char *to, const unsigned char *is) {
  for (unsigned k = 0; k < 4; k++) {
    if (k)
      *to++ = '.';
    if (is[k] > 99)
      *to++ = (char)('0' + is[k] / 100);
    if (is[k] > 9)
      *to++ = (char)('0' + is[k] / 10 % 10);
    *to++ = (char)('0' + is[k] % 10);
  }
  return to;
}
const char *inet_ntop(int family, const void *restrict from, char *restrict to,
                      socklen_t n) {
  unsigned char is[16];
  char text[INET6_ADDRSTRLEN], *at = text;
  memcpy(is, from, family == AF_INET ? 4 : 16);
  if (family == AF_INET)
    at = nx_dotted(at, is);
  else {
    unsigned part[8], run = 0, best = 8, longest = 1;
    for (unsigned k = 0; k < 8; k++) {
      part[k] = (unsigned)is[2 * k] << 8 | is[2 * k + 1];
      run = part[k] ? 0 : run + 1;
      if (run > longest)
        longest = run, best = k + 1 - run;
    }
    for (unsigned k = 0; k < 8; k++) {
      if (k == best) {
        *at++ = ':';
        k += longest - 1;
        if (k == 7)
          *at++ = ':';
        continue;
      }
      if (k)
        *at++ = ':';
      if (k == 6 && !best &&
          (longest == 6 || (longest == 5 && part[5] == 0xffff))) {
        at = nx_dotted(at, is + 12);
        break;
      }
      for (unsigned shift = 16, some = 0; shift; some |= part[k] >> shift) {
        shift -= 4;
        if (some || part[k] >> shift || !shift)
          *at++ = "0123456789abcdef"[part[k] >> shift & 15];
      }
    }
  }
  *at++ = 0;
  const size_t size = (size_t)(at - text);
  if (n < size) {
    nx_errno = ENOSPC;
    return NULL;
  }
  memcpy(to, text, size);
  return to;
}

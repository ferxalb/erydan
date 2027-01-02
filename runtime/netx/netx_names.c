/* Names of hosts for native programs of x86_64-linux, which have no C library
   that looks them up: /etc/hosts, then the servers of /etc/resolv.conf by the
   domain name system. What the files and the answers say is read by
   tooling/erydan/resolver.ery. Here are only the files, the sockets and time.

   An answer counts only if it comes from the server that was asked, to the port
   that the kernel chose at random, with the 16 random bits of the question and
   the question itself. One that was cut is asked for again over TCP. Nothing is
   kept from one look to the next, and DNSSEC is left to the server. */
#define _POSIX_C_SOURCE 200809L
#include "netx_internal.h"
#include "resolver_part.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/random.h>
#include <unistd.h>

enum {
  WINDOW = 1 << 16,
  QUESTION = 300,
  SERVERS = 3,    /* of resolv.conf, as many as C libraries ask */
  DOMAINS = 6,    /* of its search list */
  PACKET = 65535, /* the most that TCP carries */
};
/* What `answer` gives if it is no number of addresses. */
#define IGNORED (UINT64_C(1) << 32)
#define CUT (UINT64_C(2) << 32)
#define NO_SUCH (UINT64_C(3) << 32)
#define TROUBLE (UINT64_C(4) << 32)

typedef struct {
  struct sockaddr_storage *addr;
  socklen_t *len;
  int count;
  uint16_t port;
  uint64_t deadline; /* 0 for none */
} Found;
typedef struct {
  unsigned char text[QUESTION];
  size_t n;
  uint64_t said; /* IGNORED until there is an answer */
  unsigned char address[NX_MAX_ADDRS * 16];
  unsigned size; /* of an address, 0 if this kind is not asked for */
} Query;

static unsigned char window[WINDOW], config[WINDOW], packet[PACKET + 2];

static size_t begins(uint64_t word) { return (size_t)(word >> 32); }
static size_t length(uint64_t word) { return (size_t)(word & 0xffffffff); }

static void keep(Found *f, const unsigned char *address, unsigned size) {
  if (f->count == NX_MAX_ADDRS)
    return;
  struct sockaddr_storage *to = &f->addr[f->count];
  memset(to, 0, sizeof *to);
  if (size == 4) {
    struct sockaddr_in *v4 = (struct sockaddr_in *)to;
    v4->sin_family = AF_INET;
    v4->sin_port = htons(f->port);
    memcpy(&v4->sin_addr, address, 4);
    f->len[f->count++] = sizeof *v4;
  } else {
    struct sockaddr_in6 *v6 = (struct sockaddr_in6 *)to;
    v6->sin6_family = AF_INET6;
    v6->sin6_port = htons(f->port);
    memcpy(&v6->sin6_addr, address, 16);
    f->len[f->count++] = sizeof *v6;
  }
}
/* An address in a text of a file: how many bytes it has, 0 if it is none. */
static unsigned address_of(const unsigned char *t, size_t n,
                           unsigned char out[16]) {
  char text[INET6_ADDRSTRLEN];
  if (!n || n >= sizeof text)
    return 0;
  memcpy(text, t, n);
  text[n] = 0;
  return inet_pton(AF_INET, text, out) == 1    ? 4
         : inet_pton(AF_INET6, text, out) == 1 ? 16
                                               : 0;
}
static int ended(uint64_t deadline) { return deadline && nx_now() >= deadline; }

/* /etc/hosts has no limit, so its whole lines are read a window at a time. */
static void look_in_hosts(Found *f, const char *host, const Query kinds[2]) {
  const int fd = open("/etc/hosts", O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return;
  size_t held = 0;
  int more = 1, skips = 0; /* the rest of a line that no window holds */
  while (more) {
    const ssize_t got = read(fd, window + held, WINDOW - held);
    if (got < 0 && errno == EINTR)
      continue;
    more = got > 0;
    held += more ? (size_t)got : 0;
    if (skips) {
      size_t end = 0;
      while (end < held && window[end] != '\n')
        end++;
      for (size_t k = end; k < held; k++)
        window[k - end] = window[k];
      held -= end;
      skips = !held;
    }
    size_t whole = held;
    while (more && whole && window[whole - 1] != '\n')
      whole--;
    uint64_t at = 0;
    for (;;) {
      if (ery_listed(window, whole, (const unsigned char *)host, strlen(host),
                     at, &at)
              .code ||
          !at)
        break;
      unsigned char address[16];
      const unsigned size =
          address_of(window + begins(at), length(at), address);
      if (size && (size == kinds[0].size || size == kinds[1].size))
        keep(f, address, size);
      at = begins(at) + length(at);
    }
    if (!whole && held == WINDOW) {
      held = 0;
      skips = 1;
    } else {
      for (size_t k = whole; k < held; k++)
        window[k - whole] = window[k];
      held -= whole;
    }
  }
  close(fd);
}
/* Its first bytes, as whole lines. Half an address would be another one. */
static size_t read_config(void) {
  const int fd = open("/etc/resolv.conf", O_RDONLY | O_CLOEXEC);
  size_t n = 0;
  if (fd < 0)
    return 0;
  while (n < WINDOW) {
    const ssize_t got = read(fd, config + n, WINDOW - n);
    if (got < 0 && errno == EINTR)
      continue;
    if (got <= 0)
      break;
    n += (size_t)got;
  }
  close(fd);
  if (n == WINDOW)
    while (n && config[n - 1] != '\n')
      n--;
  return n;
}
static uint64_t option(size_t n, const char *name, uint64_t otherwise,
                       uint64_t most) {
  uint64_t v = otherwise;
  return ery_option(config, n, (const unsigned char *)name, strlen(name),
                    otherwise, most, &v)
                 .code
             ? otherwise
             : v;
}
/* Waits until the socket is ready, in steps that see a signal. 1 if it is, 0 if
   the time is over, -1 if somebody ended the program's wait. */
static int ready(int fd, short what, uint64_t until) {
  for (;;) {
    if (nx_interrupted())
      return -1;
    const uint64_t at = nx_now();
    if (at >= until)
      return 0;
    const uint64_t left = (until - at - 1) / 1000000 + 1;
    struct pollfd p = {fd, what, 0};
    const int r = poll(&p, 1, left < 50 ? (int)left : 50);
    if (r > 0)
      return 1;
    if (r < 0 && errno != EINTR)
      return 0;
  }
}
static int open_to(const struct sockaddr_storage *server, socklen_t n,
                   int type) {
  const int fd = socket(server->ss_family, type, 0);
  if (fd < 0)
    return -1;
  if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0 ||
      fcntl(fd, F_SETFD, FD_CLOEXEC) < 0 ||
      (connect(fd, (const struct sockaddr *)server, n) &&
       errno != EINPROGRESS)) {
    close(fd);
    return -1;
  }
  return fd;
}
static void judge(Query *q, size_t n, const unsigned char *bytes) {
  uint64_t said = TROUBLE;
  if (ery_answer(bytes, n, q->text, q->n, q->address, sizeof q->address, &said)
          .code)
    said = IGNORED; /* a trap, which no answer should bring about */
  q->said = said;
}
/* All of `n` bytes one way or the other. */
static int transfer(int fd, unsigned char *at, size_t n, int out,
                    uint64_t until) {
  while (n) {
    const int is = ready(fd, out ? POLLOUT : POLLIN, until);
    if (is != 1)
      return is;
    const ssize_t k = out ? write(fd, at, n) : read(fd, at, n);
    if (k < 0 && (errno == EAGAIN || errno == EINTR))
      continue;
    if (k <= 0)
      return 0;
    at += k;
    n -= (size_t)k;
  }
  return 1;
}
static int over_tcp(Query *q, const struct sockaddr_storage *server,
                    socklen_t len, uint64_t until) {
  const int fd = open_to(server, len, SOCK_STREAM);
  q->said = TROUBLE;
  if (fd < 0)
    return 1;
  packet[0] = (unsigned char)(q->n >> 8);
  packet[1] = (unsigned char)q->n;
  memcpy(packet + 2, q->text, q->n);
  int is = transfer(fd, packet, q->n + 2, 1, until);
  if (is == 1)
    is = transfer(fd, packet, 2, 0, until);
  if (is == 1) {
    const size_t n = (size_t)packet[0] << 8 | packet[1];
    is = transfer(fd, packet, n, 0, until);
    if (is == 1) {
      judge(q, n, packet);
      if (q->said == IGNORED || q->said == CUT)
        q->said = TROUBLE;
    }
  }
  close(fd);
  return is < 0 ? -1 : 1;
}
static int waits(const Query *q) { return q->size && q->said == IGNORED; }
/* Both questions to one server. -1 if the program's wait was ended. */
static int ask(Query q[2], const struct sockaddr_storage *server, socklen_t len,
               uint64_t until) {
  const int fd = open_to(server, len, SOCK_DGRAM);
  if (fd < 0)
    return 0;
  for (unsigned k = 0; k < 2; k++)
    if (waits(&q[k]) && write(fd, q[k].text, q[k].n) != (ssize_t)q[k].n) {
      close(fd);
      return 0;
    }
  int is = 1;
  while ((waits(&q[0]) || waits(&q[1])) &&
         (is = ready(fd, POLLIN, until)) == 1) {
    const ssize_t n = read(fd, packet, PACKET);
    if (n < 0 && (errno == EAGAIN || errno == EINTR))
      continue;
    if (n < 0) /* nobody listens there */
      break;
    for (unsigned k = 0; k < 2; k++)
      if (waits(&q[k]))
        judge(&q[k], (size_t)n, packet);
    /* At once, and with half of the time if the other one may still come. */
    for (unsigned k = 0; k < 2; k++)
      if (q[k].size && q[k].said == CUT) {
        const uint64_t at = nx_now(), left = until > at ? until - at : 0;
        if (over_tcp(&q[k], server, len,
                     waits(&q[1 - k]) ? at + left / 2 : until) < 0) {
          close(fd);
          return -1;
        }
      }
  }
  close(fd);
  for (unsigned k = 0; k < 2; k++) /* the next server may know */
    if (q[k].said == TROUBLE)
      q[k].said = IGNORED;
  return is < 0 ? -1 : 0;
}
/* Asks the servers in turn until both questions have an answer, all had their
   tries or the time is over. -1 if the program's wait was ended. */
static int ask_all(const Found *f, Query q[2], size_t configured) {
  const uint64_t seconds = option(configured, "timeout", 5, 30);
  const uint64_t tries = option(configured, "attempts", 2, 5);
  for (uint64_t round = 0; round < tries; round++)
    for (unsigned s = 0; s < SERVERS; s++) {
      unsigned char is[16] = {127, 0, 0, 1};
      unsigned size = 4; /* without a server that is named, the one here */
      uint64_t at = 0;
      if (ery_nameserver(config, configured, s, &at).code || (!at && s))
        break;
      if (at && !(size = address_of(config + begins(at), length(at), is)))
        continue;
      struct sockaddr_storage server;
      socklen_t len;
      Found one = {&server, &len, 0, 53, 0};
      keep(&one, is, size);
      if (ended(f->deadline))
        return 0;
      uint64_t until = nx_now() + (seconds ? seconds : 1) * 1000000000u;
      if (f->deadline && f->deadline < until)
        until = f->deadline;
      if (ask(q, &server, len, until) < 0)
        return -1;
      if (!waits(&q[0]) && !waits(&q[1]))
        return 0;
    }
  return 0;
}
/* 1 if the name has an address, 0 if it has none, 2 if no server said so and -1
   if the program's wait was ended. */
static int look_up(Found *f, const char *host, size_t n, Query q[2],
                   size_t configured) {
  for (unsigned k = 0; k < 2; k++) {
    uint16_t id;
    uint64_t made = 0;
    q[k].said = IGNORED;
    if (!q[k].size)
      continue;
    if (getrandom(&id, sizeof id, 0) != (ssize_t)sizeof id ||
        ery_question((const unsigned char *)host, n, q[k].size == 4 ? 1 : 28,
                     id, q[k].text, sizeof q[k].text, &made)
            .code ||
        !made)
      return 0;
    q[k].n = (size_t)made;
  }
  if (ask_all(f, q, configured) < 0)
    return -1;
  for (unsigned k = 0; k < 2; k++)
    for (uint64_t j = 0; q[k].size && q[k].said < IGNORED && j < q[k].said; j++)
      keep(f, q[k].address + j * q[k].size, q[k].size);
  if (f->count)
    return 1;
  return (!q[0].size || waits(&q[0])) && (!q[1].size || waits(&q[1])) ? 2 : 0;
}
/* The same with each domain of the search list, as C libraries do: a name with
   fewer dots than `ndots` is looked for there first, any other last. */
static int search(Found *f, const char *host, Query q[2]) {
  const size_t n = strlen(host), configured = read_config();
  size_t dots = 0;
  for (size_t k = 0; k < n; k++)
    dots += host[k] == '.';
  const int whole = host[n - 1] == '.';
  const int first = whole || dots >= option(configured, "ndots", 1, 15);
  int is = first ? look_up(f, host, n, q, configured) : 0;
  for (unsigned d = 0; !is && !whole && d < DOMAINS && !ended(f->deadline);
       d++) {
    char name[256];
    uint64_t at = 0;
    if (ery_search_domain(config, configured, d, &at).code || !at)
      break;
    const size_t m = length(at);
    if (n + 1 + m >= sizeof name || (m == 1 && config[begins(at)] == '.'))
      continue;
    memcpy(name, host, n);
    name[n] = '.';
    memcpy(name + n + 1, config + begins(at), m);
    name[n + 1 + m] = 0;
    is = look_up(f, name, n + 1 + m, q, configured);
  }
  if (!is && !first && !ended(f->deadline))
    is = look_up(f, host, n, q, configured);
  return is;
}
/* `localhost` and what ends with it never leave the host (RFC 6761). */
static int is_local(const char *host) {
  static const char local[] = "localhost";
  size_t n = strlen(host);
  n -= n && host[n - 1] == '.';
  if (n < sizeof local - 1 ||
      (n >= sizeof local && host[n - sizeof local] != '.'))
    return 0;
  for (size_t k = 0; k < sizeof local - 1; k++)
    if ((host[n - sizeof local + 1 + k] | 0x20) != local[k])
      return 0;
  return 1;
}
/* IPv6 first, and behind all others what this host has no way to. */
static void sort(Found *f) {
  struct sockaddr_storage was[NX_MAX_ADDRS];
  socklen_t len[NX_MAX_ADDRS];
  unsigned char rank[NX_MAX_ADDRS];
  int n = 0;
  for (int k = 0; k < f->count; k++) {
    memcpy(&was[k], &f->addr[k], sizeof was[k]);
    len[k] = f->len[k];
    const int fd = open_to(&was[k], len[k], SOCK_DGRAM);
    rank[k] = (unsigned char)((fd < 0) * 2 + (was[k].ss_family == AF_INET));
    if (fd >= 0)
      close(fd);
  }
  for (unsigned r = 0; r < 4; r++)
    for (int k = 0; k < f->count; k++)
      if (rank[k] == r) {
        memcpy(&f->addr[n], &was[k], sizeof was[k]);
        f->len[n++] = len[k];
      }
}
NetOutcome nx_resolve_addrs(const char *host, uint16_t port, uint64_t flags,
                            uint64_t deadline,
                            struct sockaddr_storage addrs[NX_MAX_ADDRS],
                            socklen_t lens[NX_MAX_ADDRS], int *count) {
  Found f = {addrs, lens, 0, port, deadline};
  Query q[2];
  q[0].size = flags & 8 ? 0 : 4;
  q[1].size = flags & 4 ? 0 : 16;
  *count = 0;
  if (ended(deadline))
    return NET_EXPIRED;
  if (nx_interrupted())
    return NET_CLOSED;
  if (!host[0])
    return NET_REFUSED;
  look_in_hosts(&f, host, q);
  if (!f.count && is_local(host)) {
    static const unsigned char here[2][16] = {{127, 0, 0, 1}, {[15] = 1}};
    for (unsigned k = 0; k < 2; k++)
      if (q[k].size)
        keep(&f, here[k], q[k].size);
  } else if (!f.count && search(&f, host, q) < 0)
    return NET_CLOSED;
  if (ended(deadline))
    return NET_EXPIRED;
  if (!f.count)
    return NET_REFUSED;
  sort(&f);
  *count = f.count;
  return NET_OK;
}

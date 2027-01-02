/* Names of hosts for native programs of Linux: what tooling/erydan/resolver.ery
   reads in files and answers, byte for byte, and what runtime/netx/netx_names.c
   does with servers that answer, lie, cut, fail or say nothing. The runtime is
   compiled here over the C library, with the two files in a directory of the
   test and port 53 at a server of the test. */
#define _GNU_SOURCE
#include "../../runtime/netx/netx_internal.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static char directory[] = P_tmpdir "/ery-names-XXXXXX";
static uint16_t serving; /* of the server here */
static unsigned asked;   /* how many sockets went to port 53 */
static uint64_t stop_at; /* when the program is told to end, 0 for never */

uint64_t nx_now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
int nx_interrupted(void) { return stop_at && nx_now() >= stop_at; }
static int file_of(const char *path, int flags) {
  char name[256];
  REQUIRE(!strncmp(path, "/etc/", 5));
  snprintf(name, sizeof name, "%s/%s", directory, path + 5);
  return open(name, flags);
}
/* 127.0.0.1 answers, nobody listens at 127.0.0.2, and ::1 is for the order of
   addresses only. */
static int reach(int fd, const struct sockaddr *to, socklen_t n) {
  struct sockaddr_in there;
  if (to->sa_family == AF_INET6) {
    errno = ENETUNREACH;
    return -1;
  }
  memcpy(&there, to, sizeof there);
  if (there.sin_port == htons(53)) {
    asked++;
    there.sin_port = htons(serving);
  }
  return connect(fd, (const struct sockaddr *)&there, n);
}
#define open(path, flags) file_of(path, flags)
#define connect(fd, to, n) reach(fd, to, n)
#include "../../runtime/netx/netx_names.c"
#undef open
#undef connect

/* The reader of answers, without a socket. */
static uint64_t question(const char *name, unsigned kind, unsigned id,
                         unsigned char *out, size_t room) {
  uint64_t n = 99;
  REQUIRE(!ery_question((const unsigned char *)name, strlen(name), kind, id,
                        out, room, &n)
               .code);
  return n;
}
static void questions(void) {
  static const unsigned char is[] = "\x12\x34\1\0\0\1\0\0\0\0\0\0"
                                    "\1a\2bc\0\0\x1c\0\1";
  unsigned char out[300];
  char name[300];
  const size_t n = sizeof is - 1;
  REQUIRE(question("a.bc", 28, 0x1234, out, sizeof out) == n &&
          !memcmp(out, is, n));
  REQUIRE(question("a.bc.", 28, 0x1234, out, n) == n && !memcmp(out, is, n));
  REQUIRE(!question("a.bc", 28, 1, out, n - 1));
  static const char *const none[] = {"",      ".",     "..",  ".a",
                                     "a..b",  "a..",   "a b", "a\nb",
                                     "a\x7f", "a\xc3", "a\tb"};
  for (size_t k = 0; k < sizeof none / sizeof *none; k++)
    REQUIRE(!question(none[k], 1, 1, out, sizeof out));
  /* 63 bytes of a label and 253 of a name are the most. */
  memset(name, 'a', sizeof name);
  name[63] = 0;
  REQUIRE(question(name, 1, 1, out, sizeof out) == 63 + 18 && out[12] == 63);
  name[63] = 'a';
  name[64] = 0;
  REQUIRE(!question(name, 1, 1, out, sizeof out));
  for (unsigned k = 0; k < 254; k++)
    name[k] = k % 50 == 49 ? '.' : 'a';
  name[253] = 0;
  REQUIRE(question(name, 1, 1, out, sizeof out) == 253 + 18);
  name[253] = 'a';
  name[254] = 0;
  REQUIRE(!question(name, 1, 1, out, sizeof out));
}
static unsigned char address[256];
static uint64_t answered(const unsigned char *b, size_t n,
                         const unsigned char *q, size_t m) {
  /* In a place of its own size, so that a sanitizer sees a byte too far. */
  unsigned char *copy = malloc(n ? n : 1);
  uint64_t said = 0;
  REQUIRE(copy);
  memcpy(copy, b, n);
  memset(address, 0, sizeof address);
  REQUIRE(!ery_answer(copy, n, q, m, address, sizeof address, &said).code);
  free(copy);
  return said;
}
#define HEAD(flags, code, count)                                               \
  "\0\7" flags code "\0\1" count "\0\0\0\0\1a\2bc\0\0\1\0\1"
#define A "\0\1\0\1\0\0\0\1\0\4"
#define CNAME "\0\5\0\1\0\0\0\1\0"
#define SAID(text) answered((const unsigned char *)text, sizeof text - 1, q, m)
static void answers(void) {
  unsigned char q[64];
  const size_t m = (size_t)question("a.bc", 1, 7, q, sizeof q);
  const unsigned char first[] = {192, 0, 2, 1}, second[] = {192, 0, 2, 2};
  REQUIRE(m == 22);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\xc0\x0c" A "\xc0\0\2\1") == 1 &&
          !memcmp(address, first, 4));
  /* The name in full and in capitals, and a second address. */
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\2") "\1A\2bC\0" A "\xc0\0\2\1"
                                            "\1a\xc0\x0e" A
                                            "\xc0\0\2\2") == 2 &&
          !memcmp(address, first, 4) && !memcmp(address + 4, second, 4));
  /* Another name for it, before and behind what that name has. */
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\2") "\xc0\x0c" CNAME "\3"
                                            "\1x\0"
                                            "\1x\0" A "\xc0\0\2\1") == 1 &&
          !memcmp(address, first, 4));
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\2") "\1x\0" A "\xc0\0\2\2"
                                            "\xc0\x0c" CNAME "\3"
                                            "\1x\0") == 1 &&
          !memcmp(address, second, 4));
  /* The address of a name that nobody asked for, another class and another
     size are none. */
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\1x\0" A "\xc0\0\2\1") == NO_SUCH);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\xc0\x0c"
                                            "\0\1\0\3\0\0\0\1\0\4\xc0\0\2\1") ==
          NO_SUCH);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\xc0\x0c"
                                            "\0\1\0\1\0\0\0\1\0\3\xc0\0\2") ==
          NO_SUCH);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\0")) == NO_SUCH);
  /* A name that is longer or shorter than its record leads nowhere, though what
     lies behind it would do. */
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\2") "\xc0\x0c" CNAME "\0"
                                            "\1x\0" A "\xc0\0\2\1") == NO_SUCH);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\2") "\xc0\x0c" CNAME "\4"
                                            "\1x\0\0"
                                            "\1x\0" A "\xc0\0\2\1") == NO_SUCH);
  /* Names that lead to each other. */
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\xc0\x0c" CNAME "\2\xc0\x0c") ==
          TROUBLE);
  /* What the head says. */
  REQUIRE(SAID(HEAD("\x81", "\x83", "\0\0")) == NO_SUCH);
  REQUIRE(SAID(HEAD("\x81", "\x82", "\0\0")) == TROUBLE);
  REQUIRE(SAID(HEAD("\x81", "\x85", "\0\0")) == TROUBLE);
  REQUIRE(SAID(HEAD("\x83", "\x80", "\0\0")) == CUT);
  /* No answer to this question. */
  REQUIRE(SAID(HEAD("\1", "\x80", "\0\0")) == IGNORED);
  REQUIRE(SAID(HEAD("\x89", "\x80", "\0\0")) == IGNORED);
  REQUIRE(SAID("\0\6\x81\x80\0\1\0\0\0\0\0\0\1a\2bc\0\0\1\0\1") == IGNORED);
  REQUIRE(SAID("\0\7\x81\x80\0\1\0\0\0\0\0\0\1a\2bd\0\0\1\0\1") == IGNORED);
  REQUIRE(SAID("\0\7\x81\x80\0\1\0\0\0\0\0\0\1a\2bc\0\0\x1c\0\1") == IGNORED);
  REQUIRE(SAID("\0\7\x81\x80\0\0\0\0\0\0\0\0\1a\2bc\0\0\1\0\1") == IGNORED);
  REQUIRE(SAID("") == IGNORED);
  /* Pointers that stand still, go on or leave, labels of no kind and ends. */
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\xc0\x16" A "\xc0\0\2\1") ==
          NO_SUCH);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\xc0\x18" A "\xc0\0\2\1") ==
          NO_SUCH);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\xff\xff" A "\xc0\0\2\1") ==
          NO_SUCH);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\x81\0" A "\xc0\0\2\1") ==
          TROUBLE);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\xc0") == TROUBLE);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\2") "\xc0\x0c" A "\xc0\0\2\1") ==
          TROUBLE);
  REQUIRE(SAID(HEAD("\x81", "\x80", "\0\1") "\xc0\x0c"
                                            "\0\1\0\1\0\0\0\1\0\5\xc0\0\2\1") ==
          TROUBLE);
  /* Every prefix of a good answer, and the answer with any byte changed, ends
     without a trap and never gives more than one address. */
  static const unsigned char good[] =
      HEAD("\x81", "\x80", "\0\2") "\xc0\x0c" CNAME "\4\1x\xc0\x0e"
                                   "\xc0\x22" A "\xc0\0\2\1";
  REQUIRE(answered(good, sizeof good - 1, q, m) == 1 &&
          !memcmp(address, first, 4));
  for (size_t n = 0; n < sizeof good - 1; n++)
    REQUIRE(answered(good, n, q, m) >= IGNORED);
  for (size_t at = 0; at < sizeof good - 1; at++)
    for (unsigned v = 0; v < 256; v++) {
      unsigned char bad[sizeof good];
      memcpy(bad, good, sizeof good);
      bad[at] = (unsigned char)v;
      const uint64_t said = answered(bad, sizeof good - 1, q, m);
      REQUIRE(said == 1 || (said >= IGNORED && said <= TROUBLE));
    }
}
static void config_of(const char *t, size_t nth, const char *server,
                      const char *domain, unsigned dots) {
  const unsigned char *b = (const unsigned char *)t;
  uint64_t at = 0, v = 0;
  for (size_t k = 0; k <= nth && (at || !k); k++)
    REQUIRE(!ery_nameserver(b, strlen(t), begins(at) + length(at), &at).code);
  REQUIRE(length(at) == strlen(server) &&
          !memcmp(t + begins(at), server, length(at)));
  REQUIRE(!ery_search_domain(b, strlen(t), nth, &at).code);
  REQUIRE(length(at) == strlen(domain) &&
          !memcmp(t + begins(at), domain, length(at)));
  REQUIRE(
      !ery_option(b, strlen(t), (const unsigned char *)"ndots", 5, 1, 15, &v)
           .code &&
      v == dots);
}
static void configs(void) {
  static const char some[] =
      "# nameserver 9.9.9.9\n;search no\nnameserver 1.1.1.1 # one\r\n"
      "nameserver\t2.2.2.2\nnameservers 3.3.3.3\nsearch a b\nsearch c d\n"
      "options rotate ndots:3 ndots:x\noptions\nnameserver ::1";
  config_of(some, 0, "1.1.1.1", "c", 3);
  config_of(some, 1, "2.2.2.2", "d", 3);
  config_of(some, 2, "::1", "", 3);
  config_of(some, 3, "", "", 3);
  config_of("domain e\noptions ndots:999999999999999999999999", 0, "", "e", 15);
  config_of("domain e\nsearch f", 0, "", "f", 1);
  /* The last line that names something, of either kind. */
  config_of("search e f\ndomain g h\nsearch\ndomain\t# i", 0, "", "g", 1);
  config_of("search e f\ndomain g h", 1, "", "", 1);
  /* What is behind the address is no server. */
  config_of("nameserver\nnameserver 1.1.1.1 ; 8.8.8.8 b\nnameserver 2.2.2.2", 0,
            "1.1.1.1", "", 1);
  config_of("nameserver\nnameserver 1.1.1.1 ; 8.8.8.8 b\nnameserver 2.2.2.2", 1,
            "2.2.2.2", "", 1);
  config_of("options ndots:", 0, "", "", 1);
  config_of("", 0, "", "", 1);
}

/* The servers of a file: with a zone by name and by number, and with lines that
   are none, which take no place. */
static void servers(void) {
  static const char some[] =
      "nameserver fe80::1%lo\nnameserver fe80::2%no-such\nnameserver x\n"
      "nameserver 1.1.1.1%lo\nnameserver fe80::3%4294967296\n"
      "nameserver fe80::4%\nnameserver fe80::5%7\nnameserver 2.2.2.2 ; a b\n"
      "nameserver 3.3.3.3\n";
  struct sockaddr_storage to[SERVERS];
  socklen_t len[SERVERS];
  const struct sockaddr_in6 *six = (const void *)to;
  memcpy(config, some, sizeof some - 1);
  REQUIRE(servers_of(sizeof some - 1, to, len) == 3);
  REQUIRE(six->sin6_family == AF_INET6 && six->sin6_addr.s6_addr[15] == 1 &&
          six->sin6_scope_id == if_nametoindex("lo") && six->sin6_scope_id &&
          six->sin6_port == htons(53) && len[0] == sizeof *six);
  six = (const void *)&to[1];
  REQUIRE(six->sin6_addr.s6_addr[15] == 5 && six->sin6_scope_id == 7);
  REQUIRE(to[2].ss_family == AF_INET && len[2] == sizeof(struct sockaddr_in) &&
          ((const struct sockaddr_in *)&to[2])->sin_addr.s_addr ==
              htonl(0x02020202));
  REQUIRE(servers_of(0, to, len) == 1 &&
          ((const struct sockaddr_in *)to)->sin_addr.s_addr ==
              htonl(INADDR_LOOPBACK));
}
/* What an address is worth, from the one of this host that it is reached from.
   An IPv4 address is written as the file of hosts has it. */
static uint64_t worth(const char *source, const char *to) {
  struct sockaddr_storage a;
  unsigned char b[2][16];
  const char *text[2] = {source, to};
  for (unsigned k = 0; k < 2; k++) {
    REQUIRE(server_of((const unsigned char *)text[k], strlen(text[k]), &a));
    bytes_of(&a, b[k]);
  }
  uint64_t rank = 0;
  REQUIRE(!ery_rank(b[0], 16, b[1], 16, &rank).code);
  return rank;
}
static void ranks(void) {
  static const struct {
    const char *source, *first, *from, *second;
  } some[] = {
      /* A source that reaches as far as the address. */
      {"2001:db8:1::2", "2001:db8:1::1", "169.254.13.78", "198.51.100.121"},
      {"198.51.100.117", "198.51.100.121", "fe80::1", "2001:db8:1::1"},
      {"10.0.0.2", "192.0.2.1", "::1", "2001:db8:1::1"},
      {"10.0.0.2", "192.0.2.1", "fec0::2", "2001:db8:1::1"},
      /* One of the same kind: a private one leads to no global one. */
      {"10.0.0.2", "192.0.2.1", "fd00::2", "2001:db8:1::1"},
      {"2002:c633:6401::2", "2002:c633:6401::1", "2002:c633:6401::2",
       "2001:db8:1::1"},
      {"10.0.0.2", "192.0.2.1", "2001::2", "2001:db8:1::1"},
      {"10.0.0.2", "192.0.2.1", "3ffe::2", "2001:db8:1::1"},
      {"10.0.0.2", "192.0.2.1", "::5", "2001:db8:1::1"},
      /* Then IPv6, and behind IPv4 what is a detour or of one site. */
      {"2001:db8:1::2", "2001:db8:1::1", "10.1.2.4", "10.1.2.3"},
      {"::1", "::1", "127.0.0.1", "127.0.0.1"},
      {"10.0.0.2", "192.0.2.1", "2002:c633:6401::2", "2002:c633:6401::1"},
      {"10.0.0.2", "192.0.2.1", "fd00::2", "fd00::1"},
      {"10.0.0.2", "192.0.2.1", "2001::2", "2001::1"},
      /* Then what is nearer. */
      {"fe80::2", "fe80::1", "2001:db8:1::2", "2001:db8:1::1"},
      {"169.254.1.1", "169.254.1.2", "10.0.0.2", "192.0.2.1"},
      {"fe80::2", "ff02::1", "2001:db8:1::2", "2001:db8:1::1"},
  };
  for (size_t k = 0; k < sizeof some / sizeof *some; k++)
    if (worth(some[k].source, some[k].first) >=
        worth(some[k].from, some[k].second)) {
      fprintf(stderr, "%s is not before %s\n", some[k].first, some[k].second);
      exit(1);
    }
  REQUIRE(worth("10.0.0.2", "192.0.2.1") == worth("10.0.0.2", "192.0.2.9"));
  uint64_t rank = 0;
  const unsigned char few[16] = {0};
  REQUIRE(!ery_rank(few, 15, few, 16, &rank).code && rank >> 32);
  REQUIRE(!ery_rank(few, 16, few, 4, &rank).code && rank >> 32);
}

/* The server. The first label of a name says how it is answered. */
static size_t record(unsigned char *to, unsigned kind, unsigned last) {
  const unsigned size = kind == 1 ? 4 : 16;
  static const unsigned char v6[16] = {0x20, 1, 0xd, 0xb8};
  memcpy(to, "\xc0\x0c\0\0\0\1\0\0\0\1\0", 11);
  to[3] = (unsigned char)kind;
  to[11] = (unsigned char)size;
  if (kind == 1)
    memcpy(to + 12, "\xc0\0\2", 3);
  else
    memcpy(to + 12, v6, 16);
  to[11 + size] = (unsigned char)last;
  return 12 + size;
}
/* Whether the question is for a name that begins so. */
static int begins_with(const unsigned char *q, const char *label) {
  return q[12] == strlen(label) && !memcmp(q + 13, label, q[12]);
}
static size_t respond(unsigned char *q, size_t n, bool tcp) {
  const unsigned kind = q[n - 3];
  q[2] = 0x81;
  q[3] = 0x80;
  if (strstr((const char *)q + 12, "\4corp")) /* a domain that it refuses */
    q[3] = 0x85;
  else if (begins_with(q, "fails") || (begins_with(q, "half") && kind == 28))
    q[3] = 0x82;
  else if (begins_with(q, "none") || begins_with(q, "short"))
    q[3] = 0x83;
  else if ((begins_with(q, "cut") || begins_with(q, "lone")) && !tcp)
    q[2] = 0x83;
  else if (begins_with(q, "many") || begins_with(q, "cut") ||
           begins_with(q, "lone")) {
    q[7] = kind == 1 ? 20 : 0;
    for (unsigned k = 0; k < q[7]; k++)
      n += record(q + n, 1, k + 1);
  } else if (!begins_with(q, "four") || kind == 1) {
    q[7] = 1;
    n += record(q + n, kind, 7);
  }
  return n;
}
static void serve(int udp, int tcp, int told) {
  for (;;) {
    unsigned char q[2048];
    struct sockaddr_storage from;
    socklen_t len = sizeof from;
    struct pollfd two[2] = {{udp, POLLIN, 0}, {tcp, POLLIN, 0}};
    REQUIRE(poll(two, 2, -1) > 0);
    if (two[1].revents) {
      const int c = accept(tcp, NULL, NULL);
      REQUIRE(c >= 0 && read(c, q, 2) == 2);
      const ssize_t n = read(c, q + 2, q[1]);
      REQUIRE(n == q[1]);
      const size_t m = respond(q + 2, (size_t)n, true);
      q[0] = (unsigned char)(m >> 8);
      q[1] = (unsigned char)m;
      for (size_t k = 0; k < m + 2; k += 100) /* in pieces */
        REQUIRE(write(c, q + k, m + 2 - k < 100 ? m + 2 - k : 100) > 0);
      close(c);
      continue;
    }
    const ssize_t got =
        recvfrom(udp, q, 512, 0, (struct sockaddr *)&from, &len);
    REQUIRE(got > 17);
    size_t n = (size_t)got;
    /* What was asked for, for the test to read. */
    REQUIRE(write(told, q + 12, n - 16) > 0);
#define BACK(b, size)                                                          \
  REQUIRE(sendto(udp, b, size, 0, (struct sockaddr *)&from, len) ==            \
          (ssize_t)(size))
    if (begins_with(q, "silent") ||
        (begins_with(q, "lone") && q[n - 3] == 28) ||
        (begins_with(q, "drops") && q[n - 3] == 28) ||
        (begins_with(q, "holds") && q[n - 3] == 1))
      continue;
    if (begins_with(q, "forged")) { /* before the right one */
      unsigned char lie[2048];
      memcpy(lie, q, n);
      const size_t m = respond(lie, n, false);
      lie[m - 1] = 66;
      lie[0] ^= 1; /* other bits */
      BACK(lie, m);
      lie[0] ^= 1;
      lie[14] ^= 1; /* another name */
      BACK(lie, m);
      BACK(q, n); /* the question itself */
      BACK(q, 3);
    }
    if (begins_with(q, "broken")) {
      n = respond(q, n, false) - 1;
      BACK(q, n);
      continue;
    }
    n = respond(q, n, false);
    BACK(q, n);
  }
}
static void put(const char *name, const char *text) {
  char path[256];
  snprintf(path, sizeof path, "%s/%s", directory, name);
  FILE *f = fopen(path, "w");
  REQUIRE(f && fputs(text, f) >= 0 && !fclose(f));
}
static struct sockaddr_storage addrs[NX_MAX_ADDRS];
static socklen_t lens[NX_MAX_ADDRS];
static int count;
static NetOutcome find(const char *host, uint64_t flags, unsigned ms) {
  memset(addrs, 0x5a, sizeof addrs);
  return nx_resolve_addrs(host, 80, flags, ms ? nx_now() + ms * 1000000ull : 0,
                          addrs, lens, &count);
}
static bool is(int k, const char *expected) {
  char text[INET6_ADDRSTRLEN];
  const struct sockaddr_in *v4 = (const void *)&addrs[k];
  const struct sockaddr_in6 *v6 = (const void *)&addrs[k];
  const bool four = addrs[k].ss_family == AF_INET;
  REQUIRE(k < count && (four ? v4->sin_port : v6->sin6_port) == htons(80) &&
          lens[k] == (four ? sizeof *v4 : sizeof *v6));
  REQUIRE(inet_ntop(addrs[k].ss_family,
                    four ? (const void *)&v4->sin_addr : &v6->sin6_addr, text,
                    sizeof text));
  return !strcmp(text, expected);
}
/* The names that were asked for over UDP since the last time, each once. */
static void heard(int from, const char *names) {
  char text[2048], *to = text, last[300] = "";
  unsigned char all[4096];
  size_t n = 0;
  struct pollfd p = {from, POLLIN, 0};
  while (poll(&p, 1, 0) > 0) {
    const ssize_t k = read(from, all + n, sizeof all - n);
    REQUIRE(k > 0);
    n += (size_t)k;
  }
  for (size_t at = 0; at < n;) {
    char name[300];
    size_t m = 0;
    while (all[at]) {
      memcpy(name + m, all + at + 1, all[at]);
      m += all[at];
      name[m++] = '.';
      at += all[at] + 1u;
    }
    name[m] = 0;
    at++;
    if (strcmp(name, last))
      to += sprintf(to, "%s ", name);
    strcpy(last, name);
  }
  *to = 0;
  if (strcmp(text, names)) {
    fprintf(stderr, "asked for `%s` and not `%s`\n", text, names);
    exit(1);
  }
}
static pid_t server;
static void end(void) {
  char path[256];
  if (server > 0) {
    kill(server, SIGKILL);
    waitpid(server, NULL, 0);
  }
  static const char *const files[] = {"hosts", "resolv.conf"};
  for (unsigned k = 0; k < 2; k++) {
    snprintf(path, sizeof path, "%s/%s", directory, files[k]);
    unlink(path);
  }
  rmdir(directory);
}
static int begin(void) {
  struct sockaddr_in here = {.sin_family = AF_INET,
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t n = sizeof here;
  int udp, tcp, told[2];
  for (unsigned tries = 0;; tries++) { /* one number for both */
    REQUIRE(tries < 50);
    here.sin_port = 0;
    REQUIRE((udp = socket(AF_INET, SOCK_DGRAM, 0)) >= 0 &&
            (tcp = socket(AF_INET, SOCK_STREAM, 0)) >= 0);
    REQUIRE(!bind(udp, (struct sockaddr *)&here, n) &&
            !getsockname(udp, (struct sockaddr *)&here, &n));
    if (!bind(tcp, (struct sockaddr *)&here, n) && !listen(tcp, 8))
      break;
    close(udp);
    close(tcp);
  }
  serving = ntohs(here.sin_port);
  REQUIRE(!pipe(told) && (server = fork()) >= 0);
  if (!server) {
    alarm(50);
    serve(udp, tcp, told[1]);
  }
  close(udp);
  close(tcp);
  close(told[1]);
  return told[0];
}
static void names(int told) {
  /* The file comes first, and nobody is asked for what it has. */
  put("hosts", "# a comment\n1.2.3.4 one two # three\n::5 Two\n9.9.9.9.9 two\n"
               "5.6.7.8 two\n1.1.1.1 whole.\n6.6.6.6 last");
  put("resolv.conf", "nameserver 127.0.0.1\noptions timeout:1 attempts:1\n");
  REQUIRE(find("TWO", 0, 0) == NET_OK && count == 3 && is(0, "1.2.3.4") &&
          is(1, "5.6.7.8") && is(2, "::5")); /* no way to the last */
  REQUIRE(find("two", 4, 0) == NET_OK && count == 2);
  REQUIRE(find("two", 8, 0) == NET_OK && count == 1 && is(0, "::5"));
  REQUIRE(find("last.", 0, 0) == NET_OK && count == 1 && is(0, "6.6.6.6"));
  /* This host is never asked for elsewhere. */
  REQUIRE(find("localhost", 0, 0) == NET_OK && count == 2 &&
          is(0, "127.0.0.1") && is(1, "::1"));
  REQUIRE(find("a.LocalHost.", 4, 0) == NET_OK && count == 1);
  REQUIRE(!asked);
  heard(told, "");
  REQUIRE(find("three", 0, 0) == NET_OK); /* a comment names nothing */
  heard(told, "three. ");
  /* A file with a line that no window holds, and a name behind it. */
  static char large[3 * WINDOW];
  memset(large, 'x', sizeof large);
  memcpy(large, "7.7.7.7 early\n", 14);
  strcpy(large + 2 * WINDOW, "\n8.8.4.4 late\n");
  put("hosts", large);
  REQUIRE(find("late", 0, 0) == NET_OK && count == 1 && is(0, "8.8.4.4"));
  REQUIRE(find("early", 0, 0) == NET_OK && count == 1 && is(0, "7.7.7.7"));
  /* The end of a comment that is longer than a window is a comment. */
  memset(large, 'x', sizeof large);
  large[0] = '#';
  strcpy(large + WINDOW, "6.6.6.6 victim\n7.7.7.7 behind\n");
  put("hosts", large);
  REQUIRE(find("behind", 0, 0) == NET_OK && count == 1 && is(0, "7.7.7.7"));
  REQUIRE(find("victim", 4, 300) != NET_OK || !is(0, "6.6.6.6"));
  /* A line that one window ends in. */
  memset(large, 0, sizeof large);
  strcpy(large, "# ten\n");
  for (size_t at = 6; at < WINDOW + 64; at += 16)
    memcpy(large + at,
           at < WINDOW && at + 16 > WINDOW ? "8.8.4.4 split.a\n"
                                           : "1.1.1.1 other.a\n",
           16);
  put("hosts", large);
  REQUIRE(find("split.a", 0, 0) == NET_OK && count == 1 && is(0, "8.8.4.4"));
  put("hosts", "");
  REQUIRE(find("both.test", 0, 0) == NET_OK && count == 2 &&
          is(0, "192.0.2.7") && is(1, "2001:db8::7"));
  REQUIRE(find("four.test", 8, 0) == NET_REFUSED && !count);
  REQUIRE(find("half.test", 0, 0) == NET_OK && count == 1 &&
          is(0, "192.0.2.7"));
  REQUIRE(find("forged.test", 4, 0) == NET_OK && count == 1 &&
          is(0, "192.0.2.7"));
  REQUIRE(find("none.test", 0, 0) == NET_REFUSED && !count);
  REQUIRE(find("fails.test", 0, 0) == NET_REFUSED && !count);
  REQUIRE(find("broken.test", 0, 0) == NET_REFUSED && !count);
  REQUIRE(find("a..b", 0, 0) == NET_REFUSED && find("", 0, 0) == NET_REFUSED);
  /* Sixteen addresses are the most, and what was cut comes whole over TCP. */
  REQUIRE(find("many.test", 4, 0) == NET_OK && count == 16 &&
          is(15, "192.0.2.16"));
  asked = 0;
  REQUIRE(find("cut.test", 4, 0) == NET_OK && count == 16 &&
          is(15, "192.0.2.16") && asked == 2);
  /* Also where the other question has no answer and would take all the time. */
  REQUIRE(find("lone.test", 0, 0) == NET_OK && count == 16);
  /* One kind that nobody answers costs neither the other one nor the time. */
  uint64_t from = nx_now();
  REQUIRE(find("drops.test", 0, 4000) == NET_OK && count == 1 &&
          is(0, "192.0.2.7"));
  REQUIRE(find("holds.test", 0, 4000) == NET_OK && count == 1 &&
          is(0, "2001:db8::7"));
  REQUIRE(find("drops.test", 0, 100) == NET_OK && count == 1);
  REQUIRE(nx_now() - from < 900000000);
  heard(told,
        "victim. both.test. four.test. half.test. forged.test. none.test. "
        "fails.test. broken.test. many.test. cut.test. lone.test. "
        "drops.test. holds.test. drops.test. ");
  /* The search list: first for a name without a dot, last for another, and not
     for one that ends with a dot. */
  put("resolv.conf", "nameserver 127.0.0.2\nnameserver 127.0.0.1\n"
                     "search x.test y.test\noptions timeout:1 attempts:1\n");
  REQUIRE(find("none", 0, 0) == NET_REFUSED);
  heard(told, "none.x.test. none.y.test. none. ");
  REQUIRE(find("none.a", 0, 0) == NET_REFUSED);
  heard(told, "none.a. none.a.x.test. none.a.y.test. ");
  REQUIRE(find("none.", 0, 0) == NET_REFUSED);
  heard(told, "none. ");
  REQUIRE(find("four", 0, 0) == NET_OK && count == 1);
  heard(told, "four.x.test. ");
  /* A domain that a server cannot say anything about does not end the search.
   */
  put("resolv.conf", "nameserver 127.0.0.1\nsearch a.corp y.test\n"
                     "options ndots:5 timeout:1 attempts:1\n");
  REQUIRE(find("four", 4, 0) == NET_OK && count == 1);
  heard(told, "four.a.corp. four.y.test. ");
  put("resolv.conf", "nameserver 127.0.0.1\nsearch a.corp\n"
                     "options ndots:5 timeout:1 attempts:1\n");
  REQUIRE(find("four.x", 0, 0) == NET_OK && count == 1);
  heard(told, "four.x.a.corp. four.x. ");
  /* With an address no other server is asked for the other kind. */
  put("resolv.conf", "nameserver 127.0.0.1\nnameserver 127.0.0.1\n");
  asked = 0;
  REQUIRE(find("drops.test", 0, 0) == NET_OK && count == 1 && asked == 1);
  heard(told, "drops.test. ");
  put("resolv.conf", "nameserver 127.0.0.2\nnameserver 127.0.0.1\n"
                     "search x.test y.test\noptions timeout:1 attempts:1\n");
  /* Time: that of the caller, of the file, and a program that is told to end.
   */
  from = nx_now();
  REQUIRE(find("silent.test", 0, 200) == NET_EXPIRED && !count);
  REQUIRE(nx_now() - from >= 200000000 && nx_now() - from < 900000000);
  from = nx_now();
  REQUIRE(find("silent.test", 0, 0) == NET_REFUSED && !count);
  REQUIRE(nx_now() - from >= 1000000000 && nx_now() - from < 5000000000);
  heard(told, "silent.test. "); /* no search where nobody answers */
  stop_at = nx_now() + 100000000;
  from = nx_now();
  REQUIRE(find("silent.test", 0, 0) == NET_CLOSED);
  REQUIRE(nx_now() - from < 900000000);
  REQUIRE(find("both.test", 0, 0) == NET_CLOSED);
  stop_at = 0;
  REQUIRE(nx_resolve_addrs("localhost", 80, 0, 1, addrs, lens, &count) ==
          NET_EXPIRED);
  /* A server whose address the end of the window would make another one, and
     one at the last byte that is read. */
  for (unsigned more = 0; more < 2; more++) {
    memset(large, '\n', sizeof large);
    strcpy(large, "options timeout:1 attempts:1");
    large[28] = '\n';
    strcpy(large + WINDOW - (more ? 20 : 21), "nameserver 127.0.0.1");
    strcpy(large + (more ? WINDOW : WINDOW - 1), more ? "00\n" : "\n");
    put("resolv.conf", large);
    unsigned char is[16];
    const size_t n = read_config();
    uint64_t at = 0;
    REQUIRE(!ery_nameserver(config, n, 0, &at).code);
    REQUIRE(more ? !at && n == WINDOW - 20
                 : n == WINDOW &&
                       address_of(config + begins(at), length(at), is) == 4);
  }
  /* Without the file the server is the one of this host. */
  snprintf(large, sizeof large, "%s/resolv.conf", directory);
  REQUIRE(!unlink(large));
  REQUIRE(find("both.test", 0, 0) == NET_OK && count == 2);
}
int main(void) {
  questions();
  answers();
  configs();
  servers();
  ranks();
  REQUIRE(mkdtemp(directory));
  atexit(end);
  names(begin());
  return 0;
}

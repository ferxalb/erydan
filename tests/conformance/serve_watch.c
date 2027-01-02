/* A server of the edition whose system refuses a change of what a socket is
   watched for. The server runs in the interpreter over the runtime of sockets
   of the driver, and the test stands between the two: it says which change is
   refused, and how often. The clients are real. Each refusal has to end in a
   closed connection, in another attempt after a while, or in the end of the
   server, and never in a connection that nobody looks at or in a loop that
   does not wait. What the server asks for without a refusal is counted too. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _DEFAULT_SOURCE
#include "../../runtime/netx/netx_internal.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <dlfcn.h>
#include <sys/event.h>
#endif
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "serve_watch failed line %d: %s\n", __LINE__, #x);       \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
enum { LISTENER, CLIENT };
enum { NOTHING, TO_READ, TO_WRITE };
enum { CLOSE, WATCH };
enum { TIMEOUT = 10000, SOON = 3000, MOST_WAITS = 200 };
/* What the test and the server, which is another process, both see. */
typedef struct {
  /* Refuse the next `times` changes of this kind of socket to this mask, either
     before the system hears of them or `halfway`. */
  unsigned who, mask, times;
  bool halfway;
  unsigned unsent; /* answer that many sends with `Again` */
  unsigned calls[2][4], refused, waits;
  /* What is left of a handler that takes `before` ms longer, at the change to
     reading that follows its stream, and of others after it that take `after`.
     Then the clock as the server goes on from both, and as it closes a client. */
  unsigned before, after, stall;
  uint64_t resumed, closed;
  uint64_t first, last; /* when a change was refused */
  unsigned port;
  char said[256];
} Shared;
static volatile Shared *shared;
static pid_t server;
static uint64_t listener;

#ifdef __APPLE__
/* Two changes go to the system at once when a mask moves from reading to
   writing. This is one where only the first of them is made. */
static bool breaks;
int kevent(int queue, const struct kevent *changes, int count,
           struct kevent *events, int room, const struct timespec *until) {
  int (*real)(int, const struct kevent *, int, struct kevent *, int,
              const struct timespec *);
  *(void **)&real = dlsym(RTLD_NEXT, "kevent");
  if (breaks && count == 2) {
    if (real(queue, changes, 1, events, room, until) == 0)
      errno = ENOMEM;
    return -1;
  }
  return real(queue, changes, count, events, room, until);
}
#endif
static NetAnswer binds(void *c, const unsigned char *host, size_t n,
                       uint64_t port, uint64_t flags) {
  const NetAnswer a = nx_bind(c, host, n, port, flags);
  listener = a.count;
  return a;
}
static NetAnswer sends(void *c, uint64_t h, const unsigned char *p, size_t n) {
  if (shared->unsent) {
    shared->unsent--;
    return (NetAnswer){NET_AGAIN, 2};
  }
  return nx_send(c, h, p, n);
}
static NetAnswer waits(void *c, uint64_t until, unsigned char *ev, size_t n) {
  shared->waits++;
  if (shared->stall) {
    poll(NULL, 0, (int)shared->stall);
    shared->stall = 0;
    shared->resumed = nx_now();
  }
  return nx_wait(c, until, ev, n);
}
static NetAnswer controls(void *c, uint64_t cmd, uint64_t h, uint64_t arg) {
  if (cmd == CLOSE && h != listener)
    shared->closed = nx_now();
  if (cmd != WATCH)
    return nx_ctl(c, cmd, h, arg);
  const unsigned who = h == listener ? LISTENER : CLIENT;
  shared->calls[who][arg & 3]++;
  if (who == CLIENT && arg == TO_READ) {
    poll(NULL, 0, (int)shared->before);
    shared->resumed = nx_now();
    shared->stall = shared->after;
    shared->before = shared->after = 0;
  }
  if (!shared->times || who != shared->who || arg != shared->mask)
    return nx_ctl(c, cmd, h, arg);
  shared->times--;
  shared->last = nx_now();
  if (!shared->refused++)
    shared->first = shared->last;
#ifdef __APPLE__
  if (shared->halfway) {
    breaks = true;
    const NetAnswer a = nx_ctl(c, cmd, h, arg);
    breaks = false;
    return a;
  }
#endif
  return (NetAnswer){NET_FAILED, 0};
}
static uint64_t clock_of(void *c) {
  (void)c;
  return nx_now();
}
static uint64_t reads(void *c, unsigned char *p, size_t n) {
  (void)c, (void)p, (void)n;
  return 0;
}
static uint64_t writes(void *c, Stream to, const unsigned char *p, size_t n) {
  (void)c;
  char line[256] = "";
  memcpy(line, p, n < sizeof line ? n : sizeof line - 1);
  if (to == STREAM_ERR)
    for (size_t k = 0; k < sizeof line; k++)
      shared->said[k] = line[k];
  else
    shared->port = (unsigned)strtoul(strrchr(line, ':') + 1, NULL, 10);
  return n;
}
static const char app[] =
    "use web\n\n"
    "def health(req)\n    web.json(status: \"ok\")\nend\n\n"
    "def gives(req, stream)\n"
    "    ok = stream.begin_sized(200, \"text/plain\", 5)\n"
    "    ok = stream.write(\"given\")\n    _ = stream.finish()\n"
    "    web.status(200)\nend\n\n"
    "def main()\n    app = web.server_with(false, %u, 2048, 2048)\n"
    "    app.timeout(%d)\n    app.get(\"/health\", health)\n"
    "    app.post_stream(\"/gives\", gives)\n    app.listen(0)\nend\n";
static int timeout = TIMEOUT;
static int serves(unsigned places) {
  static const Host streams = {.read = reads, .write = writes};
  static const Netx net = {.bind = binds,
                           .connect = nx_connect,
                           .accept = nx_accept,
                           .recv = nx_recv,
                           .send = sends,
                           .wait = waits,
                           .ctl = controls,
                           .tls_config = nx_tls_cfg,
                           .resolve = nx_resolve,
                           .cleanup = nx_cleanup};
  static const unsigned char modern = EDITION_2026;
  static const Net clock = {.now = clock_of};
  const Grants grants = {.streams = &streams, .net = &clock, .netx = &net};
  char text[sizeof app + 32];
  const int n = snprintf(text, sizeof text, app, places, timeout);
  Source all[1 + STANDARD_MODULES] = {
      {.text = (const unsigned char *)text, .bytes = (size_t)n}};
  unsigned char edition[1 + STANDARD_MODULES] = {modern};
  for (unsigned k = 0; k < STANDARD_MODULES; k++)
    all[1 + k] = *standard_source(k);
  Error e = {0};
  uint64_t value = 0;
  Program *p = compile_as(all, 1, &(Dialect){edition, 0}, &e);
  if (!p || !evaluate_granted(p, &grants, &value, &e)) {
    fprintf(stderr, "E%u %s\n", e.code, e.message);
    return 99;
  }
  release(p);
  return (int)value;
}
static void starts(unsigned places) {
  memset((void *)(uintptr_t)shared, 0, sizeof *shared);
  server = fork();
  REQUIRE(server >= 0);
  if (!server) {
    alarm(60);
    _exit(serves(places));
  }
  for (unsigned k = 0; !shared->port; k++) {
    REQUIRE(k < 1000 && !waitpid(server, NULL, WNOHANG));
    poll(NULL, 0, 10);
  }
}
static void refuses(unsigned who, unsigned mask, unsigned times) {
  shared->who = who;
  shared->mask = mask;
  shared->times = times;
}
static void exits(int code, unsigned within) {
  int status = 0;
  for (unsigned k = 0; waitpid(server, &status, WNOHANG) != server; k++) {
    REQUIRE(k < within / 10);
    poll(NULL, 0, 10);
  }
  server = 0;
  REQUIRE(WIFEXITED(status) && WEXITSTATUS(status) == code);
}
static void stops(void) {
  REQUIRE(!kill(server, SIGTERM));
  exits(0, SOON);
}
static void clean(void) {
  if (server > 0) {
    kill(server, SIGKILL);
    waitpid(server, NULL, 0);
  }
}
/* -1 if nobody listens. */
static int dials(void) {
  struct sockaddr_in to = {.sin_family = AF_INET,
                           .sin_port = htons((uint16_t)shared->port)};
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const int s = socket(AF_INET, SOCK_STREAM, 0);
  REQUIRE(s >= 0);
  if (!connect(s, (struct sockaddr *)&to, sizeof to))
    return s;
  close(s);
  return -1;
}
static void puts_to(int s, const char *t) {
  REQUIRE(send(s, t, strlen(t), 0) == (ssize_t)strlen(t));
}
/* The next response on `s` is 200 with this body, which ends it. */
static void answers(int line, int s, const char *body, int within) {
  char came[1024] = "";
  size_t n = 0;
  const size_t want = strlen(body);
  while (n < want + 4 || strcmp(came + n - want, body) ||
         strncmp(came + n - want - 4, "\r\n\r\n", 4)) {
    struct pollfd p = {.fd = s, .events = POLLIN};
    if (n + 1 == sizeof came || poll(&p, 1, within) != 1 ||
        recv(s, came + n, 1, 0) != 1) {
      fprintf(stderr, "line %d: no answer after \"%s\"\n", line, came);
      exit(1);
    }
    came[++n] = 0;
  }
  REQUIRE(!strncmp(came, "HTTP/1.1 200 ", 13));
}
#define ANSWERS(s, body, within) answers(__LINE__, s, body, within)
/* The server ends the connection by itself, long before the time of an idle
   one. */
static void ends(int line, int s) {
  struct pollfd p = {.fd = s, .events = POLLIN};
  char more;
  if (poll(&p, 1, SOON) != 1 || recv(s, &more, 1, 0) > 0) {
    fprintf(stderr, "line %d: the connection stays\n", line);
    exit(1);
  }
  close(s);
}
#define ENDS(s) ends(__LINE__, s)
#define HEALTH "GET /health HTTP/1.1\r\nHost: a\r\n\r\n"
#define OK "{\"status\":\"ok\"}"
#define GIVES "POST /gives HTTP/1.1\r\nHost: a\r\nContent-Length: 0\r\n\r\n"
static void alive(void) {
  const int s = dials();
  REQUIRE(s >= 0);
  puts_to(s, HEALTH);
  ANSWERS(s, OK, SOON);
  close(s);
}
/* A mask that is there already is not asked for again, and one that is not is
   asked for once. */
static void without_refusal(void) {
  starts(2);
  const int s = dials();
  for (unsigned k = 0; k < 20; k++) {
    puts_to(s, HEALTH);
    ANSWERS(s, OK, SOON);
  }
  for (unsigned mask = 0; mask < 4; mask++)
    REQUIRE(!shared->calls[CLIENT][mask] && !shared->calls[LISTENER][mask]);
  shared->unsent = 1;
  puts_to(s, HEALTH);
  ANSWERS(s, OK, SOON);
  puts_to(s, HEALTH);
  ANSWERS(s, OK, SOON);
  REQUIRE(shared->calls[CLIENT][TO_WRITE] == 1 &&
          shared->calls[CLIENT][TO_READ] == 1 &&
          !shared->calls[CLIENT][NOTHING]);
  /* A handler with a stream may have left any mask, so there it is asked for. */
  puts_to(s, GIVES);
  ANSWERS(s, "given", SOON);
  puts_to(s, HEALTH);
  ANSWERS(s, OK, SOON);
  REQUIRE(shared->calls[CLIENT][TO_READ] == 2);
  /* With every place taken the listener rests, until one is free. */
  const int second = dials();
  puts_to(second, HEALTH);
  ANSWERS(second, OK, SOON);
  REQUIRE(shared->calls[LISTENER][NOTHING] == 1);
  close(second);
  const int third = dials();
  puts_to(third, HEALTH);
  ANSWERS(third, OK, SOON);
  /* Before it goes, which takes the listener from its rest once more. */
  REQUIRE(shared->calls[LISTENER][TO_READ] == 1 && !shared->refused);
  close(third);
  close(s);
  stops();
}
/* What tells a client to send its body may have to wait too. It is sent once,
   and the connection goes on with the body. */
static void waits_to_ask(void) {
  static const char goes[] = "HTTP/1.1 100 Continue\r\n\r\n";
  starts(2);
  const int s = dials();
  shared->unsent = 1;
  puts_to(s, "POST /gives HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n"
             "Expect: 100-continue\r\n\r\n");
  for (size_t n = 0; n < sizeof goes - 1; n++) {
    struct pollfd p = {.fd = s, .events = POLLIN};
    char c;
    REQUIRE(poll(&p, 1, SOON) == 1 && recv(s, &c, 1, 0) == 1 && c == goes[n]);
  }
  REQUIRE(!shared->unsent && shared->calls[CLIENT][TO_WRITE] == 1 &&
          shared->calls[CLIENT][TO_READ] <= 1);
  poll(NULL, 0, 50);
  puts_to(s, "abcd");
  ANSWERS(s, "given", SOON);
  ENDS(s);
  alive();
  stops();
}
/* A response that has to wait for its client, who cannot be watched. */
static void no_room(bool halfway) {
  starts(2);
  const int s = dials();
  shared->halfway = halfway;
  refuses(CLIENT, TO_WRITE, 1);
  shared->unsent = 1;
  puts_to(s, HEALTH);
  ENDS(s);
  REQUIRE(shared->refused == 1);
  alive();
  stops();
}
/* The response went out, and the next request would not be heard of. */
static void no_next(void) {
  starts(2);
  const int s = dials();
  refuses(CLIENT, TO_READ, 1);
  shared->unsent = 1;
  puts_to(s, HEALTH);
  ANSWERS(s, OK, SOON);
  ENDS(s);
  REQUIRE(shared->refused == 1);
  alive();
  stops();
}
static void after_stream(void) {
  starts(2);
  const int s = dials();
  refuses(CLIENT, TO_READ, 1);
  puts_to(s, GIVES);
  ANSWERS(s, "given", SOON);
  ENDS(s);
  REQUIRE(shared->refused == 1);
  alive();
  stops();
}
/* The head of a stream that cannot be sent. Nothing after it may be, and the
   client hears of the end at once and not after the time of an idle one. */
static void no_head(bool halfway) {
  starts(2);
  const int s = dials();
  shared->halfway = halfway;
  refuses(CLIENT, TO_WRITE, 1);
  shared->unsent = 1;
  puts_to(s, GIVES);
  ENDS(s);
  REQUIRE(shared->refused == 1);
  alive();
  stops();
}
/* After a stream its connection has its whole time from when the server is back
   to wait, neither less for a handler that took long after it nor more for its
   own. One whose body nobody read is left for a shorter time. */
static void time_after_stream(bool unread, unsigned before, unsigned after) {
  enum { IDLE = 500, LINGER = 250, LOOKS = 1800 };
  timeout = IDLE;
  starts(2);
  timeout = TIMEOUT;
  const int s = dials();
  shared->before = before;
  shared->after = after;
  puts_to(s, unread ? "POST /gives HTTP/1.1\r\nHost: a\r\n"
                      "Content-Length: 4\r\n\r\nabcd"
                    : GIVES);
  ANSWERS(s, "given", SOON);
  /* The client stays, so that only the time can end it. */
  for (unsigned k = 0; !shared->closed; k++) {
    REQUIRE(k < (before + after + 2 * SOON) / 10);
    poll(NULL, 0, 10);
  }
  const uint64_t stayed = (shared->closed - shared->resumed) / 1000000;
  const unsigned whole = unread ? LINGER : IDLE;
  if (shared->resumed > shared->closed || stayed < whole ||
      stayed > whole + LOOKS) {
    fprintf(stderr, "stayed %llu ms of %u, %u before, %u after\n",
            (unsigned long long)stayed, whole, before, after);
    exit(1);
  }
  close(s);
  alive();
  stops();
}
/* A listener that cannot rest would be ready all the time. */
static void no_rest(void) {
  starts(1);
  refuses(LISTENER, NOTHING, 1);
  const int s = dials(), waiting = dials();
  ENDS(s);
  exits(3, SOON);
  REQUIRE(shared->waits < MOST_WAITS);
  REQUIRE(!strcmp((const char *)(uintptr_t)shared->said,
                  "server event registration failed\n"));
  close(waiting);
}
/* A listener that cannot be watched again is tried later, a few times. */
static void no_listener(unsigned times) {
  starts(1);
  const int s = dials();
  puts_to(s, HEALTH);
  ANSWERS(s, OK, SOON);
  refuses(LISTENER, TO_READ, times);
  close(s);
  const int next = dials();
  REQUIRE(next >= 0);
  puts_to(next, HEALTH);
  if (times < 10) {
    ANSWERS(next, OK, TIMEOUT);
    REQUIRE(shared->refused == times);
    REQUIRE(shared->calls[LISTENER][TO_READ] == times + 1);
    close(next);
    alive();
    stops();
  } else {
    exits(3, TIMEOUT);
    REQUIRE(shared->refused == 10);
    REQUIRE(!strcmp((const char *)(uintptr_t)shared->said,
                    "server event registration failed\n"));
    close(next);
  }
  REQUIRE(shared->waits < MOST_WAITS);
  /* Only the first attempt follows the end of a connection at once. */
  REQUIRE(shared->last - shared->first >=
          (uint64_t)(shared->refused - 2) * 250000000);
}
/* Clients that leave together do not each bring an attempt of their own. One
   more may come from the look at all places that is due by then. */
static void no_burst(void) {
  enum { MANY = 6 };
  starts(MANY);
  int s[MANY];
  for (unsigned k = 0; k < MANY; k++) {
    s[k] = dials();
    puts_to(s[k], HEALTH);
    ANSWERS(s[k], OK, SOON);
  }
  refuses(LISTENER, TO_READ, 1000);
  for (unsigned k = 0; k < MANY; k++)
    close(s[k]);
  poll(NULL, 0, 150);
  REQUIRE(shared->refused >= 1 && shared->refused <= 2);
  shared->times = 0;
  alive();
  stops();
}
/* A server that is told to end answers what it has begun, also if its listener
   cannot rest, and takes nothing new. */
static void no_rest_at_the_end(void) {
  starts(2);
  const int s = dials();
  puts_to(s, "GET /health HT");
  poll(NULL, 0, 200);
  refuses(LISTENER, NOTHING, 1);
  REQUIRE(!kill(server, SIGTERM));
  for (unsigned k = 0; !shared->refused; k++) {
    REQUIRE(k < SOON / 10);
    poll(NULL, 0, 10);
  }
  poll(NULL, 0, 50);
  const unsigned before = shared->waits;
  const int late = dials();
  poll(NULL, 0, 1000);
  REQUIRE(shared->waits - before < 20);
  REQUIRE(late < 0);
  puts_to(s, "TP/1.1\r\nHost: a\r\n\r\n");
  ANSWERS(s, OK, SOON);
  ENDS(s);
  exits(0, SOON);
}
int main(void) {
  signal(SIGPIPE, SIG_IGN);
  alarm(100);
  shared = mmap(NULL, sizeof *shared, PROT_READ | PROT_WRITE,
                MAP_SHARED | MAP_ANON, -1, 0);
  REQUIRE(shared != MAP_FAILED);
  atexit(clean);
  without_refusal();
  waits_to_ask();
  no_room(false);
#ifdef __APPLE__
  no_room(true);
#endif
  no_next();
  after_stream();
  no_head(false);
#ifdef __APPLE__
  no_head(true);
#endif
  time_after_stream(false, 0, 0);
  time_after_stream(false, 0, 1200);
  time_after_stream(false, 2500, 0);
  time_after_stream(true, 0, 0);
  time_after_stream(true, 0, 300);
  time_after_stream(true, 0, 1000);
  no_rest();
  no_listener(3);
  no_listener(1000);
  no_burst();
  no_rest_at_the_end();
  return 0;
}

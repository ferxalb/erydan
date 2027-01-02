/* A server of the edition and clients that send more than it takes at once:
   several requests together whose responses do not fit together, bodies that no
   handler reads, more connections than places, and a handler that takes longer
   than a client may. The expected answers are written here.

     serve_burst_test ERYDAN [BACKEND] */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
enum { ROOM = 1 << 20, PLACES = 4, UNREAD = 900000, LONG = 1500 };
static const char app[] =
    "use web\n\n"
    "def health(req)\n    web.json(status: \"ok\")\nend\n\n"
    "def show(req)\n    id = req.param(\"id\")\n"
    "    web.json(id: id, again: id)\nend\n\n"
    "def slow(req)\n    n = 0\n    acc = 1\n    id = req.param(\"id\")\n"
    "    while n < id.len * 20000000\n"
    "        acc = (acc * 1103515245 + 12345) & 0x7fffffff\n"
    "        n = n + 1\n    end\n    web.json(odd: acc >= 0)\nend\n\n"
    "def early(req, stream)\n    web.error(403, \"no\")\nend\n\n"
    "def eats(req, stream)\n    buf = own(Byte, 4096)\n    total = 0\n"
    "    done = false\n    while not done\n        got = stream.read(buf)\n"
    "        total = total + got.count\n        if got.status != 0\n"
    "            done = true\n        end\n    end\n"
    "    web.json(bytes: total)\nend\n\n"
    "def gives(req, stream)\n"
    "    ok = stream.begin_sized(200, \"text/plain\", 5)\n"
    "    ok = stream.write(\"given\")\n    _ = stream.finish()\n"
    "    web.status(200)\nend\n\n"
    "def parts(req, stream)\n"
    "    ok = stream.begin(200, \"text/plain\")\n"
    "    ok = stream.write(\"given\")\n    ok = stream.write(\"more\")\n"
    "    _ = stream.finish()\n    web.status(200)\nend\n\n"
    "def late(req, stream)\n    buf = own(Byte, 9000)\n"
    "    ok = stream.begin_sized(200, \"text/plain\", 5)\n"
    "    got = stream.read(buf)\n    ok = stream.write(\"given\")\n"
    "    _ = stream.finish()\n    web.status(200)\nend\n\n"
    "def guard(req)\n    if req.path() == \"/secret\"\n"
    "        return web.error(403, \"no\")\n    end\n    web.next()\nend\n\n"
    "def main()\n    app = web.server()\n    app.connections(%d)\n"
    "    app.timeout(%d)\n    app.max_body(65536)\n    app.before(guard)\n"
    "    app.get(\"/health\", health)\n    app.get(\"/show/:id\", show)\n"
    "    app.get(\"/slow/:id\", slow)\n    app.post(\"/kept\", health)\n"
    "    app.post_stream(\"/early\", early)\n"
    "    app.post_stream(\"/eats\", eats)\n"
    "    app.post_stream(\"/gives\", gives)\n"
    "    app.post_stream(\"/parts\", parts)\n"
    "    app.post_stream(\"/late\", late)\n    app.listen(%u)\nend\n";
/* A server with as much memory as there may be, and long responses. */
static const char wide_app[] =
    "use web\n\n"
    "def big(req)\n    buf = own(Byte, %d)\n    n = 0\n"
    "    while n < buf.len\n        buf[n] = 120\n        n = n + 1\n    end\n"
    "    web.text(Text(buf[..]))\nend\n\n"
    "def health(req)\n    web.json(status: \"ok\")\nend\n\n"
    "def early(req, stream)\n    web.error(403, \"no\")\nend\n\n"
    "def eats(req, stream)\n    buf = own(Byte, 4096)\n    total = 0\n"
    "    done = false\n    while not done\n        got = stream.read(buf)\n"
    "        total = total + got.count\n        if got.status != 0\n"
    "            done = true\n        end\n    end\n"
    "    web.json(bytes: total)\nend\n\n"
    "def main()\n    app = web.server_with(false, 4, 262144, %d)\n"
    "    app.timeout(1500)\n    app.get(\"/big\", big)\n"
    "    app.get(\"/health\", health)\n"
    "    app.post_stream(\"/early\", early)\n"
    "    app.post_stream(\"/eats\", eats)\n    app.listen(%u)\nend\n";
/* As many small buffers as the server makes, and a handler with one of its own. */
static const char small_app[] =
    "use web\n\n"
    "def holds(req)\n    buf = own(Byte, %d)\n"
    "    web.json(bytes: buf.len)\nend\n\n"
    "def health(req)\n    web.json(status: \"ok\")\nend\n\n"
    "def main()\n    app = web.server_with(false, %d, 1024, 1024)\n"
    "    app.get(\"/holds\", holds)\n    app.get(\"/health\", health)\n"
    "    app.listen(%u)\nend\n";
/* A wait with no room for an event must end the loop and close the listener. */
static const char bad_wait[] =
    "import std::serve import std::site import std::netx "
    "fn main(){ "
    "let options=site::with_timeout(site::with_connections(site::server(),%d),%d) "
    "let mut host=serve::open(options,%u) "
    "let listener=host.state[1] let mut empty=array(u8,0) "
    "if serve::next(host.state,host.input,host.output,empty) {return 71} "
    "let code=serve::close(host.state) "
    "if netx::port(listener).status!=netx::Status::Missing {return 72} "
    "code }";
#define HEALTH "GET /health HTTP/1.1\r\nHost: a\r\n\r\n"
#define OK "{\"status\":\"ok\"}"
static pid_t server;
static const char *backend;
static char directory[] = P_tmpdir "/ery-burst-XXXXXX", source[64], program[64];
static unsigned short port;
static char sent[ROOM], came[ROOM];
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "serve_burst failed line %d: %s\n", __LINE__, #x);       \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static void rests(unsigned ms) {
  nanosleep(&(struct timespec){.tv_sec = ms / 1000,
                               .tv_nsec = (long)(ms % 1000) * 1000000},
            NULL);
}
static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
static void awaits_exit(int code) {
  int status;
  for (unsigned k = 0; ; k++) {
    const pid_t reaped = waitpid(server, &status, WNOHANG);
    if (reaped == server)
      break;
    REQUIRE(reaped == 0 && k < 99);
    rests(100);
  }
  server = 0;
  REQUIRE(WIFEXITED(status) && WEXITSTATUS(status) == code);
}
/* Ends the server, which has not ended by itself, and is with 0. */
static void ends(void) {
  int status;
  REQUIRE(!waitpid(server, &status, WNOHANG));
  REQUIRE(!kill(server, SIGTERM));
  awaits_exit(0);
}
static void clean(void) {
  if (server > 0) {
    kill(server, SIGKILL);
    waitpid(server, NULL, 0);
  }
  unlink(source);
  unlink(program);
  rmdir(directory);
}
static void start(const char *erydan, const char *text, int first, int second,
                  bool interpret) {
  struct sockaddr_in any = {.sin_family = AF_INET};
  any.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t n = sizeof any;
  const int s = socket(AF_INET, SOCK_STREAM, 0);
  REQUIRE(s >= 0 && !bind(s, (struct sockaddr *)&any, sizeof any) &&
          !getsockname(s, (struct sockaddr *)&any, &n));
  close(s);
  port = ntohs(any.sin_port);
  FILE *f = fopen(source, "wb");
  REQUIRE(f && fprintf(f, text, first, second, port) > 0);
  REQUIRE(!fclose(f));
  const char *edition = text == bad_wait ? "classic" : "2026";
  if (!interpret) {
    unlink(program);
    const pid_t builder = fork();
    REQUIRE(builder >= 0);
    if (!builder) {
#ifdef __APPLE__
      static const char own[] = "--host";
#else
      static const char own[] = "--native";
#endif
      if (backend)
        execl(erydan, erydan, "build", source, "--edition", edition, "--backend",
              backend, "--app", "--allow-net", "--out", program, (char *)NULL);
      else
        execl(erydan, erydan, "build", source, "--edition", edition, own, "--app",
              "--allow-net", "--out", program, (char *)NULL);
      _exit(127);
    }
    int status;
    REQUIRE(waitpid(builder, &status, 0) == builder && WIFEXITED(status) &&
            !WEXITSTATUS(status));
  }
  int out[2];
  REQUIRE(!pipe(out));
  server = fork();
  REQUIRE(server >= 0);
  if (!server) {
    dup2(out[1], 1);
    close(out[0]);
    close(out[1]);
    if (interpret)
      execl(erydan, erydan, "run", source, "--edition", edition, "--app",
            "--allow-net", (char *)NULL);
    else
      execl(program, program, (char *)NULL);
    _exit(127);
  }
  close(out[1]);
  struct pollfd p = {.fd = out[0], .events = POLLIN};
  char line[128] = "";
  REQUIRE(poll(&p, 1, 10000) == 1 && read(out[0], line, 127) > 0);
  close(out[0]);
  REQUIRE(strstr(line, "listening"));
}
static int dial(void) {
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(port)};
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const int s = socket(AF_INET, SOCK_STREAM, 0);
  REQUIRE(s >= 0 && !connect(s, (struct sockaddr *)&to, sizeof to));
  return s;
}
/* All of it, or what is taken before the server ends the connection. */
static bool put(int s, const char *t, size_t n) {
  while (n) {
    const ssize_t k = send(s, t, n, 0);
    if (k <= 0)
      return false;
    t += k;
    n -= (size_t)k;
  }
  return true;
}
/* The next response on `s` has this status and body. */
static void answers(int line, int s, const char *code, const char *body) {
  size_t n = 0, all = 0;
  while (!all || n < all) {
    struct pollfd p = {.fd = s, .events = POLLIN};
    /* A byte at a time to the end of the head, so that what follows stays. */
    const ssize_t k = poll(&p, 1, 8000) == 1
                          ? recv(s, came + n, all ? all - n : 1, 0)
                          : -1;
    if (k <= 0) {
      came[n] = 0;
      fprintf(stderr, "line %d: no answer after \"%s\"\n", line, came);
      exit(1);
    }
    n += (size_t)k;
    came[n] = 0;
    if (!all && n > 4 && !strcmp(came + n - 4, "\r\n\r\n")) {
      const char *length = strstr(came, "Content-Length: ");
      REQUIRE(length);
      all = n + strtoul(length + 16, NULL, 10);
      REQUIRE(all < ROOM);
    }
  }
  if (strncmp(came, "HTTP/1.1 ", 9) || strncmp(came + 9, code, 3) ||
      (body && strcmp(strstr(came, "\r\n\r\n") + 4, body))) {
    fprintf(stderr, "line %d: not %s %s but\n%s\n", line, code,
            body ? body : "", came);
    exit(1);
  }
}
#define ANSWERS(s, code, body) answers(__LINE__, s, code, body)
/* No byte comes any more and the server ends the connection, before the time of
   an idle one, which is 5 s. */
#define ENDS(s)                                                                \
  do {                                                                         \
    struct pollfd p_ = {.fd = s, .events = POLLIN};                            \
    char more_;                                                                \
    REQUIRE(poll(&p_, 1, 3000) == 1);                                          \
    REQUIRE(recv(s, &more_, 1, 0) <= 0);                                       \
    close(s);                                                                  \
  } while (0)
static void alive(void) {
  const int s = dial();
  REQUIRE(put(s, HEALTH, sizeof HEALTH - 1));
  ANSWERS(s, "200", OK);
  close(s);
}
/* Responses that do not fit together in the memory for one connection. */
static void together(void) {
  static char expected[4096];
  const int s = dial();
  for (unsigned count = 2; count <= 40; count += count < 8 ? 1 : 16) {
    size_t n = 0;
    for (unsigned k = 0; k < count; k++) {
      /* The lengths differ, so what is left for the next one does too. */
      const int w = k % 5 == 4 ? 3 : (int)(LONG - 31 * k);
      n += (size_t)sprintf(sent + n, "GET /show/");
      memset(sent + n, 'a' + (int)(k % 26), (size_t)w);
      n += (size_t)w;
      n += (size_t)sprintf(sent + n, " HTTP/1.1\r\nHost: a\r\n\r\n");
    }
    REQUIRE(put(s, sent, n));
    for (unsigned k = 0; k < count; k++) {
      const int w = k % 5 == 4 ? 3 : (int)(LONG - 31 * k);
      char id[LONG + 1];
      memset(id, 'a' + (int)(k % 26), (size_t)w);
      id[w] = 0;
      sprintf(expected, "{\"id\":\"%s\",\"again\":\"%s\"}", id, id);
      ANSWERS(s, "200", expected);
    }
  }
  REQUIRE(put(s, HEALTH, sizeof HEALTH - 1));
  ANSWERS(s, "200", OK);
  close(s);
}
/* A handler with a stream writes after the responses before it. */
static void beside_streams(void) {
#define BODY " HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n\r\nabcd"
#define CHUNKS                                                                 \
  " HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\n4\r\nabcd\r\n"    \
  "0\r\n\r\n"
  static const char *const last[][2] = {
      {HEALTH HEALTH "POST /eats" BODY, "{\"bytes\":4}"},
      {HEALTH HEALTH "POST /eats" CHUNKS, "{\"bytes\":4}"},
      {HEALTH HEALTH "POST /gives" BODY, "given"}};
  for (size_t k = 0; k < sizeof last / sizeof *last; k++) {
    int s = dial();
    REQUIRE(put(s, last[k][0], strlen(last[k][0])));
    ANSWERS(s, "200", OK);
    ANSWERS(s, "200", OK);
    ANSWERS(s, "200", last[k][1]);
    if (k < 2) {
      REQUIRE(put(s, HEALTH, sizeof HEALTH - 1));
      ANSWERS(s, "200", OK);
      close(s);
    } else
      ENDS(s); /* it did not read the body */
    /* What is after the body is not answered, and the client can tell. */
    s = dial();
    const size_t n = (size_t)sprintf(sent, "%s%s", last[k][0], HEALTH);
    REQUIRE(put(s, sent, n));
    ANSWERS(s, "200", OK);
    ANSWERS(s, "200", OK);
    ANSWERS(s, "200", last[k][1]);
    ENDS(s);
  }
  /* More than the memory for a request, partly with the head. */
  const int s = dial();
  size_t n = (size_t)sprintf(sent, "POST /eats HTTP/1.1\r\nHost: a\r\n"
                                   "Content-Length: 9000\r\n\r\n");
  memset(sent + n, 'y', 9000);
  REQUIRE(put(s, sent, n + 9000));
  ANSWERS(s, "200", "{\"bytes\":9000}");
  REQUIRE(put(s, HEALTH, sizeof HEALTH - 1));
  ANSWERS(s, "200", OK);
  close(s);
}
/* A body that nobody reads is not the next request, nor does it end the
   server. */
static void unread(void) {
  static const char *const to[][2] = {
      {"/nothing", "404"}, {"/secret", "403"}, {"/health", "405"},
      {"/early", "403"},   {"/kept", "413"}};
  for (size_t k = 0; k < sizeof to / sizeof *to; k++) {
    int s = dial();
    const size_t n = (size_t)sprintf(sent,
                                     "POST %s HTTP/1.1\r\nHost: a\r\n"
                                     "Content-Length: %d\r\n\r\n",
                                     to[k][0], UNREAD);
    memset(sent + n, 'x', UNREAD);
    (void)put(s, sent, n + UNREAD);
    ANSWERS(s, to[k][1], NULL);
    ENDS(s);
    alive();
    /* With chunks, whose first has a request in it. */
    s = dial();
    REQUIRE(put(s, sent,
                (size_t)sprintf(sent,
                                "POST %s HTTP/1.1\r\nHost: a\r\n"
                                "Transfer-Encoding: chunked\r\n\r\n%x\r\n%s\r\n"
                                "0\r\n\r\n",
                                to[k][0], (unsigned)sizeof HEALTH - 1,
                                HEALTH)));
    ANSWERS(s, k == 4 ? "501" : to[k][1], NULL);
    ENDS(s);
    alive();
  }
  /* One that is here whole is passed over, and the connection stays. */
  const int s = dial();
  REQUIRE(put(s, "POST /nothing" BODY HEALTH, sizeof "POST /nothing" BODY HEALTH - 1));
  ANSWERS(s, "404", NULL);
  ANSWERS(s, "200", OK);
  close(s);
}
/* A client that asks before it sends its body is told to go on once, when the
   server is about to wait for that body and for no other request. */
static void continues(void) {
#define ASKS "Expect: 100-continue\r\n"
#define GOES "HTTP/1.1 100 Continue\r\n\r\n"
#define ASKED(s)                                                               \
  do {                                                                         \
    for (size_t n_ = 0; n_ < sizeof GOES - 1;) {                               \
      struct pollfd p_ = {.fd = s, .events = POLLIN};                          \
      REQUIRE(poll(&p_, 1, 3000) == 1);                                        \
      const ssize_t k_ = recv(s, came + n_, sizeof GOES - 1 - n_, 0);          \
      REQUIRE(k_ > 0);                                                         \
      n_ += (size_t)k_;                                                        \
    }                                                                          \
    REQUIRE(!memcmp(came, GOES, sizeof GOES - 1));                             \
  } while (0)
#define SAY(s, text) REQUIRE(put(s, text, sizeof text - 1))
  static const char kept[] = "POST /kept HTTP/1.1\r\nHost: a\r\n"
                             "Content-Length: 4\r\n" ASKS "\r\n";
  int s = dial();
  /* Twice on one connection, the second time by the byte and in other case. */
  SAY(s, kept);
  ASKED(s);
  SAY(s, "ab");
  rests(20);
  SAY(s, "cd");
  ANSWERS(s, "200", OK);
  static const char slowly[] = "POST /kept HTTP/1.1\r\nHost: a\r\n"
                               "eXPECT:  100-Continue \r\n"
                               "Content-Length: 4\r\n\r\n";
  for (size_t k = 0; k < sizeof slowly - 1; k++) {
    REQUIRE(put(s, slowly + k, 1));
    rests(1);
  }
  ASKED(s);
  SAY(s, "abcd");
  ANSWERS(s, "200", OK);
  /* Behind another request, whose response comes first. */
  SAY(s, HEALTH "POST /kept HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n" ASKS
                "\r\n");
  ANSWERS(s, "200", OK);
  ASKED(s);
  SAY(s, "abcd" HEALTH);
  ANSWERS(s, "200", OK);
  ANSWERS(s, "200", OK);
  /* Not where the body is there, has begun, or is none. */
  SAY(s, "POST /kept HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n" ASKS
         "\r\nab");
  rests(50);
  SAY(s, "cd");
  ANSWERS(s, "200", OK);
  SAY(s, "POST /kept HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n" ASKS
         "\r\nabcd");
  ANSWERS(s, "200", OK);
  SAY(s, "POST /kept HTTP/1.1\r\nHost: a\r\nContent-Length: 0\r\n" ASKS "\r\n");
  ANSWERS(s, "200", OK);
  /* Nor for another expectation, or without one. */
  SAY(s, "POST /kept HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n"
         "Expect: 100-continued\r\n\r\n");
  rests(50);
  SAY(s, "abcd");
  ANSWERS(s, "200", OK);
  close(s);
  /* HTTP/1.0 has no such response. */
  s = dial();
  SAY(s, "POST /kept HTTP/1.0\r\nContent-Length: 4\r\n" ASKS "\r\n");
  rests(50);
  SAY(s, "abcd");
  ANSWERS(s, "200", OK);
  ENDS(s);
  /* Nor chunks, and it is told that its connection ends, whatever it asks. */
  s = dial();
  SAY(s, "GET /health HTTP/1.0\r\nConnection: keep-alive\r\n\r\n");
  ANSWERS(s, "200", OK);
  REQUIRE(strstr(came, "\r\nConnection: close\r\n"));
  ENDS(s);
  for (unsigned old = 0; old < 2; old++) {
    s = dial();
    if (old)
      SAY(s, "POST /parts HTTP/1.0\r\nConnection: keep-alive\r\n"
             "Content-Length: 0\r\n\r\n");
    else
      SAY(s, "POST /parts HTTP/1.1\r\nHost: a\r\nConnection: close\r\n"
             "Content-Length: 0\r\n\r\n");
    size_t n = 0;
    for (ssize_t k = 1; k > 0; n += (size_t)k) {
      struct pollfd p = {.fd = s, .events = POLLIN};
      REQUIRE(n + 1 < sizeof came && poll(&p, 1, 3000) == 1);
      k = recv(s, came + n, sizeof came - 1 - n, 0);
      REQUIRE(k >= 0);
    }
    came[n] = 0;
    close(s);
    const char *body = strstr(came, "\r\n\r\n");
    REQUIRE(body && strstr(came, "\r\nConnection: close\r\n"));
    REQUIRE((strstr(came, "chunked") == NULL) == (old == 1));
    REQUIRE(!strcmp(body + 4, old ? "givenmore"
                                  : "5\r\ngiven\r\n4\r\nmore\r\n0\r\n\r\n"));
  }
  /* A body that is not wanted is refused before it is sent. */
  static const char *const refused[][2] = {
      {"/nothing", "404"}, {"/secret", "403"}, {"/early", "403"},
      {"/kept", "413"}};
  for (size_t k = 0; k < sizeof refused / sizeof *refused; k++) {
    s = dial();
    const int n = sprintf(sent,
                          "POST %s HTTP/1.1\r\nHost: a\r\n"
                          "Content-Length: %d\r\n" ASKS "\r\n",
                          refused[k][0], UNREAD);
    REQUIRE(put(s, sent, (size_t)n));
    ANSWERS(s, refused[k][1], NULL);
    ENDS(s);
  }
  /* A handler with a stream asks by its first read, if it takes that much. */
  s = dial();
  SAY(s, "POST /eats HTTP/1.1\r\nHost: a\r\nContent-Length: 9000\r\n" ASKS
         "\r\n");
  ASKED(s);
  memset(sent, 'y', 9000);
  REQUIRE(put(s, sent, 5000));
  rests(50);
  REQUIRE(put(s, sent, 4000));
  ANSWERS(s, "200", "{\"bytes\":9000}");
  SAY(s, "POST /eats HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n" ASKS
         "\r\n");
  ASKED(s);
  SAY(s, "4\r\nab");
  rests(50);
  SAY(s, "cd\r\n0\r\n\r\n");
  ANSWERS(s, "200", "{\"bytes\":4}");
  /* The next one on the connection did not ask. */
  SAY(s, "POST /eats HTTP/1.1\r\nHost: a\r\nContent-Length: 9000\r\n\r\n");
  rests(50);
  REQUIRE(put(s, sent, 9000));
  ANSWERS(s, "200", "{\"bytes\":9000}");
  SAY(s, "POST /eats HTTP/1.1\r\nHost: a\r\nContent-Length: 65537\r\n" ASKS
         "\r\n");
  ANSWERS(s, "200", "{\"bytes\":0}");
  ENDS(s);
  /* Nothing may come between the head of a response and its body. */
  s = dial();
  SAY(s, "POST /late HTTP/1.1\r\nHost: a\r\nContent-Length: 9000\r\n" ASKS
         "\r\n");
  rests(50);
  REQUIRE(put(s, sent, 9000));
  ANSWERS(s, "200", "given");
  close(s);
  alive();
}
static double spent(void) {
  struct rusage u;
  REQUIRE(!getrusage(RUSAGE_CHILDREN, &u));
  return (double)(u.ru_utime.tv_sec + u.ru_stime.tv_sec) +
         (double)(u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e6;
}
/* A server without a free place waits, and does not ask again and again. */
static void full(void) {
  int held[PLACES];
  for (int k = 0; k < PLACES; k++)
    held[k] = dial();
  const int s = dial();
  REQUIRE(put(s, HEALTH, sizeof HEALTH - 1));
  rests(3000);
  close(held[0]);
  ANSWERS(s, "200", OK);
  close(s);
  for (int k = 1; k < PLACES; k++)
    close(held[k]);
}
/* The time of a handler is not that of the client whom it answers. */
static void patient(void) {
  char q[128];
  unsigned len = 1;
  for (double took = 0;;) {
    const int s = dial();
    const double from = now();
    sprintf(q, "GET /slow/%.*s HTTP/1.1\r\nHost: a\r\n\r\n", (int)len,
            "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    REQUIRE(put(s, q, strlen(q)));
    ANSWERS(s, "200", "{\"odd\":true}");
    took = now() - from;
    if (took > 0.8 || len == 64) {
      rests(250);
      struct pollfd p = {.fd = s, .events = POLLIN};
      REQUIRE(!poll(&p, 1, 0));
      REQUIRE(put(s, HEALTH, sizeof HEALTH - 1));
      ANSWERS(s, "200", OK);
      /* Its own time is still the limit. */
      ENDS(s);
      return;
    }
    close(s);
    len = took < 0.02 ? 64 : 1 + (unsigned)(len / took);
    if (len > 64)
      len = 64;
  }
}
enum { BIG = 58000, BIGS = 4 };
/* A body that is here whole beside all other memory of the server. */
static void heavy(bool read_) {
  const int s = dial();
  size_t n = (size_t)sprintf(sent, "POST /%s HTTP/1.1\r\nHost: a\r\n"
                                   "Content-Length: 260000\r\n\r\n",
                             read_ ? "eats" : "early");
  memset(sent + n, 'y', 260000);
  REQUIRE(put(s, sent, n + 260000));
  if (read_) {
    ANSWERS(s, "200", "{\"bytes\":260000}");
    close(s);
  } else {
    ANSWERS(s, "403", NULL);
    ENDS(s);
  }
  alive();
}
/* A client that begins to read after `ms`, with responses that wait before that
   of a handler with a stream. */
static void slow_reader(unsigned ms) {
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(port)};
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const int s = socket(AF_INET, SOCK_STREAM, 0), room = 4096;
  REQUIRE(s >= 0 && !setsockopt(s, SOL_SOCKET, SO_RCVBUF, &room, sizeof room));
  REQUIRE(!connect(s, (struct sockaddr *)&to, sizeof to));
  size_t n = 0;
  for (int k = 0; k < BIGS; k++)
    n += (size_t)sprintf(sent + n, "GET /big HTTP/1.1\r\nHost: a\r\n\r\n");
  n += (size_t)sprintf(sent + n, "POST /early HTTP/1.1\r\nHost: a\r\n"
                                 "Content-Length: 0\r\n\r\n");
  REQUIRE(put(s, sent, n));
  rests(ms);
  size_t got = 0, letters = 0;
  struct pollfd p = {.fd = s, .events = POLLIN};
  while (poll(&p, 1, 700) == 1) {
    const ssize_t k = recv(s, came + got, ROOM - 1 - got, 0);
    if (k <= 0)
      break;
    got += (size_t)k;
  }
  came[got] = 0;
  for (size_t k = 0; k < got; k++)
    letters += came[k] == 'x';
  /* The last one comes after all of the others, or not at all. */
  const bool whole = letters >= BIG * BIGS;
  REQUIRE(whole == (strstr(came, "HTTP/1.1 403") != NULL));
  REQUIRE(whole || ms > 1500);
  rests(700); /* idle, for which the server needs no processor */
  close(s);
  alive();
}
/* Alternate clients while their headers and a buffered body are incomplete. */
static void fragmented(void) {
  const int a = dial(), b = dial();
  const char head[] = "POST /kept HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n\r\n";
  for (size_t i = 0; i < sizeof head - 1; i++) {
    REQUIRE(put(a, head + i, 1));
    if (i < sizeof HEALTH - 1)
      REQUIRE(put(b, &HEALTH[i], 1));
    rests(2);
  }
  ANSWERS(b, "200", OK);
  REQUIRE(put(a, "ab", 2));
  REQUIRE(put(b, HEALTH, sizeof HEALTH - 1));
  ANSWERS(b, "200", OK);
  REQUIRE(put(a, "cd" HEALTH, sizeof "cd" HEALTH - 1));
  ANSWERS(a, "200", OK);
  ANSWERS(a, "200", OK);
  const char bad[] = "GET /health HTTP/1.1\r\nHost: a\r\n";
  REQUIRE(put(b, bad, sizeof bad - 1));
  rests(10);
  const char duplicate[] = "Host: b\r\n\r\n";
  REQUIRE(put(b, duplicate, sizeof duplicate - 1));
  ANSWERS(b, "400", NULL);
  close(a);
  close(b);
}
static void header_limit(void) {
  static const char prefix[] = "GET /health HTTP/1.1\r\nHost: a\r\nX-Pad: ";
  static const char end[] = "\r\n\r\n";
  char head[8192];
  memcpy(head, prefix, sizeof prefix - 1);
  memset(head + sizeof prefix - 1, 'x', sizeof head - sizeof prefix + 1);
  const int s = dial();
  memcpy(head + sizeof head - sizeof end + 1, end, sizeof end - 1);
  REQUIRE(put(s, head, sizeof head - 1));
  rests(10);
  REQUIRE(put(s, head + sizeof head - 1, 1));
  ANSWERS(s, "200", OK);
  head[sizeof head - 1] = '\r';
  head[sizeof head - 2] = '\n';
  head[sizeof head - 3] = '\r';
  head[sizeof head - 4] = 'x';
  REQUIRE(put(s, head, sizeof head));
  ANSWERS(s, "431", NULL);
  close(s);
}
/* What the server keeps for its clients leaves a handler 70,000 elements, in the
   interpreter and the built program. 80,000 are more than the heap has beside
   it, which is E405 and ends both. */
static void beside_small_buffers(const char *erydan) {
  static const char holds[] = "GET /holds HTTP/1.1\r\nHost: a\r\n\r\n";
  for (int interpret = 0; interpret < 2; interpret++) {
    start(erydan, small_app, 70000, 1000, interpret);
    const int s = dial();
    for (int k = 0; k < 2; k++) {
      REQUIRE(put(s, holds, sizeof holds - 1));
      ANSWERS(s, "200", "{\"bytes\":70000}");
    }
    close(s);
    alive();
    ends();
    start(erydan, small_app, 80000, 1000, interpret);
    const int t = dial();
    REQUIRE(put(t, holds, sizeof holds - 1));
    awaits_exit(121);
    close(t);
  }
}
int main(int argc, char **argv) {
  REQUIRE(argc == 2 || argc == 3);
  backend = argv[2];
  signal(SIGPIPE, SIG_IGN);
  REQUIRE(mkdtemp(directory));
  snprintf(source, sizeof source, "%s/app.ery", directory);
  snprintf(program, sizeof program, "%s/app", directory);
  atexit(clean);
  start(argv[1], bad_wait, PLACES, 5000, true);
  awaits_exit(3);
  start(argv[1], bad_wait, PLACES, 5000, false);
  awaits_exit(3);
  start(argv[1], app, PLACES, 5000, false);
  const double before = spent();
  full();
  together();
  fragmented();
  header_limit();
  beside_streams();
  unread();
  continues();
  ends();
  REQUIRE(spent() - before < 1.5); /* of the 3 s in which it was full */
  start(argv[1], app, PLACES, 500, false);
  patient();
  ends();
  start(argv[1], wide_app, BIG, 262144, false);
  heavy(false);
  const double late = spent();
  slow_reader(300);
  slow_reader(2200);
  ends();
  REQUIRE(spent() - late < 0.6); /* of more than 1.4 s in which it was idle */
  start(argv[1], wide_app, 1000, 1024, false);
  heavy(false);
  heavy(true);
  ends();
  beside_small_buffers(argv[1]);
  return 0;
}

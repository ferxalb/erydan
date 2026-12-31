/* Focused test for bounded HTTP request and response streaming:
     stream_web_test ERYDAN STORAGE_ERY
   Tests Content-Length upload > 8 KiB, chunked upload with partial writes,
   413 size limit rejection, sized streaming download, chunked download,
   keep-alive reuse after streaming, abrupt mid-stream disconnect, the
   deadline of an upload while other clients wait, SIGTERM meanwhile, and both
   with two workers. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { ROOM = 32768 };
static pid_t server;
static char directory[] = P_tmpdir "/ery-stream-XXXXXX";
static char app_path[512];
static unsigned short port;

#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "stream_web failed line %d: %s\n", __LINE__, #x);        \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)

static void stop_server(void) {
  if (server <= 0)
    return;
  kill(server, SIGTERM);
  for (int k = 0; k < 60; k++) {
    if (waitpid(server, NULL, WNOHANG) == server) {
      server = 0;
      return;
    }
    nanosleep(&(struct timespec){.tv_nsec = 50000000}, NULL);
  }
  kill(server, SIGKILL);
  waitpid(server, NULL, 0);
  server = 0;
}

static void cleanup(void) {
  stop_server();
  if (app_path[0])
    unlink(app_path);
  rmdir(directory);
}

static uint64_t fnv1a(const unsigned char *p, size_t n) {
  uint64_t h = 2166136261ull;
  for (size_t i = 0; i < n; i++)
    h = ((h ^ p[i]) * 16777619ull) & 0xffffffffull;
  return h;
}

static int dial(void) {
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(port)};
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  int s = socket(AF_INET, SOCK_STREAM, 0);
  REQUIRE(s >= 0 && connect(s, (struct sockaddr *)&to, sizeof to) == 0);
  return s;
}

static void send_all(int s, const void *buf, size_t n) {
  const unsigned char *p = (const unsigned char *)buf;
  size_t sent = 0;
  while (sent < n) {
    ssize_t k = send(s, p + sent, n - sent, 0);
    REQUIRE(k > 0);
    sent += (size_t)k;
  }
}

static size_t recv_until_close(int s, char *buf, size_t cap, int timeout_ms) {
  size_t n = 0;
  buf[0] = 0;
  while (n < cap - 1) {
    struct pollfd f = {.fd = s, .events = POLLIN};
    int r = poll(&f, 1, timeout_ms);
    if (r <= 0)
      break;
    ssize_t k = recv(s, buf + n, cap - 1 - n, 0);
    if (k <= 0)
      break;
    n += (size_t)k;
    buf[n] = 0;
  }
  return n;
}

static size_t recv_some(int s, char *buf, size_t cap, const char *stop) {
  size_t n = 0;
  buf[0] = 0;
  while (n < cap - 1 && (!stop || !strstr(buf, stop))) {
    struct pollfd f = {.fd = s, .events = POLLIN};
    REQUIRE(poll(&f, 1, 10000) == 1);
    ssize_t k = recv(s, buf + n, cap - 1 - n, 0);
    REQUIRE(k > 0);
    n += (size_t)k;
    buf[n] = 0;
  }
  return n;
}

static uint64_t now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000 + (uint64_t)(ts.tv_nsec / 1000000);
}

/* `timeout` has four digits and `workers` one, as the text they replace. */
static void start_server(const char *erydan, const char *src, int release,
                         const char *timeout, char workers) {
  struct sockaddr_in a = {.sin_family = AF_INET};
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t len = sizeof a;
  int probe = socket(AF_INET, SOCK_STREAM, 0);
  REQUIRE(probe >= 0 && !bind(probe, (struct sockaddr *)&a, sizeof a) &&
          !getsockname(probe, (struct sockaddr *)&a, &len));
  close(probe);
  port = ntohs(a.sin_port);

  FILE *in = fopen(src, "rb");
  REQUIRE(in);
  char buf[8192];
  size_t n = fread(buf, 1, sizeof buf - 1, in);
  fclose(in);
  buf[n] = 0;
  char *limit = strstr(buf, "app.timeout(5000)");
  REQUIRE(limit && strlen(timeout) == 4);
  memcpy(limit + 12, timeout, 4);
  char *many = strstr(buf, "app.workers(1)");
  REQUIRE(many);
  many[12] = workers;
  char *pp = strstr(buf, "app.listen(8080)");
  REQUIRE(pp);
  snprintf(app_path, sizeof app_path, "%s/storage.ery", directory);
  FILE *out = fopen(app_path, "wb");
  REQUIRE(out);
  fwrite(buf, 1, (size_t)(pp - buf), out);
  fprintf(out, "app.listen(%u)", port);
  fputs(pp + 16, out);
  REQUIRE(!fclose(out));

  int outp[2];
  REQUIRE(!pipe(outp));
  pid_t child = fork();
  REQUIRE(child >= 0);
  if (!child) {
    dup2(outp[1], 1);
    close(outp[0]);
    close(outp[1]);
    if (release == 2)
      execl(erydan, erydan, "run", app_path, "--allow-net", "--backend", "c",
            (char *)NULL);
    if (release)
#if defined(__APPLE__)
      execl(erydan, erydan, "run", app_path, "--allow-net", "--release",
            "--backend", "native", (char *)NULL);
#else
      /* The other suite is what is taken without a backend named. */
      execl(erydan, erydan, "run", app_path, "--allow-net", "--release",
            "--backend", "c", (char *)NULL);
#endif
    else
      execl(erydan, erydan, "run", app_path, "--allow-net", (char *)NULL);
    _exit(127);
  }
  close(outp[1]);
  server = child;
  char line[512];
  n = 0;
  line[0] = 0;
  while (n < sizeof line - 1 && !strstr(line, "\n")) {
    struct pollfd f = {.fd = outp[0], .events = POLLIN};
    if (poll(&f, 1, 30000) != 1)
      break;
    ssize_t k = read(outp[0], line + n, sizeof line - 1 - n);
    if (k <= 0)
      break;
    n += (size_t)k;
    line[n] = 0;
  }
  close(outp[0]);
  REQUIRE(strstr(line, "listening"));
}

/* The server was asked to end at `asked`, and does so by itself, with 0. */
static void ends(uint64_t asked) {
  int status = -1;
  pid_t ended = 0;
  while (!ended && now_ms() - asked < 5000) {
    ended = waitpid(server, &status, WNOHANG);
    nanosleep(&(struct timespec){.tv_nsec = 10000000}, NULL);
  }
  REQUIRE(ended == server);
  server = 0;
  REQUIRE(WIFEXITED(status) && !WEXITSTATUS(status));
}

/* The one worker is in the handler of an upload while others are ready: they
   wait at the listener, and it is not their data that the handler waits for. */
static void run_waiting(const char *erydan, const char *src, int release) {
  static const char *const heads[] = {
      "PUT /objects/slow HTTP/1.1\r\nHost: 127.0.0.1\r\n"
      "Content-Length: 20000\r\nConnection: close\r\n\r\npart",
      "PUT /objects/slow HTTP/1.1\r\nHost: 127.0.0.1\r\n"
      "Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n4\r\npart"};
  static const char health[] =
      "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
  enum { OTHERS = 12, BODY = 20000 };
  char resp[ROOM];
  int others[OTHERS];
  start_server(erydan, src, release, "1000", '1');

  /* An upload that stops is 408 at its deadline, and then they are served. */
  for (int k = 0; k < 2; k++) {
    uint64_t start = now_ms();
    int slow = dial();
    send_all(slow, heads[k], strlen(heads[k]));
    nanosleep(&(struct timespec){.tv_nsec = 100000000}, NULL);
    int other = dial();
    send_all(other, health, sizeof health - 1);
    recv_until_close(slow, resp, sizeof resp, 8000);
    REQUIRE(strstr(resp, "HTTP/1.1 408"));
    REQUIRE(now_ms() - start >= 700);
    recv_until_close(other, resp, sizeof resp, 8000);
    REQUIRE(strstr(resp, "HTTP/1.1 200"));
    close(slow);
    close(other);
  }

  /* One that goes on is not cut short by them. They are connected first, so
     each is a socket of its own that stays ready, and more than one wait of the
     handler can report. */
  for (int k = 0; k < OTHERS; k++)
    others[k] = dial();
  nanosleep(&(struct timespec){.tv_nsec = 100000000}, NULL);
  int slow = dial();
  send_all(slow, heads[0], strlen(heads[0]));
  nanosleep(&(struct timespec){.tv_nsec = 100000000}, NULL);
  for (int k = 0; k < OTHERS; k++)
    send_all(others[k], health, sizeof health - 1);
  nanosleep(&(struct timespec){.tv_nsec = 100000000}, NULL);
  char body[BODY - 4];
  memset(body, 'x', sizeof body);
  send_all(slow, body, sizeof body);
  recv_until_close(slow, resp, sizeof resp, 8000);
  REQUIRE(strstr(resp, "HTTP/1.1 201") && strstr(resp, "\"bytes\":20000"));
  close(slow);
  for (int k = 0; k < OTHERS; k++) {
    recv_until_close(others[k], resp, sizeof resp, 8000);
    REQUIRE(strstr(resp, "HTTP/1.1 200"));
    close(others[k]);
  }
  stop_server();

  /* SIGTERM while the handler waits ends the wait, the upload is answered, and
     then the server ends by itself, long before the deadline. */
  start_server(erydan, src, release, "9000", '1');
  slow = dial();
  send_all(slow, heads[0], strlen(heads[0]));
  nanosleep(&(struct timespec){.tv_nsec = 200000000}, NULL);
  uint64_t asked = now_ms();
  REQUIRE(!kill(server, SIGTERM));
  recv_until_close(slow, resp, sizeof resp, 5000);
  REQUIRE(strstr(resp, "HTTP/1.1 499"));
  close(slow);
  ends(asked);
}

/* Two workers. One that is in the handler of an upload accepts nobody, so who
   comes next is with the other one, whichever took the first. */
static void run_workers(const char *erydan, const char *src, int release) {
  static const char head[] = "PUT /objects/slow HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                             "Content-Length: 20000\r\nConnection: close\r\n\r\n"
                             "part";
  static const char health[] =
      "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
  const struct timespec pause = {.tv_nsec = 200000000};
  char resp[ROOM];
  int slow[2];

  /* Both are in an upload that stops: each ends at its own deadline, and then
     there is a worker for who waited. */
  start_server(erydan, src, release, "1000", '2');
  uint64_t start[2];
  for (int k = 0; k < 2; k++) {
    start[k] = now_ms();
    slow[k] = dial();
    send_all(slow[k], head, sizeof head - 1);
    nanosleep(&pause, NULL);
  }
  int other = dial();
  send_all(other, health, sizeof health - 1);
  for (int k = 0; k < 2; k++) {
    recv_until_close(slow[k], resp, sizeof resp, 8000);
    REQUIRE(strstr(resp, "HTTP/1.1 408"));
    REQUIRE(now_ms() - start[k] >= 700);
    close(slow[k]);
  }
  recv_until_close(other, resp, sizeof resp, 8000);
  REQUIRE(strstr(resp, "HTTP/1.1 200"));
  close(other);
  stop_server();

  /* One upload that stops holds up nobody at the other worker. SIGTERM to the
     supervisor ends the waits of both. It would kill a worker that did not end
     after 9 s, and then its upload had no answer. */
  start_server(erydan, src, release, "9000", '2');
  for (int k = 0; k < 2; k++) {
    slow[k] = dial();
    send_all(slow[k], head, sizeof head - 1);
    nanosleep(&pause, NULL);
    for (int n = 0; !k && n < 4; n++) {
      other = dial();
      send_all(other, health, sizeof health - 1);
      recv_until_close(other, resp, sizeof resp, 3000);
      REQUIRE(strstr(resp, "HTTP/1.1 200"));
      close(other);
    }
  }
  const uint64_t asked = now_ms();
  REQUIRE(!kill(server, SIGTERM));
  for (int k = 0; k < 2; k++) {
    recv_until_close(slow[k], resp, sizeof resp, 5000);
    REQUIRE(strstr(resp, "HTTP/1.1 499"));
    close(slow[k]);
  }
  ends(asked);
}

static void run_suite(const char *erydan, const char *src, int release) {
  start_server(erydan, src, release, "5000", '1');

  /* 1. Content-Length upload > 8 KiB */
  enum { BIG = 20000 };
  unsigned char payload[BIG];
  for (size_t i = 0; i < BIG; i++)
    payload[i] = (unsigned char)('a' + (i % 26));
  uint64_t want_fnv = fnv1a(payload, BIG);
  char hdr[256], resp[ROOM], expect_str[256];
  int s = dial();
  int hn = snprintf(hdr, sizeof hdr,
                    "PUT /objects/blob HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                    "Content-Length: %d\r\nConnection: close\r\n\r\n",
                    BIG);
  send_all(s, hdr, (size_t)hn);
  send_all(s, payload, 1234);
  nanosleep(&(struct timespec){.tv_nsec = 20000000}, NULL);
  send_all(s, payload + 1234, BIG - 1234);
  recv_until_close(s, resp, sizeof resp, 10000);
  close(s);
  snprintf(expect_str, sizeof expect_str, "\"fnv\":%llu",
           (unsigned long long)want_fnv);
  REQUIRE(strstr(resp, "HTTP/1.1 201") && strstr(resp, "\"bytes\":20000") &&
          strstr(resp, expect_str) && strstr(resp, "\"chunked\":false"));

  /* 2. Chunked upload split across partial TCP writes */
  enum { PART = 12345 };
  uint64_t chunk_fnv = fnv1a(payload, PART);
  s = dial();
  static const char ch_hdr[] =
      "PUT /objects/c1 HTTP/1.1\r\nHost: 127.0.0.1\r\n"
      "Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n";
  send_all(s, ch_hdr, sizeof ch_hdr - 1);
  send_all(s, "d\r\n", 3);
  send_all(s, payload, 13);
  send_all(s, "\r\n", 2);
  nanosleep(&(struct timespec){.tv_nsec = 15000000}, NULL);
  char szline[32];
  int sn = snprintf(szline, sizeof szline, "%x\r\n", PART - 13);
  send_all(s, szline, (size_t)sn);
  send_all(s, payload + 13, 4000);
  nanosleep(&(struct timespec){.tv_nsec = 15000000}, NULL);
  send_all(s, payload + 4013, PART - 4013);
  send_all(s, "\r\n0\r\n\r\n", 7);
  recv_until_close(s, resp, sizeof resp, 10000);
  close(s);
  snprintf(expect_str, sizeof expect_str, "\"fnv\":%llu",
           (unsigned long long)chunk_fnv);
  REQUIRE(strstr(resp, "HTTP/1.1 201") && strstr(resp, "\"bytes\":12345") &&
          strstr(resp, expect_str) && strstr(resp, "\"chunked\":true"));

  /* 3. Over-limit upload rejected with 413 */
  s = dial();
  static const char big_hdr[] =
      "PUT /objects/huge HTTP/1.1\r\nHost: 127.0.0.1\r\n"
      "Content-Length: 100000\r\nConnection: close\r\n\r\n";
  send_all(s, big_hdr, sizeof big_hdr - 1);
  send_all(s, payload, 1024);
  recv_until_close(s, resp, sizeof resp, 10000);
  close(s);
  REQUIRE(strstr(resp, "HTTP/1.1 413"));

  /* 4. Sized streaming download + keep-alive reuse */
  s = dial();
  static const char dl_req[] =
      "GET /objects/blob HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: keep-alive\r\n\r\n";
  send_all(s, dl_req, sizeof dl_req - 1);
  size_t got = 0;
  char *body = NULL;
  resp[0] = 0;
  while (got < sizeof resp - 1) {
    struct pollfd f = {.fd = s, .events = POLLIN};
    REQUIRE(poll(&f, 1, 10000) == 1);
    ssize_t k = recv(s, resp + got, sizeof resp - 1 - got, 0);
    REQUIRE(k > 0);
    got += (size_t)k;
    resp[got] = 0;
    body = strstr(resp, "\r\n\r\n");
    if (body && got - (size_t)((body + 4) - resp) >= 16384)
      break;
  }
  REQUIRE(body && strstr(resp, "HTTP/1.1 200") &&
          strstr(resp, "Content-Length: 16384"));
  body += 4;
  for (size_t i = 0; i < 16384; i++)
    REQUIRE(body[i] == (char)('A' + ((i % 4096) % 26)));

  /* Keep-alive GET /health on the exact same connection */
  static const char h_req[] =
      "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
  send_all(s, h_req, sizeof h_req - 1);
  recv_some(s, resp, sizeof resp, "{\"status\":\"ok\"}");
  close(s);
  REQUIRE(strstr(resp, "HTTP/1.1 200"));

  /* 5. Chunked streaming download */
  s = dial();
  static const char cd_req[] =
      "GET /chunked HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
  send_all(s, cd_req, sizeof cd_req - 1);
  recv_until_close(s, resp, sizeof resp, 10000);
  close(s);
  REQUIRE(strstr(resp, "HTTP/1.1 200") &&
          strstr(resp, "Transfer-Encoding: chunked") &&
          strstr(resp, "part-1\n") && strstr(resp, "part-2\n") &&
          strstr(resp, "part-3\n") && strstr(resp, "\r\n0\r\n\r\n"));

  /* 6. Mid-stream disconnect leaves server healthy */
  s = dial();
  static const char drop_hdr[] =
      "PUT /objects/drop HTTP/1.1\r\nHost: 127.0.0.1\r\n"
      "Content-Length: 32768\r\nConnection: close\r\n\r\n";
  send_all(s, drop_hdr, sizeof drop_hdr - 1);
  send_all(s, payload, 500);
  close(s);
  nanosleep(&(struct timespec){.tv_nsec = 30000000}, NULL);
  s = dial();
  send_all(s, h_req, sizeof h_req - 1);
  recv_until_close(s, resp, sizeof resp, 5000);
  close(s);
  REQUIRE(strstr(resp, "HTTP/1.1 200") && strstr(resp, "{\"status\":\"ok\"}"));

  stop_server();
}

int main(int argc, char **argv) {
  REQUIRE(argc == 3);
  signal(SIGPIPE, SIG_IGN);
  REQUIRE(mkdtemp(directory));
  atexit(cleanup);
  run_suite(argv[1], argv[2], 0);
  run_suite(argv[1], argv[2], 1);
  run_waiting(argv[1], argv[2], 0);
  run_waiting(argv[1], argv[2], 1);
  run_workers(argv[1], argv[2], 0);
  run_workers(argv[1], argv[2], 1);
#ifdef __APPLE__
  run_waiting(argv[1], argv[2], 2); /* the runtime that the C backend prints */
  run_workers(argv[1], argv[2], 2);
#endif
  return 0;
}

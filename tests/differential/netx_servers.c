/* The two servers over std::netx that keep a table of their own by the place in
   a handle, as clients see them:
     netx_servers_test ERYDAN API_ERY NETX_SERVER_ERY [native]
   Each is built as C and, if said, as machine code for this host, but for the
   first on Linux, which has TLS. Two connections are open at once, each asks
   twice, and both close. That is done three times, so that places are used
   again with other handles. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "netx_servers failed line %d: %s (%s)\n", __LINE__, #x,  \
              what);                                                           \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
enum { PATIENCE = 5000, ROUNDS = 3, AT_ONCE = 2 };
static const char *what = "";
static pid_t server;
static char directory[] = P_tmpdir "/ery-servers-XXXXXX";
static char program[64];

static void cleanup(void) {
  if (server > 0) {
    kill(server, SIGKILL);
    waitpid(server, NULL, 0);
  }
  unlink(program);
  rmdir(directory);
}
static long now(void) {
  struct timespec t;
  REQUIRE(!clock_gettime(CLOCK_MONOTONIC, &t));
  return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
/* Reads until `end` is there, or fails. */
static void hear(int from, char *text, size_t room, const char *end) {
  const long until = now() + PATIENCE;
  size_t n = 0;
  text[0] = 0;
  while (!strstr(text, end)) {
    struct pollfd f = {.fd = from, .events = POLLIN};
    const long left = until - now();
    REQUIRE(left > 0 && n < room - 1 && poll(&f, 1, (int)left) == 1);
    const ssize_t k = read(from, text + n, room - 1 - n);
    REQUIRE(k > 0);
    n += (size_t)k;
    text[n] = 0;
  }
}
static void build(const char *erydan, const char *source, int as_c) {
  const pid_t child = fork();
  REQUIRE(child >= 0);
  if (!child) {
    if (as_c)
      execl(erydan, erydan, "build", source, "--backend", "c", "--app",
            "--allow-files", "--allow-net", "--out", program, (char *)NULL);
    else
      execl(erydan, erydan, "build", source, "--host", "--app", "--allow-files",
            "--allow-net", "--out", program, (char *)NULL);
    _exit(127);
  }
  int status;
  REQUIRE(waitpid(child, &status, 0) == child && WIFEXITED(status) &&
          !WEXITSTATUS(status));
}
/* Starts it and gives the port that it says. */
static unsigned short start(const char *second, const char *third) {
  int ends[2];
  REQUIRE(!pipe(ends));
  server = fork();
  REQUIRE(server >= 0);
  if (!server) {
    dup2(ends[1], STDOUT_FILENO);
    close(ends[0]);
    close(ends[1]);
    execl(program, program, "0", second, third, (char *)NULL);
    _exit(127);
  }
  close(ends[1]);
  char said[256];
  hear(ends[0], said, sizeof said, "\n");
  close(ends[0]);
  const char *port = strstr(said, "127.0.0.1:");
  REQUIRE(port);
  const long number = strtol(port + 10, NULL, 10);
  REQUIRE(number > 0 && number < 65536);
  return (unsigned short)number;
}
static void ask(int s) {
  static const char question[] = "GET /health HTTP/1.1\r\nHost: a\r\n\r\n";
  char answer[2048];
  REQUIRE(write(s, question, sizeof question - 1) ==
          (ssize_t)sizeof question - 1);
  hear(s, answer, sizeof answer, "}");
  REQUIRE(!strncmp(answer, "HTTP/1.1 200 ", 13));
}
static void visit(unsigned short port) {
  for (int round = 0; round < ROUNDS; round++) {
    int s[AT_ONCE];
    for (int k = 0; k < AT_ONCE; k++) {
      struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(port)};
      to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
      s[k] = socket(AF_INET, SOCK_STREAM, 0);
      REQUIRE(s[k] >= 0 && !connect(s[k], (struct sockaddr *)&to, sizeof to));
    }
    for (int k = 0; k < 2 * AT_ONCE; k++)
      ask(s[k % AT_ONCE]);
    for (int k = 0; k < AT_ONCE; k++)
      close(s[k]);
  }
}
/* It ends by itself or on a signal, and well. */
static void ends(int signal) {
  if (signal)
    REQUIRE(!kill(server, signal));
  const long until = now() + PATIENCE;
  int status;
  pid_t gone;
  while (!(gone = waitpid(server, &status, WNOHANG)) && now() < until)
    poll(NULL, 0, 5);
  REQUIRE(gone == server);
  server = 0;
  REQUIRE(WIFEXITED(status) && !WEXITSTATUS(status));
}
int main(int argc, char **argv) {
  REQUIRE((argc == 4 || argc == 5) && mkdtemp(directory));
  signal(SIGPIPE, SIG_IGN);
  snprintf(program, sizeof program, "%s/program", directory);
  atexit(cleanup);
  char last[16];
  snprintf(last, sizeof last, "%d", ROUNDS * AT_ONCE);
#ifdef __APPLE__
  const int first = 0;
#else
  const int first = 1;
#endif
  for (int k = first; k < 4; k++) {
    static const char *const names[] = {
        "api.ery", "api.ery as C", "netx_server.ery", "netx_server.ery as C"};
    what = names[k];
    if (k % 2 == 0 && argc == 4)
      continue;
    build(argv[1], argv[2 + k / 2], k % 2);
    if (k < 2) {
      visit(start("127.0.0.1", "8"));
      ends(SIGTERM);
    } else { /* it ends when that many connections did */
      visit(start(last, NULL));
      ends(0);
    }
    unlink(program);
  }
  return 0;
}

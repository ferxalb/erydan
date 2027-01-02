/* A server whose handlers are blocks, as its clients see it: what one request
   stores, the next one reads. The answers are written out by hand.

     state_test ERYDAN STOCK.ery [BACKEND] */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include <arpa/inet.h>
#include <netinet/in.h>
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
      fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
enum { PORT = 8080, ROOM = 4096 };
static pid_t server;
static char directory[] = P_tmpdir "/ery-state-XXXXXX";
static char program[sizeof directory + 8];
static void clean(void) {
  if (server > 0) {
    kill(server, SIGKILL);
    waitpid(server, NULL, 0);
  }
  unlink(program);
  rmdir(directory);
}
/* A connected socket, or -1. */
static int connected(void) {
  const int s = socket(AF_INET, SOCK_STREAM, 0);
  REQUIRE(s >= 0);
  struct sockaddr_in at = {0};
  at.sin_family = AF_INET;
  at.sin_port = htons(PORT);
  at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (connect(s, (struct sockaddr *)&at, sizeof at)) {
    close(s);
    return -1;
  }
  return s;
}
/* One request, and the status and body of what answers it. */
static void answers(const char *method, const char *path, const char *status,
                    const char *body) {
  const int s = connected();
  REQUIRE(s >= 0);
  char request[256], reply[ROOM + 1];
  const int n = snprintf(request, sizeof request,
                         "%s %s HTTP/1.1\r\nHost: localhost\r\n"
                         "Content-Length: 0\r\nConnection: close\r\n\r\n",
                         method, path);
  REQUIRE(n > 0 && write(s, request, (size_t)n) == n);
  size_t got = 0;
  for (ssize_t r; got < ROOM && (r = read(s, reply + got, ROOM - got)) > 0;)
    got += (size_t)r;
  close(s);
  reply[got] = 0;
  const char *at = strstr(reply, "\r\n\r\n");
  if (!at || strncmp(reply + 9, status, 3) || strcmp(at + 4, body)) {
    fprintf(stderr, "%s %s: wants %s %s\ngot %s\n", method, path, status, body,
            reply);
    exit(1);
  }
}
int main(int argc, char **argv) {
  REQUIRE(argc == 3 || argc == 4);
  alarm(80);
  signal(SIGPIPE, SIG_IGN);
  REQUIRE(mkdtemp(directory));
  snprintf(program, sizeof program, "%s/stock", directory);
  atexit(clean);
  const int taken = connected();
  REQUIRE(taken < 0); /* another server would answer for this one */
  const pid_t builder = fork();
  REQUIRE(builder >= 0);
  if (!builder) {
    char *words[12] = {argv[1], "build", argv[2]};
    int n = 3;
    if (argc == 4) {
      words[n++] = "--backend";
      words[n++] = argv[3];
    } else
#ifdef __APPLE__
      words[n++] = "--host";
#else
      words[n++] = "--native";
#endif
    words[n++] = "--app";
    words[n++] = "--allow-net";
    words[n++] = "--out";
    words[n++] = program;
    execv(words[0], words);
    _exit(127);
  }
  int status;
  REQUIRE(waitpid(builder, &status, 0) == builder && WIFEXITED(status) &&
          !WEXITSTATUS(status));
  server = fork();
  REQUIRE(server >= 0);
  if (!server) {
    alarm(70);
    execv(program, (char *[]){program, NULL});
    _exit(127);
  }
  for (unsigned tries = 0;; tries++) {
    const int s = connected();
    if (s >= 0) {
      close(s);
      break;
    }
    REQUIRE(tries < 500);
    nanosleep(&(struct timespec){0, 10000000}, NULL);
  }
  answers("GET", "/items/tea", "404",
          "{\"error\":\"no such item\",\"status\":404}");
  answers("POST", "/items/tea", "201", "{\"name\":\"tea\",\"count\":1}");
  answers("POST", "/items/coffee", "201", "{\"name\":\"coffee\",\"count\":1}");
  answers("POST", "/items/tea", "200", "{\"name\":\"tea\",\"count\":2}");
  answers("GET", "/items/tea", "200", "{\"name\":\"tea\",\"count\":2}");
  answers("GET", "/total", "200", "{\"items\":2,\"sum\":3}");
  /* The last row takes the place of the one that goes. */
  answers("DELETE", "/items/tea", "200", "{\"left\":1}");
  answers("DELETE", "/items/tea", "404",
          "{\"error\":\"no such item\",\"status\":404}");
  answers("GET", "/items/coffee", "200", "{\"name\":\"coffee\",\"count\":1}");
  answers("GET", "/total", "200", "{\"items\":1,\"sum\":1}");
  puts("ok");
  return 0;
}

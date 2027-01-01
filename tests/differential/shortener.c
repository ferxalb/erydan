/* Two programs of examples as they are used: the link shortener with two
   workers, whose links have to be its clients' after the server ended and began
   again, and the load generator, which has to agree with this client.

     shortener_test ERYDAN SHORTENER.ery LOAD.ery [BACKEND] */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#define HOST "a.example"
#include <unistd.h>
enum { ROOM = 16384, LINKS = 40 };
static pid_t server;
static const char *backend;
static char directory[] = P_tmpdir "/ery-links-XXXXXX";
static unsigned short port;
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static void clean(void) {
  if (server > 0) {
    kill(server, SIGTERM);
    waitpid(server, NULL, 0);
  }
  DIR *d = opendir("."); /* nothing else is in it */
  for (struct dirent *e; d && (e = readdir(d));)
    if (e->d_name[0] != '.')
      unlink(e->d_name);
  if (d)
    closedir(d);
  rmdir(directory);
}
/* The result of a program that ends by itself. */
static int runs(char *const *words) {
  const pid_t child = fork();
  REQUIRE(child >= 0);
  if (!child) {
    alarm(60);
    execv(words[0], words);
    _exit(127);
  }
  int status;
  REQUIRE(waitpid(child, &status, 0) == child);
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
static void build(const char *erydan, const char *from, const char *out) {
#ifdef __APPLE__
  char own[] = "--host";
#else
  char own[] = "--native";
#endif
  char *words[16];
  int n = 0;
  words[n++] = (char *)erydan;
  words[n++] = "build";
  words[n++] = (char *)from;
  words[n++] = "--edition";
  words[n++] = "2026";
  if (backend) {
    words[n++] = "--backend";
    words[n++] = (char *)backend;
  } else
    words[n++] = own;
  words[n++] = "--app";
  words[n++] = "--allow-net";
  if (!strcmp(out, "links"))
    words[n++] = "--allow-files";
  words[n++] = "--out";
  words[n++] = (char *)out;
  words[n] = NULL;
  REQUIRE(!runs(words));
}
/* The source with a port that is free, and no other change. */
static void moved(const char *from, const char *to) {
  static char text[ROOM];
  struct sockaddr_in any = {.sin_family = AF_INET};
  any.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t n = sizeof any;
  const int s = socket(AF_INET, SOCK_STREAM, 0);
  REQUIRE(s >= 0 && !bind(s, (struct sockaddr *)&any, sizeof any) &&
          !getsockname(s, (struct sockaddr *)&any, &n));
  close(s);
  port = ntohs(any.sin_port);
  FILE *f = fopen(from, "rb");
  REQUIRE(f);
  const size_t size = fread(text, 1, sizeof text - 1, f);
  REQUIRE(!fclose(f) && size < sizeof text - 1);
  char *at = strstr(text, "app.listen(8080)");
  REQUIRE(at && (f = fopen(to, "wb")));
  fprintf(f, "%.*sapp.listen(%u)%s", (int)(at - text), text, port, at + 16);
  REQUIRE(!fclose(f));
}
static void start(void) {
  int out[2];
  REQUIRE(!pipe(out));
  server = fork();
  REQUIRE(server >= 0);
  if (!server) {
    dup2(out[1], 1);
    close(out[0]);
    close(out[1]);
    execl("./links", "./links", (char *)NULL);
    _exit(127);
  }
  close(out[1]);
  char line[128] = "";
  struct pollfd p = {.fd = out[0], .events = POLLIN};
  REQUIRE(poll(&p, 1, 10000) == 1 && read(out[0], line, 127) > 0);
  REQUIRE(strstr(line, "listening"));
  close(out[0]);
}
static void ends(void) {
  int status;
  REQUIRE(!kill(server, SIGTERM));
  for (int k = 0; k < 150 && !waitpid(server, &status, WNOHANG); k++) {
    REQUIRE(k < 149);
    nanosleep(&(struct timespec){.tv_nsec = 100000000}, NULL);
  }
  server = 0;
  REQUIRE(WIFEXITED(status) && !WEXITSTATUS(status));
}
static int asked(const char *head, const char *body) {
  char q[2048];
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(port)};
  to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const int s = socket(AF_INET, SOCK_STREAM, 0);
  REQUIRE(s >= 0 && !connect(s, (struct sockaddr *)&to, sizeof to));
  const int n = snprintf(q, sizeof q,
                         "%s HTTP/1.1\r\nHost: a\r\nConnection: close\r\n"
                         "Content-Length: %zu\r\n\r\n%s",
                         head, strlen(body), body);
  REQUIRE(n > 0 && (size_t)n < sizeof q && send(s, q, (size_t)n, 0) == n);
  return s;
}
static const char *said(int s, const char *code) {
  static char t[ROOM];
  size_t n = 0;
  for (ssize_t k = 1; k > 0; n += (size_t)k) {
    struct pollfd p = {.fd = s, .events = POLLIN};
    REQUIRE(poll(&p, 1, 8000) == 1 && n < sizeof t - 1);
    k = recv(s, t + n, sizeof t - 1 - n, 0);
    if (k < 0)
      k = 0;
  }
  t[n] = 0;
  close(s);
  if (strncmp(t, "HTTP/1.1 ", 9) || strncmp(t + 9, code, 3)) {
    fprintf(stderr, "not %s but\n%s\n", code, t);
    exit(1);
  }
  return t;
}
static void finds(const unsigned *code) {
  char what[64];
  for (unsigned k = 0; k < LINKS; k++) {
    snprintf(what, sizeof what, "GET /%u", code[k]);
    const int s = asked(what, "");
    snprintf(what, sizeof what, "Location: https://" HOST "/%u\r\n", k);
    REQUIRE(strstr(said(s, "303"), what));
  }
}
int main(int argc, char **argv) {
  REQUIRE(argc == 4 || argc == 5);
  backend = argv[4];
  signal(SIGPIPE, SIG_IGN);
  REQUIRE(mkdtemp(directory) && !chdir(directory));
  atexit(clean);
  moved(argv[2], "links.ery");
  build(argv[1], "links.ery", "links");
  build(argv[1], argv[3], "load");
  start();
  REQUIRE(strstr(said(asked("GET /links", ""), "200"), "Content-Length: 0"));
  /* All at once, to both workers: each link has a code of its own. */
  int s[LINKS];
  unsigned code[LINKS];
  char body[640], seen[LINKS + 1] = "";
  for (unsigned k = 0; k < LINKS; k++) {
    snprintf(body, sizeof body, "{\"url\":\"https://" HOST "/%u\"}", k);
    s[k] = asked("POST /links", body);
  }
  for (unsigned k = 0; k < LINKS; k++) {
    const char *t = said(s[k], "201"), *at = strstr(t, "{\"code\":");
    char own[64];
    snprintf(own, sizeof own, "\"url\":\"https://" HOST "/%u\"}", k);
    REQUIRE(at && sscanf(at, "{\"code\":%u,", &code[k]) == 1 && strstr(t, own));
    REQUIRE(code[k] >= 1 && code[k] <= LINKS && !seen[code[k]]++);
  }
  finds(code);
  /* What could end a header or is no link is not kept. */
  static const char *const bad[] = {
      "",
      "{}",
      "{\"url\":\"\"}",
      "{\"url\":\"javascript:alert(1)\"}",
      "{\"url\":\"https://" "a/\\r\\nSet-Cookie: b\"}",
      "{\"url\":\"https://" "a/\\u0000\"}",
      "{\"url\":\"https://" "a/ b\"}",
      "{\"url\":\"https://" "a/\\\"\"}"};
  for (size_t k = 0; k < sizeof bad / sizeof *bad; k++)
    said(asked("POST /links", bad[k]), "422");
  for (int more = 0; more < 2; more++) { /* 500 bytes and one more */
    const int n = sprintf(body, "{\"url\":\"https://" "a/");
    memset(body + n, 'x', (size_t)(490 + more));
    strcpy(body + n + 490 + more, "\"}");
    said(asked("POST /links", body), more ? "422" : "201");
  }
  static const char *const none[] = {"GET /0", "GET /42", "GET /x",
                                     "GET /99999999999999999999999"};
  for (size_t k = 0; k < sizeof none / sizeof *none; k++)
    said(asked(none[k], ""), "404");
  FILE *oversized = fopen("link-42", "wbx");
  REQUIRE(oversized);
  memset(body, 'x', 501);
  REQUIRE(fwrite(body, 1, 501, oversized) == 501 && !fclose(oversized));
  REQUIRE(strstr(said(asked("GET /42", ""), "500"), "could not read link"));
  REQUIRE(!unlink("link-42"));
  /* They are there for the next server, and are listed from the newest. */
  ends();
  start();
  finds(code);
  const char *t = strstr(said(asked("GET /links", ""), "200"), "\r\n\r\n");
  unsigned lines = 0;
  REQUIRE(!strncmp(t, "\r\n\r\n41 https://" "a/x", 18));
  while ((t = strchr(t + 4, '\n')))
    lines++, t -= 3;
  REQUIRE(lines == 10);
  REQUIRE(strstr(said(asked("GET /links?from=2", ""), "200"), "\r\n\r\n2 http"));
  /* 1 s of load on a link, and on one that is not there. */
  char number[8];
  snprintf(number, sizeof number, "%u", port);
  REQUIRE(!runs((char *[]){"./load", number, "8", "1", "/1", NULL}));
  REQUIRE(runs((char *[]){"./load", number, "8", "1", "/none", NULL}) == 1);
  REQUIRE(runs((char *[]){"./load", number, "8", "1", NULL}) == 2);
  ends();
  return 0;
}

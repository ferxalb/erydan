/* The wait for one socket of std::netx, under recv_until and the others like
   it. It asks the system about that socket alone, so others that are ready
   neither wake it nor hold it. What nx_wait is there to tell stays for it: a
   signal, cancel_all and the word of the supervisor end this wait and are not
   taken, and cancel of another socket is not looked at. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "netx_internal.h"
#include <errno.h>
#include <poll.h>

/* A signal ends poll. One that comes just before it is seen after this many
   milliseconds. */
enum { NX_LOOK = 100 };

/* The caller has just been told `Again`, so a time that is over is the end also
   if the socket is ready by now. Each loop over this ends by that. */
NetAnswer nx_wait_one(const NxSock *s, uint64_t deadline) {
  for (;;) {
    if (s->cancelled || nx_interrupted())
      return (NetAnswer){NET_CLOSED, 0};
    const uint64_t at = nx_now();
    if (at >= deadline)
      return (NetAnswer){NET_EXPIRED, 0};
    if (s->tls_more && (s->watch & 1))
      return (NetAnswer){NET_OK, 0};
    const uint64_t left = (deadline - at - 1) / 1000000 + 1;
    struct pollfd pf[2] = {
        {s->fd,
         (short)((s->watch & 1 ? POLLIN : 0) | (s->watch & 2 ? POLLOUT : 0)),
         0},
        {nx_ctrl_fd, POLLIN, 0}}; /* below 0 there is none, and poll skips it */
    const int r = poll(pf, 2, left < NX_LOOK ? (int)left : NX_LOOK);
    if (r < 0 && errno != EINTR)
      return (NetAnswer){NET_FAILED, 0};
    if (r > 0)
      return (NetAnswer){pf[1].revents ? NET_CLOSED : NET_OK, 0};
  }
}

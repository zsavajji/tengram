// Records the timeout of every poll() the engine makes (-Dpoll=traced_poll when compiling the engine).
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
extern "C" int traced_poll(struct pollfd *fds, nfds_t n, int timeout) {
  static FILE *f = getenv("POLL_TRACE") ? fopen(getenv("POLL_TRACE"), "w") : nullptr;
  if (f) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); fprintf(f, "%ld.%06ld %d\n", (long)t.tv_sec, (long)t.tv_nsec / 1000, timeout); fflush(f); }
  return poll(fds, n, timeout);
}

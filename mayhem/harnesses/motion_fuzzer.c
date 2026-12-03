// Fuzzes the libController `.motion` file reader (src/controller/c/motion.c) through its
// public API: wbu_motion_new(path) parses and loads the file, then the motion is queried,
// seeked and deleted. wbu_motion_new() works without wb_robot_init() (no devices: joints
// are reported as "not found" and skipped).
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <webots/utils/motion.h>

#define MAX_FD 1024

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
  const char *tmpdir = getenv("TMPDIR");
  char path[4096];
  snprintf(path, sizeof(path), "%s/motion_fuzzer-XXXXXX", (tmpdir && tmpdir[0]) ? tmpdir : "/tmp");
  int fd = mkstemp(path);
  if (fd < 0)
    return 0;
  if (size && write(fd, data, size) != (ssize_t)size) {
    close(fd);
    unlink(path);
    return 0;
  }
  close(fd);

  // wbu_motion_new() leaves its FILE open when the syntax check fails; close any descriptor
  // this input opened so the next input starts from the same state (no fd exhaustion).
  static unsigned char open_before[MAX_FD];
  for (int i = 3; i < MAX_FD; i++)
    open_before[i] = fcntl(i, F_GETFD) != -1;

  WbMotionRef motion = wbu_motion_new(path);
  if (motion) {
    int duration = wbu_motion_get_duration(motion);
    wbu_motion_set_time(motion, duration / 2);
    (void)wbu_motion_get_time(motion);
    (void)wbu_motion_is_over(motion);
    wbu_motion_set_time(motion, duration);
    wbu_motion_delete(motion);
  }

  for (int i = 3; i < MAX_FD; i++)
    if (!open_before[i] && fcntl(i, F_GETFD) != -1)
      close(i);
  unlink(path);
  return 0;
}

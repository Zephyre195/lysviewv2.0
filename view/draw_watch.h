/* GPL-2.0. Monitor new decoded pictures without matching GL submissions.
 * Quiet static images never trigger recovery. Only request one redraw per stall.
 * A GL submission is not proof of physical presentation. */
#pragma once
struct DrawWatch {
  unsigned decoded = 0, submitted = 0, since = 0;
  unsigned retries = 0, pending = 0;
  bool active = false, retried = false;
  bool sample(unsigned now, bool enabled, unsigned pictures, unsigned draws) {
    bool request = false;
    if (!enabled || !active || draws != submitted) {
      pending = 0;
      retried = false;
    } else if (pictures != decoded) {
      if (!pending) since = now;
      if (pending < 2) ++pending;
      if (pending >= 2 && !retried && now - since >= 1500u) {
        request = retried = true;
        if (retries < 999999u) ++retries;
      }
    }
    active = enabled;
    decoded = pictures;
    submitted = draws;
    return request;
  }
};

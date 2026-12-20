#pragma once

// The development machine is a Mac, the MiSTer is Linux: the one call the two do not share.
#include <unistd.h>
#ifdef __APPLE__
inline int fdatasync(int fd) { return fsync(fd); }
#endif

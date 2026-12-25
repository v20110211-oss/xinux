#ifndef XINUX_HOST_COMPAT_STDIO_H
#define XINUX_HOST_COMPAT_STDIO_H
#include_next <stdio.h>
#include <signal.h>
#ifndef SIGPIPE
#define SIGPIPE 13
#endif
#endif

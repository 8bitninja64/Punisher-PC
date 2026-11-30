/* Linux-only <windows.h> shim (never on the Windows include path).
 *
 * A few project and locally patched framework files include <windows.h> for
 * threads, events, SRW locks, Interlocked* and QueryPerformanceCounter. The
 * framework already implements those on POSIX in src/platform (xbox_winnt.h
 * pulls in win32_compat.h), so this header forwards there instead of editing
 * the Windows sources (whose hashes the Windows launchers check). */
#ifndef PUNISHER_LINUX_WINDOWS_SHIM_H
#define PUNISHER_LINUX_WINDOWS_SHIM_H
#ifdef _WIN32
#error "platform/linux/include must not be on a Windows include path"
#endif
#include "platform/xbox_winnt.h"
#ifndef CreateEvent
#define CreateEvent CreateEventA
#endif
#ifndef YieldProcessor
#define YieldProcessor() __builtin_ia32_pause()
#endif
#endif

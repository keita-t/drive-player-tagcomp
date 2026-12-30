// SPDX-License-Identifier: LGPL-2.1-only
#ifndef TAGCOMP_EXPORT_H
#define TAGCOMP_EXPORT_H

// TAGCOMP_STATIC is defined for everything that links the static library, TAGCOMP_BUILDING while
// the library itself is built. The build system sets both.
#if defined(TAGCOMP_STATIC)
#  define TAGCOMP_EXPORT
#elif defined(_WIN32)
#  if defined(TAGCOMP_BUILDING)
#    define TAGCOMP_EXPORT __declspec(dllexport)
#  else
#    define TAGCOMP_EXPORT __declspec(dllimport)
#  endif
#else
#  define TAGCOMP_EXPORT __attribute__((visibility("default")))
#endif

#endif

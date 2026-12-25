/* config.h for libsidplayfp in sidplay.demuxer, in place of the one     */
/* configure writes. Used for the MorphOS class and the host tests.      */

#ifndef SIDPLAY_DEMUXER_CONFIG_H
#define SIDPLAY_DEMUXER_CONFIG_H

#define PACKAGE_NAME     "libsidplayfp"
#define PACKAGE_VERSION  "3.2.1b"
#define PACKAGE_URL      "https://github.com/libsidplayfp/libsidplayfp/"
#define VERSION          PACKAGE_VERSION

#define HAVE_CXX17 1          /* built with -std=c++17 */

/* tunes are read from memory, never from standard input */
#define SIDTUNE_NO_STDIN_LOADER 1
#define SIZEOF_INT 4
#define SIZEOF_SHORT 2

#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#  define WORDS_BIGENDIAN 1
#endif

#endif

lib_LTLIBRARIES = libvlcbtree.la
include_HEADERS = vlc_btree.h

libvlcbtree_la_SOURCES = vlc_btree.c
libvlcbtree_la_CFLAGS = -I$(top_builddir) -Wall -Wextra -pedantic -std=c11 -pthread -DVLC_BTREE_BUILD
libvlcbtree_la_LDFLAGS = -no-undefined -pthread -version-info 1:0:1

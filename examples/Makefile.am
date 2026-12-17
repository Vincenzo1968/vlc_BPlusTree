noinst_PROGRAMS = example_console

example_console_SOURCES = c/console/main.c
example_console_CFLAGS = -I$(top_srcdir)/src -Wall -Wextra -std=c11
example_console_LDADD = $(top_builddir)/src/libvlcbtree.la

if HAVE_GTK4
noinst_PROGRAMS += example_gtk4
example_gtk4_SOURCES = c/gtk4/main.c
example_gtk4_CFLAGS = -I$(top_srcdir)/src $(GTK4_CFLAGS) -Wall -Wextra -std=c11
example_gtk4_LDADD = $(top_builddir)/src/libvlcbtree.la $(GTK4_LIBS)
endif

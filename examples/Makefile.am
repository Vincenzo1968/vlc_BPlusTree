noinst_PROGRAMS = example_console

example_console_SOURCES = c/console/main.c
example_console_CFLAGS = -I$(top_srcdir)/src -Wall -Wextra -std=c11
example_console_LDADD = $(top_builddir)/src/libvlcbtree.la

if HAVE_GTK4
noinst_PROGRAMS += example_gtk4 example_gtk4_grid

example_gtk4_SOURCES = c/gtk4/main.c
example_gtk4_CFLAGS = -I$(top_srcdir)/src $(GTK4_CFLAGS) -Wall -Wextra -std=c11
example_gtk4_LDADD = $(top_builddir)/src/libvlcbtree.la $(GTK4_LIBS)

example_gtk4_grid_SOURCES = c/gtk4_grid/main.c
example_gtk4_grid_CFLAGS = -I$(top_srcdir)/src $(GTK4_CFLAGS) -Wall -Wextra -std=c11
example_gtk4_grid_LDADD = $(top_builddir)/src/libvlcbtree.la $(GTK4_LIBS)
endif

# Variable-length example
if HAVE_GTK4
else
noinst_PROGRAMS += c/varlen/example_varlen
c_varlen_example_varlen_SOURCES = c/varlen/main.c
c_varlen_example_varlen_LDADD = ../src/libvlcbtree.la
c_varlen_example_varlen_CFLAGS = -I$(top_srcdir)/src
endif

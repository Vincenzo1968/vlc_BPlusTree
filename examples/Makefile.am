# Examples Makefile
# Copyright (C) 2026 Vincenzo Lo Cicero

noinst_PROGRAMS =

# Console example - fixed-length records
noinst_PROGRAMS += c/console/fixedlen/example_console
c_console_fixedlen_example_console_SOURCES = c/console/fixedlen/main.c
c_console_fixedlen_example_console_LDADD = ../src/libvlcbtree.la
c_console_fixedlen_example_console_CFLAGS = -I$(top_srcdir)/src

# Console example - variable-length records
noinst_PROGRAMS += c/console/varlen/example_console_varlen
c_console_varlen_example_console_varlen_SOURCES = c/console/varlen/main.c
c_console_varlen_example_console_varlen_LDADD = ../src/libvlcbtree.la
c_console_varlen_example_console_varlen_CFLAGS = -I$(top_srcdir)/src

# GTK4 tree visualizer
if HAVE_GTK4
noinst_PROGRAMS += c/gtk4/example_gtk4
c_gtk4_example_gtk4_SOURCES = c/gtk4/main.c
c_gtk4_example_gtk4_LDADD = ../src/libvlcbtree.la $(GTK4_LIBS)
c_gtk4_example_gtk4_CFLAGS = -I$(top_srcdir)/src $(GTK4_CFLAGS)

# GTK4 grid example - fixed-length records
noinst_PROGRAMS += c/gtk4_grid/example_gtk4_grid
c_gtk4_grid_example_gtk4_grid_SOURCES = c/gtk4_grid/main.c
c_gtk4_grid_example_gtk4_grid_LDADD = ../src/libvlcbtree.la $(GTK4_LIBS)
c_gtk4_grid_example_gtk4_grid_CFLAGS = -I$(top_srcdir)/src $(GTK4_CFLAGS)

# GTK4 grid example - variable-length records
noinst_PROGRAMS += c/gtk4_grid_varlen/example_gtk4_grid_varlen
c_gtk4_grid_varlen_example_gtk4_grid_varlen_SOURCES = c/gtk4_grid_varlen/main.c
c_gtk4_grid_varlen_example_gtk4_grid_varlen_LDADD = ../src/libvlcbtree.la $(GTK4_LIBS)
c_gtk4_grid_varlen_example_gtk4_grid_varlen_CFLAGS = -I$(top_srcdir)/src $(GTK4_CFLAGS) -Wall -Wextra -pedantic -std=c11
endif

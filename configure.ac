AC_PREREQ([2.69])
AC_INIT(libvlcbtree, 0.1.0, vincenzolocicero68@gmail.com)
AC_CONFIG_SRCDIR([src/vlc_btree.c])
AC_CONFIG_HEADERS([config.h])
AC_CONFIG_MACRO_DIRS([m4])

AM_INIT_AUTOMAKE([foreign subdir-objects -Wall -Werror])
AM_SILENT_RULES([yes])

: ${CFLAGS="-O3 -g"}
AC_PROG_CC
AM_PROG_AR
LT_INIT([win32-dll])

# Verifica presenza di pdflatex per compilare il manuale
AC_CHECK_PROG([PDFLATEX], [pdflatex], [yes], [no])
AM_CONDITIONAL([HAVE_PDFLATEX], [test "x$PDFLATEX" = "xyes"])

# Verifica opzionale di GTK4 (disabilitata in cross-compilazione se non specificato)
AC_CANONICAL_HOST
PKG_PROG_PKG_CONFIG
AS_IF([test "x$cross_compiling" = "xyes"], [
    have_gtk4=no
], [
    PKG_CHECK_MODULES([GTK4], [gtk4], [have_gtk4=yes], [have_gtk4=no])
])
AM_CONDITIONAL([HAVE_GTK4], [test "x$have_gtk4" = "xyes"])

AC_CONFIG_FILES([
    Makefile
    src/Makefile
    examples/Makefile
    docs/Makefile
])
AC_OUTPUT

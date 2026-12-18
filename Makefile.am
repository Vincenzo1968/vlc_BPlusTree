ACLOCAL_AMFLAGS = -I m4
SUBDIRS = src examples docs

# Test suite
TESTS = tests/test_varlen
check_PROGRAMS = tests/test_varlen
tests_test_varlen_SOURCES = tests/test_varlen.c
tests_test_varlen_LDADD = src/libvlcbtree.la
tests_test_varlen_CFLAGS = -I$(top_srcdir)/src

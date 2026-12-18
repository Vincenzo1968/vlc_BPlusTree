ACLOCAL_AMFLAGS = -I m4
SUBDIRS = src examples docs

# Test suite
TESTS = tests/test_fixedlen tests/test_varlen
check_PROGRAMS = tests/test_fixedlen tests/test_varlen

tests_test_fixedlen_SOURCES = tests/test_fixedlen.c
tests_test_fixedlen_LDADD = src/libvlcbtree.la
tests_test_fixedlen_CFLAGS = -I$(top_srcdir)/src -Wall -Wextra -pedantic -std=c11

tests_test_varlen_SOURCES = tests/test_varlen.c
tests_test_varlen_LDADD = src/libvlcbtree.la
tests_test_varlen_CFLAGS = -I$(top_srcdir)/src -Wall -Wextra -pedantic -std=c11

CLEANFILES = *.db

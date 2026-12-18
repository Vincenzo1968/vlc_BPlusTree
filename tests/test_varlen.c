#include <vlc_btree.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>

static int tests_passed = 0;
static int tests_failed = 0;

#define TEST(name) printf("Test: %s... ", name)
#define PASS()            \
	do                    \
	{                     \
		printf("PASS\n"); \
		tests_passed++;   \
	} while (0)
#define FAIL(msg)                  \
	do                             \
	{                              \
		printf("FAIL: %s\n", msg); \
		tests_failed++;            \
	} while (0)

void test_insert_find(void)
{
	vlc_btree_t *t = NULL;
	uint8_t buf[512], out[512];
	uint32_t len = 0;
	int i;

	TEST("insert and find variable records");
	remove("test_varlen.db");
	if (vlc_btree_open(&t, "test_varlen.db", 0) != VLC_BTREE_OK)
	{
		FAIL("open failed");
		return;
	}

	for (i = 1; i <= 50; i++)
	{
		uint32_t L = 20 + (uint32_t)(i % 5) * 15;
		memset(buf, 'A' + (i % 26), L);
		if (vlc_btree_insert_var(t, i * 10, buf, L) != VLC_BTREE_OK)
		{
			FAIL("insert failed");
			vlc_btree_close(t);
			return;
		}
	}

	for (i = 1; i <= 50; i++)
	{
		uint32_t L = 20 + (uint32_t)(i % 5) * 15;
		if (vlc_btree_find_var(t, i * 10, out, sizeof(out), &len) != VLC_BTREE_OK || len != L)
		{
			FAIL("find failed");
			vlc_btree_close(t);
			return;
		}
		for (uint32_t j = 0; j < L; j++)
		{
			if (out[j] != (uint8_t)('A' + (i % 26)))
			{
				FAIL("data mismatch");
				vlc_btree_close(t);
				return;
			}
		}
	}

	vlc_btree_close(t);
	remove("test_varlen.db");
	PASS();
}

void test_delete(void)
{
	vlc_btree_t *t = NULL;
	uint8_t buf[512], out[512];
	uint32_t len = 0;
	int i;

	TEST("delete variable records");
	remove("test_varlen.db");
	if (vlc_btree_open(&t, "test_varlen.db", 0) != VLC_BTREE_OK)
	{
		FAIL("open failed");
		return;
	}

	for (i = 1; i <= 50; i++)
	{
		uint32_t L = 20 + (uint32_t)(i % 5) * 15;
		memset(buf, 'A' + (i % 26), L);
		if (vlc_btree_insert_var(t, i * 10, buf, L) != VLC_BTREE_OK)
		{
			FAIL("insert failed");
			vlc_btree_close(t);
			return;
		}
	}

	for (i = 1; i <= 25; i++)
	{
		if (vlc_btree_delete(t, i * 10) != VLC_BTREE_OK)
		{
			FAIL("delete failed");
			vlc_btree_close(t);
			return;
		}
	}

	for (i = 26; i <= 50; i++)
	{
		uint32_t L = 20 + (uint32_t)(i % 5) * 15;
		if (vlc_btree_find_var(t, i * 10, out, sizeof(out), &len) != VLC_BTREE_OK || len != L)
		{
			FAIL("find after delete failed");
			vlc_btree_close(t);
			return;
		}
	}

	vlc_btree_close(t);
	remove("test_varlen.db");
	PASS();
}

void test_update(void)
{
	vlc_btree_t *t = NULL;
	uint8_t buf[512], out[512];
	uint32_t len = 0;

	TEST("update variable records");
	remove("test_varlen.db");
	if (vlc_btree_open(&t, "test_varlen.db", 0) != VLC_BTREE_OK)
	{
		FAIL("open failed");
		return;
	}

	memset(buf, 'A', 20);
	if (vlc_btree_insert_var(t, 100, buf, 20) != VLC_BTREE_OK)
	{
		FAIL("insert failed");
		vlc_btree_close(t);
		return;
	}

	memset(buf, 'B', 40);
	if (vlc_btree_update_var(t, 100, buf, 40) != VLC_BTREE_OK)
	{
		FAIL("update failed");
		vlc_btree_close(t);
		return;
	}

	if (vlc_btree_find_var(t, 100, out, sizeof(out), &len) != VLC_BTREE_OK || len != 40)
	{
		FAIL("find after update failed");
		vlc_btree_close(t);
		return;
	}

	vlc_btree_close(t);
	remove("test_varlen.db");
	PASS();
}

int main(void)
{
	test_insert_find();
	test_delete();
	test_update();

	printf("\n%d tests passed, %d tests failed\n", tests_passed, tests_failed);
	return tests_failed > 0 ? 1 : 0;
}

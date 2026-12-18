// Variable-length B+Tree test suite
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vlc_btree.h"

#define CHECK(cond)                                                            \
	do                                                                         \
	{                                                                          \
		if (!(cond))                                                           \
		{                                                                      \
			fprintf(stderr, "CHECK FAILED at line %d: %s\n", __LINE__, #cond); \
			exit(1);                                                           \
		}                                                                      \
	} while (0)

static void fill_payload(uint8_t *buf, int64_t seed, uint32_t len)
{
	uint32_t i;
	for (i = 0; i < len; i++)
		buf[i] = (uint8_t)(((uint64_t)seed * 31ULL + (uint64_t)i * 17ULL) & 0xFFU);
}

static int verify_payload(const uint8_t *buf, int64_t seed, uint32_t len)
{
	uint32_t i;
	for (i = 0; i < len; i++)
	{
		uint8_t expected = (uint8_t)(((uint64_t)seed * 31ULL + (uint64_t)i * 17ULL) & 0xFFU);
		if (buf[i] != expected)
			return 0;
	}
	return 1;
}

static uint32_t expected_len_for(int64_t key, int phase)
{
	if (phase == 0)
		return 50U + (uint32_t)((key % 7) * 60);
	if ((key / 10) % 2 == 0)
		return 16U;
	if ((key / 10) % 5 == 1)
		return 900U;
	return 50U + (uint32_t)((key % 7) * 60);
}

static int64_t expected_seed_for(int64_t key, int phase)
{
	return (phase == 0) ? key : (key + 1000);
}

static int inspect_cb(const vlc_btree_node_info_t *info, void *user_data)
{
	int *nodes = (int *)user_data;
	uint16_t i;
	(*nodes)++;
	for (i = 1; i < info->num_keys; i++)
		CHECK(info->keys[i] > info->keys[i - 1U]);
	return 0;
}

static void scan_verify(vlc_btree_t *t, int expected_count, int phase)
{
	vlc_btree_cursor_t *cur = NULL;
	uint8_t buf[4096];
	int64_t k = 0, prev = -1;
	uint32_t len = 0;
	int count = 0;
	vlc_btree_err_t e;

	CHECK(vlc_btree_cursor_open(t, &cur) == VLC_BTREE_OK);
	for (e = vlc_btree_cursor_first(cur); e == VLC_BTREE_OK; e = vlc_btree_cursor_next(cur))
	{
		CHECK(vlc_btree_cursor_current(cur, &k, buf) == VLC_BTREE_ERR_MODE);
		CHECK(vlc_btree_cursor_current_var(cur, &k, buf, sizeof(buf), &len) == VLC_BTREE_OK);
		CHECK(k > prev);
		CHECK(len == expected_len_for(k, phase));
		CHECK(verify_payload(buf, expected_seed_for(k, phase), len));
		prev = k;
		count++;
	}
	CHECK(e == VLC_BTREE_ERR_EOF);
	CHECK(count == expected_count);

	count = 0;
	prev = INT64_MAX;
	for (e = vlc_btree_cursor_last(cur); e == VLC_BTREE_OK; e = vlc_btree_cursor_prev(cur))
	{
		CHECK(vlc_btree_cursor_current_var(cur, &k, buf, sizeof(buf), &len) == VLC_BTREE_OK);
		CHECK(k < prev);
		CHECK(len == expected_len_for(k, phase));
		CHECK(verify_payload(buf, expected_seed_for(k, phase), len));
		prev = k;
		count++;
	}
	CHECK(e == VLC_BTREE_ERR_EOF);
	CHECK(count == expected_count);
	vlc_btree_cursor_close(cur);
}

static void test_modes_and_three_way_split(void)
{
	vlc_btree_t *t = NULL;
	vlc_btree_cursor_t *cur = NULL;
	uint8_t buf[3000], out[3000];
	uint32_t len = 0;
	int64_t k = 0;
	vlc_btree_stats_t st;
	const char *db = "test_varlen_3way.db";

	remove(db);
	CHECK(vlc_btree_open(&t, db, 0) == VLC_BTREE_OK);
	CHECK(vlc_btree_insert(t, 1, buf) == VLC_BTREE_ERR_MODE);
	CHECK(vlc_btree_update(t, 1, buf) == VLC_BTREE_ERR_MODE);
	CHECK(vlc_btree_find(t, 1, buf) == VLC_BTREE_ERR_MODE);
	CHECK(vlc_btree_insert_var(t, 1, buf, 5000) == VLC_BTREE_ERR_TOO_BIG);

	// Zero-length record check
	CHECK(vlc_btree_insert_var(t, 42, NULL, 0) == VLC_BTREE_OK);
	CHECK(vlc_btree_insert_var(t, 42, NULL, 0) == VLC_BTREE_ERR_DUPLICATE);
	CHECK(vlc_btree_record_len(t, 42, &len) == VLC_BTREE_OK && len == 0);
	CHECK(vlc_btree_delete(t, 42) == VLC_BTREE_OK);

	// Trigger 3-way leaf split: [2000B, 2000B] + 3000B in the middle
	fill_payload(buf, 10, 2000);
	CHECK(vlc_btree_insert_var(t, 10, buf, 2000) == VLC_BTREE_OK);
	fill_payload(buf, 30, 2000);
	CHECK(vlc_btree_insert_var(t, 30, buf, 2000) == VLC_BTREE_OK);
	fill_payload(buf, 20, 3000);
	CHECK(vlc_btree_insert_var(t, 20, buf, 3000) == VLC_BTREE_OK);

	CHECK(vlc_btree_find_var(t, 20, out, 100, &len) == VLC_BTREE_ERR_TOO_SMALL && len == 3000);
	CHECK(vlc_btree_find_var(t, 10, out, sizeof(out), &len) == VLC_BTREE_OK && len == 2000 && verify_payload(out, 10, 2000));
	CHECK(vlc_btree_find_var(t, 20, out, sizeof(out), &len) == VLC_BTREE_OK && len == 3000 && verify_payload(out, 20, 3000));
	CHECK(vlc_btree_find_var(t, 30, out, sizeof(out), &len) == VLC_BTREE_OK && len == 2000 && verify_payload(out, 30, 2000));

	CHECK(vlc_btree_cursor_open(t, &cur) == VLC_BTREE_OK);
	CHECK(vlc_btree_cursor_last(cur) == VLC_BTREE_OK);
	CHECK(vlc_btree_cursor_current_var(cur, &k, out, sizeof(out), &len) == VLC_BTREE_OK && k == 30);
	CHECK(vlc_btree_cursor_prev(cur) == VLC_BTREE_OK);
	CHECK(vlc_btree_cursor_current_var(cur, &k, out, sizeof(out), &len) == VLC_BTREE_OK && k == 20);
	CHECK(vlc_btree_cursor_prev(cur) == VLC_BTREE_OK);
	CHECK(vlc_btree_cursor_current_var(cur, &k, out, sizeof(out), &len) == VLC_BTREE_OK && k == 10);
	CHECK(vlc_btree_cursor_prev(cur) == VLC_BTREE_ERR_EOF);
	vlc_btree_cursor_close(cur);

	CHECK(vlc_btree_delete(t, 20) == VLC_BTREE_OK);
	CHECK(vlc_btree_delete(t, 10) == VLC_BTREE_OK);
	CHECK(vlc_btree_delete(t, 30) == VLC_BTREE_OK);
	CHECK(vlc_btree_get_stats(t, &st) == VLC_BTREE_OK && st.num_records == 0 && st.root_page == 0);
	vlc_btree_close(t);
	remove(db);
}

int main(void)
{
	vlc_btree_t *t = NULL;
	vlc_btree_cursor_t *cur = NULL;
	uint8_t buf[1024], out[1024];
	uint32_t len = 0;
	int64_t i, k = 0;
	int nodes = 0;
	vlc_btree_stats_t st;
	const char *db = "test_varlen_main.db";

	test_modes_and_three_way_split();

	remove(db);
	CHECK(vlc_btree_open(&t, db, 0) == VLC_BTREE_OK);

	for (i = 0; i < 250; i++)
	{
		int64_t key = ((i * 7919) % 250) * 10;
		uint32_t L = expected_len_for(key, 0);
		fill_payload(buf, expected_seed_for(key, 0), L);
		CHECK(vlc_btree_insert_var(t, key, buf, L) == VLC_BTREE_OK);
	}

	CHECK(vlc_btree_get_stats(t, &st) == VLC_BTREE_OK && st.num_records == 250 && st.num_pages > 10);
	scan_verify(t, 250, 0);
	CHECK(vlc_btree_inspect(t, inspect_cb, &nodes) == VLC_BTREE_OK && nodes > 5);

	CHECK(vlc_btree_cursor_open(t, &cur) == VLC_BTREE_OK);
	CHECK(vlc_btree_cursor_seek(cur, 1235) == VLC_BTREE_OK);
	CHECK(vlc_btree_cursor_current_var(cur, &k, out, sizeof(out), &len) == VLC_BTREE_OK && k == 1240);
	vlc_btree_cursor_close(cur);

	// Mixed shrink, grow (forcing compaction + split), and same-size updates
	for (i = 0; i < 250; i++)
	{
		int64_t key = i * 10;
		uint32_t L = expected_len_for(key, 1);
		fill_payload(buf, expected_seed_for(key, 1), L);
		CHECK(vlc_btree_update_var(t, key, buf, L) == VLC_BTREE_OK);
	}

	vlc_btree_close(t);
	CHECK(vlc_btree_open(&t, db, 0) == VLC_BTREE_OK);
	CHECK(vlc_btree_get_stats(t, &st) == VLC_BTREE_OK && st.num_records == 250);
	scan_verify(t, 250, 1);

	// Delete 230 records to exercise borrow, merge, and free-page tracking
	for (i = 0; i < 230; i++)
		CHECK(vlc_btree_delete(t, i * 10) == VLC_BTREE_OK);
	CHECK(vlc_btree_delete(t, 99999) == VLC_BTREE_ERR_NOT_FOUND);
	CHECK(vlc_btree_get_stats(t, &st) == VLC_BTREE_OK && st.num_records == 20 && st.free_pages > 0);

	// Re-insert 80 records to exercise free page reuse
	for (i = 0; i < 80; i++)
	{
		int64_t key = i * 10;
		uint32_t L = expected_len_for(key, 1);
		fill_payload(buf, expected_seed_for(key, 1), L);
		CHECK(vlc_btree_insert_var(t, key, buf, L) == VLC_BTREE_OK);
	}
	for (i = 0; i < 80; i++)
		CHECK(vlc_btree_delete(t, i * 10) == VLC_BTREE_OK);
	for (i = 230; i < 250; i++)
		CHECK(vlc_btree_delete(t, i * 10) == VLC_BTREE_OK);

	CHECK(vlc_btree_get_stats(t, &st) == VLC_BTREE_OK && st.num_records == 0 && st.root_page == 0);
	vlc_btree_close(t);
	remove(db);
	return 0;
}

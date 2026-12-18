// Fixed-length B+Tree test suite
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

typedef struct
{
	int64_t tag;
	char label[56];
} rec64_t;

static int inspect_cb(const vlc_btree_node_info_t *info, void *user_data)
{
	int *nodes = (int *)user_data;
	uint16_t i;
	(*nodes)++;
	for (i = 1; i < info->num_keys; i++)
		CHECK(info->keys[i] > info->keys[i - 1U]);
	return 0;
}

int main(void)
{
	vlc_btree_t *t = NULL;
	vlc_btree_cursor_t *cur = NULL;
	rec64_t rec;
	uint32_t len = 0;
	int64_t i, k = 0, prev;
	int count, nodes = 0;
	vlc_btree_stats_t st;
	vlc_btree_err_t e;
	const char *db = "test_fixedlen_main.db";

	remove(db);
	CHECK(vlc_btree_open(&t, db, sizeof(rec64_t)) == VLC_BTREE_OK);
	CHECK(vlc_btree_insert_var(t, 1, &rec, sizeof(rec)) == VLC_BTREE_ERR_MODE);
	CHECK(vlc_btree_update_var(t, 1, &rec, sizeof(rec)) == VLC_BTREE_ERR_MODE);
	CHECK(vlc_btree_find_var(t, 1, &rec, sizeof(rec), &len) == VLC_BTREE_ERR_MODE);

	for (i = 0; i < 1200; i++)
	{
		int64_t key = (i * 7919) % 1200;
		memset(&rec, 0, sizeof(rec));
		rec.tag = key * 3;
		snprintf(rec.label, sizeof(rec.label), "Item_%lld", (long long)key);
		CHECK(vlc_btree_insert(t, key, &rec) == VLC_BTREE_OK);
	}
	CHECK(vlc_btree_insert(t, 0, &rec) == VLC_BTREE_ERR_DUPLICATE);

	for (i = 0; i < 300; i++)
	{
		memset(&rec, 0, sizeof(rec));
		rec.tag = i * 5;
		snprintf(rec.label, sizeof(rec.label), "Upd_%lld", (long long)i);
		CHECK(vlc_btree_update(t, i, &rec) == VLC_BTREE_OK);
	}

	CHECK(vlc_btree_record_len(t, 500, &len) == VLC_BTREE_OK && len == sizeof(rec64_t));
	CHECK(vlc_btree_inspect(t, inspect_cb, &nodes) == VLC_BTREE_OK && nodes > 1);

	vlc_btree_close(t);
	CHECK(vlc_btree_open(&t, db, sizeof(rec64_t)) == VLC_BTREE_OK);
	CHECK(vlc_btree_get_stats(t, &st) == VLC_BTREE_OK && st.num_records == 1200);

	CHECK(vlc_btree_cursor_open(t, &cur) == VLC_BTREE_OK);
	count = 0;
	prev = -1;
	for (e = vlc_btree_cursor_first(cur); e == VLC_BTREE_OK; e = vlc_btree_cursor_next(cur))
	{
		CHECK(vlc_btree_cursor_current_var(cur, &k, &rec, sizeof(rec), &len) == VLC_BTREE_ERR_MODE);
		CHECK(vlc_btree_cursor_current(cur, &k, &rec) == VLC_BTREE_OK);
		CHECK(k > prev);
		CHECK(rec.tag == (k < 300 ? k * 5 : k * 3));
		prev = k;
		count++;
	}
	CHECK(e == VLC_BTREE_ERR_EOF && count == 1200);

	count = 0;
	prev = INT64_MAX;
	for (e = vlc_btree_cursor_last(cur); e == VLC_BTREE_OK; e = vlc_btree_cursor_prev(cur))
	{
		CHECK(vlc_btree_cursor_current(cur, &k, &rec) == VLC_BTREE_OK);
		CHECK(k < prev);
		prev = k;
		count++;
	}
	CHECK(e == VLC_BTREE_ERR_EOF && count == 1200);

	CHECK(vlc_btree_cursor_seek(cur, 777) == VLC_BTREE_OK);
	CHECK(vlc_btree_cursor_current(cur, &k, &rec) == VLC_BTREE_OK && k == 777);
	vlc_btree_cursor_close(cur);

	for (i = 0; i < 1150; i++)
		CHECK(vlc_btree_delete(t, i) == VLC_BTREE_OK);
	CHECK(vlc_btree_get_stats(t, &st) == VLC_BTREE_OK && st.num_records == 50);

	for (i = 1150; i < 1200; i++)
		CHECK(vlc_btree_delete(t, i) == VLC_BTREE_OK);
	CHECK(vlc_btree_get_stats(t, &st) == VLC_BTREE_OK && st.num_records == 0 && st.root_page == 0);

	vlc_btree_close(t);
	remove(db);
	return 0;
}

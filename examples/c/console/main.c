/*
Copyright (C) 2026 Vincenzo Lo Cicero

Author: Vincenzo Lo Cicero.
e-mail: vincenzolocicero68@gmail.com

This file is part of vlc_BPlusTree.

vlc_BPlusTree is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

vlc_BPlusTree is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty
MERCHANTABILITY or FITNESS FOR PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with vlc_BPlusTree. If not, see <http://www.gnu.org/licenses/>.
*/

#include <stdio.h>
#include <string.h>
#include "vlc_btree.h"

typedef struct
{
	char payload[64];
} record64_t;

static int print_node_cb(const vlc_btree_node_info_t *info, void *user_data)
{
	int *count = (int *)user_data;
	(*count)++;
	if (info->level == 0)
	{
		printf("  [Inspect] Radice pagina=%u, tipo=%s, chiavi=%u\n",
			   info->page_num, info->is_leaf ? "FOGLIA" : "INTERNO", info->num_keys);
	}
	return 0;
}

int main(void)
{
	vlc_btree_t *tree = NULL;
	vlc_btree_cursor_t *cur = NULL;
	record64_t rec;
	int64_t i, k, prev_k = -1, count = 0;
	int nodes_visited = 0;

	remove("test_step5.db");
	if (vlc_btree_open(&tree, "test_step5.db", sizeof(record64_t)) != VLC_BTREE_OK)
		return 1;

	for (i = 0; i < 1000; i++)
	{
		int64_t key = (i * 7919) % 1000;
		memset(&rec, 0, sizeof(rec));
		snprintf(rec.payload, sizeof(rec.payload), "Orig_%lld", (long long)key);
		vlc_btree_insert(tree, key, &rec);
	}

	/* Update chiave 500 */
	memset(&rec, 0, sizeof(rec));
	snprintf(rec.payload, sizeof(rec.payload), "Aggiornato_500");
	if (vlc_btree_update(tree, 500, &rec) != VLC_BTREE_OK)
		return 1;

	/* Scansione completa in ordine crescente */
	vlc_btree_cursor_open(tree, &cur);
	for (vlc_btree_err_t e = vlc_btree_cursor_first(cur); e == VLC_BTREE_OK; e = vlc_btree_cursor_next(cur))
	{
		vlc_btree_cursor_current(cur, &k, &rec);
		if (k <= prev_k)
			return 1;
		prev_k = k;
		count++;
	}
	printf("1) Scansione crescente: %lld record ordinati letti!\n", (long long)count);

	/* Range query [498 .. 502] */
	printf("2) Range query [498..502]:\n");
	for (vlc_btree_err_t e = vlc_btree_cursor_seek(cur, 498); e == VLC_BTREE_OK; e = vlc_btree_cursor_next(cur))
	{
		vlc_btree_cursor_current(cur, &k, &rec);
		if (k > 502)
			break;
		printf("   chiave=%lld -> %s\n", (long long)k, rec.payload);
	}

	/* Scansione inversa dalla fine */
	count = 0;
	for (vlc_btree_err_t e = vlc_btree_cursor_last(cur); e == VLC_BTREE_OK; e = vlc_btree_cursor_prev(cur))
	{
		count++;
	}
	printf("3) Scansione decrescente: %lld record letti!\n", (long long)count);
	vlc_btree_cursor_close(cur);

	vlc_btree_inspect(tree, print_node_cb, &nodes_visited);
	vlc_btree_stats_t st;
	vlc_btree_get_stats(tree, &st);
	printf("4) Inspect: %d nodi | Cache Hits: %llu, Cache Misses: %llu\n", nodes_visited, (unsigned long long)st.cache_hits, (unsigned long long)st.cache_misses);

	vlc_btree_close(tree);
	remove("test_step5.db");
	return 0;
}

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

#ifndef VLC_BTREE_H
#define VLC_BTREE_H

#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#ifdef VLC_BTREE_BUILD
#define VLC_BTREE_API __declspec(dllexport)
#else
#define VLC_BTREE_API __declspec(dllimport)
#endif
#else
#define VLC_BTREE_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C"
{
#endif

#define VLC_BTREE_PAGE_SIZE 4096U

	typedef enum
	{
		VLC_BTREE_OK = 0,
		VLC_BTREE_ERR_PARAM = -1,
		VLC_BTREE_ERR_NOMEM = -2,
		VLC_BTREE_ERR_IO = -3,
		VLC_BTREE_ERR_FORMAT = -4,
		VLC_BTREE_ERR_NOT_FOUND = -5,
		VLC_BTREE_ERR_DUPLICATE = -6,
		VLC_BTREE_ERR_EOF = -7,
		VLC_BTREE_ERR_TOO_SMALL = -8,
		VLC_BTREE_ERR_MODE = -9,
		VLC_BTREE_ERR_TOO_BIG = -10
	} vlc_btree_err_t;

	typedef struct vlc_btree vlc_btree_t;
	typedef struct vlc_btree_cursor vlc_btree_cursor_t;

	typedef struct
	{
		uint32_t page_size;
		uint32_t root_page;
		uint32_t num_pages;
		uint32_t free_pages;
		uint32_t record_size;
		uint64_t num_records;
		uint64_t cache_hits;
		uint64_t cache_misses;
	} vlc_btree_stats_t;

	typedef struct
	{
		uint32_t page_num;
		uint32_t parent_page;
		uint32_t level;
		int is_leaf;
		uint16_t num_keys;
		const int64_t *keys;
		uint32_t next_leaf;
		uint32_t prev_leaf;
	} vlc_btree_node_info_t;

	typedef int (*vlc_btree_inspect_cb)(const vlc_btree_node_info_t *info, void *user_data);

	VLC_BTREE_API const char *vlc_btree_GetVersion(void);

	VLC_BTREE_API vlc_btree_err_t vlc_btree_open(vlc_btree_t **out_tree, const char *path, uint32_t record_size);
	VLC_BTREE_API void vlc_btree_close(vlc_btree_t *tree);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_get_stats(vlc_btree_t *tree, vlc_btree_stats_t *out_stats);

	VLC_BTREE_API vlc_btree_err_t vlc_btree_insert(vlc_btree_t *tree, int64_t key, const void *record);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_update(vlc_btree_t *tree, int64_t key, const void *record);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_find(vlc_btree_t *tree, int64_t key, void *out_record);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_delete(vlc_btree_t *tree, int64_t key);

	VLC_BTREE_API vlc_btree_err_t vlc_btree_cursor_open(vlc_btree_t *tree, vlc_btree_cursor_t **out_cursor);
	VLC_BTREE_API void vlc_btree_cursor_close(vlc_btree_cursor_t *cursor);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_cursor_first(vlc_btree_cursor_t *cursor);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_cursor_last(vlc_btree_cursor_t *cursor);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_cursor_seek(vlc_btree_cursor_t *cursor, int64_t key);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_cursor_next(vlc_btree_cursor_t *cursor);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_cursor_prev(vlc_btree_cursor_t *cursor);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_cursor_current(vlc_btree_cursor_t *cursor, int64_t *out_key, void *out_record);

	VLC_BTREE_API vlc_btree_err_t vlc_btree_insert_var(vlc_btree_t *tree, int64_t key, const void *record, uint32_t len);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_find_var(vlc_btree_t *tree, int64_t key, void *out_record, uint32_t cap, uint32_t *out_len);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_record_len(vlc_btree_t *tree, int64_t key, uint32_t *out_len);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_update_var(vlc_btree_t *tree, int64_t key, const void *record, uint32_t len);
	VLC_BTREE_API vlc_btree_err_t vlc_btree_cursor_current_var(vlc_btree_cursor_t *cursor, int64_t *out_key, void *out_record, uint32_t cap, uint32_t *out_len);

	VLC_BTREE_API vlc_btree_err_t vlc_btree_inspect(vlc_btree_t *tree, vlc_btree_inspect_cb cb, void *user_data);

#ifdef __cplusplus
}
#endif

#endif // VLC_BTREE_H

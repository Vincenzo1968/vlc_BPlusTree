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

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "vlc_btree.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef CRITICAL_SECTION vlc_mutex_t;
#else
#include <pthread.h>
typedef pthread_mutex_t vlc_mutex_t;
#endif

#ifndef PACKAGE_VERSION
#define PACKAGE_VERSION "0.1.0"
#endif

#define VLC_BTREE_MAGIC "VLCBTR01"
#define VLC_BTREE_MAGIC_LEN 8U
#define VLC_BTREE_MAGIC_VAR "VLCBTR02"
#define VLC_BTREE_MAX_RECORD_SIZE (VLC_BTREE_PAGE_SIZE - 64U)

#define NODE_TYPE_FREE 0U
#define NODE_TYPE_INTERNAL 1U
#define NODE_TYPE_LEAF 2U
#define NODE_HEADER_SIZE 16U
#define KEY_SIZE 8U
#define PAGE_PTR_SIZE 4U
#define INTERNAL_CELL_SIZE (KEY_SIZE + PAGE_PTR_SIZE)
#define LEAF_VAR_DIR_BASE 20U
#define LEAF_VAR_SLOT_SIZE 12U
#define LEAF_VAR_USABLE (VLC_BTREE_PAGE_SIZE - LEAF_VAR_DIR_BASE)
#define VLC_BTREE_VAR_MAX_RECORD (LEAF_VAR_USABLE - LEAF_VAR_SLOT_SIZE)
#define LEAF_VAR_MIN_USED (LEAF_VAR_USABLE / 2U)

#define VLC_BTREE_CACHE_CAPACITY 64U

typedef struct
{
	int valid;
	int dirty;
	uint32_t page_num;
	uint64_t last_used;
	uint8_t data[VLC_BTREE_PAGE_SIZE];
} vlc_cache_entry_t;

struct vlc_btree
{
	FILE *fp;
	vlc_mutex_t lock;
	uint32_t page_size;
	uint32_t root_page;
	uint32_t num_pages;
	uint32_t free_page_head;
	uint32_t free_page_count;
	uint32_t record_size;
	uint64_t num_records;
	vlc_cache_entry_t cache[VLC_BTREE_CACHE_CAPACITY];
	uint64_t cache_clock;
	uint64_t cache_hits;
	uint64_t cache_misses;
};

struct vlc_btree_cursor
{
	vlc_btree_t *tree;
	uint32_t curr_page;
	uint16_t curr_index;
	int valid;
	uint8_t page_buf[VLC_BTREE_PAGE_SIZE];
};

typedef struct
{
	int64_t key;
	uint16_t len;
	const uint8_t *payload;
} var_cell_t;

static uint32_t leaf_get_prev(const uint8_t *page);
static vlc_btree_err_t tree_inspect_node(vlc_btree_t *tree, uint32_t page_num, uint32_t level, vlc_btree_inspect_cb cb, void *user_data);

static int mutex_init(vlc_mutex_t *mtx);
static void mutex_destroy(vlc_mutex_t *mtx);
static void mutex_lock(vlc_mutex_t *mtx);
static void mutex_unlock(vlc_mutex_t *mtx);
static void write_u16_le(uint8_t *buf, uint16_t val);
static uint16_t read_u16_le(const uint8_t *buf);
static void write_u32_le(uint8_t *buf, uint32_t val);
static uint32_t read_u32_le(const uint8_t *buf);
static void write_u64_le(uint8_t *buf, uint64_t val);
static uint64_t read_u64_le(const uint8_t *buf);
static void write_i64_le(uint8_t *buf, int64_t val);
static int64_t read_i64_le(const uint8_t *buf);
static vlc_btree_err_t pager_write_page(vlc_btree_t *tree, uint32_t page_num, const uint8_t *buf);
static vlc_btree_err_t pager_read_page(vlc_btree_t *tree, uint32_t page_num, uint8_t *buf);
static vlc_btree_err_t pager_write_header(vlc_btree_t *tree);
static vlc_btree_err_t pager_read_header(vlc_btree_t *tree);
static vlc_btree_err_t pager_alloc_page(vlc_btree_t *tree, uint32_t *out_page_num);
static vlc_btree_err_t pager_free_page(vlc_btree_t *tree, uint32_t page_num);

static uint16_t node_get_num_keys(const uint8_t *page);
static void node_set_num_keys(uint8_t *page, uint16_t num_keys);
static uint32_t node_get_parent(const uint8_t *page);
static void node_set_parent(uint8_t *page, uint32_t parent_page);
static void node_set_is_root(uint8_t *page, uint8_t is_root);
static uint16_t leaf_max_keys(uint32_t record_size);
static uint16_t leaf_min_keys(uint32_t record_size);
static void leaf_init(uint8_t *page, uint8_t is_root, uint32_t parent_page);
static uint32_t leaf_get_next(const uint8_t *page);
static void leaf_set_next(uint8_t *page, uint32_t next_page);
static void leaf_set_prev(uint8_t *page, uint32_t prev_page);
static int64_t leaf_get_key(const uint8_t *page, uint32_t record_size, uint16_t index);
static uint8_t *leaf_cell_ptr(uint8_t *page, uint32_t record_size, uint16_t index);
static const uint8_t *leaf_cell_cptr(const uint8_t *page, uint32_t record_size, uint16_t index);
static uint16_t leaf_lower_bound(const uint8_t *page, uint32_t record_size, int64_t key);
static void leaf_insert_cell(uint8_t *page, uint32_t record_size, uint16_t pos, int64_t key, const void *record);
static void leaf_remove_cell(uint8_t *page, uint32_t record_size, uint16_t pos);
static uint16_t internal_max_keys(void);
static uint16_t internal_min_keys(void);
static void internal_init(uint8_t *page, uint8_t is_root, uint32_t parent_page);
static uint32_t internal_get_child(const uint8_t *page, uint16_t index);
static void internal_set_child(uint8_t *page, uint16_t index, uint32_t child_page);
static int64_t internal_get_key(const uint8_t *page, uint16_t index);
static void internal_set_key(uint8_t *page, uint16_t index, int64_t key);
static uint16_t internal_find_child_index(const uint8_t *page, int64_t key);
static uint16_t internal_index_of_child(const uint8_t *page, uint32_t child_page);
static void internal_insert_cell(uint8_t *page, uint16_t pos, int64_t key, uint32_t right_child);
static void internal_remove_cell(uint8_t *page, uint16_t key_pos);
static vlc_btree_err_t tree_find_leaf(vlc_btree_t *tree, int64_t key, uint32_t *out_leaf_page, uint8_t *out_leaf_buf);
static vlc_btree_err_t tree_update_child_parent(vlc_btree_t *tree, uint32_t child_page, uint32_t new_parent);
static vlc_btree_err_t tree_insert_in_parent(vlc_btree_t *tree, uint32_t left_page, int64_t key, uint32_t right_page);
static vlc_btree_err_t tree_rebalance_leaf(vlc_btree_t *tree, uint32_t leaf_page, uint8_t *leaf_buf);
static vlc_btree_err_t tree_delete_from_parent(vlc_btree_t *tree, uint32_t parent_page, uint16_t key_pos);
static vlc_btree_err_t tree_rebalance_internal(vlc_btree_t *tree, uint32_t node_page, uint8_t *node_buf);

static uint16_t leaf_var_payload_used(const uint8_t *page);
static void leaf_var_set_payload_used(uint8_t *page, uint16_t v);
static uint16_t leaf_var_frag(const uint8_t *page);
static void leaf_var_set_frag(uint8_t *page, uint16_t v);
static const uint8_t *leaf_var_slot_c(const uint8_t *page, uint16_t i);
static uint8_t *leaf_var_slot(uint8_t *page, uint16_t i);
static int64_t leaf_var_get_key(const uint8_t *page, uint16_t i);
static uint16_t leaf_var_get_off(const uint8_t *page, uint16_t i);
static uint16_t leaf_var_get_len(const uint8_t *page, uint16_t i);
static void leaf_var_set_slot(uint8_t *page, uint16_t i, int64_t key, uint16_t off, uint16_t len);
static uint16_t leaf_var_used_bytes(const uint8_t *page);
static uint16_t leaf_var_total_free(const uint8_t *page);
static uint16_t leaf_var_contig_free(const uint8_t *page);
static uint16_t leaf_var_low_water(const uint8_t *page);
static uint16_t leaf_var_lower_bound(const uint8_t *page, int64_t key);
static void leaf_var_compact(uint8_t *page);
static void leaf_var_remove_cell(uint8_t *page, uint16_t pos);
static vlc_btree_err_t leaf_var_split_and_insert(vlc_btree_t *tree, uint32_t leaf_page, uint8_t *leaf_buf, uint16_t pos, int64_t key, const void *record, uint16_t len, int is_replace);
static void leaf_var_place(uint8_t *page, uint16_t pos, int64_t key, const void *rec, uint16_t len);

static int mutex_init(vlc_mutex_t *mtx)
{
#ifdef _WIN32
	InitializeCriticalSection(mtx);
	return 0;
#else
	return pthread_mutex_init(mtx, NULL);
#endif
}

static void mutex_destroy(vlc_mutex_t *mtx)
{
#ifdef _WIN32
	DeleteCriticalSection(mtx);
#else
	pthread_mutex_destroy(mtx);
#endif
}

static void mutex_lock(vlc_mutex_t *mtx)
{
#ifdef _WIN32
	EnterCriticalSection(mtx);
#else
	pthread_mutex_lock(mtx);
#endif
}

static void mutex_unlock(vlc_mutex_t *mtx)
{
#ifdef _WIN32
	LeaveCriticalSection(mtx);
#else
	pthread_mutex_unlock(mtx);
#endif
}

static void write_u16_le(uint8_t *buf, uint16_t val)
{
	buf[0] = (uint8_t)(val & 0xFFU);
	buf[1] = (uint8_t)((val >> 8) & 0xFFU);
}

static uint16_t read_u16_le(const uint8_t *buf)
{
	return (uint16_t)(((uint16_t)buf[0]) | ((uint16_t)buf[1] << 8));
}

static void write_u32_le(uint8_t *buf, uint32_t val)
{
	int i;
	for (i = 0; i < 4; i++)
		buf[i] = (uint8_t)((val >> (i * 8)) & 0xFFU);
}

static uint32_t read_u32_le(const uint8_t *buf)
{
	uint32_t v = 0;
	int i;
	for (i = 0; i < 4; i++)
		v |= ((uint32_t)buf[i] << (i * 8));
	return v;
}

static void write_u64_le(uint8_t *buf, uint64_t val)
{
	int i;
	for (i = 0; i < 8; i++)
		buf[i] = (uint8_t)((val >> (i * 8)) & 0xFFULL);
}

static uint64_t read_u64_le(const uint8_t *buf)
{
	uint64_t v = 0;
	int i;
	for (i = 0; i < 8; i++)
		v |= ((uint64_t)buf[i] << (i * 8));
	return v;
}

static void write_i64_le(uint8_t *buf, int64_t val)
{
	write_u64_le(buf, (uint64_t)val);
}

static int64_t read_i64_le(const uint8_t *buf)
{
	return (int64_t)read_u64_le(buf);
}

static vlc_btree_err_t disk_write_raw(vlc_btree_t *tree, uint32_t page_num, const uint8_t *buf)
{
	long offset = (long)page_num * (long)VLC_BTREE_PAGE_SIZE;
	if (fseek(tree->fp, offset, SEEK_SET) != 0)
		return VLC_BTREE_ERR_IO;
	if (fwrite(buf, 1, VLC_BTREE_PAGE_SIZE, tree->fp) != VLC_BTREE_PAGE_SIZE)
		return VLC_BTREE_ERR_IO;
	return VLC_BTREE_OK;
}

static vlc_btree_err_t disk_read_raw(vlc_btree_t *tree, uint32_t page_num, uint8_t *buf)
{
	long offset = (long)page_num * (long)VLC_BTREE_PAGE_SIZE;
	if (fseek(tree->fp, offset, SEEK_SET) != 0)
		return VLC_BTREE_ERR_IO;
	if (fread(buf, 1, VLC_BTREE_PAGE_SIZE, tree->fp) != VLC_BTREE_PAGE_SIZE)
		return VLC_BTREE_ERR_IO;
	return VLC_BTREE_OK;
}

static vlc_btree_err_t cache_acquire_slot(vlc_btree_t *tree, uint32_t page_num, uint32_t *out_slot)
{
	uint32_t i, lru_slot = 0;
	uint64_t min_used = UINT64_MAX;
	for (i = 0; i < VLC_BTREE_CACHE_CAPACITY; i++)
		if (tree->cache[i].valid && tree->cache[i].page_num == page_num)
		{
			*out_slot = i;
			return VLC_BTREE_OK;
		}
	for (i = 0; i < VLC_BTREE_CACHE_CAPACITY; i++)
	{
		if (!tree->cache[i].valid)
		{
			*out_slot = i;
			return VLC_BTREE_OK;
		}
		if (tree->cache[i].last_used < min_used)
		{
			min_used = tree->cache[i].last_used;
			lru_slot = i;
		}
	}
	if (tree->cache[lru_slot].valid && tree->cache[lru_slot].dirty)
	{
		vlc_btree_err_t err = disk_write_raw(tree, tree->cache[lru_slot].page_num, tree->cache[lru_slot].data);
		if (err != VLC_BTREE_OK)
			return err;
		tree->cache[lru_slot].dirty = 0;
	}
	tree->cache[lru_slot].valid = 0;
	*out_slot = lru_slot;
	return VLC_BTREE_OK;
}

static vlc_btree_err_t pager_flush_cache(vlc_btree_t *tree)
{
	uint32_t i;
	for (i = 0; i < VLC_BTREE_CACHE_CAPACITY; i++)
	{
		if (tree->cache[i].valid && tree->cache[i].dirty)
		{
			vlc_btree_err_t err = disk_write_raw(tree, tree->cache[i].page_num, tree->cache[i].data);
			if (err != VLC_BTREE_OK)
				return err;
			tree->cache[i].dirty = 0;
		}
	}
	return fflush(tree->fp) == 0 ? VLC_BTREE_OK : VLC_BTREE_ERR_IO;
}

static vlc_btree_err_t pager_write_page(vlc_btree_t *tree, uint32_t page_num, const uint8_t *buf)
{
	uint32_t slot = 0;
	vlc_btree_err_t err;
	if (page_num == 0)
	{
		if ((err = disk_write_raw(tree, 0, buf)) != VLC_BTREE_OK)
			return err;
		return fflush(tree->fp) == 0 ? VLC_BTREE_OK : VLC_BTREE_ERR_IO;
	}
	if ((err = cache_acquire_slot(tree, page_num, &slot)) != VLC_BTREE_OK)
		return err;
	tree->cache[slot].valid = 1;
	tree->cache[slot].dirty = 1;
	tree->cache[slot].page_num = page_num;
	tree->cache[slot].last_used = ++tree->cache_clock;
	memcpy(tree->cache[slot].data, buf, VLC_BTREE_PAGE_SIZE);
	return VLC_BTREE_OK;
}

static vlc_btree_err_t pager_read_page(vlc_btree_t *tree, uint32_t page_num, uint8_t *buf)
{
	uint32_t i, slot = 0;
	vlc_btree_err_t err;
	if (page_num == 0)
		return disk_read_raw(tree, 0, buf);
	for (i = 0; i < VLC_BTREE_CACHE_CAPACITY; i++)
	{
		if (tree->cache[i].valid && tree->cache[i].page_num == page_num)
		{
			tree->cache[i].last_used = ++tree->cache_clock;
			tree->cache_hits++;
			memcpy(buf, tree->cache[i].data, VLC_BTREE_PAGE_SIZE);
			return VLC_BTREE_OK;
		}
	}
	tree->cache_misses++;
	if ((err = disk_read_raw(tree, page_num, buf)) != VLC_BTREE_OK)
		return err;
	if (cache_acquire_slot(tree, page_num, &slot) == VLC_BTREE_OK)
	{
		tree->cache[slot].valid = 1;
		tree->cache[slot].dirty = 0;
		tree->cache[slot].page_num = page_num;
		tree->cache[slot].last_used = ++tree->cache_clock;
		memcpy(tree->cache[slot].data, buf, VLC_BTREE_PAGE_SIZE);
	}
	return VLC_BTREE_OK;
}

static vlc_btree_err_t pager_write_header(vlc_btree_t *tree)
{
	uint8_t page[VLC_BTREE_PAGE_SIZE];
	memset(page, 0, sizeof(page));
	memcpy(page, tree->record_size == 0 ? VLC_BTREE_MAGIC_VAR : VLC_BTREE_MAGIC, VLC_BTREE_MAGIC_LEN);
	write_u32_le(page + 8, tree->page_size);
	write_u32_le(page + 12, tree->root_page);
	write_u32_le(page + 16, tree->num_pages);
	write_u32_le(page + 20, tree->record_size);
	write_u64_le(page + 24, tree->num_records);
	write_u32_le(page + 32, tree->free_page_head);
	write_u32_le(page + 36, tree->free_page_count);
	return pager_write_page(tree, 0, page);
}

static vlc_btree_err_t pager_read_header(vlc_btree_t *tree)
{
	uint8_t page[VLC_BTREE_PAGE_SIZE];
	vlc_btree_err_t err = pager_read_page(tree, 0, page);
	int var_mode;
	if (err != VLC_BTREE_OK)
		return err;
	if (memcmp(page, VLC_BTREE_MAGIC, VLC_BTREE_MAGIC_LEN) == 0)
		var_mode = 0;
	else if (memcmp(page, VLC_BTREE_MAGIC_VAR, VLC_BTREE_MAGIC_LEN) == 0)
		var_mode = 1;
	else
		return VLC_BTREE_ERR_FORMAT;
	tree->page_size = read_u32_le(page + 8);
	if (tree->page_size != VLC_BTREE_PAGE_SIZE)
		return VLC_BTREE_ERR_FORMAT;
	tree->root_page = read_u32_le(page + 12);
	tree->num_pages = read_u32_le(page + 16);
	tree->record_size = read_u32_le(page + 20);
	tree->num_records = read_u64_le(page + 24);
	tree->free_page_head = read_u32_le(page + 32);
	tree->free_page_count = read_u32_le(page + 36);
	if (var_mode)
	{
		if (tree->record_size != 0)
			return VLC_BTREE_ERR_FORMAT;
	}
	else if (tree->record_size == 0 || tree->record_size > VLC_BTREE_MAX_RECORD_SIZE)
		return VLC_BTREE_ERR_FORMAT;
	return VLC_BTREE_OK;
}

static vlc_btree_err_t pager_alloc_page(vlc_btree_t *tree, uint32_t *out_page_num)
{
	uint8_t buf[VLC_BTREE_PAGE_SIZE];
	vlc_btree_err_t err;
	if (tree->free_page_head != 0)
	{
		uint32_t reused = tree->free_page_head;
		if ((err = pager_read_page(tree, reused, buf)) != VLC_BTREE_OK)
			return err;
		tree->free_page_head = read_u32_le(buf + 4);
		if (tree->free_page_count > 0)
			tree->free_page_count--;
		memset(buf, 0, sizeof(buf));
		if ((err = pager_write_page(tree, reused, buf)) != VLC_BTREE_OK)
			return err;
		*out_page_num = reused;
		return VLC_BTREE_OK;
	}
	memset(buf, 0, sizeof(buf));
	if ((err = pager_write_page(tree, tree->num_pages, buf)) != VLC_BTREE_OK)
		return err;
	*out_page_num = tree->num_pages++;
	return VLC_BTREE_OK;
}

static vlc_btree_err_t pager_free_page(vlc_btree_t *tree, uint32_t page_num)
{
	uint8_t buf[VLC_BTREE_PAGE_SIZE];
	vlc_btree_err_t err;
	memset(buf, 0, sizeof(buf));
	buf[0] = (uint8_t)NODE_TYPE_FREE;
	write_u32_le(buf + 4, tree->free_page_head);
	if ((err = pager_write_page(tree, page_num, buf)) != VLC_BTREE_OK)
		return err;
	tree->free_page_head = page_num;
	tree->free_page_count++;
	return VLC_BTREE_OK;
}

static uint16_t node_get_num_keys(const uint8_t *page)
{
	return read_u16_le(page + 2);
}

static void node_set_num_keys(uint8_t *page, uint16_t num_keys)
{
	write_u16_le(page + 2, num_keys);
}

static uint32_t node_get_parent(const uint8_t *page)
{
	return read_u32_le(page + 4);
}

static void node_set_parent(uint8_t *page, uint32_t parent_page)
{
	write_u32_le(page + 4, parent_page);
}

static void node_set_is_root(uint8_t *page, uint8_t is_root)
{
	page[1] = is_root;
}

static uint16_t leaf_max_keys(uint32_t record_size)
{
	return (uint16_t)((VLC_BTREE_PAGE_SIZE - NODE_HEADER_SIZE) / (KEY_SIZE + record_size));
}

static uint16_t leaf_min_keys(uint32_t record_size)
{
	return (uint16_t)(leaf_max_keys(record_size) / 2U);
}

static void leaf_init(uint8_t *page, uint8_t is_root, uint32_t parent_page)
{
	memset(page, 0, VLC_BTREE_PAGE_SIZE);
	page[0] = (uint8_t)NODE_TYPE_LEAF;
	page[1] = is_root;
	write_u32_le(page + 4, parent_page);
}

static uint32_t leaf_get_next(const uint8_t *page)
{
	return read_u32_le(page + 8);
}

static void leaf_set_next(uint8_t *page, uint32_t next_page)
{
	write_u32_le(page + 8, next_page);
}

static uint32_t leaf_get_prev(const uint8_t *page)
{
	return read_u32_le(page + 12);
}

static void leaf_set_prev(uint8_t *page, uint32_t prev_page)
{
	write_u32_le(page + 12, prev_page);
}

static uint8_t *leaf_cell_ptr(uint8_t *page, uint32_t record_size, uint16_t index)
{
	return page + NODE_HEADER_SIZE + ((size_t)index * ((size_t)KEY_SIZE + (size_t)record_size));
}

static const uint8_t *leaf_cell_cptr(const uint8_t *page, uint32_t record_size, uint16_t index)
{
	return page + NODE_HEADER_SIZE + ((size_t)index * ((size_t)KEY_SIZE + (size_t)record_size));
}

static int64_t leaf_get_key(const uint8_t *page, uint32_t record_size, uint16_t index)
{
	return read_i64_le(leaf_cell_cptr(page, record_size, index));
}

static uint16_t leaf_lower_bound(const uint8_t *page, uint32_t record_size, int64_t key)
{
	uint16_t low = 0, high = node_get_num_keys(page);
	while (low < high)
	{
		uint16_t mid = (uint16_t)(low + ((high - low) / 2U));
		if (leaf_get_key(page, record_size, mid) < key)
			low = (uint16_t)(mid + 1U);
		else
			high = mid;
	}
	return low;
}

static void leaf_insert_cell(uint8_t *page, uint32_t record_size, uint16_t pos, int64_t key, const void *record)
{
	uint16_t num_keys = node_get_num_keys(page);
	size_t cell_size = (size_t)KEY_SIZE + (size_t)record_size;
	if (pos < num_keys)
	{
		memmove(leaf_cell_ptr(page, record_size, (uint16_t)(pos + 1U)),
				leaf_cell_ptr(page, record_size, pos),
				(size_t)(num_keys - pos) * cell_size);
	}
	write_i64_le(leaf_cell_ptr(page, record_size, pos), key);
	memcpy(leaf_cell_ptr(page, record_size, pos) + KEY_SIZE, record, record_size);
	node_set_num_keys(page, (uint16_t)(num_keys + 1U));
}

static void leaf_remove_cell(uint8_t *page, uint32_t record_size, uint16_t pos)
{
	uint16_t num_keys = node_get_num_keys(page);
	size_t cell_size = (size_t)KEY_SIZE + (size_t)record_size;
	if ((uint16_t)(pos + 1U) < num_keys)
	{
		memmove(leaf_cell_ptr(page, record_size, pos),
				leaf_cell_ptr(page, record_size, (uint16_t)(pos + 1U)),
				(size_t)(num_keys - pos - 1U) * cell_size);
	}
	memset(leaf_cell_ptr(page, record_size, (uint16_t)(num_keys - 1U)), 0, cell_size);
	node_set_num_keys(page, (uint16_t)(num_keys - 1U));
}

static uint16_t internal_max_keys(void)
{
	return (uint16_t)((VLC_BTREE_PAGE_SIZE - NODE_HEADER_SIZE - PAGE_PTR_SIZE) / INTERNAL_CELL_SIZE);
}

static uint16_t internal_min_keys(void)
{
	return (uint16_t)(internal_max_keys() / 2U);
}

static void internal_init(uint8_t *page, uint8_t is_root, uint32_t parent_page)
{
	memset(page, 0, VLC_BTREE_PAGE_SIZE);
	page[0] = (uint8_t)NODE_TYPE_INTERNAL;
	page[1] = is_root;
	write_u32_le(page + 4, parent_page);
}

static uint32_t internal_get_child(const uint8_t *page, uint16_t index)
{
	if (index == 0)
		return read_u32_le(page + NODE_HEADER_SIZE);
	return read_u32_le(page + NODE_HEADER_SIZE + PAGE_PTR_SIZE + ((size_t)(index - 1U) * INTERNAL_CELL_SIZE) + KEY_SIZE);
}

static void internal_set_child(uint8_t *page, uint16_t index, uint32_t child_page)
{
	if (index == 0)
		write_u32_le(page + NODE_HEADER_SIZE, child_page);
	else
		write_u32_le(page + NODE_HEADER_SIZE + PAGE_PTR_SIZE + ((size_t)(index - 1U) * INTERNAL_CELL_SIZE) + KEY_SIZE, child_page);
}

static int64_t internal_get_key(const uint8_t *page, uint16_t index)
{
	return read_i64_le(page + NODE_HEADER_SIZE + PAGE_PTR_SIZE + ((size_t)index * INTERNAL_CELL_SIZE));
}

static void internal_set_key(uint8_t *page, uint16_t index, int64_t key)
{
	write_i64_le(page + NODE_HEADER_SIZE + PAGE_PTR_SIZE + ((size_t)index * INTERNAL_CELL_SIZE), key);
}

static uint16_t internal_find_child_index(const uint8_t *page, int64_t key)
{
	uint16_t low = 0, high = node_get_num_keys(page);
	while (low < high)
	{
		uint16_t mid = (uint16_t)(low + ((high - low) / 2U));
		if (internal_get_key(page, mid) <= key)
			low = (uint16_t)(mid + 1U);
		else
			high = mid;
	}
	return low;
}

static uint16_t internal_index_of_child(const uint8_t *page, uint32_t child_page)
{
	uint16_t num_keys = node_get_num_keys(page), i;
	for (i = 0; i <= num_keys; i++)
	{
		if (internal_get_child(page, i) == child_page)
			return i;
	}
	return UINT16_MAX;
}

static void internal_insert_cell(uint8_t *page, uint16_t pos, int64_t key, uint32_t right_child)
{
	uint16_t num_keys = node_get_num_keys(page);
	uint8_t *base = page + NODE_HEADER_SIZE + PAGE_PTR_SIZE;
	if (pos < num_keys)
	{
		memmove(base + ((size_t)(pos + 1U) * INTERNAL_CELL_SIZE),
				base + ((size_t)pos * INTERNAL_CELL_SIZE),
				(size_t)(num_keys - pos) * INTERNAL_CELL_SIZE);
	}
	internal_set_key(page, pos, key);
	internal_set_child(page, (uint16_t)(pos + 1U), right_child);
	node_set_num_keys(page, (uint16_t)(num_keys + 1U));
}

static void internal_remove_cell(uint8_t *page, uint16_t key_pos)
{
	uint16_t num_keys = node_get_num_keys(page);
	uint8_t *base = page + NODE_HEADER_SIZE + PAGE_PTR_SIZE;
	if ((uint16_t)(key_pos + 1U) < num_keys)
	{
		memmove(base + ((size_t)key_pos * INTERNAL_CELL_SIZE),
				base + ((size_t)(key_pos + 1U) * INTERNAL_CELL_SIZE),
				(size_t)(num_keys - key_pos - 1U) * INTERNAL_CELL_SIZE);
	}
	memset(base + ((size_t)(num_keys - 1U) * INTERNAL_CELL_SIZE), 0, INTERNAL_CELL_SIZE);
	node_set_num_keys(page, (uint16_t)(num_keys - 1U));
}

static vlc_btree_err_t tree_find_leaf(vlc_btree_t *tree, int64_t key, uint32_t *out_leaf_page, uint8_t *out_leaf_buf)
{
	uint32_t curr = tree->root_page;
	vlc_btree_err_t err;
	while (curr != 0)
	{
		err = pager_read_page(tree, curr, out_leaf_buf);
		if (err != VLC_BTREE_OK)
			return err;
		if (out_leaf_buf[0] == NODE_TYPE_LEAF)
		{
			*out_leaf_page = curr;
			return VLC_BTREE_OK;
		}
		if (out_leaf_buf[0] != NODE_TYPE_INTERNAL)
			return VLC_BTREE_ERR_FORMAT;
		curr = internal_get_child(out_leaf_buf, internal_find_child_index(out_leaf_buf, key));
	}
	return VLC_BTREE_ERR_FORMAT;
}

static vlc_btree_err_t tree_update_child_parent(vlc_btree_t *tree, uint32_t child_page, uint32_t new_parent)
{
	uint8_t child_buf[VLC_BTREE_PAGE_SIZE];
	vlc_btree_err_t err = pager_read_page(tree, child_page, child_buf);
	if (err != VLC_BTREE_OK)
		return err;
	node_set_parent(child_buf, new_parent);
	return pager_write_page(tree, child_page, child_buf);
}

static vlc_btree_err_t tree_insert_in_parent(vlc_btree_t *tree, uint32_t left_page, int64_t key, uint32_t right_page)
{
	uint8_t left_buf[VLC_BTREE_PAGE_SIZE], right_buf[VLC_BTREE_PAGE_SIZE], parent_buf[VLC_BTREE_PAGE_SIZE];
	uint32_t parent_page;
	vlc_btree_err_t err = pager_read_page(tree, left_page, left_buf);
	if (err != VLC_BTREE_OK)
		return err;
	parent_page = node_get_parent(left_buf);
	if (parent_page == 0)
	{
		uint32_t new_root = 0;
		err = pager_alloc_page(tree, &new_root);
		if (err != VLC_BTREE_OK)
			return err;
		internal_init(parent_buf, 1, 0);
		internal_set_child(parent_buf, 0, left_page);
		internal_set_key(parent_buf, 0, key);
		internal_set_child(parent_buf, 1, right_page);
		node_set_num_keys(parent_buf, 1);
		node_set_is_root(left_buf, 0);
		node_set_parent(left_buf, new_root);
		err = pager_write_page(tree, left_page, left_buf);
		if (err != VLC_BTREE_OK)
			return err;
		err = pager_read_page(tree, right_page, right_buf);
		if (err != VLC_BTREE_OK)
			return err;
		node_set_is_root(right_buf, 0);
		node_set_parent(right_buf, new_root);
		err = pager_write_page(tree, right_page, right_buf);
		if (err != VLC_BTREE_OK)
			return err;
		tree->root_page = new_root;
		return pager_write_page(tree, new_root, parent_buf);
	}
	err = pager_read_page(tree, parent_page, parent_buf);
	if (err != VLC_BTREE_OK)
		return err;
	if (node_get_num_keys(parent_buf) < internal_max_keys())
	{
		uint16_t pos = internal_find_child_index(parent_buf, key);
		internal_insert_cell(parent_buf, pos, key, right_page);
		return pager_write_page(tree, parent_page, parent_buf);
	}
	{
		uint16_t max_k = internal_max_keys(), total_k = (uint16_t)(max_k + 1U);
		int64_t *tmp_keys = (int64_t *)malloc((size_t)total_k * sizeof(int64_t));
		uint32_t *tmp_children = (uint32_t *)malloc(((size_t)total_k + 1U) * sizeof(uint32_t));
		uint16_t ins_pos = internal_find_child_index(parent_buf, key);
		uint16_t split_idx = (uint16_t)(total_k / 2U), i;
		int64_t promoted_key;
		uint32_t new_right_page = 0;
		uint8_t new_right_buf[VLC_BTREE_PAGE_SIZE];
		if (tmp_keys == NULL || tmp_children == NULL)
		{
			free(tmp_keys);
			free(tmp_children);
			return VLC_BTREE_ERR_NOMEM;
		}
		tmp_children[0] = internal_get_child(parent_buf, 0);
		for (i = 0; i < ins_pos; i++)
		{
			tmp_keys[i] = internal_get_key(parent_buf, i);
			tmp_children[i + 1U] = internal_get_child(parent_buf, (uint16_t)(i + 1U));
		}
		tmp_keys[ins_pos] = key;
		tmp_children[ins_pos + 1U] = right_page;
		for (i = ins_pos; i < max_k; i++)
		{
			tmp_keys[i + 1U] = internal_get_key(parent_buf, i);
			tmp_children[i + 2U] = internal_get_child(parent_buf, (uint16_t)(i + 1U));
		}
		promoted_key = tmp_keys[split_idx];
		err = pager_alloc_page(tree, &new_right_page);
		if (err != VLC_BTREE_OK)
		{
			free(tmp_keys);
			free(tmp_children);
			return err;
		}
		internal_init(new_right_buf, 0, node_get_parent(parent_buf));
		node_set_num_keys(parent_buf, split_idx);
		internal_set_child(parent_buf, 0, tmp_children[0]);
		for (i = 0; i < split_idx; i++)
		{
			internal_set_key(parent_buf, i, tmp_keys[i]);
			internal_set_child(parent_buf, (uint16_t)(i + 1U), tmp_children[i + 1U]);
		}
		internal_set_child(new_right_buf, 0, tmp_children[split_idx + 1U]);
		err = tree_update_child_parent(tree, tmp_children[split_idx + 1U], new_right_page);
		if (err != VLC_BTREE_OK)
		{
			free(tmp_keys);
			free(tmp_children);
			return err;
		}
		for (i = (uint16_t)(split_idx + 1U); i < total_k; i++)
		{
			uint16_t r_idx = (uint16_t)(i - (split_idx + 1U));
			internal_set_key(new_right_buf, r_idx, tmp_keys[i]);
			internal_set_child(new_right_buf, (uint16_t)(r_idx + 1U), tmp_children[i + 1U]);
			err = tree_update_child_parent(tree, tmp_children[i + 1U], new_right_page);
			if (err != VLC_BTREE_OK)
			{
				free(tmp_keys);
				free(tmp_children);
				return err;
			}
		}
		node_set_num_keys(new_right_buf, (uint16_t)(total_k - split_idx - 1U));
		free(tmp_keys);
		free(tmp_children);
		err = pager_write_page(tree, parent_page, parent_buf);
		if (err != VLC_BTREE_OK)
			return err;
		err = pager_write_page(tree, new_right_page, new_right_buf);
		if (err != VLC_BTREE_OK)
			return err;
		return tree_insert_in_parent(tree, parent_page, promoted_key, new_right_page);
	}
}

static vlc_btree_err_t leaf_var_merge_into(vlc_btree_t *tree, uint32_t dst_page, uint8_t *dst_buf, uint32_t src_page, uint8_t *src_buf, uint32_t parent_page, uint16_t parent_key_idx)
{
	uint16_t src_keys = node_get_num_keys(src_buf), i;
	uint32_t next_p = leaf_get_next(src_buf);
	vlc_btree_err_t err;
	if (leaf_var_contig_free(dst_buf) < leaf_var_used_bytes(src_buf))
		leaf_var_compact(dst_buf);
	for (i = 0; i < src_keys; i++)
	{
		uint16_t len = leaf_var_get_len(src_buf, i);
		leaf_var_place(dst_buf, node_get_num_keys(dst_buf), leaf_var_get_key(src_buf, i),
					   src_buf + leaf_var_get_off(src_buf, i), len);
	}
	leaf_set_next(dst_buf, next_p);
	if (next_p != 0)
	{
		uint8_t nb[VLC_BTREE_PAGE_SIZE];
		if (pager_read_page(tree, next_p, nb) == VLC_BTREE_OK)
		{
			leaf_set_prev(nb, dst_page);
			pager_write_page(tree, next_p, nb);
		}
	}
	if ((err = pager_write_page(tree, dst_page, dst_buf)) != VLC_BTREE_OK)
		return err;
	if ((err = pager_free_page(tree, src_page)) != VLC_BTREE_OK)
		return err;
	return tree_delete_from_parent(tree, parent_page, parent_key_idx);
}

static vlc_btree_err_t tree_rebalance_leaf_var(vlc_btree_t *tree, uint32_t leaf_page, uint8_t *leaf_buf)
{
	uint32_t parent_page = node_get_parent(leaf_buf);
	uint8_t parent_buf[VLC_BTREE_PAGE_SIZE], sib_buf[VLC_BTREE_PAGE_SIZE];
	uint16_t num_keys = node_get_num_keys(leaf_buf), idx_in_parent;
	vlc_btree_err_t err;

	if (num_keys > 0 && (uint32_t)leaf_var_used_bytes(leaf_buf) >= LEAF_VAR_MIN_USED)
		return pager_write_page(tree, leaf_page, leaf_buf);
	err = pager_read_page(tree, parent_page, parent_buf);
	if (err != VLC_BTREE_OK)
		return err;
	idx_in_parent = internal_index_of_child(parent_buf, leaf_page);
	if (idx_in_parent == UINT16_MAX)
		return VLC_BTREE_ERR_FORMAT;

	if (idx_in_parent > 0)
	{
		uint32_t left_sib = internal_get_child(parent_buf, (uint16_t)(idx_in_parent - 1U));
		if ((err = pager_read_page(tree, left_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		uint16_t sib_keys = node_get_num_keys(sib_buf);
		if (sib_keys > 1)
		{
			uint16_t last_len = leaf_var_get_len(sib_buf, (uint16_t)(sib_keys - 1U));
			uint16_t cost = (uint16_t)(LEAF_VAR_SLOT_SIZE + last_len);
			if ((uint32_t)leaf_var_used_bytes(sib_buf) >= (uint32_t)cost + LEAF_VAR_MIN_USED &&
				leaf_var_total_free(leaf_buf) >= cost)
			{
				int64_t borrowed_key = leaf_var_get_key(sib_buf, (uint16_t)(sib_keys - 1U));
				if (leaf_var_contig_free(leaf_buf) < cost)
					leaf_var_compact(leaf_buf);
				leaf_var_place(leaf_buf, 0, borrowed_key,
							   sib_buf + leaf_var_get_off(sib_buf, (uint16_t)(sib_keys - 1U)), last_len);
				leaf_var_remove_cell(sib_buf, (uint16_t)(sib_keys - 1U));
				internal_set_key(parent_buf, (uint16_t)(idx_in_parent - 1U), borrowed_key);
				if ((err = pager_write_page(tree, left_sib, sib_buf)) != VLC_BTREE_OK)
					return err;
				if ((err = pager_write_page(tree, leaf_page, leaf_buf)) != VLC_BTREE_OK)
					return err;
				return pager_write_page(tree, parent_page, parent_buf);
			}
		}
	}

	if (idx_in_parent < node_get_num_keys(parent_buf))
	{
		uint32_t right_sib = internal_get_child(parent_buf, (uint16_t)(idx_in_parent + 1U));
		if ((err = pager_read_page(tree, right_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		uint16_t sib_keys = node_get_num_keys(sib_buf);
		if (sib_keys > 1)
		{
			uint16_t first_len = leaf_var_get_len(sib_buf, 0);
			uint16_t cost = (uint16_t)(LEAF_VAR_SLOT_SIZE + first_len);
			if ((uint32_t)leaf_var_used_bytes(sib_buf) >= (uint32_t)cost + LEAF_VAR_MIN_USED &&
				leaf_var_total_free(leaf_buf) >= cost)
			{
				int64_t borrowed_key = leaf_var_get_key(sib_buf, 0);
				if (leaf_var_contig_free(leaf_buf) < cost)
					leaf_var_compact(leaf_buf);
				leaf_var_place(leaf_buf, num_keys, borrowed_key,
							   sib_buf + leaf_var_get_off(sib_buf, 0), first_len);
				leaf_var_remove_cell(sib_buf, 0);
				internal_set_key(parent_buf, idx_in_parent, leaf_var_get_key(sib_buf, 0));
				if ((err = pager_write_page(tree, right_sib, sib_buf)) != VLC_BTREE_OK)
					return err;
				if ((err = pager_write_page(tree, leaf_page, leaf_buf)) != VLC_BTREE_OK)
					return err;
				return pager_write_page(tree, parent_page, parent_buf);
			}
		}
	}

	if (idx_in_parent > 0)
	{
		uint32_t left_sib = internal_get_child(parent_buf, (uint16_t)(idx_in_parent - 1U));
		if ((err = pager_read_page(tree, left_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		if ((uint32_t)leaf_var_used_bytes(sib_buf) + (uint32_t)leaf_var_used_bytes(leaf_buf) <= LEAF_VAR_USABLE)
			return leaf_var_merge_into(tree, left_sib, sib_buf, leaf_page, leaf_buf, parent_page, (uint16_t)(idx_in_parent - 1U));
	}

	if (idx_in_parent < node_get_num_keys(parent_buf))
	{
		uint32_t right_sib = internal_get_child(parent_buf, (uint16_t)(idx_in_parent + 1U));
		if ((err = pager_read_page(tree, right_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		if ((uint32_t)leaf_var_used_bytes(leaf_buf) + (uint32_t)leaf_var_used_bytes(sib_buf) <= LEAF_VAR_USABLE)
			return leaf_var_merge_into(tree, leaf_page, leaf_buf, right_sib, sib_buf, parent_page, idx_in_parent);
	}

	return pager_write_page(tree, leaf_page, leaf_buf);
}

static vlc_btree_err_t tree_rebalance_leaf(vlc_btree_t *tree, uint32_t leaf_page, uint8_t *leaf_buf)
{
	uint32_t parent_page = node_get_parent(leaf_buf);
	uint8_t parent_buf[VLC_BTREE_PAGE_SIZE], sib_buf[VLC_BTREE_PAGE_SIZE];
	uint16_t num_keys = node_get_num_keys(leaf_buf), min_k = leaf_min_keys(tree->record_size), idx_in_parent;
	size_t cell_size = (size_t)KEY_SIZE + (size_t)tree->record_size;
	vlc_btree_err_t err;
	if (parent_page == 0)
	{
		if (num_keys == 0)
		{
			err = pager_free_page(tree, leaf_page);
			if (err != VLC_BTREE_OK)
				return err;
			tree->root_page = 0;
			return VLC_BTREE_OK;
		}
		return pager_write_page(tree, leaf_page, leaf_buf);
	}
	if (tree->record_size == 0)
		return tree_rebalance_leaf_var(tree, leaf_page, leaf_buf);
	if (num_keys >= min_k)
		return pager_write_page(tree, leaf_page, leaf_buf);
	err = pager_read_page(tree, parent_page, parent_buf);
	if (err != VLC_BTREE_OK)
		return err;
	idx_in_parent = internal_index_of_child(parent_buf, leaf_page);
	if (idx_in_parent == UINT16_MAX)
		return VLC_BTREE_ERR_FORMAT;
	if (idx_in_parent > 0)
	{
		uint32_t left_sib = internal_get_child(parent_buf, (uint16_t)(idx_in_parent - 1U));
		err = pager_read_page(tree, left_sib, sib_buf);
		if (err != VLC_BTREE_OK)
			return err;
		uint16_t sib_keys = node_get_num_keys(sib_buf);
		if (sib_keys > min_k)
		{
			uint8_t *last_cell = leaf_cell_ptr(sib_buf, tree->record_size, (uint16_t)(sib_keys - 1U));
			int64_t borrowed_key = read_i64_le(last_cell);
			leaf_insert_cell(leaf_buf, tree->record_size, 0, borrowed_key, last_cell + KEY_SIZE);
			leaf_remove_cell(sib_buf, tree->record_size, (uint16_t)(sib_keys - 1U));
			internal_set_key(parent_buf, (uint16_t)(idx_in_parent - 1U), borrowed_key);
			if ((err = pager_write_page(tree, left_sib, sib_buf)) != VLC_BTREE_OK)
				return err;
			if ((err = pager_write_page(tree, leaf_page, leaf_buf)) != VLC_BTREE_OK)
				return err;
			return pager_write_page(tree, parent_page, parent_buf);
		}
	}
	if (idx_in_parent < node_get_num_keys(parent_buf))
	{
		uint32_t right_sib = internal_get_child(parent_buf, (uint16_t)(idx_in_parent + 1U));
		err = pager_read_page(tree, right_sib, sib_buf);
		if (err != VLC_BTREE_OK)
			return err;
		uint16_t sib_keys = node_get_num_keys(sib_buf);
		if (sib_keys > min_k)
		{
			uint8_t *first_cell = leaf_cell_ptr(sib_buf, tree->record_size, 0);
			int64_t borrowed_key = read_i64_le(first_cell);
			leaf_insert_cell(leaf_buf, tree->record_size, num_keys, borrowed_key, first_cell + KEY_SIZE);
			leaf_remove_cell(sib_buf, tree->record_size, 0);
			internal_set_key(parent_buf, idx_in_parent, leaf_get_key(sib_buf, tree->record_size, 0));
			if ((err = pager_write_page(tree, right_sib, sib_buf)) != VLC_BTREE_OK)
				return err;
			if ((err = pager_write_page(tree, leaf_page, leaf_buf)) != VLC_BTREE_OK)
				return err;
			return pager_write_page(tree, parent_page, parent_buf);
		}
	}
	if (idx_in_parent > 0)
	{
		uint32_t left_sib = internal_get_child(parent_buf, (uint16_t)(idx_in_parent - 1U)), next_p = leaf_get_next(leaf_buf);
		if ((err = pager_read_page(tree, left_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		uint16_t left_keys = node_get_num_keys(sib_buf);
		if (num_keys > 0)
			memcpy(leaf_cell_ptr(sib_buf, tree->record_size, left_keys), leaf_cell_cptr(leaf_buf, tree->record_size, 0), (size_t)num_keys * cell_size);
		node_set_num_keys(sib_buf, (uint16_t)(left_keys + num_keys));
		leaf_set_next(sib_buf, next_p);
		if (next_p != 0)
		{
			uint8_t nb[VLC_BTREE_PAGE_SIZE];
			if (pager_read_page(tree, next_p, nb) == VLC_BTREE_OK)
			{
				leaf_set_prev(nb, left_sib);
				pager_write_page(tree, next_p, nb);
			}
		}
		if ((err = pager_write_page(tree, left_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		if ((err = pager_free_page(tree, leaf_page)) != VLC_BTREE_OK)
			return err;
		return tree_delete_from_parent(tree, parent_page, (uint16_t)(idx_in_parent - 1U));
	}
	else
	{
		uint32_t right_sib = internal_get_child(parent_buf, 1), next_p;
		if ((err = pager_read_page(tree, right_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		uint16_t right_keys = node_get_num_keys(sib_buf);
		next_p = leaf_get_next(sib_buf);
		if (right_keys > 0)
			memcpy(leaf_cell_ptr(leaf_buf, tree->record_size, num_keys), leaf_cell_cptr(sib_buf, tree->record_size, 0), (size_t)right_keys * cell_size);
		node_set_num_keys(leaf_buf, (uint16_t)(num_keys + right_keys));
		leaf_set_next(leaf_buf, next_p);
		if (next_p != 0)
		{
			uint8_t nb[VLC_BTREE_PAGE_SIZE];
			if (pager_read_page(tree, next_p, nb) == VLC_BTREE_OK)
			{
				leaf_set_prev(nb, leaf_page);
				pager_write_page(tree, next_p, nb);
			}
		}
		if ((err = pager_write_page(tree, leaf_page, leaf_buf)) != VLC_BTREE_OK)
			return err;
		if ((err = pager_free_page(tree, right_sib)) != VLC_BTREE_OK)
			return err;
		return tree_delete_from_parent(tree, parent_page, 0);
	}
}

static vlc_btree_err_t tree_delete_from_parent(vlc_btree_t *tree, uint32_t parent_page, uint16_t key_pos)
{
	uint8_t parent_buf[VLC_BTREE_PAGE_SIZE];
	vlc_btree_err_t err = pager_read_page(tree, parent_page, parent_buf);
	if (err != VLC_BTREE_OK)
		return err;
	internal_remove_cell(parent_buf, key_pos);
	return tree_rebalance_internal(tree, parent_page, parent_buf);
}

static vlc_btree_err_t tree_rebalance_internal(vlc_btree_t *tree, uint32_t node_page, uint8_t *node_buf)
{
	uint32_t parent_page = node_get_parent(node_buf);
	uint16_t num_keys = node_get_num_keys(node_buf), min_k = internal_min_keys(), idx_in_parent, i;
	uint8_t parent_buf[VLC_BTREE_PAGE_SIZE], sib_buf[VLC_BTREE_PAGE_SIZE];
	vlc_btree_err_t err;
	if (parent_page == 0)
	{
		if (num_keys == 0)
		{
			uint32_t only_child = internal_get_child(node_buf, 0);
			uint8_t child_buf[VLC_BTREE_PAGE_SIZE];
			if ((err = pager_read_page(tree, only_child, child_buf)) != VLC_BTREE_OK)
				return err;
			node_set_is_root(child_buf, 1);
			node_set_parent(child_buf, 0);
			if ((err = pager_write_page(tree, only_child, child_buf)) != VLC_BTREE_OK)
				return err;
			if ((err = pager_free_page(tree, node_page)) != VLC_BTREE_OK)
				return err;
			tree->root_page = only_child;
			return VLC_BTREE_OK;
		}
		return pager_write_page(tree, node_page, node_buf);
	}
	if (num_keys >= min_k)
		return pager_write_page(tree, node_page, node_buf);
	if ((err = pager_read_page(tree, parent_page, parent_buf)) != VLC_BTREE_OK)
		return err;
	idx_in_parent = internal_index_of_child(parent_buf, node_page);
	if (idx_in_parent == UINT16_MAX)
		return VLC_BTREE_ERR_FORMAT;
	if (idx_in_parent > 0)
	{
		uint32_t left_sib = internal_get_child(parent_buf, (uint16_t)(idx_in_parent - 1U));
		if ((err = pager_read_page(tree, left_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		uint16_t sib_keys = node_get_num_keys(sib_buf);
		if (sib_keys > min_k)
		{
			int64_t sep_key = internal_get_key(parent_buf, (uint16_t)(idx_in_parent - 1U));
			int64_t sib_last_key = internal_get_key(sib_buf, (uint16_t)(sib_keys - 1U));
			uint32_t sib_last_child = internal_get_child(sib_buf, sib_keys);
			internal_insert_cell(node_buf, 0, sep_key, internal_get_child(node_buf, 0));
			internal_set_child(node_buf, 0, sib_last_child);
			if ((err = tree_update_child_parent(tree, sib_last_child, node_page)) != VLC_BTREE_OK)
				return err;
			internal_remove_cell(sib_buf, (uint16_t)(sib_keys - 1U));
			internal_set_key(parent_buf, (uint16_t)(idx_in_parent - 1U), sib_last_key);
			if ((err = pager_write_page(tree, left_sib, sib_buf)) != VLC_BTREE_OK)
				return err;
			if ((err = pager_write_page(tree, node_page, node_buf)) != VLC_BTREE_OK)
				return err;
			return pager_write_page(tree, parent_page, parent_buf);
		}
	}
	if (idx_in_parent < node_get_num_keys(parent_buf))
	{
		uint32_t right_sib = internal_get_child(parent_buf, (uint16_t)(idx_in_parent + 1U));
		if ((err = pager_read_page(tree, right_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		uint16_t sib_keys = node_get_num_keys(sib_buf);
		if (sib_keys > min_k)
		{
			int64_t sep_key = internal_get_key(parent_buf, idx_in_parent);
			int64_t sib_first_key = internal_get_key(sib_buf, 0);
			uint32_t sib_first_child = internal_get_child(sib_buf, 0), sib_second_child = internal_get_child(sib_buf, 1);
			internal_insert_cell(node_buf, num_keys, sep_key, sib_first_child);
			if ((err = tree_update_child_parent(tree, sib_first_child, node_page)) != VLC_BTREE_OK)
				return err;
			internal_remove_cell(sib_buf, 0);
			internal_set_child(sib_buf, 0, sib_second_child);
			internal_set_key(parent_buf, idx_in_parent, sib_first_key);
			if ((err = pager_write_page(tree, right_sib, sib_buf)) != VLC_BTREE_OK)
				return err;
			if ((err = pager_write_page(tree, node_page, node_buf)) != VLC_BTREE_OK)
				return err;
			return pager_write_page(tree, parent_page, parent_buf);
		}
	}
	if (idx_in_parent > 0)
	{
		uint32_t left_sib = internal_get_child(parent_buf, (uint16_t)(idx_in_parent - 1U));
		int64_t sep_key = internal_get_key(parent_buf, (uint16_t)(idx_in_parent - 1U));
		if ((err = pager_read_page(tree, left_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		uint16_t left_keys = node_get_num_keys(sib_buf);
		uint32_t r_c0 = internal_get_child(node_buf, 0);
		internal_insert_cell(sib_buf, left_keys, sep_key, r_c0);
		if ((err = tree_update_child_parent(tree, r_c0, left_sib)) != VLC_BTREE_OK)
			return err;
		for (i = 0; i < num_keys; i++)
		{
			uint32_t c = internal_get_child(node_buf, (uint16_t)(i + 1U));
			internal_insert_cell(sib_buf, (uint16_t)(left_keys + 1U + i), internal_get_key(node_buf, i), c);
			if ((err = tree_update_child_parent(tree, c, left_sib)) != VLC_BTREE_OK)
				return err;
		}
		if ((err = pager_write_page(tree, left_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		if ((err = pager_free_page(tree, node_page)) != VLC_BTREE_OK)
			return err;
		return tree_delete_from_parent(tree, parent_page, (uint16_t)(idx_in_parent - 1U));
	}
	else
	{
		uint32_t right_sib = internal_get_child(parent_buf, 1);
		int64_t sep_key = internal_get_key(parent_buf, 0);
		if ((err = pager_read_page(tree, right_sib, sib_buf)) != VLC_BTREE_OK)
			return err;
		uint16_t right_keys = node_get_num_keys(sib_buf);
		uint32_t r_c0 = internal_get_child(sib_buf, 0);
		internal_insert_cell(node_buf, num_keys, sep_key, r_c0);
		if ((err = tree_update_child_parent(tree, r_c0, node_page)) != VLC_BTREE_OK)
			return err;
		for (i = 0; i < right_keys; i++)
		{
			uint32_t c = internal_get_child(sib_buf, (uint16_t)(i + 1U));
			internal_insert_cell(node_buf, (uint16_t)(num_keys + 1U + i), internal_get_key(sib_buf, i), c);
			if ((err = tree_update_child_parent(tree, c, node_page)) != VLC_BTREE_OK)
				return err;
		}
		if ((err = pager_write_page(tree, node_page, node_buf)) != VLC_BTREE_OK)
			return err;
		if ((err = pager_free_page(tree, right_sib)) != VLC_BTREE_OK)
			return err;
		return tree_delete_from_parent(tree, parent_page, 0);
	}
}

static uint16_t leaf_var_payload_used(const uint8_t *page)
{
	return read_u16_le(page + 16);
}

static void leaf_var_set_payload_used(uint8_t *page, uint16_t v)
{
	write_u16_le(page + 16, v);
}

static uint16_t leaf_var_frag(const uint8_t *page)
{
	return read_u16_le(page + 18);
}

static void leaf_var_set_frag(uint8_t *page, uint16_t v)
{
	write_u16_le(page + 18, v);
}

static const uint8_t *leaf_var_slot_c(const uint8_t *page, uint16_t i)
{
	return page + LEAF_VAR_DIR_BASE + (size_t)i * LEAF_VAR_SLOT_SIZE;
}

static uint8_t *leaf_var_slot(uint8_t *page, uint16_t i)
{
	return page + LEAF_VAR_DIR_BASE + (size_t)i * LEAF_VAR_SLOT_SIZE;
}

static int64_t leaf_var_get_key(const uint8_t *page, uint16_t i)
{
	return read_i64_le(leaf_var_slot_c(page, i));
}

static uint16_t leaf_var_get_off(const uint8_t *page, uint16_t i)
{
	return read_u16_le(leaf_var_slot_c(page, i) + 8);
}

static uint16_t leaf_var_get_len(const uint8_t *page, uint16_t i)
{
	return read_u16_le(leaf_var_slot_c(page, i) + 10);
}

static void leaf_var_set_slot(uint8_t *page, uint16_t i, int64_t key, uint16_t off, uint16_t len)
{
	uint8_t *s = leaf_var_slot(page, i);
	write_i64_le(s, key);
	write_u16_le(s + 8, off);
	write_u16_le(s + 10, len);
}

static uint16_t leaf_var_used_bytes(const uint8_t *page)
{
	return (uint16_t)((uint32_t)node_get_num_keys(page) * LEAF_VAR_SLOT_SIZE + leaf_var_payload_used(page));
}

static uint16_t leaf_var_total_free(const uint8_t *page)
{
	return (uint16_t)(LEAF_VAR_USABLE - leaf_var_used_bytes(page));
}

static uint16_t leaf_var_contig_free(const uint8_t *page)
{
	return (uint16_t)(leaf_var_total_free(page) - leaf_var_frag(page));
}

static uint16_t leaf_var_low_water(const uint8_t *page)
{
	return (uint16_t)(VLC_BTREE_PAGE_SIZE - ((uint32_t)leaf_var_payload_used(page) + leaf_var_frag(page)));
}

static uint16_t leaf_var_lower_bound(const uint8_t *page, int64_t key)
{
	uint16_t low = 0, high = node_get_num_keys(page);
	while (low < high)
	{
		uint16_t mid = (uint16_t)(low + ((high - low) / 2U));
		if (leaf_var_get_key(page, mid) < key)
			low = (uint16_t)(mid + 1U);
		else
			high = mid;
	}
	return low;
}

static void leaf_var_compact(uint8_t *page)
{
	uint8_t tmp[VLC_BTREE_PAGE_SIZE];
	uint16_t n = node_get_num_keys(page), i;
	uint32_t top = VLC_BTREE_PAGE_SIZE;
	memcpy(tmp, page, VLC_BTREE_PAGE_SIZE);
	for (i = 0; i < n; i++)
	{
		uint16_t len = leaf_var_get_len(tmp, i);
		top -= len;
		memcpy(page + top, tmp + leaf_var_get_off(tmp, i), len);
		leaf_var_set_slot(page, i, leaf_var_get_key(tmp, i), (uint16_t)top, len);
	}
	{
		uint32_t dir_end = LEAF_VAR_DIR_BASE + (uint32_t)n * LEAF_VAR_SLOT_SIZE;
		if (top > dir_end)
			memset(page + dir_end, 0, top - dir_end);
	}
	leaf_var_set_frag(page, 0);
}

static void leaf_var_place(uint8_t *page, uint16_t pos, int64_t key, const void *rec, uint16_t len)
{
	uint16_t n = node_get_num_keys(page);
	uint16_t off;
	if (pos < n)
		memmove(leaf_var_slot(page, pos + 1U), leaf_var_slot(page, pos), (size_t)(n - pos) * LEAF_VAR_SLOT_SIZE);
	off = (uint16_t)(leaf_var_low_water(page) - len);
	if (len > 0)
		memcpy(page + off, rec, len);
	leaf_var_set_slot(page, pos, key, off, len);
	node_set_num_keys(page, (uint16_t)(n + 1U));
	leaf_var_set_payload_used(page, (uint16_t)(leaf_var_payload_used(page) + len));
}

static void leaf_var_remove_cell(uint8_t *page, uint16_t pos)
{
	uint16_t n = node_get_num_keys(page);
	uint16_t len = leaf_var_get_len(page, pos);
	if (pos < (uint16_t)(n - 1U))
		memmove(leaf_var_slot(page, pos), leaf_var_slot(page, pos + 1U),
				(size_t)(n - pos - 1U) * LEAF_VAR_SLOT_SIZE);
	node_set_num_keys(page, (uint16_t)(n - 1U));
	leaf_var_set_payload_used(page, (uint16_t)(leaf_var_payload_used(page) - len));
	leaf_var_set_frag(page, (uint16_t)(leaf_var_frag(page) + len));
}

const char *vlc_btree_GetVersion(void)
{
	return PACKAGE_VERSION;
}

vlc_btree_err_t vlc_btree_open(vlc_btree_t **out_tree, const char *path, uint32_t record_size)
{
	vlc_btree_t *tree = NULL;
	vlc_btree_err_t err = VLC_BTREE_OK;
	if (out_tree == NULL || path == NULL)
		return VLC_BTREE_ERR_PARAM;
	*out_tree = NULL;
	tree = (vlc_btree_t *)calloc(1, sizeof(vlc_btree_t));
	if (tree == NULL)
		return VLC_BTREE_ERR_NOMEM;
	if (mutex_init(&tree->lock) != 0)
	{
		free(tree);
		return VLC_BTREE_ERR_NOMEM;
	}
	tree->fp = fopen(path, "r+b");
	if (tree->fp == NULL)
	{
		if (record_size > VLC_BTREE_MAX_RECORD_SIZE)
		{
			mutex_destroy(&tree->lock);
			free(tree);
			return VLC_BTREE_ERR_PARAM;
		}
		tree->fp = fopen(path, "w+b");
		if (tree->fp == NULL)
		{
			mutex_destroy(&tree->lock);
			free(tree);
			return VLC_BTREE_ERR_IO;
		}
		tree->page_size = VLC_BTREE_PAGE_SIZE;
		tree->num_pages = 1;
		tree->record_size = record_size;
		if ((err = pager_write_header(tree)) != VLC_BTREE_OK)
		{
			fclose(tree->fp);
			mutex_destroy(&tree->lock);
			free(tree);
			return err;
		}
	}
	else
	{
		if (fseek(tree->fp, 0, SEEK_END) != 0 || ftell(tree->fp) < (long)VLC_BTREE_PAGE_SIZE)
		{
			fclose(tree->fp);
			mutex_destroy(&tree->lock);
			free(tree);
			return VLC_BTREE_ERR_FORMAT;
		}
		if ((err = pager_read_header(tree)) != VLC_BTREE_OK)
		{
			fclose(tree->fp);
			mutex_destroy(&tree->lock);
			free(tree);
			return err;
		}
		if (record_size != 0 && record_size != tree->record_size)
		{
			fclose(tree->fp);
			mutex_destroy(&tree->lock);
			free(tree);
			return VLC_BTREE_ERR_PARAM;
		}
	}
	*out_tree = tree;
	return VLC_BTREE_OK;
}

void vlc_btree_close(vlc_btree_t *tree)
{
	if (tree == NULL)
		return;
	mutex_lock(&tree->lock);
	if (tree->fp != NULL)
	{
		pager_flush_cache(tree);
		pager_write_header(tree);
		fclose(tree->fp);
		tree->fp = NULL;
	}
	mutex_unlock(&tree->lock);
	mutex_destroy(&tree->lock);
	free(tree);
}

vlc_btree_err_t vlc_btree_get_stats(vlc_btree_t *tree, vlc_btree_stats_t *out_stats)
{
	if (tree == NULL || out_stats == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&tree->lock);
	out_stats->page_size = tree->page_size;
	out_stats->root_page = tree->root_page;
	out_stats->num_pages = tree->num_pages;
	out_stats->free_pages = tree->free_page_count;
	out_stats->record_size = tree->record_size;
	out_stats->num_records = tree->num_records;
	out_stats->cache_hits = tree->cache_hits;
	out_stats->cache_misses = tree->cache_misses;
	mutex_unlock(&tree->lock);
	return VLC_BTREE_OK;
}

vlc_btree_err_t vlc_btree_insert(vlc_btree_t *tree, int64_t key, const void *record)
{
	uint8_t leaf_buf[VLC_BTREE_PAGE_SIZE];
	uint32_t leaf_page = 0;
	vlc_btree_err_t err;
	uint16_t num_keys, max_keys, pos;
	if (tree == NULL || record == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&tree->lock);

	if (tree->record_size == 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_MODE;
	}

	if (tree->root_page == 0)
	{
		if ((err = pager_alloc_page(tree, &leaf_page)) != VLC_BTREE_OK)
		{
			mutex_unlock(&tree->lock);
			return err;
		}
		leaf_init(leaf_buf, 1, 0);
		leaf_insert_cell(leaf_buf, tree->record_size, 0, key, record);
		tree->root_page = leaf_page;
		tree->num_records = 1;
		if ((err = pager_write_page(tree, leaf_page, leaf_buf)) == VLC_BTREE_OK)
			err = pager_write_header(tree);
		mutex_unlock(&tree->lock);
		return err;
	}
	if ((err = tree_find_leaf(tree, key, &leaf_page, leaf_buf)) != VLC_BTREE_OK)
	{
		mutex_unlock(&tree->lock);
		return err;
	}
	num_keys = node_get_num_keys(leaf_buf);
	max_keys = leaf_max_keys(tree->record_size);
	pos = leaf_lower_bound(leaf_buf, tree->record_size, key);
	if (pos < num_keys && leaf_get_key(leaf_buf, tree->record_size, pos) == key)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_DUPLICATE;
	}
	if (num_keys < max_keys)
	{
		leaf_insert_cell(leaf_buf, tree->record_size, pos, key, record);
		if ((err = pager_write_page(tree, leaf_page, leaf_buf)) == VLC_BTREE_OK)
		{
			tree->num_records++;
			err = pager_write_header(tree);
		}
		mutex_unlock(&tree->lock);
		return err;
	}
	{
		size_t cell_size = (size_t)KEY_SIZE + (size_t)tree->record_size;
		uint16_t total_k = (uint16_t)(max_keys + 1U), split_idx = (uint16_t)(total_k / 2U);
		uint8_t *tmp_cells = (uint8_t *)malloc((size_t)total_k * cell_size), new_leaf_buf[VLC_BTREE_PAGE_SIZE];
		uint32_t new_leaf_page = 0, old_next;
		int64_t promoted_key;
		if (tmp_cells == NULL)
		{
			mutex_unlock(&tree->lock);
			return VLC_BTREE_ERR_NOMEM;
		}
		if (pos > 0)
			memcpy(tmp_cells, leaf_cell_cptr(leaf_buf, tree->record_size, 0), (size_t)pos * cell_size);
		write_i64_le(tmp_cells + ((size_t)pos * cell_size), key);
		memcpy(tmp_cells + ((size_t)pos * cell_size) + KEY_SIZE, record, tree->record_size);
		if (pos < max_keys)
			memcpy(tmp_cells + ((size_t)(pos + 1U) * cell_size), leaf_cell_cptr(leaf_buf, tree->record_size, pos), (size_t)(max_keys - pos) * cell_size);
		if ((err = pager_alloc_page(tree, &new_leaf_page)) != VLC_BTREE_OK)
		{
			free(tmp_cells);
			mutex_unlock(&tree->lock);
			return err;
		}
		old_next = leaf_get_next(leaf_buf);
		leaf_init(new_leaf_buf, 0, node_get_parent(leaf_buf));
		leaf_set_next(new_leaf_buf, old_next);
		leaf_set_prev(new_leaf_buf, leaf_page);
		leaf_set_next(leaf_buf, new_leaf_page);
		if (old_next != 0)
		{
			uint8_t nb[VLC_BTREE_PAGE_SIZE];
			if (pager_read_page(tree, old_next, nb) == VLC_BTREE_OK)
			{
				leaf_set_prev(nb, new_leaf_page);
				pager_write_page(tree, old_next, nb);
			}
		}
		memcpy(leaf_cell_ptr(leaf_buf, tree->record_size, 0), tmp_cells, (size_t)split_idx * cell_size);
		node_set_num_keys(leaf_buf, split_idx);
		memcpy(leaf_cell_ptr(new_leaf_buf, tree->record_size, 0), tmp_cells + ((size_t)split_idx * cell_size), (size_t)(total_k - split_idx) * cell_size);
		node_set_num_keys(new_leaf_buf, (uint16_t)(total_k - split_idx));
		promoted_key = leaf_get_key(new_leaf_buf, tree->record_size, 0);
		free(tmp_cells);
		if ((err = pager_write_page(tree, leaf_page, leaf_buf)) != VLC_BTREE_OK || (err = pager_write_page(tree, new_leaf_page, new_leaf_buf)) != VLC_BTREE_OK)
		{
			mutex_unlock(&tree->lock);
			return err;
		}
		if ((err = tree_insert_in_parent(tree, leaf_page, promoted_key, new_leaf_page)) == VLC_BTREE_OK)
		{
			tree->num_records++;
			err = pager_write_header(tree);
		}
		mutex_unlock(&tree->lock);
		return err;
	}
}

vlc_btree_err_t vlc_btree_find(vlc_btree_t *tree, int64_t key, void *out_record)
{
	uint8_t leaf_buf[VLC_BTREE_PAGE_SIZE];
	uint32_t leaf_page = 0;
	vlc_btree_err_t err;
	uint16_t num_keys, pos;
	if (tree == NULL || out_record == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&tree->lock);

	if (tree->record_size == 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_MODE;
	}

	if (tree->root_page == 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}
	if ((err = tree_find_leaf(tree, key, &leaf_page, leaf_buf)) != VLC_BTREE_OK)
	{
		mutex_unlock(&tree->lock);
		return err;
	}
	num_keys = node_get_num_keys(leaf_buf);
	pos = leaf_lower_bound(leaf_buf, tree->record_size, key);
	if (pos >= num_keys || leaf_get_key(leaf_buf, tree->record_size, pos) != key)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}
	memcpy(out_record, leaf_cell_cptr(leaf_buf, tree->record_size, pos) + KEY_SIZE, tree->record_size);
	mutex_unlock(&tree->lock);
	return VLC_BTREE_OK;
}

vlc_btree_err_t vlc_btree_delete(vlc_btree_t *tree, int64_t key)
{
	uint8_t leaf_buf[VLC_BTREE_PAGE_SIZE];
	uint32_t leaf_page = 0;
	vlc_btree_err_t err;
	uint16_t num_keys, pos;

	if (tree == NULL)
		return VLC_BTREE_ERR_PARAM;

	mutex_lock(&tree->lock);

	if (tree->root_page == 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}

	if ((err = tree_find_leaf(tree, key, &leaf_page, leaf_buf)) != VLC_BTREE_OK)
	{
		mutex_unlock(&tree->lock);
		return err;
	}

	num_keys = node_get_num_keys(leaf_buf);

	if (tree->record_size == 0)
		pos = leaf_var_lower_bound(leaf_buf, key);
	else
		pos = leaf_lower_bound(leaf_buf, tree->record_size, key);

	if (pos >= num_keys)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}

	if (tree->record_size == 0)
	{
		if (leaf_var_get_key(leaf_buf, pos) != key)
		{
			mutex_unlock(&tree->lock);
			return VLC_BTREE_ERR_NOT_FOUND;
		}
		leaf_var_remove_cell(leaf_buf, pos);
	}
	else
	{
		if (leaf_get_key(leaf_buf, tree->record_size, pos) != key)
		{
			mutex_unlock(&tree->lock);
			return VLC_BTREE_ERR_NOT_FOUND;
		}
		leaf_remove_cell(leaf_buf, tree->record_size, pos);
	}

	if ((err = tree_rebalance_leaf(tree, leaf_page, leaf_buf)) == VLC_BTREE_OK)
	{
		if (tree->num_records > 0)
			tree->num_records--;
		err = pager_write_header(tree);
	}

	mutex_unlock(&tree->lock);
	return err;
}

static vlc_btree_err_t tree_inspect_node(vlc_btree_t *tree, uint32_t page_num, uint32_t level, vlc_btree_inspect_cb cb, void *user_data)
{
	uint8_t buf[VLC_BTREE_PAGE_SIZE];
	vlc_btree_err_t err = pager_read_page(tree, page_num, buf);
	uint16_t num_keys, i;
	int64_t *keys = NULL;
	vlc_btree_node_info_t info;
	if (err != VLC_BTREE_OK)
		return err;
	num_keys = node_get_num_keys(buf);
	if (num_keys > 0)
	{
		keys = (int64_t *)malloc((size_t)num_keys * sizeof(int64_t));
		if (keys == NULL)
			return VLC_BTREE_ERR_NOMEM;
	}
	memset(&info, 0, sizeof(info));
	info.page_num = page_num;
	info.parent_page = node_get_parent(buf);
	info.level = level;
	info.num_keys = num_keys;
	if (buf[0] == NODE_TYPE_LEAF)
	{
		info.is_leaf = 1;
		info.next_leaf = leaf_get_next(buf);
		info.prev_leaf = leaf_get_prev(buf);
		for (i = 0; i < num_keys; i++)
			keys[i] = (tree->record_size == 0) ? leaf_var_get_key(buf, i) : leaf_get_key(buf, tree->record_size, i);
		info.keys = keys;
		if (cb(&info, user_data) != 0)
		{
			free(keys);
			return VLC_BTREE_OK;
		}
		free(keys);
		return VLC_BTREE_OK;
	}
	info.is_leaf = 0;
	for (i = 0; i < num_keys; i++)
		keys[i] = internal_get_key(buf, i);
	info.keys = keys;
	if (cb(&info, user_data) != 0)
	{
		free(keys);
		return VLC_BTREE_OK;
	}
	free(keys);
	for (i = 0; i <= num_keys; i++)
	{
		err = tree_inspect_node(tree, internal_get_child(buf, i), level + 1U, cb, user_data);
		if (err != VLC_BTREE_OK)
			return err;
	}
	return VLC_BTREE_OK;
}

vlc_btree_err_t vlc_btree_update(vlc_btree_t *tree, int64_t key, const void *record)
{
	uint8_t leaf_buf[VLC_BTREE_PAGE_SIZE];
	uint32_t leaf_page = 0;
	vlc_btree_err_t err;
	uint16_t num_keys, pos;
	if (tree == NULL || record == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&tree->lock);

	if (tree->record_size == 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_MODE;
	}

	if (tree->root_page == 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}
	if ((err = tree_find_leaf(tree, key, &leaf_page, leaf_buf)) != VLC_BTREE_OK)
	{
		mutex_unlock(&tree->lock);
		return err;
	}
	num_keys = node_get_num_keys(leaf_buf);
	pos = leaf_lower_bound(leaf_buf, tree->record_size, key);
	if (pos >= num_keys || leaf_get_key(leaf_buf, tree->record_size, pos) != key)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}
	memcpy(leaf_cell_ptr(leaf_buf, tree->record_size, pos) + KEY_SIZE, record, tree->record_size);
	err = pager_write_page(tree, leaf_page, leaf_buf);
	mutex_unlock(&tree->lock);
	return err;
}

vlc_btree_err_t vlc_btree_cursor_open(vlc_btree_t *tree, vlc_btree_cursor_t **out_cursor)
{
	vlc_btree_cursor_t *cur;
	if (tree == NULL || out_cursor == NULL)
		return VLC_BTREE_ERR_PARAM;
	*out_cursor = NULL;
	cur = (vlc_btree_cursor_t *)calloc(1, sizeof(vlc_btree_cursor_t));
	if (cur == NULL)
		return VLC_BTREE_ERR_NOMEM;
	cur->tree = tree;
	*out_cursor = cur;
	return VLC_BTREE_OK;
}

void vlc_btree_cursor_close(vlc_btree_cursor_t *cursor)
{
	free(cursor);
}

vlc_btree_err_t vlc_btree_cursor_first(vlc_btree_cursor_t *cursor)
{
	uint32_t curr;
	vlc_btree_err_t err;
	if (cursor == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&cursor->tree->lock);
	cursor->valid = 0;
	curr = cursor->tree->root_page;
	if (curr == 0)
	{
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_EOF;
	}
	while (curr != 0)
	{
		if ((err = pager_read_page(cursor->tree, curr, cursor->page_buf)) != VLC_BTREE_OK)
		{
			mutex_unlock(&cursor->tree->lock);
			return err;
		}
		if (cursor->page_buf[0] == NODE_TYPE_LEAF)
		{
			if (node_get_num_keys(cursor->page_buf) == 0)
			{
				mutex_unlock(&cursor->tree->lock);
				return VLC_BTREE_ERR_EOF;
			}
			cursor->curr_page = curr;
			cursor->curr_index = 0;
			cursor->valid = 1;
			mutex_unlock(&cursor->tree->lock);
			return VLC_BTREE_OK;
		}
		curr = internal_get_child(cursor->page_buf, 0);
	}
	mutex_unlock(&cursor->tree->lock);
	return VLC_BTREE_ERR_FORMAT;
}

vlc_btree_err_t vlc_btree_cursor_last(vlc_btree_cursor_t *cursor)
{
	uint32_t curr;
	vlc_btree_err_t err;
	if (cursor == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&cursor->tree->lock);
	cursor->valid = 0;
	curr = cursor->tree->root_page;
	if (curr == 0)
	{
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_EOF;
	}
	while (curr != 0)
	{
		uint16_t nk;
		if ((err = pager_read_page(cursor->tree, curr, cursor->page_buf)) != VLC_BTREE_OK)
		{
			mutex_unlock(&cursor->tree->lock);
			return err;
		}
		nk = node_get_num_keys(cursor->page_buf);
		if (cursor->page_buf[0] == NODE_TYPE_LEAF)
		{
			if (nk == 0)
			{
				mutex_unlock(&cursor->tree->lock);
				return VLC_BTREE_ERR_EOF;
			}
			cursor->curr_page = curr;
			cursor->curr_index = (uint16_t)(nk - 1U);
			cursor->valid = 1;
			mutex_unlock(&cursor->tree->lock);
			return VLC_BTREE_OK;
		}
		curr = internal_get_child(cursor->page_buf, nk);
	}
	mutex_unlock(&cursor->tree->lock);
	return VLC_BTREE_ERR_FORMAT;
}

vlc_btree_err_t vlc_btree_cursor_seek(vlc_btree_cursor_t *cursor, int64_t key)
{
	vlc_btree_err_t err;
	uint16_t nk, pos;
	if (cursor == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&cursor->tree->lock);
	cursor->valid = 0;
	if (cursor->tree->root_page == 0)
	{
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_EOF;
	}
	if ((err = tree_find_leaf(cursor->tree, key, &cursor->curr_page, cursor->page_buf)) != VLC_BTREE_OK)
	{
		mutex_unlock(&cursor->tree->lock);
		return err;
	}
	nk = node_get_num_keys(cursor->page_buf);
	pos = (cursor->tree->record_size == 0) ? leaf_var_lower_bound(cursor->page_buf, key) : leaf_lower_bound(cursor->page_buf, cursor->tree->record_size, key);
	if (pos < nk)
	{
		cursor->curr_index = pos;
		cursor->valid = 1;
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_OK;
	}
	if (leaf_get_next(cursor->page_buf) != 0)
	{
		cursor->curr_page = leaf_get_next(cursor->page_buf);
		if ((err = pager_read_page(cursor->tree, cursor->curr_page, cursor->page_buf)) != VLC_BTREE_OK)
		{
			mutex_unlock(&cursor->tree->lock);
			return err;
		}
		if (node_get_num_keys(cursor->page_buf) > 0)
		{
			cursor->curr_index = 0;
			cursor->valid = 1;
			mutex_unlock(&cursor->tree->lock);
			return VLC_BTREE_OK;
		}
	}
	mutex_unlock(&cursor->tree->lock);
	return VLC_BTREE_ERR_EOF;
}

vlc_btree_err_t vlc_btree_cursor_next(vlc_btree_cursor_t *cursor)
{
	vlc_btree_err_t err;
	uint16_t nk;
	uint32_t next_p;
	if (cursor == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&cursor->tree->lock);
	if (!cursor->valid)
	{
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_EOF;
	}
	nk = node_get_num_keys(cursor->page_buf);
	if ((uint16_t)(cursor->curr_index + 1U) < nk)
	{
		cursor->curr_index++;
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_OK;
	}
	next_p = leaf_get_next(cursor->page_buf);
	if (next_p == 0)
	{
		cursor->valid = 0;
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_EOF;
	}
	if ((err = pager_read_page(cursor->tree, next_p, cursor->page_buf)) != VLC_BTREE_OK)
	{
		cursor->valid = 0;
		mutex_unlock(&cursor->tree->lock);
		return err;
	}
	cursor->curr_page = next_p;
	cursor->curr_index = 0;
	mutex_unlock(&cursor->tree->lock);
	return VLC_BTREE_OK;
}

vlc_btree_err_t vlc_btree_cursor_prev(vlc_btree_cursor_t *cursor)
{
	vlc_btree_err_t err;
	uint32_t prev_p;
	uint16_t nk;
	if (cursor == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&cursor->tree->lock);
	if (!cursor->valid)
	{
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_EOF;
	}
	if (cursor->curr_index > 0)
	{
		cursor->curr_index--;
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_OK;
	}
	prev_p = leaf_get_prev(cursor->page_buf);
	if (prev_p == 0)
	{
		cursor->valid = 0;
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_EOF;
	}
	if ((err = pager_read_page(cursor->tree, prev_p, cursor->page_buf)) != VLC_BTREE_OK)
	{
		cursor->valid = 0;
		mutex_unlock(&cursor->tree->lock);
		return err;
	}
	nk = node_get_num_keys(cursor->page_buf);
	if (nk == 0)
	{
		cursor->valid = 0;
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_EOF;
	}
	cursor->curr_page = prev_p;
	cursor->curr_index = (uint16_t)(nk - 1U);
	mutex_unlock(&cursor->tree->lock);
	return VLC_BTREE_OK;
}

vlc_btree_err_t vlc_btree_cursor_current(vlc_btree_cursor_t *cursor, int64_t *out_key, void *out_record)
{
	if (cursor == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&cursor->tree->lock);
	if (cursor->tree->record_size == 0)
	{
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_MODE;
	}
	if (!cursor->valid)
	{
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_EOF;
	}
	if (out_key != NULL)
		*out_key = leaf_get_key(cursor->page_buf, cursor->tree->record_size, cursor->curr_index);
	if (out_record != NULL)
		memcpy(out_record, leaf_cell_cptr(cursor->page_buf, cursor->tree->record_size, cursor->curr_index) + KEY_SIZE, cursor->tree->record_size);
	mutex_unlock(&cursor->tree->lock);
	return VLC_BTREE_OK;
}

vlc_btree_err_t vlc_btree_update_var(vlc_btree_t *tree, int64_t key, const void *record, uint32_t len)
{
	uint8_t leaf_buf[VLC_BTREE_PAGE_SIZE];
	uint32_t leaf_page = 0;
	vlc_btree_err_t err;
	uint16_t num_keys, pos, old_len;

	if (tree == NULL || (record == NULL && len != 0))
		return VLC_BTREE_ERR_PARAM;
	if (len > VLC_BTREE_VAR_MAX_RECORD)
		return VLC_BTREE_ERR_TOO_BIG;

	mutex_lock(&tree->lock);
	if (tree->record_size != 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_MODE;
	}
	if (tree->root_page == 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}
	if ((err = tree_find_leaf(tree, key, &leaf_page, leaf_buf)) != VLC_BTREE_OK)
	{
		mutex_unlock(&tree->lock);
		return err;
	}

	num_keys = node_get_num_keys(leaf_buf);
	pos = leaf_var_lower_bound(leaf_buf, key);
	if (pos >= num_keys || leaf_var_get_key(leaf_buf, pos) != key)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}

	old_len = leaf_var_get_len(leaf_buf, pos);
	if (len == old_len)
	{
		uint16_t off = leaf_var_get_off(leaf_buf, pos);
		if (len > 0)
			memcpy(leaf_buf + off, record, len);
		err = pager_write_page(tree, leaf_page, leaf_buf);
		mutex_unlock(&tree->lock);
		return err;
	}

	if ((uint32_t)leaf_var_total_free(leaf_buf) + (uint32_t)old_len >= len)
	{
		uint16_t needed = (uint16_t)(len + LEAF_VAR_SLOT_SIZE);
		leaf_var_remove_cell(leaf_buf, pos);
		if (leaf_var_contig_free(leaf_buf) < needed)
			leaf_var_compact(leaf_buf);
		leaf_var_place(leaf_buf, pos, key, record, (uint16_t)len);
		err = pager_write_page(tree, leaf_page, leaf_buf);
		mutex_unlock(&tree->lock);
		return err;
	}

	err = leaf_var_split_and_insert(tree, leaf_page, leaf_buf, pos, key, record, (uint16_t)len, 1);
	if (err == VLC_BTREE_OK)
		err = pager_write_header(tree);
	mutex_unlock(&tree->lock);
	return err;
}

vlc_btree_err_t vlc_btree_cursor_current_var(vlc_btree_cursor_t *cursor, int64_t *out_key, void *out_record, uint32_t cap, uint32_t *out_len)
{
	uint16_t len;

	if (cursor == NULL || out_len == NULL)
		return VLC_BTREE_ERR_PARAM;

	mutex_lock(&cursor->tree->lock);
	if (cursor->tree->record_size != 0)
	{
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_MODE;
	}
	if (!cursor->valid)
	{
		mutex_unlock(&cursor->tree->lock);
		return VLC_BTREE_ERR_EOF;
	}

	if (out_key != NULL)
		*out_key = leaf_var_get_key(cursor->page_buf, cursor->curr_index);
	len = leaf_var_get_len(cursor->page_buf, cursor->curr_index);
	if (out_record != NULL)
	{
		if (cap < (uint32_t)len)
		{
			*out_len = len;
			mutex_unlock(&cursor->tree->lock);
			return VLC_BTREE_ERR_TOO_SMALL;
		}
		if (len > 0)
			memcpy(out_record, cursor->page_buf + leaf_var_get_off(cursor->page_buf, cursor->curr_index), len);
	}

	*out_len = len;
	mutex_unlock(&cursor->tree->lock);
	return VLC_BTREE_OK;
}

vlc_btree_err_t vlc_btree_inspect(vlc_btree_t *tree, vlc_btree_inspect_cb cb, void *user_data)
{
	vlc_btree_err_t err;
	if (tree == NULL || cb == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&tree->lock);
	if (tree->root_page == 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_OK;
	}
	err = tree_inspect_node(tree, tree->root_page, 0, cb, user_data);
	mutex_unlock(&tree->lock);
	return err;
}

static vlc_btree_err_t leaf_var_split_and_insert(vlc_btree_t *tree, uint32_t leaf_page, uint8_t *leaf_buf, uint16_t pos, int64_t key, const void *record, uint16_t len, int is_replace)
{
	uint8_t old_leaf_buf[VLC_BTREE_PAGE_SIZE];
	uint16_t num_keys = node_get_num_keys(leaf_buf);
	uint16_t total_k = is_replace ? num_keys : (uint16_t)(num_keys + 1U);
	uint32_t old_parent = node_get_parent(leaf_buf);
	uint32_t old_prev = leaf_get_prev(leaf_buf);
	uint32_t old_next = leaf_get_next(leaf_buf);
	var_cell_t *tmp = (var_cell_t *)malloc((size_t)total_k * sizeof(var_cell_t));
	uint16_t i, best_split = 0;
	size_t total_cost = 0, left_cost = 0, best_diff = SIZE_MAX;
	vlc_btree_err_t err;

	if (tmp == NULL)
		return VLC_BTREE_ERR_NOMEM;

	memcpy(old_leaf_buf, leaf_buf, VLC_BTREE_PAGE_SIZE);
	if (is_replace)
	{
		for (i = 0; i < num_keys; i++)
		{
			if (i == pos)
			{
				tmp[i].key = key;
				tmp[i].len = len;
				tmp[i].payload = (const uint8_t *)record;
			}
			else
			{
				tmp[i].key = leaf_var_get_key(old_leaf_buf, i);
				tmp[i].len = leaf_var_get_len(old_leaf_buf, i);
				tmp[i].payload = old_leaf_buf + leaf_var_get_off(old_leaf_buf, i);
			}
		}
	}
	else
	{
		for (i = 0; i < pos; i++)
		{
			tmp[i].key = leaf_var_get_key(old_leaf_buf, i);
			tmp[i].len = leaf_var_get_len(old_leaf_buf, i);
			tmp[i].payload = old_leaf_buf + leaf_var_get_off(old_leaf_buf, i);
		}
		tmp[pos].key = key;
		tmp[pos].len = len;
		tmp[pos].payload = (const uint8_t *)record;
		for (i = pos; i < num_keys; i++)
		{
			tmp[i + 1U].key = leaf_var_get_key(old_leaf_buf, i);
			tmp[i + 1U].len = leaf_var_get_len(old_leaf_buf, i);
			tmp[i + 1U].payload = old_leaf_buf + leaf_var_get_off(old_leaf_buf, i);
		}
	}

	for (i = 0; i < total_k; i++)
		total_cost += (size_t)LEAF_VAR_SLOT_SIZE + tmp[i].len;

	for (i = 0; (uint16_t)(i + 1U) < total_k; i++)
	{
		left_cost += (size_t)LEAF_VAR_SLOT_SIZE + tmp[i].len;
		size_t right_cost = total_cost - left_cost;
		if (left_cost <= LEAF_VAR_USABLE && right_cost <= LEAF_VAR_USABLE)
		{
			size_t diff = (left_cost > right_cost) ? (left_cost - right_cost) : (right_cost - left_cost);
			if (diff < best_diff)
			{
				best_diff = diff;
				best_split = (uint16_t)(i + 1U);
			}
		}
	}

	if (best_split != 0)
	{
		uint8_t new_leaf_buf[VLC_BTREE_PAGE_SIZE];
		uint32_t new_leaf_page = 0;
		int64_t promoted_key = tmp[best_split].key;

		if ((err = pager_alloc_page(tree, &new_leaf_page)) != VLC_BTREE_OK)
		{
			free(tmp);
			return err;
		}
		leaf_init(leaf_buf, 0, old_parent);
		leaf_set_prev(leaf_buf, old_prev);
		leaf_set_next(leaf_buf, new_leaf_page);
		leaf_init(new_leaf_buf, 0, old_parent);
		leaf_set_prev(new_leaf_buf, leaf_page);
		leaf_set_next(new_leaf_buf, old_next);
		if (old_next != 0)
		{
			uint8_t nb[VLC_BTREE_PAGE_SIZE];
			if (pager_read_page(tree, old_next, nb) == VLC_BTREE_OK)
			{
				leaf_set_prev(nb, new_leaf_page);
				pager_write_page(tree, old_next, nb);
			}
		}
		for (i = 0; i < best_split; i++)
			leaf_var_place(leaf_buf, i, tmp[i].key, tmp[i].payload, tmp[i].len);
		for (i = best_split; i < total_k; i++)
			leaf_var_place(new_leaf_buf, (uint16_t)(i - best_split), tmp[i].key, tmp[i].payload, tmp[i].len);
		free(tmp);
		if ((err = pager_write_page(tree, leaf_page, leaf_buf)) != VLC_BTREE_OK ||
			(err = pager_write_page(tree, new_leaf_page, new_leaf_buf)) != VLC_BTREE_OK)
			return err;
		return tree_insert_in_parent(tree, leaf_page, promoted_key, new_leaf_page);
	}

	{
		uint8_t mid_buf[VLC_BTREE_PAGE_SIZE], right_buf[VLC_BTREE_PAGE_SIZE];
		uint32_t mid_page = 0, right_page = 0;
		uint16_t s1 = pos, s2 = (uint16_t)(pos + 1U);
		int64_t pkey1 = tmp[s1].key, pkey2 = tmp[s2].key;

		if ((err = pager_alloc_page(tree, &mid_page)) != VLC_BTREE_OK)
		{
			free(tmp);
			return err;
		}
		if ((err = pager_alloc_page(tree, &right_page)) != VLC_BTREE_OK)
		{
			pager_free_page(tree, mid_page);
			free(tmp);
			return err;
		}
		leaf_init(leaf_buf, 0, old_parent);
		leaf_set_prev(leaf_buf, old_prev);
		leaf_set_next(leaf_buf, mid_page);
		leaf_init(mid_buf, 0, old_parent);
		leaf_set_prev(mid_buf, leaf_page);
		leaf_set_next(mid_buf, right_page);
		leaf_init(right_buf, 0, old_parent);
		leaf_set_prev(right_buf, mid_page);
		leaf_set_next(right_buf, old_next);
		if (old_next != 0)
		{
			uint8_t nb[VLC_BTREE_PAGE_SIZE];
			if (pager_read_page(tree, old_next, nb) == VLC_BTREE_OK)
			{
				leaf_set_prev(nb, right_page);
				pager_write_page(tree, old_next, nb);
			}
		}
		for (i = 0; i < s1; i++)
			leaf_var_place(leaf_buf, i, tmp[i].key, tmp[i].payload, tmp[i].len);
		leaf_var_place(mid_buf, 0, tmp[s1].key, tmp[s1].payload, tmp[s1].len);
		for (i = s2; i < total_k; i++)
			leaf_var_place(right_buf, (uint16_t)(i - s2), tmp[i].key, tmp[i].payload, tmp[i].len);
		free(tmp);
		if ((err = pager_write_page(tree, leaf_page, leaf_buf)) != VLC_BTREE_OK ||
			(err = pager_write_page(tree, mid_page, mid_buf)) != VLC_BTREE_OK ||
			(err = pager_write_page(tree, right_page, right_buf)) != VLC_BTREE_OK)
			return err;
		if ((err = tree_insert_in_parent(tree, leaf_page, pkey1, mid_page)) != VLC_BTREE_OK)
			return err;
		if ((err = pager_read_page(tree, mid_page, mid_buf)) != VLC_BTREE_OK)
			return err;
		if ((err = tree_update_child_parent(tree, right_page, node_get_parent(mid_buf))) != VLC_BTREE_OK)
			return err;
		return tree_insert_in_parent(tree, mid_page, pkey2, right_page);
	}
}

vlc_btree_err_t vlc_btree_insert_var(vlc_btree_t *tree, int64_t key, const void *record, uint32_t len)
{
	uint8_t leaf_buf[VLC_BTREE_PAGE_SIZE];
	uint32_t leaf_page = 0;
	vlc_btree_err_t err;
	uint16_t num_keys, pos, needed;

	if (tree == NULL || (record == NULL && len != 0))
		return VLC_BTREE_ERR_PARAM;
	if (len > VLC_BTREE_VAR_MAX_RECORD)
		return VLC_BTREE_ERR_TOO_BIG;

	mutex_lock(&tree->lock);
	if (tree->record_size != 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_MODE;
	}
	if (tree->root_page == 0)
	{
		if ((err = pager_alloc_page(tree, &leaf_page)) != VLC_BTREE_OK)
		{
			mutex_unlock(&tree->lock);
			return err;
		}
		leaf_init(leaf_buf, 1, 0);
		leaf_var_place(leaf_buf, 0, key, record, (uint16_t)len);
		tree->root_page = leaf_page;
		tree->num_records = 1;
		if ((err = pager_write_page(tree, leaf_page, leaf_buf)) == VLC_BTREE_OK)
			err = pager_write_header(tree);
		mutex_unlock(&tree->lock);
		return err;
	}
	if ((err = tree_find_leaf(tree, key, &leaf_page, leaf_buf)) != VLC_BTREE_OK)
	{
		mutex_unlock(&tree->lock);
		return err;
	}
	num_keys = node_get_num_keys(leaf_buf);
	pos = leaf_var_lower_bound(leaf_buf, key);
	if (pos < num_keys && leaf_var_get_key(leaf_buf, pos) == key)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_DUPLICATE;
	}

	needed = (uint16_t)(len + LEAF_VAR_SLOT_SIZE);
	if (leaf_var_contig_free(leaf_buf) < needed && leaf_var_total_free(leaf_buf) >= needed)
		leaf_var_compact(leaf_buf);

	if (leaf_var_contig_free(leaf_buf) < needed)
	{
		err = leaf_var_split_and_insert(tree, leaf_page, leaf_buf, pos, key, record, (uint16_t)len, 0);
		if (err == VLC_BTREE_OK)
		{
			tree->num_records++;
			err = pager_write_header(tree);
		}
		mutex_unlock(&tree->lock);
		return err;
	}

	leaf_var_place(leaf_buf, pos, key, record, (uint16_t)len);
	if ((err = pager_write_page(tree, leaf_page, leaf_buf)) == VLC_BTREE_OK)
	{
		tree->num_records++;
		err = pager_write_header(tree);
	}
	mutex_unlock(&tree->lock);
	return err;
}

vlc_btree_err_t vlc_btree_find_var(vlc_btree_t *tree, int64_t key, void *out_record, uint32_t cap, uint32_t *out_len)
{
	uint8_t leaf_buf[VLC_BTREE_PAGE_SIZE];
	uint32_t leaf_page = 0;
	vlc_btree_err_t err;
	uint16_t num_keys, pos, len;
	if (tree == NULL || out_record == NULL || out_len == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&tree->lock);
	if (tree->record_size != 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_MODE;
	}
	if (tree->root_page == 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}
	if ((err = tree_find_leaf(tree, key, &leaf_page, leaf_buf)) != VLC_BTREE_OK)
	{
		mutex_unlock(&tree->lock);
		return err;
	}
	num_keys = node_get_num_keys(leaf_buf);
	pos = leaf_var_lower_bound(leaf_buf, key);
	if (pos >= num_keys || leaf_var_get_key(leaf_buf, pos) != key)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}
	len = leaf_var_get_len(leaf_buf, pos);
	if (cap < (uint32_t)len)
	{
		*out_len = len;
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_TOO_SMALL;
	}
	if (len > 0)
		memcpy(out_record, leaf_buf + leaf_var_get_off(leaf_buf, pos), len);
	*out_len = len;
	mutex_unlock(&tree->lock);
	return VLC_BTREE_OK;
}

vlc_btree_err_t vlc_btree_record_len(vlc_btree_t *tree, int64_t key, uint32_t *out_len)
{
	uint8_t leaf_buf[VLC_BTREE_PAGE_SIZE];
	uint32_t leaf_page = 0;
	vlc_btree_err_t err;
	uint16_t num_keys, pos;
	if (tree == NULL || out_len == NULL)
		return VLC_BTREE_ERR_PARAM;
	mutex_lock(&tree->lock);
	if (tree->root_page == 0)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}
	if ((err = tree_find_leaf(tree, key, &leaf_page, leaf_buf)) != VLC_BTREE_OK)
	{
		mutex_unlock(&tree->lock);
		return err;
	}
	num_keys = node_get_num_keys(leaf_buf);
	pos = (tree->record_size != 0) ? leaf_lower_bound(leaf_buf, tree->record_size, key)
								   : leaf_var_lower_bound(leaf_buf, key);
	if (pos >= num_keys)
	{
		mutex_unlock(&tree->lock);
		return VLC_BTREE_ERR_NOT_FOUND;
	}
	if (tree->record_size != 0)
	{
		if (leaf_get_key(leaf_buf, tree->record_size, pos) != key)
		{
			mutex_unlock(&tree->lock);
			return VLC_BTREE_ERR_NOT_FOUND;
		}
		*out_len = tree->record_size;
	}
	else
	{
		if (leaf_var_get_key(leaf_buf, pos) != key)
		{
			mutex_unlock(&tree->lock);
			return VLC_BTREE_ERR_NOT_FOUND;
		}
		*out_len = leaf_var_get_len(leaf_buf, pos);
	}
	mutex_unlock(&tree->lock);
	return VLC_BTREE_OK;
}

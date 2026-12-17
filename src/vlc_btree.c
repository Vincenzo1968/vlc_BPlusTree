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
#define VLC_BTREE_MAX_RECORD_SIZE (VLC_BTREE_PAGE_SIZE - 64U)

#define NODE_TYPE_INTERNAL 1U
#define NODE_TYPE_LEAF     2U
#define NODE_HEADER_SIZE   16U
#define KEY_SIZE           8U

struct vlc_btree {
    FILE *fp;
    vlc_mutex_t lock;
    uint32_t page_size;
    uint32_t root_page;
    uint32_t num_pages;
    uint32_t record_size;
    uint64_t num_records;
};

/* Prototipi funzioni statiche */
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

static uint16_t leaf_max_keys(uint32_t record_size);
static void leaf_init(uint8_t *page, uint8_t is_root, uint32_t parent_page);
static uint16_t node_get_num_keys(const uint8_t *page);
static void node_set_num_keys(uint8_t *page, uint16_t num_keys);
static int64_t leaf_get_key(const uint8_t *page, uint32_t record_size, uint16_t index);
static uint8_t *leaf_cell_ptr(uint8_t *page, uint32_t record_size, uint16_t index);
static const uint8_t *leaf_cell_cptr(const uint8_t *page, uint32_t record_size, uint16_t index);
static uint16_t leaf_lower_bound(const uint8_t *page, uint32_t record_size, int64_t key);

/* Definizioni funzioni statiche */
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
    buf[0] = (uint8_t)(val & 0xFFU);
    buf[1] = (uint8_t)((val >> 8) & 0xFFU);
    buf[2] = (uint8_t)((val >> 16) & 0xFFU);
    buf[3] = (uint8_t)((val >> 24) & 0xFFU);
}

static uint32_t read_u32_le(const uint8_t *buf)
{
    return ((uint32_t)buf[0]) |
           ((uint32_t)buf[1] << 8) |
           ((uint32_t)buf[2] << 16) |
           ((uint32_t)buf[3] << 24);
}

static void write_u64_le(uint8_t *buf, uint64_t val)
{
    buf[0] = (uint8_t)(val & 0xFFULL);
    buf[1] = (uint8_t)((val >> 8) & 0xFFULL);
    buf[2] = (uint8_t)((val >> 16) & 0xFFULL);
    buf[3] = (uint8_t)((val >> 24) & 0xFFULL);
    buf[4] = (uint8_t)((val >> 32) & 0xFFULL);
    buf[5] = (uint8_t)((val >> 40) & 0xFFULL);
    buf[6] = (uint8_t)((val >> 48) & 0xFFULL);
    buf[7] = (uint8_t)((val >> 56) & 0xFFULL);
}

static uint64_t read_u64_le(const uint8_t *buf)
{
    return ((uint64_t)buf[0]) |
           ((uint64_t)buf[1] << 8) |
           ((uint64_t)buf[2] << 16) |
           ((uint64_t)buf[3] << 24) |
           ((uint64_t)buf[4] << 32) |
           ((uint64_t)buf[5] << 40) |
           ((uint64_t)buf[6] << 48) |
           ((uint64_t)buf[7] << 56);
}

static void write_i64_le(uint8_t *buf, int64_t val)
{
    write_u64_le(buf, (uint64_t)val);
}

static int64_t read_i64_le(const uint8_t *buf)
{
    return (int64_t)read_u64_le(buf);
}

static vlc_btree_err_t pager_write_page(vlc_btree_t *tree, uint32_t page_num, const uint8_t *buf)
{
    long offset = (long)page_num * (long)VLC_BTREE_PAGE_SIZE;

    if (fseek(tree->fp, offset, SEEK_SET) != 0) {
        return VLC_BTREE_ERR_IO;
    }
    if (fwrite(buf, 1, VLC_BTREE_PAGE_SIZE, tree->fp) != VLC_BTREE_PAGE_SIZE) {
        return VLC_BTREE_ERR_IO;
    }
    if (fflush(tree->fp) != 0) {
        return VLC_BTREE_ERR_IO;
    }
    return VLC_BTREE_OK;
}

static vlc_btree_err_t pager_read_page(vlc_btree_t *tree, uint32_t page_num, uint8_t *buf)
{
    long offset = (long)page_num * (long)VLC_BTREE_PAGE_SIZE;

    if (fseek(tree->fp, offset, SEEK_SET) != 0) {
        return VLC_BTREE_ERR_IO;
    }
    if (fread(buf, 1, VLC_BTREE_PAGE_SIZE, tree->fp) != VLC_BTREE_PAGE_SIZE) {
        return VLC_BTREE_ERR_IO;
    }
    return VLC_BTREE_OK;
}

static vlc_btree_err_t pager_write_header(vlc_btree_t *tree)
{
    uint8_t page[VLC_BTREE_PAGE_SIZE];

    memset(page, 0, sizeof(page));
    memcpy(page, VLC_BTREE_MAGIC, VLC_BTREE_MAGIC_LEN);
    write_u32_le(page + 8, tree->page_size);
    write_u32_le(page + 12, tree->root_page);
    write_u32_le(page + 16, tree->num_pages);
    write_u32_le(page + 20, tree->record_size);
    write_u64_le(page + 24, tree->num_records);

    return pager_write_page(tree, 0, page);
}

static vlc_btree_err_t pager_read_header(vlc_btree_t *tree)
{
    uint8_t page[VLC_BTREE_PAGE_SIZE];
    vlc_btree_err_t err = pager_read_page(tree, 0, page);

    if (err != VLC_BTREE_OK) {
        return err;
    }
    if (memcmp(page, VLC_BTREE_MAGIC, VLC_BTREE_MAGIC_LEN) != 0) {
        return VLC_BTREE_ERR_FORMAT;
    }

    tree->page_size = read_u32_le(page + 8);
    if (tree->page_size != VLC_BTREE_PAGE_SIZE) {
        return VLC_BTREE_ERR_FORMAT;
    }

    tree->root_page = read_u32_le(page + 12);
    tree->num_pages = read_u32_le(page + 16);
    tree->record_size = read_u32_le(page + 20);
    tree->num_records = read_u64_le(page + 24);

    if (tree->record_size == 0 || tree->record_size > VLC_BTREE_MAX_RECORD_SIZE) {
        return VLC_BTREE_ERR_FORMAT;
    }

    return VLC_BTREE_OK;
}

static vlc_btree_err_t pager_alloc_page(vlc_btree_t *tree, uint32_t *out_page_num)
{
    uint8_t zero_page[VLC_BTREE_PAGE_SIZE];
    uint32_t new_page = tree->num_pages;
    vlc_btree_err_t err;

    memset(zero_page, 0, sizeof(zero_page));
    err = pager_write_page(tree, new_page, zero_page);
    if (err != VLC_BTREE_OK) {
        return err;
    }

    tree->num_pages++;
    *out_page_num = new_page;
    return VLC_BTREE_OK;
}

static uint16_t leaf_max_keys(uint32_t record_size)
{
    uint32_t cell_size = KEY_SIZE + record_size;
    return (uint16_t)((VLC_BTREE_PAGE_SIZE - NODE_HEADER_SIZE) / cell_size);
}

static void leaf_init(uint8_t *page, uint8_t is_root, uint32_t parent_page)
{
    memset(page, 0, VLC_BTREE_PAGE_SIZE);
    page[0] = (uint8_t)NODE_TYPE_LEAF;
    page[1] = is_root;
    write_u16_le(page + 2, 0);
    write_u32_le(page + 4, parent_page);
    write_u32_le(page + 8, 0);
    write_u32_le(page + 12, 0);
}

static uint16_t node_get_num_keys(const uint8_t *page)
{
    return read_u16_le(page + 2);
}

static void node_set_num_keys(uint8_t *page, uint16_t num_keys)
{
    write_u16_le(page + 2, num_keys);
}

static uint8_t *leaf_cell_ptr(uint8_t *page, uint32_t record_size, uint16_t index)
{
    size_t cell_size = (size_t)KEY_SIZE + (size_t)record_size;
    return page + NODE_HEADER_SIZE + ((size_t)index * cell_size);
}

static const uint8_t *leaf_cell_cptr(const uint8_t *page, uint32_t record_size, uint16_t index)
{
    size_t cell_size = (size_t)KEY_SIZE + (size_t)record_size;
    return page + NODE_HEADER_SIZE + ((size_t)index * cell_size);
}

static int64_t leaf_get_key(const uint8_t *page, uint32_t record_size, uint16_t index)
{
    return read_i64_le(leaf_cell_cptr(page, record_size, index));
}

static uint16_t leaf_lower_bound(const uint8_t *page, uint32_t record_size, int64_t key)
{
    uint16_t low = 0;
    uint16_t high = node_get_num_keys(page);

    while (low < high) {
        uint16_t mid = (uint16_t)(low + ((high - low) / 2U));
        int64_t mid_key = leaf_get_key(page, record_size, mid);
        if (mid_key < key) {
            low = (uint16_t)(mid + 1U);
        } else {
            high = mid;
        }
    }
    return low;
}

/* Funzioni pubbliche */
const char *vlc_btree_GetVersion(void)
{
    return PACKAGE_VERSION;
}

vlc_btree_err_t vlc_btree_open(vlc_btree_t **out_tree, const char *path, uint32_t record_size)
{
    vlc_btree_t *tree = NULL;
    vlc_btree_err_t err = VLC_BTREE_OK;
    long file_size = 0;

    if (out_tree == NULL || path == NULL) {
        return VLC_BTREE_ERR_PARAM;
    }
    *out_tree = NULL;

    tree = (vlc_btree_t *)calloc(1, sizeof(vlc_btree_t));
    if (tree == NULL) {
        return VLC_BTREE_ERR_NOMEM;
    }

    if (mutex_init(&tree->lock) != 0) {
        free(tree);
        return VLC_BTREE_ERR_NOMEM;
    }

    tree->fp = fopen(path, "r+b");
    if (tree->fp == NULL) {
        if (record_size == 0 || record_size > VLC_BTREE_MAX_RECORD_SIZE) {
            mutex_destroy(&tree->lock);
            free(tree);
            return VLC_BTREE_ERR_PARAM;
        }
        tree->fp = fopen(path, "w+b");
        if (tree->fp == NULL) {
            mutex_destroy(&tree->lock);
            free(tree);
            return VLC_BTREE_ERR_IO;
        }
        tree->page_size = VLC_BTREE_PAGE_SIZE;
        tree->root_page = 0;
        tree->num_pages = 1;
        tree->record_size = record_size;
        tree->num_records = 0;

        err = pager_write_header(tree);
        if (err != VLC_BTREE_OK) {
            fclose(tree->fp);
            mutex_destroy(&tree->lock);
            free(tree);
            return err;
        }
    } else {
        if (fseek(tree->fp, 0, SEEK_END) != 0) {
            fclose(tree->fp);
            mutex_destroy(&tree->lock);
            free(tree);
            return VLC_BTREE_ERR_IO;
        }
        file_size = ftell(tree->fp);
        if (file_size < (long)VLC_BTREE_PAGE_SIZE) {
            fclose(tree->fp);
            mutex_destroy(&tree->lock);
            free(tree);
            return VLC_BTREE_ERR_FORMAT;
        }

        err = pager_read_header(tree);
        if (err != VLC_BTREE_OK) {
            fclose(tree->fp);
            mutex_destroy(&tree->lock);
            free(tree);
            return err;
        }
        if (record_size != 0 && record_size != tree->record_size) {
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
    if (tree == NULL) {
        return;
    }
    mutex_lock(&tree->lock);
    if (tree->fp != NULL) {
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
    if (tree == NULL || out_stats == NULL) {
        return VLC_BTREE_ERR_PARAM;
    }
    mutex_lock(&tree->lock);
    out_stats->page_size = tree->page_size;
    out_stats->root_page = tree->root_page;
    out_stats->num_pages = tree->num_pages;
    out_stats->record_size = tree->record_size;
    out_stats->num_records = tree->num_records;
    mutex_unlock(&tree->lock);
    return VLC_BTREE_OK;
}

vlc_btree_err_t vlc_btree_insert(vlc_btree_t *tree, int64_t key, const void *record)
{
    uint8_t page[VLC_BTREE_PAGE_SIZE];
    vlc_btree_err_t err;
    uint16_t num_keys;
    uint16_t max_keys;
    uint16_t pos;
    size_t cell_size;

    if (tree == NULL || record == NULL) {
        return VLC_BTREE_ERR_PARAM;
    }

    mutex_lock(&tree->lock);

    if (tree->root_page == 0) {
        uint32_t new_root = 0;
        err = pager_alloc_page(tree, &new_root);
        if (err != VLC_BTREE_OK) {
            mutex_unlock(&tree->lock);
            return err;
        }
        leaf_init(page, 1, 0);
        tree->root_page = new_root;
    } else {
        err = pager_read_page(tree, tree->root_page, page);
        if (err != VLC_BTREE_OK) {
            mutex_unlock(&tree->lock);
            return err;
        }
    }

    if (page[0] != NODE_TYPE_LEAF) {
        mutex_unlock(&tree->lock);
        return VLC_BTREE_ERR_FORMAT;
    }

    num_keys = node_get_num_keys(page);
    max_keys = leaf_max_keys(tree->record_size);
    pos = leaf_lower_bound(page, tree->record_size, key);

    if (pos < num_keys && leaf_get_key(page, tree->record_size, pos) == key) {
        mutex_unlock(&tree->lock);
        return VLC_BTREE_ERR_DUPLICATE;
    }

    if (num_keys >= max_keys) {
        mutex_unlock(&tree->lock);
        return VLC_BTREE_ERR_FULL;
    }

    cell_size = (size_t)KEY_SIZE + (size_t)tree->record_size;
    if (pos < num_keys) {
        uint8_t *src = leaf_cell_ptr(page, tree->record_size, pos);
        uint8_t *dst = leaf_cell_ptr(page, tree->record_size, (uint16_t)(pos + 1U));
        memmove(dst, src, (size_t)(num_keys - pos) * cell_size);
    }

    write_i64_le(leaf_cell_ptr(page, tree->record_size, pos), key);
    memcpy(leaf_cell_ptr(page, tree->record_size, pos) + KEY_SIZE, record, tree->record_size);
    node_set_num_keys(page, (uint16_t)(num_keys + 1U));

    err = pager_write_page(tree, tree->root_page, page);
    if (err != VLC_BTREE_OK) {
        mutex_unlock(&tree->lock);
        return err;
    }

    tree->num_records++;
    err = pager_write_header(tree);
    mutex_unlock(&tree->lock);
    return err;
}

vlc_btree_err_t vlc_btree_find(vlc_btree_t *tree, int64_t key, void *out_record)
{
    uint8_t page[VLC_BTREE_PAGE_SIZE];
    vlc_btree_err_t err;
    uint16_t num_keys;
    uint16_t pos;

    if (tree == NULL || out_record == NULL) {
        return VLC_BTREE_ERR_PARAM;
    }

    mutex_lock(&tree->lock);

    if (tree->root_page == 0) {
        mutex_unlock(&tree->lock);
        return VLC_BTREE_ERR_NOT_FOUND;
    }

    err = pager_read_page(tree, tree->root_page, page);
    if (err != VLC_BTREE_OK) {
        mutex_unlock(&tree->lock);
        return err;
    }

    if (page[0] != NODE_TYPE_LEAF) {
        mutex_unlock(&tree->lock);
        return VLC_BTREE_ERR_FORMAT;
    }

    num_keys = node_get_num_keys(page);
    pos = leaf_lower_bound(page, tree->record_size, key);

    if (pos >= num_keys || leaf_get_key(page, tree->record_size, pos) != key) {
        mutex_unlock(&tree->lock);
        return VLC_BTREE_ERR_NOT_FOUND;
    }

    memcpy(out_record, leaf_cell_cptr(page, tree->record_size, pos) + KEY_SIZE, tree->record_size);
    mutex_unlock(&tree->lock);
    return VLC_BTREE_OK;
}

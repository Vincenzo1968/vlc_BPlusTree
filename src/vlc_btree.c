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

static void write_u32_le(uint8_t *buf, uint32_t val);
static uint32_t read_u32_le(const uint8_t *buf);
static void write_u64_le(uint8_t *buf, uint64_t val);
static uint64_t read_u64_le(const uint8_t *buf);

static vlc_btree_err_t pager_write_page(vlc_btree_t *tree, uint32_t page_num, const uint8_t *buf);
static vlc_btree_err_t pager_read_page(vlc_btree_t *tree, uint32_t page_num, uint8_t *buf);
static vlc_btree_err_t pager_write_header(vlc_btree_t *tree);
static vlc_btree_err_t pager_read_header(vlc_btree_t *tree);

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

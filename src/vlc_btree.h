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
extern "C" {
#endif

#define VLC_BTREE_PAGE_SIZE 4096U

typedef enum {
    VLC_BTREE_OK = 0,
    VLC_BTREE_ERR_PARAM = -1,
    VLC_BTREE_ERR_NOMEM = -2,
    VLC_BTREE_ERR_IO = -3,
    VLC_BTREE_ERR_FORMAT = -4,
    VLC_BTREE_ERR_NOT_FOUND = -5,
    VLC_BTREE_ERR_DUPLICATE = -6
} vlc_btree_err_t;

typedef struct vlc_btree vlc_btree_t;

typedef struct {
    uint32_t page_size;
    uint32_t root_page;
    uint32_t num_pages;
    uint32_t free_pages;
    uint32_t record_size;
    uint64_t num_records;
} vlc_btree_stats_t;

VLC_BTREE_API const char *vlc_btree_GetVersion(void);

VLC_BTREE_API vlc_btree_err_t vlc_btree_open(
    vlc_btree_t **out_tree,
    const char *path,
    uint32_t record_size
);

VLC_BTREE_API void vlc_btree_close(vlc_btree_t *tree);

VLC_BTREE_API vlc_btree_err_t vlc_btree_get_stats(
    vlc_btree_t *tree,
    vlc_btree_stats_t *out_stats
);

VLC_BTREE_API vlc_btree_err_t vlc_btree_insert(
    vlc_btree_t *tree,
    int64_t key,
    const void *record
);

VLC_BTREE_API vlc_btree_err_t vlc_btree_find(
    vlc_btree_t *tree,
    int64_t key,
    void *out_record
);

VLC_BTREE_API vlc_btree_err_t vlc_btree_delete(
    vlc_btree_t *tree,
    int64_t key
);

#ifdef __cplusplus
}
#endif

#endif /* VLC_BTREE_H */

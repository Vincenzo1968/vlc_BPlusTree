#include <stdio.h>
#include <string.h>
#include "vlc_btree.h"

typedef struct { char payload[64]; } record64_t;

int main(void)
{
    vlc_btree_t *tree = NULL;
    vlc_btree_stats_t stats;
    record64_t rec;
    int64_t i;
    const int64_t N = 3000;
    remove("test_step4.db");
    if (vlc_btree_open(&tree, "test_step4.db", sizeof(record64_t)) != VLC_BTREE_OK) return 1;
    for (i = 0; i < N; i++) {
        int64_t k = (i * 7919) % N;
        memset(&rec, 0, sizeof(rec));
        snprintf(rec.payload, sizeof(rec.payload), "Val_%lld", (long long)k);
        if (vlc_btree_insert(tree, k, &rec) != VLC_BTREE_OK) return 1;
    }
    vlc_btree_get_stats(tree, &stats);
    printf("1) Dopo %llu insert: pagine=%u, libere=%u, radice=%u\n", (unsigned long long)stats.num_records, stats.num_pages, stats.free_pages, stats.root_page);
    for (i = 0; i < N; i += 2) {
        if (vlc_btree_delete(tree, i) != VLC_BTREE_OK) { fprintf(stderr, "Errore delete %lld\n", (long long)i); return 1; }
    }
    vlc_btree_get_stats(tree, &stats);
    printf("2) Dopo delete pari: record=%llu, pagine=%u, libere=%u\n", (unsigned long long)stats.num_records, stats.num_pages, stats.free_pages);
    for (i = 0; i < N; i++) {
        vlc_btree_err_t e = vlc_btree_find(tree, i, &rec);
        if ((i % 2 == 0 && e != VLC_BTREE_ERR_NOT_FOUND) || (i % 2 != 0 && e != VLC_BTREE_OK)) return 1;
    }
    for (i = 1; i < N; i += 2) {
        if (vlc_btree_delete(tree, i) != VLC_BTREE_OK) return 1;
    }
    vlc_btree_get_stats(tree, &stats);
    printf("3) Albero svuotato: record=%llu, pagine=%u, libere=%u, radice=%u\n", (unsigned long long)stats.num_records, stats.num_pages, stats.free_pages, stats.root_page);
    vlc_btree_close(tree);
    remove("test_step4.db");
    return 0;
}

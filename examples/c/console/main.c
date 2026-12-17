#include <stdio.h>
#include <string.h>
#include "vlc_btree.h"

typedef struct {
    char payload[64];
} record64_t;

int main(void)
{
    vlc_btree_t *tree = NULL;
    vlc_btree_stats_t stats;
    record64_t rec;
    int64_t i;
    const int64_t N = 2500;
    remove("test_step3.db");
    if (vlc_btree_open(&tree, "test_step3.db", sizeof(record64_t)) != VLC_BTREE_OK) return 1;
    for (i = 0; i < N; i++) {
        int64_t k = (i * 7919) % N;
        memset(&rec, 0, sizeof(rec));
        snprintf(rec.payload, sizeof(rec.payload), "Record_%lld", (long long)k);
        if (vlc_btree_insert(tree, k, &rec) != VLC_BTREE_OK) { vlc_btree_close(tree); return 1; }
    }
    vlc_btree_get_stats(tree, &stats);
    printf("Inseriti %llu record su %u pagine (radice = pagina %u)\n",
           (unsigned long long)stats.num_records, stats.num_pages, stats.root_page);
    for (i = 0; i < N; i++) {
        char atteso[64];
        memset(&rec, 0, sizeof(rec));
        snprintf(atteso, sizeof(atteso), "Record_%lld", (long long)i);
        if (vlc_btree_find(tree, i, &rec) != VLC_BTREE_OK || strcmp(rec.payload, atteso) != 0) {
            vlc_btree_close(tree); return 1;
        }
    }
    printf("Verifica completa di tutti i %lld record superata!\n", (long long)N);
    vlc_btree_close(tree);
    remove("test_step3.db");
    return 0;
}

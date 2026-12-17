#include <stdio.h>
#include "vlc_btree.h"

int main(void)
{
    vlc_btree_t *tree = NULL;
    vlc_btree_stats_t stats;
    vlc_btree_err_t err;

    printf("libvlcbtree versione (da config.h): %s\n", vlc_btree_GetVersion());

    err = vlc_btree_open(&tree, "test_step1.db", 64);
    if (err != VLC_BTREE_OK) {
        fprintf(stderr, "Errore apertura db: %d\n", (int)err);
        return 1;
    }

    err = vlc_btree_get_stats(tree, &stats);
    if (err == VLC_BTREE_OK) {
        printf("File aperto correttamente:\n");
        printf("  Dimensione pagina : %u byte\n", stats.page_size);
        printf("  Pagina radice     : %u\n", stats.root_page);
        printf("  Pagine totali     : %u\n", stats.num_pages);
        printf("  Dimensione record : %u byte\n", stats.record_size);
        printf("  Record totali     : %llu\n", (unsigned long long)stats.num_records);
    }

    vlc_btree_close(tree);
    return 0;
}

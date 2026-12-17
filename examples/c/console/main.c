#include <stdio.h>
#include <string.h>
#include "vlc_btree.h"

typedef struct {
    char nome[32];
    char citta[32];
} persona_t;

int main(void)
{
    vlc_btree_t *tree = NULL;
    vlc_btree_err_t err;
    int64_t chiavi[5] = {30, 10, 50, 20, 40};
    persona_t p;
    size_t i;

    remove("test_step2.db");

    err = vlc_btree_open(&tree, "test_step2.db", sizeof(persona_t));
    if (err != VLC_BTREE_OK) {
        fprintf(stderr, "Errore apertura: %d\n", (int)err);
        return 1;
    }

    for (i = 0; i < 5; i++) {
        memset(&p, 0, sizeof(p));
        snprintf(p.nome, sizeof(p.nome), "Utente_%lld", (long long)chiavi[i]);
        snprintf(p.citta, sizeof(p.citta), "Palermo");
        err = vlc_btree_insert(tree, chiavi[i], &p);
        printf("Insert chiave %lld -> esito %d\n", (long long)chiavi[i], (int)err);
    }

    err = vlc_btree_insert(tree, 20, &p);
    printf("Insert duplicato 20 -> esito %d (atteso %d)\n", (int)err, (int)VLC_BTREE_ERR_DUPLICATE);

    vlc_btree_close(tree);

    err = vlc_btree_open(&tree, "test_step2.db", 0);
    if (err != VLC_BTREE_OK) {
        fprintf(stderr, "Errore riapertura: %d\n", (int)err);
        return 1;
    }

    memset(&p, 0, sizeof(p));
    if (vlc_btree_find(tree, 20, &p) == VLC_BTREE_OK) {
        printf("Trovato chiave 20 su disco: %s (%s)\n", p.nome, p.citta);
    }

    if (vlc_btree_find(tree, 99, &p) == VLC_BTREE_ERR_NOT_FOUND) {
        printf("Chiave 99 correttamente non trovata.\n");
    }

    vlc_btree_close(tree);
    remove("test_step2.db");
    return 0;
}

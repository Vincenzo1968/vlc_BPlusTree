#include <vlc_btree.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
	vlc_btree_t *t = NULL;
	uint8_t buf[512], out[512];
	uint32_t len = 0;
	int i;

	remove("varlen_demo.db");
	if (vlc_btree_open(&t, "varlen_demo.db", 0) != VLC_BTREE_OK)
		return 1;

	// Insert 20 records with variable sizes
	for (i = 1; i <= 20; i++)
	{
		uint32_t L = 20 + (uint32_t)(i % 5) * 15;
		memset(buf, 'A' + (i % 26), L);
		if (vlc_btree_insert_var(t, i * 10, buf, L) != VLC_BTREE_OK)
			return 2;
	}

	printf("Inserted 20 records\n");

	// Find and verify
	for (i = 1; i <= 20; i++)
	{
		uint32_t L = 20 + (uint32_t)(i % 5) * 15;
		if (vlc_btree_find_var(t, i * 10, out, sizeof(out), &len) != VLC_BTREE_OK || len != L)
			return 3;
	}

	printf("All records found and verified\n");

	// Update some records
	for (i = 1; i <= 10; i++)
	{
		uint32_t L = 30 + (uint32_t)(i % 3) * 10;
		memset(buf, 'X' + (i % 10), L);
		if (vlc_btree_update_var(t, i * 10, buf, L) != VLC_BTREE_OK)
			return 4;
	}

	printf("Updated 10 records\n");

	// Delete some records
	for (i = 1; i <= 5; i++)
	{
		if (vlc_btree_delete(t, i * 10) != VLC_BTREE_OK)
			return 5;
	}

	printf("Deleted 5 records\n");

	// Stats
	{
		vlc_btree_stats_t s;
		vlc_btree_get_stats(t, &s);
		printf("Records: %llu, Pages: %u, Free: %u\n",
			   (unsigned long long)s.num_records, s.num_pages, s.free_pages);
	}

	vlc_btree_close(t);
	remove("varlen_demo.db");
	puts("VARLEN DEMO OK");
	return 0;
}

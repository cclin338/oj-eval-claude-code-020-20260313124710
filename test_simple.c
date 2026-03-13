#include <stdio.h>
#include <stdlib.h>
#include "buddy.h"

int main() {
    // Simple test for Phase 8B scenario
    void *p = malloc(16 * 4 * 1024);  // 16 pages
    init_page(p, 16);

    printf("Initial state:\n");
    for (int i = 1; i <= 5; i++) {
        printf("  Rank %d: %d free blocks\n", i, query_page_counts(i));
    }

    // Allocate all pages
    void *pages[16];
    for (int i = 0; i < 16; i++) {
        pages[i] = alloc_pages(1);
        printf("Allocated page %d at %p\n", i, pages[i]);
    }

    printf("\nAfter all alloc:\n");
    for (int i = 1; i <= 5; i++) {
        printf("  Rank %d: %d free blocks\n", i, query_page_counts(i));
    }

    // Free every other page (even indices: 0, 2, 4, ...)
    printf("\nFreeing even pages:\n");
    for (int i = 0; i < 16; i += 2) {
        return_pages(pages[i]);
        printf("Freed page %d, rank 1 count: %d\n", i, query_page_counts(1));
    }

    // Free alternate pages (odd indices: 1, 3, 5, ...)
    // These should merge with their even buddies
    printf("\nFreeing odd pages (should merge):\n");
    for (int i = 1; i < 16; i += 2) {
        int before = query_page_counts(1);
        return_pages(pages[i]);
        int after = query_page_counts(1);
        printf("Freed page %d, rank 1 count: %d -> %d (expected decrease)\n",
               i, before, after);
        if (after >= before) {
            printf("ERROR: Expected count to decrease!\n");
        }
    }

    printf("\nFinal state:\n");
    for (int i = 1; i <= 5; i++) {
        printf("  Rank %d: %d free blocks\n", i, query_page_counts(i));
    }

    return 0;
}

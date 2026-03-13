#include <stdio.h>
#include <stdlib.h>
#include "buddy.h"

#define MAXRANK (16)
#define TESTSIZE (128)
#define MAXRANK0PAGE (TESTSIZE * 1024 / 4)

int main() {
    void *p = malloc(TESTSIZE * sizeof(char) * 1024 * 1024);
    init_page(p, MAXRANK0PAGE);

    printf("Phase 8B: mixed 2\n");
    printf("MAXRANK0PAGE = %d\n", MAXRANK0PAGE);

    // Allocate all pages
    printf("Allocating all pages...\n");
    void *q = p;
    for (int pgIdx = 0; pgIdx < MAXRANK0PAGE; pgIdx++, q = q + 1024 * 4) {
        void *r = alloc_pages(1);
        if (pgIdx < 5 || pgIdx >= MAXRANK0PAGE - 5) {
            printf("  Allocated page %d at %p\n", pgIdx, r);
        } else if (pgIdx == 5) {
            printf("  ...\n");
        }
    }

    printf("\nFreeing every other page (even indices)...\n");
    q = p;
    int freeCnt = 0;
    int iterations = 0;
    const int MAX_ITERATIONS = 100;

    for (int pgIdx = 0; pgIdx < MAXRANK0PAGE; pgIdx += 2, q = q + 1024 * 4 * 2) {
        return_pages(q);
        freeCnt += 1;
        int count = query_page_counts(1);

        if (iterations < 10 || iterations % 1000 == 0) {
            printf("  Freed page %d, freeCnt=%d, actual count=%d\n", pgIdx, freeCnt, count);
        }

        if (count != freeCnt) {
            printf("ERROR: Expected freeCnt=%d but got %d\n", freeCnt, count);
            if (iterations > MAX_ITERATIONS) {
                printf("Stopping after %d iterations to prevent hang\n", iterations);
                return 1;
            }
        }
        iterations++;
    }

    printf("\nFreeCnt after first loop: %d\n", freeCnt);
    printf("Actual rank 1 count: %d\n", query_page_counts(1));

    printf("\nFreeing alternate pages (odd indices, should merge)...\n");
    q = p + 1024 * 4;
    iterations = 0;

    for (int pgIdx = 0; pgIdx < MAXRANK0PAGE; pgIdx += 2, q = q + 1024 * 4 * 2) {
        return_pages(q);
        freeCnt -= 1;
        int count = query_page_counts(1);

        if (iterations < 10 || iterations % 1000 == 0) {
            printf("  Freed page %d, freeCnt=%d, actual count=%d\n", pgIdx + 1, freeCnt, count);
        }

        if (count != freeCnt) {
            printf("ERROR: Expected freeCnt=%d but got %d\n", freeCnt, count);
            if (iterations > MAX_ITERATIONS) {
                printf("Stopping after %d iterations to prevent hang\n", iterations);
                return 1;
            }
        }
        iterations++;
    }

    printf("\nFinal freeCnt: %d\n", freeCnt);
    printf("Final rank 1 count: %d\n", query_page_counts(1));

    return 0;
}

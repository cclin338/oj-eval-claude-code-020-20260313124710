#include "buddy.h"
#define NULL ((void *)0)

#define MAXRANK 16
#define PAGE_SIZE (4 * 1024)  // 4KB

// Free list structure for each rank
typedef struct free_node {
    struct free_node *next;
} free_node_t;

// Global variables
static void *base_addr = NULL;
static int total_pages = 0;
static free_node_t *free_lists[MAXRANK + 1];  // free_lists[1] to free_lists[16]
static char *page_status = NULL;  // Status for each 4KB page:
                                   // > 0: rank when allocated
                                   // 0: free or part of larger free block
                                   // -rank: first page of free block with rank 'rank'

// Helper functions
static inline int is_valid_rank(int rank) {
    return rank >= 1 && rank <= MAXRANK;
}

static inline void *page_to_addr(int page_idx) {
    return base_addr + page_idx * PAGE_SIZE;
}

static inline int addr_to_page(void *p) {
    return ((char *)p - (char *)base_addr) / PAGE_SIZE;
}

static inline int rank_to_pages(int rank) {
    return 1 << (rank - 1);  // 2^(rank-1)
}

// Check if address is valid and aligned
static inline int is_valid_addr(void *p) {
    if (p == NULL) return 0;
    if (p < base_addr || p >= base_addr + total_pages * PAGE_SIZE) return 0;
    if (((char *)p - (char *)base_addr) % PAGE_SIZE != 0) return 0;
    return 1;
}

// Get buddy page index for a block
static inline int get_buddy_page(int page_idx, int rank) {
    int pages = rank_to_pages(rank);
    return page_idx ^ pages;
}

int init_page(void *p, int pgcount) {
    if (p == NULL || pgcount <= 0) return -EINVAL;

    base_addr = p;
    total_pages = pgcount;

    // Initialize free lists
    for (int i = 0; i <= MAXRANK; i++) {
        free_lists[i] = NULL;
    }

    // Allocate status array (static for simplicity)
    static char status_storage[128 * 1024 / 4];  // Max pages
    page_status = status_storage;

    for (int i = 0; i < total_pages; i++) {
        page_status[i] = 0;
    }

    // Build initial free list by breaking down the memory
    int remaining = pgcount;
    int page_idx = 0;

    for (int rank = MAXRANK; rank >= 1 && remaining > 0; rank--) {
        int pages_per_block = rank_to_pages(rank);
        while (remaining >= pages_per_block) {
            // Add block to free list
            free_node_t *node = (free_node_t *)page_to_addr(page_idx);
            node->next = free_lists[rank];
            free_lists[rank] = node;

            // Mark first page with negative rank to indicate free block
            page_status[page_idx] = -rank;

            page_idx += pages_per_block;
            remaining -= pages_per_block;
        }
    }

    return OK;
}

void *alloc_pages(int rank) {
    if (!is_valid_rank(rank)) {
        return ERR_PTR(-EINVAL);
    }

    // Find the smallest available block >= rank
    int alloc_rank = rank;
    while (alloc_rank <= MAXRANK && free_lists[alloc_rank] == NULL) {
        alloc_rank++;
    }

    if (alloc_rank > MAXRANK) {
        return ERR_PTR(-ENOSPC);
    }

    // Remove block from free list
    free_node_t *block = free_lists[alloc_rank];
    free_lists[alloc_rank] = block->next;

    int block_page = addr_to_page(block);
    page_status[block_page] = 0;  // Clear the marker

    // Split larger block if necessary
    while (alloc_rank > rank) {
        alloc_rank--;
        int pages = rank_to_pages(alloc_rank);

        // Split: second half goes to free list
        void *buddy = (char *)block + pages * PAGE_SIZE;
        int buddy_page = addr_to_page(buddy);

        free_node_t *buddy_node = (free_node_t *)buddy;
        buddy_node->next = free_lists[alloc_rank];
        free_lists[alloc_rank] = buddy_node;

        // Mark buddy as free
        page_status[buddy_page] = -alloc_rank;
    }

    // Mark pages as allocated with this rank
    int page_idx = addr_to_page(block);
    int num_pages = rank_to_pages(rank);
    for (int i = 0; i < num_pages; i++) {
        page_status[page_idx + i] = rank;
    }

    return (void *)block;
}

int return_pages(void *p) {
    if (!is_valid_addr(p)) {
        return -EINVAL;
    }

    int page_idx = addr_to_page(p);
    int rank = page_status[page_idx];

    // Check if this page is actually allocated
    if (rank <= 0) {
        return -EINVAL;
    }

    // Verify this is the start of an allocated block
    int num_pages = rank_to_pages(rank);
    for (int i = 0; i < num_pages; i++) {
        if (page_status[page_idx + i] != rank) {
            return -EINVAL;
        }
    }

    // Mark pages as free
    for (int i = 0; i < num_pages; i++) {
        page_status[page_idx + i] = 0;
    }

    // Try to merge with buddy
    while (rank < MAXRANK) {
        int pages = rank_to_pages(rank);
        int buddy_page = get_buddy_page(page_idx, rank);

        // Check if buddy is within bounds and properly aligned
        if (buddy_page < 0 || buddy_page + pages > total_pages) {
            break;
        }

        // Check if buddy is free and marked as a free block of the same rank
        if (page_status[buddy_page] != -rank) {
            break;  // Buddy not free at this rank
        }

        // Remove buddy from free list
        void *buddy_addr = page_to_addr(buddy_page);
        free_node_t **prev_ptr = &free_lists[rank];
        free_node_t *curr = free_lists[rank];
        int found = 0;

        while (curr != NULL) {
            if (curr == buddy_addr) {
                *prev_ptr = curr->next;
                found = 1;
                break;
            }
            prev_ptr = &curr->next;
            curr = curr->next;
        }

        if (!found) {
            break;  // Buddy not in free list
        }

        // Clear buddy marker
        page_status[buddy_page] = 0;

        // Merge: use the lower address
        if (buddy_page < page_idx) {
            page_idx = buddy_page;
            p = buddy_addr;
        }

        rank++;
    }

    // Add merged block to free list
    free_node_t *node = (free_node_t *)p;
    node->next = free_lists[rank];
    free_lists[rank] = node;

    // Mark as free block
    page_status[page_idx] = -rank;

    return OK;
}

int query_ranks(void *p) {
    if (!is_valid_addr(p)) {
        return -EINVAL;
    }

    int page_idx = addr_to_page(p);
    int status = page_status[page_idx];

    if (status > 0) {
        // Page is allocated
        return status;
    }

    if (status < 0) {
        // This is the start of a free block
        return -status;
    }

    // status == 0: page is free but not the start of a block
    // Need to find which free block it belongs to
    for (int r = MAXRANK; r >= 1; r--) {
        int pages = rank_to_pages(r);
        int block_start = (page_idx / pages) * pages;

        if (page_status[block_start] == -r) {
            // Found the free block this page belongs to
            return r;
        }
    }

    return -EINVAL;
}

int query_page_counts(int rank) {
    if (!is_valid_rank(rank)) {
        return -EINVAL;
    }

    int count = 0;
    free_node_t *curr = free_lists[rank];
    while (curr != NULL) {
        count++;
        curr = curr->next;
    }

    return count;
}

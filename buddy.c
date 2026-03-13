#include "buddy.h"
#define NULL ((void *)0)

#define MAXRANK 16
#define PAGE_SIZE (4 * 1024)

// Doubly-linked free list node for O(1) removal
typedef struct free_node {
    struct free_node *next;
    struct free_node *prev;
} free_node_t;

static void *base_addr = NULL;
static int total_pages = 0;
static free_node_t *free_lists[MAXRANK + 1];
static char *page_ranks = NULL;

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
    return 1 << (rank - 1);
}

static inline int is_valid_addr(void *p) {
    if (p == NULL) return 0;
    if (p < base_addr || p >= base_addr + total_pages * PAGE_SIZE) return 0;
    if (((char *)p - (char *)base_addr) % PAGE_SIZE != 0) return 0;
    return 1;
}

static inline int get_buddy_page(int page_idx, int rank) {
    int pages = rank_to_pages(rank);
    return page_idx ^ pages;
}

// O(1) removal from doubly-linked list
static void remove_from_free_list(int rank, free_node_t *node) {
    if (node->prev) {
        node->prev->next = node->next;
    } else {
        free_lists[rank] = node->next;
    }

    if (node->next) {
        node->next->prev = node->prev;
    }
}

// Add to front of free list
static void add_to_free_list(int rank, void *addr) {
    free_node_t *node = (free_node_t *)addr;
    node->next = free_lists[rank];
    node->prev = NULL;

    if (free_lists[rank]) {
        free_lists[rank]->prev = node;
    }
    free_lists[rank] = node;

    int page_idx = addr_to_page(addr);
    page_ranks[page_idx] = -rank;
}

int init_page(void *p, int pgcount) {
    if (p == NULL || pgcount <= 0) return -EINVAL;

    base_addr = p;
    total_pages = pgcount;

    for (int i = 0; i <= MAXRANK; i++) {
        free_lists[i] = NULL;
    }

    static char ranks_storage[128 * 1024 / 4];
    page_ranks = ranks_storage;

    for (int i = 0; i < total_pages; i++) {
        page_ranks[i] = 0;
    }

    int remaining = pgcount;
    int page_idx = 0;

    for (int rank = MAXRANK; rank >= 1 && remaining > 0; rank--) {
        int pages_per_block = rank_to_pages(rank);
        while (remaining >= pages_per_block) {
            add_to_free_list(rank, page_to_addr(page_idx));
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

    int alloc_rank = rank;
    while (alloc_rank <= MAXRANK && free_lists[alloc_rank] == NULL) {
        alloc_rank++;
    }

    if (alloc_rank > MAXRANK) {
        return ERR_PTR(-ENOSPC);
    }

    free_node_t *block = free_lists[alloc_rank];
    free_lists[alloc_rank] = block->next;
    if (block->next) {
        block->next->prev = NULL;
    }

    int block_page = addr_to_page(block);
    page_ranks[block_page] = 0;

    while (alloc_rank > rank) {
        alloc_rank--;
        int pages = rank_to_pages(alloc_rank);

        void *buddy = (char *)block + pages * PAGE_SIZE;
        add_to_free_list(alloc_rank, buddy);
    }

    int page_idx = addr_to_page(block);
    int num_pages = rank_to_pages(rank);
    for (int i = 0; i < num_pages; i++) {
        page_ranks[page_idx + i] = rank;
    }

    return (void *)block;
}

int return_pages(void *p) {
    if (!is_valid_addr(p)) {
        return -EINVAL;
    }

    int page_idx = addr_to_page(p);
    int rank = page_ranks[page_idx];

    if (rank <= 0) {
        return -EINVAL;
    }

    int num_pages = rank_to_pages(rank);
    for (int i = 0; i < num_pages; i++) {
        if (page_ranks[page_idx + i] != rank) {
            return -EINVAL;
        }
    }

    for (int i = 0; i < num_pages; i++) {
        page_ranks[page_idx + i] = 0;
    }

    // Merge with buddy
    while (rank < MAXRANK) {
        int pages = rank_to_pages(rank);
        int buddy_page = get_buddy_page(page_idx, rank);

        if (buddy_page < 0 || buddy_page + pages > total_pages) {
            break;
        }

        if (page_ranks[buddy_page] != -rank) {
            break;
        }

        // Remove buddy from free list using O(1) operation
        void *buddy_addr = page_to_addr(buddy_page);
        free_node_t *buddy_node = (free_node_t *)buddy_addr;
        remove_from_free_list(rank, buddy_node);
        page_ranks[buddy_page] = 0;

        // Use lower address
        if (buddy_page < page_idx) {
            page_idx = buddy_page;
            p = buddy_addr;
        }

        rank++;
    }

    add_to_free_list(rank, p);

    return OK;
}

int query_ranks(void *p) {
    if (!is_valid_addr(p)) {
        return -EINVAL;
    }

    int page_idx = addr_to_page(p);
    int rank_val = page_ranks[page_idx];

    if (rank_val > 0) {
        return rank_val;
    }

    if (rank_val < 0) {
        return -rank_val;
    }

    for (int r = MAXRANK; r >= 1; r--) {
        int pages = rank_to_pages(r);
        int block_start = (page_idx / pages) * pages;

        if (page_ranks[block_start] == -r) {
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

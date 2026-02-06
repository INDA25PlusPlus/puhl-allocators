#include <sys/mman.h>
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <assert.h>
#include <stdalign.h>
#include <stdbool.h>
#include <string.h>

#define IS_POWER_OF_TWO(val) ((val > 0) && ((val & (val - 1)) == 0))

#define PAGES_PER_NODE (32)
#define ALIGNMENT (sizeof(max_align_t))     // has to be a positive power of two

static_assert(IS_POWER_OF_TWO(ALIGNMENT), "Alignment has to be a positive power of 2");

size_t align(size_t ptr) {
    return (ptr + ALIGNMENT - 1) & ~(ALIGNMENT - 1);
    // IMPORTANT: assume page size of power of 2 and aligntment is a smaller power of 2, otherwise this might overflow the buffer
}

typedef struct {
    size_t page_size;
    size_t capacity_per_node;   // number of pages * size of page
    size_t max_single_alloc;
} AllocatorInfo;

typedef struct AllocatorNode {
    struct AllocatorNode* prev_node;
    // uint8_t* buffer;
    size_t offset;

    bool is_large;
    size_t large_capacity; 
} AllocatorNode;

AllocatorInfo info;
AllocatorNode* node = NULL;

void __attribute__((constructor)) malloc_init() {
    errno = 0;
    long page_size = sysconf(_SC_PAGE_SIZE);
    if (page_size == -1) {
        // if (errno != 0) perror("sysconf(_SC_PAGE_SIZE)");
        // else fprintf(stderr, "_SC_PAGE_SIZE is not supported by the system");
        exit(EXIT_FAILURE);
    }

    info.page_size = page_size;
    if (!IS_POWER_OF_TWO(info.page_size) || info.page_size <= ALIGNMENT) {
        // fprintf(stderr, "The page size has to be a power of 2 and larger than ALIGNMENT");
        exit(EXIT_FAILURE);
    }

    info.capacity_per_node = PAGES_PER_NODE * info.page_size;
    if (info.capacity_per_node < align(sizeof(AllocatorNode))) {
        // fprintf(stderr, "Too few pages are given to each node");
        exit(EXIT_FAILURE);
    }

    info.max_single_alloc = info.capacity_per_node - align(sizeof(AllocatorNode));
}

AllocatorNode* allocate_new_node(AllocatorNode* prev_node) {
    errno = 0;
    uint8_t* buffer = (uint8_t*)mmap(NULL, info.capacity_per_node, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (buffer == MAP_FAILED) {
        // perror("mmap()");
        return NULL;
    }
    AllocatorNode* new_node = (AllocatorNode*)buffer;
    new_node->prev_node = prev_node;
    // new_node->buffer = buffer;
    new_node->offset = align(sizeof(AllocatorNode));
    new_node->is_large = false;

    return new_node;
}

AllocatorNode* allocate_new_node_large(AllocatorNode* prev_node, size_t size) {
    size_t allocate_size = align(sizeof(AllocatorNode)) + size;

    errno = 0;
    uint8_t* buffer = (uint8_t*)mmap(NULL, allocate_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (buffer == MAP_FAILED) {
        // perror("mmap()");
        return NULL;
    }
    AllocatorNode* new_node = (AllocatorNode*)buffer;
    new_node->prev_node = prev_node;
    // new_node->buffer = buffer;
    new_node->offset = align(sizeof(AllocatorNode));
    new_node->is_large = true;
    new_node->large_capacity = allocate_size;

    return new_node;
}

void free(__attribute__((unused)) void* p) {}

// stack allocator
void* malloc(size_t size) {
    if (size == 0) size = 1;

    size = align(size);     // TODO: alignment should change based on the value in 'size'. NOTE: align() will never go outside the buffer, per comment in align()
    size += align(sizeof(size_t));

    if (info.max_single_alloc < size) {
        node = allocate_new_node_large(node, size);
        if (!node) {
            errno = ENOMEM;
            return NULL;
        }
        uint8_t* ptr = ((uint8_t*)node + node->offset);
        *((size_t*)ptr) = size;
        ptr += align(sizeof(size));
        node->offset += size;
        return (void*)ptr;

        // errno = ENOMEM;
        // fprintf(stderr, "Trying to allocate too much in a single malloc: %zu Bytes from %zu Bytes", size, info.max_single_alloc);
        // // exit(EXIT_FAILURE);
        // return NULL;
    }

    if (!node || node->is_large) {
        node = allocate_new_node(node);
        if (!node) {
            errno = ENOMEM;
            return NULL;
        }
    }

    // INVARIANT: node shold be a valid AllocatorNode with its offset being aligned with 'ALIGNED'
    size_t remaning_space = info.capacity_per_node - node->offset;
    if (remaning_space < size) {
        node = allocate_new_node(node);
        if (!node) {
            errno = ENOMEM;
            return NULL;
        }
    }
    remaning_space = info.capacity_per_node - node->offset;
    assert(remaning_space >= size);


    uint8_t* ptr = ((uint8_t*)node + node->offset);
    *((size_t*)ptr) = size;
    ptr += align(sizeof(size));
    node->offset += size;

    return (void*)ptr;

}

void* realloc(void* p, size_t size) {
    if (!p) {
        return malloc(size);
    }

    if (size == 0) {
        free(p);
        return NULL;
    }

    size_t* old_size = (size_t*)((uint8_t*)p) - align(sizeof(size_t));
    void* new_p = malloc(size);
    if (!new_p) {
        return NULL;
    }
    size_t old_data_size = *old_size - align(sizeof(size_t));
    size_t len_to_copy = old_data_size > size ? size : old_data_size;
    memcpy(new_p, p, len_to_copy);
    free(p);
    return new_p;
}

void* calloc(size_t n, size_t size) {
    if (n != 0 && size > SIZE_MAX / n) {
        errno = ENOMEM;
        return NULL;
    }

    size_t total_size = n * size;

    void* ptr = malloc(total_size);
    if (!ptr) {
        return NULL;
    }

    memset(ptr, 0, total_size);
    return ptr;
}

// void __attribute__((destructor)) malloc_destroy() {
//     AllocatorNode* current_node = node;
//     while (current_node) {
//         AllocatorNode* prev_node = current_node->prev_node;
//         munmap(current_node, current_node->is_large ? current_node->large_capacity : info.capacity_per_node);
//         current_node = prev_node;
//     }
// }

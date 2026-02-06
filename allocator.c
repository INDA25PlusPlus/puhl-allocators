#include <sys/mman.h>
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#define PAGES_PER_NODE (32)

typedef struct {
    long page_size;
    size_t capacity_per_node;   // number of pages * size of page
} AllocatorInfo;

typedef struct {
    AllocatorNode* prev_node;
    // uint8_t* buffer;
    uintmax_t offset;
} AllocatorNode;

AllocatorInfo info;
AllocatorNode* node = NULL;

void __attribute__((constructor)) malloc_init() {
    errno = 0;
    info.page_size = sysconf(_SC_PAGE_SIZE);
    if (info.page_size == -1) {
        if (errno != 0) perror("sysconf(_SC_PAGE_SIZE)");
        else fprintf(stderr, "_SC_PAGE_SIZE is not supported by the system");
        exit(EXIT_FAILURE);
    }
    info.capacity_per_node = PAGES_PER_NODE * info.page_size;
}

AllocatorNode* allocate_new_node(AllocatorNode* prev_node) {
    uint8_t* buffer = (uint8_t*)mmap(NULL, info.capacity_per_node, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (buffer == MAP_FAILED) {
        perror("mmap()");
        return NULL;
    }
    AllocatorNode* new_node = (AllocatorNode*)buffer;
    new_node->prev_node = prev_node;
    // new_node->buffer = buffer;
    new_node->offset = sizeof(AllocatorNode);

    return new_node;
}

// stack allocator
void* malloc(size_t size) {
    if (!node) {
        uint8_t* buffer = (uint8_t*)mmap(NULL, info.capacity_per_node, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    }
    errno = ENOMEM;

    long page_size = sysconf(_SC_PAGE_SIZE);

    uint8_t* page = (uint8_t*)mmap(NULL, page_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);


}

void free(void* p) {

}
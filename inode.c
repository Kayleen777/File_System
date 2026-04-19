// Inode functions
//
// Each inode is 64 bytes stored in block 1 of disk image. 
// Supports up to 128 inodes total with 11 direct block pointers and one indirect 
// block pointer.

#include <stdlib.h>
#include <string.h>
#include "blocks.h"
#include "bitmap.h"
#include "inode.h"
#include <unistd.h>
#include <stdint.h>

// Returns a pointer to the inode at the given index.
//
// inum: the inode number
// returns: pointer into disk image
inode_t *get_inode(int inum){
    uint8_t *base = blocks_get_block(1);
    return (inode_t *)(base + inum * sizeof(inode_t));
}

// Finds a free inode and marks as used.
// initializes its fields
//
// returns: inode number on success, -1 if no free inodes
int alloc_inode() {
    void *ibm = get_inode_bitmap();
    for (int i = 0; i < 128; i++) {
        if (!bitmap_get(ibm, i)) {
            bitmap_put(ibm, i, 1);
            inode_t *node = get_inode(i);
            node->refs = 1;
            node->mode = 0;
            node->size = 0;
            node->block = 0;
            for (int j = 0; j < 11; j++) {
                node->direct[j] = -1;
            }
            node->indirect = -1;
            printf("+ alloc_inode() -> %d\n", i);
            return i;
        }
    }
    return -1;
}

// Releases inode and all the data blocks it points to.
// also frees the indirect block if allocated
//
// inum: the inode number to free
void free_inode(int inum) {
    inode_t *node = get_inode(inum);

    // free direct blocks
    for (int i = 0; i < 11; i++) {
        if (node->direct[i] != -1) {
            free_block(node->direct[i]);
            node->direct[i] = -1;
        }
    }

    // free blocks in indirect table, and then table
    if (node->indirect != -1) {
        int *table = blocks_get_block(node->indirect);
        for (int i = 0; i < 1024; i++) {
            if (table[i] != -1) {
                free_block(table[i]);
            }
        }
        free_block(node->indirect);
        node->indirect = -1;
    }

    // mark inode as free
    bitmap_put(get_inode_bitmap(), inum, 0);
    printf("+ free_inode(%d)\n", inum);
}

// Changes block number in file to the disk block number.
//
// node: the pointer to the inode
// file_bnum: the block the file wants
// returns: the disk block number
int inode_get_bnum(inode_t *node, int file_bnum) {
    if (file_bnum < 11) {
        return node->direct[file_bnum];
    }

    int indirect_idx = file_bnum - 11;
    int *table = blocks_get_block(node->indirect);
    return table[indirect_idx];
}

// Allocates more blocks so the file holds given # of bytes.
//
// node: the inode to grow
// size: the new file size (bytes)
// returns: 0 if success, -1 if out of blocks
int grow_inode(inode_t *node, int size) {
    int needed = bytes_to_blocks(size);

    for (int i = node->block; i < needed; i++) {
        if (i < 11) {
            // allocate direct block
            int bnum = alloc_block();
            if (bnum == -1) {
                return -1;
            }
            node->direct[i] = bnum;
        }
        else {
            // indirect block
            if (node->indirect == -1) {
                node->indirect = alloc_block();
                if (node->indirect == -1) {
                    return -1;
                }

                int *table = blocks_get_block(node->indirect);
                for (int j = 0; j < 1024; j++) {
                    table[j] = -1;
                }
            }
            int bnum = alloc_block();
            if (bnum == -1) {
                return -1;
            }
            int *table = blocks_get_block(node->indirect);
            table[i - 11] = bnum;
        }
        node->block++;
    }

    node->size = size;
    return 0;
}

// Frees blocks from end of file, shrink to given size.
// also frees indirect blocks
//
// node: the inode to shrink
// size: the new file size (bytes)
// returns: 0 if success
int shrink_inode(inode_t *node, int size) {
    int needed = bytes_to_blocks(size);

    for (int i = needed; i < node->block; i++) {
        if (i < 11) {
            free_block(node->direct[i]);
            node->direct[i] = -1;
        }
        else {
            int *table = blocks_get_block(node->indirect);
            free_block(table[i - 11]);
            table[i - 11] = -1;
        }
    }

    // free indirect block
    if (needed <= 11 && node->indirect != -1) {
        free_block(node->indirect);
        node->indirect = -1;
    }

    node->block = needed;
    node->size = size;
    return 0;
}

// Prints inode fields + block pointers
//
// node: the node to print
void print_inode(inode_t *node) {
    printf("inode: mode=%o size=%d block=%d refs=%d\n",
           node->mode, node->size, node->block, node->refs);
    for (int i = 0; i < 11; i++) {
        if (node->direct[i] != -1) {
            printf("direct[%d] = %d\n", i, node->direct[i]);
        }
    }
    if (node->indirect != -1) {
        printf("indirect = %d\n", node->indirect);
    }
}
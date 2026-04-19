#include <stdlib.h>
#include <string.h>
#include "blocks.h"
#include "bitmap.h"
#include "inode.h"
#include <unistd.h>
#include <stdint.h>

// returns a pointer to the inode at the given index
//
// inum: the inode number
// returns: pointer into disk image
inode_t *get_inode(int inum)
{
    uint8_t *base = blocks_get_block(1);
    return (inode_t *)(base + inum * sizeof(inode_t));
}

// finds a free inode and marks as used in the bitmap
// initializes its fields
//
// returns: inode number on success, -1 if no free inodes
int alloc_inode()
{
    void *ibm = get_inode_bitmap();
    for (int i = 0; i < 128; i++)
    {
        if (!bitmap_get(ibm, i))
        {
            bitmap_put(ibm, i, 1);
            inode_t *node = get_inode(i);
            node->refs = 1;
            node->mode = 0;
            node->size = 0;
            node->block = 0;
            for (int j = 0; j < 11; j++)
            {
                node->direct[j] = -1;
            }
            node->indirect = -1;
            printf("+ alloc_inode() -> %d\n", i);
            return i;
        }
    }
    return -1;
}

// releases inode and all the data blocks it points to
// also frees the indirect block itself if allocated
//
// inum: the inode number to freevoid free_inode
void free_inode(int inum) {
    inode_t *node = get_inode(inum);

    // free direct blocks
    for (int i = 0; i < 11; i++)
    {
        if (node->direct[i] != -1)
        {
            free_block(node->direct[i]);
            node->direct[i] = -1;
        }
    }

    // free blocks in indirect table, and then table
    if (node->indirect != -1)
    {
        int *table = blocks_get_block(node->indirect);
        for (int i = 0; i < 1024; i++)
        {
            if (table[i] != -1)
            {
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

// changes block number in file to the actual disk block number
//
// node: pointer to the inode
// file_bnum: block of the file wanted
// returns: the disk block number
int inode_get_bnum(inode_t *node, int file_bnum)
{
    if (file_bnum < 11)
    {
        return node->direct[file_bnum];
    }

    int indirect_idx = file_bnum - 11;
    int *table = blocks_get_block(node->indirect);
    return table[indirect_idx];
}

// allocates more blocks so the file hold given number of bytes
// allocates the indirect block only when need block 11+
//
// node: inode to grow
// size: new file size in bytes
// returns: 0 on success, -1 if we ran out of blocks
int grow_inode(inode_t *node, int size)
{
    int needed = bytes_to_blocks(size);

    for (int i = node->block; i < needed; i++)
    {
        if (i < 11)
        {
            // allocate direct block
            int bnum = alloc_block();
            if (bnum == -1)
            {
                return -1;
            }
            node->direct[i] = bnum;
        }
        else
        {
            // indirect block
            if (node->indirect == -1)
            {
                node->indirect = alloc_block();
                if (node->indirect == -1)
                {
                    return -1;
                }

                int *table = blocks_get_block(node->indirect);
                for (int j = 0; j < 1024; j++)
                {
                    table[j] = -1;
                }
            }
            int bnum = alloc_block();
            if (bnum == -1)
                return -1;
            int *table = blocks_get_block(node->indirect);
            table[i - 11] = bnum;
        }
        node->block++;
    }

    node->size = size;
    return 0;
}

// frees blocks from end of file to shrink to the given size
// also frees indirect block if direct only
//
// node: inode to shrink
// size: new smaller file size in bytes
// returns: 0 on success
int shrink_inode(inode_t *node, int size)
{
    int needed = bytes_to_blocks(size);

    for (int i = needed; i < node->block; i++)
    {
        if (i < 11)
        {
            free_block(node->direct[i]);
            node->direct[i] = -1;
        }
        else
        {
            int *table = blocks_get_block(node->indirect);
            free_block(table[i - 11]);
            table[i - 11] = -1;
        }
    }

    // free indirect block
    if (needed <= 11 && node->indirect != -1)
    {
        free_block(node->indirect);
        node->indirect = -1;
    }

    node->block = needed;
    node->size = size;
    return 0;
}

// prints inode's fields and block pointers
void print_inode(inode_t *node)
{
    printf("inode: mode=%o size=%d block=%d refs=%d\n",
           node->mode, node->size, node->block, node->refs);
    for (int i = 0; i < 11; i++)
    {
        if (node->direct[i] != -1)
        {
            printf("direct[%d] = %d\n", i, node->direct[i]);
        }
    }
    if (node->indirect != -1)
    {
        printf("indirect = %d\n", node->indirect);
    }
}
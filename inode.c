#include <stdlib.h>
#include <string.h>
#include "blocks.h"
#include "bitmap.h"
#include "inode.h"
#include <unistd.h>
#include <stdint.h>

// return a pointer at the location of inode
inode_t *get_inode(int inum)
{
    uint8_t *base = blocks_get_block(1);
    return (inode_t *)(base + inum * sizeof(inode_t));
}

// initialize all fields and return inode number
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

// free all of the data blocks that inode points to
void free_inode(int inum)
{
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

// return disk block number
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

// increases inode size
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

// truncate and free blocks in the inode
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

// print inode
void print_inode(inode_t *node)
{
    printf("inode: mode=%o size=%d blocks=%d refs=%d\n",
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
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include "directory.h"
#include "inode.h"
#include "blocks.h"
#include "bitmap.h"
#include "slist.h"
#include <assert.h>

int path_lookup(const char *path);

// initialize directory
void directory_init()
{

    int inum = alloc_inode();
    if (inum != 0)
    {
        printf("warning: root inode is %d, not 0\n", inum);
    }

    inode_t *root = get_inode(0);
    root->mode = 040755; // directory, rwxr-xr-x

    // allocate data block for root entries
    int bnum = alloc_block();
    root->direct[0] = bnum;
    root->block = 1;
    root->size = BLOCK_SIZE;

    // initialize directory entries to empty
    dirent_t *entries = blocks_get_block(bnum);
    for (int i = 0; i < 64; i++)
    {
        entries[i].inum = -1;
        memset(entries[i].name, 0, DIR_NAME_LENGTH);
    }
}

// search directory for given name and return
int directory_lookup(inode_t *di, const char *name)
{
    dirent_t *entries = blocks_get_block(di->direct[0]);
    for (int i = 0; i < 64; i++)
    {
        if (entries[i].inum != -1 &&
            strncmp(entries[i].name, name, DIR_NAME_LENGTH) == 0)
        {
            return entries[i].inum;
        }
    }
    return -ENOENT;
}

// add new entry to a directory
int directory_put(inode_t *di, const char *name, int inum)
{
    dirent_t *entries = blocks_get_block(di->direct[0]);
    for (int i = 0; i < 64; i++)
    {
        if (entries[i].inum == -1)
        {
            strncpy(entries[i].name, name, DIR_NAME_LENGTH - 1);
            entries[i].name[DIR_NAME_LENGTH - 1] = '\0';
            entries[i].inum = inum;
            printf("+ directory_put(%s, %d)\n", name, inum);
            return 0;
        }
    }
    return -ENOSPC;
}

// removes entry from a directory
int directory_delete(inode_t *di, const char *name)
{
    dirent_t *entries = blocks_get_block(di->direct[0]);
    for (int i = 0; i < 64; i++)
    {
        if (entries[i].inum != -1 &&
            strncmp(entries[i].name, name, DIR_NAME_LENGTH) == 0)
        {
            entries[i].inum = -1;
            memset(entries[i].name, 0, DIR_NAME_LENGTH);
            printf("+ directory_delete(%s)\n", name);
            return 0;
        }
    }
    return -ENOENT;
}

// return linked list of all entry names in the directory
slist_t *directory_list(const char *path)
{
    int inum = path_lookup(path);
    if (inum < 0)
        return NULL;

    inode_t *di = get_inode(inum);
    dirent_t *entries = blocks_get_block(di->direct[0]);

    slist_t *list = NULL;
    for (int i = 0; i < 64; i++)
    {
        if (entries[i].inum != -1)
        {
            list = slist_cons(entries[i].name, list);
        }
    }
    return list;
}

// print all entries in the directory inode
void print_directory(inode_t *di)
{
    dirent_t *entries = blocks_get_block(di->direct[0]);
    printf("directory contents:\n");
    for (int i = 0; i < 64; i++)
    {
        if (entries[i].inum != -1)
        {
            printf("  [%d] %s -> inode %d\n", i, entries[i].name, entries[i].inum);
        }
    }
}
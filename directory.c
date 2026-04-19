// Directory manipulation functions.
//
// A directory is an inode whose single data block holds an array of 64
// dirent_t entries. Each entry has a name (up to 48 chars) and an inode
// number, or inum = -1 if the slot is empty.

#include <string.h>
#include <stdio.h>
#include <errno.h>
#include "directory.h"
#include "inode.h"
#include "blocks.h"
#include "bitmap.h"
#include "slist.h"
#include <assert.h>

// forward declaration defined in storage.c
int path_lookup(const char *path);

// Sets up the root directory on a new disk.
// allocates inode 0, marks it as a directory, and gives it one data block where future 
// entries will live.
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

// Searches a directory for an entry that matches the given name.
//
// di: the inode that the directory searches
// name: the name to look up
// returns: the inode number if found, -ENOENT if not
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


// Adds a new entry to a directory.
// assumes the name fits in DIR_NAME_LENGTH(48) chars.
//
// di: the directory inode
// name: the name of the new entry
// inum: the inode number the entry points to
// returns: 0 on success, -ENOSPC if directory is full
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

// Removes an entry from a directory.
// doesn't free the target file's inode.
//
// di: the directory inode
// name: the name of the entry to remove
// returns: 0 on success, -ENOENT if the name's not found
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

// Builds a linked list of names of all directory entries.
// used by readdir to fill in the directory listing
//
// path: the absolute path to the directory
// returns: an slist of names, or null if the path is not found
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

// prints all non-empty entries in a directory.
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
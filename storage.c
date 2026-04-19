#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <assert.h>
#include <sys/stat.h>
#include <time.h>
#include "storage.h"
#include "blocks.h"
#include "inode.h"
#include "directory.h"
#include "bitmap.h"
#include "slist.h"
#include <stdint.h>

void storage_init(const char *path)
{
    blocks_init(path);

    inode_t *root = get_inode(0);
    if (root->mode == 0)
    {
        directory_init();
    }
}

// return inode number for path
int path_lookup(const char *path)
{
    if (strcmp(path, "/") == 0)
    {
        return 0;
    }

    // tokenize
    slist_t *parts = slist_explode(path + 1, '/');
    int inum = 0;

    for (slist_t *cur = parts; cur != NULL; cur = cur->next)
    {
        inode_t *node = get_inode(inum);
        inum = directory_lookup(node, cur->data);
        if (inum < 0)
        {
            slist_free(parts);
            return -ENOENT;
        }
    }

    slist_free(parts);
    return inum;
}

// returns storage stats
int storage_stat(const char *path, struct stat *st)
{
    int inum = path_lookup(path);
    if (inum < 0)
        return -ENOENT;

    inode_t *node = get_inode(inum);
    st->st_mode = node->mode;
    st->st_size = node->size;
    st->st_nlink = node->refs;
    st->st_uid = getuid();
    return 0;
}

int storage_read(const char *path, char *buf, size_t size, off_t offset)
{
    int inum = path_lookup(path);
    if (inum < 0)
        return -ENOENT;

    inode_t *node = get_inode(inum);

    if (offset >= node->size)
        return 0;
    if (offset + size > node->size)
    {
        size = node->size - offset;
    }

    int bytes_read = 0;
    while (bytes_read < (int)size)
    {
        int file_bnum = (offset + bytes_read) / BLOCK_SIZE;
        int block_off = (offset + bytes_read) % BLOCK_SIZE;
        int disk_bnum = inode_get_bnum(node, file_bnum);

        uint8_t *block = blocks_get_block(disk_bnum);
        int to_copy = BLOCK_SIZE - block_off;
        if (to_copy > (int)size - bytes_read)
        {
            to_copy = size - bytes_read;
        }

        memcpy(buf + bytes_read, block + block_off, to_copy);
        bytes_read += to_copy;
    }
    return bytes_read;
}

int storage_write(const char *path, const char *buf, size_t size, off_t offset)
{
    int inum = path_lookup(path);
    if (inum < 0)
        return -ENOENT;

    inode_t *node = get_inode(inum);

    if (offset + size > node->size)
    {
        int rv = grow_inode(node, offset + size);
        if (rv < 0)
            return rv;
    }

    int bytes_written = 0;
    while (bytes_written < (int)size)
    {
        int file_bnum = (offset + bytes_written) / BLOCK_SIZE;
        int block_off = (offset + bytes_written) % BLOCK_SIZE;
        int disk_bnum = inode_get_bnum(node, file_bnum);

        uint8_t *block = blocks_get_block(disk_bnum);
        int to_copy = BLOCK_SIZE - block_off;
        if (to_copy > (int)size - bytes_written)
        {
            to_copy = size - bytes_written;
        }

        memcpy(block + block_off, buf + bytes_written, to_copy);
        bytes_written += to_copy;
    }
    return bytes_written;
}

int storage_truncate(const char *path, off_t size)
{
    int inum = path_lookup(path);
    if (inum < 0)
        return -ENOENT;

    inode_t *node = get_inode(inum);
    if (size > node->size)
    {
        return grow_inode(node, size);
    }
    else
    {
        return shrink_inode(node, size);
    }
}

int storage_mknod(const char *path, int mode)
{
    char parent[256], name[256];

    const char *last_slash = strrchr(path, '/');
    if (last_slash == path)
    {
        strncpy(parent, "/", 256);
    }
    else
    {
        int len = last_slash - path;
        strncpy(parent, path, len);
        parent[len] = '\0';
    }
    strncpy(name, last_slash + 1, 256);

    int parent_inum = path_lookup(parent);
    if (parent_inum < 0)
        return -ENOENT;

    // allocate new inode
    int new_inum = alloc_inode();
    if (new_inum < 0)
        return -ENOSPC;

    inode_t *node = get_inode(new_inum);
    node->mode = mode;

    if (mode & 040000)
    {
        int bnum = alloc_block();
        if (bnum < 0)
            return -ENOSPC;
        node->direct[0] = bnum;
        node->block = 1;
        node->size = BLOCK_SIZE;

        // init empty entries
        dirent_t *entries = blocks_get_block(bnum);
        for (int i = 0; i < 64; i++)
        {
            entries[i].inum = -1;
            memset(entries[i].name, 0, DIR_NAME_LENGTH);
        }
    }

    // add entry to parent directory
    inode_t *parent_node = get_inode(parent_inum);
    return directory_put(parent_node, name, new_inum);
}

int storage_unlink(const char *path)
{
    char parent[256], name[256];
    const char *last_slash = strrchr(path, '/');
    if (last_slash == path)
    {
        strncpy(parent, "/", 256);
    }
    else
    {
        int len = last_slash - path;
        strncpy(parent, path, len);
        parent[len] = '\0';
    }
    strncpy(name, last_slash + 1, 256);

    int parent_inum = path_lookup(parent);
    if (parent_inum < 0)
        return -ENOENT;

    int inum = path_lookup(path);
    if (inum < 0)
        return -ENOENT;

    inode_t *node = get_inode(inum);
    node->refs--;
    if (node->refs <= 0)
    {
        free_inode(inum);
    }

    inode_t *parent_node = get_inode(parent_inum);
    return directory_delete(parent_node, name);
}

int storage_rename(const char *from, const char *to)
{
    int inum = path_lookup(from);
    if (inum < 0) {
        return -ENOENT;
    }

    inode_t *node = get_inode(inum);
    node->refs++;
    
    // add new entry
    char parent[256], name[256];
    const char *last_slash = strrchr(to, '/');
    if (last_slash == to)
    {
        strncpy(parent, "/", 256);
    }
    else
    {
        int len = last_slash - to;
        strncpy(parent, to, len);
        parent[len] = '\0';
    }
    strncpy(name, last_slash + 1, 256);

    int parent_inum = path_lookup(parent);
    if (parent_inum < 0)
        return -ENOENT;

    inode_t *parent_node = get_inode(parent_inum);
    directory_put(parent_node, name, inum);


    // remove old entry
    storage_unlink(from);
    return 0;
}
int storage_set_time(const char *path, const struct timespec ts[2])
{
    int inum = path_lookup(path);
    if (inum < 0)
        return -ENOENT;
    return 0;
}

slist_t *storage_list(const char *path)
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
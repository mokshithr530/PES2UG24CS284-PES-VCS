#include "tree.h"
#include "index.h"
#include "pes.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// ─── SORT HELPER ─────────────────────────────────────


static int compare_entries(const void *a, const void *b) {
    const TreeEntry *ea = a;
    const TreeEntry *eb = b;
    return strcmp(ea->name, eb->name);
}

// ─── SERIALIZE ───────────────────────────────────────

int tree_serialize(const Tree *tree, void **data_out, size_t *len_out) {

    Tree sorted = *tree;
    qsort(sorted.entries, sorted.count, sizeof(TreeEntry), compare_entries);

    size_t total = 0;

    for (int i = 0; i < sorted.count; i++) {
        total += strlen(sorted.entries[i].name) + 32;
        total += HASH_SIZE + 2;
    }

    char *buffer = malloc(total);
    if (!buffer) return -1;

    size_t offset = 0;

    for (int i = 0; i < sorted.count; i++) {
        offset += sprintf(buffer + offset, "%o %s",
                          sorted.entries[i].mode,
                          sorted.entries[i].name);

        buffer[offset++] = '\0';

        memcpy(buffer + offset,
               sorted.entries[i].hash.hash,
               HASH_SIZE);

        offset += HASH_SIZE;
    }

    *data_out = buffer;
    *len_out = offset;

    return 0;
}

// ─── PARSE ───────────────────────────────────────────

int tree_parse(const void *data, size_t len, Tree *tree_out) {

    const char *ptr = data;
    const char *end = ptr + len;

    tree_out->count = 0;

    while (ptr < end) {

        TreeEntry *e = &tree_out->entries[tree_out->count++];

        sscanf(ptr, "%o %s", &e->mode, e->name);

        char *null_pos = memchr(ptr, '\0', end - ptr);
        if (!null_pos) return -1;

        memcpy(e->hash.hash, null_pos + 1, HASH_SIZE);

        ptr = null_pos + 1 + HASH_SIZE;
    }

    return 0;
}

// ─── RECURSIVE BUILDER ───────────────────────────────

int build_tree(Index *index, const char *prefix, ObjectID *out) {

    Tree tree;
    tree.count = 0;

    for (int i = 0; i < index->count; i++) {

        const char *path = index->entries[i].path;

        if (prefix && strncmp(path, prefix, strlen(prefix)) != 0)
            continue;

        const char *sub = prefix ? path + strlen(prefix) : path;

        char *slash = strchr(sub, '/');

        if (!slash) {
            TreeEntry *e = &tree.entries[tree.count++];

            strcpy(e->name, sub);
            e->hash = index->entries[i].hash;
            e->mode = 0100644;
        } else {

            int len = slash - sub;

            char dirname[256];
            strncpy(dirname, sub, len);
            dirname[len] = '\0';

            int exists = 0;
            for (int j = 0; j < tree.count; j++) {
                if (strcmp(tree.entries[j].name, dirname) == 0) {
                    exists = 1;
                    break;
                }
            }

            if (!exists) {
                TreeEntry *e = &tree.entries[tree.count++];

                strcpy(e->name, dirname);
                e->mode = 040000;

                char new_prefix[512];
                sprintf(new_prefix, "%s%s/", prefix ? prefix : "", dirname);

                build_tree(index, new_prefix, &e->hash);
            }
        }
    }

    void *data;
    size_t len;

    if (tree_serialize(&tree, &data, &len) < 0)
        return -1;

    int result = object_write(OBJ_TREE, data, len, out);

    free(data);
    return result;
}

// ─── MAIN FUNCTION ───────────────────────────────────

int tree_from_index(ObjectID *id_out) {

    Index index;

    if (index_load(&index) != 0)
        return -1;

    return build_tree(&index, NULL, id_out);
}
#ifndef DW3_UNECM_H
#define DW3_UNECM_H

#include <stddef.h>

typedef void (*UnecmProgressFn)(int pct, void *user);

int unecm_is_ecm_file(const char *path);
int unecm_decompress(const char *in_path, const char *out_path,
                     UnecmProgressFn progress, void *user,
                     char *err, size_t err_size);

#endif

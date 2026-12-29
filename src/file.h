// file.h: one file of the frozen copy, as every part of Momus sees it
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *path;               // from the project's folder, such as src/run.c
    const uint8_t *content;         // its bytes; only an empty file may have none
    size_t size;                    // how many bytes
} file_t;

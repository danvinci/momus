// src/pass.h: key of one check pass from version, image, command words and sorted files
#pragma once
#include "file.h"
#include "sha256.h"
#include <stddef.h>

typedef struct {
    const char *version;            // version of Momus, C string
    const char *image;              // identity of the tools image, C string
    const char *const *words;       // check command, word by word, each a C string
    size_t word_count;              // number of command words
    const file_t *files;            // files the check may see, sorted by path
    size_t file_count;              // number of files
} pass_inputs_t;

void pass_key(const pass_inputs_t *inputs, char key[SHA256_TEXT]);

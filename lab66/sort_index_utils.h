#ifndef SORT_INDEX_UTILS_H
#define SORT_INDEX_UTILS_H

#define _XOPEN_SOURCE 600
#include <stdio.h>
#include <stdlib.h>
#include "index_data.h"
#include <pthread.h>
#include <sys/mman.h>
#include <errno.h>
#include <unistd.h>
#include <string.h>
#include <sys/types.h>

#define MAX_THREADS 64
#define MIN_THREADS 8
#define RECORD_SIZE 4096

typedef struct {
    int thread_num;
    size_t block_size;
    index_record *buffer;
    index_record *global_buffer_start;
    size_t total_records;
    int total_blocks;
    int *block_map;
} thread_data;
extern pthread_mutex_t mutex;
extern pthread_barrier_t barrier;
extern index_hdr_s hdr;
extern index_record *currentBlock;
extern int sort_record_count;
extern int sort_block_count;
extern int threads_count;
extern char *filename;
extern int *block_map;
extern size_t total_records_in_file;
void check_arguments(int argc, char *argv[]);
void read_data_from_file(const char *filename);
void initialize_mutex_and_barrier();
void *map_file_and_launch_threads(void *data);
int compare_index_records(const void *a, const void *b);
void *sort_and_merge_block(void *data);
void sort_individual_block(thread_data *args);
void merge_sorted_blocks(thread_data *args);
void merge_individual_blocks(thread_data *args, int count_blocks_to_merge);
void merge_blocks(index_record *left, index_record *right, index_record *temp, int bufSize);
void convert_mjd_to_date(double modified_julian_date, struct tm *date_structure);

#endif
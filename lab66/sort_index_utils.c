#define _XOPEN_SOURCE 600
#include "sort_index_utils.h"
#include <unistd.h>

void check_arguments(int argc, char *argv[]) {
    if (argc != 5) {
        printf("You must start the program:\n ./sort_index <sort_record_count> <blocks> <threads> <filename>\n");
        exit(EXIT_FAILURE);
    }
    sort_record_count = atoi(argv[1]);
    sort_block_count = atoi(argv[2]);
    threads_count = atoi(argv[3]);
    filename = argv[4];
    
    long page_size = sysconf(_SC_PAGESIZE);
    if (sort_record_count < page_size || sort_record_count % page_size != 0) {
        printf("The sort_record_count must be a multiple of page size (%ld)\n", page_size);
        exit(EXIT_FAILURE);
    }
    if ((sort_block_count <= 0) || ((sort_block_count & (sort_block_count - 1)) != 0) || 
        (sort_block_count < threads_count * 4)) {
        printf("The number of sort_block_count must be a power of 2 and at least 4 times threads count\n");
        exit(EXIT_FAILURE);
    }
    if (threads_count < MIN_THREADS || threads_count > MAX_THREADS) {
        printf("The number of threads must be between %d and %d\n", MIN_THREADS, MAX_THREADS);
        exit(EXIT_FAILURE);
    }
    printf("sort_record_count %d\n", sort_record_count);
    printf("sort_block_count %d\n", sort_block_count);
    printf("threads %d\n", threads_count);
    printf("filename %s\n", filename);
}

void initialize_mutex_and_barrier() {
    if (pthread_mutex_init(&mutex, NULL) != 0) {
        printf("Error creating mutex\n");
        exit(errno);
    }
    if (pthread_barrier_init(&barrier, NULL, threads_count) != 0) {
        printf("Error creating barrier\n");
        exit(errno);
    }
}

void *map_file_and_launch_threads(void *data) {
    FILE *file = fopen(filename, "rb+");
    if (file == NULL) {
        printf("Error opening file: %s\n", filename);
        exit(errno);
    }
    fseek(file, 0, SEEK_END);
    size_t file_size = ftell(file);
    printf("file size %ld\n", file_size);
    fseek(file, 0, SEEK_SET);
    
    int file_descriptor = fileno(file);
    
    void *file_in_memory = mmap(NULL, file_size, PROT_READ | PROT_WRITE, MAP_SHARED, file_descriptor, 0);
    if (file_in_memory == MAP_FAILED) {
        printf("Error mapping file\n");
        perror(strerror(errno));
        exit(errno);
    }
    
    uint64_t record_count = *(uint64_t *)file_in_memory;
    total_records_in_file = record_count;
    printf("record count %ld\n", record_count);
    
    index_record *data_start = (index_record *)((char *)file_in_memory + sizeof(uint64_t));
    size_t processed_records = 0;
    
    while (processed_records < record_count) {
        size_t remaining = record_count - processed_records;
        size_t current_chunk_size = (remaining < (size_t)sort_record_count) ? 
                                    remaining : (size_t)sort_record_count;
        
        currentBlock = data_start + processed_records;
        for (int i = 0; i < sort_block_count; i++) {
            block_map[i] = 0;
        }
        pthread_t threads[threads_count - 1];
        for (int i = 1; i < threads_count; i++) {
            thread_data *thread_args = (thread_data *)malloc(sizeof(thread_data));
            if (thread_args == NULL) {
                printf("Error allocating memory for thread args\n");
                exit(errno);
            }
            thread_args->thread_num = i;
            thread_args->block_size = current_chunk_size / sort_block_count;
            thread_args->buffer = currentBlock;
            thread_args->global_buffer_start = data_start;
            thread_args->total_records = current_chunk_size;
            thread_args->total_blocks = sort_block_count;
            thread_args->block_map = block_map;
            
            if (pthread_create(&threads[i - 1], NULL, sort_and_merge_block, thread_args) != 0) {
                printf("Error creating thread\n");
                exit(errno);
            }
        }
        thread_data *main_args = (thread_data *)malloc(sizeof(thread_data));
        if (main_args == NULL) {
            printf("Error allocating memory for main thread args\n");
            exit(errno);
        }
        main_args->thread_num = 0;
        main_args->block_size = current_chunk_size / sort_block_count;
        main_args->buffer = currentBlock;
        main_args->global_buffer_start = data_start;
        main_args->total_records = current_chunk_size;
        main_args->total_blocks = sort_block_count;
        main_args->block_map = block_map;
        sort_and_merge_block(main_args);
        for (int i = 1; i < threads_count; i++) {
            if (pthread_join(threads[i - 1], NULL) != 0) {
                printf("Error joining thread\n");
                exit(errno);
            }
        }
        
        processed_records += current_chunk_size;
    }
    
    munmap(file_in_memory, file_size);
    fclose(file);
    printf("Sorting is done\n");
    return NULL;
}

void merge_blocks(index_record *left, index_record *right, index_record *temp, int bufSize) {
    int leftIndex = 0, rightIndex = 0;
    while (leftIndex < bufSize && rightIndex < bufSize) {
        if (left[leftIndex].time_mark < right[rightIndex].time_mark) {
            temp[leftIndex + rightIndex] = left[leftIndex];
            leftIndex++;
        } else {
            temp[leftIndex + rightIndex] = right[rightIndex];
            rightIndex++;
        }
    }
    while (leftIndex < bufSize) {
        temp[leftIndex + rightIndex] = left[leftIndex];
        leftIndex++;
    }
    while (rightIndex < bufSize) {
        temp[leftIndex + rightIndex] = right[rightIndex];
        rightIndex++;
    }
}

int compare_index_records(const void *a, const void *b) {
    if (((index_record *)a)->time_mark < ((index_record *)b)->time_mark)
        return -1;
    else if (((index_record *)a)->time_mark > ((index_record *)b)->time_mark)
        return 1;
    else
        return 0;
}

void *sort_and_merge_block(void *data) {
    thread_data *args = (thread_data *)data;
    pthread_barrier_wait(&barrier);
    while (1) {
        int block_index = -1;
        
        pthread_mutex_lock(&mutex);
        for (int i = 0; i < args->total_blocks; i++) {
            if (args->block_map[i] == 0) {
                block_index = i;
                args->block_map[i] = 1;
                break;
            }
        }
        pthread_mutex_unlock(&mutex);
        
        if (block_index != -1) {
            index_record *block = args->buffer + (block_index * args->block_size);
            qsort(block, args->block_size, sizeof(index_record), compare_index_records);
        } else {
            pthread_barrier_wait(&barrier);
            break;
        }
    }
    int merge_size = args->block_size;
    int blocks_to_merge = args->total_blocks;
    int *merge_map = (int *)malloc(args->total_blocks * sizeof(int));
    if (merge_map == NULL) {
        printf("Error allocating merge map\n");
        exit(errno);
    }
    
    while (blocks_to_merge > 1) {
        pthread_barrier_wait(&barrier);
        
        if (args->thread_num == 0) {
            for (int i = 0; i < blocks_to_merge; i++) {
                merge_map[i] = 0;
            }
        }
        
        pthread_barrier_wait(&barrier);
        
        while (1) {
            int block_pair = -1;
            
            pthread_mutex_lock(&mutex);
            for (int i = 0; i < blocks_to_merge; i += 2) {
                if (i + 1 < blocks_to_merge && merge_map[i] == 0 && merge_map[i + 1] == 0) {
                    block_pair = i;
                    merge_map[i] = 1;
                    merge_map[i + 1] = 1;
                    break;
                }
            }
            pthread_mutex_unlock(&mutex);
            
            if (block_pair != -1) {
                index_record *block_start = args->buffer + (block_pair * merge_size);
                int merged_size = merge_size * 2;
                index_record *temp_buffer = (index_record *)malloc(merged_size * sizeof(index_record));
                if (temp_buffer == NULL) {
                    printf("Error allocating temp buffer\n");
                    exit(errno);
                }
                
                merge_blocks(block_start, block_start + merge_size, temp_buffer, merge_size);
                memcpy(block_start, temp_buffer, merged_size * sizeof(index_record));
                free(temp_buffer);
            } else {
                break;
            }
        }
        
        pthread_barrier_wait(&barrier);
        merge_size *= 2;
        blocks_to_merge /= 2;
    }
    
    free(merge_map);
    free(args);
    return NULL;
}


void convert_mjd_to_date(double modified_julian_date, struct tm *date_structure) {
    time_t seconds_since_epoch = (time_t)((modified_julian_date - 40587.0) * 86400.0);
    struct tm *temp_date_structure = gmtime(&seconds_since_epoch);
    *date_structure = *temp_date_structure;
}

void read_data_from_file(const char *filename) {
    FILE *file = fopen(filename, "rb");
    if (file == NULL) {
        printf("Error opening file: %s\n", filename);
        exit(0);
    }
    
    fseek(file, 0, SEEK_END);
    long file_size = ftell(file);
    fseek(file, 0, SEEK_SET);
    
    index_hdr_s *data = (index_hdr_s *)malloc(sizeof(index_hdr_s));
    if (data == NULL) {
        printf("Memory allocation error.\n");
        fclose(file);
        exit(EXIT_FAILURE);
    }
    
    if (!fread(&data->records, sizeof(uint64_t), 1, file)) {
        printf("Error while reading records.\n");
        fclose(file);
        exit(EXIT_FAILURE);
    }
    
    data->idx = (index_record *)malloc(data->records * sizeof(index_record));
    if (data->idx == NULL) {
        printf("Memory allocation error.\n");
        fclose(file);
        exit(EXIT_FAILURE);
    }
    
    if (!fread(data->idx, sizeof(index_record), data->records, file)) {
        printf("Error while reading idx.\n");
        fclose(file);
        exit(EXIT_FAILURE);
    }

    int sorted_ok = 1;
    for (uint64_t i = 1; i < data->records; i++) {
        if (data->idx[i - 1].time_mark > data->idx[i].time_mark) {
            sorted_ok = 0;
            printf("Verification FAILED: time_mark decreases between record %lu and %lu\n",
                   (unsigned long)(i - 1), (unsigned long)i);
            break;
        }
    }
    if (sorted_ok) {
        printf("Verification: %lu records sorted by time_mark (OK)\n",
               (unsigned long)data->records);
    }

    printf("\n=== First 20 records after sorting ===\n");
    for (uint64_t i = 0; i < data->records && i < 20; i++) {
        struct tm date;
        convert_mjd_to_date(data->idx[i].time_mark, &date);
        printf("Record %5lu: time_mark=%.6f, date=%04d-%02d-%02d, recno=%lu\n",
               i, data->idx[i].time_mark,
               date.tm_year + 1900, date.tm_mon + 1, date.tm_mday,
               data->idx[i].recno);
    }
    
    if (data->records > 20) {
        printf("... and %lu more records\n", data->records - 20);
    }
    
    free(data->idx);
    free(data);
    fclose(file);
}
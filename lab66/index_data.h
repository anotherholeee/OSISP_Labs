#ifndef INDEX_DATA_H
#define INDEX_DATA_H

#include <stdio.h>
#include <stdint.h>

typedef struct {
    double time_mark;       
    uint64_t recno;         
} index_record;

typedef struct {
    uint64_t records;      
    index_record * idx;     
} index_hdr_s;

#endif
#include "index_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

void convert_mjd_to_date(double modified_julian_date, struct tm *date_structure) {
    time_t seconds_since_epoch = (time_t)((modified_julian_date - 40587.0) * 86400.0);
    struct tm *temp_date_structure = gmtime(&seconds_since_epoch);
    *date_structure = *temp_date_structure;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: %s <index_file>\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    
    FILE *file = fopen(argv[1], "rb");
    if (file == NULL) {
        printf("Error opening file\n");
        exit(EXIT_FAILURE);
    }
    
    index_hdr_s hdr;
    if (fread(&hdr.records, sizeof(uint64_t), 1, file) != 1) {
        printf("Error reading header\n");
        fclose(file);
        exit(EXIT_FAILURE);
    }
    
    hdr.idx = (index_record *)malloc(hdr.records * sizeof(index_record));
    if (hdr.idx == NULL) {
        printf("Memory allocation error\n");
        fclose(file);
        exit(EXIT_FAILURE);
    }
    
    if (fread(hdr.idx, sizeof(index_record), hdr.records, file) != hdr.records) {
        printf("Error reading records\n");
        free(hdr.idx);
        fclose(file);
        exit(EXIT_FAILURE);
    }
    
    for (uint64_t i = 0; i < hdr.records; i++) {
        struct tm date;
        convert_mjd_to_date(hdr.idx[i].time_mark, &date);
        printf("Record %lu: time_mark=%.6f, date=%04d-%02d-%02d, recno=%lu\n",
               i, hdr.idx[i].time_mark,
               date.tm_year + 1900, date.tm_mon + 1, date.tm_mday,
               hdr.idx[i].recno);
    }
    
    free(hdr.idx);
    fclose(file);
    return 0;
}
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include <time.h>
#include "index_data.h"

#define START_DATE 15020
#define END_DATE 60433 
#define SECONDS_IN_HOUR 3600
#define MINUTES_IN_HOUR 60
#define HOURS_IN_HALF_DAY 12

double generate_time_mark();
void convert_mjd_to_date(double modified_julian_date, struct tm *date_structure);
void generate_index_file(uint64_t count_of_records, char *filename);

int main(int argc, char **argv)
{
	if (argc != 3)
	{
		printf("You must start the program:\n ./index_generator <number of entries> <output file>\n");
		exit(EXIT_FAILURE);
	}
	srand(time(NULL));

	uint64_t count_of_records = atoll(argv[1]);
	if (count_of_records % 256 != 0)
	{
		printf("The file size must be a multiple of 16 bytes\n");
		exit(EXIT_FAILURE);
	}
	generate_index_file(count_of_records, argv[2]);

	return 0;
}

void generate_index_file(uint64_t count_of_records, char *filename)
{
	srand(time(NULL));

	index_hdr_s hdr;
	hdr.records = count_of_records;
	if (hdr.records % 256 != 0)
	{
		printf("The number of records must be a multiple of 256\n");
		exit(EXIT_FAILURE);
	}
	hdr.idx = (index_record *)malloc(hdr.records * sizeof(index_record));
	if (hdr.idx == NULL)
	{
		printf("Memory allocation error\n");
		exit(EXIT_FAILURE);
	}
	for (uint64_t i = 0; i < hdr.records; i++)
	{
		hdr.idx[i].recno = i + 1; 
		hdr.idx[i].time_mark = generate_time_mark();
	}

	printf("\n=== First 20 records before sorting (generation order) ===\n");
	for (uint64_t i = 0; i < hdr.records && i < 20; i++) {
		struct tm date;
		convert_mjd_to_date(hdr.idx[i].time_mark, &date);
		printf("Record %5lu: time_mark=%.6f, date=%04d-%02d-%02d, recno=%lu\n",
		       (unsigned long)i, hdr.idx[i].time_mark,
		       date.tm_year + 1900, date.tm_mon + 1, date.tm_mday,
		       (unsigned long)hdr.idx[i].recno);
	}
	if (hdr.records > 20) {
		printf("... and %" PRIu64 " more records\n", hdr.records - 20);
	}

	FILE *fileDescriptor = fopen(filename, "wb");
	if (fileDescriptor == NULL)
	{
		printf("Error opening file\n");
		exit(EXIT_FAILURE);
	}
	fwrite(&hdr.records, sizeof(hdr.records), 1, fileDescriptor);
	fwrite(hdr.idx, sizeof(index_record), hdr.records, fileDescriptor);

	fclose(fileDescriptor);
	free(hdr.idx);
	printf("OK: created %s with %" PRIu64 " records\n", filename, count_of_records);
}

void convert_mjd_to_date(double modified_julian_date, struct tm *date_structure)
{
	time_t seconds_since_epoch = (time_t)((modified_julian_date - 40587.0) * 86400.0);
	struct tm *temp_date_structure = gmtime(&seconds_since_epoch);
	*date_structure = *temp_date_structure;
}

double generate_time_mark()
{
	double time_mark = 0.0;
	time_mark = START_DATE + rand() % (END_DATE - START_DATE + 1);
	time_mark += 0.5 * ((rand() % HOURS_IN_HALF_DAY) * SECONDS_IN_HOUR + (rand() % MINUTES_IN_HOUR) * MINUTES_IN_HOUR + rand() % MINUTES_IN_HOUR) / (HOURS_IN_HALF_DAY * SECONDS_IN_HOUR);
	return time_mark;
}
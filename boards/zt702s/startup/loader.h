// Parts 2 and 3 of the image (link.ld): checked at every start, installed from the tail of the update file when they
// are missing or not the ones this part 1 was built with.
#pragma once
#include <stdint.h>

#define PART2_MAGIC 0x3350374Fu          /* "O7P3" */
typedef struct { uint32_t magic, start, end, start3, end3, crc; } part2_info_t;   /* in part 1; crc (of both) filled in by build.py */
#define BLOCK_MAGIC 0x3142374Fu          /* "O7B1" */
#define BLOCK_DATA 500u                  /* the tail is 512-byte blocks that name their build and their place in it */
typedef struct { uint32_t magic, crc; uint16_t index, count; uint8_t data[BLOCK_DATA]; } part2_block_t;
extern const volatile part2_info_t part2_info;

void loader_run(void);                   /* after board_init; returns only with part 2 verified */
uint32_t crc32_update(uint32_t crc, const uint8_t *p, uint32_t n);   /* start with 0 */

/* sys.c */
void shut_down(const char *why);
void to_bootloader(void);

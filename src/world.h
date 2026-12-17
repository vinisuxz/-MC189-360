
#ifndef MC189_WORLD_H
#define MC189_WORLD_H

#include <stdbool.h>
#include <stdint.h>

#define MC_CHUNK_SIZE 16
#define MC_WORLD_HEIGHT 256
#define MC_SECTION_COUNT 16
#define MC_BLOCKS_PER_SECTION 4096

typedef struct {
    uint8_t blocks[MC_BLOCKS_PER_SECTION];
    uint8_t metadata[2048];
    uint8_t block_light[2048];
    uint8_t sky_light[2048];
} MCSection;

typedef struct {
    int32_t x;
    int32_t z;
    bool loaded;
    MCSection *sections[MC_SECTION_COUNT];
} MCChunk;

MCChunk *mc_chunk_create(int32_t x, int32_t z);
void mc_chunk_destroy(MCChunk *chunk);

bool mc_chunk_set_block(
    MCChunk *chunk,
    int x, int y, int z,
    uint8_t block_id,
    uint8_t metadata
);

uint8_t mc_chunk_get_block(
    const MCChunk *chunk,
    int x, int y, int z
);

uint8_t mc_chunk_get_metadata(
    const MCChunk *chunk,
    int x, int y, int z
);

#endif

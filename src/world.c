
#include "world.h"

#include <stdlib.h>
#include <string.h>

static unsigned block_index(int x, int y, int z)
{
    return (unsigned)(y * 256 + z * 16 + x);
}

static uint8_t nibble_get(const uint8_t *data, unsigned index)
{
    uint8_t value = data[index >> 1];

    if (index & 1)
        return (uint8_t)(value >> 4);

    return (uint8_t)(value & 0x0F);
}

static void nibble_set(
    uint8_t *data,
    unsigned index,
    uint8_t value
)
{
    unsigned byte = index >> 1;
    value &= 0x0F;

    if (index & 1)
        data[byte] = (uint8_t)((data[byte] & 0x0F) | (value << 4));
    else
        data[byte] = (uint8_t)((data[byte] & 0xF0) | value);
}

MCChunk *mc_chunk_create(int32_t x, int32_t z)
{
    MCChunk *chunk = calloc(1, sizeof(*chunk));

    if (!chunk)
        return NULL;

    chunk->x = x;
    chunk->z = z;

    for (int i = 0; i < MC_SECTION_COUNT; i++) {
        chunk->sections[i] = calloc(1, sizeof(MCSection));

        if (!chunk->sections[i]) {
            mc_chunk_destroy(chunk);
            return NULL;
        }
    }

    chunk->loaded = true;
    return chunk;
}

void mc_chunk_destroy(MCChunk *chunk)
{
    if (!chunk)
        return;

    for (int i = 0; i < MC_SECTION_COUNT; i++)
        free(chunk->sections[i]);

    free(chunk);
}

bool mc_chunk_set_block(
    MCChunk *chunk,
    int x, int y, int z,
    uint8_t block_id,
    uint8_t metadata
)
{
    if (!chunk || !chunk->loaded)
        return false;

    if (x < 0 || x >= 16 ||
        z < 0 || z >= 16 ||
        y < 0 || y >= 256)
        return false;

    unsigned section = (unsigned)y >> 4;
    unsigned index = block_index(x, y & 15, z);

    MCSection *s = chunk->sections[section];

    s->blocks[index] = block_id;
    nibble_set(s->metadata, index, metadata);

    return true;
}

uint8_t mc_chunk_get_block(
    const MCChunk *chunk,
    int x, int y, int z
)
{
    if (!chunk || !chunk->loaded ||
        x < 0 || x >= 16 ||
        z < 0 || z >= 16 ||
        y < 0 || y >= 256)
        return 0;

    unsigned section = (unsigned)y >> 4;
    unsigned index = block_index(x, y & 15, z);

    return chunk->sections[section]->blocks[index];
}

uint8_t mc_chunk_get_metadata(
    const MCChunk *chunk,
    int x, int y, int z
)
{
    if (!chunk || !chunk->loaded ||
        x < 0 || x >= 16 ||
        z < 0 || z >= 16 ||
        y < 0 || y >= 256)
        return 0;

    unsigned section = (unsigned)y >> 4;
    unsigned index = block_index(x, y & 15, z);

    return nibble_get(
        chunk->sections[section]->metadata,
        index
    );
}

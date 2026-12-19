
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "src/world.h"
#include "MC189_360_shaders.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/splash.h"

enum {
    BUFFERS = 2,
    SWAP_INTERVAL = 1,
    BEGIN_TIMEOUT_MS = 5000,
    CLEAR_ARGB = 0xFF87CEEB,
    MAX_FACES = 4096,
    VERTEX_FLOATS = 6,
    STRIDE_BYTES = 24,
    COLOR_OFFSET_BYTES = 12
};

static const float faces[6][3][3] = {
    {{ 1, 0, 0 }, { 0, 0,-1 }, { 0, 1, 0 }},
    {{-1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 }},
    {{ 0, 1, 0 }, { 1, 0, 0 }, { 0, 0,-1 }},
    {{ 0,-1, 0 }, { 1, 0, 0 }, { 0, 0, 1 }},
    {{ 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 }},
    {{ 0, 0,-1 }, {-1, 0, 0 }, { 0, 1, 0 }}
};

typedef struct {
    float m[16];
} Matrix;

typedef struct {
    XsdkShader vertex;
    XsdkShader pixel;
    XsdkDepthStencilState depth;
    volatile uint32_t *vertices;
    volatile uint32_t *indices;
    uint32_t face_count;
} Terrain;

static float cpu_vertices[MAX_FACES * 4 * VERTEX_FLOATS];
static uint16_t cpu_indices[MAX_FACES * 6];

static int block_height(int x, int z)
{
    return 3 + ((x * 3 + z * 5 + x * z) % 5);
}

static bool generate_chunk(MCChunk *chunk)
{
    if (!chunk)
        return false;

    for (int x = 0; x < MC_CHUNK_SIZE; x++) {
        for (int z = 0; z < MC_CHUNK_SIZE; z++) {
            int height = block_height(x, z);

            for (int y = 0; y < height; y++) {
                uint8_t id;

                if (y == height - 1)
                    id = 2; /* Grama */
                else if (y >= height - 3)
                    id = 3; /* Terra */
                else
                    id = 1; /* Pedra */

                if (!mc_chunk_set_block(
                    chunk, x, y, z, id, 0
                )) {
                    return false;
                }
            }
        }
    }

    return true;
}

static void write_gpu(
    volatile uint32_t *memory,
    const void *data,
    uint32_t size
)
{
    for (uint32_t i = 0; i < size / 4; i++) {
        uint32_t word;

        memcpy(
            &word,
            (const uint8_t *)data + i * 4,
            4
        );

        memory[i] = word;
    }

    xsdk_gpu_invalidate(
        xsdk_gpu_address(memory),
        size
    );
}

static bool add_face(
    Terrain *terrain,
    int x,
    int y,
    int z,
    int face,
    uint8_t block
)
{
    if (terrain->face_count >= MAX_FACES)
        return false;

    static const float grass[3] = {
        0.25f, 0.72f, 0.18f
    };

    static const float dirt[3] = {
        0.48f, 0.29f, 0.13f
    };

    static const float stone[3] = {
        0.48f, 0.48f, 0.48f
    };

    const float *color = dirt;

    if (block == 1) {
        color = stone;
    } else if (block == 2 && face == 2) {
        color = grass;
    }

    const uint32_t base =
        terrain->face_count * 4;

    for (uint32_t c = 0; c < 4; c++) {
        const float across =
            (c & 1) ? 1.0f : -1.0f;

        const float up =
            (c & 2) ? 1.0f : -1.0f;

        float *v = &cpu_vertices[
            (terrain->face_count * 4 + c) *
            VERTEX_FLOATS
        ];

        for (uint32_t axis = 0; axis < 3; axis++) {
            v[axis] =
                (float)(
                    axis == 0 ? x :
                    axis == 1 ? y : z
                ) +
                0.5f * (
                    faces[face][0][axis] +
                    across * faces[face][1][axis] +
                    up * faces[face][2][axis]
                );
        }

        v[3] = color[0];
        v[4] = color[1];
        v[5] = color[2];
    }

    const uint32_t i =
        terrain->face_count * 6;

    cpu_indices[i + 0] = (uint16_t)base;
    cpu_indices[i + 1] = (uint16_t)(base + 1);
    cpu_indices[i + 2] = (uint16_t)(base + 2);
    cpu_indices[i + 3] = (uint16_t)(base + 2);
    cpu_indices[i + 4] = (uint16_t)(base + 1);
    cpu_indices[i + 5] = (uint16_t)(base + 3);

    terrain->face_count++;

    return true;
}

static bool make_terrain_mesh(
    Terrain *terrain,
    const MCChunk *chunk
)
{
    terrain->face_count = 0;

    for (int x = 0; x < MC_CHUNK_SIZE; x++) {
        for (int z = 0; z < MC_CHUNK_SIZE; z++) {
            for (int y = 0; y < MC_WORLD_HEIGHT; y++) {
                uint8_t block =
                    mc_chunk_get_block(
                        chunk, x, y, z
                    );

                if (block == 0)
                    continue;

                const int nx[6] = {
                    x + 1, x - 1, x, x, x, x
                };

                const int ny[6] = {
                    y, y, y + 1, y - 1, y, y
                };

                const int nz[6] = {
                    z, z, z, z, z + 1, z - 1
                };

                for (int face = 0; face < 6; face++) {
                    uint8_t neighbor =
                        mc_chunk_get_block(
                            chunk,
                            nx[face],
                            ny[face],
                            nz[face]
                        );

                    if (neighbor != 0)
                        continue;

                    if (!add_face(
                        terrain,
                        x - 8,
                        y - 1,
                        z - 8,
                        face,
                        block
                    )) {
                        xsdk_log_write(
                            "Chunk: face limit reached"
                        );
                        return false;
                    }
                }
            }
        }
    }

    const uint32_t vertex_size =
        terrain->face_count * 4 *
        VERTEX_FLOATS * sizeof(float);

    const uint32_t index_size =
        terrain->face_count * 6 *
        sizeof(uint16_t);

    terrain->vertices =
        xsdk_gpu_alloc(vertex_size);

    terrain->indices =
        xsdk_gpu_alloc(index_size);

    if (!terrain->vertices || !terrain->indices) {
        xsdk_log_write(
            "Chunk: GPU allocation failed"
        );
        return false;
    }

    write_gpu(
        terrain->vertices,
        cpu_vertices,
        vertex_size
    );

    write_gpu(
        terrain->indices,
        cpu_indices,
        index_size
    );

    return true;
}

static Matrix multiply(
    const Matrix *a,
    const Matrix *b
)
{
    Matrix result;

    for (uint32_t column = 0; column < 4; column++) {
        for (uint32_t row = 0; row < 4; row++) {
            float sum = 0.0f;

            for (uint32_t k = 0; k < 4; k++) {
                sum +=
                    a->m[k * 4 + row] *
                    b->m[column * 4 + k];
            }

            result.m[column * 4 + row] = sum;
        }
    }

    return result;
}

static Matrix camera_matrix(
    float yaw,
    float pitch,
    float aspect
)
{
    const float near_plane = 0.1f;
    const float far_plane = 100.0f;
    const float f = 1.0f / tanf(0.5f);
    const float fz =
        far_plane / (near_plane - far_plane);

    const Matrix projection = {{
        f / aspect, 0, 0, 0,
        0, f, 0, 0,
        0, 0, fz, -1,
        0, 0, near_plane * fz, 0
    }};

    const Matrix away = {{
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, -14.0f, 1
    }};

    const float cp = cosf(pitch);
    const float sp = sinf(pitch);

    const Matrix rotate_x = {{
        1, 0, 0, 0,
        0, cp, sp, 0,
        0, -sp, cp, 0,
        0, 0, 0, 1
    }};

    const float cy = cosf(yaw);
    const float sy = sinf(yaw);

    const Matrix rotate_y = {{
        cy, 0, -sy, 0,
        0, 1, 0, 0,
        sy, 0, cy, 0,
        0, 0, 0, 1
    }};

    const Matrix rotation =
        multiply(&rotate_x, &rotate_y);

    const Matrix placed =
        multiply(&away, &rotation);

    return multiply(&projection, &placed);
}

static float stick_value(int16_t value)
{
    if (value > 8000 || value < -8000)
        return (float)value / 32768.0f;

    return 0.0f;
}

static bool make_terrain(
    Terrain *terrain,
    const MCChunk *chunk
)
{
    NTSTATUS status = xsdk_shader_load(
        &terrain->vertex,
        terrain_vert.container,
        terrain_vert.container_bytes
    );

    if (NT_SUCCESS(status)) {
        status = xsdk_shader_load(
            &terrain->pixel,
            terrain_frag.container,
            terrain_frag.container_bytes
        );
    }

    static const XsdkVertexElement layout[] = {
        {
            .usage = XSDK_USAGE_POSITION,
            .format = XSDK_VERTEX_FLOAT3,
            .offset_bytes = 0
        },
        {
            .usage = XSDK_USAGE_COLOR,
            .format = XSDK_VERTEX_FLOAT3,
            .offset_bytes = COLOR_OFFSET_BYTES
        }
    };

    if (NT_SUCCESS(status)) {
        status = xsdk_shader_set_vertex_layout(
            &terrain->vertex,
            layout,
            2,
            (const uint32_t[]){STRIDE_BYTES}
        );
    }

    if (!NT_SUCCESS(status)) {
        xsdk_log_write(
            "Terrain: shader loading failed: 0x%08X",
            (unsigned)status
        );
        return false;
    }

    const XsdkDepthStencil depth = {
        .depth_test = true,
        .depth_write = true,
        .depth_compare = XSDK_COMPARE_LESS_EQUAL
    };

    xsdk_gpu_depth_stencil_state(
        &terrain->depth,
        &depth
    );

    return make_terrain_mesh(terrain, chunk);
}

static void draw_terrain(
    const Terrain *terrain,
    const Matrix *matrix,
    uint32_t address,
    uint32_t width,
    uint32_t height
)
{
    xsdk_gpu_set_target(width, height);

    xsdk_gpu_set_depth_stencil(
        &terrain->depth
    );

    xsdk_gpu_set_shaders(
        &terrain->vertex,
        &terrain->pixel
    );

    xsdk_built_shader_set_literals(
        &terrain_vert
    );

    xsdk_built_shader_set_literals(
        &terrain_frag
    );

    xsdk_gpu_set_vertex_constants(
        TERRAIN_VERT_PUSH,
        matrix->m,
        TERRAIN_VERT_PUSH_REGISTERS
    );

    const uint32_t vertex_size =
        terrain->face_count * 4 *
        VERTEX_FLOATS * sizeof(float);

    xsdk_gpu_set_vertices(
        0,
        xsdk_gpu_address(terrain->vertices),
        vertex_size
    );

    xsdk_gpu_draw_indexed(
        XSDK_PRIMITIVE_TRIANGLE_LIST,
        xsdk_gpu_address(terrain->indices),
        terrain->face_count * 6,
        false
    );

    xsdk_gpu_resolve(
        address,
        width,
        height,
        CLEAR_ARGB
    );
}

int main(void)
{
    xsdk_log_write(
        "MC189_360: starting chunk renderer"
    );

    NTSTATUS status = xsdk_splash_show(1500);

    if (!NT_SUCCESS(status))
        xsdk_log_write("Splash warning");

    status = xsdk_gpu_open();

    if (!NT_SUCCESS(status)) {
        xsdk_log_write("GPU open failed");
        return 1;
    }

    MCChunk *chunk = mc_chunk_create(0, 0);

    if (!chunk || !generate_chunk(chunk)) {
        xsdk_log_write("Chunk generation failed");
        mc_chunk_destroy(chunk);
        xsdk_gpu_close();
        return 1;
    }

    static Terrain terrain = {0};

    if (!make_terrain(&terrain, chunk)) {
        xsdk_log_write(
            "Terrain initialization failed"
        );

        if (terrain.indices)
            xsdk_gpu_free(terrain.indices);

        if (terrain.vertices)
            xsdk_gpu_free(terrain.vertices);

        xsdk_shader_free(&terrain.pixel);
        xsdk_shader_free(&terrain.vertex);

        mc_chunk_destroy(chunk);
        xsdk_gpu_close();

        return 1;
    }

    uint32_t width = 0;
    uint32_t height = 0;

    status = xsdk_present_open(
        XSDK_DISPLAY_720P,
        BUFFERS,
        SWAP_INTERVAL,
        &width,
        &height
    );

    if (!NT_SUCCESS(status)) {
        xsdk_log_write("Display open failed");

        xsdk_gpu_free(terrain.indices);
        xsdk_gpu_free(terrain.vertices);
        xsdk_shader_free(&terrain.pixel);
        xsdk_shader_free(&terrain.vertex);
        mc_chunk_destroy(chunk);
        xsdk_gpu_close();

        return 1;
    }

    xsdk_log_write(
        "Chunk ready: %u faces",
        (unsigned)terrain.face_count
    );

    float yaw = 0.0f;
    float pitch = 0.65f;

    while (true) {
        INPUT_STATE input = {0};

        if (XamInputGetState(0, 0, &input) ==
                ERROR_SUCCESS &&
            (input.gamepad.buttons &
                INPUT_GAMEPAD_BACK))
            break;

        yaw +=
            0.035f *
            stick_value(input.gamepad.thumb_lx);

        pitch -=
            0.025f *
            stick_value(input.gamepad.thumb_ly);

        if (pitch < 0.15f)
            pitch = 0.15f;

        if (pitch > 1.20f)
            pitch = 1.20f;

        uint32_t address = 0;

        status = xsdk_present_begin(
            &address,
            BEGIN_TIMEOUT_MS
        );

        if (!NT_SUCCESS(status)) {
            xsdk_log_write(
                "Present begin failed"
            );
            break;
        }

        const Matrix matrix = camera_matrix(
            yaw,
            pitch,
            (float)width / (float)height
        );

        draw_terrain(
            &terrain,
            &matrix,
            address,
            width,
            height
        );

        xsdk_present_end();
    }

    xsdk_present_close();

    xsdk_gpu_free(terrain.indices);
    xsdk_gpu_free(terrain.vertices);

    xsdk_shader_free(&terrain.pixel);
    xsdk_shader_free(&terrain.vertex);

    mc_chunk_destroy(chunk);

    xsdk_gpu_close();

    xsdk_log_write(
        "MC189_360: finished"
    );

    return 0;
}

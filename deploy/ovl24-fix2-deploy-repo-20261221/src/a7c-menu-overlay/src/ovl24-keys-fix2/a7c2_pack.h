#ifndef A7C2_PACK_H
#define A7C2_PACK_H

/*
 * A7C2 rail UI asset pack v1 -- portable read-only format and cache API.
 *
 * The core reader (a7c2_pack.c) uses only <stdint.h>, <stddef.h> and
 * <string.h>: no stdio, no malloc, no host-endian assumptions.  The host file
 * backend is kept separately in a7c2_pack_file.[ch] so the same core can be
 * driven by an SD/FAT32 read_at callback in the later QEMU task.
 *
 * All multi-byte integers in the pack are little-endian and are decoded
 * bytewise.  No packed C structs are overlaid on disk data.
 */

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define A7C2_PACK_MAGIC_SIZE 8u
#define A7C2_PACK_HEADER_SIZE 64u
#define A7C2_PACK_INDEX_ENTRY_SIZE 64u
#define A7C2_PACK_KEY_BYTES 32u
#define A7C2_PACK_KEY_MAX_CHARS (A7C2_PACK_KEY_BYTES - 1u)
#define A7C2_PACK_VERSION 1u
#define A7C2_PIXFMT_RGBA4444_LE 1u

#define A7C2_PACK_MAX_FILE_SIZE (16u * 1024u * 1024u)
#define A7C2_PACK_MAX_RECORDS 256u
#define A7C2_PACK_MAX_RECORD_SIZE (64u * 1024u)
#define A7C2_PACK_MAX_DIMENSION 4096u
#define A7C2_PACK_DATA_ALIGNMENT 4u
#define A7C2_PACK_CRC_FIELD_OFFSET 40u
#define A7C2_PACK_CRC_FIELD_SIZE 4u
#define A7C2_PACK_IO_CHUNK_BYTES 256u

#define A7C2_CACHE_SLOTS 8u
#define A7C2_CACHE_SLOT_BYTES 5184u
#define A7C2_CACHE_DATA_BYTES (A7C2_CACHE_SLOTS * A7C2_CACHE_SLOT_BYTES)

/* Header field offsets (64-byte header at file offset 0). */
#define A7C2_HDR_OFF_MAGIC 0u
#define A7C2_HDR_OFF_VERSION 8u
#define A7C2_HDR_OFF_HEADER_SIZE 12u
#define A7C2_HDR_OFF_FLAGS 16u
#define A7C2_HDR_OFF_RECORD_COUNT 20u
#define A7C2_HDR_OFF_INDEX_OFFSET 24u
#define A7C2_HDR_OFF_INDEX_ENTRY_SIZE 28u
#define A7C2_HDR_OFF_DATA_OFFSET 32u
#define A7C2_HDR_OFF_TOTAL_SIZE 36u
#define A7C2_HDR_OFF_PACK_CRC32 40u

/* Fixed 64-byte index entry field offsets. */
#define A7C2_IDX_OFF_KEY 0u
#define A7C2_IDX_OFF_RECORD_ID 32u
#define A7C2_IDX_OFF_WIDTH 36u
#define A7C2_IDX_OFF_HEIGHT 38u
#define A7C2_IDX_OFF_PIXEL_FORMAT 40u
#define A7C2_IDX_OFF_DATA_OFFSET 44u
#define A7C2_IDX_OFF_DATA_SIZE 48u
#define A7C2_IDX_OFF_DATA_CRC32 52u
#define A7C2_IDX_OFF_SOURCE_GROUP 56u
#define A7C2_IDX_OFF_SOURCE_SLOT 58u
#define A7C2_IDX_OFF_FLAGS 60u

/* RGBA4444_LE: uint16 LE word = (R4<<12)|(G4<<8)|(B4<<4)|A4, tight row-major. */

typedef enum a7c2_status {
    A7C2_OK = 0,
    A7C2_ERR_ARG = -1,
    A7C2_ERR_OPEN = -2,
    A7C2_ERR_IO = -3,
    A7C2_ERR_TRUNCATED = -4,
    A7C2_ERR_MAGIC = -5,
    A7C2_ERR_VERSION = -6,
    A7C2_ERR_HEADER = -7,
    A7C2_ERR_LIMIT = -8,
    A7C2_ERR_OVERFLOW = -9,
    A7C2_ERR_LAYOUT = -10,
    A7C2_ERR_INDEX = -11,
    A7C2_ERR_PIXFMT = -12,
    A7C2_ERR_CRC_ENTRY = -13,
    A7C2_ERR_CRC_PACK = -14,
    A7C2_ERR_NOT_FOUND = -15,
    A7C2_ERR_CACHE = -16,
    A7C2_ERR_RECORD_TOO_LARGE = -17
} a7c2_status;

/*
 * Portable backend interface.  read_at must read exactly len bytes from
 * absolute pack offset into dst and return 0 on success, non-zero on failure.
 * Bounds are checked by the reader before this callback is invoked.
 */
typedef struct a7c2_pack_io {
    void *ctx;
    int (*read_at)(void *ctx, uint32_t offset, uint8_t *dst, uint32_t len);
} a7c2_pack_io;

typedef struct a7c2_pack_header {
    uint32_t format_version;
    uint32_t flags;
    uint32_t record_count;
    uint32_t index_offset;
    uint32_t index_entry_size;
    uint32_t data_offset;
    uint32_t total_size;
    uint32_t pack_crc32;
} a7c2_pack_header;

typedef struct a7c2_pack {
    a7c2_pack_io io;
    uint32_t file_size;
    a7c2_pack_header header;
    uint64_t read_calls;
    uint64_t read_bytes;
    int is_open;
} a7c2_pack;

typedef struct a7c2_pack_entry {
    char key[A7C2_PACK_KEY_BYTES];
    uint32_t source_record_id;
    uint16_t width;
    uint16_t height;
    uint32_t pixel_format;
    uint32_t data_offset;
    uint32_t data_size;
    uint32_t data_crc32;
    uint16_t source_group;
    uint16_t source_slot;
    uint32_t flags;
    uint32_t index_position;
} a7c2_pack_entry;

/*
 * Fixed 8-slot cache.  slot_data is exactly 8 * 5184 = 41472 bytes, matching
 * the accepted first-version budget.  The remaining fields are bounded LRU
 * metadata; no heap allocation is used.  Caller owns this object and should
 * place it in resident BSS/arena in the next QEMU task rather than on a small
 * target stack.
 */
typedef struct a7c2_pack_cache {
    uint8_t slot_data[A7C2_CACHE_SLOTS][A7C2_CACHE_SLOT_BYTES];
    char slot_key[A7C2_CACHE_SLOTS][A7C2_PACK_KEY_BYTES];
    uint32_t slot_source_record_id[A7C2_CACHE_SLOTS];
    uint32_t slot_pixel_format[A7C2_CACHE_SLOTS];
    uint32_t slot_data_size[A7C2_CACHE_SLOTS];
    uint32_t slot_data_crc32[A7C2_CACHE_SLOTS];
    uint32_t slot_index_position[A7C2_CACHE_SLOTS];
    uint16_t slot_width[A7C2_CACHE_SLOTS];
    uint16_t slot_height[A7C2_CACHE_SLOTS];
    uint16_t slot_source_group[A7C2_CACHE_SLOTS];
    uint16_t slot_source_slot[A7C2_CACHE_SLOTS];
    uint64_t slot_tick[A7C2_CACHE_SLOTS];
    uint8_t slot_valid[A7C2_CACHE_SLOTS];
    uint64_t clock;
    uint64_t lookups;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
    uint32_t valid_count;
    uint32_t max_valid_count;
} a7c2_pack_cache;

/*
 * Result of a successful cache_get.  On any failure cache_get clears the
 * whole struct (data == NULL) and returns a negative status: no partial
 * resource is ever exposed.  data points into cache->slot_data and remains
 * valid until that slot is replaced/invalidated.
 */
typedef struct a7c2_resource_view {
    const uint8_t *data;
    uint32_t width;
    uint32_t height;
    uint32_t pixel_format;
    uint32_t data_size;
    uint32_t data_crc32;
    uint32_t source_record_id;
    uint16_t source_group;
    uint16_t source_slot;
    uint32_t index_position;
    uint32_t cache_slot;
    uint8_t hit;
    uint32_t io_calls;
    uint32_t io_bytes;
} a7c2_resource_view;

typedef struct a7c2_cache_stats {
    uint64_t lookups;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
    uint32_t valid_count;
    uint32_t max_valid_count;
} a7c2_cache_stats;

/* Open verifies header, file length and whole-pack CRC32 by streaming. */
a7c2_status a7c2_pack_open(a7c2_pack *pack, const a7c2_pack_io *io, uint32_t file_size);
void a7c2_pack_close(a7c2_pack *pack);

/* Full structural index sweep: keys sorted/unique, formats, bounds, contiguous. */
a7c2_status a7c2_pack_validate_index(a7c2_pack *pack);

/* Binary search by resource key; reads only probed fixed-width index entries. */
a7c2_status a7c2_pack_lookup(a7c2_pack *pack, const char *resource_key, a7c2_pack_entry *out_entry);

/* Cache lifecycle and resource access (LRU across eight 5184-byte slots). */
a7c2_status a7c2_pack_cache_init(a7c2_pack_cache *cache);
a7c2_status a7c2_pack_cache_get(a7c2_pack *pack, a7c2_pack_cache *cache,
                                const char *resource_key, a7c2_resource_view *out_view);
void a7c2_pack_cache_get_stats(const a7c2_pack_cache *cache, a7c2_cache_stats *out_stats);

/* Standard IEEE CRC-32 (zlib-compatible) and status spelling. */
uint32_t a7c2_crc32(const uint8_t *data, size_t len);
const char *a7c2_status_name(a7c2_status status);

#ifdef __cplusplus
}
#endif

#endif /* A7C2_PACK_H */
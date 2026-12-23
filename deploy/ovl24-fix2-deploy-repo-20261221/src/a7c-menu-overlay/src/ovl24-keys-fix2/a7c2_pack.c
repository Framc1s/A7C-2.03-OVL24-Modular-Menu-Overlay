#include "a7c2_pack.h"
#include <string.h>

static const uint8_t A7C2_MAGIC[A7C2_PACK_MAGIC_SIZE] = {'A', '7', 'C', '2', 'A', 'P', 'K', 0u};

static uint16_t rd_u16le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_u32le(const uint8_t *p)
{
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

static uint32_t crc32_feed(uint32_t state, const uint8_t *data, size_t len)
{
    size_t i;
    unsigned bit;
    for (i = 0; i < len; i++) {
        state ^= (uint32_t)data[i];
        for (bit = 0; bit < 8u; bit++) {
            if ((state & 1u) != 0u) {
                state = (state >> 1) ^ 0xEDB88320u;
            } else {
                state >>= 1;
            }
        }
    }
    return state;
}

uint32_t a7c2_crc32(const uint8_t *data, size_t len)
{
    uint32_t state = 0xFFFFFFFFu;
    if (len != 0u) {
        if (data == NULL) {
            return 0u;
        }
        state = crc32_feed(state, data, len);
    }
    return state ^ 0xFFFFFFFFu;
}

static int key_field_valid(const uint8_t key[A7C2_PACK_KEY_BYTES])
{
    uint32_t i;
    int terminated = 0;
    if (key[0] == 0u) {
        return 0;
    }
    for (i = 0u; i < A7C2_PACK_KEY_BYTES; i++) {
        uint8_t c = key[i];
        if (c == 0u) {
            terminated = 1;
            i++;
            break;
        }
        if (c < 0x20u || c > 0x7Eu) {
            return 0;
        }
    }
    if (!terminated) {
        return 0;
    }
    for (; i < A7C2_PACK_KEY_BYTES; i++) {
        if (key[i] != 0u) {
            return 0;
        }
    }
    return 1;
}

static int key_string_valid(const char *key)
{
    size_t i;
    if (key == NULL) {
        return 0;
    }
    for (i = 0u; i <= (size_t)A7C2_PACK_KEY_MAX_CHARS; i++) {
        unsigned char c = (unsigned char)key[i];
        if (c == 0u) {
            return i > 0u;
        }
        if (c < 0x20u || c > 0x7Eu) {
            return 0;
        }
    }
    return 0;
}

static a7c2_status pack_read(a7c2_pack *pack, uint32_t offset, uint8_t *dst, uint32_t len)
{
    if (pack == NULL || pack->io.read_at == NULL) {
        return A7C2_ERR_ARG;
    }
    if (len == 0u) {
        return A7C2_OK;
    }
    if (dst == NULL) {
        return A7C2_ERR_ARG;
    }
    if (offset > pack->file_size || len > pack->file_size - offset) {
        return A7C2_ERR_TRUNCATED;
    }
    pack->read_calls++;
    if (pack->io.read_at(pack->io.ctx, offset, dst, len) != 0) {
        return A7C2_ERR_IO;
    }
    pack->read_bytes += (uint64_t)len;
    return A7C2_OK;
}

a7c2_status a7c2_pack_open(a7c2_pack *pack, const a7c2_pack_io *io, uint32_t file_size)
{
    uint8_t hdr[A7C2_PACK_HEADER_SIZE];
    uint8_t crc_hdr[A7C2_PACK_HEADER_SIZE];
    uint8_t buf[A7C2_PACK_IO_CHUNK_BYTES];
    uint64_t index_bytes;
    uint64_t expected_data_offset;
    uint32_t pos;
    uint32_t crc_state;
    uint32_t computed_crc;
    uint32_t i;
    a7c2_status rc;

    if (pack == NULL || io == NULL || io->read_at == NULL) {
        return A7C2_ERR_ARG;
    }
    memset(pack, 0, sizeof(*pack));
    pack->io = *io;
    pack->file_size = file_size;
    if (file_size < A7C2_PACK_HEADER_SIZE) {
        return A7C2_ERR_TRUNCATED;
    }
    rc = pack_read(pack, 0u, hdr, A7C2_PACK_HEADER_SIZE);
    if (rc != A7C2_OK) {
        return rc;
    }
    if (memcmp(hdr, A7C2_MAGIC, A7C2_PACK_MAGIC_SIZE) != 0) {
        return A7C2_ERR_MAGIC;
    }
    pack->header.format_version = rd_u32le(hdr + A7C2_HDR_OFF_VERSION);
    if (pack->header.format_version != A7C2_PACK_VERSION) {
        return A7C2_ERR_VERSION;
    }
    if (rd_u32le(hdr + A7C2_HDR_OFF_HEADER_SIZE) != A7C2_PACK_HEADER_SIZE) {
        return A7C2_ERR_HEADER;
    }
    pack->header.flags = rd_u32le(hdr + A7C2_HDR_OFF_FLAGS);
    if (pack->header.flags != 0u) {
        return A7C2_ERR_HEADER;
    }
    pack->header.record_count = rd_u32le(hdr + A7C2_HDR_OFF_RECORD_COUNT);
    if (pack->header.record_count == 0u) {
        return A7C2_ERR_HEADER;
    }
    if (pack->header.record_count > A7C2_PACK_MAX_RECORDS) {
        return A7C2_ERR_LIMIT;
    }
    pack->header.index_offset = rd_u32le(hdr + A7C2_HDR_OFF_INDEX_OFFSET);
    pack->header.index_entry_size = rd_u32le(hdr + A7C2_HDR_OFF_INDEX_ENTRY_SIZE);
    pack->header.data_offset = rd_u32le(hdr + A7C2_HDR_OFF_DATA_OFFSET);
    pack->header.total_size = rd_u32le(hdr + A7C2_HDR_OFF_TOTAL_SIZE);
    pack->header.pack_crc32 = rd_u32le(hdr + A7C2_HDR_OFF_PACK_CRC32);

    if (pack->header.index_offset != A7C2_PACK_HEADER_SIZE
        || pack->header.index_entry_size != A7C2_PACK_INDEX_ENTRY_SIZE) {
        return A7C2_ERR_HEADER;
    }
    index_bytes = (uint64_t)pack->header.record_count
                * (uint64_t)pack->header.index_entry_size;
    if (index_bytes > (uint64_t)0xFFFFFFFFu) {
        return A7C2_ERR_OVERFLOW;
    }
    expected_data_offset = (uint64_t)A7C2_PACK_HEADER_SIZE + index_bytes;
    if (expected_data_offset > (uint64_t)A7C2_PACK_MAX_FILE_SIZE) {
        return A7C2_ERR_LIMIT;
    }
    if ((uint64_t)pack->header.data_offset != expected_data_offset) {
        return A7C2_ERR_LAYOUT;
    }
    if (pack->header.total_size > A7C2_PACK_MAX_FILE_SIZE) {
        return A7C2_ERR_LIMIT;
    }
    if ((uint64_t)pack->header.total_size < expected_data_offset) {
        return A7C2_ERR_LAYOUT;
    }
    for (i = 44u; i < A7C2_PACK_HEADER_SIZE; i++) {
        if (hdr[i] != 0u) {
            return A7C2_ERR_HEADER;
        }
    }
    if (file_size < pack->header.total_size) {
        return A7C2_ERR_TRUNCATED;
    }
    if (file_size > pack->header.total_size) {
        return A7C2_ERR_LAYOUT;
    }

    /* Whole-pack CRC: all bytes with pack_crc32 field treated as zero. */
    memcpy(crc_hdr, hdr, sizeof(crc_hdr));
    memset(crc_hdr + A7C2_PACK_CRC_FIELD_OFFSET, 0, A7C2_PACK_CRC_FIELD_SIZE);
    crc_state = crc32_feed(0xFFFFFFFFu, crc_hdr, sizeof(crc_hdr));
    pos = A7C2_PACK_HEADER_SIZE;
    while (pos < pack->header.total_size) {
        uint32_t chunk = pack->header.total_size - pos;
        if (chunk > A7C2_PACK_IO_CHUNK_BYTES) {
            chunk = A7C2_PACK_IO_CHUNK_BYTES;
        }
        rc = pack_read(pack, pos, buf, chunk);
        if (rc != A7C2_OK) {
            return rc;
        }
        crc_state = crc32_feed(crc_state, buf, (size_t)chunk);
        pos += chunk;
    }
    computed_crc = crc_state ^ 0xFFFFFFFFu;
    if (computed_crc != pack->header.pack_crc32) {
        return A7C2_ERR_CRC_PACK;
    }
    pack->is_open = 1;
    return A7C2_OK;
}

void a7c2_pack_close(a7c2_pack *pack)
{
    if (pack != NULL) {
        memset(pack, 0, sizeof(*pack));
    }
}

static a7c2_status parse_index_entry(const a7c2_pack *pack,
                                     uint32_t position,
                                     const uint8_t raw[A7C2_PACK_INDEX_ENTRY_SIZE],
                                     const char *expected_key,
                                     a7c2_pack_entry *entry)
{
    uint32_t pixel_format;
    uint32_t data_offset;
    uint32_t data_size;
    uint32_t flags;
    uint16_t width;
    uint16_t height;
    uint64_t expected_bytes;

    if (pack == NULL || raw == NULL) {
        return A7C2_ERR_ARG;
    }
    if (!key_field_valid(raw)) {
        return A7C2_ERR_INDEX;
    }
    if (expected_key != NULL
        && strncmp((const char *)raw, expected_key, A7C2_PACK_KEY_BYTES) != 0) {
        return A7C2_ERR_INDEX;
    }
    width = rd_u16le(raw + A7C2_IDX_OFF_WIDTH);
    height = rd_u16le(raw + A7C2_IDX_OFF_HEIGHT);
    pixel_format = rd_u32le(raw + A7C2_IDX_OFF_PIXEL_FORMAT);
    if (pixel_format != A7C2_PIXFMT_RGBA4444_LE) {
        return A7C2_ERR_PIXFMT;
    }
    if (width == 0u || height == 0u
        || width > A7C2_PACK_MAX_DIMENSION
        || height > A7C2_PACK_MAX_DIMENSION) {
        return A7C2_ERR_LAYOUT;
    }
    expected_bytes = (uint64_t)width * (uint64_t)height * 2u;
    if (expected_bytes > (uint64_t)0xFFFFFFFFu) {
        return A7C2_ERR_OVERFLOW;
    }
    if (expected_bytes > (uint64_t)A7C2_PACK_MAX_RECORD_SIZE) {
        return A7C2_ERR_LIMIT;
    }
    data_offset = rd_u32le(raw + A7C2_IDX_OFF_DATA_OFFSET);
    data_size = rd_u32le(raw + A7C2_IDX_OFF_DATA_SIZE);
    if (data_size != (uint32_t)expected_bytes) {
        return A7C2_ERR_LAYOUT;
    }
    if ((data_offset % A7C2_PACK_DATA_ALIGNMENT) != 0u) {
        return A7C2_ERR_LAYOUT;
    }
    if (data_offset < pack->header.data_offset) {
        return A7C2_ERR_LAYOUT;
    }
    if (data_size > (uint32_t)0xFFFFFFFFu - data_offset) {
        return A7C2_ERR_OVERFLOW;
    }
    if (data_offset > pack->header.total_size) {
        return A7C2_ERR_LAYOUT;
    }
    if (data_size > pack->header.total_size - data_offset) {
        return A7C2_ERR_LAYOUT;
    }
    flags = rd_u32le(raw + A7C2_IDX_OFF_FLAGS);
    if (flags != 0u) {
        return A7C2_ERR_LAYOUT;
    }
    if (entry != NULL) {
        memset(entry, 0, sizeof(*entry));
        memcpy(entry->key, raw, A7C2_PACK_KEY_BYTES);
        entry->source_record_id = rd_u32le(raw + A7C2_IDX_OFF_RECORD_ID);
        entry->width = width;
        entry->height = height;
        entry->pixel_format = pixel_format;
        entry->data_offset = data_offset;
        entry->data_size = data_size;
        entry->data_crc32 = rd_u32le(raw + A7C2_IDX_OFF_DATA_CRC32);
        entry->source_group = rd_u16le(raw + A7C2_IDX_OFF_SOURCE_GROUP);
        entry->source_slot = rd_u16le(raw + A7C2_IDX_OFF_SOURCE_SLOT);
        entry->flags = flags;
        entry->index_position = position;
    }
    return A7C2_OK;
}

a7c2_status a7c2_pack_lookup(a7c2_pack *pack, const char *resource_key, a7c2_pack_entry *out_entry)
{
    uint8_t raw[A7C2_PACK_INDEX_ENTRY_SIZE];
    uint32_t lo;
    uint32_t hi;

    if (pack == NULL || pack->is_open == 0 || out_entry == NULL
        || !key_string_valid(resource_key)) {
        return A7C2_ERR_ARG;
    }
    lo = 0u;
    hi = pack->header.record_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        uint64_t off = (uint64_t)pack->header.index_offset
                     + (uint64_t)mid * (uint64_t)pack->header.index_entry_size;
        a7c2_status rc;
        int cmp;
        if (off > (uint64_t)0xFFFFFFFFu
            || off + (uint64_t)A7C2_PACK_INDEX_ENTRY_SIZE > (uint64_t)pack->file_size) {
            return A7C2_ERR_LAYOUT;
        }
        rc = pack_read(pack, (uint32_t)off, raw, A7C2_PACK_INDEX_ENTRY_SIZE);
        if (rc != A7C2_OK) {
            return rc;
        }
        if (!key_field_valid(raw)) {
            return A7C2_ERR_INDEX;
        }
        cmp = strncmp((const char *)raw, resource_key, A7C2_PACK_KEY_BYTES);
        if (cmp == 0) {
            return parse_index_entry(pack, mid, raw, resource_key, out_entry);
        }
        if (cmp < 0) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return A7C2_ERR_NOT_FOUND;
}

a7c2_status a7c2_pack_validate_index(a7c2_pack *pack)
{
    uint8_t raw[A7C2_PACK_INDEX_ENTRY_SIZE];
    uint8_t prev[A7C2_PACK_KEY_BYTES];
    uint64_t running;
    uint32_t i;
    int have_prev = 0;

    if (pack == NULL || pack->is_open == 0) {
        return A7C2_ERR_ARG;
    }
    running = (uint64_t)pack->header.data_offset;
    for (i = 0u; i < pack->header.record_count; i++) {
        uint64_t off = (uint64_t)pack->header.index_offset
                     + (uint64_t)i * (uint64_t)pack->header.index_entry_size;
        a7c2_pack_entry entry;
        a7c2_status rc;
        if (off > (uint64_t)0xFFFFFFFFu
            || off + (uint64_t)A7C2_PACK_INDEX_ENTRY_SIZE > (uint64_t)pack->file_size) {
            return A7C2_ERR_LAYOUT;
        }
        rc = pack_read(pack, (uint32_t)off, raw, A7C2_PACK_INDEX_ENTRY_SIZE);
        if (rc != A7C2_OK) {
            return rc;
        }
        if (!key_field_valid(raw)) {
            return A7C2_ERR_INDEX;
        }
        if (have_prev && strncmp((const char *)prev, (const char *)raw, A7C2_PACK_KEY_BYTES) >= 0) {
            return A7C2_ERR_INDEX;
        }
        rc = parse_index_entry(pack, i, raw, NULL, &entry);
        if (rc != A7C2_OK) {
            return rc;
        }
        if ((uint64_t)entry.data_offset != running) {
            return A7C2_ERR_LAYOUT;
        }
        running += (uint64_t)entry.data_size;
        if (running > (uint64_t)pack->header.total_size) {
            return A7C2_ERR_LAYOUT;
        }
        memcpy(prev, raw, A7C2_PACK_KEY_BYTES);
        have_prev = 1;
    }
    if (running != (uint64_t)pack->header.total_size) {
        return A7C2_ERR_LAYOUT;
    }
    return A7C2_OK;
}

a7c2_status a7c2_pack_cache_init(a7c2_pack_cache *cache)
{
    if (cache == NULL) {
        return A7C2_ERR_ARG;
    }
    if (sizeof(cache->slot_data) != (size_t)A7C2_CACHE_DATA_BYTES) {
        return A7C2_ERR_CACHE;
    }
    memset(cache, 0, sizeof(*cache));
    return A7C2_OK;
}

static int cache_find_slot(const a7c2_pack_cache *cache, const char *resource_key)
{
    uint32_t i;
    for (i = 0u; i < A7C2_CACHE_SLOTS; i++) {
        if (cache->slot_valid[i] != 0u
            && strncmp(cache->slot_key[i], resource_key, A7C2_PACK_KEY_BYTES) == 0) {
            return (int)i;
        }
    }
    return -1;
}

a7c2_status a7c2_pack_cache_get(a7c2_pack *pack, a7c2_pack_cache *cache,
                                const char *resource_key, a7c2_resource_view *out_view)
{
    a7c2_pack_entry entry;
    a7c2_status rc;
    uint64_t start_calls;
    uint64_t start_bytes;
    uint32_t victim;
    uint32_t i;
    int hit_slot;

    if (out_view != NULL) {
        memset(out_view, 0, sizeof(*out_view));
    }
    if (pack == NULL || pack->is_open == 0 || cache == NULL || out_view == NULL
        || !key_string_valid(resource_key)) {
        return A7C2_ERR_ARG;
    }
    cache->lookups++;
    hit_slot = cache_find_slot(cache, resource_key);
    if (hit_slot >= 0) {
        uint32_t s = (uint32_t)hit_slot;
        cache->hits++;
        cache->clock++;
        cache->slot_tick[s] = cache->clock;
        out_view->data = cache->slot_data[s];
        out_view->width = (uint32_t)cache->slot_width[s];
        out_view->height = (uint32_t)cache->slot_height[s];
        out_view->pixel_format = cache->slot_pixel_format[s];
        out_view->data_size = cache->slot_data_size[s];
        out_view->data_crc32 = cache->slot_data_crc32[s];
        out_view->source_record_id = cache->slot_source_record_id[s];
        out_view->source_group = cache->slot_source_group[s];
        out_view->source_slot = cache->slot_source_slot[s];
        out_view->index_position = cache->slot_index_position[s];
        out_view->cache_slot = s;
        out_view->hit = 1u;
        out_view->io_calls = 0u;
        out_view->io_bytes = 0u;
        return A7C2_OK;
    }

    cache->misses++;
    start_calls = pack->read_calls;
    start_bytes = pack->read_bytes;
    rc = a7c2_pack_lookup(pack, resource_key, &entry);
    if (rc != A7C2_OK) {
        return rc;
    }
    if (entry.data_size > A7C2_CACHE_SLOT_BYTES) {
        return A7C2_ERR_RECORD_TOO_LARGE;
    }

    victim = A7C2_CACHE_SLOTS;
    for (i = 0u; i < A7C2_CACHE_SLOTS; i++) {
        if (cache->slot_valid[i] == 0u) {
            victim = i;
            break;
        }
    }
    if (victim == A7C2_CACHE_SLOTS) {
        victim = 0u;
        for (i = 1u; i < A7C2_CACHE_SLOTS; i++) {
            if (cache->slot_tick[i] < cache->slot_tick[victim]) {
                victim = i;
            }
        }
        if (cache->slot_valid[victim] != 0u) {
            cache->slot_valid[victim] = 0u;
            cache->valid_count--;
            cache->evictions++;
        }
    }
    memset(cache->slot_key[victim], 0, A7C2_PACK_KEY_BYTES);
    rc = pack_read(pack, entry.data_offset, cache->slot_data[victim], entry.data_size);
    if (rc != A7C2_OK) {
        cache->slot_valid[victim] = 0u;
        return rc;
    }
    if (a7c2_crc32(cache->slot_data[victim], (size_t)entry.data_size) != entry.data_crc32) {
        cache->slot_valid[victim] = 0u;
        return A7C2_ERR_CRC_ENTRY;
    }

    memcpy(cache->slot_key[victim], entry.key, A7C2_PACK_KEY_BYTES);
    cache->slot_source_record_id[victim] = entry.source_record_id;
    cache->slot_pixel_format[victim] = entry.pixel_format;
    cache->slot_data_size[victim] = entry.data_size;
    cache->slot_data_crc32[victim] = entry.data_crc32;
    cache->slot_index_position[victim] = entry.index_position;
    cache->slot_width[victim] = entry.width;
    cache->slot_height[victim] = entry.height;
    cache->slot_source_group[victim] = entry.source_group;
    cache->slot_source_slot[victim] = entry.source_slot;
    cache->slot_valid[victim] = 1u;
    cache->clock++;
    cache->slot_tick[victim] = cache->clock;
    cache->valid_count++;
    if (cache->valid_count > cache->max_valid_count) {
        cache->max_valid_count = cache->valid_count;
    }

    out_view->data = cache->slot_data[victim];
    out_view->width = (uint32_t)entry.width;
    out_view->height = (uint32_t)entry.height;
    out_view->pixel_format = entry.pixel_format;
    out_view->data_size = entry.data_size;
    out_view->data_crc32 = entry.data_crc32;
    out_view->source_record_id = entry.source_record_id;
    out_view->source_group = entry.source_group;
    out_view->source_slot = entry.source_slot;
    out_view->index_position = entry.index_position;
    out_view->cache_slot = victim;
    out_view->hit = 0u;
    out_view->io_calls = (uint32_t)(pack->read_calls - start_calls);
    out_view->io_bytes = (uint32_t)(pack->read_bytes - start_bytes);
    return A7C2_OK;
}

void a7c2_pack_cache_get_stats(const a7c2_pack_cache *cache, a7c2_cache_stats *out_stats)
{
    if (cache == NULL || out_stats == NULL) {
        return;
    }
    out_stats->lookups = cache->lookups;
    out_stats->hits = cache->hits;
    out_stats->misses = cache->misses;
    out_stats->evictions = cache->evictions;
    out_stats->valid_count = cache->valid_count;
    out_stats->max_valid_count = cache->max_valid_count;
}

const char *a7c2_status_name(a7c2_status status)
{
    switch (status) {
    case A7C2_OK: return "A7C2_OK";
    case A7C2_ERR_ARG: return "A7C2_ERR_ARG";
    case A7C2_ERR_OPEN: return "A7C2_ERR_OPEN";
    case A7C2_ERR_IO: return "A7C2_ERR_IO";
    case A7C2_ERR_TRUNCATED: return "A7C2_ERR_TRUNCATED";
    case A7C2_ERR_MAGIC: return "A7C2_ERR_MAGIC";
    case A7C2_ERR_VERSION: return "A7C2_ERR_VERSION";
    case A7C2_ERR_HEADER: return "A7C2_ERR_HEADER";
    case A7C2_ERR_LIMIT: return "A7C2_ERR_LIMIT";
    case A7C2_ERR_OVERFLOW: return "A7C2_ERR_OVERFLOW";
    case A7C2_ERR_LAYOUT: return "A7C2_ERR_LAYOUT";
    case A7C2_ERR_INDEX: return "A7C2_ERR_INDEX";
    case A7C2_ERR_PIXFMT: return "A7C2_ERR_PIXFMT";
    case A7C2_ERR_CRC_ENTRY: return "A7C2_ERR_CRC_ENTRY";
    case A7C2_ERR_CRC_PACK: return "A7C2_ERR_CRC_PACK";
    case A7C2_ERR_NOT_FOUND: return "A7C2_ERR_NOT_FOUND";
    case A7C2_ERR_CACHE: return "A7C2_ERR_CACHE";
    case A7C2_ERR_RECORD_TOO_LARGE: return "A7C2_ERR_RECORD_TOO_LARGE";
    default: return "A7C2_ERR_UNKNOWN";
    }
}
#ifndef _SYS_ENDIAN_H_
#define _SYS_ENDIAN_H_

#include <stdint.h>

#define _LITTLE_ENDIAN 1234
#define _BIG_ENDIAN 4321
#define _PDP_ENDIAN 3412
#define _BYTE_ORDER _LITTLE_ENDIAN
#define LITTLE_ENDIAN _LITTLE_ENDIAN
#define BIG_ENDIAN _BIG_ENDIAN
#define PDP_ENDIAN _PDP_ENDIAN
#define BYTE_ORDER _BYTE_ORDER

static __inline uint16_t
bswap16(uint16_t value)
{
    return (uint16_t)((value << 8) | (value >> 8));
}

static __inline uint32_t
bswap32(uint32_t value)
{
    return ((uint32_t)bswap16((uint16_t)value) << 16) |
        bswap16((uint16_t)(value >> 16));
}

#define htobe16(x) bswap16(x)
#define htobe32(x) bswap32(x)
#define htobe64(x) bswap64(x)
#define be16toh(x) bswap16(x)
#define be32toh(x) bswap32(x)
#define be64toh(x) bswap64(x)
#define htole16(x) ((uint16_t)(x))
#define htole32(x) ((uint32_t)(x))
#define htole64(x) ((uint64_t)(x))
#define le16toh(x) ((uint16_t)(x))
#define le32toh(x) ((uint32_t)(x))
#define le64toh(x) ((uint64_t)(x))

static __inline uint16_t
be16dec(const void *buffer)
{
    const uint8_t *p = buffer;

    return ((uint16_t)p[0] << 8) | p[1];
}

static __inline uint16_t
le16dec(const void *buffer)
{
    const uint8_t *p = buffer;

    return ((uint16_t)p[1] << 8) | p[0];
}

static __inline uint32_t
be32dec(const void *buffer)
{
    const uint8_t *p = buffer;

    return ((uint32_t)be16dec(p) << 16) | be16dec(p + 2);
}

static __inline uint32_t
le32dec(const void *buffer)
{
    const uint8_t *p = buffer;

    return ((uint32_t)le16dec(p + 2) << 16) | le16dec(p);
}

static __inline void
be16enc(void *buffer, uint16_t value)
{
    uint8_t *p = buffer;

    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static __inline void
le16enc(void *buffer, uint16_t value)
{
    uint8_t *p = buffer;

    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static __inline void
be32enc(void *buffer, uint32_t value)
{
    uint8_t *p = buffer;

    be16enc(p, (uint16_t)(value >> 16));
    be16enc(p + 2, (uint16_t)value);
}

static __inline void
le32enc(void *buffer, uint32_t value)
{
    uint8_t *p = buffer;

    le16enc(p, (uint16_t)value);
    le16enc(p + 2, (uint16_t)(value >> 16));
}

/* Build the native little-endian value a word pair at a time. */
static __inline uint64_t
be64dec(const void *buffer)
{
    const uint8_t *p = buffer;
    uint64_t value;

    le32enc(&value, be32dec(p + 4));
    le32enc((uint8_t *)&value + 4, be32dec(p));
    return value;
}

static __inline uint64_t
le64dec(const void *buffer)
{
    const uint8_t *p = buffer;
    uint64_t value;

    le32enc(&value, le32dec(p));
    le32enc((uint8_t *)&value + 4, le32dec(p + 4));
    return value;
}

static __inline void
be64enc(void *buffer, uint64_t value)
{
    uint8_t *p = buffer;

    be32enc(p, le32dec((const uint8_t *)&value + 4));
    be32enc(p + 4, le32dec(&value));
}

static __inline void
le64enc(void *buffer, uint64_t value)
{
    uint8_t *p = buffer;

    le32enc(p, le32dec(&value));
    le32enc(p + 4, le32dec((const uint8_t *)&value + 4));
}

static __inline uint64_t
bswap64(uint64_t value)
{
    return be64dec(&value);
}

#endif

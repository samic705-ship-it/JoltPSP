#include "jar.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <limits.h>
#include <zlib.h>

#define MAX_MANIFEST 65536
#define MAX_COMPRESSED 131072
#define MAX_TAIL 65557

static unsigned int read16(const unsigned char *p)
{
    return (unsigned int)p[0] |
           ((unsigned int)p[1] << 8);
}

static uint32_t read32(const unsigned char *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void copyField(char *dest, size_t size,
                      const char *source)
{
    if (!size)
        return;

    snprintf(dest, size, "%s", source);
}

static char *trim(char *text)
{
    while (*text == ' ' || *text == '\t')
        text++;

    size_t length = strlen(text);

    while (length > 0 &&
          (text[length - 1] == ' ' ||
           text[length - 1] == '\t' ||
           text[length - 1] == '\r'))
    {
        text[--length] = 0;
    }

    return text;
}

static void parseField(char *line, JarInfo *info)
{
    char *separator = strchr(line, ':');

    if (!separator)
        return;

    *separator = 0;

    char *key = trim(line);
    char *value = trim(separator + 1);

    if (!strcasecmp(key, "MIDlet-Name"))
        copyField(info->name,
                  sizeof(info->name), value);

    else if (!strcasecmp(key, "MIDlet-Vendor"))
        copyField(info->vendor,
                  sizeof(info->vendor), value);

    else if (!strcasecmp(key, "MIDlet-Version"))
        copyField(info->version,
                  sizeof(info->version), value);

    else if (!strcasecmp(key, "MicroEdition-Profile"))
        copyField(info->profile,
                  sizeof(info->profile), value);

    else if (!strcasecmp(key, "MicroEdition-Configuration"))
        copyField(info->config,
                  sizeof(info->config), value);

    else if (!strcasecmp(key, "MIDlet-Permissions"))
        copyField(info->permissions,
                  sizeof(info->permissions), value);

    else if (!strcasecmp(key, "MIDlet-1"))
    {
        copyField(info->midlet,
                  sizeof(info->midlet), value);

        char *first = strchr(value, ',');

        if (first)
        {
            char *second = strchr(first + 1, ',');

            if (second)
            {
                copyField(info->mainClass,
                          sizeof(info->mainClass),
                          trim(second + 1));
            }
        }
    }
}

static int parseManifest(char *data, JarInfo *info)
{
    char logical[1024];
    size_t used = 0;

    logical[0] = 0;

    while (*data)
    {
        char *line = data;

        while (*data && *data != '\r' && *data != '\n')
            data++;

        if (*data)
        {
            char end = *data;
            *data++ = 0;

            if (end == '\r' && *data == '\n')
                data++;
        }

        if (line[0] == ' ')
        {
            size_t length = strlen(line + 1);

            if (length >= sizeof(logical) - used)
                return -10;

            memcpy(logical + used, line + 1, length + 1);
            used += length;
        }
        else
        {
            if (used)
                parseField(logical, info);

            if (!line[0])
                return 0;

            used = strlen(line);

            if (used >= sizeof(logical))
                return -10;

            memcpy(logical, line, used + 1);
        }
    }

    if (used)
        parseField(logical, info);

    return 0;
}

static int extractManifest(
    FILE *file,
    long fileSize,
    uint32_t offset,
    unsigned int method,
    uint32_t compressed,
    uint32_t original,
    uint32_t expectedCrc,
    JarInfo *info)
{
    unsigned char header[30];

    if (original == 0 ||
        original > MAX_MANIFEST ||
        compressed == 0 ||
        compressed > MAX_COMPRESSED)
        return -5;

    if ((uint64_t)offset + 30 > (uint64_t)fileSize)
        return -2;

    if (fseek(file, (long)offset, SEEK_SET) != 0)
        return -2;

    if (fread(header, 1, 30, file) != 30)
        return -2;

    if (read32(header) != 0x04034b50)
        return -2;

    if (read16(header + 6) & 1)
        return -7;

    if (read16(header + 8) != method)
        return -2;

    unsigned int nameLength = read16(header + 26);
    unsigned int extraLength = read16(header + 28);

    uint64_t dataOffset = (uint64_t)offset + 30 +
                          nameLength + extraLength;

    if (dataOffset + compressed > (uint64_t)fileSize)
        return -2;

    if (fseek(file, (long)dataOffset, SEEK_SET) != 0)
        return -2;

    unsigned char *input = malloc(compressed);
    unsigned char *output = malloc(original + 1);

    if (!input || !output)
    {
        free(input);
        free(output);
        return -4;
    }

    int result = 0;

    if (fread(input, 1, compressed, file) != compressed)
    {
        result = -2;
        goto cleanup;
    }

    if (method == 0)
    {
        if (compressed != original)
        {
            result = -2;
            goto cleanup;
        }

        memcpy(output, input, original);
    }
    else if (method == 8)
    {
        z_stream stream;

        memset(&stream, 0, sizeof(stream));

        stream.next_in = input;
        stream.avail_in = compressed;
        stream.next_out = output;
        stream.avail_out = original + 1;

        if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
        {
            result = -8;
            goto cleanup;
        }

        int status = inflate(&stream, Z_FINISH);

        if (status != Z_STREAM_END ||
            stream.total_out != original ||
            stream.total_in != compressed)
        {
            result = -8;
        }

        inflateEnd(&stream);

        if (result)
            goto cleanup;
    }
    else
    {
        result = -6;
        goto cleanup;
    }

    if ((uint32_t)crc32(0L, output, original)
        != expectedCrc)
    {
        result = -9;
        goto cleanup;
    }

    output[original] = 0;

    if (memchr(output, 0, original))
    {
        result = -10;
        goto cleanup;
    }

    info->manifestSize = original;

    result = parseManifest((char *)output, info);

cleanup:

    free(input);
    free(output);

    return result;
}

int jarInspect(const char *path, JarInfo *info)
{
    memset(info, 0, sizeof(*info));

    FILE *file = fopen(path, "rb");

    if (!file)
        return -1;

    int result = -2;
    unsigned char *tail = NULL;

    if (fseek(file, 0, SEEK_END) != 0)
        goto cleanup;

    long fileSize = ftell(file);

    if (fileSize < 22)
        goto cleanup;

    long tailSize = fileSize < MAX_TAIL
                  ? fileSize : MAX_TAIL;

    tail = malloc(tailSize);

    if (!tail)
    {
        result = -4;
        goto cleanup;
    }

    if (fseek(file, fileSize - tailSize, SEEK_SET) != 0)
        goto cleanup;

    if (fread(tail, 1, tailSize, file) != (size_t)tailSize)
        goto cleanup;

    long end = -1;

    for (long i = tailSize - 22; i >= 0; i--)
    {
        if (read32(tail + i) == 0x06054b50 &&
            i + 22 + read16(tail + i + 20) == tailSize)
        {
            end = i;
            break;
        }
    }

    if (end < 0)
        goto cleanup;

    if (read16(tail + end + 4) != 0 ||
        read16(tail + end + 6) != 0)
    {
        result = -11;
        goto cleanup;
    }

    unsigned int count = read16(tail + end + 10);
    uint32_t directorySize = read32(tail + end + 12);
    uint32_t directoryOffset = read32(tail + end + 16);

    if (count == 65535 ||
        directoryOffset == UINT32_MAX ||
        directorySize == UINT32_MAX)
    {
        result = -11;
        goto cleanup;
    }

    if ((uint64_t)directoryOffset + directorySize >
        (uint64_t)(fileSize - tailSize + end))
        goto cleanup;

    info->entries = count;

    free(tail);
    tail = NULL;

    if (fseek(file, (long)directoryOffset, SEEK_SET) != 0)
        goto cleanup;

    result = -3;

    for (unsigned int i = 0; i < count; i++)
    {
        unsigned char header[46];

        long position = ftell(file);

        if (position < 0 ||
            (uint64_t)position + 46 >
            (uint64_t)directoryOffset + directorySize)
        {
            result = -2;
            break;
        }

        if (fread(header, 1, 46, file) != 46 ||
            read32(header) != 0x02014b50)
        {
            result = -2;
            break;
        }

        unsigned int flags = read16(header + 8);
        unsigned int method = read16(header + 10);

        uint32_t crc = read32(header + 16);
        uint32_t compressed = read32(header + 20);
        uint32_t original = read32(header + 24);

        unsigned int nameLength = read16(header + 28);
        unsigned int extraLength = read16(header + 30);
        unsigned int commentLength = read16(header + 32);

        uint32_t offset = read32(header + 42);

        uint64_t next = (uint64_t)position + 46 +
                        nameLength + extraLength +
                        commentLength;

        if (next > (uint64_t)directoryOffset + directorySize)
        {
            result = -2;
            break;
        }

        if (nameLength == 20)
        {
            char name[21];

            if (fread(name, 1, 20, file) != 20)
            {
                result = -2;
                break;
            }

            name[20] = 0;

            if (!strcasecmp(name, "META-INF/MANIFEST.MF"))
            {
                if (flags & 1)
                {
                    result = -7;
                    break;
                }

                result = extractManifest(
                    file, fileSize, offset,
                    method, compressed,
                    original, crc, info
                );

                break;
            }
        }

        if (fseek(file, (long)next, SEEK_SET) != 0)
        {
            result = -2;
            break;
        }
    }

cleanup:

    free(tail);
    fclose(file);

    return result;
}

const char *jarError(int code)
{
    switch (code)
    {
        case 0: return "OK";
        case -1: return "Cannot open file";
        case -2: return "Invalid ZIP structure";
        case -3: return "Manifest not found";
        case -4: return "Insufficient memory";
        case -5: return "Invalid manifest size";
        case -6: return "Unsupported compression";
        case -7: return "Encrypted archive";
        case -8: return "Decompression failed";
        case -9: return "Manifest CRC mismatch";
        case -10: return "Invalid manifest";
        case -11: return "ZIP64/multidisk unsupported";
        default: return "Unknown error";
    }
}

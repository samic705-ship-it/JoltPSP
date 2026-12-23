#include "classloader.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define CLASS_LIMIT (512 * 1024)
#define COMPRESSED_LIMIT (1024 * 1024)

static uint16_t le16(const unsigned char *p)
{
    return (uint16_t)p[0] |
           ((uint16_t)p[1] << 8);
}

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint16_t be16(const unsigned char *p)
{
    return ((uint16_t)p[0] << 8) |
            (uint16_t)p[1];
}

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) |
           (uint32_t)p[3];
}

static int contains(
    const unsigned char *data,
    size_t length,
    const char *text)
{
    size_t n = strlen(text);

    if (length < n)
        return 0;

    for (size_t i = 0; i <= length - n; i++)
    {
        if (memcmp(data + i, text, n) == 0)
            return 1;
    }

    return 0;
}

static void detectAPIs(
    const unsigned char *data,
    size_t length,
    JavaClassInfo *info)
{
    if (contains(data, length, "javax/microedition/m3g/"))
        info->hasM3G = 1;

    if (contains(data, length, "com/mascotcapsule/"))
        info->hasMascot = 1;

    if (contains(data, length, "javax/microedition/lcdui/") ||
        contains(data, length, "javax/microedition/midlet/"))
        info->hasMIDP = 1;

    if (contains(data, length, "com/nokia/mid/"))
        info->hasNokia = 1;

    if (contains(data, length, "javax/microedition/media/"))
        info->hasMedia = 1;
}

static int parseClass(
    const unsigned char *data,
    size_t size,
    JavaClassInfo *info)
{
    if (size < 10)
        return -5;

    if (be32(data) != 0xCAFEBABE)
        return -5;

    info->minor = be16(data + 4);
    info->major = be16(data + 6);
    info->constants = be16(data + 8);
    info->size = size;

    if (info->constants < 1)
        return -6;

    size_t pos = 10;

    for (unsigned int i = 1;
         i < info->constants;
         i++)
    {
        if (pos >= size)
            return -6;

        unsigned int tag = data[pos++];
        size_t skip = 0;

        switch (tag)
        {
            case 1:
            {
                if (size - pos < 2)
                    return -6;

                unsigned int length = be16(data + pos);

                pos += 2;

                if (length > size - pos)
                    return -6;

                detectAPIs(data + pos, length, info);

                pos += length;
                break;
            }

            case 3:
            case 4:
                skip = 4;
                break;

            case 5:
            case 6:
                skip = 8;
                i++;

                if (i >= info->constants)
                    return -6;

                break;

            case 7:
            case 8:
            case 16:
            case 19:
            case 20:
                skip = 2;
                break;

            case 9:
            case 10:
            case 11:
            case 12:
            case 17:
            case 18:
                skip = 4;
                break;

            case 15:
                skip = 3;
                break;

            default:
                return -6;
        }

        if (skip > size - pos)
            return -6;

        pos += skip;
    }

    if (size - pos < 8)
        return -6;

    return 0;
}

static int loadEntry(
    FILE *file,
    long fileSize,
    uint32_t offset,
    unsigned int method,
    uint32_t compressed,
    uint32_t original,
    uint32_t expectedCRC,
    JavaClassInfo *info)
{
    unsigned char header[30];

    if (original == 0 ||
        original > CLASS_LIMIT ||
        compressed == 0 ||
        compressed > COMPRESSED_LIMIT)
        return -7;

    if ((uint64_t)offset + 30 > (uint64_t)fileSize)
        return -2;

    if (fseek(file, (long)offset, SEEK_SET))
        return -2;

    if (fread(header, 1, 30, file) != 30)
        return -2;

    if (le32(header) != 0x04034b50)
        return -2;

    if (le16(header + 6) & 1)
        return -8;

    if (le16(header + 8) != method)
        return -2;

    uint64_t start = (uint64_t)offset + 30 +
                     le16(header + 26) +
                     le16(header + 28);

    if (start + compressed > (uint64_t)fileSize)
        return -2;

    if (fseek(file, (long)start, SEEK_SET))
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
        goto done;
    }

    if (method == 0)
    {
        if (compressed != original)
        {
            result = -2;
            goto done;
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
            result = -9;
            goto done;
        }

        int status = inflate(&stream, Z_FINISH);

        if (status != Z_STREAM_END ||
            stream.total_out != original ||
            stream.total_in != compressed)
            result = -9;

        inflateEnd(&stream);

        if (result)
            goto done;
    }
    else
    {
        result = -8;
        goto done;
    }

    if ((uint32_t)crc32(0L, output, original)
        != expectedCRC)
    {
        result = -10;
        goto done;
    }

    result = parseClass(output, original, info);

done:

    free(input);
    free(output);

    return result;
}

int inspectClass(
    const char *jarPath,
    const char *className,
    JavaClassInfo *info)
{
    memset(info, 0, sizeof(*info));

    if (!className || !className[0])
        return -11;

    char target[320];

    size_t length = strlen(className);

    if (length + 7 > sizeof(target))
        return -11;

    for (size_t i = 0; i < length; i++)
    {
        target[i] = className[i] == '.'
                  ? '/' : className[i];
    }

    memcpy(target + length, ".class", 7);

    size_t targetLength = length + 6;

    FILE *file = fopen(jarPath, "rb");

    if (!file)
        return -1;

    unsigned char *tail = NULL;

    int result = -2;

    if (fseek(file, 0, SEEK_END))
        goto cleanup;

    long fileSize = ftell(file);

    if (fileSize < 22)
        goto cleanup;

    long tailSize = fileSize < 65557
                  ? fileSize : 65557;

    tail = malloc(tailSize);

    if (!tail)
    {
        result = -4;
        goto cleanup;
    }

    if (fseek(file, fileSize - tailSize, SEEK_SET))
        goto cleanup;

    if (fread(tail, 1, tailSize, file) != (size_t)tailSize)
        goto cleanup;

    long end = -1;

    for (long i = tailSize - 22; i >= 0; i--)
    {
        if (le32(tail + i) == 0x06054b50 &&
            i + 22 + le16(tail + i + 20) == tailSize)
        {
            end = i;
            break;
        }
    }

    if (end < 0)
        goto cleanup;

    if (le16(tail + end + 4) ||
        le16(tail + end + 6))
        goto cleanup;

    unsigned int count = le16(tail + end + 10);

    uint32_t directorySize = le32(tail + end + 12);
    uint32_t directoryOffset = le32(tail + end + 16);

    uint64_t directoryEnd =
        (uint64_t)directoryOffset + directorySize;

    if (directoryEnd >
        (uint64_t)(fileSize - tailSize + end))
        goto cleanup;

    free(tail);
    tail = NULL;

    if (fseek(file, (long)directoryOffset, SEEK_SET))
        goto cleanup;

    result = -3;

    for (unsigned int i = 0; i < count; i++)
    {
        unsigned char header[46];

        long position = ftell(file);

        if (position < 0 ||
            (uint64_t)position + 46 > directoryEnd)
        {
            result = -2;
            break;
        }

        if (fread(header, 1, 46, file) != 46 ||
            le32(header) != 0x02014b50)
        {
            result = -2;
            break;
        }

        unsigned int nameLength = le16(header + 28);
        unsigned int extraLength = le16(header + 30);
        unsigned int commentLength = le16(header + 32);

        uint64_t next = (uint64_t)position + 46 +
                        nameLength + extraLength +
                        commentLength;

        if (next > directoryEnd)
        {
            result = -2;
            break;
        }

        if (nameLength == targetLength)
        {
            char name[320];

            if (fread(name, 1, nameLength, file)
                != nameLength)
            {
                result = -2;
                break;
            }

            if (!memcmp(name, target, targetLength))
            {
                if (le16(header + 8) & 1)
                {
                    result = -8;
                    break;
                }

                result = loadEntry(
                    file,
                    fileSize,
                    le32(header + 42),
                    le16(header + 10),
                    le32(header + 20),
                    le32(header + 24),
                    le32(header + 16),
                    info
                );

                break;
            }
        }

        if (fseek(file, (long)next, SEEK_SET))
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

const char *classError(int code)
{
    switch (code)
    {
        case 0: return "Class loaded";
        case -1: return "Cannot open JAR";
        case -2: return "Invalid ZIP structure";
        case -3: return "Main class not found";
        case -4: return "Insufficient memory";
        case -5: return "Invalid Java class";
        case -6: return "Invalid constant pool";
        case -7: return "Class exceeds size limits";
        case -8: return "Unsupported ZIP entry";
        case -9: return "Decompression failed";
        case -10: return "Class CRC mismatch";
        case -11: return "Missing main class name";
        default: return "Unknown class error";
    }
}

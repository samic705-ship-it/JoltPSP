#ifndef JOLT_CLASSLOADER_H
#define JOLT_CLASSLOADER_H

#include <stdint.h>

typedef struct
{
    uint16_t major;
    uint16_t minor;
    uint16_t constants;

    unsigned int size;

    int hasM3G;
    int hasMascot;
    int hasMIDP;
    int hasNokia;
    int hasMedia;

} JavaClassInfo;

int inspectClass(
    const char *jarPath,
    const char *className,
    JavaClassInfo *info
);

const char *classError(int code);

#endif

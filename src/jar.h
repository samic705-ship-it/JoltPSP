#ifndef JOLT_JAR_H
#define JOLT_JAR_H

typedef struct
{
    char name[128];
    char vendor[128];
    char version[64];
    char profile[64];
    char config[64];
    char midlet[512];
    char mainClass[256];
    char permissions[256];

    unsigned int manifestSize;
    unsigned int entries;
} JarInfo;

int jarInspect(const char *path, JarInfo *info);
const char *jarError(int code);

#endif

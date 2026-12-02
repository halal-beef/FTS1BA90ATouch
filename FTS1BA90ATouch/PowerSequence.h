#pragma once

#define FTS_POWER_DVDD 0
#define FTS_POWER_AVDD 1
#define FTS_POWER_RAIL_COUNT 2

typedef long (*FTS_POWER_WRITE)(void *Context, unsigned int Rail, int Enable);

typedef struct _FTS_POWER_STATE
{
    unsigned char MayBeOn[FTS_POWER_RAIL_COUNT];
} FTS_POWER_STATE;

long FtsPowerSequenceOn(FTS_POWER_STATE *State, FTS_POWER_WRITE Write, void *Context);
long FtsPowerSequenceOff(FTS_POWER_STATE *State, FTS_POWER_WRITE Write, void *Context);

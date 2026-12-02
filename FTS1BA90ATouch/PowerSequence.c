#include "PowerSequence.h"

long
FtsPowerSequenceOff(FTS_POWER_STATE *State, FTS_POWER_WRITE Write, void *Context)
{
    unsigned int rail = FTS_POWER_RAIL_COUNT;
    long result = 0;
    long status;

    while (rail)
    {
        --rail;
        if (!State->MayBeOn[rail])
        {
            continue;
        }
        status = Write(Context, rail, 0);
        if (status >= 0)
        {
            State->MayBeOn[rail] = 0;
        }
        else if (result >= 0)
        {
            result = status;
        }
    }
    return result;
}

long
FtsPowerSequenceOn(FTS_POWER_STATE *State, FTS_POWER_WRITE Write, void *Context)
{
    unsigned int rail;
    long status;

    for (rail = 0; rail < FTS_POWER_RAIL_COUNT; ++rail)
    {
        State->MayBeOn[rail] = 1;
        status = Write(Context, rail, 1);
        if (status < 0)
        {
            FtsPowerSequenceOff(State, Write, Context);
            return status;
        }
    }
    return 0;
}

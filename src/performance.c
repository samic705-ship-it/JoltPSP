#include <psppower.h>
#include "performance.h"

int performance_init(void)
{
    return scePowerSetClockFrequency(333,333,166);
}

int performance_toggle(void)
{
    if (scePowerGetCpuClockFrequencyInt() > 222)
        return scePowerSetClockFrequency(222,222,111);

    return scePowerSetClockFrequency(333,333,166);
}

int performance_cpu(void)
{
    return scePowerGetCpuClockFrequencyInt();
}

int performance_bus(void)
{
    return scePowerGetBusClockFrequencyInt();
}

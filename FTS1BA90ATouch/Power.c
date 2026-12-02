#include "Device.h"
#include <gpio.h>

static NTSTATUS
WritePowerPin(void *Context, unsigned int Rail, int Enable)
{
    PDEVICE_CONTEXT device = Context;
    WDF_MEMORY_DESCRIPTOR memory;
    WDF_REQUEST_SEND_OPTIONS options;
    UCHAR value = Enable ? 1 : 0;
    NTSTATUS status;

    if (!device->PowerGpioTargets[Rail])
    {
        return STATUS_INVALID_DEVICE_STATE;
    }
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&memory, &value, sizeof(value));
    WDF_REQUEST_SEND_OPTIONS_INIT(&options, WDF_REQUEST_SEND_OPTION_TIMEOUT);
    WDF_REQUEST_SEND_OPTIONS_SET_TIMEOUT(&options, WDF_REL_TIMEOUT_IN_MS(FTS1BA90A_IO_TIMEOUT_MS));
    status = WdfIoTargetSendIoctlSynchronously(
        device->PowerGpioTargets[Rail], NULL, IOCTL_GPIO_WRITE_PINS, &memory, NULL, &options, NULL);
    if (!NT_SUCCESS(status))
    {
        KdPrintEx((DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL,
                   "FTS1BA90A: GPIO rail %u value %u failed: 0x%08lx\n", Rail, value, status));
    }
    return status;
}

NTSTATUS
FtsPowerOn(_In_ PDEVICE_CONTEXT Device)
{
    if (!Device->PowerGpioCount)
    {
        return STATUS_SUCCESS;
    }
    return FtsPowerSequenceOn(&Device->PowerState, WritePowerPin, Device);
}

NTSTATUS
FtsPowerOff(_In_ PDEVICE_CONTEXT Device)
{
    return FtsPowerSequenceOff(&Device->PowerState, WritePowerPin, Device);
}

VOID
FtsClosePowerGpios(_In_ PDEVICE_CONTEXT Device)
{
    ULONG rail;

    FtsPowerOff(Device);
    for (rail = 0; rail < FTS_POWER_RAIL_COUNT; ++rail)
    {
        if (Device->PowerGpioTargets[rail])
        {
            WdfIoTargetClose(Device->PowerGpioTargets[rail]);
            WdfObjectDelete(Device->PowerGpioTargets[rail]);
            Device->PowerGpioTargets[rail] = NULL;
        }
    }
    Device->PowerGpioCount = 0;
    RtlZeroMemory(&Device->PowerState, sizeof(Device->PowerState));
}

NTSTATUS
FtsOpenPowerGpios(_In_ PDEVICE_CONTEXT Device)
{
    ULONG rail;
    NTSTATUS status;

    RtlZeroMemory(&Device->PowerState, sizeof(Device->PowerState));
    for (rail = 0; rail < Device->PowerGpioCount; ++rail)
    {
        WDF_IO_TARGET_OPEN_PARAMS open;
        DECLARE_UNICODE_STRING_SIZE(path, RESOURCE_HUB_PATH_SIZE);
        WDFIOTARGET target;

        status = RESOURCE_HUB_CREATE_PATH_FROM_ID(&path, Device->PowerGpioIds[rail].LowPart,
                                                  Device->PowerGpioIds[rail].HighPart);
        if (!NT_SUCCESS(status))
        {
            goto Failure;
        }
        status = WdfIoTargetCreate(Device->Device, WDF_NO_OBJECT_ATTRIBUTES, &target);
        if (!NT_SUCCESS(status))
        {
            goto Failure;
        }
        WDF_IO_TARGET_OPEN_PARAMS_INIT_OPEN_BY_NAME(&open, &path, GENERIC_WRITE);
        open.ShareAccess = 0;
        status = WdfIoTargetOpen(target, &open);
        if (!NT_SUCCESS(status))
        {
            WdfObjectDelete(target);
            goto Failure;
        }
        Device->PowerGpioTargets[rail] = target;
        Device->PowerState.MayBeOn[rail] = 1;
    }
    return STATUS_SUCCESS;

Failure:
    FtsClosePowerGpios(Device);
    return status;
}

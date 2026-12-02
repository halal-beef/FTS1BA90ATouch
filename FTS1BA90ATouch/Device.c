/*++

Copyright (C) Microsoft Corporation, All Rights Reserved.

SPDX-License-Identifier: GPL-2.0
Copyright (c) 2017  Samsung Electronics Co., Ltd.
Copyright (c) 2017  Andi Shyti <andi@etezian.org>
                    Andi Shyti <andi.shyti@samsung.com>

Copyright (c) 2022 - 2023  Morc - Richard Gráčik
Copyright (c) 2026 Umer Uddin

Module Name:


    FTS1BA90ATouch.c

Abstract:

    This module contains the implementation of the driver

Environment:

    Windows Driver Framework (WDF)

--*/

#include "Device.h"

NTSTATUS
RequestGetHidXferPacket_ToReadFromDevice(_In_ WDFREQUEST Request, _Out_ HID_XFER_PACKET *Packet)
{
    NTSTATUS status;
    WDF_REQUEST_PARAMETERS params;

    WDF_REQUEST_PARAMETERS_INIT(&params);
    WdfRequestGetParameters(Request, &params);

    if (params.Parameters.DeviceIoControl.OutputBufferLength < sizeof(HID_XFER_PACKET))
    {
        status = STATUS_BUFFER_TOO_SMALL;
        KdPrint(("RequestGetHidXferPacket: invalid HID_XFER_PACKET\n"));
        return status;
    }

    RtlCopyMemory(Packet, WdfRequestWdmGetIrp(Request)->UserBuffer, sizeof(HID_XFER_PACKET));
    return STATUS_SUCCESS;
}

NTSTATUS
RequestGetHidXferPacket_ToWriteToDevice(_In_ WDFREQUEST Request, _Out_ HID_XFER_PACKET *Packet)
{
    NTSTATUS status;
    WDF_REQUEST_PARAMETERS params;

    WDF_REQUEST_PARAMETERS_INIT(&params);
    WdfRequestGetParameters(Request, &params);

    if (params.Parameters.DeviceIoControl.InputBufferLength < sizeof(HID_XFER_PACKET))
    {
        status = STATUS_BUFFER_TOO_SMALL;
        KdPrint(("RequestGetHidXferPacket: invalid HID_XFER_PACKET\n"));
        return status;
    }

    RtlCopyMemory(Packet, WdfRequestWdmGetIrp(Request)->UserBuffer, sizeof(HID_XFER_PACKET));
    return STATUS_SUCCESS;
}

static UCHAR FTS1BA90A_READ_ALL_EVENTS[] = {0x61};
static UCHAR FTS1BA90A_READ_ONE_EVENT[] = {0x60};
static UCHAR FTS1BA90A_CLEAR_EVENT_STACK[] = {0x62};
static UCHAR FTS1BA90A_SENSE_ON[] = {0x10};
static UCHAR FTS1BA90A_TOUCH_FUNCTION[] = {0x30, 0x01, 0x00};
static UCHAR FTS1BA90A_RESET[] = {0xfa, 0x20, 0x00, 0x00, 0x24, 0x81};

ULONG XRevert = 0;
ULONG YRevert = 0;
ULONG XYExchange = 0;
ULONG XMin = 0;
ULONG XMax = 1199;
ULONG YMin = 0;
ULONG YMax = 1919;

#define DEFINE_GUID2(name, l, w1, w2, b1, b2, b3, b4, b5, b6, b7, b8)                              \
    EXTERN_C const GUID DECLSPEC_SELECTANY name = {l, w1, w2, {b1, b2, b3, b4, b5, b6, b7, b8}}

typedef struct
{
    BYTE reportId;                           // Report ID = 0x54 (84) 'T'
                                             // Collection: TouchScreen
    BYTE DIG_TouchScreenContactCountMaximum; // Usage 0x000D0055: Contact Count Maximum, Value = 0
                                             // to 8
} featureReport54_t;

typedef struct __declspec(align(2))
{
    BYTE DIG_TouchScreenFingerState;             // Usage 0x000D0042: Tip Switch, Value = 0 to 1
    BYTE DIG_TouchScreenFingerContactIdentifier; // Usage 0x000D0051: Contact Identifier, Value = 0
                                                 // to 1
    BYTE GD_TouchScreenFingerXL;                 // Usage 0x00010030: X, Value = 0 to 32767
    BYTE GD_TouchScreenFingerXH;                 // Usage 0x00010030: X, Value = 0 to 32767
    BYTE GD_TouchScreenFingerYL;                 // Usage 0x00010031: Y, Value = 0 to 32767
    BYTE GD_TouchScreenFingerYH;                 // Usage 0x00010031: Y, Value = 0 to 32767
} inputpoint;

typedef struct __declspec(align(2))
{
    BYTE reportId; // Report ID = 0x54 (84) 'T'
                   // Collection: TouchScreen Finger
    BYTE points[FTS1BA90A_MAX_CONTACTS * 6];

    BYTE DIG_TouchScreenContactCount; // Usage 0x000D0054: Contact Count, Value = 0 to 8
} inputReport54_t;

//
// This is the default report descriptor for the virtual Hid device returned
// by the mini driver in response to IOCTL_HID_GET_REPORT_DESCRIPTOR.
//

HID_REPORT_DESCRIPTOR G_DefaultReportDescriptor[] = {
    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x04, //   (LOCAL)USAGE              0x000D0004 Touch Screen(Application Collection)
    0xA1, 0x01, //   (MAIN)COLLECTION         0x01 Application(Usage = 0x000D0004: Page = Digitizer
                //   Device Page, Usage = Touch Screen, Type = Application Collection)
    0x85, 0x54, //     (GLOBAL)REPORT_ID          0x54 (84) 'T'

    0x09, 0x22, //     (LOCAL)USAGE              0x000D0022 Finger(Logical Collection)
    0xA1, 0x02, //     (MAIN)COLLECTION         0x02 Logical(Usage = 0x000D0022: Page = Digitizer
                //     Device Page, Usage = Finger, Type = Logical Collection)
    0x09, 0x42, //       (LOCAL)USAGE              0x000D0042 Tip Switch(Momentary Control)
    0x14,       //    (GLOBAL)LOGICAL_MINIMUM(0)
    0x25, 0x01, //       (GLOBAL)LOGICAL_MAXIMUM    0x01 (1)
    0x75, 0x01, //       (GLOBAL)REPORT_SIZE        0x01 (1) Number of bits per field
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x32, //       (LOCAL)USAGE              0x000D0032 In Range(Momentary Control)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x47, //       (LOCAL)USAGE              0x000D0047 Confidence(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x95, 0x05, //       (GLOBAL)REPORT_COUNT       0x05 (5) Number of fields
    0x81, 0x03, //       (MAIN)INPUT              0x00000003 (5 fields x 1 bit) 1 = Constant 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x75, 0x08, //       (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x09, 0x51, //       (LOCAL)USAGE              0x000D0051 Contact Identifier(Dynamic Value)
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x05, 0x01, //       (GLOBAL)USAGE_PAGE         0x0001 Generic Desktop Page
    0x26, 0x38, 0x04, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (1080)    //46 47
    0x75, 0x10,       //       (GLOBAL)REPORT_SIZE        0x10 (16) Number of bits per field
    0x09, 0x30,       //       (LOCAL)USAGE              0x00010030 X(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x26, 0xCA, 0x08, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (2250)    //55 56
    0x09, 0x31,       //       (LOCAL)USAGE              0x00010031 Y(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0xC0, // (MAIN)   END_COLLECTION     Logical

    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x22, //     (LOCAL)USAGE              0x000D0022 Finger(Logical Collection)
    0xA1, 0x02, //     (MAIN)COLLECTION         0x02 Logical(Usage = 0x000D0022: Page = Digitizer
                //     Device Page, Usage = Finger, Type = Logical Collection)
    0x09, 0x42, //       (LOCAL)USAGE              0x000D0042 Tip Switch(Momentary Control)
    0x25, 0x01, //       (GLOBAL)LOGICAL_MAXIMUM    0x01 (1)
    0x75, 0x01, //       (GLOBAL)REPORT_SIZE        0x01 (1) Number of bits per field
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x32, //       (LOCAL)USAGE              0x000D0032 In Range(Momentary Control)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x47, //       (LOCAL)USAGE              0x000D0047 Confidence(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x95, 0x05, //       (GLOBAL)REPORT_COUNT       0x05 (5) Number of fields
    0x81, 0x03, //       (MAIN)INPUT              0x00000003 (5 fields x 1 bit) 1 = Constant 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x75, 0x08, //       (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x09, 0x51, //       (LOCAL)USAGE              0x000D0051 Contact Identifier(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x05, 0x01, //       (GLOBAL)USAGE_PAGE         0x0001 Generic Desktop Page
    0x26, 0x38, 0x04, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (1080)    //99 100
    0x75, 0x10,       //       (GLOBAL)REPORT_SIZE        0x10 (16) Number of bits per field
    0x09, 0x30,       //       (LOCAL)USAGE              0x00010030 X(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x26, 0xCA, 0x08, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (2250)    //108 109
    0x09, 0x31,       //       (LOCAL)USAGE              0x00010031 Y(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0xC0, // (MAIN)   END_COLLECTION     Logical

    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x22, //     (LOCAL)USAGE              0x000D0022 Finger(Logical Collection)
    0xA1, 0x02, //     (MAIN)COLLECTION         0x02 Logical(Usage = 0x000D0022: Page = Digitizer
                //     Device Page, Usage = Finger, Type = Logical Collection)
    0x09, 0x42, //       (LOCAL)USAGE              0x000D0042 Tip Switch(Momentary Control)
    0x25, 0x01, //       (GLOBAL)LOGICAL_MAXIMUM    0x01 (1)
    0x75, 0x01, //       (GLOBAL)REPORT_SIZE        0x01 (1) Number of bits per field
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x32, //       (LOCAL)USAGE              0x000D0032 In Range(Momentary Control)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x47, //       (LOCAL)USAGE              0x000D0047 Confidence(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x95, 0x05, //       (GLOBAL)REPORT_COUNT       0x05 (5) Number of fields
    0x81, 0x03, //       (MAIN)INPUT              0x00000003 (5 fields x 1 bit) 1 = Constant 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x75, 0x08, //       (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x09, 0x51, //       (LOCAL)USAGE              0x000D0051 Contact Identifier(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x05, 0x01, //       (GLOBAL)USAGE_PAGE         0x0001 Generic Desktop Page
    0x26, 0x38, 0x04, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (1080)    //99 100
    0x75, 0x10,       //       (GLOBAL)REPORT_SIZE        0x10 (16) Number of bits per field
    0x09, 0x30,       //       (LOCAL)USAGE              0x00010030 X(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x26, 0xCA, 0x08, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (2250)    //108 109
    0x09, 0x31,       //       (LOCAL)USAGE              0x00010031 Y(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0xC0, // (MAIN)   END_COLLECTION     Logical

    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x22, //     (LOCAL)USAGE              0x000D0022 Finger(Logical Collection)
    0xA1, 0x02, //     (MAIN)COLLECTION         0x02 Logical(Usage = 0x000D0022: Page = Digitizer
                //     Device Page, Usage = Finger, Type = Logical Collection)
    0x09, 0x42, //       (LOCAL)USAGE              0x000D0042 Tip Switch(Momentary Control)
    0x25, 0x01, //       (GLOBAL)LOGICAL_MAXIMUM    0x01 (1)
    0x75, 0x01, //       (GLOBAL)REPORT_SIZE        0x01 (1) Number of bits per field
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x32, //       (LOCAL)USAGE              0x000D0032 In Range(Momentary Control)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x47, //       (LOCAL)USAGE              0x000D0047 Confidence(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x95, 0x05, //       (GLOBAL)REPORT_COUNT       0x05 (5) Number of fields
    0x81, 0x03, //       (MAIN)INPUT              0x00000003 (5 fields x 1 bit) 1 = Constant 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x75, 0x08, //       (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x09, 0x51, //       (LOCAL)USAGE              0x000D0051 Contact Identifier(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x05, 0x01, //       (GLOBAL)USAGE_PAGE         0x0001 Generic Desktop Page
    0x26, 0x38, 0x04, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (1080)    //99 100
    0x75, 0x10,       //       (GLOBAL)REPORT_SIZE        0x10 (16) Number of bits per field
    0x09, 0x30,       //       (LOCAL)USAGE              0x00010030 X(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x26, 0xCA, 0x08, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (2250)    //108 109
    0x09, 0x31,       //       (LOCAL)USAGE              0x00010031 Y(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0xC0, // (MAIN)   END_COLLECTION     Logical

    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x22, //     (LOCAL)USAGE              0x000D0022 Finger(Logical Collection)
    0xA1, 0x02, //     (MAIN)COLLECTION         0x02 Logical(Usage = 0x000D0022: Page = Digitizer
                //     Device Page, Usage = Finger, Type = Logical Collection)
    0x09, 0x42, //       (LOCAL)USAGE              0x000D0042 Tip Switch(Momentary Control)
    0x25, 0x01, //       (GLOBAL)LOGICAL_MAXIMUM    0x01 (1)
    0x75, 0x01, //       (GLOBAL)REPORT_SIZE        0x01 (1) Number of bits per field
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x32, //       (LOCAL)USAGE              0x000D0032 In Range(Momentary Control)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x47, //       (LOCAL)USAGE              0x000D0047 Confidence(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x95, 0x05, //       (GLOBAL)REPORT_COUNT       0x05 (5) Number of fields
    0x81, 0x03, //       (MAIN)INPUT              0x00000003 (5 fields x 1 bit) 1 = Constant 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x75, 0x08, //       (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x09, 0x51, //       (LOCAL)USAGE              0x000D0051 Contact Identifier(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x05, 0x01, //       (GLOBAL)USAGE_PAGE         0x0001 Generic Desktop Page
    0x26, 0x38, 0x04, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (1080)    //99 100
    0x75, 0x10,       //       (GLOBAL)REPORT_SIZE        0x10 (16) Number of bits per field
    0x09, 0x30,       //       (LOCAL)USAGE              0x00010030 X(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x26, 0xCA, 0x08, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (2250)    //108 109
    0x09, 0x31,       //       (LOCAL)USAGE              0x00010031 Y(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0xC0, // (MAIN)   END_COLLECTION     Logical

    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x22, //     (LOCAL)USAGE              0x000D0022 Finger(Logical Collection)
    0xA1, 0x02, //     (MAIN)COLLECTION         0x02 Logical(Usage = 0x000D0022: Page = Digitizer
                //     Device Page, Usage = Finger, Type = Logical Collection)
    0x09, 0x42, //       (LOCAL)USAGE              0x000D0042 Tip Switch(Momentary Control)
    0x25, 0x01, //       (GLOBAL)LOGICAL_MAXIMUM    0x01 (1)
    0x75, 0x01, //       (GLOBAL)REPORT_SIZE        0x01 (1) Number of bits per field
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x32, //       (LOCAL)USAGE              0x000D0032 In Range(Momentary Control)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x47, //       (LOCAL)USAGE              0x000D0047 Confidence(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x95, 0x05, //       (GLOBAL)REPORT_COUNT       0x05 (5) Number of fields
    0x81, 0x03, //       (MAIN)INPUT              0x00000003 (5 fields x 1 bit) 1 = Constant 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x75, 0x08, //       (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x09, 0x51, //       (LOCAL)USAGE              0x000D0051 Contact Identifier(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x05, 0x01, //       (GLOBAL)USAGE_PAGE         0x0001 Generic Desktop Page
    0x26, 0x38, 0x04, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (1080)    //99 100
    0x75, 0x10,       //       (GLOBAL)REPORT_SIZE        0x10 (16) Number of bits per field
    0x09, 0x30,       //       (LOCAL)USAGE              0x00010030 X(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x26, 0xCA, 0x08, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (2250)    //108 109
    0x09, 0x31,       //       (LOCAL)USAGE              0x00010031 Y(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0xC0, // (MAIN)   END_COLLECTION     Logical

    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x22, //     (LOCAL)USAGE              0x000D0022 Finger(Logical Collection)
    0xA1, 0x02, //     (MAIN)COLLECTION         0x02 Logical(Usage = 0x000D0022: Page = Digitizer
                //     Device Page, Usage = Finger, Type = Logical Collection)
    0x09, 0x42, //       (LOCAL)USAGE              0x000D0042 Tip Switch(Momentary Control)
    0x25, 0x01, //       (GLOBAL)LOGICAL_MAXIMUM    0x01 (1)
    0x75, 0x01, //       (GLOBAL)REPORT_SIZE        0x01 (1) Number of bits per field
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x32, //       (LOCAL)USAGE              0x000D0032 In Range(Momentary Control)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x47, //       (LOCAL)USAGE              0x000D0047 Confidence(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x95, 0x05, //       (GLOBAL)REPORT_COUNT       0x05 (5) Number of fields
    0x81, 0x03, //       (MAIN)INPUT              0x00000003 (5 fields x 1 bit) 1 = Constant 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x75, 0x08, //       (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x09, 0x51, //       (LOCAL)USAGE              0x000D0051 Contact Identifier(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x05, 0x01, //       (GLOBAL)USAGE_PAGE         0x0001 Generic Desktop Page
    0x26, 0x38, 0x04, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (1080)    //99 100
    0x75, 0x10,       //       (GLOBAL)REPORT_SIZE        0x10 (16) Number of bits per field
    0x09, 0x30,       //       (LOCAL)USAGE              0x00010030 X(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x26, 0xCA, 0x08, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (2250)    //108 109
    0x09, 0x31,       //       (LOCAL)USAGE              0x00010031 Y(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0xC0, // (MAIN)   END_COLLECTION     Logical

    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x22, //     (LOCAL)USAGE              0x000D0022 Finger(Logical Collection)
    0xA1, 0x02, //     (MAIN)COLLECTION         0x02 Logical(Usage = 0x000D0022: Page = Digitizer
                //     Device Page, Usage = Finger, Type = Logical Collection)
    0x09, 0x42, //       (LOCAL)USAGE              0x000D0042 Tip Switch(Momentary Control)
    0x25, 0x01, //       (GLOBAL)LOGICAL_MAXIMUM    0x01 (1)
    0x75, 0x01, //       (GLOBAL)REPORT_SIZE        0x01 (1) Number of bits per field
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x32, //       (LOCAL)USAGE              0x000D0032 In Range(Momentary Control)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x47, //       (LOCAL)USAGE              0x000D0047 Confidence(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x95, 0x05, //       (GLOBAL)REPORT_COUNT       0x05 (5) Number of fields
    0x81, 0x03, //       (MAIN)INPUT              0x00000003 (5 fields x 1 bit) 1 = Constant 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x75, 0x08, //       (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x09, 0x51, //       (LOCAL)USAGE              0x000D0051 Contact Identifier(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x05, 0x01, //       (GLOBAL)USAGE_PAGE         0x0001 Generic Desktop Page
    0x26, 0x38, 0x04, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (1080)    //99 100
    0x75, 0x10,       //       (GLOBAL)REPORT_SIZE        0x10 (16) Number of bits per field
    0x09, 0x30,       //       (LOCAL)USAGE              0x00010030 X(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x26, 0xCA, 0x08, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (2250)    //108 109
    0x09, 0x31,       //       (LOCAL)USAGE              0x00010031 Y(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0xC0, // (MAIN)   END_COLLECTION     Logical

    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x22, //     (LOCAL)USAGE              0x000D0022 Finger(Logical Collection)
    0xA1, 0x02, //     (MAIN)COLLECTION         0x02 Logical(Usage = 0x000D0022: Page = Digitizer
                //     Device Page, Usage = Finger, Type = Logical Collection)
    0x09, 0x42, //       (LOCAL)USAGE              0x000D0042 Tip Switch(Momentary Control)
    0x25, 0x01, //       (GLOBAL)LOGICAL_MAXIMUM    0x01 (1)
    0x75, 0x01, //       (GLOBAL)REPORT_SIZE        0x01 (1) Number of bits per field
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x32, //       (LOCAL)USAGE              0x000D0032 In Range(Momentary Control)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x47, //       (LOCAL)USAGE              0x000D0047 Confidence(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x95, 0x05, //       (GLOBAL)REPORT_COUNT       0x05 (5) Number of fields
    0x81, 0x03, //       (MAIN)INPUT              0x00000003 (5 fields x 1 bit) 1 = Constant 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x75, 0x08, //       (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x09, 0x51, //       (LOCAL)USAGE              0x000D0051 Contact Identifier(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x05, 0x01, //       (GLOBAL)USAGE_PAGE         0x0001 Generic Desktop Page
    0x26, 0x38, 0x04, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (1080)    //99 100
    0x75, 0x10,       //       (GLOBAL)REPORT_SIZE        0x10 (16) Number of bits per field
    0x09, 0x30,       //       (LOCAL)USAGE              0x00010030 X(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x26, 0xCA, 0x08, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (2250)    //108 109
    0x09, 0x31,       //       (LOCAL)USAGE              0x00010031 Y(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0xC0, // (MAIN)   END_COLLECTION     Logical

    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x22, //     (LOCAL)USAGE              0x000D0022 Finger(Logical Collection)
    0xA1, 0x02, //     (MAIN)COLLECTION         0x02 Logical(Usage = 0x000D0022: Page = Digitizer
                //     Device Page, Usage = Finger, Type = Logical Collection)
    0x09, 0x42, //       (LOCAL)USAGE              0x000D0042 Tip Switch(Momentary Control)
    0x25, 0x01, //       (GLOBAL)LOGICAL_MAXIMUM    0x01 (1)
    0x75, 0x01, //       (GLOBAL)REPORT_SIZE        0x01 (1) Number of bits per field
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x32, //       (LOCAL)USAGE              0x000D0032 In Range(Momentary Control)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x09, 0x47, //       (LOCAL)USAGE              0x000D0047 Confidence(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 1 bit) 0 = Data 1 = Variable
                //       0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile
                //       0 = Bitmap
    0x95, 0x05, //       (GLOBAL)REPORT_COUNT       0x05 (5) Number of fields
    0x81, 0x03, //       (MAIN)INPUT              0x00000003 (5 fields x 1 bit) 1 = Constant 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x75, 0x08, //       (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x95, 0x01, //       (GLOBAL)REPORT_COUNT       0x01 (1) Number of fields
    0x09, 0x51, //       (LOCAL)USAGE              0x000D0051 Contact Identifier(Dynamic Value)
    0x81, 0x02, //       (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x05, 0x01, //       (GLOBAL)USAGE_PAGE         0x0001 Generic Desktop Page
    0x26, 0x38, 0x04, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (1080)    //99 100
    0x75, 0x10,       //       (GLOBAL)REPORT_SIZE        0x10 (16) Number of bits per field
    0x09, 0x30,       //       (LOCAL)USAGE              0x00010030 X(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0x26, 0xCA, 0x08, // (GLOBAL) LOGICAL_MAXIMUM    0x7FFF (2250)    //108 109
    0x09, 0x31,       //       (LOCAL)USAGE              0x00010031 Y(Dynamic Value)
    0x81, 0x02,       //       (MAIN)INPUT              0x00000002 (1 field x 16 bits) 0 = Data 1 =
                //       Variable 0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 =
                //       NonVolatile 0 = Bitmap
    0xC0, // (MAIN)   END_COLLECTION     Logical

    0x05, 0x0D, // (GLOBAL) USAGE_PAGE         0x000D Digitizer Device Page
    0x09, 0x54, //     (LOCAL)USAGE              0x000D0054 Contact Count(Dynamic Value)
    0x75, 0x08, //     (GLOBAL)REPORT_SIZE        0x08 (8) Number of bits per field
    0x25, 0x0A, //     (GLOBAL)LOGICAL_MAXIMUM    0x08 (8)
    0x81, 0x02, //     (MAIN)INPUT              0x00000002 (1 field x 8 bits) 0 = Data 1 = Variable
                //     0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile 0
                //     = Bitmap
    0x09, 0x55, //     (LOCAL)USAGE              0x000D0055 Contact Count Maximum(Static Value)
    0xB1, 0x02, //     (MAIN)FEATURE            0x00000002 (1 field x 8 bits) 0 = Data 1 = Variable
                //     0 = Absolute 0 = NoWrap 0 = Linear 0 = PrefState 0 = NoNull 0 = NonVolatile 0
                //     = Bitmap
    0xC0,       // (MAIN)   END_COLLECTION     Application

};

featureReport54_t features = {CONTROL_FEATURE_REPORT_ID, FTS1BA90A_MAX_CONTACTS};
//
// This is the default HID descriptor returned by the mini driver
// in response to IOCTL_HID_GET_DEVICE_DESCRIPTOR. The size
// of report descriptor is currently the size of G_DefaultReportDescriptor.
//

HID_DESCRIPTOR G_DefaultHidDescriptor = {
    0x09,   // length of HID descriptor
    0x21,   // descriptor type == HID  0x21
    0x0100, // hid spec release
    0x00,   // country code == Not Specified
    0x01,   // number of HID class descriptors
    {
        // DescriptorList[0]
        0x22,                             // report descriptor type 0x22
        sizeof(G_DefaultReportDescriptor) // total length of report descriptor
    }};

NTSTATUS
DriverEntry(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPath)
/*++

Routine Description:
    DriverEntry initializes the driver and is the first routine called by the
    system after the driver is loaded. DriverEntry specifies the other entry
    points in the function driver, such as EvtDevice and DriverUnload.

Parameters Description:

    DriverObject - represents the instance of the function driver that is loaded
    into memory. DriverEntry must initialize members of DriverObject before it
    returns to the caller. DriverObject is allocated by the system before the
    driver is loaded, and it is released by the system after the system unloads
    the function driver from memory.

    RegistryPath - represents the driver specific path in the Registry.
    The function driver can use the path to store driver related data between
    reboots. The path does not store hardware instance specific data.

Return Value:

    STATUS_SUCCESS, or another status value for which NT_SUCCESS(status) equals
                    TRUE if successful,

    STATUS_UNSUCCESSFUL, or another status for which NT_SUCCESS(status) equals
                    FALSE otherwise.

--*/
{
    WDF_DRIVER_CONFIG config;
    WDF_OBJECT_ATTRIBUTES driverAttributes;
    NTSTATUS status;

#ifdef _KERNEL_MODE
    //
    // Opt-in to using non-executable pool memory on Windows 8 and later.
    // https://msdn.microsoft.com/en-us/library/windows/hardware/hh920402(v=vs.85).aspx
    //
    ExInitializeDriverRuntime(DrvRtPoolNxOptIn);
#endif

    WDF_DRIVER_CONFIG_INIT(&config, EvtDeviceAdd);

    WDF_OBJECT_ATTRIBUTES_INIT(&driverAttributes);
    driverAttributes.EvtCleanupCallback = EvtDriverCleanup;

    status = WdfDriverCreate(DriverObject, RegistryPath, &driverAttributes, &config, WDF_NO_HANDLE);
    if (!NT_SUCCESS(status))
    {

        goto Exit;
    }
Exit:
    return status;
}
VOID
EvtDriverCleanup(_In_ WDFOBJECT Object)
{
    UNREFERENCED_PARAMETER(Object);
}
NTSTATUS
EvtDeviceAdd(_In_ WDFDRIVER Driver, _Inout_ PWDFDEVICE_INIT DeviceInit)
/*++
Routine Description:

    EvtDeviceAdd is called by the framework in response to AddDevice
    call from the PnP manager. We create and initialize a device object to
    represent a new instance of the device.

Arguments:

    Driver - Handle to a framework driver object created in DriverEntry

    DeviceInit - Pointer to a framework-allocated WDFDEVICE_INIT structure.

Return Value:

    NTSTATUS

--*/
{
    NTSTATUS status;
    WDF_OBJECT_ATTRIBUTES deviceAttributes;
    WDFDEVICE device;
    PDEVICE_CONTEXT deviceContext;
    PHID_DEVICE_ATTRIBUTES hidAttributes;
    UNREFERENCED_PARAMETER(Driver);

    WDF_PNPPOWER_EVENT_CALLBACKS pnpCallbacks;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pnpCallbacks);

    pnpCallbacks.EvtDevicePrepareHardware = OnPrepareHardware;
    pnpCallbacks.EvtDeviceReleaseHardware = OnReleaseHardware;
    pnpCallbacks.EvtDeviceD0Entry = OnD0Entry;
    pnpCallbacks.EvtDeviceD0Exit = OnD0Exit;

    //
    // Mark ourselves as a filter, which also relinquishes power policy ownership
    //
    WdfFdoInitSetFilter(DeviceInit);

    WdfDeviceInitSetPnpPowerEventCallbacks(DeviceInit, &pnpCallbacks);

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&deviceAttributes, DEVICE_CONTEXT);
    deviceAttributes.ExecutionLevel = WdfExecutionLevelPassive;

    status = WdfDeviceCreate(&DeviceInit, &deviceAttributes, &device);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    deviceContext = GetDeviceContext(device);
    deviceContext->Device = device;
    deviceContext->DeviceData = 0;

    hidAttributes = &deviceContext->HidDeviceAttributes;
    RtlZeroMemory(hidAttributes, sizeof(HID_DEVICE_ATTRIBUTES));
    hidAttributes->Size = sizeof(HID_DEVICE_ATTRIBUTES);
    hidAttributes->VendorID = HIDMINI_VID;
    hidAttributes->ProductID = HIDMINI_PID;
    hidAttributes->VersionNumber = HIDMINI_VERSION;

    status = QueueCreate(device, &deviceContext->DefaultQueue);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    status = ManualQueueCreate(device, &deviceContext->ManualQueue);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    //
    // Use default "HID Descriptor" (hardcoded). We will set the
    // wReportLength memeber of HID descriptor when we read the
    // the report descriptor either from registry or the hard-coded
    // one.
    //
    deviceContext->HidDescriptor = G_DefaultHidDescriptor;

    //
    // We need to read read descriptor from registry
    //
    status = ReadDescriptorFromRegistry(device);
    if (!NT_SUCCESS(status))
    {
    }

    G_DefaultReportDescriptor[46] = XMax & 0xFF;
    G_DefaultReportDescriptor[47] = (XMax >> 8) & 0x0F;
    G_DefaultReportDescriptor[55] = YMax & 0xFF;
    G_DefaultReportDescriptor[56] = (YMax >> 8) & 0x0F;

    G_DefaultReportDescriptor[46 + 53 * 1] = XMax & 0xFF;
    G_DefaultReportDescriptor[47 + 53 * 1] = (XMax >> 8) & 0x0F;
    G_DefaultReportDescriptor[55 + 53 * 1] = YMax & 0xFF;
    G_DefaultReportDescriptor[56 + 53 * 1] = (YMax >> 8) & 0x0F;

    G_DefaultReportDescriptor[46 + 53 * 2] = XMax & 0xFF;
    G_DefaultReportDescriptor[47 + 53 * 2] = (XMax >> 8) & 0x0F;
    G_DefaultReportDescriptor[55 + 53 * 2] = YMax & 0xFF;
    G_DefaultReportDescriptor[56 + 53 * 2] = (YMax >> 8) & 0x0F;

    G_DefaultReportDescriptor[46 + 53 * 3] = XMax & 0xFF;
    G_DefaultReportDescriptor[47 + 53 * 3] = (XMax >> 8) & 0x0F;
    G_DefaultReportDescriptor[55 + 53 * 3] = YMax & 0xFF;
    G_DefaultReportDescriptor[56 + 53 * 3] = (YMax >> 8) & 0x0F;

    G_DefaultReportDescriptor[46 + 53 * 4] = XMax & 0xFF;
    G_DefaultReportDescriptor[47 + 53 * 4] = (XMax >> 8) & 0x0F;
    G_DefaultReportDescriptor[55 + 53 * 4] = YMax & 0xFF;
    G_DefaultReportDescriptor[56 + 53 * 4] = (YMax >> 8) & 0x0F;

    G_DefaultReportDescriptor[46 + 53 * 5] = XMax & 0xFF;
    G_DefaultReportDescriptor[47 + 53 * 5] = (XMax >> 8) & 0x0F;
    G_DefaultReportDescriptor[55 + 53 * 5] = YMax & 0xFF;
    G_DefaultReportDescriptor[56 + 53 * 5] = (YMax >> 8) & 0x0F;

    G_DefaultReportDescriptor[46 + 53 * 6] = XMax & 0xFF;
    G_DefaultReportDescriptor[47 + 53 * 6] = (XMax >> 8) & 0x0F;
    G_DefaultReportDescriptor[55 + 53 * 6] = YMax & 0xFF;
    G_DefaultReportDescriptor[56 + 53 * 6] = (YMax >> 8) & 0x0F;

    G_DefaultReportDescriptor[46 + 53 * 7] = XMax & 0xFF;
    G_DefaultReportDescriptor[47 + 53 * 7] = (XMax >> 8) & 0x0F;
    G_DefaultReportDescriptor[55 + 53 * 7] = YMax & 0xFF;
    G_DefaultReportDescriptor[56 + 53 * 7] = (YMax >> 8) & 0x0F;

    G_DefaultReportDescriptor[46 + 53 * 8] = XMax & 0xFF;
    G_DefaultReportDescriptor[47 + 53 * 8] = (XMax >> 8) & 0x0F;
    G_DefaultReportDescriptor[55 + 53 * 8] = YMax & 0xFF;
    G_DefaultReportDescriptor[56 + 53 * 8] = (YMax >> 8) & 0x0F;

    G_DefaultReportDescriptor[46 + 53 * 9] = XMax & 0xFF;
    G_DefaultReportDescriptor[47 + 53 * 9] = (XMax >> 8) & 0x0F;
    G_DefaultReportDescriptor[55 + 53 * 9] = YMax & 0xFF;
    G_DefaultReportDescriptor[56 + 53 * 9] = (YMax >> 8) & 0x0F;

    deviceContext->ReportDescriptor = G_DefaultReportDescriptor;
    status = STATUS_SUCCESS;

    return status;
}

NTSTATUS
PowerSettingCallback(_In_ LPCGUID SettingGuid, _In_ PVOID Value, _In_ ULONG ValueLength,
                     _Inout_opt_ PVOID Context)
{
    NTSTATUS status = STATUS_SUCCESS;
    PDEVICE_CONTEXT devContext = NULL;
    UNREFERENCED_PARAMETER(SettingGuid);
    UNREFERENCED_PARAMETER(ValueLength);
    UNREFERENCED_PARAMETER(Value);

    if (Context == NULL)
    {

        status = STATUS_INVALID_DEVICE_REQUEST;
        goto exit;
    }

    devContext = (PDEVICE_CONTEXT)Context;

exit:
    return status;
}

NTSTATUS
OnPrepareHardware(_In_ WDFDEVICE Device, _In_ WDFCMRESLIST ResourcesRaw,
                  _In_ WDFCMRESLIST ResourcesTranslated)
{
    PDEVICE_CONTEXT context = GetDeviceContext(Device);
    PCM_PARTIAL_RESOURCE_DESCRIPTOR resource;
    WDF_INTERRUPT_CONFIG config;
    ULONG index;
    ULONG interruptIndex = 0;
    BOOLEAN connectionFound = FALSE;
    BOOLEAN interruptFound = FALSE;
    NTSTATUS status;

    context->PowerGpioCount = 0;

    for (index = 0; index < WdfCmResourceListGetCount(ResourcesTranslated); ++index)
    {
        resource = WdfCmResourceListGetDescriptor(ResourcesTranslated, index);
        if (!resource)
        {
            return STATUS_DEVICE_CONFIGURATION_ERROR;
        }
        if (resource->Type == CmResourceTypeConnection &&
            resource->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_SERIAL &&
            resource->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C)
        {
            if (connectionFound)
            {
                return STATUS_DEVICE_CONFIGURATION_ERROR;
            }
            context->PeripheralId.LowPart = resource->u.Connection.IdLowPart;
            context->PeripheralId.HighPart = resource->u.Connection.IdHighPart;
            connectionFound = TRUE;
        }
        if (resource->Type == CmResourceTypeConnection &&
            resource->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_GPIO &&
            resource->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_GPIO_IO)
        {
            ULONG rail = context->PowerGpioCount;
            if (rail >= FTS_POWER_RAIL_COUNT)
            {
                return STATUS_DEVICE_CONFIGURATION_ERROR;
            }
            context->PowerGpioIds[rail].LowPart = resource->u.Connection.IdLowPart;
            context->PowerGpioIds[rail].HighPart = resource->u.Connection.IdHighPart;
            ++context->PowerGpioCount;
        }
        if (resource->Type == CmResourceTypeInterrupt)
        {
            if (interruptFound)
            {
                return STATUS_DEVICE_CONFIGURATION_ERROR;
            }
            interruptFound = TRUE;
            interruptIndex = index;
        }
    }
    if (!connectionFound || !interruptFound)
    {
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    }

    if (context->PowerGpioCount != 0 && context->PowerGpioCount != FTS_POWER_RAIL_COUNT)
    {
        return STATUS_DEVICE_CONFIGURATION_ERROR;
    }
    status = FtsOpenPowerGpios(context);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    WDF_INTERRUPT_CONFIG_INIT(&config, OnInterruptIsr, NULL);
    config.PassiveHandling = TRUE;
    config.InterruptTranslated =
        WdfCmResourceListGetDescriptor(ResourcesTranslated, interruptIndex);
    config.InterruptRaw = WdfCmResourceListGetDescriptor(ResourcesRaw, interruptIndex);
    status = WdfInterruptCreate(Device, &config, WDF_NO_OBJECT_ATTRIBUTES, &context->Interrupt);
    if (!NT_SUCCESS(status))
    {
        FtsClosePowerGpios(context);
        return status;
    }
    return status;
}

NTSTATUS
OnReleaseHardware(_In_ WDFDEVICE Device, _In_ WDFCMRESLIST ResourcesTranslated)
{
    PDEVICE_CONTEXT context = GetDeviceContext(Device);
    UNREFERENCED_PARAMETER(ResourcesTranslated);
    if (context->Interrupt)
    {
        WdfObjectDelete(context->Interrupt);
        context->Interrupt = NULL;
    }
    FtsClosePowerGpios(context);
    return STATUS_SUCCESS;
}

NTSTATUS
OnD0Entry(_In_ WDFDEVICE Device, _In_ WDF_POWER_DEVICE_STATE PreviousState)
{
    PDEVICE_CONTEXT context = GetDeviceContext(Device);
    NTSTATUS status;
    UNREFERENCED_PARAMETER(PreviousState);

    context->Ready = FALSE;
    RtlZeroMemory(context->Contacts, sizeof(context->Contacts));
    status = WdfIoTargetCreate(Device, WDF_NO_OBJECT_ATTRIBUTES, &context->SpbController);
    if (!NT_SUCCESS(status))
    {
        return status;
    }
    status = FtsPowerOn(context);
    if (!NT_SUCCESS(status))
    {
        WdfObjectDelete(context->SpbController);
        context->SpbController = NULL;
        return status;
    }
    status = SpbDeviceOpen(context);
    if (!NT_SUCCESS(status))
    {
        WdfIoTargetClose(context->SpbController);
        WdfObjectDelete(context->SpbController);
        context->SpbController = NULL;
        FtsPowerOff(context);
        return status;
    }
    context->Ready = TRUE;
    return STATUS_SUCCESS;
}

NTSTATUS
OnD0Exit(_In_ WDFDEVICE Device, _In_ WDF_POWER_DEVICE_STATE TargetState)
{
    PDEVICE_CONTEXT context = GetDeviceContext(Device);
    UNREFERENCED_PARAMETER(TargetState);
    context->Ready = FALSE;
    if (context->SpbController)
    {
        SpbDeviceClose(context);
        WdfObjectDelete(context->SpbController);
        context->SpbController = NULL;
    }
    return FtsPowerOff(context);
}

NTSTATUS
QueueCreate(_In_ WDFDEVICE Device, _Out_ WDFQUEUE *Queue)
/*++
Routine Description:

    This function creates a default, parallel I/O queue to proces IOCTLs
    from hidclass.sys.

Arguments:

    Device - Handle to a framework device object.

    Queue - Output pointer to a framework I/O queue handle, on success.

Return Value:

    NTSTATUS

--*/
{
    NTSTATUS status;
    WDF_IO_QUEUE_CONFIG queueConfig;
    WDF_OBJECT_ATTRIBUTES queueAttributes;
    WDFQUEUE queue;
    PQUEUE_CONTEXT queueContext;

    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&queueConfig, WdfIoQueueDispatchParallel);

    queueConfig.EvtIoInternalDeviceControl = EvtIoDeviceControl;

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&queueAttributes, QUEUE_CONTEXT);

    status = WdfIoQueueCreate(Device, &queueConfig, &queueAttributes, &queue);

    if (!NT_SUCCESS(status))
    {
        return status;
    }

    queueContext = GetQueueContext(queue);
    queueContext->Queue = queue;
    queueContext->DeviceContext = GetDeviceContext(Device);
    queueContext->OutputReport = 0;

    *Queue = queue;

    return status;
}

VOID
EvtIoDeviceControl(_In_ WDFQUEUE Queue, _In_ WDFREQUEST Request, _In_ size_t OutputBufferLength,
                   _In_ size_t InputBufferLength, _In_ ULONG IoControlCode)
/*++
Routine Description:

    This event callback function is called when the driver receives an

    (KMDF) IOCTL_HID_Xxx code when handlng IRP_MJ_INTERNAL_DEVICE_CONTROL
    (UMDF) IOCTL_HID_Xxx, IOCTL_UMDF_HID_Xxx when handling IRP_MJ_DEVICE_CONTROL

Arguments:

    Queue - A handle to the queue object that is associated with the I/O request

    Request - A handle to a framework request object.

    OutputBufferLength - The length, in bytes, of the request's output buffer,
            if an output buffer is available.

    InputBufferLength - The length, in bytes, of the request's input buffer, if
            an input buffer is available.

    IoControlCode - The driver or system defined IOCTL associated with the request

Return Value:

    NTSTATUS

--*/
{
    NTSTATUS status;
    BOOLEAN completeRequest = TRUE;
    WDFDEVICE device = WdfIoQueueGetDevice(Queue);
    PDEVICE_CONTEXT deviceContext = NULL;
    PQUEUE_CONTEXT queueContext = GetQueueContext(Queue);
    UNREFERENCED_PARAMETER(OutputBufferLength);
    UNREFERENCED_PARAMETER(InputBufferLength);

    deviceContext = GetDeviceContext(device);

    switch (IoControlCode)
    {
    case IOCTL_HID_GET_DEVICE_DESCRIPTOR: // METHOD_NEITHER
        //
        // Retrieves the device's HID descriptor.
        //
        _Analysis_assume_(deviceContext->HidDescriptor.bLength != 0);
        status = RequestCopyFromBuffer(Request, &deviceContext->HidDescriptor,
                                       deviceContext->HidDescriptor.bLength);
        break;

    case IOCTL_HID_GET_DEVICE_ATTRIBUTES: // METHOD_NEITHER
        //
        // Retrieves a device's attributes in a HID_DEVICE_ATTRIBUTES structure.
        //
        status = RequestCopyFromBuffer(Request, &queueContext->DeviceContext->HidDeviceAttributes,
                                       sizeof(HID_DEVICE_ATTRIBUTES));
        break;

    case IOCTL_HID_GET_REPORT_DESCRIPTOR: // METHOD_NEITHER
        //
        // Obtains the report descriptor for the HID device.
        //
        status =
            RequestCopyFromBuffer(Request, deviceContext->ReportDescriptor,
                                  deviceContext->HidDescriptor.DescriptorList[0].wReportLength);
        break;

    case IOCTL_HID_READ_REPORT: // METHOD_NEITHER
        //
        // Returns a report from the device into a class driver-supplied
        // buffer.
        //
        status = ReadReport(queueContext, Request, &completeRequest);
        break;

    case IOCTL_HID_WRITE_REPORT: // METHOD_NEITHER
        //
        // Transmits a class driver-supplied report to the device.
        //
        status = WriteReport(queueContext, Request);
        break;

    case IOCTL_HID_GET_FEATURE: // METHOD_OUT_DIRECT

        status = GetFeature(queueContext, Request);
        break;

    case IOCTL_HID_SET_FEATURE: // METHOD_IN_DIRECT

        status = SetFeature(queueContext, Request);
        break;

    case IOCTL_HID_GET_INPUT_REPORT: // METHOD_OUT_DIRECT

        status = GetInputReport(queueContext, Request);
        break;

    case IOCTL_HID_SET_OUTPUT_REPORT: // METHOD_IN_DIRECT

        status = SetOutputReport(queueContext, Request);
        break;

    case IOCTL_HID_GET_STRING: // METHOD_NEITHER

        status = GetString(Request);
        break;

    case IOCTL_HID_GET_INDEXED_STRING: // METHOD_OUT_DIRECT

        status = GetIndexedString(Request);
        break;

    case IOCTL_HID_SEND_IDLE_NOTIFICATION_REQUEST: // METHOD_NEITHER
                                                   //
                                                   // This has the USBSS Idle notification callback.
                                                   // If the lower driver can handle it (e.g. USB
                                                   // stack can handle it) then pass it down
                                                   // otherwise complete it here as not inplemented.
                                                   // For a virtual device, idling is not needed.
                                                   //
                                                   // Not implemented. fall through...
                                                   //
    case IOCTL_HID_ACTIVATE_DEVICE:     // METHOD_NEITHER
    case IOCTL_HID_DEACTIVATE_DEVICE:   // METHOD_NEITHER
    case IOCTL_GET_PHYSICAL_DESCRIPTOR: // METHOD_OUT_DIRECT
                                        //
                                        // We don't do anything for these IOCTLs but some
                                        // minidrivers might.
                                        //
                                        // Not implemented. fall through...
                                        //
    default:
        status = STATUS_NOT_IMPLEMENTED;
        break;
    }

    //
    // Complete the request. Information value has already been set by request
    // handlers.
    //
    if (completeRequest)
    {
        WdfRequestComplete(Request, status);
    }
}

NTSTATUS
RequestCopyFromBuffer(_In_ WDFREQUEST Request, _In_ PVOID SourceBuffer,
                      _When_(NumBytesToCopyFrom == 0,
                             __drv_reportError(NumBytesToCopyFrom cannot be zero))
                          _In_ size_t NumBytesToCopyFrom)
/*++

Routine Description:

    A helper function to copy specified bytes to the request's output memory

Arguments:

    Request - A handle to a framework request object.

    SourceBuffer - The buffer to copy data from.

    NumBytesToCopyFrom - The length, in bytes, of data to be copied.

Return Value:

    NTSTATUS

--*/
{
    NTSTATUS status;
    WDFMEMORY memory;
    size_t outputBufferLength;

    status = WdfRequestRetrieveOutputMemory(Request, &memory);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    WdfMemoryGetBuffer(memory, &outputBufferLength);
    if (outputBufferLength < NumBytesToCopyFrom)
    {
        status = STATUS_INVALID_BUFFER_SIZE;
        return status;
    }

    status = WdfMemoryCopyFromBuffer(memory, 0, SourceBuffer, NumBytesToCopyFrom);
    if (!NT_SUCCESS(status))
    {

        return status;
    }
    WdfRequestSetInformation(Request, NumBytesToCopyFrom);
    return status;
}

NTSTATUS
ReadReport(_In_ PQUEUE_CONTEXT QueueContext, _In_ WDFREQUEST Request,
           _Always_(_Out_) BOOLEAN *CompleteRequest)
/*++

Routine Description:

    Handles IOCTL_HID_READ_REPORT for the HID collection. Normally the request
    will be forwarded to a manual queue for further process. In that case, the
    caller should not try to complete the request at this time, as the request
    will later be retrieved back from the manually queue and completed there.
    However, if for some reason the forwarding fails, the caller still need
    to complete the request with proper error code immediately.

Arguments:

    QueueContext - The object context associated with the queue

    Request - Pointer to  Request Packet.

    CompleteRequest - A boolean output value, indicating whether the caller
            should complete the request or not

Return Value:

    NT status code.

--*/
{
    NTSTATUS status;

    //
    // forward the request to manual queue
    //
    status = WdfRequestForwardToIoQueue(Request, QueueContext->DeviceContext->ManualQueue);
    if (!NT_SUCCESS(status))
    {
        *CompleteRequest = TRUE;
    }
    else
    {
        *CompleteRequest = FALSE;
    }

    return status;
}

NTSTATUS
WriteReport(_In_ PQUEUE_CONTEXT QueueContext, _In_ WDFREQUEST Request)
/*++

Routine Description:

    Handles IOCTL_HID_WRITE_REPORT all the collection.

Arguments:

    QueueContext - The object context associated with the queue

    Request - Pointer to  Request Packet.

Return Value:

    NT status code.

--*/

{
    NTSTATUS status;
    HID_XFER_PACKET packet;
    ULONG reportSize;
    PHIDMINI_OUTPUT_REPORT outputReport;

    status = RequestGetHidXferPacket_ToWriteToDevice(Request, &packet);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    if (packet.reportId != CONTROL_COLLECTION_REPORT_ID)
    {
        //
        // Return error for unknown collection
        //
        status = STATUS_INVALID_PARAMETER;
        return status;
    }

    //
    // before touching buffer make sure buffer is big enough.
    //
    reportSize = sizeof(HIDMINI_OUTPUT_REPORT);

    if (packet.reportBufferLen < reportSize)
    {
        status = STATUS_INVALID_BUFFER_SIZE;

        return status;
    }

    outputReport = (PHIDMINI_OUTPUT_REPORT)packet.reportBuffer;

    //
    // Store the device data in device extension.
    //
    QueueContext->DeviceContext->DeviceData = outputReport->Data;

    //
    // set status and information
    //
    WdfRequestSetInformation(Request, reportSize);
    return status;
}

HRESULT
GetFeature(_In_ PQUEUE_CONTEXT QueueContext, _In_ WDFREQUEST Request)
/*++

Routine Description:

    Handles IOCTL_HID_GET_FEATURE for all the collection.

Arguments:

    QueueContext - The object context associated with the queue

    Request - Pointer to  Request Packet.

Return Value:

    NT status code.

--*/
{
    NTSTATUS status;
    HID_XFER_PACKET packet;
    ULONG reportSize;

    UNREFERENCED_PARAMETER(QueueContext);
    status = RequestGetHidXferPacket_ToReadFromDevice(Request, &packet);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    if (packet.reportId != CONTROL_COLLECTION_REPORT_ID)
    {
        //
        // If collection ID is not for control collection then handle
        // this request just as you would for a regular collection.
        //
        status = STATUS_INVALID_PARAMETER;

        return status;
    }

    //
    // Since output buffer is for write only (no read allowed by UMDF in output
    // buffer), any read from output buffer would be reading garbage), so don't
    // let app embed custom control code in output buffer. The minidriver can
    // support multiple features using separate report ID instead of using
    // custom control code. Since this is targeted at report ID 1, we know it
    // is a request for getting attributes.
    //
    // While KMDF does not enforce the rule (disallow read from output buffer),
    // it is good practice to not do so.
    //

    reportSize = sizeof(features);
    if (packet.reportBufferLen < reportSize)
    {
        status = STATUS_INVALID_BUFFER_SIZE;

        return status;
    }

    //
    // Since this device has one report ID, hidclass would pass on the report
    // ID in the buffer (it wouldn't if report descriptor did not have any report
    // ID). However, since UMDF allows only writes to an output buffer, we can't
    // "read" the report ID from "output" buffer. There is no need to read the
    // report ID since we get it other way as shown above, however this is
    // something to keep in mind.
    //
    packet.reportBuffer[0] = features.reportId;
    packet.reportBuffer[1] = features.DIG_TouchScreenContactCountMaximum;

    //
    // Report how many bytes were copied
    //
    WdfRequestSetInformation(Request, reportSize);
    return status;
}

NTSTATUS
SetFeature(_In_ PQUEUE_CONTEXT QueueContext, _In_ WDFREQUEST Request)
/*++

Routine Description:

    Handles IOCTL_HID_SET_FEATURE for all the collection.
    For control collection (custom defined collection) it handles
    the user-defined control codes for sideband communication

Arguments:

    QueueContext - The object context associated with the queue

    Request - Pointer to Request Packet.

Return Value:

    NT status code.

--*/
{
    NTSTATUS status;
    HID_XFER_PACKET packet;
    ULONG reportSize;
    PHIDMINI_CONTROL_INFO controlInfo;
    PHID_DEVICE_ATTRIBUTES hidAttributes = &QueueContext->DeviceContext->HidDeviceAttributes;

    status = RequestGetHidXferPacket_ToWriteToDevice(Request, &packet);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    if (packet.reportId != CONTROL_COLLECTION_REPORT_ID)
    {
        //
        // If collection ID is not for control collection then handle
        // this request just as you would for a regular collection.
        //
        status = STATUS_INVALID_PARAMETER;

        return status;
    }

    //
    // before touching control code make sure buffer is big enough.
    //
    reportSize = sizeof(HIDMINI_CONTROL_INFO);

    if (packet.reportBufferLen < reportSize)
    {
        status = STATUS_INVALID_BUFFER_SIZE;

        return status;
    }

    controlInfo = (PHIDMINI_CONTROL_INFO)packet.reportBuffer;

    switch (controlInfo->ControlCode)
    {
    case HIDMINI_CONTROL_CODE_SET_ATTRIBUTES:
        //
        // Store the device attributes in device extension
        //
        hidAttributes->ProductID = controlInfo->u.Attributes.ProductID;
        hidAttributes->VendorID = controlInfo->u.Attributes.VendorID;
        hidAttributes->VersionNumber = controlInfo->u.Attributes.VersionNumber;

        //
        // set status and information
        //
        WdfRequestSetInformation(Request, reportSize);
        break;

    case HIDMINI_CONTROL_CODE_DUMMY1:
        status = STATUS_NOT_IMPLEMENTED;

        break;

    case HIDMINI_CONTROL_CODE_DUMMY2:
        status = STATUS_NOT_IMPLEMENTED;

        break;

    default:
        status = STATUS_NOT_IMPLEMENTED;
        break;
    }
    return status;
}

NTSTATUS
GetInputReport(_In_ PQUEUE_CONTEXT QueueContext, _In_ WDFREQUEST Request)
/*++

Routine Description:

    Handles IOCTL_HID_GET_INPUT_REPORT for all the collection.

Arguments:

    QueueContext - The object context associated with the queue

    Request - Pointer to Request Packet.

Return Value:

    NT status code.

--*/
{
    NTSTATUS status;
    HID_XFER_PACKET packet;
    ULONG reportSize;
    PHIDMINI_INPUT_REPORT reportBuffer;

    status = RequestGetHidXferPacket_ToReadFromDevice(Request, &packet);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    if (packet.reportId != CONTROL_COLLECTION_REPORT_ID)
    {
        //
        // If collection ID is not for control collection then handle
        // this request just as you would for a regular collection.
        //
        status = STATUS_INVALID_PARAMETER;

        return status;
    }

    reportSize = sizeof(HIDMINI_INPUT_REPORT);
    if (packet.reportBufferLen < reportSize)
    {
        status = STATUS_INVALID_BUFFER_SIZE;

        return status;
    }

    reportBuffer = (PHIDMINI_INPUT_REPORT)(packet.reportBuffer);

    reportBuffer->ReportId = CONTROL_COLLECTION_REPORT_ID;
    reportBuffer->Data = QueueContext->OutputReport;

    //
    // Report how many bytes were copied
    //
    WdfRequestSetInformation(Request, reportSize);
    return status;
}

NTSTATUS
SetOutputReport(_In_ PQUEUE_CONTEXT QueueContext, _In_ WDFREQUEST Request)
/*++

Routine Description:

    Handles IOCTL_HID_SET_OUTPUT_REPORT for all the collection.

Arguments:

    QueueContext - The object context associated with the queue

    Request - Pointer to Request Packet.

Return Value:

    NT status code.

--*/
{
    NTSTATUS status;
    HID_XFER_PACKET packet;
    ULONG reportSize;
    PHIDMINI_OUTPUT_REPORT reportBuffer;

    status = RequestGetHidXferPacket_ToWriteToDevice(Request, &packet);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    if (packet.reportId != CONTROL_COLLECTION_REPORT_ID)
    {
        //
        // If collection ID is not for control collection then handle
        // this request just as you would for a regular collection.
        //
        status = STATUS_INVALID_PARAMETER;

        return status;
    }

    //
    // before touching buffer make sure buffer is big enough.
    //
    reportSize = sizeof(HIDMINI_OUTPUT_REPORT);

    if (packet.reportBufferLen < reportSize)
    {
        status = STATUS_INVALID_BUFFER_SIZE;
        return status;
    }

    reportBuffer = (PHIDMINI_OUTPUT_REPORT)packet.reportBuffer;

    QueueContext->OutputReport = reportBuffer->Data;

    //
    // Report how many bytes were copied
    //
    WdfRequestSetInformation(Request, reportSize);
    return status;
}

NTSTATUS
GetStringId(_In_ WDFREQUEST Request, _Out_ ULONG *StringId, _Out_ ULONG *LanguageId)
/*++

Routine Description:

    Helper routine to decode IOCTL_HID_GET_INDEXED_STRING and IOCTL_HID_GET_STRING.

Arguments:

    Request - Pointer to Request Packet.

Return Value:

    NT status code.

--*/
{
    NTSTATUS status;
    ULONG inputValue;

    WDF_REQUEST_PARAMETERS requestParameters;

    //
    // IOCTL_HID_GET_STRING:                      // METHOD_NEITHER
    // IOCTL_HID_GET_INDEXED_STRING:              // METHOD_OUT_DIRECT
    //
    // The string id (or string index) is passed in Parameters.DeviceIoControl.
    // Type3InputBuffer. However, Parameters.DeviceIoControl.InputBufferLength
    // was not initialized by hidclass.sys, therefore trying to access the
    // buffer with WdfRequestRetrieveInputMemory will fail
    //
    // Another problem with IOCTL_HID_GET_INDEXED_STRING is that METHOD_OUT_DIRECT
    // expects the input buffer to be Irp->AssociatedIrp.SystemBuffer instead of
    // Type3InputBuffer. That will also fail WdfRequestRetrieveInputMemory.
    //
    // The solution to the above two problems is to get Type3InputBuffer directly
    //
    // Also note that instead of the buffer's content, it is the buffer address
    // that was used to store the string id (or index)
    //

    WDF_REQUEST_PARAMETERS_INIT(&requestParameters);
    WdfRequestGetParameters(Request, &requestParameters);

    inputValue = PtrToUlong(requestParameters.Parameters.DeviceIoControl.Type3InputBuffer);

    status = STATUS_SUCCESS;

    //
    // The least significant two bytes of the INT value contain the string id.
    //
    *StringId = (inputValue & 0x0ffff);

    //
    // The most significant two bytes of the INT value contain the language
    // ID (for example, a value of 1033 indicates English).
    //
    *LanguageId = (inputValue >> 16);
    return status;
}

NTSTATUS
GetIndexedString(_In_ WDFREQUEST Request)
/*++

Routine Description:

    Handles IOCTL_HID_GET_INDEXED_STRING

Arguments:

    Request - Pointer to Request Packet.

Return Value:

    NT status code.

--*/
{
    NTSTATUS status;
    ULONG languageId, stringIndex;

    status = GetStringId(Request, &stringIndex, &languageId);

    // While we don't use the language id, some minidrivers might.
    //
    UNREFERENCED_PARAMETER(languageId);

    if (NT_SUCCESS(status))
    {

        if (stringIndex != VHIDMINI_DEVICE_STRING_INDEX)
        {
            status = STATUS_INVALID_PARAMETER;

            return status;
        }

        status =
            RequestCopyFromBuffer(Request, VHIDMINI_DEVICE_STRING, sizeof(VHIDMINI_DEVICE_STRING));
    }
    return status;
}

NTSTATUS
GetString(_In_ WDFREQUEST Request)
/*++

Routine Description:

    Handles IOCTL_HID_GET_STRING.

Arguments:

    Request - Pointer to Request Packet.

Return Value:

    NT status code.

--*/
{
    NTSTATUS status;
    ULONG languageId, stringId;
    size_t stringSizeCb;
    PWSTR string;

    status = GetStringId(Request, &stringId, &languageId);

    // While we don't use the language id, some minidrivers might.
    //
    UNREFERENCED_PARAMETER(languageId);

    if (!NT_SUCCESS(status))
    {
        return status;
    }

    switch (stringId)
    {
    case HID_STRING_ID_IMANUFACTURER:
        stringSizeCb = sizeof(VHIDMINI_MANUFACTURER_STRING);
        string = VHIDMINI_MANUFACTURER_STRING;
        break;
    case HID_STRING_ID_IPRODUCT:
        stringSizeCb = sizeof(VHIDMINI_PRODUCT_STRING);
        string = VHIDMINI_PRODUCT_STRING;
        break;
    case HID_STRING_ID_ISERIALNUMBER:
        stringSizeCb = sizeof(VHIDMINI_SERIAL_NUMBER_STRING);
        string = VHIDMINI_SERIAL_NUMBER_STRING;
        break;
    default:
        status = STATUS_INVALID_PARAMETER;

        return status;
    }

    status = RequestCopyFromBuffer(Request, string, stringSizeCb);
    return status;
}

NTSTATUS
ManualQueueCreate(_In_ WDFDEVICE Device, _Out_ WDFQUEUE *Queue)
/*++
Routine Description:

    This function creates a manual I/O queue to receive IOCTL_HID_READ_REPORT
    forwarded from the device's default queue handler.

    It also creates a periodic timer to check the queue and complete any pending
    request with data from the device. Here timer expiring is used to simulate
    a hardware event that new data is ready.

    The workflow is like this:

    - Hidclass.sys sends an ioctl to the miniport to read input report.

    - The request reaches the driver's default queue. As data may not be avaiable
      yet, the request is forwarded to a second manual queue temporarily.

    - Later when data is ready (as simulated by timer expiring), the driver
      checks for any pending request in the manual queue, and then completes it.

    - Hidclass gets notified for the read request completion and return data to
      the caller.

    On the other hand, for IOCTL_HID_WRITE_REPORT request, the driver simply
    sends the request to the hardware (as simulated by storing the data at
    DeviceContext->DeviceData) and completes the request immediately. There is
    no need to use another queue for write operation.

Arguments:

    Device - Handle to a framework device object.

    Queue - Output pointer to a framework I/O queue handle, on success.

Return Value:

    NTSTATUS

--*/
{
    NTSTATUS status;
    WDF_IO_QUEUE_CONFIG queueConfig;
    WDF_OBJECT_ATTRIBUTES queueAttributes;
    WDFQUEUE queue;
    PMANUAL_QUEUE_CONTEXT queueContext;

    WDF_IO_QUEUE_CONFIG_INIT(&queueConfig, WdfIoQueueDispatchManual);

    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&queueAttributes, MANUAL_QUEUE_CONTEXT);

    status = WdfIoQueueCreate(Device, &queueConfig, &queueAttributes, &queue);

    if (!NT_SUCCESS(status))
    {

        return status;
    }

    queueContext = GetManualQueueContext(queue);
    queueContext->Queue = queue;
    queueContext->DeviceContext = GetDeviceContext(Device);

    *Queue = queue;
    return status;
}

void
EvtTimerFunc(_In_ WDFTIMER Timer)
/*++
Routine Description:

    This periodic timer callback routine checks the device's manual queue and
    completes any pending request with data from the device.

Arguments:

    Timer - Handle to a timer object that was obtained from WdfTimerCreate.

Return Value:

    VOID

--*/
{
    NTSTATUS status;
    WDFQUEUE queue;
    PMANUAL_QUEUE_CONTEXT queueContext;
    WDFREQUEST request;
    HIDMINI_INPUT_REPORT readReport;

    queue = (WDFQUEUE)WdfTimerGetParentObject(Timer);
    queueContext = GetManualQueueContext(queue);

    //
    // see if we have a request in manual queue
    //
    status = WdfIoQueueRetrieveNextRequest(queueContext->Queue, &request);

    if (NT_SUCCESS(status))
    {

        readReport.ReportId = CONTROL_FEATURE_REPORT_ID;
        readReport.Data = queueContext->DeviceContext->DeviceData;

        status = RequestCopyFromBuffer(request, &readReport, sizeof(readReport));

        WdfRequestComplete(request, status);
    }
}
BOOLEAN
OnInterruptIsr(_In_ WDFINTERRUPT Interrupt, _In_ ULONG MessageId)
{
    PDEVICE_CONTEXT context = GetDeviceContext(WdfInterruptGetDevice(Interrupt));
    UCHAR events[FTS1BA90A_EVENT_SIZE * FTS1BA90A_EVENT_COUNT];
    inputReport54_t report = {0};
    WDFREQUEST request;
    NTSTATUS status;
    ULONG remaining;
    ULONG index;
    ULONG reported = 0;
    BOOLEAN changed = FALSE;
    UNREFERENCED_PARAMETER(MessageId);

    if (!context->Ready)
    {
        return FALSE;
    }
    status = SpbDeviceWriteRead(context, FTS1BA90A_READ_ONE_EVENT, events,
                                sizeof(FTS1BA90A_READ_ONE_EVENT), FTS1BA90A_EVENT_SIZE);
    if (!NT_SUCCESS(status) || !events[0])
    {
        return TRUE;
    }
    remaining = events[7] & FTS1BA90A_MASK_LEFT_EVENTS;
    if (remaining >= FTS1BA90A_EVENT_COUNT)
    {
        SpbDeviceWrite(context, FTS1BA90A_CLEAR_EVENT_STACK, sizeof(FTS1BA90A_CLEAR_EVENT_STACK));
        return TRUE;
    }
    if (remaining)
    {
        status =
            SpbDeviceWriteRead(context, FTS1BA90A_READ_ALL_EVENTS, events + FTS1BA90A_EVENT_SIZE,
                               sizeof(FTS1BA90A_READ_ALL_EVENTS), remaining * FTS1BA90A_EVENT_SIZE);
        if (!NT_SUCCESS(status))
        {
            return TRUE;
        }
    }

    for (index = 0; index <= remaining; ++index)
    {
        UCHAR *event = events + index * FTS1BA90A_EVENT_SIZE;
        UCHAR id;
        FTS1BA90A_CONTACT contact;
        if (!FtsDecodeTouchEvent(event, &id, &contact))
        {
            continue;
        }
        context->Contacts[id] = contact;
        changed = TRUE;
    }
    if (!changed)
    {
        return TRUE;
    }

    for (index = 0; index < FTS1BA90A_MAX_CONTACTS; ++index)
    {
        FTS1BA90A_CONTACT *contact = &context->Contacts[index];
        UCHAR *point;
        if (!contact->Active && !contact->PendingRelease)
        {
            continue;
        }
        point = &report.points[reported * sizeof(inputpoint)];
        point[0] = contact->Active ? 0x07 : 0x06;
        point[1] = (UCHAR)index;
        point[2] = (UCHAR)contact->X;
        point[3] = (UCHAR)(contact->X >> 8);
        point[4] = (UCHAR)contact->Y;
        point[5] = (UCHAR)(contact->Y >> 8);
        ++reported;
    }
    status = WdfIoQueueRetrieveNextRequest(context->ManualQueue, &request);
    if (!NT_SUCCESS(status))
    {
        return TRUE;
    }
    report.reportId = CONTROL_FEATURE_REPORT_ID;
    report.DIG_TouchScreenContactCount = (UCHAR)reported;
    status = RequestCopyFromBuffer(request, &report, sizeof(report));
    if (NT_SUCCESS(status))
    {
        for (index = 0; index < FTS1BA90A_MAX_CONTACTS; ++index)
        {
            context->Contacts[index].PendingRelease = FALSE;
        }
    }
    WdfRequestComplete(request, status);
    return TRUE;
}

NTSTATUS
SpbDeviceOpen(_In_ PDEVICE_CONTEXT Device)
{
    WDF_IO_TARGET_OPEN_PARAMS open;
    DECLARE_UNICODE_STRING_SIZE(path, RESOURCE_HUB_PATH_SIZE);
    LARGE_INTEGER delay;
    UCHAR event[FTS1BA90A_EVENT_SIZE];
    NTSTATUS status;

    status = RESOURCE_HUB_CREATE_PATH_FROM_ID(&path, Device->PeripheralId.LowPart,
                                              Device->PeripheralId.HighPart);
    if (!NT_SUCCESS(status))
    {
        return status;
    }
    WDF_IO_TARGET_OPEN_PARAMS_INIT_OPEN_BY_NAME(&open, &path, GENERIC_READ | GENERIC_WRITE);
    open.ShareAccess = 0;
    status = WdfIoTargetOpen(Device->SpbController, &open);
    if (!NT_SUCCESS(status))
    {
        return status;
    }

    // FTS1BA90A emits boot-complete only after an explicit restart.
    delay.QuadPart = -20 * 10000;
    KeDelayExecutionThread(KernelMode, FALSE, &delay);
    status = SpbDeviceWrite(Device, FTS1BA90A_RESET, sizeof(FTS1BA90A_RESET));
    if (!NT_SUCCESS(status))
    {
        return status;
    }
    delay.QuadPart = -140 * 10000;
    KeDelayExecutionThread(KernelMode, FALSE, &delay);
    status = SpbDeviceWriteRead(Device, FTS1BA90A_READ_ONE_EVENT, event,
                                sizeof(FTS1BA90A_READ_ONE_EVENT), sizeof(event));
    if (!NT_SUCCESS(status))
    {
        return status;
    }
    if (!FtsIsBootComplete(event))
    {
        return STATUS_DEVICE_PROTOCOL_ERROR;
    }
    status = SpbDeviceWrite(Device, FTS1BA90A_TOUCH_FUNCTION, sizeof(FTS1BA90A_TOUCH_FUNCTION));
    if (!NT_SUCCESS(status))
    {
        return status;
    }
    status =
        SpbDeviceWrite(Device, FTS1BA90A_CLEAR_EVENT_STACK, sizeof(FTS1BA90A_CLEAR_EVENT_STACK));
    if (!NT_SUCCESS(status))
    {
        return status;
    }
    status = SpbDeviceWrite(Device, FTS1BA90A_SENSE_ON, sizeof(FTS1BA90A_SENSE_ON));
    if (!NT_SUCCESS(status))
    {
        return status;
    }
    return status;
}

VOID
SpbDeviceClose(_In_ PDEVICE_CONTEXT Device)
{
    WdfIoTargetClose(Device->SpbController);
}

NTSTATUS
SpbDeviceWrite(_In_ PDEVICE_CONTEXT Device, _In_ PVOID Buffer, _In_ size_t Length)
{
    WDF_MEMORY_DESCRIPTOR memory;
    WDF_REQUEST_SEND_OPTIONS options;
    ULONG_PTR transferred;
    NTSTATUS status;
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&memory, Buffer, (ULONG)Length);
    WDF_REQUEST_SEND_OPTIONS_INIT(&options, WDF_REQUEST_SEND_OPTION_TIMEOUT);
    WDF_REQUEST_SEND_OPTIONS_SET_TIMEOUT(&options, WDF_REL_TIMEOUT_IN_MS(FTS1BA90A_IO_TIMEOUT_MS));
    status = WdfIoTargetSendWriteSynchronously(Device->SpbController, NULL, &memory, NULL, &options,
                                               &transferred);
    if (NT_SUCCESS(status) && transferred != Length)
    {
        return STATUS_DEVICE_PROTOCOL_ERROR;
    }
    return status;
}

NTSTATUS
SpbDeviceWriteRead(_In_ PDEVICE_CONTEXT Device, _In_ PVOID Input, _In_ PVOID Output,
                   _In_ size_t InputLength, _In_ size_t OutputLength)
{
    SPB_TRANSFER_LIST_AND_ENTRIES(2) transfers;
    WDF_MEMORY_DESCRIPTOR memory;
    WDF_REQUEST_SEND_OPTIONS options;
    ULONG_PTR transferred;
    NTSTATUS status;

    SPB_TRANSFER_LIST_INIT(&transfers.List, 2);
    transfers.List.Transfers[0] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(SpbTransferDirectionToDevice,
                                                                      0, Input, (ULONG)InputLength);
    transfers.List.Transfers[1] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(
        SpbTransferDirectionFromDevice, 0, Output, (ULONG)OutputLength);
    WDF_MEMORY_DESCRIPTOR_INIT_BUFFER(&memory, &transfers, sizeof(transfers));
    WDF_REQUEST_SEND_OPTIONS_INIT(&options, WDF_REQUEST_SEND_OPTION_TIMEOUT);
    WDF_REQUEST_SEND_OPTIONS_SET_TIMEOUT(&options, WDF_REL_TIMEOUT_IN_MS(FTS1BA90A_IO_TIMEOUT_MS));
    status =
        WdfIoTargetSendIoctlSynchronously(Device->SpbController, NULL, IOCTL_SPB_EXECUTE_SEQUENCE,
                                          &memory, NULL, &options, &transferred);
    if (NT_SUCCESS(status) && transferred != InputLength + OutputLength)
    {
        return STATUS_DEVICE_PROTOCOL_ERROR;
    }
    return status;
}

NTSTATUS
ReadDescriptorFromRegistry(WDFDEVICE Device)
/*++
Routine Description:
    Read HID report descriptor from registry
Arguments:
    device - pointer to a device object.
Return Value:
    NT status code.
--*/
{
    WDFKEY hKey = NULL;
    NTSTATUS status;
    UNICODE_STRING xRevertName;
    UNICODE_STRING yRevertName;
    UNICODE_STRING xYExchangeName;
    UNICODE_STRING xMinName;
    UNICODE_STRING xMaxName;
    UNICODE_STRING yMinName;
    UNICODE_STRING yMaxName;
    PDEVICE_CONTEXT deviceContext;
    WDF_OBJECT_ATTRIBUTES attributes;

    deviceContext = GetDeviceContext(Device);

    status = WdfDeviceOpenRegistryKey(Device, PLUGPLAY_REGKEY_DEVICE, KEY_READ,
                                      WDF_NO_OBJECT_ATTRIBUTES, &hKey);

    if (NT_SUCCESS(status))
    {

        RtlInitUnicodeString(&xRevertName, L"XRevert");
        RtlInitUnicodeString(&yRevertName, L"YRevert");
        RtlInitUnicodeString(&xYExchangeName, L"XYExchange");
        RtlInitUnicodeString(&xMinName, L"XMin");
        RtlInitUnicodeString(&xMaxName, L"XMax");
        RtlInitUnicodeString(&yMinName, L"YMin");
        RtlInitUnicodeString(&yMaxName, L"YMax");

        WDF_OBJECT_ATTRIBUTES_INIT(&attributes);
        attributes.ParentObject = Device;

        status = WdfRegistryQueryULong(hKey, &xRevertName, &XRevert);
        status = WdfRegistryQueryULong(hKey, &yRevertName, &YRevert);
        status = WdfRegistryQueryULong(hKey, &xYExchangeName, &XYExchange);
        status = WdfRegistryQueryULong(hKey, &xMinName, &XMin);
        status = WdfRegistryQueryULong(hKey, &xMaxName, &XMax);
        status = WdfRegistryQueryULong(hKey, &yMinName, &YMin);
        status = WdfRegistryQueryULong(hKey, &yMaxName, &YMax);

        WdfRegistryClose(hKey);
    }

    return status;
}

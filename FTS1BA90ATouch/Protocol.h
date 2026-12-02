#pragma once

#define FTS1BA90A_EVENT_SIZE 8
#define FTS1BA90A_EVENT_COUNT 32
#define FTS1BA90A_MAX_CONTACTS 10
#define FTS1BA90A_MASK_LEFT_EVENTS 0x3f
#define FTS1BA90A_MASK_TOUCH_STATE 0xc0
#define FTS1BA90A_MASK_TID 0x3c
#define FTS1BA90A_MASK_EID 0x03
#define FTS1BA90A_TS_NONE 0
#define FTS1BA90A_TS_PRESS 1
#define FTS1BA90A_TS_MOVE 2
#define FTS1BA90A_TS_RELEASE 3
#define FTS1BA90A_EVENT_ID_COORDINATE 0
#define FTS1BA90A_EVENT_ID_STATUS 1
#define FTS1BA90A_EVENT_INFO 2
#define FTS1BA90A_EVENT_VENDOR_INFO 7
#define FTS1BA90A_INFO_BOOT_COMPLETE 0

typedef struct _FTS1BA90A_CONTACT
{
    unsigned short X;
    unsigned short Y;
    unsigned char Active;
    unsigned char PendingRelease;
} FTS1BA90A_CONTACT;

static __inline int FtsDecodeTouchEvent(const unsigned char *Event, unsigned char *Id,
                                        FTS1BA90A_CONTACT *Contact)
{
    unsigned char id = (Event[0] & FTS1BA90A_MASK_TID) >> 2;
    unsigned char state = (Event[0] & FTS1BA90A_MASK_TOUCH_STATE) >> 6;

    if ((Event[0] & FTS1BA90A_MASK_EID) != FTS1BA90A_EVENT_ID_COORDINATE ||
        id >= FTS1BA90A_MAX_CONTACTS || state == FTS1BA90A_TS_NONE)
    {
        return 0;
    }

    *Id = id;
    Contact->X = (Event[1] << 4) | (Event[3] >> 4);
    Contact->Y = (Event[2] << 4) | (Event[3] & 0x0f);
    Contact->Active = state != FTS1BA90A_TS_RELEASE;
    Contact->PendingRelease = state == FTS1BA90A_TS_RELEASE;
    return 1;
}

static __inline int FtsIsBootComplete(const unsigned char *Event)
{
    unsigned char type = (Event[0] >> 2) & 0x0f;

    return (type == FTS1BA90A_EVENT_INFO || type == FTS1BA90A_EVENT_VENDOR_INFO) &&
           Event[1] == FTS1BA90A_INFO_BOOT_COMPLETE;
}

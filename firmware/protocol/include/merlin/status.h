#ifndef STATUS_MERLIN_H
#define STATUS_MERLIN_H

/* Response status codes, protocol.md §8. Values are wire format. */
typedef enum {
    MEC_STATUS_OK              = 0x00,
    MEC_STATUS_IN_PROGRESS     = 0x01, /* SPI placeholder only */
    MEC_STATUS_NO_REQUEST      = 0x02, /* SPI placeholder only */
    MEC_STATUS_BAD_CRC         = 0x03,
    MEC_STATUS_BAD_FRAME       = 0x04,
    MEC_STATUS_INVALID_COMMAND = 0x05,
    MEC_STATUS_INVALID_LENGTH  = 0x06,
    MEC_STATUS_INVALID_PARAM   = 0x07,
    MEC_STATUS_UNSUPPORTED     = 0x08,
    MEC_STATUS_BUSY            = 0x09,
    MEC_STATUS_NOT_PERMITTED   = 0x0A,
    MEC_STATUS_TIMEOUT         = 0x0B,
    MEC_STATUS_OVERFLOW        = 0x0C,
    MEC_STATUS_HW_ERROR        = 0x0D,
    MEC_STATUS_INTERNAL        = 0x0E,
    /* 0x0F-0x7F reserved (treat as INTERNAL), 0x80-0xFF command-specific */
} mec_status_t;

#endif

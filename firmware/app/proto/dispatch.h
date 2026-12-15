#ifndef DISPATCH_MERLIN_H
#define DISPATCH_MERLIN_H

#include "merlin/frame.h"
#include <stdint.h>

typedef uint8_t (*mec_handler_fn_t)(const mec_frame_t *req, mec_frame_t *resp);

typedef struct {
    uint8_t cmd;
    uint16_t min_len;
    uint16_t max_len;
    mec_handler_fn_t handler;

} mec_cmd_entry_t;

void mec_dispatch(const mec_frame_t *req, mec_frame_t *resp);

#endif

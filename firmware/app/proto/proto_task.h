#ifndef PROTO_TASK_MERLIN_H
#define PROTO_TASK_MERLIN_H

#include <stdint.h>
typedef struct {
    uint32_t rx_frames;
    uint32_t rx_bad_crc;
    uint32_t rx_bad_frame;
    uint32_t tx_errors;
} proto_stats_t;


void proto_task(void *arg);
void proto_task_get_stats(proto_stats_t* stats);



#endif

#ifndef CMD_CORE_MERLIN_H
#define CMD_CORE_MERLIN_H

#include "merlin/frame.h"
#include <stdint.h>
uint8_t cmd_ping(const mec_frame_t* req, mec_frame_t* resp);
uint8_t cmd_get_features(const mec_frame_t* req, mec_frame_t* resp);
uint8_t cmd_get_version(const mec_frame_t* req, mec_frame_t* resp);

#endif

/* SPDX-License-Identifier: MIT */
/*
 * Protocol version, protocol.md §15.
 * Shared by firmware, host tool and Linux driver.
 * Major: incompatible change (peers with different majors do not talk).
 * Minor: backwards-compatible additions.
 */
#ifndef MERLIN_VERSION_H
#define MERLIN_VERSION_H

#define MEC_PROTO_MAJOR 1U
#define MEC_PROTO_MINOR 0U

#endif /* MERLIN_VERSION_H */

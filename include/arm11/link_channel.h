#pragma once

/*
 *   This file is part of open_agb_firm
 *   Copyright (C) 2026 open_agb_firm contributors
 *
 *   This program is free software: you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation, either version 3 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdbool.h>
#include <stdint.h>
#include "link_proto.h"


#ifdef __cplusplus
extern "C"
{
#endif

// ARM11 side of the channel in link_proto.h as state machine without hardware access
// so it can also be tested on a PC.

typedef struct
{
	uint32_t frames;    // Good requests (including repeated ones).
	uint32_t crcErrors; // Requests with wrong checksum.
	uint32_t timeouts;  // ARM7 stopped clocking in the middle of a frame.
	uint32_t aborts;    // ARM7 ended a frame early.
	uint32_t glitches;  // Data changed without clock edge.
} LinkStats;

typedef struct
{
	uint8_t state;
	bool active;       // true while the keys must be overridden with out.
	bool cacheValid;
	uint8_t lastCmd;
	uint8_t lastSeq;
	uint16_t out;      // Override value while active.
	uint16_t lastIn;
	uint16_t pos;
	uint16_t crc;
	uint16_t txSize;
	uint32_t lastEdge; // Time of the last clock edge.
	uint32_t timeout;
	LinkStats stats;
	uint8_t rx[3 + LINK_MAX_PAYLOAD + 2];
	uint8_t tx[2 + LINK_MAX_PAYLOAD + 2];
} LinkChannel;



void linkChannelInit(LinkChannel *const ch, const uint32_t timeout);

/**
 * @brief      Runs the state machine. Call this as often as possible.
 *
 * @param      ch    The channel.
 * @param[in]  in    Current KEYCNT value. Must be stable (read twice with same result).
 * @param[in]  now   Current time in the same unit as the timeout. May wrap around.
 *
 * @return     Returns true if out or active changed.
 */
bool linkChannelStep(LinkChannel *const ch, uint16_t in, const uint32_t now);

#ifdef __cplusplus
} // extern "C"
#endif

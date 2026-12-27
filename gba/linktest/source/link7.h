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

#include <stdint.h>
#include "link_proto.h"


// ARM7 side of the channel in link_proto.h. No dependencies and no hidden state besides
// Link7 so it can later be injected into games.

typedef enum
{
	LINK7_OK          = 0,
	LINK7_NO_ANSWER   = 1, // Nobody answered the hello. Not running on open_agb_firm or linkChannel=false.
	LINK7_TIMEOUT     = 2, // ARM11 stopped answering in the middle of a frame.
	LINK7_BAD_CRC     = 3, // Response checksum mismatch.
	LINK7_REMOTE_CRC  = 4, // ARM11 got a request with wrong checksum.
	LINK7_BAD_CMD     = 5  // Unknown command.
} Link7Result;

typedef struct
{
	uint8_t seq;
	uint32_t reReads;  // Key register changed between 2 reads after a clock edge (bit skew).
	uint32_t retries;
} Link7;

/**
 * @brief      Sends a command and receives the response. Blocks until done.
 *
 * @param      link     The link state. Zero initialize before the first call.
 * @param[in]  cmd      The command.
 * @param[in]  data     The request payload.
 * @param[in]  len      The request payload size.
 * @param      out      The output buffer. Must have space for LINK_MAX_PAYLOAD bytes.
 * @param      outLen   The response payload size.
 *
 * @return     Returns the result of the last attempt.
 */
Link7Result link7Transfer(Link7 *link, uint8_t cmd, const uint8_t *data, uint8_t len, uint8_t *out, uint8_t *outLen);

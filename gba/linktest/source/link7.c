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

#include "link7.h"


#define REG_KEYINPUT  (*(const volatile uint16_t*)0x4000130)
#define REG_KEYCNT    (*(volatile uint16_t*)0x4000132)

#define MAX_TRIES     (3u)
// Loop iterations. ARM11 has 50 ms per byte so we need to wait longer than that
// before retrying a timed out frame. HELLO is polled every ~20 us by ARM11.
#define HELLO_LOOPS   (0x1000u)
#define BYTE_LOOPS    (0x10000u)
#define RELEASE_LOOPS (0x400u)

typedef struct
{
	Link7 *link;
	unsigned clk;
	int failed;
} Frame;



static unsigned clockByte(Frame *const f, const unsigned byte)
{
	if(f->failed) return 0;

	const unsigned clk = f->clk ^= LINK_CLK;
	REG_KEYCNT = LINK_ACTIVE | clk | byte;

	for(unsigned i = BYTE_LOOPS; i > 0; i--)
	{
		const unsigned keys = REG_KEYINPUT;
		if((keys & (LINK_ACTIVE | LINK_CLK)) != (LINK_ACTIVE | clk)) continue;

		// Different clock domains. Only trust the data if it's stable.
		if(REG_KEYINPUT == keys) return keys & LINK_DATA_MASK;
		f->link->reReads++;
	}

	f->failed = 1;
	return 0;
}

static void endFrame(void)
{
	// Wait for the buttons to come back. The last override always has the active bit (L) set
	// so this may match if L is released and the rest matches too. Don't wait forever.
	const unsigned last = REG_KEYINPUT;
	REG_KEYCNT = 0;
	for(unsigned i = RELEASE_LOOPS; i > 0 && REG_KEYINPUT == last; i--);
}

static Link7Result tryTransfer(Link7 *const link, const unsigned cmd, const uint8_t *const data, const unsigned len,
                               uint8_t *const out, uint8_t *const outLen)
{
	REG_KEYCNT = LINK_HELLO;
	unsigned loops = HELLO_LOOPS;
	while(REG_KEYINPUT != LINK_HELLO_ACK)
	{
		if(--loops == 0)
		{
			REG_KEYCNT = 0;
			return LINK7_NO_ANSWER;
		}
	}

	// Request.
	Frame f = {link, 0, 0};
	const uint8_t header[3] = {cmd, link->seq, len};
	unsigned crc = LINK_CRC_INIT;
	for(unsigned i = 0; i < 3; i++)
	{
		crc = linkCrc16(crc, header[i]);
		clockByte(&f, header[i]);
	}
	for(unsigned i = 0; i < len; i++)
	{
		crc = linkCrc16(crc, data[i]);
		clockByte(&f, data[i]);
	}
	clockByte(&f, crc & 0xFF);
	clockByte(&f, crc>>8);

	// Response.
	const unsigned status = clockByte(&f, 0);
	const unsigned size = clockByte(&f, 0);
	crc = linkCrc16(linkCrc16(LINK_CRC_INIT, status), size);
	for(unsigned i = 0; i < size && !f.failed; i++)
	{
		const unsigned byte = clockByte(&f, 0);
		crc = linkCrc16(crc, byte);
		out[i] = byte;
	}
	unsigned rxCrc = clockByte(&f, 0);
	rxCrc |= clockByte(&f, 0)<<8;
	endFrame();

	if(f.failed)     return LINK7_TIMEOUT;
	if(crc != rxCrc) return LINK7_BAD_CRC;
	*outLen = size;
	if(status == LINK_STATUS_BAD_CRC) return LINK7_REMOTE_CRC;
	return (status == LINK_STATUS_OK ? LINK7_OK : LINK7_BAD_CMD);
}

Link7Result link7Transfer(Link7 *link, uint8_t cmd, const uint8_t *data, uint8_t len, uint8_t *out, uint8_t *outLen)
{
	// Restore whatever the game had in there (keypad IRQ).
	const uint16_t keycnt = REG_KEYCNT;

	if(++link->seq == 0) link->seq = 1; // 0 means no retry detection.

	Link7Result res;
	unsigned tries = MAX_TRIES;
	while(1)
	{
		res = tryTransfer(link, cmd, data, len, out, outLen);
		if(res == LINK7_OK || res == LINK7_NO_ANSWER || res == LINK7_BAD_CMD || --tries == 0) break;
		link->retries++;
	}

	REG_KEYCNT = keycnt;
	return res;
}

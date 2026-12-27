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

#include <string.h>
#include "arm11/link_channel.h"


enum
{
	STATE_IDLE    = 0, // Waiting for hello.
	STATE_RX      = 1, // Receiving a request.
	STATE_TX      = 2, // Sending the response.
	STATE_RELEASE = 3  // Waiting until ARM7 clears the active bit.
};



static void putU32(uint8_t *const out, const uint32_t val)
{
	out[0] = val;
	out[1] = val>>8;
	out[2] = val>>16;
	out[3] = val>>24;
}

static void finishResponse(LinkChannel *const ch, const uint8_t status, const uint8_t len)
{
	uint8_t *const tx = ch->tx;
	tx[0] = status;
	tx[1] = len;

	const unsigned size = 2u + len;
	unsigned crc = LINK_CRC_INIT;
	for(unsigned i = 0; i < size; i++) crc = linkCrc16(crc, tx[i]);
	tx[size]     = crc;
	tx[size + 1] = crc>>8;
	ch->txSize = size + 2;
}

static void handleRequest(LinkChannel *const ch)
{
	// The checksum over data + little endian CRC can't be compared to a constant. Compare directly.
	const uint8_t *const rx = ch->rx;
	const uint8_t cmd = rx[0];
	const uint8_t seq = rx[1];
	const uint8_t len = rx[2];
	const unsigned rxCrc = rx[3 + len] | (unsigned)rx[4 + len]<<8;
	if(rxCrc != ch->crc)
	{
		// Overwrites the cached response.
		ch->stats.crcErrors++;
		ch->cacheValid = false;
		finishResponse(ch, LINK_STATUS_BAD_CRC, 0);
		return;
	}

	ch->stats.frames++;
	if(ch->cacheValid && seq != 0 && seq == ch->lastSeq && cmd == ch->lastCmd)
		return; // Retry. The old response is still in the buffer.

	uint8_t *const payload = &ch->tx[2];
	uint8_t status = LINK_STATUS_OK;
	uint8_t outLen = 0;
	switch(cmd)
	{
		case LINK_CMD_INFO:
			memcpy(payload, LINK_INFO_MAGIC, 4);
			payload[4] = LINK_PROTO_VERSION;
			memset(&payload[5], 0, 3);
			outLen = 8;
			break;
		case LINK_CMD_ECHO:
			memcpy(payload, &rx[3], len);
			outLen = len;
			break;
		case LINK_CMD_STATS:
			putU32(&payload[0],  ch->stats.frames);
			putU32(&payload[4],  ch->stats.crcErrors);
			putU32(&payload[8],  ch->stats.timeouts);
			putU32(&payload[12], ch->stats.aborts);
			putU32(&payload[16], ch->stats.glitches);
			outLen = 20;
			break;
		default:
			status = LINK_STATUS_BAD_CMD;
	}
	finishResponse(ch, status, outLen);

	ch->lastCmd = cmd;
	ch->lastSeq = seq;
	ch->cacheValid = (cmd != LINK_CMD_INFO);
}

void linkChannelInit(LinkChannel *const ch, const uint32_t timeout)
{
	memset(ch, 0, sizeof(*ch));
	ch->timeout = timeout;
}

bool linkChannelStep(LinkChannel *const ch, uint16_t in, const uint32_t now)
{
	in &= LINK_WIRE_MASK;

	if(ch->state == STATE_IDLE)
	{
		if(in != LINK_HELLO) return false;

		ch->state    = STATE_RX;
		ch->active   = true;
		ch->out      = LINK_HELLO_ACK;
		ch->lastIn   = in;
		ch->lastEdge = now;
		ch->pos      = 0;
		ch->crc      = LINK_CRC_INIT;
		return true;
	}

	// End of frame.
	if(!(in & LINK_ACTIVE))
	{
		if(ch->state != STATE_RELEASE) ch->stats.aborts++;
		const bool changed = ch->active;
		ch->active = false;
		ch->state  = STATE_IDLE;
		return changed;
	}

	const bool edge = ((in ^ ch->lastIn) & LINK_CLK) != 0;
	if(!edge)
	{
		if(in != ch->lastIn)
		{
			// Not settled yet or somebody else wrote KEYCNT. Keep waiting for the clock.
			ch->lastIn = in;
			ch->stats.glitches++;
		}
		if(ch->active && now - ch->lastEdge > ch->timeout)
		{
			// Give the buttons back.
			ch->stats.timeouts++;
			ch->active = false;
			ch->state  = STATE_RELEASE;
			return true;
		}
		return false;
	}
	ch->lastIn   = in;
	ch->lastEdge = now;
	if(!ch->active) return false; // Timed out frame.

	uint8_t response = 0;
	if(ch->state == STATE_RX)
	{
		const unsigned pos = ch->pos++;
		ch->rx[pos] = in; // Can't overflow. See the size check below.

		const unsigned dataSize = (pos < 2 ? 3u : 3u + ch->rx[2]);
		if(pos < dataSize) ch->crc = linkCrc16(ch->crc, ch->rx[pos]);
		if(pos == dataSize + 1)
		{
			// The clock is mirrored after this. No need for a busy signal.
			handleRequest(ch);
			ch->pos   = 0;
			ch->state = STATE_TX;
		}
	}
	else if(ch->state == STATE_TX)
	{
		response = ch->tx[ch->pos++];
		if(ch->pos == ch->txSize) ch->state = STATE_RELEASE;
	}

	ch->out = LINK_ACTIVE | (in & LINK_CLK) | response;
	return true;
}

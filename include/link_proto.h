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

// Byte channel between the GBA side (ARM7) and the 3DS side (ARM11).
// Shared by the firmware, the GBA code and the host tests. Plain C99 only.
//
// Wires:
//   ARM7 -> ARM11: KEYCNT bits 0-9, seen by ARM11 in REG_LGY11_PADCNT.
//   ARM11 -> ARM7: REG_LGY11_PAD_VAL (all keys overridden), seen by ARM7 in KEYINPUT.
//
// Both directions use the same layout:
//   bits 0-7 data, bit 8 clock (toggles for each byte), bit 9 frame active.
//
// A frame starts with ARM7 writing LINK_HELLO. ARM11 takes over the keys and answers
// LINK_HELLO_ACK. ARM7 then clocks bytes in lockstep: it toggles the clock and waits until
// ARM11 mirrors the clock. There are no timing requirements besides the timeouts, so
// IRQs on either side only slow a frame down.
//   Request:  cmd, seq, len, payload[len], crc16 lo, crc16 hi
//   Response: status, len, payload[len], crc16 lo, crc16 hi  (ARM7 clocks out dummy bytes)
// The frame ends with ARM7 clearing the active bit. The real buttons are visible again then.
//
// A repeated seq (other than 0) with the same cmd returns the previous response without
// executing the command again. This makes retries safe.
//
// KEYCNT bit 14 (IRQ enable) must stay 0 during a frame or the overrides cause keypad IRQs.

#define LINK_DATA_MASK        (0xFFu)
#define LINK_CLK              (1u<<8)
#define LINK_ACTIVE           (1u<<9)
#define LINK_WIRE_MASK        (0x3FFu)

#define LINK_HELLO            (LINK_ACTIVE | 0xA5u)
#define LINK_HELLO_ACK        (LINK_ACTIVE | 0x5Au)

#define LINK_MAX_PAYLOAD      (255u)
#define LINK_PROTO_VERSION    (1u)
#define LINK_INFO_MAGIC       "OAFL"  // First 4 bytes of the LINK_CMD_INFO response.

// Commands.
#define LINK_CMD_INFO         (0x01u) // Returns magic[4], version, 3 reserved bytes. Resets seq tracking.
#define LINK_CMD_ECHO         (0x02u) // Returns the request payload.
#define LINK_CMD_STATS        (0x03u) // Returns 5 u32: frames, crcErrors, timeouts, aborts, glitches.

// Response status.
#define LINK_STATUS_OK        (0x00u)
#define LINK_STATUS_BAD_CRC   (0xE1u)
#define LINK_STATUS_BAD_CMD   (0xE2u)

#define LINK_CRC_INIT         (0xFFFFu)

// CRC-16/CCITT-FALSE. Table-free variant, small enough for injecting into games.
static inline unsigned linkCrc16(unsigned crc, unsigned byte)
{
	crc = ((crc>>8) | (crc<<8)) & 0xFFFFu;
	crc ^= byte;
	crc ^= (crc & 0xFFu)>>4;
	crc ^= (crc<<12) & 0xFFFFu;
	crc ^= (crc & 0xFFu)<<5;
	return crc & 0xFFFFu;
}

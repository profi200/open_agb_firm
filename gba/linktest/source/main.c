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

// Test ROM for the GBA <-> ARM11 channel. Needs linkChannel=true in open_agb_firm.

#include <gba.h>
#include <stdio.h>
#include <string.h>
#include "link7.h"


#define FRAMES_PER_TEST  (1000u)
#define TIMER_HZ         (16777216u / 64)

static Link7 g_link;
static u8 g_tx[LINK_MAX_PAYLOAD], g_rx[LINK_MAX_PAYLOAD];
static u32 g_dmaBuf[256];
static volatile bool g_busyIrq = false;
static u32 g_rng = 0x12345678;

// Read by tools/link_test. Don't reorder.
volatile struct
{
	u32 magic;
	u32 state; // 0 = running, 1 = done, 2 = no answer.
	u32 ok[3], bad[3], bytesPerSec[3], maxUs[3];
	u32 ghostKeys;
} g_result = {.magic = 0x544C464F};



static u32 rng(void)
{
	g_rng ^= g_rng<<13;
	g_rng ^= g_rng>>17;
	g_rng ^= g_rng<<5;
	return g_rng;
}

// Timer 2 + 3 as 32 bit counter with 262144 Hz.
static void timerInit(void)
{
	REG_TM2CNT_L = 0;
	REG_TM3CNT_L = 0;
	REG_TM3CNT_H = TIMER_COUNT | TIMER_START;
	REG_TM2CNT_H = 1 | TIMER_START; // Prescaler 64.
}

static u32 timerGet(void)
{
	u32 hi, lo;
	do
	{
		hi = REG_TM3CNT_L;
		lo = REG_TM2CNT_L;
	} while(hi != REG_TM3CNT_L);
	return hi<<16 | lo;
}

// Behaves like a game with a slow VBlank handler and DMAs.
static void vblankIsr(void)
{
	if(!g_busyIrq) return;

	const u32 start = timerGet();
	while(timerGet() - start < TIMER_HZ / 1000 * 3) // 3 ms.
	{
		REG_DMA3SAD = 0x8000000;
		REG_DMA3DAD = (u32)g_dmaBuf;
		REG_DMA3CNT = DMA32 | DMA_IMMEDIATE | DMA_ENABLE | 256;
	}
}

static void runTest(const u32 id, const char *const name, const u32 maxLen, const bool randomLen, const bool busy)
{
	iprintf("%s\n", name);
	g_busyIrq = busy;

	u32 ok = 0, bad = 0, bytes = 0, total = 0, maxT = 0;
	for(u32 i = 0; i < FRAMES_PER_TEST; i++)
	{
		const u32 len = (randomLen ? rng() % (maxLen + 1) : maxLen);
		for(u32 j = 0; j < len; j++) g_tx[j] = rng()>>11;
		memset(g_rx, 0, sizeof(g_rx));

		u8 outLen = 0;
		const u32 start = timerGet();
		const Link7Result res = link7Transfer(&g_link, LINK_CMD_ECHO, g_tx, len, g_rx, &outLen);
		const u32 t = timerGet() - start;

		// Nobody should hold buttons during the tests so this must be 0.
		if((~REG_KEYINPUT & 0x3FF) != 0) g_result.ghostKeys++;

		total += t;
		if(t > maxT) maxT = t;
		if(res == LINK7_OK && outLen == len && memcmp(g_tx, g_rx, len) == 0)
		{
			ok++;
			bytes += len;
		}
		else bad++;
	}
	g_busyIrq = false;

	const u32 bps = (total != 0 ? (u32)((uint64_t)bytes * TIMER_HZ / total) : 0);
	const u32 maxUs = (u32)((uint64_t)maxT * 1000000 / TIMER_HZ);
	g_result.ok[id] = ok;
	g_result.bad[id] = bad;
	g_result.bytesPerSec[id] = bps;
	g_result.maxUs[id] = maxUs;
	iprintf(" ok %lu bad %lu\n %lu B/s max %lu us\n", ok, bad, bps, maxUs);
}

static u32 getU32(const u8 *const p)
{
	return p[0] | p[1]<<8 | p[2]<<16 | (u32)p[3]<<24;
}

int main(void)
{
	irqInit();
	irqSet(IRQ_VBLANK, vblankIsr);
	irqEnable(IRQ_VBLANK);
	consoleDemoInit();
	timerInit();

	iprintf("oaf link channel test\nDon't press buttons!\n");
	u8 outLen = 0;
	while(1)
	{
		const Link7Result res = link7Transfer(&g_link, LINK_CMD_INFO, NULL, 0, g_rx, &outLen);
		if(res == LINK7_OK && outLen >= 5 && memcmp(g_rx, LINK_INFO_MAGIC, 4) == 0) break;

		g_result.state = 2;
		iprintf("\x1b[3;0HNo connection (error %d)\nIs linkChannel=true set?\n", res);
		VBlankIntrWait();
	}
	g_result.state = 0;
	iprintf("\x1b[3;0HConnected. Protocol v%u     \n                        \n", g_rx[4]);

	runTest(0, "1: 16 byte frames", 16, false, false);
	runTest(1, "2: 0-255 byte frames", 255, true, false);
	runTest(2, "3: same with 3 ms IRQs+DMA", 255, true, true);

	iprintf("retry %lu skew %lu ghost %lu\n", g_link.retries, g_link.reReads, g_result.ghostKeys);
	if(link7Transfer(&g_link, LINK_CMD_STATS, NULL, 0, g_rx, &outLen) == LINK7_OK && outLen >= 20)
	{
		iprintf("A11 crc %lu tmo %lu abr %lu gl %lu\n", getU32(&g_rx[4]), getU32(&g_rx[8]),
		        getU32(&g_rx[12]), getU32(&g_rx[16]));
	}
	g_result.state = 1;

	// Keep the channel busy while showing the buttons.
	while(1)
	{
		VBlankIntrWait();
		const Link7Result res = link7Transfer(&g_link, LINK_CMD_ECHO, g_tx, 64, g_rx, &outLen);
		iprintf("\x1b[19;0HTry buttons: %03lx link %s", (u32)~REG_KEYINPUT & 0x3FF, (res == LINK7_OK ? "ok " : "BAD"));
	}

	return 0;
}

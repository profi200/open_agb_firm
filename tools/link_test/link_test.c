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

// Runs the GBA test ROM in libmgba against the real ARM11 state machine.
// This checks protocol and code but not the timing or behavior of the 3DS hardware.
// Usage: link_test linktest.gba <clean|skew|noise|stall|late|off> [screenshot.ppm]

#include <mgba/flags.h>
#include <mgba/core/core.h>
#include <mgba/core/log.h>
#include <mgba/gba/core.h>
#include <mgba/internal/gba/gba.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "arm11/link_channel.h"


#define MAX_STEPS  (400000000ull)
#define TIMEOUT    (420000u) // Instructions. Roughly 50 ms of slow ROM code.

static void noLog(struct mLogger *l, int c, enum mLogLevel v, const char *f, va_list a)
{
	(void)l; (void)c; (void)v; (void)f; (void)a;
}

int main(int argc, char *argv[])
{
	if(argc < 3) return 2;
	const char *const mode = argv[2];
	const bool off = !strcmp(mode, "off"), skew = !strcmp(mode, "skew");
	const bool noise = !strcmp(mode, "noise"), stall = !strcmp(mode, "stall");
	const bool late = !strcmp(mode, "late");

	struct mLogger logger = {.log = noLog};
	mLogSetDefaultLogger(&logger);
	struct mCore *const core = GBACoreCreate();
	core->init(core);
	mCoreInitConfig(core, NULL);
	static color_t fb[240 * 160];
	core->setVideoBuffer(core, fb, 240);
	if(!mCoreLoadFile(core, argv[1])) return 2;
	core->reset(core);
	struct GBA *const gba = core->board;

	// Find the result struct in RAM. .data is copied by the crt0 so search later.
	uint32_t resAddr = 0;

	static LinkChannel ch;
	linkChannelInit(&ch, TIMEOUT);
	srand(1);
	uint16_t wire = 0x3FF, lastIn = 0;
	uint32_t state = 0;
	int stallSteps = 0;
	unsigned stalls = 0, lates = 0, recovered = 0;
	uint32_t stallFrames = 0;
	bool recovering = false;
	uint32_t timeSkip = 0;
	uint64_t steps, doneAt = 0;
	unsigned next = 0;
	for(steps = 0; steps < MAX_STEPS; steps++)
	{
		core->step(core);

		if(!off && next-- == 0)
		{
			next = rand() % 8; // ARM11 polling jitter.
			uint16_t in = gba->memory.io[0x132 / 2] & 0x3FF;

			// ARM11 disappears for longer than both timeouts.
			if(stall && stallSteps == 0 && ch.active && rand() % 1000000 == 0)
			{
				stallSteps = 5000000;
				stalls++;
				stallFrames = ch.stats.frames;
				recovering = true;
			}
			// ARM7 is stuck in an IRQ handler for longer than the ARM11 timeout.
			if(late && ch.active && rand() % 200000 == 0)
			{
				timeSkip += TIMEOUT + 1;
				lates++;
			}
			if(noise && in != lastIn && rand() % 20000 == 0) in ^= 1u<<(rand() % 8);
			lastIn = in;

			// Require multiple good frames after each stall.
			if(recovering && ch.stats.frames >= stallFrames + 5)
			{
				recovering = false;
				recovered++;
			}

			const uint16_t old = wire;
			if(stallSteps == 0 && linkChannelStep(&ch, in, steps + timeSkip)) wire = (ch.active ? ch.out : 0x3FF);
			if(old != wire)
			{
				if(noise && rand() % 20000 == 0) wire ^= 1u<<(rand() % 8);
				if(skew)
				{
					// Bits arrive at different times.
					const uint16_t mask = rand();
					core->setKeys(core, ~((old & mask) | (wire & ~mask)) & 0x3FF);
					core->step(core);
				}
				core->setKeys(core, ~wire & 0x3FF);
			}
		}
		if(stallSteps > 0) stallSteps--;

		if(steps % 100000 == 0)
		{
			for(uint32_t a = 0x3000000; resAddr == 0 && a < 0x3007000; a += 4)
				if(core->busRead32(core, a) == 0x544C464F) resAddr = a;
			if(resAddr != 0) state = core->busRead32(core, resAddr + 4);
			if(state != 0 && doneAt == 0) doneAt = steps;
			if(doneAt != 0 && steps - doneAt > 2000000) break;
		}
	}

	uint32_t r[15] = {0};
	for(unsigned i = 0; i < 15 && resAddr != 0; i++) r[i] = core->busRead32(core, resAddr + i * 4);
	printf("%-5s state %u ok %u/%u/%u bad %u/%u/%u ghost %u | frames %u crc %u tmo %u abort %u glitch %u\n", mode, r[1],
	       r[2], r[3], r[4], r[5], r[6], r[7], r[14], ch.stats.frames, ch.stats.crcErrors, ch.stats.timeouts,
	       ch.stats.aborts, ch.stats.glitches);

	if(argc > 3)
	{
		FILE *const f = fopen(argv[3], "wb");
		fprintf(f, "P6 240 160 255\n");
		for(unsigned i = 0; i < 240 * 160; i++) fwrite(&fb[i], 1, 3, f);
		fclose(f);
	}

	if(stall || late) printf("      %u stalls (%u recovered), %u late\n", stalls, recovered, lates);

	// Transfers during a stall must fail and a dead ARM11 can't release the keys.
	// Only check that the link recovers after each stall.
	if(stall) return (r[1] == 1 && stalls > 0 && recovered == stalls) ? 0 : 1;
	if(late && (lates == 0 || ch.stats.timeouts == 0)) return 1;
	if(off) return r[1] == 2 ? 0 : 1;
	return (r[1] == 1 && r[5] + r[6] + r[7] == 0 && r[14] == 0) ? 0 : 1;
}

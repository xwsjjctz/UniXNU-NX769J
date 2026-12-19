// SPDX-License-Identifier: BSD-2-Clause-Patent
// Real PM4 encoder, ring and wait loop. A software peer controls completion.
#include "GpuRingProbe.h"
#include "GpuClockCheck.h"
#include "GpuCmdDb.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace nx769j_gpu;
namespace {
uint32_t data[8192], mem[1024], wptr, rptr;
unsigned writes, complete;
bool drop;
uint64_t ticks;
int writeReg(void *, uint32_t reg, uint32_t value) {
	if (reg == 0x807 && value) {
		++writes;
		if (drop && writes == 2) return 0;
		wptr = value;
		if (writes <= complete) {
			rptr = wptr;
			mem[1] = writes;
		}
	}
	return 0;
}
int readReg(void *, uint32_t reg, uint32_t *out) {
	*out = reg == 0x806 ? rptr : 0;
	return 0;
}
void run(unsigned successes, bool loseWrite) {
	wptr = rptr = writes = ticks = 0;
	complete = successes;
	drop = loseWrite;
	NativeAdrenoRing ring;
	NativeAdrenoRingIo io{nullptr, writeReg, readReg, [](void *) {return 0;}, nullptr, nullptr};
	NativeAdrenoRingCache cache{nullptr,
	    [](void *, const volatile uint32_t *, size_t) {return 0;},
	    [](void *, volatile uint32_t *, size_t) {return 0;}};
	NativeAdrenoRingClock clock{nullptr, [](void *) {return ticks;}, [](void *) {ticks += 1000; return 0;}};
	assert(!ring.attach(&io, &cache, data, sizeof(data), 0x100000, mem, sizeof(mem), 0x108000));
	unsigned samples = 0;
	bool ok = probeRing(ring, clock, [](uint32_t &r, uint32_t &w) {r = rptr; w = wptr;},
	    [&](bool framed, const RingSample &s) {
			assert(framed == (samples == 1));
			++samples;
			assert(s.status == 0 && s.issued == samples && s.current && !s.pending);
			assert(s.submitted != s.before);
			assert((s.hardware != s.submitted) == (loseWrite && framed));
			assert(s.wait == (samples <= successes ? NativeAdrenoRingFenceComplete : NativeAdrenoRingFenceTimeout));
			assert(s.seen == (samples <= successes ? samples : successes));
			if (samples > successes) assert(s.finalRead == s.before);
	    });
	assert(ok == (successes == 2));
	assert(samples == (successes ? 2u : 1u) && writes == samples);
	assert(ticks == (ok ? 0u : 200000u));
}
}
int main() {
	run(2, false);
	run(0, false);
	run(1, false);
	run(1, true);
	assert(meizu_gpu_clock_gate(0, 3) && !meizu_gpu_clock_gate(0, ~0u));
	assert(!meizu_gpu_clock_gate(7, 0));
	unsigned char db[172] = {};
	db[4]=0xdb; db[5]=0x30; db[6]=0x03; db[7]=0x0c;
	db[8]=3; db[12]=24; db[14]=1;
	std::memcpy(db+144, "gfx.lvl", 7);
	db[162]=3; db[164]=4; db[168]=5; db[170]=9;
	MeizuArcResource arc{};
	assert(meizuArcResource(db, sizeof(db), "gfx.lvl", &arc) && arc.count == 2 && arc.levels[1] == 9);
	assert(!meizuArcResource(db, sizeof(db)-1, "gfx.lvl", &arc));
	assert(!meizuArcResource(db, sizeof(db), "mx.lvl", &arc));
	std::puts("PASS: plain/framed completion, both timeouts, dropped WPTR, clock gates and ARC bounds");
}

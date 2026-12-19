// SPDX-License-Identifier: BSD-2-Clause-Patent
#pragma once
#include "NativeAdrenoRing.h"
extern "C" {
#include "AdrenoPM4.h"
}

namespace nx769j_gpu {
// Run before publish(), while ring 0 has a single owner. Never replay a timed-out packet.
struct RingSample {
	uint32_t before, submitted, hardware, finalRead, finalWrite;
	uint32_t issued, seen, status, wait;
	bool current, pending;
};

template <class Read, class Report>
bool probeRing(NativeAdrenoRing &ring, const NativeAdrenoRingClock &clock,
    Read readPointers, Report reportSample)
{
	uint32_t words[8] = {};
	for (auto &word : words) {
		if (AdrenoPM4Type7(0x10, 0, &word) != AdrenoPM4Success) return false;
	}
	for (unsigned framed = 0; framed < 2; ++framed) {
		RingSample sample = {};
		sample.before = ring.writePointer();
		sample.wait = ~0u; // no wait on submit failure
		sample.status = framed ? ring.submitFramed(words, 8, &sample.issued)
		                       : ring.submit(words, 8, &sample.issued);
		sample.submitted = ring.writePointer();
		sample.current = ring.current();
		sample.pending = ring.restorePending();
		uint32_t unused = 0;
		readPointers(unused, sample.hardware);
		if (!sample.status) {
			sample.wait = ring.wait(sample.issued, &clock, 200000, &sample.seen);
		}
		readPointers(sample.finalRead, sample.finalWrite);
		reportSample(framed != 0, sample);
		if (sample.status || sample.wait != NativeAdrenoRingFenceComplete) return false;
	}
	return true;
}
} // namespace nx769j_gpu

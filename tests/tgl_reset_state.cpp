#include "kern_tgl_reset_state.hpp"
#include <cassert>
#include <unordered_map>
#include <vector>

using namespace TGLResetState;

namespace {
struct MockMMIO {
	std::unordered_map<uint32_t, uint32_t> regs;
	std::unordered_map<uint32_t, uint32_t> unicastWritten;
	std::vector<std::pair<uint32_t, uint32_t>> writes;
	bool failMMIO = false;

	uint32_t read(uint32_t r) const {
		if (failMMIO) return UINT32_MAX;
		auto it = regs.find(r);
		return it == regs.end() ? 0U : it->second;
	}

	void write(uint32_t r, uint32_t v) {
		writes.emplace_back(r, v);
		// Model Gen12 masked register behavior for masked entries.
		bool isMasked = false;
		bool isMCR = false;
		for (const auto &e : Entries) {
			if (e.reg == r) {
				isMasked = (e.mask != 0U);
				isMCR = e.mcr;
				break;
			}
		}
		if (isMasked) {
			const uint32_t mask = (v >> 16) & 0xFFFFU;
			const uint32_t data = v & 0xFFFFU;
			regs[r] = (regs[r] & ~mask) | (data & mask);
		} else {
			regs[r] = v;
		}
		if (isMCR) {
			// Ensure MCR writes always occurred under multicast mode.
			assert((regs[MCRSelector] & MCRMulticast) == MCRMulticast);
			unicastWritten[r] = regs[MCRSelector];
		}
	}
};
} // namespace

int main() {
	// 1. computeReadFDC selects lowest non-fused DSS while preserving slice 0 and setting multicast bit.
	assert(computeReadFDC(0x00000000U, 0x0000003FU) == 0x80000000U);
	assert(computeReadFDC(0x00000000U, 0x0000003CU) == 0x82000000U); // DSS 0/1 fused off -> DSS 2
	assert(computeReadFDC(0x08000000U, 0xFFFFFFFFU) == 0x88000000U); // bad fuse -> fallback preserve

	// 2. Full record -> GRDOM_RENDER wipe -> restore round-trip.
	MockMMIO hw;
	hw.regs[GeometryDSSEnable] = 0x3EU; // DSS 0 fused off, DSS 1 is lowest -> ss=1
	hw.regs[MCRSelector] = 0x01000000U;
	for (uint32_t i = 0; i < MOCSCount; ++i) hw.regs[MOCSBase + 4U * i] = 0x50U + i;
	for (uint32_t i = 0; i < PATCount; ++i) hw.regs[PATBase + 4U * i] = (i % 2U == 0U) ? 0x10U : 0x00U;
	hw.regs[0xB020U] = 0x00500051U;
	for (const auto &e : Entries) {
		if (e.reg == 0x4A08U) hw.regs[e.reg] = 0x0600U;
		else if (e.reg == 0xB134U) hw.regs[e.reg] = 0xD0000020U;
		else if (e.reg == 0xB120U) hw.regs[e.reg] = 0xFFFFFFFDU;
		else if (e.reg == 0x9424U) hw.regs[e.reg] = 0xFFFFFFFEU;
		else if (e.mask) hw.regs[e.reg] = 0x0800U;
		else hw.regs[e.reg] = 0x12340000U | (e.reg & 0xFFFFU);
	}
	hw.regs[GSYNCRegister] = GSYNCDisableBit;

	State st {};
	hw.failMMIO = true;
	assert(!record(st, [&](uint32_t r) { return hw.read(r); }, [&](uint32_t r, uint32_t v) { hw.write(r, v); }));
	assert(!st.recorded && st.aborts == 1 && hw.writes.empty());
	hw.failMMIO = false;

	assert(record(st, [&](uint32_t r) { return hw.read(r); }, [&](uint32_t r, uint32_t v) { hw.write(r, v); }));
	assert(st.recorded);
	assert(st.savedFDC == 0x01000000U);
	assert(st.readFDC == 0x81000000U);
	assert(hw.regs[MCRSelector] == 0x01000000U); // original selector restored

	// Simulate GRDOM_RENDER reset wiping everything in render/GT domain back to HW defaults,
	// while native restore puts 0x4090 (index 36) back and leaves others wiped. Also alter bit 2 of 0x4A08
	// to verify we leave bit 2 untouched!
	for (uint32_t i = 0; i < MOCSCount; ++i) {
		if (i != MOCSSkipIndex) hw.regs[MOCSBase + 4U * i] = 0U;
	}
	for (uint32_t i = 0; i < PATCount; ++i) hw.regs[PATBase + 4U * i] = 0U;
	for (const auto &e : Entries) {
		hw.regs[e.reg] = (e.reg == 0x4A08U) ? 0x0004U : 0U;
	}
	hw.regs[GSYNCRegister] = 0U;
	hw.regs[MCRSelector] = 0U;
	hw.writes.clear();
	hw.unicastWritten.clear();

	const uint32_t restored = restore(st, [&](uint32_t r) { return hw.read(r); }, [&](uint32_t r, uint32_t v) { hw.write(r, v); }, true);
	// 63 MOCS + 4 non-zero PAT (0,2,4,6) + 36 Entries + 1 GSYNC = 104 wiped regs restored.
	assert(restored == 63U + 4U + EntryCount + 1U);
	assert(st.restores == 1U && st.lastWipedTotal == restored && st.mocsRestored == 63U);
	assert(st.patRestored == 4U && st.l3Restored == 11U && st.renderRestored == (EntryCount - 11U));
	assert(st.gsyncRestored == 1U && st.fdcRestored == 1U);
	assert(hw.regs[0x4A08U] == 0x0604U); // bits 9..10 restored, bit 2 untouched!
	assert(hw.regs[0xB134U] == 0xD0000020U && hw.regs[0xB120U] == 0xFFFFFFFDU);
	assert(hw.regs[0x4000U] == 0x50U && hw.regs[0x4090U] == (0x50U + 36U));
	assert(hw.regs[0x7304U] == 0x0800U && hw.regs[0xE4F4U] == 0x0800U);
	assert(hw.regs[GSYNCRegister] == GSYNCDisableBit);
	assert(hw.regs[MCRSelector] == 0x01000000U);
	// Verify MCR entries were all written under multicast bit enabled.
	for (const auto &e : Entries) {
		if (e.mcr) assert((hw.unicastWritten[e.reg] & MCRMulticast) == MCRMulticast);
	}
	// Verify masked writes used exact upper-16 write-enable masks.
	for (const auto &w : hw.writes) {
		if (w.first == 0x4A08U) assert((w.second >> 16) == 0x0600U);
		if (w.first == 0x7304U || w.first == 0xE184U || w.first == 0xE4F4U) assert((w.second >> 16) == 0xFFFFU);
	}

	// 3. Idempotency: second restore when nothing wiped performs zero non-MCR register writes.
	hw.writes.clear();
	const uint32_t second = restore(st, [&](uint32_t r) { return hw.read(r); }, [&](uint32_t r, uint32_t v) { hw.write(r, v); }, true);
	assert(second == 0U && st.restores == 2U && st.lastWipedTotal == 0U);
	for (const auto &w : hw.writes) assert(w.first == MCRSelector);
	// When savedFDC already has MCRMulticast+steered DSS, even MCRSelector writes are zero.
	State stZero {};
	hw.regs[GeometryDSSEnable] = 0x3FU;
	hw.regs[MCRSelector] = MCRMulticast;
	assert(record(stZero, [&](uint32_t r) { return hw.read(r); }, [&](uint32_t r, uint32_t v) { hw.write(r, v); }));
	hw.writes.clear();
	assert(restore(stZero, [&](uint32_t r) { return hw.read(r); }, [&](uint32_t r, uint32_t v) { hw.write(r, v); }, true) == 0U);
	assert(hw.writes.empty());
	// Previous non-zero wipe samples are retained across clean calls.
	assert(st.samples[0].reg == MOCSBase && st.samples[0].saved == 0x50U);

	// 4. Fail-safe abort on MMIO offline leaves hardware untouched.
	hw.failMMIO = true;
	assert(restore(st, [&](uint32_t r) { return hw.read(r); }, [&](uint32_t r, uint32_t v) { hw.write(r, v); }, true) == 0U);
	assert(st.aborts == 2U);

	return 0;
}

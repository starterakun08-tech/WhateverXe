// Preserve Gen12 global MOCS, PAT, L3, and render/MCR registers across
// render-domain GPU resets (GRDOM_RENDER 0x941C=0x2) on Tiger Lake.
// Apple's populateResetRegisterList saves only 19 legacy registers (plus
// LNCFCMOCS0..31 in WhateverXe #309), leaving 63 GEN12_GLOBAL_MOCS, PAT,
// L3 allocation/SQ controls, and render/MCR workarounds cleared to hardware
// defaults until reboot.
#ifndef KERN_TGL_RESET_STATE_HPP
#define KERN_TGL_RESET_STATE_HPP

#include <stdint.h>
#include <string.h>

namespace TGLResetState {

constexpr uint32_t Schema = 1;
constexpr uint32_t MCRSelector = 0xFDCU;
constexpr uint32_t MCRMulticast = 0x80000000U;
constexpr uint32_t GeometryDSSEnable = 0x913CU;
constexpr uint32_t GSYNCRegister = 0xB0A0U;
constexpr uint32_t GSYNCDisableBit = 0x4U;

constexpr uint32_t MOCSBase = 0x4000U;
constexpr uint32_t MOCSCount = 64U;
constexpr uint32_t MOCSSkipIndex = 36U; // 0x4090 is owned by native reset list
constexpr uint32_t PATBase = 0x4800U;
constexpr uint32_t PATCount = 8U;

enum Group : uint8_t { GroupL3 = 0, GroupRender = 1 };

struct Entry {
	uint32_t reg;
	uint16_t mask; // 0 = full 32-bit R/W; non-zero = upper-16 masked low-16 R/W
	bool mcr;      // Gen12 MCR range (0x9520..0x955F, 0xB100..0xB3FF, 0xDE80..0xE8FF)
	uint8_t group;
};

constexpr Entry Entries[] {
	// L3 / GT cache / bank arbitration
	{0xB000U, 0x0000U, false, GroupL3}, // GEN7_SARCHKMD
	{0xB100U, 0x0000U, true,  GroupL3}, // GEN8_L3SQCREG1
	{0xB104U, 0x0000U, true,  GroupL3}, // GEN8_L3SQCREG2
	{0xB10CU, 0x0000U, true,  GroupL3}, // L3 cache config (0xFDC-steered in native)
	{0xB118U, 0x0000U, true,  GroupL3}, // GEN8_L3SQCREG4
	{0xB11CU, 0x0000U, true,  GroupL3}, // GEN9_SCRATCH1
	{0xB120U, 0x0000U, true,  GroupL3}, // L3 config
	{0xB134U, 0x0000U, true,  GroupL3}, // GEN12_L3_ALLOC
	{0xB138U, 0x0000U, true,  GroupL3}, // GEN12_L3_ALLOC2
	{0xB404U, 0x0000U, false, GroupL3}, // GEN11_GLBLINVL
	{0xB43CU, 0x0000U, false, GroupL3}, // GEN11_LSN_UNSLCVC
	// Render / Slice / Subslice / Row / Sampler / HDC workarounds & gating
	{0x2050U, 0xFFFFU, false, GroupRender}, // RC_PSMI_CTRL
	{0x20D8U, 0xFFFFU, false, GroupRender}, // GEN12_CS_DEBUG_MODE2
	{0x2214U, 0x0000U, false, GroupRender}, // HSW_MI_PREDICATE_RESULT_2
	{0x2248U, 0x0000U, false, GroupRender}, // GEN9_CTX_PREEMPT_REG
	{0x25A4U, 0xFFFFU, false, GroupRender}, // CS chicken
	{0x4A08U, 0x0600U, false, GroupRender}, // GAMTARBMODE bits 9..10 (leave reset bit 2)
	{0x4AB8U, 0x0000U, false, GroupRender}, // GAMT_CHKN_BIT_REG
	{0x4DDCU, 0x0000U, false, GroupRender}, // MMCD_MISC_CTRL
	{0x5584U, 0xFFFFU, false, GroupRender}, // Render chicken
	{0x7014U, 0xFFFFU, false, GroupRender}, // COMMON_SLICE_CHICKEN2
	{0x7300U, 0xFFFFU, false, GroupRender}, // COMMON_SLICE_CHICKEN4
	{0x7304U, 0xFFFFU, false, GroupRender}, // GEN11_COMMON_SLICE_CHICKEN3
	{0x83A4U, 0xFFFFU, false, GroupRender}, // VF_PREEMPTION
	{0x9424U, 0x0000U, false, GroupRender}, // GEN7_MISCCPCTL
	{0x9434U, 0x0000U, false, GroupRender}, // UNSLICE_UNIT_LEVEL_CLKGATE
	{0x94D4U, 0x0000U, false, GroupRender}, // GEN11_SLICE_UNIT_LEVEL_CLKGATE
	{0x9528U, 0x0000U, true,  GroupRender}, // SUBSLICE_UNIT_LEVEL_CLKGATE2
	{0xCF08U, 0x0000U, false, GroupRender}, // GAM/TLB control
	{0xE180U, 0xFFFFU, true,  GroupRender}, // HALF_SLICE_CHICKEN2
	{0xE184U, 0xFFFFU, true,  GroupRender}, // GEN8_HALF_SLICE_CHICKEN3
	{0xE18CU, 0xFFFFU, true,  GroupRender}, // GEN10_SAMPLER_MODE
	{0xE48CU, 0xFFFFU, true,  GroupRender}, // GEN9_ROW_CHICKEN4
	{0xE4F0U, 0xFFFFU, true,  GroupRender}, // GEN8_ROW_CHICKEN
	{0xE4F4U, 0xFFFFU, true,  GroupRender}, // GEN8_ROW_CHICKEN2
	{0xE5F0U, 0xFFFFU, true,  GroupRender}, // XEHP_HDC_CHICKEN0
};

constexpr unsigned EntryCount = sizeof(Entries) / sizeof(Entries[0]);

struct Sample {
	uint32_t reg;
	uint32_t wiped;
	uint32_t saved;
};

struct State {
	bool recorded;
	uint32_t savedFDC;
	uint32_t readFDC;
	uint32_t mocs[MOCSCount];
	uint32_t pat[PATCount];
	uint32_t values[EntryCount];

	uint32_t restores;
	uint32_t lastWipedTotal;
	uint32_t totalRestored;
	uint32_t mocsRestored;
	uint32_t patRestored;
	uint32_t l3Restored;
	uint32_t renderRestored;
	uint32_t mcrRestored;
	uint32_t fdcRestored;
	uint32_t gsyncRestored;
	uint32_t aborts;
	Sample samples[4];
};

inline uint32_t computeReadFDC(uint32_t oldFDC, uint32_t geometryDSS) {
	uint32_t steered = oldFDC | MCRMulticast;
	const uint32_t low = geometryDSS & 0xFFU;
	if (geometryDSS != UINT32_MAX && low != 0U) {
		uint32_t ss = 0;
		while (ss < 8U && !((low >> ss) & 1U)) ++ss;
		// Tiger Lake has 1 slice (slice 0); route MCR reads to lowest active DSS.
		steered = (oldFDC & ~0x7F000000U) | ((ss & 7U) << 24) | MCRMulticast;
	}
	return steered;
}

inline uint32_t encodeMaskedWrite(uint32_t saved, uint16_t mask) {
	return (static_cast<uint32_t>(mask) << 16) | (saved & mask);
}

template<class Read, class Write>
inline bool record(State &s, Read read, Write write) {
	if (s.recorded) return true;
	// Verify MMIO and forcewake before mutating MCR steering.
	if (read(MOCSBase) == UINT32_MAX || read(0xB020U) == UINT32_MAX) {
		++s.aborts;
		return false;
	}
	const uint32_t oldFDC = read(MCRSelector);
	if (oldFDC == UINT32_MAX) {
		++s.aborts;
		return false;
	}
	const uint32_t dss = read(GeometryDSSEnable);
	const uint32_t readFDC = computeReadFDC(oldFDC, dss);
	if (readFDC != oldFDC) write(MCRSelector, readFDC);

	uint32_t mocs[MOCSCount] {};
	uint32_t pat[PATCount] {};
	uint32_t values[EntryCount] {};
	bool ok = true;

	for (uint32_t i = 0; i < MOCSCount; ++i) {
		if (i == MOCSSkipIndex) continue;
		mocs[i] = read(MOCSBase + 4U * i);
		if (mocs[i] == UINT32_MAX) { ok = false; break; }
	}
	for (uint32_t i = 0; ok && i < PATCount; ++i) {
		pat[i] = read(PATBase + 4U * i);
		if (pat[i] == UINT32_MAX) { ok = false; break; }
	}
	for (uint32_t i = 0; ok && i < EntryCount; ++i) {
		values[i] = read(Entries[i].reg);
		// Checksentinel on MCR vs non-MCR: 0xB120 can legitimately be 0xFFFFFFFD,
		// not 0xFFFFFFFF; a masked reg has upper 16 bits = 0.
		if (values[i] == UINT32_MAX) { ok = false; break; }
	}

	if (readFDC != oldFDC) write(MCRSelector, oldFDC);
	if (!ok) {
		++s.aborts;
		return false;
	}

	s.savedFDC = oldFDC;
	s.readFDC = readFDC;
	memcpy(s.mocs, mocs, sizeof(mocs));
	memcpy(s.pat, pat, sizeof(pat));
	memcpy(s.values, values, sizeof(values));
	s.recorded = true;
	return true;
}

template<class Read, class Write>
inline uint32_t restore(State &s, Read read, Write write, bool gsyncApplied = false) {
	if (!s.recorded) return 0;
	if (read(MOCSBase) == UINT32_MAX || read(0xB020U) == UINT32_MAX) {
		++s.aborts;
		return 0;
	}
	const uint32_t curFDC = read(MCRSelector);
	if (curFDC == UINT32_MAX) {
		++s.aborts;
		return 0;
	}

	uint32_t wiped = 0;
	uint32_t sampleIdx = 0;
	Sample localSamples[4] {};
	auto recordSample = [&](uint32_t reg, uint32_t oldVal, uint32_t newVal) {
		if (sampleIdx < 4U) localSamples[sampleIdx++] = {reg, oldVal, newVal};
	};

	for (uint32_t i = 0; i < MOCSCount; ++i) {
		if (i == MOCSSkipIndex) continue;
		const uint32_t reg = MOCSBase + 4U * i;
		const uint32_t cur = read(reg);
		if (cur != UINT32_MAX && cur != s.mocs[i]) {
			write(reg, s.mocs[i]);
			++s.mocsRestored;
			++wiped;
			recordSample(reg, cur, s.mocs[i]);
		}
	}

	for (uint32_t i = 0; i < PATCount; ++i) {
		const uint32_t reg = PATBase + 4U * i;
		const uint32_t cur = read(reg);
		if (cur != UINT32_MAX && cur != s.pat[i]) {
			write(reg, s.pat[i]);
			++s.patRestored;
			++wiped;
			recordSample(reg, cur, s.pat[i]);
		}
	}

	// Ensure MCR reads come from the active DSS and MCR writes broadcast
	// to all subslices/L3 banks.
	if (curFDC != s.readFDC) write(MCRSelector, s.readFDC);

	for (uint32_t i = 0; i < EntryCount; ++i) {
		const Entry &e = Entries[i];
		const uint32_t cur = read(e.reg);
		if (cur == UINT32_MAX) continue;
		const uint32_t saved = s.values[i];
		if (e.mask == 0U) {
			if (cur != saved) {
				write(e.reg, saved);
				++wiped;
				if (e.group == GroupL3) ++s.l3Restored;
				else ++s.renderRestored;
				if (e.mcr) ++s.mcrRestored;
				recordSample(e.reg, cur, saved);
			}
		} else {
			const uint32_t m = e.mask;
			if ((cur & m) != (saved & m)) {
				const uint32_t wval = encodeMaskedWrite(saved, e.mask);
				write(e.reg, wval);
				++wiped;
				if (e.group == GroupL3) ++s.l3Restored;
				else ++s.renderRestored;
				if (e.mcr) ++s.mcrRestored;
				recordSample(e.reg, cur, wval);
			}
		}
	}

	if (gsyncApplied) {
		const uint32_t cur = read(GSYNCRegister);
		if (cur != UINT32_MAX && !(cur & GSYNCDisableBit)) {
			write(GSYNCRegister, cur | GSYNCDisableBit);
			++s.gsyncRestored;
			++wiped;
			recordSample(GSYNCRegister, cur, cur | GSYNCDisableBit);
		}
	}

	if (s.readFDC != s.savedFDC || curFDC != s.savedFDC) {
		write(MCRSelector, s.savedFDC);
		if (curFDC != s.savedFDC) ++s.fdcRestored;
	}

	(void)read(MOCSBase);
	++s.restores;
	s.lastWipedTotal = wiped;
	s.totalRestored += wiped;
	if (wiped > 0U) memcpy(s.samples, localSamples, sizeof(localSamples));
	return wiped;
}

} // namespace TGLResetState

#endif

// CPU contract for S0ix-aware -wex-scanlineunmask (kern_tgl_scanline.hpp).
#include "kern_tgl_scanline.hpp"
#include <cassert>
#include <cstdio>

using namespace TGLScanlineUnmask;

int main() {
	// Pipe A scanline event is bit 0 (must stay 0 = unmasked in Value).
	static_assert(Reg == 0x44050U && Value == 0xB077EFEEU && !(Value & 1U), "DERRMR Pipe A bit 0 unmasked");

	// System sleep (S0ix): never touch MMIO; armed pauses timer cleanly until wake kick.
	assert(evaluate(true, true, true, true, true, 0xFFFFFFFFU) == Action::SleepPause);
	assert(evaluate(false, false, false, true, true, 0xFFFFFFFFU) == Action::SleepPause);
	// Early sleep before initial arm: retry without touching MMIO.
	assert(evaluate(true, true, true, true, false, 0xFFFFFFFFU) == Action::WaitRetry);

	// Awake but BAR / IRQ bridge / PCI memory decode disabled: do not touch MMIO.
	assert(evaluate(false, true, true, false, true, Value) == Action::WaitRetry);
	assert(evaluate(true, false, true, false, true, Value) == Action::WaitRetry);
	assert(evaluate(true, true, false, false, true, Value) == Action::WaitRetry);

	// Awake and hardware ready: first arm always writes Value even if garbage matches.
	assert(evaluate(true, true, true, false, false, 0xFFFFFFFFU) == Action::WriteValue);
	assert(evaluate(true, true, true, false, false, Value) == Action::WriteValue);

	// Armed & awake: rewrite on any drift (reset value 0xffffffff), hold when intact.
	assert(evaluate(true, true, true, false, true, 0xFFFFFFFFU) == Action::WriteValue);
	assert(evaluate(true, true, true, false, true, Value | 1U) == Action::WriteValue);
	assert(evaluate(true, true, true, false, true, Value) == Action::Hold);

	puts("tgl_scanline: DERRMR unmask & S0ix sleep/PCI decode gates ok");
	return 0;
}

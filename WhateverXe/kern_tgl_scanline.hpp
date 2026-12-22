// -wex-scanlineunmask (S0ix-aware): keeps Display Error Response Mask Register
// (DERRMR 0x44050) bit 0 (Pipe A scanline event) unmasked via CPU writes
// (0xb077efee) because Apple TGL command-stream LRI writes to 0x44050 fail
// to land on Tiger Lake, causing MI_WAIT_FOR_EVENT / WAIT_ON_SCANLINE hangs.
// Pure hardware-gate helper testable on CPU without kernel headers.
#ifndef kern_tgl_scanline_hpp
#define kern_tgl_scanline_hpp
#include <stdint.h>

namespace TGLScanlineUnmask {
constexpr uint32_t Reg = 0x44050U;
constexpr uint32_t Value = 0xB077EFEEU;
constexpr uint32_t WaitPolls = 600U;

enum class Action : uint8_t {
	WaitRetry,   // Accelerator BAR, PCI MSE, or IRQ bridge not active yet; do not touch MMIO
	SleepPause,  // Entering/in system sleep (S0ix): pause timer until wake kick
	WriteValue,  // First write or drifted register value -> write Value (0xb077efee)
	Hold         // Register already equals Value; keep periodic guard
};

inline Action evaluate(bool barReady, bool irqEnabled, bool pciDecodeEnabled, bool sleeping,
                       bool armed, uint32_t currentVal) {
	if (sleeping) return armed ? Action::SleepPause : Action::WaitRetry;
	if (!barReady || !irqEnabled || !pciDecodeEnabled) return Action::WaitRetry;
	return (!armed || currentVal != Value) ? Action::WriteValue : Action::Hold;
}
}
#endif

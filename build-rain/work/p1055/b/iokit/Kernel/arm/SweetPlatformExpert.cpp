/*
 * Minimal device-tree platform expert for Redmi Note 10 Pro (sweet).
 * Uses XNU's normal platform, power-domain and nub initialization. Hardware
 * interrupt and power-management services are supplied by separate drivers.
 */
#include <pexpert/arm64/board_config.h>

#if defined(SWEET)
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <pexpert/pexpert.h>

class SweetPlatformExpert : public IODTPlatformExpert {
	OSDeclareDefaultStructors(SweetPlatformExpert);

public:
	bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
	void processTopLevel(IORegistryEntry *root) APPLE_KEXT_OVERRIDE;
	const char *deleteList(void) APPLE_KEXT_OVERRIDE;
	const char *excludeList(void) APPLE_KEXT_OVERRIDE;
	long getGMTTimeOfDay(void) APPLE_KEXT_OVERRIDE;
	int haltRestart(unsigned int type) APPLE_KEXT_OVERRIDE;
};

extern "C" int sweet_spmi_init(void);
extern "C" vm_offset_t ml_io_map(vm_offset_t phys_addr, vm_size_t size);
extern "C" int sweet_pon_ps_hold(unsigned type);
extern "C" int sweet_spmi_read(unsigned sid, unsigned addr, uint8_t *out);
extern "C" char swapfilename[];                 /* osfmk/vm: MAX_SWAPFILENAME_LEN + 1 bytes */

/*
 * rain: the PM6125 RTC (rtc-pm8xxx, pm8941 layout: RTC_RW at 0x6000, RDATA0..3 at 0x6048) counts
 * seconds but is read-only to the apps processor; Android keeps the wall clock as RTC + an offset
 * of its own. Ours is boot-arg rtc_off (seconds). Re-read when the low byte rolled over meanwhile.
 */
static bool
rain_rtc_raw(uint32_t *secs)
{
	uint8_t b[4], again;

	if (sweet_spmi_init() != 0) {
		return false;
	}
	for (int tries = 0; tries < 3; tries++) {
		for (unsigned i = 0; i < 4; i++) {
			if (sweet_spmi_read(0, 0x6048 + i, &b[i]) != 0) {
				return false;
			}
		}
		if (sweet_spmi_read(0, 0x6048, &again) != 0) {
			return false;
		}
		if (again == b[0]) {
			*secs = b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
			return true;
		}
	}
	return false;
}

long
SweetPlatformExpert::getGMTTimeOfDay(void)
{
	uint32_t raw;
	int64_t off = 0;

	if (!rain_rtc_raw(&raw)) {
		IOLog("RAIN RTC: not readable, the clock starts at 1970\n");
		return 0;
	}
	PE_parse_boot_argn("rtc_off", &off, sizeof(off));
	IOLog("RAIN RTC: raw %u, rtc_off %lld -> %lld\n", raw, off, (int64_t)raw + off);
	return (long)((int64_t)raw + off);
}

/*
 * rain: nothing set PE_halt_restart, so "slide to power off" and restart reached
 * IOPlatformExpert::haltRestart, got -1 and the phone hung until a forced power-off.
 * PSCI SYSTEM_OFF / SYSTEM_RESET (TZ programs the PMIC); PS_HOLD low as the fallback.
 * Panics keep the old path so the panic screen stays readable.
 */
int
SweetPlatformExpert::haltRestart(unsigned int type)
{
	uint64_t fn;

	if (type == kPEHaltCPU || type == kPEUPSDelayHaltCPU) {
		fn = 0x84000008u;       /* PSCI SYSTEM_OFF */
	} else if (type == kPERestartCPU) {
		fn = 0x84000009u;       /* PSCI SYSTEM_RESET */
	} else {
		return IODTPlatformExpert::haltRestart(type);
	}
	/* rain: the PMIC must be told first, or PS_HOLD low is a warm reset either way */
	sweet_pon_ps_hold(fn == 0x84000008u ? 0x04 : 0x07);
	IOLog("RAIN: %s via PSCI\n", fn == 0x84000008u ? "power off" : "restart");
	__asm__ volatile("dsb sy" ::: "memory");
	register uint64_t x0 __asm__("x0") = fn;
	__asm__ volatile("smc #0" : "+r"(x0) : : "x1", "x2", "x3", "memory");
	vm_offset_t pshold = ml_io_map(0x0440b000u, 0x1000);    /* MPM PS_HOLD */
	if (pshold) {
		*(volatile uint32_t *)pshold = 0;
	}
	for (;;) {
		__asm__ volatile("wfe");
	}
}

OSDefineMetaClassAndStructors(SweetPlatformExpert, IODTPlatformExpert);

bool
SweetPlatformExpert::start(IOService *provider)
{
	IOLog("SWEET: starting device-tree platform expert\n");
	/*
	 * rain: our xnu is built as macOS (XNU_TARGET_OS_OSX), so swap files go to
	 * /System/Volumes/VM/swapfileN, which the iOS root does not have: every try failed with
	 * ENOENT ("Failed to open swap file 2") and the compressor never had swap. iOS's place.
	 */
	strlcpy(swapfilename, "/private/var/vm/swapfile", 1025);
	if (!IODTPlatformExpert::start(provider)) {
		return false;
	}
	registerService();
	publishResource("IORTC");       /* IOKitInitializeTime waits up to 30 s for one; ours is getGMTTimeOfDay */
	IOLog("SWEET: platform expert registered\n");
	return true;
}

const char *
SweetPlatformExpert::deleteList(void)
{
	return "()";
}

const char *
SweetPlatformExpert::excludeList(void)
{
	return "('chosen', 'defaults', 'cpus', 'options')";
}

void
SweetPlatformExpert::processTopLevel(IORegistryEntry *root)
{
	/*
	 * The stock implementation requires an Apple NVRAM /options node.
	 * SWEET has no NVRAM controller; publish real CPU/device nodes without
	 * inventing one. createNubs adds the topology's logical CPU/cluster IDs.
	 */
	IORegistryEntry *cpus = root->childFromPath("cpus", gIODTPlane);
	if (cpus != NULL) {
		createNubs(this, IODTFindMatchingEntries(cpus, kIODTExclusive, NULL));
		cpus->release();
	}
	createNubs(this, IODTFindMatchingEntries(root, kIODTExclusive, excludeList()));

	/*
	 * No AppleARMIO driver publishes the /arm-io children: do it here so
	 * built-in drivers (the display, AppleCLCD) can match them. The GIC is
	 * driven by the platform code and gets no nub. The nubs hang off this
	 * platform expert: IOPlatformDevice::compareName asks its provider.
	 */
	IORegistryEntry *armio = root->childFromPath("arm-io", gIODTPlane);
	if (armio != NULL) {
		createNubs(this, IODTFindMatchingEntries(armio, kIODTExclusive, "('gic')"));
		armio->release();
	}
}

/*
 * hw.target / hw.product come from IODTPlatformExpert: the first root
 * "compatible" string and "model" (D22AP / iPhone10,3 in the ADT), which
 * is what the iPhone userland (MobileGestalt) expects.
 */
#endif /* SWEET */

# iOS on Redmi 10C (`rain`): porting plan

Base: [MakrSas/ios-topaz](https://github.com/MakrSas/ios-topaz) @ `e477291` (Redmi Note 12 4G, SM6225 "khaje").
Hardware source: Xiaomi stock firmware `miui_FOGGlobal_V14.0.9.0.TGEMIXM` →
`vendor_boot` dtb #08 (Khaje SoC) + `dtbo` #34 ("RAIN KHAJE IDP nopmi", board-id 0x60022),
merged into `ios-topaz/dtb/rain.dts` (gitignored).

## Same as topaz (verified in the device tree)

| Item | rain | topaz |
| --- | --- | --- |
| SoC | khaje, msm-id 0x206 | khaje (SM6225) |
| GICv3 | 0xf200000 | 0xf200000 |
| UFS | 0x4804000 (fastboot: `variant: SM_ UFS`) | 0x4804000 |
| Splash framebuffer | 0x5c000000, 0xf00000 | 0x5c000000, 0xf00000 |
| Gold cores (MPIDR) | 0x100–0x103 | 0x100–0x103 |
| Power controller | RPM (rpm-smd), not RPMh | RPM |
| Vol+ | PMIC GPIO5 | PMIC GPIO5 |

So the shim, MMU, GIC, timer, UFS, ARMv8.0 work (patch 0081) and the Gold-core boot path should carry over unchanged.

## Different, needs work

1. **Screen: 720×1650** (topaz 1080×2400). Three possible panels in the DT (nt36528 Helitai, ft8006s Xinli,
   nt36525b BOE), all 720×1650 video mode; ABL picks one. Hard-coded 1080/2400 in patch 0114 and the
   framebuffer code. The iPhone X canvas (1125×2436) is wider than the panel, so it must be scaled
   (×0.64 → 720×1559), not just centred/cropped. **First milestone only needs the console stride/size right.**
2. **Touch: Novatek NT36xxx over SPI**, QUP0 SE0 `spi@4a80000` (IRQ 0x147), chip at CS0, 9.6 MHz,
   reset TLMM GPIO 86, IRQ TLMM GPIO 80, coords 0–719 × 0–1649.
   Topaz has FocalTech FT5452 over **I²C** on QUP0 SE2. Needs a new SPI-GENI path and the Novatek protocol
   (patches 0083–0090 are the model to follow). Some rain units may ship a FocalTech chip on the same bus
   (`compatible` lists both).
3. **RAM size**: memory node is filled in by ABL at boot. The default `mkadt.py` range (0xb0000000 + 0x4d000000)
   should exist on any 3 GB+ unit; `--highmem` assumes 4 GB at 0x1_40000000 and must not be used blindly.
4. **Logs**: the TWRP on this phone has no working USB, so topaz's "pull log ring from recovery" path is unavailable.
   Need a working recovery for rain, or use the on-screen console only, or port a USB live log.
5. **Wi-Fi / modem / GPU / audio**: not checked yet. Later.

## Boot log

| # | Date | Image | Result |
| --- | --- | --- | --- |
| 1 | 2026-11-07 | shim only, 720×1650, SCALE 3 (be66bb1) | ABL accepted boot v4; red console drawn, a8r8g8b8 OK; text cut off at the right |
| 2 | 2026-11-07 | shim only, SCALE 2 (d8d5349) | All readable. Silver MIDR 51AF8014 (no 16K) → PSCI CPU_ON 0x100 OK → Gold MIDR 411FD090 (A73), tg16=1. GICD 0x12, GICR 0xf380000; vtimer 30 irqs/300 ms, SGI1 10/10; GICR+ 0x101–0x103 ready. CPUFREQ max 2400 MHz. `SPEED silver=0x7B9DA gold=0x1D4C34`: gold ~3.8× slower than silver in the loop (open question, not blocking). LOADER: no payload (expected) |
| 3 | 2026-11-07 | shim + XNU (CI run 42414358196, Xcode 16.0, no chained fixups, plain unslid pointers), ADT 720×1650, `cpus=1 rd=ufsroot0 wdt=-1 sweettouch=0`, no ufsrw | **XNU runs.** Console scrolls: device-tree platform expert, AKS stub, IOWatchdog, CPUFREQ gold 2400 MHz, I2C1 SE1 ready, AMFI, CPU 1/1 (mpidr 0x100), BSD banner, MAC framework, battery static fallback, FB DSI0 + MDP VIG0 direct scanout from 0x5c000000 stride 2880, AMFI XNL, security policy loaded. Memory, GIC, timer and framebuffer values are right. Last line in photo: "Security policy loaded: Guarded vnode policy" |
| 4 | 2026-11-07 | as #3 + `sweetchg=0 io=0x4` | Identical screen, same last line, no extra io= output. In both #3 and #4 the last line sits on the bottom console row (51 rows × 32 px; 18 px red strip below). `SWEET FB: console on shadow frame` (patch 0097) never printed, so the console still draws into the uncached boot framebuffer. Hypothesis: first console scroll on the device-mapped framebuffer hangs (topaz's 75-row screen never scrolls during boot) |
| 5 | 2026-11-07 | as #3 + `sweetchg=0`, console height faked to 800 px (25 rows), not committed | Console scrolled fine many times before AppleCLCD; froze right after `MDP VIG0 … direct scanout ready`. With the patched source (CI buildtree, `research/bt`): AppleCLCD::start never reaches `console double buffered` nor `vsync … the panel`. Between them: 3 physically contiguous 4.75 MB allocations below 4 GiB + 1 more, memcpy from the boot FB, `sweet_console_retarget` (takes the putc lock), flipFrom (plain copy + MDP register writes, no waits). Other thread keeps printing until it needs a scroll, then blocks too. Suspect: contiguous allocation blocking with only 1.2 GiB (default mkadt range 0xb0000000+0x4d000000) given to XNU |
| 6 | 2026-11-07 | shim only + `/memory` bank print (f684b8f) | DDR (MiB): 0x400+0x3DD, 0xC00+0x800, 0x800+0x400 → 0x40000000+989 MiB, 0x80000000+1 GiB, 0xC0000000+2 GiB (4 GB phone). 0x80000000–0x140000000 is one 3 GiB range; no fixed reserved-memory above 0x63900000 in rain.dts |
| 7 | 2026-11-07 | as #4 without `io=`, ADT `MIDSIZE=0xc0000000 mkadt.py --midmem` (dram 0x80000000 + 3 GiB) | Memory took effect (3883 buffer headers vs 1528), same freeze: one more line, wrapped to the top row, then nothing. Not a memory shortage |
| 8 | 2026-11-07 | kernel with patch 0960 (step1–7 IOLogs in AppleCLCD::start, `sweetfb_noshadow=1` skip), CI 42416957974, 3 GiB ADT | step1 (fsz 4752000), step2 (flip buffers 0x839b4000 / 0x83e4…), step3 (fade buffer) on the bottom rows; first photo also shows `step4 shadow 0xfffffe4ce4a08000, copying boot frame` wrapped onto the top row (user reads step3 as last; second photo crops the top). Hang is the fCons contiguous allocation or the memcpy from the boot FB surface (`fPixels`: sweet_surface_create_physical(0x5c000000), write-combined map). No step5 |
| 9 | 2026-11-07 | same kernel, `sweetfb_noshadow=1` (image `build-rain/shim-xnu-rain-6-noshadow.img`) | **MILESTONE 1 DONE.** Past AppleCLCD; reaches root mount: `BSD root: ufsroot0, major 1, minor 0` (UFS driver reads userdata on rain), `hfs_ValidateHFSPlusVolumeHeader: unknown Volume Signature : 41dd` (Android data, as expected), `cannot mount root, errno = 19`, `mount(N) failed`, retries every ~5 s (mount(5)…mount(8) seen), no panic. `SWEET INTF1: 317–318 frames in 5 s` → panel at ~63.5 Hz, display pipeline alive. Read-only: nothing written |
| 10 | 2026-11-07 | userdata flashed with iOS 16.7.16 root (`fastboot -S 256M flash userdata ios16-root.img`, 47/47 chunks, 318 s; image SHA-256 c1cf335f…47e6). Boot `shim-xnu-rain-ios1.img`: kernel 0960, 3 GiB ADT with D22AP /product, `cpus=1 rd=ufsroot0 unentitled_ios_sim_launch=1 ignition_level=1 wdt_test=no_user_checkin ufsrw=1 rootrw=1 launchd_unsecure_cache=1 wdt=-1 sweettouch=0 sweetchg=0 sweetfb_noshadow=1` | **Apple logo on the 10C screen** (white logo centred, console text gone). Root mounted from userdata and iOS userland started far enough to switch to the boot logo. Faint ghost shapes on the panel. Waiting to see if it gets past the logo |
| 10b | 2026-11-07 | same boot #10, left running (the `-v` image was built but never booted) | **MILESTONE 2: iOS 16 lock screen on the Redmi 10C**, after well over 10 minutes on the Apple logo (first-boot setup on one core). Lock-screen clock ("4:16") on the blue default wallpaper, drawn by iOS through AppleCLCD even with `sweetfb_noshadow=1`. Picture is the centre 720×1650 window of the 1125×2436 iPhone X canvas (date line and status bar cropped above, clock cut by the notch) — canvas offsets still assume a 1080 px panel. Buttons: user reports iOS "notices" key presses but nothing reacts yet. Touch off (`sweettouch=0`, no Novatek driver) |
| 12 | 2026-11-08 | kernel 0961 (CI 42423414706), `+ sweetfb_fit=1` | **Fit works**: whole lock screen (status bar, date, clock, camera button, home bar) scaled to 720×1559 with 45 px bars |
| 13 | 2026-11-08 | shim panel probe (3f23475) | `PANEL c3q_35_02_0a_fhdp_video` = "nt36525b video mode dsi boe panel": **Novatek NT36525B TDDI touch**, SPI on QUP0 SE0 `spi@4a80000`, reset GPIO 86, IRQ GPIO 80 |
| 14 | 2026-11-08 | kernel 0962 (CI 42426923800), `raintouch=1 sweettouchdelay=2 -v` + fit boot args | Panic `RAIN TOUCH A: stage 'nvt reset' err=-4 xfers=0`: gcc vote 0x5fe0, S0 RCG cfg 0x1, cbcr 0x80004220 (off at first read; wait for on passed); **se0 fw=0x102 (protocol 1 = SPI, loaded by ABL)**, status 0, hwtx 0x20102964 / hwrx 0x20204800 (32-bit FIFO, 16/32 words); gpio0-3 0x3 → 0x84 (qup0, 6 mA, no pull). **First SPI command (3-byte TX_ONLY page select) never reported M_CMD_DONE within ~20 ms.** Probe ran after SpringBoard started (touch init is late), console still visible with `-v` |
| 15 | 2026-11-08 | kernel 0963 (CI 42427721183), same args | `RAIN TOUCH A2: 'nvt reset' err=-4 xf=0 cbcr=0x4220 \| FAIL op=1 n=3 irq=0 st=0x41 txfs=0 rxfs=0 ios=0x5 sirq=0 \| CFG mclk=0x101 sel=0 word=0x4 cpha=0 cpol=0 demux=0 trans=0 cgc=0x7f dma=0 pack=0x7f8fe`. Command accepted (GENI_STATUS M_CMD_ACTIVE), TX FIFO drained, **no M IRQ bit ever** (no done, no error); every SPI config register reads back as written. Suspect: SE0 serial clock not really running (wrong gate register watched, or RCG root off) |
| 16 | 2026-11-08 | kernel 0964 (CI 42428335983), same args | `RAIN TOUCH A3: 'nvt reset' err=-2 retry=-2 xf=0 \| CLK cmd=0 cmd2=0x2 cfg=0x1 b144=0x4220 b138=0 vote=0x5fe0 \| SE2 cmd=0 cfg=0x1 \| FAIL op=1 n=3 irq=0 st=0x41 txfs=0 ios=0x5`. S0 RCG root ON, same config as working SE2, branch 0x1f144 running: **not a clock problem**. First command still hangs at 200 ms; M cancel does not free the engine (next command -2 busy). Next suspect: GENI_IF_DISABLE_RO (0x64) FIFO_IF_DISABLE set on SE0 → FIFO writes ignored, SE0 usable only through GPI DMA (DT gives it `dmas`). |
| 17 | 2026-11-08 | kernel 0965 (CI 42429044274), same args | `RAIN TOUCH A4: 'se0 fw' err=-15 \| IF ifdis=0x1 fw=0x102 fws=0x102 force=0 st=0`. **Confirmed: SE0 has FIFO_IF_DISABLE set — GPI DMA only.** Probe stopped before sending anything (engine idle). Touch needs a GPI DMA path (transfer/event rings, channel alloc/start for SE0 TX/RX, CONFIG0 + GO + DMA TREs, doorbell, completion event) like Linux spi-geni-qcom's GENI_GPI_DMA mode; no topaz/HackiOS code for GPI exists. |
| 18 | 2026-11-08 | kernel 0966 (CI 42430216869), same args | **Phone reset with no panic and came up in TWRP.** Something below XNU (hyp/TZ) reset the SoC during the GPI bring-up or the first GPI transfer; prime suspect: GPI DMA through SMMU stream 0xf6 not mapped for us. TWRP USB still not enumerating, so the sweetlog ring could not be read. Next: per-step console breadcrumbs with pauses (0967) |
| 19 | 2026-11-08 | kernel 0967 (CI 42430986430), same args | Last breadcrumb `RAIN B: 2 se0 gpi mode`, then reset (no panic; user also saw an unrelated `sig 9 driverkitd` crash line). Step 1 (GPI map, contiguous alloc, **reads** of GPII 0 ch/ev contexts) passed. Reset is inside step 2: SE0 GPI-mode writes (0xe1c=0, M_IRQ_EN=0, DMA_MODE_EN=1, GSI_EVENT_EN\|=0xf) or the first GPI register **write** (GPII 0 INTSET=1). Next: one breadcrumb per write (0968) |
| 20 | 2026-11-08 | kernel 0968 (CI 42432630938), same args + `raintouchstop=3` | Apple logo, then panel **fully off**, no reboot within 3 min, no panic visible; user hard-reset. Reading: iOS kept running and turned the display off (a halted panic could not do that) → the touch thread most likely hung inside steps 1–3, but a panic drawn into the boot framebuffer after iOS took over the scanout would also be invisible. Also: B2's "last visible line" was unreliable (iOS frames cover the console once SpringBoard draws). Next (0969): end each probe by rebooting into fastboot (IMEM restart reason 0x77665500 + PSCI SYSTEM_RESET), so the outcome is readable without the screen: fastboot = reached stop point, other reboot = crash, no reboot = hang |
| 21 | 2026-11-08 | kernel 0969 (CI 42433766292), `raintouchstop=3 raintouchfb=1` | Landed in **TWRP** (watcher's "fastboot after 77 s" was the user's manual restart) |
| 22 | 2026-11-08 | same kernel, `raintouchstop=1 raintouchfb=1` (control: step 1 known safe) | Landed in **TWRP** untouched → the IMEM "bootloader" restart reason is **not** honoured when set from inside XNU (shim-only probes did return to fastboot), and any reset lands in TWRP. Consistent reading of #19–#21: **steps 1–3 safe** (GPI map + alloc + reads, SE0 IRQ routing off, SE0 DMA mode); the unstopped run crashed in steps 4–12. Signal from now on: panic ending (no `raintouchfb`) → stop point reached = phone stays on, no reboot; crash = reboot into TWRP. Bisect next: `raintouchstop=7` |
| 23 | 2026-11-08 | same kernel, `raintouchstop=7` (panic ending) | Stayed on, no reboot (panel off) → **steps 1–7 safe** (+ SE0 GSI events, GPII 0 INTSET, event ring alloc + context + doorbell). Crash is in 8–12 (channel alloc 8/9, start 10/11, first DMA doorbell 12). Next: `raintouchstop=10` |
| 24 | 2026-11-08 | same kernel, `raintouchstop=10` | Stayed on, no reboot → **steps 1–10 safe** (ch0/ch1 alloc + context, ch0 start). Crash in 11 (ch1 start) or 12 (first DMA doorbell). Next: `raintouchstop=11` |
| 25 | 2026-11-08 | same kernel, `raintouchstop=11` | Stayed on, no reboot → **GPI bring-up complete and safe (steps 1–11)**: SE0 in GPI mode, event ring, ch0/ch1 allocated and started. **The SoC reset comes from step 12, the first DMA doorbell** (GPI fetching our TREs from RAM). Matches the DT: GPI behind apps SMMU, `iommus = <&apps_smmu 0xf6 0>`, Android maps it in `qcom,iommu-dma-addr-pool = <0x100000 0x100000>`. Under XNU nothing programs the SMMU for SID 0xf6 → fault → reset. Next: SMMU stream setup (bypass or a mapping) for SID 0xf6 |
| 26 | 2026-11-08 | kernel 0970 (CI 42435412954), no stop, `sweettouchdelay=0 raintouchpause=0` | **Rebooted into TWRP.** Either the SMMU identity-bank writes for SID 0xf6 (step 12) reset the SoC, or the first doorbell (step 13) still faults with the bank in place. Next: same kernel, `raintouchstop=12` with pause 0 (panic visible before iOS draws, shows `smmu=`) |
| 27 | 2026-11-08 | same kernel, `raintouchstop=12 raintouchpause=0 sweettouchdelay=0` | **Panic visible.** All steps 1–12 printed; `TopazModem: smmu: sCR0 002e0406 ID0 4c017e32 ID1 50000030: 50 SMRs, 48 CBs, page 1000 x64`; `GPI0 identity (sid f6 mask 0) CB4 SMR5: SMR 800000f6 S2CR 00000004 SCTLR 000000e0 -> OK`; `smmu=1`; ev 0x10100000 (allocated), go0 0x1020000a / go1 0x10200102 (both channels started, SPI, out/in); ring pa 0x848d4000. So SMMU programming is safe, yet #26 still reset at the first doorbell with this bank in place. sCR0 has USFCFG=1 (unmatched streams fault) and GFRE/GFIE set: suspect a GPI access with another SID → global fault → reset. Next (0971): clear sCR0 GFRE/GFIE before the doorbell and capture sGFSR/sGFSYNR*/sGFAR and the CB FSR/FAR |
| 28 | 2026-11-08 | kernel 0971 (CI 42436207478), no stop, pause 0, delay 0 | **No reset — first GPI DMA ran.** `cr0 0x2e0406->0x2e0400` (GFRE/GFIE off accepted), `gfsr=0` (no global fault, no foreign SID), **ch0 rp0 = wp0 = 0x848d4030** (GSI fetched all 3 TREs), **evrp 0x848d4810** (one event written). `err=-32` was a false positive in my check: `cbfsr=0x400` is only FSR.FORMAT (bits 10:9 = 0b10, AArch64), not a fault; cbfar/cbfsynr0 stale. The probe broke out before reading the event (`ev n=0`). Fix (0972): fault masks CB FSR 0xc00001fe, sGFSR 0x800001ff. Open: #26 (GFIE on) reset — whether keeping GFRE/GFIE off is required stays to be seen |
| 29 | 2026-11-08 | kernel 0972 (CI 42436819713), no stop, pause 0, delay 0 | **Five GPI SPI writes completed, no faults, no reset**: `'done' err=-31 xf=5`, 5 transfer-complete events (`w3=0x220003`, code 2 EOT, len 3), SMMU clean (`gfsr=0 cbfsr=0`). TX ring rp 0x110 / wp 0x120: the engine stopped at the DMA TRE of the first **full-duplex read**. Linux gpi.c: duplex GO = CHAIN\|LINK (mine: CHAIN only); only the TX DMA TRE gets IEOT. Fix (0973): LINK on duplex GO, no IEOT on the RX DMA TRE, duplex done = TX event + RX ring RP reaching WP |
| 30 | 2026-11-08 | kernel 0973 (CI 42486361671) | `'done' err=0 xf=8`, 10 events, no faults: duplex now completes, but `id 00 …` |
| 31 | 2026-11-08 | kernel 0974 (CI 42487161862, + Novatek eng reset 0x5a→0x7fff80) | `xf=10`, 12 events, `id` and `old` all 00 |
| 32 | 2026-11-08 | kernel 0975 (CI 42487862032, loopback + 0xa5 fill) | `xf=11`, **14 events**, `id`, `old` and **`lb` all a5**, pins 0x84 ×4. RX buffer untouched when copied. 14 events = 8 TX-only ×1 + 3 duplex ×2 → **the RX channel posts its own transfer-complete event (chid 1)**; my wait ended on the TX event + RX ring RP (which moves when the TRE is fetched, before data lands), so the copy ran early. Fix (0976): duplex done = TX event (chid 0) **and** RX event (chid 1) |
| 33 | 2026-11-08 | kernel 0976 (CI 42488745988, wait for RX event chid 1) | `err=0 xf=11 n=14`, RX event `rx=0x1220003` (XFER_COMPLETE, chid 1, status 3), `imm=0`; `id`/`old`/`lb` still all a5. RX completes but the buffer is unchanged, so 0977 reads it through an uncached `ml_io_map` alias (cache vs. DMA never writing) and reports the RX event TRE pointer and length/code |
| 34 | 2026-11-08 | kernel 0977 (CI 42489841903, uncached RX alias) | `uc=1`; **uncached and cached views both a5**. RX event: TRE ptr 0x84ad4420 (RX ring entry 2), w2 0x2000008 = length 8, code 2 (EOT). GPI event-ring writes land in the same block, RX data does not → suspect the QUP0 wrapper stream (SID 0xe3) writes RX data under a loader-left SMMU mapping. 0978: record SMR for 0xe3, identity bank for it, scan all CBs for faults |
| 35 | 2026-11-08 | kernel 0978 (CI 42490772811, identity bank for QUP0 SID 0xe3) | **RX works.** `lb 11 22 33 44 55 66 77 88` (loopback echoes TX), **`id 0b 00 00 25 65 03` = NT36525B trim ID** (Linux trim table {0x0B,0xFF,0xFF,0x25,0x65,0x03}, mask 1,0,0,1,1,1). SID 0xe3 had no SMR (5 valid SMRs, slot 255) and no fault was recorded: its writes were silently dropped. Cached view `ff ff 0b 00` = the last read (2 dummy bytes, then 0b 00), so cache maintenance was fine all along |
| 36 | 2026-11-08 | kernel 0979 (CI 42492125916) + payload `--blob TouchFW=novatek_ts_fw.bin` | C10: rings wrap, events via uncached alias, TX chunks 4 KiB; firmware download (hw-crc flow, 19 partitions, 0x13f02 bytes, host-tested against the blob), fw info, 30 s point-buffer poll |
| 37 | 2026-11-08 | C10 boot 2 (16:04:06) | First Apple logo, then black and never back: **no panic, no reboot** (boot 1 reached the logo too, outcome not seen). Unknown where it stopped: download hang, poll loop, or the panic not drawn. Next: raintouchfb=1 or breadcrumbs per C10 stage, shorter poll |
| 38 | 2026-11-11 | kernel 0980 (C11) | Reading of #37: a failed download would panic within seconds on the text console (as C9 did); logo first, black later = the 30 s poll ended and the panic fired after iOS owned the display. So the download probably worked. C11 keeps running after the download and feeds touches to `sweet_hid_touch` (x·3/2, (y−45)·2400/1559); panics only on bring-up failure or `raintouchpanic=1`. Also fixes a C10 off-by-one in the point-buffer offset |
| 39 | 2026-11-11 | C11 boot (17:15:01, CI 43053502074) | Reaches the lock screen, no early panic (so bring-up reported no error); **swipe does nothing**. Next: same kernel with `raintouchpanic=1` to read the firmware state |
| 40 | 2026-11-11 | same kernel, `raintouchpanic=1` (17:23:15) | **Firmware is up**: `parts=19 wrote=0x13f02 err=0 rst a0 06`, `INFO 0d f2 x18 y32 max 720 1650` (fw 0x0d, 18×32 sensor grid), xf=95, no SMMU faults. Open: does the point buffer show fingers, or does iOS ignore the HID events. 0981: `raintouchpanic=2` panics at the first finger with panel + HID coordinates |
| 41 | 2026-11-11 | kernel 0981 (CI 43058211406), `raintouchpanic=2` (17:37:01) | **The driver sees fingers.** `TOUCH polls=17 downs=2 panel 560,1065 … raw 0a 23 42 09 01 01` (id 1, status 2 = move, x 0x230, y 0x429), xf=129, no faults. So C11's "no reaction" is on the HID / iOS side |
| 42 | 2026-11-11 | same kernel, run mode + `sweetfb_console=1 sweetlog=HID,RAIN` (17:42:03) | `sweetfb_console` has no effect on rain (iOS is shown, no text). Lock screen is **live**: clock runs, "swipe up to open" animates, **volume and lock keys work** (HID path to backboardd is fine). Touch still does nothing |
| 43 | 2026-11-11 | kernel 0982 (CI 43061792849), `raintouchpanic=3` (17:55:14) | **Clean single-finger tracking.** `T3 frames=300 empty=137 maxfingers=1 ids=0x2 id1 333,1013 -> 442,887 hid down=117 up=3`; first frame has one record (`0a 14 3f d5 01 01`). No ghost contact: the two contacts in #41 were real. Console showed `SWEET HID: touch` lines. So the driver hands clean events to SweetHIDTouch; why iOS does not react on the lock screen is still open |
| 44 | 2026-11-11 | kernel 0983 (CI 43063511499), run mode (18:04:42) | **TOUCH WORKS in iOS.** Swipe up opens the lock screen. Cause of the dead lock screen confirmed by the fix: the TDDI chip loses its RAM firmware when iOS takes the panel; the 1 s liveness check + reload (0983) brings it back |
| 45 | 2026-11-11 | same kernel, `cpus=4 -noprogress sweetfb_noconsole=1 sweetfb_hz=30`, no `-v` (image `shim-xnu-rain-fast4.img`, 18:16:16) | **Four cores work**, noticeably faster, touch works. **Locking the screen breaks touch** (not recovered by the 0983 liveness check). No sound (audio not started) |
| 46 | 2026-11-11 | kernel 0984 (CI 43067229606), fast settings (18:25:40) | **Touch survives lock/unlock**, repeatedly. `AppleCLCD::setPanelOn` → `rain_touch_panel()`: no polling while the panel sleeps, firmware download on wake. Touch is done |
| 47 | 2026-11-11 | GPU user space | Built on a hosted Mac runner (workflow `userland`, runs 43068803035 / 43069521086): Mesa 25.0.7 libOSMesa (freedreno), `libtopaz-gl`, `libtopaz-inject`, backboardd wrapper, RedwoodAudio HAL plug-in. `mkeagl.py` + `eagl_slots.txt` taken from HakiOS (upstream kept its build private). Kernel has RedwoodGPU; boot args for the `--midmem` ADT: `gpu=1 gpu_midmem=1`. Install: `sudo bash build-rain/install-gpu-root.sh`, then reflash userdata. Images: `shim-xnu-rain-touchD1.img` (no GPU), `shim-xnu-rain-gpu1.img` |
| 48 | 2026-11-11 | userdata reflashed | Root image with `/topaz/lib/*`, backboardd wrapper and RedwoodAudio.driver (install script OK, fsck clean). `fastboot -S 256M flash userdata`, 47/47 chunks, 313 s |
| 49 | 2026-11-11 | `shim-xnu-rain-touchD1.img` on the new root (18:43:48) | **launchd panic**: `unexpected exec of non-platform binary: /usr/libexec/backboardd`. The wrapper was unsigned (Xcode does not sign iOS device binaries); 0035 makes only *signed* root binaries platform binaries. Fix: ad-hoc `codesign` in `userland/gpu/build.sh`. Also found: the kernel GPU driver reads `/usr/share/firmware/topaz/{a610_zap.mdt,a610_zap.b02,a630_sqe.fw}`; all three are in the fog vendor image, now installed by the script |
| 50 | 2026-11-11 | signed wrapper, root reflashed (18:59:52 non-GPU; 19:15:01 `-v` debug image) | Past the launchd panic. Second (iOS-drawn) Apple logo, then nothing for 10+ min; lock key does nothing (but lock is SpringBoard's, so that proves little before SpringBoard is up). `-v` shows nothing once iOS owns the panel. The loader waits 5 s for RedwoodGPU and returns without `gpu=1`, so it should be inert. Open: slow first-boot setup vs. backboardd crash loop |
| 51 | 2026-11-11 | same boot, left alone | **Reached the lock screen**: first-boot setup on the new root just took longer than 10 min; the signed wrapper + inert loader are fine. Next: `shim-xnu-rain-gpu1.img` (`gpu=1 gpu_midmem=1`) |
| 52 | 2026-11-11 | `shim-xnu-rain-gpu1.img` (`gpu=1 gpu_midmem=1`, 19:32:34) | **Panic**: `IOMemoryDescriptor physical with managed page 0x90000000:0x4000000`, then `pmap_enter_pv: unexpected PV head`. topaz's GPU pool (1 GB at 0x90000000) sits in RAM our 3 GiB ADT gave the kernel. 0985: pool 0x90000000–0xC0000000 (768 MB); new ADT `build-rain/rain-ios-2g.adt` (`MIDBASE=0xc0000000 MIDSIZE=0x80000000 mkadt.py --midmem`): kernel gets the 0xC0000000 bank, 2 GiB |
| 53 | 2026-11-11 | kernel 0985 (CI 43079281048), 2 GiB ADT, no GPU (`shim-xnu-rain-2g-plain.img`, 19:42:54) | Lock screen, touch works: the kernel runs fine in the 0xC0000000 bank alone |
| 54 | 2026-11-11 | kernel 0985, 2 GiB ADT, `gpu=1 gpu_midmem=1` (19:44:49) | **GPU starts**: backboardd matches IOAcceleratorES and RedwoodGPU, `RedwoodGPU: client backboardd (open 1)`, open type 0 → 0. Then panic `phystokv_range: illegal PA: 0xebe0000; phys base 0xc0000000, size 0x80000000`, no backtrace. 0986: print the callers in that panic; zap PIL region is 0x56615000 on rain (dtb pil_gpu_mem; topaz 0x55B15000) |
| 55 | 2026-11-11 | kernel 0986, 2 GiB ADT, `gpu=1 gpu_midmem=1` (19:55:22) | Same panic, `illegal PA: 0x10be8000`, callers: `vm_object_change_wimg_mode` → `pmap_set_cache_attributes_internal` → `flush_dcache` → `phystokv_range`. Making a kernel IOBufferMemoryDescriptor write-combined (the `gpu_midmem` path: kbuf_alloc and RedwoodGPU buffers) flushes a page outside the physmap; both bad PAs are below 0x40000000, i.e. what pages above 4 GiB look like cut to 32 bits (guess). Next: `gpu=1` without `gpu_midmem`, so GPU memory comes from the unmanaged pool (0985) |
| 56 | 2026-11-11 | kernel 0986, 2 GiB ADT, `gpu=1` only (`shim-xnu-rain-2g-gpu3.img`, 20:07:02) | **GPU WORKS**: iOS draws through Mesa/freedreno on the Adreno 610. Frame rate very low; "crashed" after about 2 minutes (details pending). Suspects for the frame rate: with `sweetfb_fit` the CPU bilinear-scales every 1125×2436 frame to 720×1559, reading it from the write-combined (uncached) GPU pool; GPU at its default 300 MHz; `sweetfb_hz=30` |
| 57 | 2026-11-11 | same boot, later | Opening an app: white app screen with status bar and clock still drawn, then no reaction to the home swipe (hung). App not identified |
| 58 | 2026-11-11 | `gpu=1 gpu_mhz=600 sweetfb_hz=60` (20:13:36) | Slightly smoother, no hangs. 0987: `sweet_fit_blit` stages each source row into a cached buffer with one memcpy (wide loads) instead of 4-byte reads from the uncached GPU pool; bit-identical output in a host test |
| 59 | 2026-11-11 | kernel 0987 (CI 43086387539), `gpu=1 gpu_mhz=600 sweetfb_hz=60` (20:31:08) | Not noticeably smoother ("relatively unresponsive"); after being left idle it "died" (details pending). Slots: current b, both successful, retry 6, boot_a/b 128 MB, no recovery partition (TWRP is in boot_b). Plan: shim-xnu-rain-2g-gpu4.img (kernel 0986, the run without hangs) into boot_a, set_active a |
| 60 | 2026-11-11 | `fastboot flash boot_a shim-xnu-rain-2g-gpu4.img` (sha256 1c0d99e2…), `set_active a`, reboot (20:35:48) | Slot a now: successful=no, retry 7. iOS never marks the slot successful, so ABL may fall back to b (TWRP) after 7 boots; `fastboot set_active a` resets it. TWRP untouched in boot_b |
| 61 | 2026-11-11 | slot a, boots alone | **Boots into iOS without the PC.** Earlier run (0987 image) had stopped reacting to buttons and touch; unlocking then hung and the phone rebooted. Still very laggy. No logs: next step is a log channel |
| 62 | 2026-11-11 | kernel 0988 (CI 43089699593), `sweetusb=2` + GPU (20:50:44) | **USB live log works**: enumerates as 1209:0001 after 36 s, CDC-ECM link `enp2s0f0u3`, ping 192.168.7.2 < 1 ms, UDP 5140 log arrives (needed: PC address 192.168.7.1/24 and a ufw rule for udp/5140 on that link; `build-rain/usblog.py` as receiver, no netcat here). UI froze again, but the kernel stayed alive (ping, `SWEET INTF1` panel counter every 5 s) and the GPU driver logged no submissions: a user-space hang, not a kernel crash. The freeze itself was not captured (firewall still closed). Next boot adds `sweetfps=1` |
| 63 | 2026-11-11 | live log, kernel 0988 + `sweetfps=1` | **15–16 frames a second; every present takes ~66 ms** (`a frame: 66636 us in present + latch`), the GPU itself is idle most of the time. Battery: `SWEET I2C1: SE1 ready`, but `static fallback, 100%`: no SM5602 at SE1 0x71 (fog kernel uses sm5602_fg, so the gauge is somewhere else). Phone ran flat under iOS with the fake 100%; fastboot key combo hard to hit with iOS in boot_a. 0989: vol+ + vol- 3 s → fastboot via PON SOFT_RB_SPARE; `raini2cscan=1` |
| 64 | 2026-11-11 | offline (phone flat, no fastboot) | 0990 prepared: AW87390 amp (stock `aw87xxx_acf.bin` profile 0) and a FAT reader for modem-partition files (topaz used fixed offsets of the Note 12 firmware). **Audio blocker found:** rain's ADSP runs the APR/Elite stack (DT `qcom,msm-audio-apr`, `q6core-audio`; vendor `libadm`, `libacdbloader`), topaz's TopazAudio speaks AudioReach/GPR. Speaker path itself matches topaz (WCD937x AUX → amp, mixer_paths `speaker`) |
| 65 | 2026-11-11 | offline, GitHub Actions down | 0991 vibration (GPIO 36) + gauge on SE1/SE2; 0992 `sweetfb_fit=2` stretch to 720×1650 (no bars, touch follows); 0993 charging state from the SMB1351 (SE2 0x55: STATUS_4, IRQ_E); 0994 VIG0 QSEED3-lite hardware scaler for GPU-pool frames (`sweetfb_hwscale=1`, off by default). All untested on the phone; series 0985–0994 applies in order on the 0984 build tree. ABL does not count down slot a retries (still 7) |
| 66 | 2026-11-11 | kernel 0994, `sweetfb_fit=2 rainbuzz=1 raini2cscan=1` (D2, 22:22) | Vibration works (boot buzz). Stretch works but looks too tall. SMB1351 charging state read (`status4 0x5`). I2C SE1: 28 (wl2866d), 3e (lcm bias), 55 (SH366101 gauge), 58 (AW87390); SE2: 55 (SMB1351), 60. UI froze after minutes: wired pages climbed to 111k of 128k, failed contiguous scans (`vm_page_find_contiguous ... found 0`), screen reserve got 0 of 10 |
| 67 | 2026-11-11 | kernel 0996, `sweetfb_fit=3` (D4, 22:35) | 0995: reserve filled at IOCoreSurfaceRoot start (10 of 10), contiguous retries latched, surfaces capped at 768 MB, wired/free/surfaces in the INTF1 line (36k wired after start). 0996: half stretch (740x1650, +3 %) and 10 columns cut each side |
| 68 | 2026-11-11 | kernel 0997, `adsp=1` (D5) | Panic `pmap_assert_free ... mapping to 0xe0000000 ... Kernel CPU mapping`: topaz's modem/DSP pool at 0xE0000000 is kernel RAM with the 2 GiB ADT. 0999 moves it to 0xBC000000 (GPU pool 0x2c000000) |
| 69 | 2026-11-11 | kernel 0999, `adsp=1` (D6, 23:15) | **ADSP boots on rain's own firmware**: PAS init/mem_setup/auth_and_reset OK (0998: carveout 0x2e00000), READY, GLINK + QRTR up, 14 services, channels `apr_audio_svc`, `fastrpcglink-apps-dsp`; no `adsp_apps` (GPR). Speaker needs an APR driver (AFE/ADM/ASM). SH366101 words at TI offsets are nonsense even byte by byte |
| 70 | 2026-11-14 | D9 flashed to boot_a (00:12) | Boots alone from boot_a; one crash/reboot on the first boot. No USB link on a normal boot: the USB driver relied on ABL's fastboot setup |
| 71 | 2026-11-14 | 1006: RTC, hwscale with fit=3 crop, USB power-up | First build hung in clock init: sweet_spmi.c had sweet's SPMI addresses (rain: 0x01c40000/0x03e00000/0x01c0a000, as sweet_keys.c). Fixed: RTC raw + `rtc_off` (true UTC offset 1794075633), IORTC published (no 30 s wait, USB link 3 s after boot), **36-49 fps** with `sweetfb_hwscale=1` (was 16) |
| 72 | 2026-11-14 | 1007 + `sweetusb=3` (E4) | 1006's power-up panicked in `topaz_apcs_kick` (APCS doorbell unmapped without adsp=1); 1007 maps it on first use. **USB power-up works**: RPM L12/L15 on, GDSC, RCGs, BCR resets, femto PHY, link up. Not yet tried on a cold boot from boot_a |
| 73 | 2026-11-14 | 1008, `adsp=1 adsp_tone=5` (E6) | 1003's APR path panicked mapping LPASS (0x360000): arm io_submap is only 8 MB; 1008 makes it 64 MB. Then **tone heard**: APR READY, AFE clocks, SoundWire codec, ASM stream, AW87390 on. 1009: tone replaced by a chime (F major + harmonics, `adsp_vol=-12`) |
| 74 | 2026-11-14 | root tweaks, userdata reflashed 4x | Removing bluetoothd (About hangs on its crash loop) was reverted; the "logo hang" was the ~15 min first boot after each reflash. Timezone tweak (Europe/Berlin) still not applied |
| 75 | 2026-11-14 | 1010 + VirtualAudio back on (E11, 03:32) | 1010 puts the plug-in's `say()` lines in the kernel log ("RedwoodAudio:"): mediaserverd opened the device but never played, because the root tweaks had disabled VirtualAudio.plugin (the router the plug-in is made for). Re-enabled when RedwoodAudio is installed: VirtualAudio sets the volume and plays. **iOS sound works** (confirmed by ear). Open: AW87390 reads id 0 on later plays, one mediaserverd restart, About hang, timezone, freeze after a while unplugged |

**Touch facts (Xiaomi driver `drivers/input/touchscreen/nt36525b_spi` in github.com/r0ddty/kernel_xiaomi_fog, copy in `research/nt36525b/`, GPL, not committed):** BOE vendor → firmware `novatek_ts_fw.bin` loaded by the host on **every boot** (`BOOT_UPDATE_FIRMWARE 1`); SPI mode 0, 8-bit; register address high bit marks write (`SPI_WRITE_MASK(a) a|0x80`). Firmware file has to come from the stock vendor partition.

**Touch firmware found:** stock vendor (fog Global V14.0.9.0, OTA SHA-256 verified) `/vendor/firmware/novatek_ts_fw.bin`, 118,784 bytes, SHA-256 `234f437f…4b86`, in `research/fw-fog/` (proprietary, not committed). Same folder: `novatek_ts_hlt_fw.bin` (Helitai/nt36528) and `focaltech_ts_fw_xinli.bin` (Xinli/ft8006s) for the other two panels.
**Topaz touch structure (CI buildtree, `research/bt/xnu/bsd/dev/sweet_touch.c`):** GENI SE register helpers, TLMM pin setup (`touch_gpio`), clocks (`touch_clocks`), SE init, a reader thread, events to iOS via `sweet_hid_touch(finger, down, x, y)` (SweetHID.cpp). Plan: a rain Novatek path with the same shape on QUP0 SE0 in SPI mode.
**Touch stages:** A) SE0 SPI bring-up + chip/trim ID read (no firmware); B) firmware upload + checksum; C) event read → `sweet_hid_touch`, panel→logical through the fit transform (x·25/16, (y−45)·25/16).
**Audio facts:** codec WCD937x + Bolero, same as topaz; speaker amp is Awinic AW87xxx (topaz: SIA8159) → speaker needs a new amp driver; headphone path may work with `adsp=1`.
**Wi-Fi:** topaz `modem=1 wifi=1` (modem PAS boot from `modem_a` via TrustZone, WLFW); untested on rain.
**Wi-Fi + Bluetooth plan (2026-11-12, research only, nothing run on the phone):** [docs/CONNECTIVITY-rain.md](docs/CONNECTIVITY-rain.md). Chip is a WCN3950 (expected, from topaz's WLFW ids). Wi-Fi: existing TopazModem, next step `modem=1 modem_watch=1` then `wifi=1` over the USB log; likely rain differences are the modem/MSA region addresses and the WCN rails. Bluetooth: no driver; HCI UART on QUP0 SE3 (0x4A8C000, TLMM 8-11), staged `bt=1..6` bring-up, then iOS through a `com.apple.uart.bluetooth` kernel control (as Scion did on a Galaxy S9); open problem: bluetoothd sends Broadcom vendor commands to a Qualcomm chip. First do the PC-side checks in section 1 of that file (rain.dts nodes, `cmbtfw*/cmnv*` in the fog vendor image).
**Audio, brightness, sensors (2026-11-12, patches 1003-1005, written without the phone, untested):; kernel builds: CI 43175050744, commit 2601176):**
- **Audio (1003):** `TopazAudio` now also speaks APR/Elite on `apr_audio_svc`: core state query, AFE core hw votes (blocks 3, 4) and TX core / NPL clocks 0x30C/0x30D (what PRM did), AFE port `RX_CODEC_DMA_RX_1` (0xB032), ADM COPP (topology 0x10312), ASM session 1 PCM 48 kHz stereo, 20 ms buffers (`ASM_DATA_CMD_WRITE_V2`), two outstanding. Opcodes and structs from Linux `q6afe.c`/`q6adm.c`/`q6asm.c`. Codec/SoundWire/AW87390 code unchanged. Test: `adsp=1 adsp_tone=5` (1 kHz for 5 s, no iOS needed), log over USB; then play a sound in iOS. Expected lines: `APR core state = 1 READY`, `AFE core hw vote`, `AFE clocks: OK`, `codec ready`, `ASM buffers ... mapped`, `APR stream running (COPP n)`. Guesses to check if it fails: the buffer address high word (`apr_msw=`, default 1 = SMMU stream bits as in the GPR path), the DMA port (RX_1 follows topaz's RX macro setup; stock rain mixer paths may use RX_0), whether both core votes are accepted. The stand-in `/dev/redwood-audio` (1000) now exists only without `adsp=1`.
- **Brightness (1004):** the DCS 0x51 path and `AppleARMBacklight` are topaz's (0104-0110); the slider needs `sweetbl=1` (with `gpu=1`: CoreBrightness's dimming filter was too slow on the CPU renderer). New: `rainbl_max` (default 0x7ff), `rainbl_min`, `rainbl_level=N` (send once at start). Unknown: rain's panel range. Test: boot with `rainbl_level=0x7ff`, then `rainbl_level=0xfff`; if 0xfff is clearly brighter the panel is 12-bit and `rainbl_max=0xfff` is right; if 0xfff looks like 0x7ff or goes dark keep the default. Or read `qcom,mdss-dsi-bl-max-level` of the three panels in rain.dts. Observation supporting the 2-byte format: wake after lock sent 0x0133 and the screen stayed readable (boot 46).
- **Gyro / accelerometer (1005 + [docs/SENSORS-rain.md](docs/SENSORS-rain.md)):** most likely no gyro chip in this phone; the accelerometer is behind the ADSP sensor hub (FastRPC file server + QMI service 400). 1005 only logs when service 400 appears. Not started: FastRPC listener, QMI sensor client, HID accelerometer service.

Flash notes: ABL does not report `max-download-size` and rejects a 3.4 GB chunk → `-S 256M`; re-sparsing the img2simg file failed ("Error reading sparse file") → flash the raw .img; ABL's fastboot stops answering after aborted or long transfers → Vol-+Power restart before the next command. A flaky cable caused repeated USB re-enumeration (device number climbing).

**Open issue:** with shadow/flip buffers enabled, AppleCLCD::start hangs at the fCons allocation or the memcpy from the boot FB surface (step 3/4 of patch 0960). `sweetfb_noshadow=1` is a workaround; iOS frames will need the flip buffers later.

## USB live log (patch 0988)

Boot an image with `sweetusb=2` (`build-rain/shim-xnu-rain-usb2.img`). The phone appears as USB device
`1209:0001` with a CDC-ECM network link (MAC `02:00:5e:77:ee:01`) and sends its kernel console to
192.168.7.1:5140 over UDP. PC side, once:

- NetworkManager profile `ios-rain-usb` (matches that MAC, 192.168.7.1/24, no default route)
- ufw: `sudo ufw allow in on enp2s0f0u3 to any port 5140 proto udp`

Then `build-rain/usblog.py build-rain/logs/NAME.txt` collects the log (`ping 192.168.7.2` checks the link).

## Milestone 2 (next): iOS root in userdata

**Source:** Apple CDN, `iPhone10,3,iPhone10,6_16.7.16_20H392_Restore.ipsw`, 5.75 GiB, still signed, SHA-256 starts `ece1194f7e233e91` (ipsw.me API):
`https://updates.cdn-apple.com/2025FallFCS/fullrestores/122-77006/1158E502-D76D-4226-AA06-ED5E30CD1111/iPhone10,3,iPhone10,6_16.7.16_20H392_Restore.ipsw`
Disk images inside (uncompressed sizes, read from the zip directory only): 087-86698-044.dmg 4.4 GiB (has .mtree/.root_hash: likely the OS root), 087-86593-047.dmg 2.6 GiB (likely SystemOS cryptex with the dyld cache), 087-86622-047 / 087-86719-047 ~100 MiB, 087-86715-047 10 MiB. Which is OS/SystemOS/AppOS must be confirmed from BuildManifest.plist (D22AP, Erase identity). Members are deflated in the zip, so downloading the whole IPSW (and checking its SHA-256) is simpler than partial fetches.

**Missing tools on this PC:** `apfs-fuse`, `hfsprogs` (mkfs.hfsplus / fsck.hfsplus), `lzfse` (for DeviceTree.d22ap.im4p → `research/ipsw-x/d22ap.adt`; mkadt copies `/product` from it, which MobileGestalt needs). All three are AUR packages here (`yay` is installed); installing needs sudo and is the user's call. Present: rsync, img2simg, fastboot. Disk: 357 GB free on /home.

**Steps:**
1. User installs `hfsprogs apfs-fuse-git lzfse` (AUR; PKGBUILDs not reviewed by me).
2. Download the IPSW (5.75 GiB) and verify SHA-256 (needs user's go-ahead; Apple's licence covers Apple hardware only).
3. Read BuildManifest → OS / SystemOS / AppOS dmg names; extract DeviceTree.d22ap → `research/ipsw-x/d22ap.adt`.
4. Review `tools/sweet-root-tweaks.py` fully, then user runs (sudo): `mkiosroot.sh OS SystemOS AppOS ios16-root.img 16G`, mount, `sweet-root-tweaks.py`, unmount, `img2simg`.
5. ADT again (midmem 3 GiB, now with /product); payload with topaz's iOS boot args incl. `ufsrw=1 rootrw=1` (first boot that can write) and `sweetfb_noshadow=1`.
6. In fastboot: check `partition-size:userdata` ≥ 16 GiB, then **`fastboot flash userdata ios16-root.simg` (destructive: erases the Android data; explicit OK right before)**.
7. `fastboot boot` → expect Apple logo, first boot ~4 min.

**Risks:** with `sweetfb_noshadow=1` the flip buffers do not exist, and iOS frames may not reach the panel (AppleCLCD presents through them); the step 3/4 hang may have to be fixed first. The iPhone X canvas (1125×2436) is still laid out for a 1080 px panel (patches 0061/0114 hard-code 1080/2400): expect a cropped or misplaced picture until that is ported. Touch stays off (Novatek SPI driver not written).

Build notes: shim builds with clang/lld (wrapper adds `-fno-jump-tables`); kernel CI moved to `macos-15` (macos-14 runners retired).
Kernel boot args for milestone 1 must NOT include `ufsrw=1`/`rootrw=1`: every UFS write path (incl. the sweetlog ring) is gated by `ufsrw`.

## Milestone 1: kernel console on the 10C screen

- Fork ios-topaz (needs user's GitHub account; kernel builds on GitHub macOS runners).
- Change only framebuffer geometry (720×1650, stride 720×4) in the shim and patches 0010/0012/0114; touch off (`sweettouch=0`).
- `fastboot boot` the shim. Success = kernel text visible, ideally reaching "waiting for root device".
- Nothing is written to the phone in this milestone.

## Milestone 2+: iOS root in userdata, then touch

- Download iPhone X iOS 16.7.16 (20H392) IPSW from Apple (user's call: Apple's licence covers Apple hardware only).
- Build HFS+ root and `fastboot flash userdata` (erases the already-inaccessible data).
- Novatek SPI touch driver.

## Not done / unverified

- No partition backups (persist, modemst1/2, fsg, fsc): TWRP USB is broken. Topaz never writes those partitions.
- The phone's bootloader reports `rain`; Xiaomi's firmware is labelled `fog`. The dtbo has a dedicated RAIN overlay, so the
  hardware description matches, but which of the three panels this unit has is unknown until it boots.
- None of ios-topaz's scripts or patches have been run or fully read yet.

## 2026-11-27/28: patches 1032–1040 (lines, Safari, video)

Boot images are built with the session's `mk.sh` and `build-rain/rain-ios-2g5.adt`; the
boot-args line is limited to 608 characters (about 455 are taken before ours).

| Patch | What | Result on the phone |
| --- | --- | --- |
| 1032 | count half-drawn frames reaching the panel | diagnostics |
| 1033 | each swap waits for the MDP latch (panel really switched) | **lines gone, but slow** |
| 1034 | GPU pool down to `0x80000000`, 2.5 GiB for iOS (`rain-ios-2g5.adt`) | works |
| 1035 | wait only for surfaces still on the panel | faster; lines back ("probably never gone") |
| 1036 | GPU pool +6×64 MB from the low DDR bank (`0x64000000`), 832 MB total | works; Safari no longer fills the pool and restarts SpringBoard |
| 1037 | GPU submissions also wait for the frame just replaced (`fRetireHold`) | lines still there |
| 1038 | `applog_name` programs also get `CFLOG_FORCE_STDERR=1` | did not show NSException reasons |
| 1039 | boot arg `rain_swapwait` (0: 2 queued, 1 default: 1 queued, 2: wait like 1033) | default 1: lines still there; 2 not tested yet |
| 1040 | `DisplayPipePlaneBaseAlignment` / `DisplayPipeStrideRequirements` as dictionaries | CI 46094264523; booted as Z7, video still unverified (YouTube too slow to reach playback) |
| 1041 | boot-arg `rain_scancheck=1`: fingerprint each scaled frame when shown and again at the next present | CI 46996515651; C1: 4515 frames, **0 changed on the panel** |
| 1042 | boot-arg `rain_scalealt=N`: scaler off (CPU fit) every other N s | CI 46998138342, boot A1 |

Observed:
- **Video:** with `sweetscan=mediaserverd` the kernel printed the heap strings of the
  aborting process: `NSInvalidArgumentException -[__NSCFNumber objectForKey:]` thrown in
  `_FigGetAlignmentForIOSurfaceOutputToDisplayService` (from `vq_EnqueueFrame`). It reads
  `DisplayPipePlaneBaseAlignment["PlaneBaseAlignmentLinear"]` and
  `DisplayPipeStrideRequirements["StrideLinearHorizontal"]` (CFNumber, default 64) from the
  `getH3clcdService` node. We published a plain number since 0046. 1040 fixes it.
- **Safari blank pages:** WebKit's GPU process binds device buffers at offsets the Adreno
  cannot fetch (e.g. `path_stroke_round_join_vert_lph` at 21792). Userland commit `0fac4ba`
  (CI 46093502086, artifact staged in `userland/out-gpu`) uploads read-only buffers at
  unaligned offsets; needs `sudo bash build-rain/install-gpu-root.sh` and a userdata flash.
  A second problem is open: surfaces that wrap the process's own memory get no drawable
  (`0xe00002c7` in `userland/metal/redwooddrawable.m`), needs a fallback.
- **Lines:** every submit-time wait succeeds, yet lines show under load. Guess (unverified):
  CPU writes or buffers without a surface reach the panel unwaited. Next test: `rain_swapwait=2`.
- **Notifications:** the Allow prompt loops whatever the answer. The servers
  (`com.apple.usernotifications.*`, `aps`) run inside SpringBoard (launchd.plist); none of the
  other ports (hackios-fog-release, iosv2, willow-hackios, topaz) fixes it. Cause unknown.
- Wallpaper choice now survives reboots.

Next: boot 1040 with `rain_swapwait=2` after the userdata flash with the new GPU user space;
check YouTube, Safari and the lines in one boot.

## 2026-12-03: Z7 (1040, `rain_swapwait=2`, fresh userdata with userland `0fac4ba`)

Observed (log `build-rain/usblog-Z7.txt`, not in git):
- Lines still show, worst in heavy apps (the user says that was so in almost every boot,
  so the earlier "no lines with hwscale off" (S1) is not solid evidence).
- Very slow: median 27 fps, nearly every frame late. 60 fps only when idle.
- The kernel's own counters stayed clean: 0 swaps of a surface still on the panel,
  0 frames shown before the GPU was done. MDP top interrupt status was always `0x8000100`
  (INTF1 vsync + PP0 done), never bit 26 (INTF1 underrun).
- First boot after the flash: syncdefaultsd crashed 16x, assetsd 7x, MapKit 6x
  (`VectorKit received null texture from Metal`), several widget check-in timeouts.
- YouTube and Safari started (no crash); the user gave up before a video or a page showed.
- Wi-Fi bars still empty.

Checked and ruled out: GPU-pool surfaces mapped cached in user space. `mapCache =
kIOMapDefaultCache` takes the descriptor's mode, and `topaz_gpu_pool_md` is write-combined.

Next: boot 1041 with `rain_scancheck=1` and swapwait at its default, open heavy apps until lines show.
`RAIN CHK: frame on the panel changed` lines mean something draws into a frame that is
already shown (a timing problem). Lines on screen with 0 changed frames mean the frame
was already wrong when shown, or the scaler is drawing them.

## 2026-12-03: C1 (1041, `rain_scancheck=1`, swapwait default)

- Lines everywhere (YouTube, keyboard, notifications), yet **0 of 4515 scaled frames changed while on
  the panel** (sampled every 8th row, 16 column bands). Nothing draws into shown frames: the
  swap/latch/timing patches 1033-1039 address a cause that is not there. The lines are in the frame
  when it is shown, or come from the VIG0 scaler. 1042 (`rain_scalealt=10`) tells these apart.
- FPS fine with swapwait at its default (user). Z7's lag was `rain_swapwait=2`.
- **Video:** with 1040 the NSException is gone; mediaserverd now dies with SIGSEGV in
  `/System/Library/VideoCodecs/H264SW.videocodec` (func 0x1f0f4c894 + 128, unslid): a 3-plane copy
  (`str q0/q1/q2`) writes past its destination (far 0x30b800040, unmapped; the map below it,
  0x240000000-0x280000000, is read-only). Next: log mediaserverd's YUV surface creations
  (plane offsets/sizes) and its CVPixelBuffer destinations.
- Safari: WebContent restarted ~10 times in a minute, pages black or white (no CRASH line: cause open).

## 2026-12-03: black icons/text/keys = redwood-gl texture table; T1 (1043 + userland `eagl.c` fix)

- Photos from A1 showed black rectangles where icons, text cells and keys belong. backboardd's log said
  `redwood-gl: more textures with IOSurfaces than there is room for` 600+ times a boot: `eagl.c` had a fixed
  `struct image images[256]`. It now grows (userland CI 47000673028, installed, userdata flashed). T1: 0 refusals.
- A1 (`rain_scalealt=10`): the user did not report blinking. The scaler question is still open.
- **Video:** H264SW writes to the right buffer with the wrong upper 32 bits. Surface 936 mapped at
  0x10ce80000 (plane 0 at +64); far 0x20ce80040, inside the shared cache (r-x). Every crash in A1 has the
  low 32 bits of a surface address and high bits 2 or 3. `IOSurfaceClientGetBaseAddressOfPlane` (base at
  client+0x68 + u32 offset at client+0xdc+0x80*plane) matches our lookup layout, so the bits go wrong after it.
- **Surface memory, first boot after a flash:** Z7 and T1 both went from ~36 MB to 800+ MB of surfaces within a
  minute and sat at the 1 GB cap (`sweetsurf_mb=1024`, ~1100 free pages). Then WebKit.GPU (Safari) and SpringBoard
  creates were refused with 0xe00002bd: black pages and widgets. The second boot on the same flash (C1) stayed at
  ~300 MB. 1044 logs the top owners every 60 s and on refusal (CI 47004474867 failed to compile; fixed build CI 47005472791).

## 2026-12-03: O1 (1044, second boot on the T1 flash), poster respawn storm, hang

Observations (log `build-rain/usblog-O1.txt`, not in git):
- Surfaces stayed low on this second boot: 33–81 MB, 381 surfaces at the end. No refusals.
- `CollectionsPoster` respawn storm: patch 1013 refuses its exec (`rain_noexec`), and PosterBoard starts it
  again at once. 462 `CRASH CollectionsPoste[...] sig 9` in about 5 minutes. The kernel also logged
  "Too many corpses being created", and ReportCrash ran without stopping.
- The user reported the phone "usable", then "broke", then "fully unresponsive". The USB log stops at
  01:55:07, in the middle of the poster/ReportCrash loop. The last FPS line said 51 fps. There is no panic,
  no SpringBoard/backboardd crash and no memory pressure before it. The cause of the hang is not in the log.
  Guess (unproven): the crash/corpse storm starved the system.

Fix (commit ce041e0, not tested yet): `tools/sweet-root-tweaks.py` `posters()` moves every
`CollectionsPoster.appex` and `AegirPoster.appex` under `/Applications` and `/System/Library` to
`/rain-disabled-posters/`. With the bundles gone, PosterBoard cannot launch them. The function is idempotent
and was dry-run on a fake root. To apply it:
`sudo bash build-rain/apply-root-tweaks.sh`, then flash userdata from real fastboot (`fastboot getvar
product` must say `rain`), then boot 1044. Check: no `exec CollectionsPoster` lines, no corpse warning,
and whether the phone stays responsive. If the stale LaunchServices database still lists the extensions,
PosterBoard may log errors, but it can no longer exec them.

Video (H264SW high-bits bug): static trace, still open. Ruled out so far:
- The kernel lock/lookup result puts the full 64-bit mapping address at out+0x00 (`sweet_surface_fill_result`).
  `wrapDelta` is a page offset (<16 KB).
- `IOSurfaceClientGetBaseAddressOfPlane` = u64 at client+0x68 + u32 at client+0xdc+0x80*plane. Nothing in
  IOSurface.framework stores to client+0x68 directly.
- CoreVideo `CVPixelBufferBacking::getBaseAddressOfPlane` calls `IOSurfaceGetBaseAddressOfPlane`.
- H264SW (`0x1f0f3addc`) keeps `CVPixelBufferGetBaseAddressOfPlane` results as 64-bit values. The row decoder
  `func_1f1024fd4` reads luma/chroma pointers from its frame struct at +0x20/+0x28 and adds zero-extended
  offsets. The faulting store target was exactly mapping + 4 GB (+8 GB in C1).
Next: a kernel log of each mediaserverd lookup/lock result (id, returned base, existing or not). Compare it
with the fault address on the same boot. Also check whether a decode surface is used after its mapping is gone.

## 2026-12-03: research pass (other ports, web) and fixes 1045 + `bbdfd`

Sources checked: upstream MakrSas/ios-topaz (nothing new since `e477291`, 2026-10-22; GitHub issues are off on
both repos), DC28088/ios-sweet NOTES.md and patches, GitHub code search, web search on A610/freedreno.

- **Video, fix 1045 (kernel CI 47008517272):** ios-sweet hit the same mediaserverd crash in Nov 2026, same
  function and instruction (unslid PC 0x1f0f4c914 = 0x1f0f4c894 + 0x80, `str q0,[x10,x3]`), and changed the
  plane block of the IOSurface lock result (their 0211). Checked here against iOS 16 IOSurface.framework:
  `IOSurfaceClientGetBytesPerRowOfPlane` reads client + 0xe0 + 0x80*plane = plane block + 0x10; we wrote the
  stride at + 0x08, which no getter reads. So every 420v video frame said 0 bytes per row. All other plane
  fields match their getters (width +0x00, height +0x04, offset +0x0c, size +0x14, bytes/element +0x18,
  element w/h +0x1a/+0x1b). Not yet proven that this ends the crash (ios-sweet did not confirm either).
  ios-sweet's other video fix (0207, `DisplayPipePlaneBaseAlignment` as a dictionary) is our 1040 already.
- **Lines:** ios-sweet's tearing came from its CPU copy timing, a path our scaled frames do not take (1041:
  0 of 4515 frames changed while shown). An SM6115 (A610) drm/msm thread links rendering corruption to UBWC
  settings and `FD_MESA_DEBUG=noubwc`; Mesa issues on other Adrenos are worked around with `gmem`/`sysmem`/
  `nobin`. Our GMEM size (0x21000) and UBWC (RB_NC_MODE_CNTL 0x9 = highest bank bit 13, Mesa told 13) are
  self-consistent, so this is a guess. Tool for the test: `bbd_wrap.c` now takes boot-arg
  `bbdfd=<flags>` and sets `FD_MESA_DEBUG` for backboardd (userland CI 47008813227; needs the GPU user space
  installed and a userdata flash, which tomorrow's flash includes).
- **Notification prompt loop:** no sandbox denials (policy is permissive). SpringBoard calls AppleKeyStore
  selector 8 many times and selector 32 twice; both return 0xe00002c7 (our stub does not know them).
  Link to the loop is not shown; which `aks_*` call selector 8 is was not established.
- **Safari black/white:** O1 has one WebContent exec and no crash lines; nothing to act on from these logs.

Test plan for the next flash (one boot each, same image):
1. 1045, normal args: open a YouTube video. Look for `CRASH mediaserverd` lines.
2. Same + `bbdfd=noubwc`: lines yes/no in a heavy app (keyboard, YouTube).
3. Same + `bbdfd=sysmem`: lines yes/no.
4. Same + `rain_scalealt=10` (needs 1042 in the build: it is) or `sweetfb_hwscale=0`: lines yes/no.

## 2026-12-03: web research pass 2 (graphics, notifications, Bluetooth, other bugs)

Full write-up with sources: [docs/RESEARCH-bugs-rain.md](docs/RESEARCH-bugs-rain.md). Nothing run on the phone.

- **Lines / garbled blocks, new lead (source-checked):** Mesa 25.0.7 (our tarball) gives the A610
  `has_8bpp_ubwc = True`; ROCKNIX (SM6115, PR 3689, merged 2026-11-22) turned it off because 8bpp UBWC garbled
  GL textures and the stock blob never uses it. New boot-arg `bbdfdf=<FD_DEV_FEATURES>` in `bbd_wrap.c`
  (backboardd only; parsing host-tested, not built in CI yet). Permanent fix ready but inert:
  `userland/mesa/proposed/a610-no-8bpp-ubwc.patch` (move to `userland/mesa/` to build it; applies to 25.0.7,
  generated table differs only in FD610 `has_8bpp_ubwc`).
- Kernel GPU init (0901 `hw_init_regs`) compared with Linux master's A610 path: no difference found. UBWC bank bit 13 is
  consistent between kernel and Mesa (Linux master now says 14 for sm6115; khaje not listed): not a likely cause.
- **Notification loop:** permission lives in `/var/mobile/Library/BulletinBoard/VersionedSectionInfo.plist`
  (not TCC). First check: is the answer in that file after a clean shutdown (mount the image on the PC). Then
  SpringBoard os_log via `applog_name=SpringBoard sweetnull=SpringBoard`. AKS 8/32 still unnamed (recipe in the doc).
- **Bluetooth additions:** 2400-baud power-off pulse (0xC0) before the 115200 power-on pulse; NVM tag 17 baud
  byte is `data[1]` on WCN3950 (Linux bug fixed 2026); send 0xFC17/0x14 (disable SoC logging); QcaBluetooth
  avoids Broadcom vendor commands by making bluetoothd build a "controller type 0"; Scion's post-pairing
  watchdog abort (iAP `openpty`) and its fix.

Updated test plan for the next flash (add to the list above, one boot each, after 1045's video check):
5. `bbdfdf=has_8bpp_ubwc=0`: lines yes/no in keyboard, YouTube, Settings.
6. If 5 does not help: `bbdfd=nolrz`, then `bbdfd=sysmem` (and compare line spacing with the GMEM bin height).
7. Answer one notification prompt, shut down cleanly, read `VersionedSectionInfo.plist` from the image on the PC.

## 2026-12-03: research pass 3 (video, Safari, wallpaper, performance, iOS version)

Sections 5-9 of [docs/RESEARCH-bugs-rain.md](docs/RESEARCH-bugs-rain.md). Research only, no code changed.

- **Video:** after 1045 fixes decoding, frames still have to be shown. With `metal=1`, `redwooddrawable.m`
  refuses every two-plane YCbCr surface (862 asks in one boot), so video would stay black; test with `metal=1`
  off. The luma plane is an R8 texture, so the 8bpp UBWC lead (pass 2) applies to video too.
- **Safari:** `RedwoodMetalDevice` does not override `iosurfaceTextureAlignmentBytes` or the linear-alignment
  methods; AdrenoMetal (PRs 74/77) found wrong answers there broke Core Image icons and backboardd (answers: 16;
  linear clamped to 16-64). Next: print them from `metal_drv_test`. For WebContent restarts without a CRASH
  line, get Safari's `processDidTerminateOrFailedToLaunch reason=` via `applog_name=MobileSafari`.
- **Wallpaper:** lavender-ios16 (same iOS 16.7.16) saw the same poster pair time out, and PosterBoard crash in
  `-[PBFHomeScreenPreviewImageBuilder _imageForView:]` without Metal; their CPU-render replacement is the model.
  After moving extensions aside (ce041e0) the LaunchServices database probably has to be rebuilt once.
- **Performance:** no patch asks RPM for a DDR (BIMC) rate; first read the GPU bus table in rain.dts, then try
  one fixed vote with `topaz_rpm_write` (type `clk2`, id 0, key `KHz`). Also measure the real Gold MHz (cycle
  counter vs timer); check whether `delay()` blocks (lavender: `powergate_latency 0`).
- **iOS version:** 16.7.16 is the newest that runs as is (last iPhone X release; 17+ is arm64e). Scion runs
  iOS 27 on ARMv8.0 by rewriting the shared cache (PAC, LSE) and emulating the rest, with A55 cores for FP16/LSE
  work; rain has no core with LSE/FP16 at all. Recommendation: stay on 16.7.16.

## 2026-12-03: research pass 4 (every "not working" row, cellular included)

Section 10 of [docs/RESEARCH-bugs-rain.md](docs/RESEARCH-bugs-rain.md): one entry per row of the ROADMAP score
that sections 1-9 did not cover, each with cause, fix or workaround, confidence and first test. Research only,
no code changed. New facts (observed in sources, not on the phone):

- **Rain's Android DT** (`rain.dtsi` in r0ddty/kernel_xiaomi_fog): a **WUSB3801 Type-C controller at I²C 0x60**
  on the charger's bus (alternative FUSB303 at 0x21), IRQ GPIO 93: the way to see a USB-C PC port's 1.5/3 A.
  SD card detect is GPIO 88.
- **Camera block is Spectra TFE** (`techpack/camera` has `tfe_hw`, `tfe_csid_hw`, `top_tpg`), the family of
  QCM2290's CAMSS that is under review upstream: the register reference. Sensor drivers live in the vendor
  partition (CamX), not the kernel.
- **Fingerprint** (FPC1020 / Goodix) matches inside a QSEE trusted app: not portable.
- **CPU idle parameters** from Linux `sm6115.dtsi`: core power collapse `0x40000003` (min residency ~1.1 ms),
  cluster `0x40000022`/`0x40000042`/`0x41000044`.
- **IPA v4.2** (needed for cellular data) is the version Linux drives as `qcom,sc7180-ipa`.

Highest-confidence next steps found: flash `boot_a`; 2 ms touch polling while a finger is down; dropbear SSH over
the existing USB ECM link (file transfer, backup, app installs with ldid + uicache); publish `BSD Name`/`Size` on
the UFS IOMedia (Settings storage); panel off on lock (DCS 0x28/0x10); sample a freezing app's main thread
(expected: waiting on CommCenter, which is removed). Cellular: UIM card status and NAS registration over QRTR
are kernel-only and were done on this SoC by topaz-woa; data needs the IPA. Not possible: Apple services, Siri,
fingerprint.

## 2026-12-12: cloud session without the phone; Actions was off; patch 1046

Nothing was run on the phone. State found and work done:

- **GitHub Actions had been disabled for the repository** (observed: starting `userland.yml` on `rain`
  answered HTTP 422 "Actions has been disabled for this repository"; last runs 2026-12-03). The user switched
  it back on during this session. Why it was off is not known. `rain` is the only branch on GitHub and the
  default one; all work goes there (user, 2026-12-12: "only work on main").
- `bbdfdf=` in `bbd_wrap.c` (commit d68e289) had never been built: the last user-space build before today
  was CI 47008813227 (commit e86949a, `bbdfd=` only). Test 5 of the plan needs today's `userland` run,
  `install-gpu-root.sh` and a userdata flash.
- The `xnu-buildtree` artifact of CI 47008517272 has expired (7 days); the kernel artifact of that run is
  kept until 2027-03-03. The patched source can be rebuilt on any Linux machine: clone
  `apple-oss-distributions/xnu` at `xnu-8796.141.3`, run `xnu/patches/0020-stage-bearssl.sh`, then
  `git apply` blacktop's top-level patches and ours in name order (286 of ours apply; the pthread and HFS
  staging scripts need `xcrun`, and no patch depended on them here). Generated headers are missing, so
  whole files do not compile that way.
- **Patch 1046 (written, not compiled by CI, not booted):** the touch chip is read every 2 ms while a finger
  is down (boot-arg `raintouch_ms`, 1..10, default 2) and every 10 ms otherwise; the firmware liveness check
  counts milliseconds instead of reads. Checked here: the patch applies on top of 1045, and the changed
  function compiles without warnings in a stand-alone harness (stub declarations, host clang). Expected log
  line: `RAIN TOUCH: firmware .. up, 720x1650, polling every 10 ms, 2 ms with a finger down`. To judge on the
  phone: scrolling and flick speed in Settings; `raintouch_ms=10` gives the old behaviour for comparison.
- **Two "next steps" of research pass 4 were wrong** (read in the patched source, corrected in
  docs/RESEARCH-bugs-rain.md):
  - *Panel off on lock* already exists: `kSweetFBRequestPowerChange` calls `AppleCLCD::setPanelOn(false)`,
    which sends brightness 0, DCS 0x28 and 0x10 and stops the touch polling (0984). What is still missing for
    battery life is CPU idle and GPU/clock gating.
  - *`BSD Name`/`Size` on the UFS IOMedia*: there is no IOMedia. `bsd/dev/sweet_ufs.c` is a plain BSD disk
    (`bdevsw`, `/dev/ufsroot0`) with no IOKit object, so this would be a new IOService, not two properties.
    A wrong storage size has also never been seen on rain (it was read off other ports). Not done.

Order for the next session with the phone (the 2026-12-03 test plan is unchanged and still first):
1. Take the kernel and the `gpu-userland` artifact of today's runs (IDs below).
2. `sudo bash build-rain/apply-root-tweaks.sh` (poster fix ce041e0) and `install-gpu-root.sh`, flash userdata.
3. Tests 1 to 7 of the plan above, one boot each; note touch feel on the first boot.
4. When a build passes a RAM boot, flash it to `boot_a` (it still holds a November image).

## 2026-12-12: K1 (1045, no reflash), **YouTube video plays**

Boot K1: kernel 1045 (CI 47008517272), userdata unchanged since the T1 flash (1044-era user space; the
`bbdfd` GPU user space is not installed because `research/ipsw/ios16-root.img` is gone from disk since
2026-12-05 and must be rebuilt). Args as O1: `sweetusb=3 sweetfb_hwscale=1 rtc_off=1795817331 adsp=1
sweetbl=1 modem=1 wifi=1 metal=1 metal_profile=1 metal_test=- sweetsurf_mb=1024 sweetfps=1
rain_surflog=mediaserverd`. Log `build-rain/usblog-K1.txt` (not in git).

- **Video works.** YouTube plays, 1080p included, slow but moving. 0 `CRASH mediaserverd` lines (every
  earlier video attempt crashed it in H264SW). So the crash was the plane bytes-per-row at +0x08: with 0
  bytes per row the decoder's store address ran 4 GB past the mapping. Test-plan item 1 is done.
- **No black lines** this boot (user, YouTube and normal use). Not explained by 1045: it only fills the
  plane blocks of multi-plane surfaces; the BGRA UI surfaces have planeCount 0. Needs a second boot with a
  heavy app (Discord, Safari scroll, keyboard) before calling lines fixed. FPS lines: median 29, max 61.
- **YouTube first launch crashed** (15:01:22): `Data/Stack execution not permitted ... protections were
  read-write`, then sig 10 at pc = far = 0x211634078, inside a 0x210000000-0x212000000 rw region (tag 35).
  Called from 0x1b76040b0 (shared cache). The second launch at 15:01:26 worked. First time this line appears
  in any rain log.
- **Notification prompt loop**: still there.
- **Wi-Fi drop**: wifid sends DISASSOCIATE at 15:02:12 (one minute after boot; our driver refuses
  `get DEAUTH` (29) next to it), and at 15:04:49 TopazModem logs `the AP ended the link, reason 33`
  (802.11: QoS AP lacks bandwidth for this STA). Earlier drops were reason 16 (group rekey unanswered).
- Usual first-minute churn: syncdefaultsd and assetsd abort, widget extensions hit check-in timeouts.
- **Wallpaper stays black** (user). PosterBoard starts (15:01:04) and talks to AppleKeyStore without errors;
  no PosterBoard crash. CollectionsPoster is killed (sig 9) by the 1013 `rain_noexec` block: if the chosen
  wallpaper is a Collections poster, nothing is left to draw it. Next: boot without `CollectionsPoster` in
  `rain_noexec` (the ce041e0 move-aside, once flashed, replaces that block), or pick a Photos/colour wallpaper.
- **Safari dead** (user). At 15:07:26 `com.apple.Safari` aborts twice (sig 6) with the same pc 0x1f1e5b198,
  lr 0x2013ea5f8 and the same first backtrace frames as the syncdefaultsd and assetsd aborts, so one shared
  library call aborts in all three. WebContent is started 7 times in 15 s. Next: symbolicate that backtrace
  (`sweetsample`/ipsw recipe) to name the aborting call.

Remaining test plan: items 2-3 (`bbdfd=noubwc`/`sysmem`) need the rebuilt root image and a userdata
flash; item 4 (`rain_scalealt`/`sweetfb_hwscale=0`) only matters if lines come back.

### Wi-Fi drop on K1: band steering, patch 1047

Both reason-33 drops in the logs (K1 15:04:49, Z4 02:22:07) came on 2.4 GHz, 135 s and 226 s after the join.
In K1 iOS then scanned every ~6 s for 82 s and rejoined on 5580 MHz, which held (group rekey at 15:09:03
answered) until the log ended at 15:10:58. The router (50:e6:36, AVM) steers dual-band stations to 5 GHz;
a real iPhone follows the 802.11v BSS transition request, our station cannot, so it is disassociated.
Our join took the strongest BSS of the SSID, which is almost always the 2.4 GHz one. Group rekey is fine
now (reason 16 is gone since 1016).
- **1047 (written, needs CI):** `w_join_begin` scores a 5 GHz BSS at -75 dBm or better 15 dB above its RSSI.
  Check on the phone: the `join:` line names a 5xxx MHz channel, and no `AP ended the link` for 10+ min.
- Not done: the link-down event always tells wifid reason 4 (inactivity), not the AP's code; 802.11v.

### Safari on K1: History service aborts on an empty container path, patch 1048

The `com.apple.Safari` crashes are `com.apple.Safari.History` (the name is cut at 16 characters). Symbolicated
backtrace (shared cache 20H392): `std::terminate` from `_dispatch_once_callout` in
`-[NSFileManager(SafariNSFileManagerExtras) _safari_getMobileSafariContainerDirectoryURL:isContainerized:]`.
Its block calls `sandbox_container_path_for_pid(getpid())`; on 0 it makes
`[NSURL fileURLWithPath:[NSString initWithUTF8String:buf]]`, otherwise it asks `LSApplicationRecord` for
`com.apple.mobilesafari`'s data container. Our 0936 answered 0 without writing `buf` when the process has no
`CFFIXED_USER_HOME` (and on three early exits), so the URL was made of an empty string, which throws.
- **1048 (written, needs CI):** those cases return ENOENT. Check on the phone: no `CRASH com.apple.Safari`,
  and Safari loads a page.
- Not shown: whether the syncdefaultsd/assetsd aborts (same abort frames, different callers) have the
  same cause.

## 2026-12-12: L1 (1046 + 1047 + 1048, CI 48984224112), root image rebuild, TrollStore

Boot L1, RAM boot, same userdata as K1, K1 args without `rain_surflog`. Log `build-rain/usblog-L1.txt`.
- **1046:** `RAIN TOUCH: firmware 0d up, 720x1650, polling every 10 ms, 2 ms with a finger down`.
- **1047:** the first join went to 5 GHz (`join: ItHurtsWhenIP ... 5580 MHz WPA2`, 40 s after boot). Hold
  time still being watched.
- **1048:** 0 `CRASH com.apple.Safari` (K1: 2). Pages are still fully black (user). WebContent started 3
  times, the GPU process once; `RAIN OWNERS` shows MobileSafari with 1 surface, 0 MB: nothing was drawn.
  Ruled out: the `connectx() - failed necp_set_socket_domain_attributes` lines (tracker tagging; it only
  prints, the connect goes on). Not ruled out: privilege 10001 (`PRIV_NET_PRIVILEGED_SOCKET_DELEGATE`)
  is denied to `com.apple.WebKit.Networking`, nsurlsessiond, mDNSResponder and others (0064 grants only
  `PRIV_WORK_INTERVAL`; real iOS grants it by entitlement). Next Safari test is on the rebuilt root image
  with the newest GPU user space (Metal buffer copy 0fac4ba, `bbdfd`/`bbdfdf`).

Root image: `research/ipsw/` was gone (since 2026-12-05). Re-downloaded
`iPhone10,3,iPhone10,6_16.7.16_20H392_Restore.ipsw` (SHA-1 5606c298…0193, checked) with
`ipsw download ipsw --device iPhone10,3 --build 20H392`; BuildManifest (d22ap, Erase): OS = 087-86698-044.dmg,
SystemOS = 087-86593-047.dmg, AppOS = 087-86715-047.dmg, saved as `OS.dmg`/`SystemOS.dmg`/`AppOS.dmg`.
`userland/out-gpu` is now the `gpu-userland` artifact of CI 48982141888 (62413a1); the previous one is
`userland/out-gpu.e86949a`.

Apps staged in `build-rain/apps/` (not in git): Unbound 1.13.2 for Discord 355.0 (release `discord-355.0-ios`
of marioparaschiv/unbound, the successor of unbound-app; its loader no longer supports Discord < 355; old IPA in
`apps/old/`), and **TrollStore's jailbreak helper** (`TrollStorePersistenceHelper.app` from
`com.opa334.trollstorehelper_2.1.1_iphoneos-arm.deb`, opa334/TrollStore 2.1.1). Why TrollStore: our kernel
takes entitlements from each binary's XML blob without CoreTrust (0035) and treats every root-fs binary as
a platform binary, so the helper's own entitlements (MobileContainerManager, LaunchServices rebuild,
persona spawn as root) should be granted. Expected use: open "TrollStore Helper", Install TrollStore (it
downloads TrollStore.tar from GitHub), then install IPAs from Files/Safari. Untested.

### L1 later: Wi-Fi holds, YouTube stop, Metal alignment fix, swap

- **Wi-Fi (1047):** on 5580 MHz from 15:23:33, group rekey 15:29:04 answered, no `AP ended the link`
  through 15:31 (7.5 min, longer than either 2.4 GHz drop).
- **YouTube video stopped** (user: "crashed i think") at about 15:28:19: no CRASH line, no kill line;
  audio stream stopped after 36.6 s. Just before, three kernel warnings `creating writable mapping from
  IOMemoryDescriptor(kIODirectionOut)` with backtraces. Memory at that time: 1588 free pages (25 MB),
  55804 wired (872 MB), 805 surfaces / 538 MB. Cause not established.
- **Safari, userland d92538b (CI 48985729507):** `RedwoodMetalDevice` now answers
  `iosurfaceTextureAlignmentBytes`/`iosurfaceReadOnlyTextureAlignmentBytes` = 16 and the linear ones
  (`linearTextureAlignmentBytes`, `deviceLinear*`, `minimumLinearTextureAlignmentForPixelFormat:`) = 64,
  as AdrenoMetal PRs 74/77 found necessary (all six selectors exist in the 20H392 shared cache). Before, it
  answered `_MTLDevice`'s defaults. WebKit owned 10 surfaces / 47 MB at 15:27:36, so pages are drawn
  somewhere but show black. Staged in `userland/out-gpu` (previous: `out-gpu.62413a1`). Untested.
- **No swap at all so far:** the kernel runs `vm_compressor_mode` 4 (compressor + swap) and logs `VM Swap
  Subsystem is ON`, then `Failed to open swap file 2` (ENOENT) at 15:23:15: `/private/var/vm` does not exist
  in the iOS root. `tools/sweet-root-tweaks.py` now creates it (root:wheel 755), so the next image swaps
  to the UFS when compressed memory fills. Untested on the phone; watch for `swapfile` lines and free pages.

### Root image rebuild 2026-12-12: catalog broken by a second mount

- `build-iosroot.sh` stopped at mkiosroot's final `fsck -n` ("Volume header needs minor repair", the known
  hfsprogs 540.1 noise); `finish-iosroot.sh` then completed it (fsck clean, tweaks, simg at 15:39:46).
- Afterwards the image was also mounted read-write by udisks2 at `/run/media/tay/iOSRoot`, and
  `install-apps.sh` failed: `Invalid key length (4, 18092)`, unrepairable by `fsck -y`. Catalog leaf node 18092:
  records 11-14 and 21 start 2 bytes late (their key length field is missing). They are the Arabic-named
  Shortcuts examples (parents 293368/293369), the names Linux hfsplus decomposes differently from Apple.
  Rebuilt from scratch rather than hand-patching the B-tree.
- Scripts: `fsck_clean` (lib-fsck.sh) refuses while the image is attached to any loop device; mkiosroot's final
  check uses `fsck_clean`; `build-iosroot.sh` now hands over to `finish-iosroot.sh`.

### M1/M2 (fresh flash, kernel 1048): Apple logo for good = MobileGestalt waits for the Wi-Fi MAC

- M1 (16:20) and M2 (16:34, `sweetsample=SpringBoard,lsd`) never left the Apple logo. SpringBoard's main
  thread sat in `_LSContextInitCommon` (CCSModuleRepository asks for an LSApplicationRecord), waiting for
  `__LAUNCH_SERVICES_IS_RESEEDING_ITS_DATABASE_AND_MAY_BLOCK__`. lsd's seeding thread: MobileInstallation
  `_populatePlaceholderRecordValues` -> `MIInstallationIdentity` -> `_GenerateBuiltInAppInstallSessionID` ->
  `MGCopyAnswer("re6Zb+zwFKJNlkQTUeT+/w")` = **UniqueDeviceID**, parked on a semaphore in libMobileGestalt.
  Identical in every sample.
- The UDID needs the Wi-Fi MAC. Ours is only published (1031, `local-mac-address` on `/arm-io/wlan`) when
  the Wi-Fi interface starts, and on both boots the WLAN firmware never came up (`wlfw: cap FAILED err 119`,
  285 on M1, MSA_READY 57 times). A fresh flash has no MobileGestalt cache, so the first boot needs Wi-Fi
  firmware to succeed. T1/Z7 happened to get it.
- Fix: the ADT's wlan node carries `local-mac-address` = TopazModem's fixed `our_mac` 02:54:4F:50:41:5A from
  the start (`tools/mkadt.py`; `build-rain/rain-ios-2g.adt` patched in place, parse/serialize round trip
  byte-identical before the change). Swap: no "Failed to open swap file" on M1 (it was 52 s in on L1).
- **M3 (16:39, same kernel, ADT with the MAC): fixed.** Wi-Fi firmware failed again (60 `cap FAILED`), yet
  SpringBoard drew 137 surfaces by 16:42 (2.7 min). First-boot widget/poster sig 9 kills as on earlier flashes.

### Wi-Fi cap err 119: patch 1049 (RPM votes for the WCN3950 rails)

- M3 (Wi-Fi failed) vs L1 (worked), same kernel 1048: identical from `WLFW service 0x45 up` through MSA and
  `msa_ready ok`; then L1 `cap ok` (chip_id 130, fw WLAN.HL.3.2.4) and M3 `cap FAILED err 119`, response
  `02 04 00 01 00 77 00` (result 1, error 0x77), five times, firmware restart, forever. So the WLAN firmware
  could not reach the radio chip. `TopazModem` never voted the WCN3950 supplies (CONNECTIVITY-rain.md §3 had
  this as the next step): it worked only when they were left on.
- 1049: before `modem_boot` (wifi=1), vote L8A 640 mV, L16A 1.8 V, L17A 1.304 V, L23A 3.0 V, 100 mA, swen 1,
  active and sleep sets (as USB's L12/L15 votes in 1006), log `wifi: RPM rail votes: L8A on ...`.
  Voltages are the bengal icnss configs as remembered, not read from rain's DTS [guess]. CI 48993531744.

- M4 (1049): all four rail votes acked, cap err 119 again. M5 (1050, + RF_CLK1/2 pin and software enable,
  L23A 3.312 V): same. L1 and M5 logs match line for line up to cap. Every saved boot through L1 had
  `cap ok`, every boot since the reflash (M1-M5, all warm reboots) failed: user space and battery ruled out.
- M6: `fastboot oem poweroff`, Vol- + Power into fastboot, same 1050 kernel: `cap ok`, chip_id 130.
  So a warm reboot keeps the bad state (the WCN3950 and/or the MSA in DDR). 1051: rails off 100 ms and the
  1 MB MSA zeroed before the votes. To test, warm-reboot from a working boot. CI 48995490860.
- M7 (1052): 1051's MSA zeroing hung the modem thread for good (last line before it: the audio SMMU setup),
  no modem, Wi-Fi greyed out. 1053: rails off 100 ms only, no RF_CLK votes, L23A 3.0 V.
- **M8 (1053, warm reboot): `cap ok` first try, scans see 18-27 networks.** Caveat: M7 never started WLAN,
  so the chip may have been clean anyway; the real test is the next warm reboot after a working Wi-Fi boot.
- M6 (1050 after power-off) scanned deaf (0 beacons in 9 scans): blamed on the RF_CLK votes, dropped in 1052.

### M8: tapping a network freezes the screen = GPU ring full
- 17:25:16, as the user tapped a network: backboardd `flush_submit_list: submit failed: -60` on every frame
  from then on. RedwoodGPU returns kIOReturnTimeout when `redwood_gpu_submit` gives fence 0: the ring stayed
  full for 2 s, so the GPU stopped consuming. No join request reached the kernel. First GPU hang in the logs.
- 1054 (CI 48997639332): print `redwood_gpu_report` (fence, rptr, wptr, RBBM_STATUS, CP_HW_FAULT, IB1, SMMU)
  the first 5 times the ring stays full. Next: reproduce (tap a network), read the dump.

### Clock: rtc_off was 20 days behind
- M8 showed 2026-11-22: `RAIN RTC: raw 1275313, rtc_off 1794075633`. The PMIC RTC keeps counting, so
  rtc_off = host epoch at boot minus raw = **1795817331** (boot args above updated). A time set in Settings
  is still lost at the next boot: the kernel does not keep it (would need the offset saved, e.g. in NVRAM).

### M9 (1054, warm reboot after M8): Wi-Fi, Safari, TrollStore all work
- Warm reboot after a working Wi-Fi boot: `rails off 100 ms`, `cap ok` first try, 28-32 networks. So 1053's
  rails power cycle is what fixes err 119 across warm reboots. Clock right from boot (rtc_off 1795817331).
- User tapped the home network: joined ItHurtsWhenIP on 5 GHz (5580 MHz), WPA2. No GPU ring full this time
  (the M8 freeze did not come back; 1054 stays in to catch it).
- **Safari loads pages** (the Metal alignment fix d92538b + 1048 container path). User measured 27.5 Mbit/s
  down, 18.5 up. **TrollStore installed.**
- Still open: `Failed to open swap file 2` (errno 2 = ENOENT) at 17:45:36 even with `/private/var/vm` in
  the tweaks; time set in Settings not kept; wallpaper; notification prompt loop; Bluetooth.

### Swap: the kernel looked in macOS's place, patch 1055
- `/private/var/vm` is in the image (root 755, Apple's own, dated 2026-04-30), yet every boot logged
  `Failed to open swap file 2` (errno 2). Our xnu (8796, macOS 13.5 source) is built with
  XNU_TARGET_OS_OSX, so `swapfilename` = `/System/Volumes/VM/swapfile` (the kernel binary holds that string).
- 1055: `SweetPlatformExpert::start` sets `swapfilename` to `/private/var/vm/swapfile` before the swap
  thread runs. CI 49000461294, boot N1. The 5908e94 tweak (mkdir /private/var/vm) was not needed.

### N1/N2 (1055/1056): swap path fixed, swap still unused; YouTube fails since the reflash
- 1055: no more `Failed to open swap file`. 1056 adds compressor/swap counts to the 5 s `SWEET INTF1` line.
  N2 under load: 72413 pages compressed in 10266 segments, 970 pages free, **swap files 0**. The kernel never
  decides to swap out; next: find which condition (`VM_SWAP_SHOULD_CREATE`, swapout thresholds, `vm_swap_up`)
  holds it back.
- YouTube: **every video fails** ("Something went wrong") on N2, the first video test since the root
  image rebuild of 15:39 (K1, before it, played 1080p with sound). No two-plane decoder surfaces appear at all
  (K1 had ~58), mediaserverd does not crash, Wi-Fi joined, clock right. So YouTube gives up before decoding:
  look at what the rebuilt image changed (app install, tweaks, the Metal alignment fix d92538b).
- N2: the user saw **no black/garbled lines** in the whole session (home screen, many apps, YouTube). K1 had
  none either. Both since 1045; the rebuilt image also carries the Metal alignment fix d92538b. One clean
  session alone is not proof, but the user saw no lines in any boot today (K1 to N2): counted as fixed.

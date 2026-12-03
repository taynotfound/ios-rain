# What is left to port (`rain`)

Written 2026-12-03 from `README.md`, `PORTING-rain.md`, `docs/*-rain.md`, the upstream logs and the
phone's public specs. Update the **Score** table whenever a row changes: the website computes the
overall percentage from it.

## The honest number

**About 38 % of a phone you could use every day.**

The README's state table looks better (18 of 23 areas "work"), but it counts a working clock
the same as cellular, and several "works" rows have open problems. The score below weights each area
by how much it matters on a daily phone and gives partial credit only for what has been seen working
on the phone itself. Patches that are built but untested count as 0.

What already stands is the hard foundation: Apple's kernel runs on a Snapdragon, the iOS interface is
drawn by the Adreno GPU, and touch, sound, Wi-Fi and the battery work. What is missing is most of
what makes it a *phone*: cellular, camera, Bluetooth, the microphone, sensors, sleep, and a picture
without glitches.

<img src="site/img/12-home-black-icons.jpg" alt="Home screen with black squares where some app icons should be" width="300"> <img src="site/img/13-home-garbled.jpg" alt="Home screen with garbled widget text and corrupted icons" width="300">

*Left: black squares where icons belong (redwood-gl texture table, fixed in T1). Right: garbled widgets
and text, the open "black lines" problem.*

## Score

| Area | Weight | Done | Why |
| --- | --- | --- | --- |
| Boot, CPU, memory, storage | 10 | 85 | Boots alone from `boot_a` on 4 cores, 2.5 GiB, 110 GB. `boot_a` still holds a November image; first boots after a flash take ~15 min and sometimes crash |
| Display and GPU | 15 | 55 | Adreno draws iOS at 36–51 fps and Metal passes its tests, but black/garbled lines appear in almost every session and the cause is still unknown |
| Touch and buttons | 6 | 95 | Works, survives lock/unlock |
| Audio | 6 | 45 | Speaker works. Microphone, headphone jack and earpiece not started |
| Wi-Fi | 8 | 70 | Joins WPA2 networks, Safari loads. WPA2-PSK only, slow, bars sometimes empty |
| Cellular (SIM, calls, SMS, data) | 14 | 0 | Modem firmware boots (for Wi-Fi), nothing else. Needs QMI services and an iOS baseband stand-in (CommCenter) |
| Bluetooth | 5 | 0 | Not started; plan in [docs/CONNECTIVITY-rain.md](docs/CONNECTIVITY-rain.md) |
| Camera | 8 | 0 | Not started |
| Sensors (accelerometer, proximity, light) | 4 | 0 | Probe patch 1005 only; plan in [docs/SENSORS-rain.md](docs/SENSORS-rain.md) |
| Battery and power | 8 | 40 | Percentage, charging and shutdown work. No sleep or standby; battery life unknown |
| Apps and system services | 12 | 35 | Home, Settings and some apps (Discord, YouTube UI) run. Safari pages, video playback, notifications, Photos and Files are broken |
| Stability | 4 | 30 | Hangs after crash storms (O1), first-boot crash loops, no long run without a freeze recorded |
| Fingerprint | 2 | 0 | Not started |
| Location (GPS) | 2 | 0 | Not started; comes from the modem |

Weighted total: 39.35 of 104 points, **38 %**.

Not scored: security (SEP, data protection, sandbox) is off on purpose, as upstream; NFC (region
dependent) and FM radio are niche.

## What needs to be ported

### 1. Fix what is half done (the most visible part)

- **Lines and garbled picture.** 0 of 4515 frames changed while shown (C1), so the timing patches
  1033–1039 do not address the cause. Strongest lead: Mesa enables 8bpp UBWC on the A610, which the
  stock driver never does and which garbled textures on SM6115 (test `bbdfdf=has_8bpp_ubwc=0`; details in
  [docs/RESEARCH-bugs-rain.md](docs/RESEARCH-bugs-rain.md)). Then `bbdfd=noubwc`, `bbdfd=sysmem`, scaler on vs. off.
- **Video.** 1045 fixes the bytes-per-row field ios-sweet also hit. Not yet tested.
- **Safari.** WebContent restarts and blank pages; the Metal-buffer copy (`0fac4ba`) is installed but the
  surfaces that wrap process memory still get no drawable.
- **Notifications.** The permission prompt loops; SpringBoard's AppleKeyStore selectors 8 and 32 are not
  implemented in our stub.
- **Photos and Files.** Reported broken; not investigated yet.
- **Stability.** Poster respawn storm fixed in ce041e0 (untested); find the hang behind the last freeze.
- **Final kernel into `boot_a`**, so the phone boots today's fixes without a PC.

### 2. Power: sleep and battery life

Not started and easy to forget. Today the phone never sleeps: no CPU idle states, no suspend (PSCI
`SYSTEM_SUSPEND` is unsupported on this firmware), display and GPU stay powered. A daily phone needs
at least CPU idle (WFI/PSCI CPU_SUSPEND), clock and rail gating through RPM, and the panel and touch off
while locked. Measure the drain first.

### 3. Audio input

Microphone (needed for calls, voice memos, Siri), headset jack detection and the earpiece. The ADSP, AFE
and codec already run for the speaker, so this is new AFE TX ports, the WCD937x/Bolero TX path and the
iOS input side of the RedwoodAudio plug-in.

### 4. Bluetooth

WCN3950 over HCI UART (QUP0 SE3). Needs a kernel driver (firmware and NVM download, in-band sleep) and an
iOS side: bluetoothd expects a Broadcom chip, so its vendor commands have to be answered or translated.
No precedent on a Qualcomm chip. Details in [docs/CONNECTIVITY-rain.md](docs/CONNECTIVITY-rain.md).

### 5. Sensors

Accelerometer, proximity and light sensor sit behind the ADSP sensor hub, not on a bus the CPU owns. Needs
a FastRPC file server, a QMI client for service 400 and an IOHIDEventService. Most likely no gyroscope and
no compass in this phone, so AR and gyro games cannot work on it under any OS. Proximity matters for calls
(screen off at the ear).

### 6. Cellular

The biggest missing piece. The modem DSP already boots for Wi-Fi. Still needed: QMI services (UIM for the
SIM, NAS for the network, WDS for data, voice and SMS), an audio path for calls through the ADSP, and on the
iOS side something that stands in for Apple's baseband interface so CommCenter sees a SIM and a network.
iOS was never written for a Qualcomm modem on a non-Apple phone; expect months. topaz-woa has SIM/LTE
registration notes (`docs/P9_sim.md` in that project) that may help with the QMI part.

### 7. Camera

50 MP main, 2 MP depth and 5 MP front sensors. Needs the CSI receiver, the ISP (Spectra on this SoC,
undocumented), sensor drivers from the fog kernel, and an iOS camera stack that expects Apple's ISP.
A raw-frame path without the ISP is the realistic first goal. Largest unknown of all the areas.

### 8. Smaller items

- **Fingerprint** (rear sensor): vendor trusted-app based on Android; low priority.
- **GPS**: through the modem (QMI LOC), after cellular groundwork.
- **Wi-Fi**: WPA3 and enterprise networks, speed.
- **USB host / OTG**: drivers exist in topaz-woa.
- **NFC** (some regions) and **FM radio**: niche, not planned.

## Sources

- This repository: `README.md`, `PORTING-rain.md`, `docs/RESEARCH-bugs-rain.md`, `docs/CONNECTIVITY-rain.md`, `docs/SENSORS-rain.md`,
  `docs/METAL-rain.md`, `docs/UPSTREAM-topaz.md`, `NOTES.md`.
- Phone specs: [GSMArena](https://www.gsmarena.com/xiaomi_redmi_10c-11418.php),
  [Xiaomi](https://www.mi.com/global/redmi-10c/specs/),
  [Notebookcheck](https://www.notebookcheck.net/Xiaomi-Redmi-10C.623091.0.html).

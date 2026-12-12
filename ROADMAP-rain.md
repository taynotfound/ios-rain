# What is left to port (`rain`)

Written 2026-12-03 from `README.md`, `PORTING-rain.md`, `docs/*-rain.md`, the upstream logs and the
phone's public specs. Update the **Score** table whenever a row changes: the website computes the
overall percentage from it.

## The honest number

**About 31 % of a phone you could use every day. At most about 90 % is ever possible.**

The score counts 28 areas, weighted by how much each matters on a daily phone. Credit is given only for what
has been seen working on the phone itself; patches that are built but not tested count as 0.
Rows marked **Never** cannot be done on this phone, so they count against the total forever:

- **Apple services.** The phone is "hacktivated" (marked activated without Apple's activation record),
  and FairPlay is removed. That rules out iCloud, the App Store, push notifications, iMessage, FaceTime
  and Apple Pay, the same as on every other hacktivated device.
- **Updates and backup.** Apple's updates and iCloud backup are not available either.

<img src="site/img/12-home-black-icons.jpg" alt="Home screen with black squares where some app icons should be" width="300"> <img src="site/img/13-home-garbled.jpg" alt="Home screen with garbled widget text and corrupted icons" width="300">

*Left: black squares where icons belong (fixed in T1). Right: garbled widgets and text, the "lines" problem, gone since 2026-12-12.*

## Score

| Area | Weight | Done | Why |
| --- | --- | --- | --- |
| Boot and startup | 6 | 60 | Boots alone from `boot_a`, but that slot still holds a November image. First boot after a flash takes ~15 min and sometimes crash-loops |
| CPU, memory, storage | 4 | 90 | 4 cores, 2.5 GiB, 110 GB. Surface memory hits its 1 GB cap on first boot |
| Picture quality | 8 | 70 | No black/garbled lines in any boot on 2026-12-12 (K1 to N2, since 1045 and the Metal alignment fix). Still a letterboxed iPhone X canvas |
| GPU speed and Metal | 4 | 60 | 36–51 fps, Metal tests pass. Software rendering paths in Safari and video |
| Touch and buttons | 5 | 80 | Works and survives lock/unlock. Polled every 10 ms, so swipes may feel off (another port needed 2 ms) |
| Stability | 5 | 20 | Hangs after crash storms, apps that freeze on open, first-boot crash loops, no long run without a freeze |
| Sleep and battery life | 7 | 5 | Never sleeps: no CPU idle, no suspend, display and GPU stay powered. Drain not measured |
| Battery and charging | 3 | 80 | Percentage, charging and shutdown work |
| Cellular (SIM, calls, SMS, data) | 14 | 0 | Not started. My phone has no SIM tray right now, so testing needs a tray or another `rain` owner |
| Speaker and vibration | 3 | 85 | Both work |
| Microphone, earpiece, headset | 4 | 0 | Not started |
| Wi-Fi | 5 | 75 | Finds 30+ networks, joins WPA2-PSK on 2.4 and 5 GHz (27.5/18.5 Mbit/s measured), survives warm reboots since 1053. Only WPA2-PSK; one GPU freeze when joining (M8) |
| Bluetooth | 5 | 0 | Not started; bluetoothd expects a Broadcom chip |
| Camera | 6 | 0 | Not started; largest unknown (Qualcomm ISP vs. Apple's camera stack) |
| Sensors (rotation, proximity, light) | 3 | 0 | Probe patch only; behind the ADSP sensor hub |
| Location (GPS) | 2 | 0 | Not started; goes through the modem |
| Fingerprint and passcode security | 2 | 0 | No Secure Enclave: no Touch ID, no real keychain protection |
| Apple ID, iCloud, App Store, push, iMessage, FaceTime | 10 | 0 | Never: hacktivated, no FairPlay |
| Installing apps | 4 | 40 | TrollStore installs on the phone (M9). Decrypted IPAs only: no App Store |
| Safari and web | 4 | 60 | Pages load and render over Wi-Fi since the Metal alignment fix and 1048 (M9). Long sessions not tested |
| Video and media playback | 3 | 40 | YouTube played 1080p smoothly with sound on 1045 (K1), but every video fails ("Something went wrong") since the root image rebuild: being investigated |
| Notifications | 3 | 0 | Permission prompt loops (AppleKeyStore selectors 8 and 32 missing) |
| Photos and Files | 2 | 0 | Reported broken, not investigated |
| Home screen, Settings, system apps | 3 | 60 | Run; wallpaper and the notification prompt loop still broken. Settings may show the wrong storage size (seen on other ports) |
| Keyboard and text input | 3 | 75 | Typing works, and the lines that showed up most on the keyboard are gone |
| Siri and dictation | 2 | 0 | Needs the microphone first; Apple's servers may refuse a hacktivated phone |
| USB connection to a computer | 2 | 5 | Only the kernel live log. No Finder/iTunes sync or file transfer |
| Updates and backup | 2 | 0 | Never: no Apple updates or iCloud backup; reflashing is the only update path |

Not scored: NFC (region dependent) and FM radio are niche.

## What needs to be ported

### 1. Fix what is half done (the most visible part)

- **Lines and garbled picture.** Not seen in any boot on 2026-12-12 (K1 to N2), after 1045 (plane bytes per
  row) and the Metal alignment fix `d92538b`. Which of the two did it is not known. If lines come back, the old
  lead is Mesa's 8bpp UBWC on the A610 ([docs/RESEARCH-bugs-rain.md](docs/RESEARCH-bugs-rain.md)).
- **Video.** 1045 fixed the bytes-per-row field ios-sweet also hit: YouTube played with sound on K1. Since the root image rebuild every video fails before decoding.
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

The biggest missing piece, and possible, but my phone has lost its SIM tray, so testing needs a new tray or
another `rain` owner ([CONTRIBUTING.md](CONTRIBUTING.md)). The work: The modem DSP already boots for Wi-Fi. Still needed: QMI services (UIM for the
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

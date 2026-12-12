# Known bugs on rain: web research, leads and tests

Written 2026-12-03, after O1 and the 1045 / `bbdfd` pass (PORTING-rain.md, last section).
Nothing here has been run on the phone. Each claim is marked:

- **[src]** read in source code this session (Mesa 25.0.7 tarball, sha256 `592272df…` = the one we build;
  Linux `torvalds/linux` master, fetched 2026-12-03)
- **[web]** read on a web page (a PR, README or notes of another project), second-hand
- **[repo]** this repo's patches, docs or logs
- **[guess]** inference, to be tested

## Summary

| Problem | Best lead | Cheapest test | Confidence |
| --- | --- | --- | --- |
| Lines, garbled blocks, "black bars" inside the picture | Mesa turns on 8bpp UBWC for the A610; the stock blob does not, and ROCKNIX found it garbles GL textures on SM6115 | boot-arg `bbdfdf=has_8bpp_ubwc=0` (new, `bbd_wrap.c`) | medium |
| Same, if 8bpp is not it | GMEM bins / LRZ / UBWC in general | `bbdfd=sysmem`, `bbdfd=nolrz`, `bbdfd=noubwc` (one per boot) | open |
| Black bars around the picture (letterbox) | geometry: 1125×2436 canvas on a 720×1650 panel | none needed; options below | known cause |
| Black pages/widgets on the first boot after a flash | surface cap (1 GB) reached, creates refused 0xe00002bd | `sweetsurf_mb` higher on first boot | known cause [repo] |
| Notification "Allow" prompt loops | the answer is not stored, or not read back; AKS selectors 8 and 32 unanswered | read `VersionedSectionInfo.plist` off the image; SpringBoard os_log via `applog_name` | open |
| Bluetooth | no driver yet; new facts for the plan in docs/CONNECTIVITY-rain.md | none on the phone yet | plan |
| Video | decode crash (1045 pending); then frames must be shown: Metal refuses two-plane YCbCr, GL path uploads planes | 1045 with `metal=1` off, local H.264 file | medium |
| Safari | Metal alignment answers not overridden (AdrenoMetal 74/77); why WebContent ends | print alignments in `metal_drv_test`; Safari os_log `reason=` | open |
| Wallpaper crashes | poster respawn storm (ce041e0); PosterBoard's Metal preview builder crashes without Metal (lavender fix); LaunchServices rebuild | flash ce041e0 | medium |
| Performance | no DDR bandwidth vote; true CPU MHz unmeasured | PC: GPU bus table in rain.dts; one MHz log line | open |
| Newer iOS | 16.7.16 is the last arm64 release; 17+ is arm64e | none: decision | known |
| Slow first boot, old `boot_a` | first-boot work itself; `boot_a` never reflashed | flash `boot_a`; sampler + UFS read speed on a fresh flash (10.1) | high / medium |
| Touch feel | 10 ms polling, one timestamp per batch | 2 ms while a finger is down (10.3) | high |
| Apps freeze on open | sync CoreTelephony calls with CommCenter removed | sample the main thread; give CommCenter back (10.4) | medium |
| Never sleeps | no CPU idle, panel stays on | PSCI CPU_SUSPEND `0x40000003` when idle; DCS 0x28/0x10 on lock (10.5) | medium / high |
| PC charging 500 mA | USB-A is 500 mA by spec; USB-C current only visible to the WUSB3801 | read WUSB3801 at I²C 0x60 (10.6) | medium |
| Cellular | QMI over QRTR works on this SoC (topaz-woa); data needs IPA v4.2 | UIM card status + NAS serving system (10.7) | high (SIM/network), medium-low (data) |
| Microphone, earpiece | TX macro + WCD937x TX + AFE TX port; plug-in input stream | open the AFE TX port, dump PCM (10.8) | medium |
| Wi-Fi speed, WPA3 | legacy rates in peer assoc [guess]; no SAE | HT/VHT flags in peer assoc; WPA2/3 mixed router (10.9) | medium |
| Photos, Files | assetsd crash loop, cause unknown | `applog_name=assetsd` (10.10) | medium |
| Settings storage size | IOMedia lacks `BSD Name`/`Size` | publish them (10.11) | high |
| Camera | Spectra TFE, same family as QCM2290 CAMSS (under review upstream) | CSID test pattern to memory (10.13) | medium (raw), low (app) |
| Sensors, GPS | ADSP SSC / QMI LOC; iOS halves solved by Scion | fake accelerometer service (10.14), LOC after 10.7 (10.15) | medium |
| Passcode, installing apps, USB, backup | Scion software keystore; ldid+uicache; dropbear over our ECM | dropbear job (10.18) | medium / high / high |
| Apple services, Siri, fingerprint | hacktivated; fingerprint matching runs in a vendor TEE app | none | no |

## 1. Lines, garbled blocks, black bars in the picture

What we know [repo]: C1 (1041) found 0 of 4515 scaled frames changed while on the panel, so nothing draws
into a shown frame; the lines are in the frame when it is shown, or the VIG0 scaler makes them. The
kernel's swap/latch work (1033-1039) does not address that. Black rectangles for icons, text and keys
were the redwood-gl texture table (fixed, T1). What is left: lines/blocks under load, worst in heavy
apps and the keyboard.

### 1a. 8bpp UBWC on the A610 (new, strongest lead)

- **[web]** ROCKNIX `distribution` PR 3689 (merged 2026-11-22, SM6115 handhelds = Adreno 610):
  "sm6115: mesa: turn off 8bpp UBWC on the A610, which garbled GL textures". Commit text: "8bpp UBWC is
  off, as in the blob, which tiles R8 images without UBWC". Their patch gives the A610 its own
  `freedreno_devices.py` entry with `has_8bpp_ubwc = False`.
- **[src]** Mesa 25.0.7, the version we build: the A610 shares one entry with A605/A608/A612,
  template `[a6xx_base, a6xx_gen1_low]`. `a6xx_base` sets `has_8bpp_ubwc = True` and `a6xx_gen1_low`
  does not override it, so **our A610 compresses 8-bit (R8 / A8) images with UBWC**.
  `fd6_resource.cc ok_ubwc_format()`: `case FMT6_8_UNORM: return info->a6xx.has_8bpp_ubwc;`.
- Why it fits [guess]: glyph atlases, masks and alpha-only layers are 8-bit. Garbled R8 textures
  would show up as broken text, keys and blocky shapes in heavy apps, the pattern seen here.
- **[src]** Mesa reads `FD_DEV_FEATURES=has_8bpp_ubwc=0` at screen creation
  (`fd_dev_info()` → `fd_dev_info_apply_dbg_options()`), so it can be tested without a rebuild.

Test, no Mesa rebuild: boot-arg **`bbdfdf=has_8bpp_ubwc=0`** (this commit adds it to
`userland/gpu/bbd_wrap.c`, next to `bbdfd=`). Needs a userland CI run, `install-gpu-root.sh` and a
userdata flash, like `bbdfd`. It reaches backboardd only. Apps that draw with our Metal driver
(`metal=1`, Mesa inside each app process) are not covered: if `bbdfdf` helps, build the permanent
change instead, `userland/mesa/proposed/a610-no-8bpp-ubwc.patch`. It is inert in `proposed/`. Move it
to `userland/mesa/` to build it in. It splits FD610 out of the shared entry and changes nothing else.
I generated the device table with and without it: only `has_8bpp_ubwc` of FD610 differs.

Second step if 8bpp alone is not enough [web]: ROCKNIX also replaced the A610's init registers with
the stock Android 14 blob's values. These are `TPL1_DBG_ECO_CNTL 0x8000`, `SP_CHICKEN_BITS 0x400`,
`UCHE_UNKNOWN_0E12 0x10000001`, `RB_UNKNOWN_8E09 4`, `prim_alloc_threshold 3` (Mesa: 7) and `RB_UNKNOWN_8A10..15
0xfc00fc00`, and they moved highest bank bit to 14. The full list is in their patch,
`projects/ROCKNIX/packages/graphics/mesa/patches/SM6115/0001-freedreno-a610-registers-from-the-stock-blob.patch`.
Mesa 25.0.7 may lack some of these register names (A7XX ones); check before porting.

### 1b. UBWC highest bank bit: consistent, unlikely cause

- **[src]** Our kernel writes `RB/TPL1/SP_NC_MODE_CNTL = 0x9`, `UCHE_MODE_CNTL = 1<<23` and answers
  `HIGHEST_BANK_BIT = 13` (patch 0901). Mesa 25.0.7's A610 table also says 13 with swizzle 0x7. The
  values are self-consistent.
- **[src]** Linux master now takes UBWC settings from `drivers/soc/qcom/ubwc_config.c`: `sm6115` and
  `sm6125` = UBWC 1.0, bank bit 14. With Linux's formula that would be `NC_MODE_CNTL = 0xB` and
  `UCHE_MODE_CNTL = 0xA00000`. SM6225 / khaje is not in that table.
- **[web]** History: in Jan 2024 Linux set 13 for the A610 as a workaround for corruption under GNOME
  ("lowering the highest_bank_bit from 14 to 13 seems to fix it"). A later SM6115 thread could no
  longer reproduce the corruption.
- Why unlikely [guess]: the GPU writes and reads its own UBWC data, and our scanout is linear, so any
  bank bit works as long as Mesa and the kernel agree. They do. Only change it together in both places
  (kernel 0x10 answer + registers), and only after 1a.
- PC check, free: `grep -n 'highest-bank-bit\|ubwc' dtb/rain.dts` (what stock KGSL uses on khaje).

### 1c. Other Mesa switches worth one boot each

`FD_MESA_DEBUG` names in 25.0.7 [src]: `sysmem` (no GMEM tiling), `nobin`, `nolrz`, `noubwc`,
`notile`, `flush`, `nogrow`, `noblit`, `inorder`, `gmem`, `nosbin`. Already wired as `bbdfd=`.

Reading the result:
- Lines at regular vertical spacing [guess]: compare the spacing in a photo with the GMEM bin height,
  which `FD_MESA_DEBUG=msgs` prints in gmem setup. A match points at GMEM resolve, so test `sysmem`.
- `nolrz` fixes it: LRZ (depth) bugs on gen1 parts.
- `noubwc` fixes it but `has_8bpp_ubwc=0` does not: a UBWC problem beyond 8 bpp.

### 1d. Kernel GPU init compared with Linux a6xx_hw_init (done, no difference found)

[src] Checked our `hw_init_regs()` (0901) against Linux master for the A610:
- `RBBM_CLOCK_CNTL 0xaaa8aa82`, `GBIF_QSB_SIDE0-3 0x71620` and `GBIF_CLIENT_QOS 3`
- UCHE trap/write-thru base and GMEM range `0x100000..+0x21000-1` (GMEM 128K+4K, as Linux's A610)
- `UCHE_FILTER_CNTL 0x804`, `CACHE_WAYS 4`, `ROQ_THRESHOLDS 0x00800060 / 0x40201b16`
- `MEM_POOL 48/47`, `INTERFACE_HANG_INT_CNTL (1<<30)|0x3ffff` and `UCHE_CLIENT_PF 0x81`

All of these match. Also noted [src]: Linux never pulses `RBBM_SW_RESET_CMD` on the A610 ("11nm chips
(e.g. ones with A610) have hw issues with the reset line"). Keep that in mind if a GPU recovery path is
ever added.

### 1e. Letterbox bars (the black bands above/below or at the sides)

Cause [repo]: iOS draws the iPhone X canvas, 1125×2436 (aspect 2.165), and the panel is 720×1650
(aspect 2.292). No iPhone has the panel's aspect ratio (all notch iPhones are about 2.16), so a
uniform scale always leaves bars. Options:

| Mode | Look | Status |
| --- | --- | --- |
| `sweetfb_fit=1` | 720×1559, 45 px bars top and bottom | works |
| `sweetfb_fit=2` | stretched to 720×1650, no bars, 5.8 % taller | works, "too tall" |
| `sweetfb_fit=3` | 740×1650, 10 columns cut each side, +3 % | current |
| crop | 762×1650, 21 columns cut each side, true proportions | not built; edges of the status bar and keyboard lose about 3 % |
| custom canvas | iOS renders 1125×2578 (= 720×1650 × 1.5625) natively, no bars, no distortion | experiment, risky |

Custom canvas [web]: jailbreak tools changed the iPhone render size with
`/var/mobile/Library/Preferences/com.apple.iokit.IOMobileGraphicsFamily.plist` keys
`canvas_width` / `canvas_height`. This was reported working on iOS 11-13 (iPhone X); iOS 15/16 is not
confirmed, and bad values give respring loops. Here it would also need the kernel's fit/hwscale code to
accept a source taller than 2436. Risk from ios-sweet [web]: a non-standard point size (360×800 pt)
left SpringBoard without a status-bar provider (red bar, `rdar:45025538`), fixed by presenting
1125×2436 (their 0061). 1125×2578 is 375×859 pt: the width matches the iPhone X, the height
does not. Try it only on a copy of the root, with the plist removable from the PC.

## 2. Notification "Allow" prompt loop

What we know [repo]: the prompt comes back whatever the answer. The servers run inside SpringBoard, and
no sandbox denials were logged. SpringBoard calls AppleKeyStore selector 8 many times and selector 32
twice; our stub fails both with `kIOReturnUnsupported` (0xe00002c7).

New facts [web]:
- Notification permission is not a TCC service. It is a `BBSectionInfo` per bundle id in
  `/var/mobile/Library/BulletinBoard/VersionedSectionInfo.plist` (NSKeyedArchiver). SpringBoard
  (BulletinBoard) writes it when the user answers.
- SpringBoard keeps that store in memory and rewrites the file a few seconds after it is edited
  externally. Restarting only `usernotificationsd` does not apply a change.
- Apple: after the first answer, later authorization requests do not prompt. A prompt that comes back
  means the answer is not stored, or is stored and not read back.
- ios-sweet's AKS map (iOS 16.7) [web] has no names for 8 or 32. It names 0 open, 2 create_bag,
  3 save_bag, 4 unload_bag, 5 set_system, 6 load_bag, 7 get_lock_state, 9 unlock_device, 10 wrap_key,
  11 unwrap_key, 12 unlock_bag, 13 lock_bag, 14 get_system, 17 get_device_state,
  18 recover_with_escrow_bag, 19 obliterate_class_d, 23 get_bag_uuid, 30/31 set/get_configuration,
  34 stash_load, 35 extended device state (we answer as 17, patch 0055), 93 get_internal_info,
  101 assert_consume and 102/103 notify_state. Part of this came through a page summary and is
  unverified.
- Guess [guess]: 8 sits between get_lock_state (7) and unlock_device (9) and is called often by
  SpringBoard, so it may be a lock-device or lock-state call. It is unknown whether it relates to the
  loop.

Tests, cheapest first:
1. **Is the answer on disk?** After answering Allow on the phone and shutting down cleanly, mount the
   userdata image on the PC and read `private/var/mobile/Library/BulletinBoard/VersionedSectionInfo.plist`.
   - Missing or unchanged: the save fails. Look for a write or data-protection error in step 2.
   - Present, with the app's bundle id and an authorized status: the read-back or the in-memory state
     is wrong.
2. **SpringBoard's own log:** boot-args `applog_name=SpringBoard sweetnull=SpringBoard` (0920/0921: os_log to stderr,
   tee to the kernel log). Grep the USB log for `authoriz`, `BBSectionInfo`, `VersionedSectionInfo`,
   `UNUserNotification`, `MKB`, `keybag`, `protection`. Mind the 607-character boot-arg limit.
3. **Name selectors 8 and 32:** our AKS log line already prints caller and in/out scalar/struct counts
   per call (0038). Take those shapes from an O1-type log. To name them, disassemble
   `AppleKeyStore.framework` (or `libaks`) in the 16.7.16 dyld cache on the PC, for example
   `ipsw dyld disass <cache> --image AppleKeyStore` and look for `mov w1, #0x8` / `#0x20` before
   `IOConnectCallMethod`.
4. **A/B in the kernel** (small patch, not written): answer 8 and 32 with success and zeroed outputs
   behind a boot-arg, and see if the loop changes.
5. Write down which app or system service shows the prompt (photo of the alert): system apps,
   widgets and app extensions behave differently.

## 3. Bluetooth: additions to docs/CONNECTIVITY-rain.md

### Chip side (WCN3950), from Linux master `btqca.c` / `hci_qca.c` [src]

- Firmware names: patch `qca/cmbtfw%02x.tlv`; NVM `qca/cmnv%02x%s.bin` with suffix `t` for SoC id
  0x40074130 and `s` for 0x40075130. Formula: `rom_ver = ((soc_ver & 0xf00) >> 4) | (soc_ver & 0xf)`.
- NVM tag 17 (`EDL_TAG_ID_HCI`): Linux sets `data[0] |= 0x80` (turns on software in-band sleep). For
  us, leave the bit clear so no IBS bytes (0xFD/0xFE/0xFC) appear in the H4 stream. The UART baud byte
  is **`data[1]` on WCN3950**. Until a 2026 fix Linux wrote `data[2]`. On a Moto G10 (SM4250 +
  WCN3950, `cmnv12.bin`, 3 Mbps) that made the HCI_Reset after the download time out (-110) [web]
  (bluez/bluetooth-next PR 975). Tag 27 (`DEEP_SLEEP`): Linux sets `data[0] |= 1`; leave it clear.
  Tag 2 holds the BD address.
- Power sequence: baud **2400**, flow control off, send `0xC0` (power-off pulse, "forcefully enable
  wcn399x to enter boot mode"), then 115200, send `0xFC` (power-on pulse), wait 100 ms. Our plan had
  only the second pulse.
- After setup Linux sends **`QCA_DISABLE_LOGGING` (0xFC17, sub-op 0x14, value 0)** to WCN3950.
  Otherwise the chip may send vendor log events that bluetoothd would not expect [guess].
- WCN3950 supports the Microsoft vendor extension at opcode 0xFD70.
- Regulator loads (`qca_soc_data_wcn3950`): vddio 15 mA, vddxo 60 mA, vddrf 155 mA, vddch0 585 mA.
- 2026 patches [web] add the WCN3950 to Linux's power-off and regulator-release paths. Before them,
  turning Bluetooth off left the rails on (Moto G10).

Vendor opcode collisions to filter between bluetoothd (Broadcom) and this chip [src][web]:

| Opcode | On Broadcom (what bluetoothd means) | On WCN3950 |
| --- | --- | --- |
| 0xFC00 | | patch/TLV download, version request (EDL) |
| 0xFC01 | Write_BD_ADDR | no meaning known here; do not send |
| 0xFC0B | | NVM access |
| 0xFC14 | | Write BD address |
| 0xFC17 | | disable SoC logging |
| 0xFC18 | baud rate change | |
| 0xFC48 | | baud rate change (QcaBluetooth, WCN7850) |
| 0xFC2E / 0xFC4C / 0xFC4E | patchram download (minidriver, write RAM, launch RAM) | |

Never forward an 0xFCxx command from iOS to this chip unfiltered.

### iOS side: what the precedents add

- **QcaBluetooth** [web] (github.com/witheredAd/QcaBluetooth) is the only Qualcomm-chip Bluetooth on
  an Apple OS: a WCN7850 under iPadOS 27 on a Xiaomi Pad. It does not fake Broadcom answers. It
  patches `bluetoothd` so the controller is created as **controller type 0**: "Type zero clears the vendor
  operation table, four vendor hooks and both vendor opcodes", so chip init runs the generic HCI path.
  The same factory probably exists in 16.7.16's bluetoothd [guess]; finding it with a disassembler is
  likely less work than a vendor-command filter. Other details:
  - LE extended scan (0x2041/0x2042) instead of legacy (0x200B/0x200C), because the chip rejects legacy
    scan after extended advertising commands
  - Apple's scan extension off
  - random address (0x2005) set before scanning
  - root keys kept in memory when the keychain does not answer
  - node `/arm-io/bluetooth` plus an IOService `bluetooth` with `transport-encoding` 1 and
    `transport-speed` 3200000 (4-byte LE) and `local-mac-address`
- **Scion (Galaxy S9, iOS 16.5)** [web], PRs 171/175/275:
  - The control `com.apple.uart.bluetooth` takes one client at a time; the newest connection
    (bluetoothd) takes the UART from BlueTool.
  - `TIOCGETA` answers `CS8|CREAD|CLOCAL|CRTSCTS` at the kernel's rate; `TIOCSETA*` speed changes are
    logged and not applied.
  - `BT_HCI_TRANSPORT=H4:POSIX:com.apple.uart.bluetooth,<baud>`. Plain `H4` kills bluetoothd with
    reason 102.
  - BlueTool needs MobileGestalt `ReleaseType=Vendor` (inject `MGCopyAnswer` and `MGGetStringAnswer`)
    to run `/etc/bluetool/D22AP.boot.script` / `.init.script` containing `device -D -S` and `hci info`.
  - **After pairing, bluetoothd hangs and its watchdog aborts it** ("Stack Mutex try lock failed and
    watchdog has struck twice"). Cause: iAP over RFCOMM writes into an `openpty` pair nobody reads
    (`com.apple.accessories.transport-server` absent). Fix: interpose `openpty` in bluetoothd and set
    `O_NONBLOCK` on the central end. Expect the same here with any headphones that offer iAP.
  - Per-phone address: S9 reads it from EFS. On rain the stock address is probably in `persist` or the
    modem NV [guess]; read-only, and both are unbacked (CONNECTIVITY 5).
  - iOS 27 only: bluetoothd restarts with reason 701 when the chip rejects Apple's LE-scan vendor commands.
  - launchd drops `DYLD_*`. Scion uses an exec wrapper, as our `bbd_wrap.c` does for backboardd.
- **z3sios (Galaxy S20 Ultra, iOS 16.5)** [web]: bluetoothd talks to BlueTool over XPC
  (`RunBuiltinScript` with script and btaddress; reply `result`, `manufacturer`, `firmware`).
  bluetoothd restarts on result 0xd5 ("Unknown platform/chipset/manufacturer") or 2 (timed out booting
  the chip). Their planned stand-in answers `result 0, manufacturer 15 (Broadcom)`.

## 4. Other bugs to expect (seen on other ports)

| Bug | Where seen | Fix there | Here |
| --- | --- | --- | --- |
| Settings / PodcastsUI SIGTRAP: `URL.volumeTotalCapacity` is nil on the HFS+ root; Settings shows the wrong capacity (`TotalDiskCapacity -1`) | ios-sweet; z3sios | z3sios publishes `BSD Name` and `Size` on its storage service | not checked: the About hang [repo] may be this |
| SpringBoard aborts in MPS ("Failed to get MPSDevice") | z3sios, ours | `MTLFailureTypeSetErrorModeType(0,4)` in SpringBoard, Siri off | ours: `metal_profile=1` [repo] |
| Swipes feel wrong (velocity) | z3sios | poll 2 ms while a finger is down (one timestamp per batch broke velocity) | we poll every 10 ms [repo]; check the HID timestamps |
| Home gesture kills SpringBoard (`pid_hibernate` SIGSYS) | ios-sweet | 0070 | have 0070 |
| Edge swipes | ios-sweet | 0071 `EdgeTip` | have 0071 |
| Safari JIT crashes | z3sios (`jit_flush=1`: user cache maintenance handled in the kernel) | | WebContent restarts ~10×/min on C1 with no crash line [repo]; a JIT/icache cause is a guess |
| bluetoothd / fairplayd.H2 relaunch loops | ios-sweet | none | expected until section 3 is done |
| WPA3-only networks refused | z3sios | capability bit not found | our Wi-Fi is WPA2-PSK only [repo] |
| Wi-Fi bars empty | ours (Z7) | | 1023 link-quality event did not fill them [repo] |

## 5. Video playback

What we know [repo]: with 1040, mediaserverd no longer throws an NSException. It dies with SIGSEGV in
`H264SW.videocodec` instead (a plane copy written 4 or 8 GB past the right address). 1045 writes the
plane stride where `IOSurfaceClientGetBytesPerRowOfPlane` reads it (+0x10, not +0x08), the same fix
ios-sweet made for the same crash. It is not built into a flash yet.

New:
- **After decoding, the frame still has to be shown** [repo, read this session]. CoreAnimation in
  backboardd draws video layers from **two-plane YCbCr surfaces** (`420v`/`420f`, Metal pixel format
  500 `MTLPixelFormatYCBCR8_420_2P`).
  - **Metal compositor (`metal=1`):** `userland/metal/redwooddrawable.m` refuses these whole ("YCbCr in
    TWO PLANES, and this import serves one"). The window server asked 862 times in one boot. With Metal on,
    **video will stay black even once decoding works**. Missing, per that file: per-plane offset and row
    length from the kernel (`RedwoodGPU.cpp`), a biplanar texture format and a YCbCr-to-RGB conversion.
  - **GL path (`eagl.c`):** planar surfaces are uploaded plane by plane (luma as an 8-bit texture, chroma
    as a 16-bit two-channel texture), and CoreAnimation does the colour conversion in its shader.
  - So test video **with `metal=1` off** first.
- AdrenoMetal (UniXNU, Metal on Turnip for Adreno 7xx) [web] solved the same refusal with a
  "compute-based two-plane YCbCr IOSurface conversion with seed-tracked refresh". It converts each
  frame to RGB with a compute pass when the surface's seed changes. That is the model if Metal is to show
  video.
- Link to section 1a [guess]: the luma plane is an **8-bit (R8) texture**, exactly what 8bpp UBWC
  garbles on the A610. Expect green or garbled video on the GL path until `has_8bpp_ubwc=0`.
- Hardware decoding: the iPhone X decodes with AppleAVD, which we do not have, so VideoToolbox uses the
  software codecs (`H264SW`, and `AV1SW` exists). This is CPU-bound: 4 Cortex-A73 cores at best, so
  expect 480p–720p H.264 at most to play smoothly [guess]. The YouTube app may also prefer VP9 or AV1
  in its own decoder.

Test order: (1) 1045 flash, `metal=1` off, a local H.264 file (Photos or Files) before YouTube;
(2) the same with `bbdfdf=has_8bpp_ubwc=0`; (3) YouTube at 360p/480p.

## 6. Safari breaking (black/white pages, WebContent restarts)

What we know [repo]:
- Userland `0fac4ba` fixed Metal buffers at unaligned offsets (blank pages).
- C1: WebContent restarted about 10 times in a minute, with no CRASH line. O1: one start, no crash.
- First boot after a flash: surfaces hit the 1 GB cap, creates refused 0xe00002bd, black pages.

New leads:
- **Metal alignment answers** [web][repo]. AdrenoMetal PRs 74 and 77 (merged 27 Nov and 1 Dec 2026):
  - `iosurfaceTextureAlignmentBytes` and `iosurfaceReadOnlyTextureAlignmentBytes` must answer **16**.
    Core Image's `CIMetalTextureCreateFromPaddedIOSurface` returns nil when a surface's row pitch is not a
    multiple of it. IOSurface/CGBitmapContext rows are 16 or 32-byte aligned (e.g. 72×52 at 288 bytes a
    row). Effect there: SF Symbol icons missing.
  - The linear alignment methods (`minimumLinearTextureAlignmentForPixelFormat:`,
    `linearTextureAlignmentBytes`, `deviceLinearTextureAlignmentBytes`,
    `deviceLinearReadOnlyTextureAlignmentBytes`) must answer something in [16, 64] on iOS. Their raw
    Adreno 830 value (256–512 B) left backboardd with **0 commits**, and the fix also made Safari's
    rotation work.
  - **Our `RedwoodMetalDevice` overrides none of these** (only `minimumTextureBufferAlignmentForPixelFormat:` → 16).
    So it answers whatever `_MTLDevice`'s defaults give, unknown. Check: print them from `metal_drv_test`.
    If they are 0 or > 64, answer 16 for IOSurface and 64 for linear (A6xx linear pitch alignment is 64 B
    in freedreno's layout code [guess: check fdl6]).
- **Why WebContent dies without a crash line** [guess]: WebKit's UI process (Safari) ends a web
  process itself when it becomes unresponsive or exceeds its memory or CPU limits. A slow GPU path can
  make a page "unresponsive". A jetsam or sig 9 kill would show a CRASH line; an exit asked for by the
  UI process would not. Safari logs the reason with `processDidTerminateOrFailedToLaunch`, which
  includes `reason=` (Crash, ExceededMemoryLimit, ExceededCPULimit, Unresponsive, …).
  Get it with `applog_name=MobileSafari sweetnull=MobileSafari`.
- Lavender (Redmi Note 7, iOS 16.7.16) and Scion have no Safari fixes to borrow.
- ios-sweet issue 5 [web]: Safari's blank page there was **no network**, not rendering. Our Wi-Fi works,
  but check the page loads at all (address bar progress) before reading a blank page as a GPU bug.

## 7. Wallpaper (PosterBoard) crashes

What we know [repo]: patch 1013 refused CollectionsPoster's exec, and PosterBoard restarted it
462 times in ~5 minutes ("Too many corpses being created"). The phone then hung. ce041e0 moves
CollectionsPoster and AegirPoster aside (not tested).

New [web], from lavender-ios16 (Redmi Note 7, iOS 16.7.16, the same build as ours):
- They saw the same pair, "AegirPoster and CollectionsPoster are terminated with extension check-in
  timeout", and "the system gets very slow".
- **PosterBoard itself crashes** in `-[PBFHomeScreenPreviewImageBuilder _imageForView:]`. It calls
  `MTLCreateSystemDefaultDevice()` / `newCommandQueue` and puts a nil queue into an NSDictionary. Their fix
  (`tools/posterboard-preview.m`): replace that method's IMP, only in PosterBoard and only when no Metal
  queue exists, with a CPU render (`UIGraphicsImageRenderer` + `[layer renderInContext:]`). With it, the
  wallpaper gallery opens and previews work.
  - For us: without `metal=1` there is no Metal device, so PosterBoard should hit the same crash.
  - We already have an injection library (`topaz_inject.c`) and a backboardd wrapper; PosterBoard would
    need the same kind of wrapper or injection.
- **LaunchServices:** after moving extensions they had to set aside the precompiled
  `/System/Library/xpc/extensions.plist` catalogue and **rebuild the LaunchServices database once**.
  Otherwise lsd keeps the old list. This answers the open question in ce041e0: expect PosterBoard to
  still look for the moved extensions until the LS database is rebuilt [guess for our root].
- The Apple developer forums report the same 20+ PosterBoard crash burst on the iOS 16 simulator
  (Xcode 14 beta), in the code that decides whether to install CollectionsPoster as the default. A
  fresh boot runs a "poster burst" that starts every poster extension once.

Tests:
1. Flash ce041e0 and check there is no respawn storm.
2. If PosterBoard crashes, read the `CRASH PosterBoard` frames and look for `_imageForView:`.
3. Port lavender's preview fallback into `topaz_inject.c`, scoped to PosterBoard.

## 8. Performance

What we know [repo]: 4 Gold cores (A73) at max perf state (0094), GPU at `gpu_mhz=600`, hwscale
36–49 fps, median 27 fps in heavy apps (Z7 with `rain_swapwait=2`; fine with the default).

Leads, by expected gain:
1. **DDR / bus bandwidth vote** (not done; strongest guess). Android votes DDR bandwidth for the GPU and
   display through the bus driver. Our kernel only turns on the clock branches (`gcc_bimc_gpu_axi`,
   `gcc_gpu_snoc_dvm_gfx`) and never asks RPM for a DDR rate (no BIMC request in any patch). With no
   vote from the apps CPU, RPM is free to keep DDR at the lowest level other masters need.
   - A compositor that reads and writes ~11 MB per frame is bandwidth-bound.
   - We have the tool already: `topaz_rpm_write(set, type, id, key, value)` (0145).
   - Linux [src] sends the BIMC rate as RPM type `clk2` (`QCOM_SMD_RPM_MEM_CLK` 0x326b6c63), id 0,
     key `KHz` (0x007a484b), and `bimc_gpu` is id 2 on some SoCs.
   - PC check first: the GPU's bus table in `dtb/rain.dts` (`qcom,gpu-bus-table` / `qcom,bus-freq` /
     `qcom,msm-bus,vectors-KBps`) for the values stock uses at each GPU level.
   - Test: a boot-arg that sends one fixed BIMC vote (active set), then compare FPS lines. [guess for units]
2. **Verify the real CPU clock.** Boot log 2: in the shim, the Gold loop ran ~3.8× *slower* than Silver
   (open question). 0094 sets the max perf state later, but nothing measured the result. One kernel line
   comparing the PMU cycle counter with CNTVCT over 100 ms per core shows the true MHz. Also watch it
   over minutes: khaje's hardware limits (LMh) throttle under heat with no OS involved.
3. **`delay()` blocks instead of spinning** [web]: lavender found that XNU blocks for every `delay()`
   because its CPUs are registered with `powergate_latency 0`. Ours (0018) also leaves the
   `ml_processor_info_t` fields at 0. Check `ml_delay_should_spin()` in our XNU tree; if it is the same,
   short driver waits (touch, I2C, GPU) cost a context switch each.
4. **GPU clock:** 600 MHz now; stock A610 levels go higher, but higher levels need the matching CX
   voltage corner vote (RPM `rwcx` level). Read the GPU power levels from rain.dts before going above
   600 [guess].
5. **Mesa switches** that can cost or save time: `sysmem` vs GMEM. Measure both with `sweetfps=1` while testing 1c.
6. Lavender's notes [web]: Reduce Transparency / Reduce Motion did not change idle CPU there (CPU
   compositor). Here CoreAnimation runs on the GPU, so these settings may still help: worth one look.
7. Silver cores: still unused (16K pages; see docs/UPSTREAM-topaz.md, all-8-cores experiment).

## 9. Highest iOS version

- **16.7.x is the ceiling without rewriting Apple's code.** iOS 16 is the last release for the
  iPhone X (A11). Its system is plain `arm64`, which our ARMv8.0 Cortex-A73 runs. We already run
  16.7.16 (20H392), the newest 16.x [repo]. iOS 17 and later support only A12 and newer: their
  user space is **arm64e**, with pointer authentication (ARMv8.3) and newer instructions.
- **Scion runs iOS 27 on ARMv8.0 anyway** [web] (Galaxy S9, Exynos M3 big cores, iOS 27.2.1 24B156
  with the **iPhone 11** identity iPhone12,1 / N104AP, xnu-12377). The pages report a GL compositor
  at 12–22 fps, a Metal (PanVK) compositor with 43–67 % of frames on time while swiping, "It can hang
  hard", and the full image "built, not run together". What it takes:
  - an offline rewrite of every PAC instruction in the dyld shared cache and every root binary
    (`a64e-rewrite.py`), plus re-sealing libcorecrypto's FIPS hash
  - kernel trap emulation for what is left (PACGA, FP16)
  - an offline rewrite of ~390 k **LSE atomics** in the shared cache into thunks
    (`lse-rewrite.py`), plus a kernel emulator for the rest: ~538 k sites in WebKit/JavaScriptCore keep
    trapping, and daemons outside the cache are not covered
  - pinning FP16/DotProd/RDM threads to the S9's A55 cores
  - a newer XNU (12377), an Apple-silicon Mac, ~62 GB, Kernel Debug Kit 26.5
- **Harder on rain than on the S9** [guess, from the CPU IDs]: the S9 has ARMv8.2 A55 cores, which
  run LSE, FP16, DotProd and RDM natively, so Scion pins such threads there. Rain's Silver cores are
  Kryo 260 Silver (A53 class, ARMv8.0) and Gold is A73 (ARMv8.0): **no core on this SoC has
  LSE, FP16, DotProd or RDM**. Every such instruction would have to be rewritten or trap-emulated,
  with WebKit the worst case. Plus 4 GB RAM, and our GPU stack would have to move to their newer
  kernel.
- Verdict: stay on 16.7.16. A later iOS is a separate project of months, with Scion's tools as the
  starting point, and it would run slower than 16 on this hardware.

## 10. Every remaining "not working" row of the score (research pass 3)

One entry per row of the score table in `ROADMAP-rain.md` that is below 100 and not covered by sections
1–9. Each entry gives the cause (as far as known), a fix or workaround, a confidence, and the first test.
**Confidence** means "a try of this is likely to move the row", not "the row will be done".
Rows already covered: picture quality (1), notifications (2), Bluetooth (3), video (5), Safari (6),
wallpaper (7), GPU speed (8), newer iOS (9).

### 10.1 Boot and startup: first boot ~15 min, crash loops, old `boot_a`

- **`boot_a` holds a November image** [repo]. Fix: flash the newest tested kernel to `boot_a` once a
  build passes a RAM boot (`fastboot flash boot_a`; the slot is ours already). Confidence **high**.
- **15 minutes on the Apple logo** [repo]: the migration fixes from `tools/sweet-root-tweaks.py`
  (`LastSystemVersion`, purplebuddy, FBLaunchWatchdogExceptions, BKNoWatchdogs) are already in the image, so
  what is left is first-boot work itself: dyld/LaunchServices/`hfs-grow`, the poster burst and Spotlight.
  lavender-ios16 (same iOS build) cut its boot by speeding up storage I/O [web]. Workaround: measure
  first, with the process sampler (0054/0055) at 1-minute intervals and the UFS throughput (one `dd` of the
  root image read back over ECM). If UFS is slow, the queue depth and the clock of 0069 are the knobs.
  Confidence **medium** that a measurement finds one dominant hog.
- **First-boot crash loops**: the surface cap (section 10.2) plus the poster storm (ce041e0). Both have
  fixes already; test them together on one fresh flash.

### 10.2 CPU, memory, storage: surface memory hits the 1 GB cap on first boot

- Cause [repo]: first boot renders every poster/snapshot at once; 1044 logs the owner of each surface.
- Fix: boot-arg `sweetsurf_mb` (1020) higher for the first boot only (the pool is 832 MB of GPU memory, so
  the cap is a bookkeeping limit, raise it to ~1400 and watch 1044's owners). Delete
  `/var/mobile/Library/PosterBoard` before the first boot if it came from a previous image (lavender's
  state-assert crash [web]). Confidence **medium**.

### 10.3 Touch: polled every 10 ms

- Cause [repo]: 0992/0996 print "polling every 10 ms"; the NT36525B interrupt (GPIO 80, PORTING row 13) is
  not used. z3sios (iOS on a Galaxy) found swipe velocity wrong until it polled every 2 ms while a finger
  is down and gave each sample its own timestamp [web].
- Fix A (small): 2 ms while any finger is down, 10 ms (or 20 ms) when idle; timestamp each report when it
  is read, not per batch. Confidence **high**. *2026-12-12: written as patch 1046 (`raintouch_ms`), not
  built or booted yet; each position already had its own timestamp.*
- Fix B (better for battery, section 10.5): TLMM interrupt on GPIO 80, falling edge, as the fog kernel's
  `nt36525b_spi` driver does [src: r0ddty/kernel_xiaomi_fog `drivers/input/touchscreen/nt36525b_spi`].
  Confidence **medium** (needs a TLMM interrupt path in our kernel; the charger already uses GPIO 84 the
  same way on Android).

### 10.4 Stability: crash storms, "Too many corpses", apps freezing on open

- **Corpse storms** [repo]: ReportCrash cannot keep up with a respawn loop and the kernel refuses new
  corpses; then everything that crashes hangs instead of exiting. Fix: stop the loop at its source
  (posters: ce041e0; assetsd: 10.10), and as a guard, for test builds, unload the
  `com.apple.ReportCrash*` jobs in the tweak script for test builds (logs stay on the live log via
  `applog_name`). Confidence **medium**.
- **Apps freeze on open** [guess, strong]: CommCenter is removed from the image (`sweet-root-tweaks.py`),
  and many frameworks make synchronous CoreTelephony XPC calls on the main thread at launch. ios-sweet
  saw exactly this: Phone blocks forever in `-[VMVoicemailManager fetchAccounts]` without CommCenter [web].
  Two workarounds:
  1. Find out first: sample the frozen app's main thread with 0054 (one stack tells whether it waits on
     `com.apple.commcenter.*`). Confidence **high** that the stack answers it.
  2. If so, give CommCenter back with no baseband: restore its launchd plist and let it start with no
     modem. On iPads without cellular CommCenter still runs and answers "no service" [guess]. If it
     crash-loops, a tiny stand-in that registers `com.apple.commcenter.xpc` and
     `com.apple.commcenter.coretelephony.xpc` and answers every message with an empty reply unblocks the
     callers (CoreTelephony treats an error as "no SIM"). Confidence **medium**. This is also the first
     step of cellular (10.7).

### 10.5 Sleep and battery life

Three independent pieces; do them in this order.

1. **CPU idle** (largest win, nothing visible changes). Today an idle core spins or sits in WFI with the
   cluster powered. Linux on SM6115 uses PSCI CPU_SUSPEND [src: `arch/arm64/boot/dts/qcom/sm6115.dtsi`]:

   | State | `psci-suspend-param` | entry/exit/min-residency µs |
   | --- | --- | --- |
   | Silver core power collapse | `0x40000003` | 290 / 376 / 1182 |
   | Gold core power collapse | `0x40000003` | 297 / 324 / 1110 |
   | Cluster 0 sleep 0 / sleep 1 | `0x40000022` / `0x41000044` | 360/421/782, 800/2118/7376 |
   | Cluster 1 sleep 0 / sleep 1 | `0x40000042` / `0x41000044` | 314/345/660, 640/1654/8094 |

   Fix: in the idle loop (`machine_idle`), call PSCI CPU_SUSPEND (`0xC4000001`, x1 = `0x40000003`,
   x2 = resume entry, x3 = context) when the next timer is >1.2 ms away, else WFI. Cluster states come
   later (OS-initiated mode, needs the last core to vote). Scion did the same on the S9 ("sweetc2") [web];
   0065 already brings cores up through PSCI, so the resume path exists. Confidence **medium**.
2. **Panel and touch off while locked**: backboardd turns the display off through IOMobileFramebuffer
   power; answer it with DCS `0x28` (display off) + `0x10` (sleep in), backlight 0, stop touch polling, and
   the reverse on wake (0984 already has the wake half). Scion does this [web]. Confidence **high**.
   *Correction 2026-12-12 [repo]: this is already in the kernel. `kSweetFBRequestPowerChange` calls
   `AppleCLCD::setPanelOn(false)`: brightness 0, DCS 0x28, 0x10, touch polling stopped. Nothing to do.*
3. **Clocks and rails through RPM**: GPU off when idle (GMU-less A610: drop the GPU clock and GX rail
   between frames), DDR vote down. `topaz_rpm_write` (0145) is the call. Confidence **medium**.

Measure first and after each step: the SH366101 gauge already gives current (0997), so log mA every 10 s
with the screen off.

### 10.6 Charging: a PC port stays at 500 mA

- Cause: a PC USB-A port is a "standard downstream port", which by USB 2.0 may only give 500 mA; that is
  correct, not a bug. But a PC's **USB-C** port often offers 1.5 or 3 A through the Type-C CC lines, and
  only a Type-C controller can see that.
- New fact [src: fog kernel `rain.dtsi`]: rain has a **WillSemi WUSB3801** Type-C controller at I²C
  `0x60` on the same bus as the SMB1351 charger (QUP SE2), interrupt GPIO 93 (an alternative board
  variant has an ON Semi FUSB303 at `0x21`). Its status register reports the advertised source current.
- Fix: read WUSB3801 (driver `drivers/usb/typec/wusb3801x/wusb3801x.c` in the fog kernel; also upstream
  Linux `drivers/usb/typec/wusb3801.c`) and set the SMB1351 input limit to 1500/3000 mA when it reports
  so. Confidence **medium**. Low priority.

### 10.7 Cellular: SIM, calls, SMS, data (now in scope)

What exists [repo + web]: the modem boots from `modem_a` for Wi-Fi (1015), and QRTR already carries QMI
for WLAN. topaz-woa (same SoC, Windows) reached **SIM ready and LTE registered** with plain QMI over
QRTR, and documented the services it used [web, `docs/P9_sim.md`]: DMS (`0x4010` client port), NAS
(`0x4011`), UIM (`0x4012`), WDS, WDA, DPM. Its data call stopped at WDS START_NETWORK, which is never
answered until the AP side of the IPA (IP accelerator, v4.2 at `0x5800000`, GSI channels, firmware PAS
id 15) is set up; without the IPA driver the modem also crashed for them.

Plan, in testable steps:

| Step | Messages (QMI) | Shows | Confidence |
| --- | --- | --- | --- |
| 1. SIM | UIM `GET_CARD_STATUS` (0x2F), then `CHANGE_PROVISIONING_SESSION` | card present, ICCID, PIN state | **high** (kernel only, topaz-woa did it) |
| 2. Network | NAS `GET_SERVING_SYSTEM` (0x24), `GET_SIG_INFO` (0x4F), `SET_SYSTEM_SELECTION_PREFERENCE` | registered, operator, RSSI/RSRP | **high** |
| 3. SMS | WMS `RAW_READ`/`RAW_SEND`, indications on new message | SMS in/out as PDUs | medium |
| 4. Data | IPA v4.2 + GSI bring-up (Linux `drivers/net/ipa` supports v4.2 as `qcom,sc7180-ipa`, `data/ipa_data-v4.2.c`: the same IPA version, so its endpoint/GSI tables are the reference [src]), WDA `SET_DATA_FORMAT` (QMAP), DPM `OPEN_PORT`, WDS `BIND_MUX_DATA_PORT` + `START_NETWORK` | `rmnet` packets | medium-low (topaz-woa stuck here) |
| 5. Voice | VOICE `DIAL_CALL`/`ANSWER_CALL`, call audio as an ADSP voice session (CVP/CVS over APR, the same APR as our speaker) | a call with audio | low; weeks |

iOS side, smallest first:

- **No CommCenter shim at first.** Scion's `scion-celld` [web] shows the cheap path for **data**: a
  daemon brings up the link, creates the interface (`pdp_ip0`), and publishes it in configd under
  `State:/Network/Service/<id>/IPv4` and `Setup:`, so apps route over it; a small SpringBoard dylib draws
  signal bars and the operator name from a sysctl (`kern.hakios.cp.info` in Scion). Confidence
  **medium** once step 4 works.
- **Calls and SMS in the Phone and Messages apps** need CommCenter's own XPC protocol (CoreTelephony
  talks only to CommCenter). There is no public precedent of CommCenter on a non-Apple baseband. Realistic
  workaround: a stand-in that answers CoreTelephony's queries (SIM present, carrier, registration) from
  the QMI state, then grow it. Months. Confidence **low**, listed for completeness.
- Testing needs a SIM tray (spare Redmi 10C trays are sold as parts [guess, not checked]) or another
  `rain` owner (CONTRIBUTING.md). Steps 1–2 can be written now and tested by anyone with a tray.

### 10.8 Microphone, earpiece, headset

- Facts [repo]: ADSP, AFE and the SoundWire codec already run for the speaker (1003). Rain's codec is
  the PM6125-side **WCD937x** analog codec with the digital "Bolero" macros in the SoC (RX macro drives the
  speaker path today).
- Microphone: the analog mics go WCD937x ADC → SoundWire TX → **TX macro** → AFE port
  `TX_CODEC_DMA_TX_3` [guess from the Linux sm8250/sm6115 sound cards; the Linux qrb4210-rb2 board
  (same SoC family) only wires a DMIC through the VA macro, `VA_CODEC_DMA_TX_0`, src]. Work: enable the TX
  macro clocks, a SoundWire TX master, the WCD937x TX slave ports (ADC1 = main mic, ADC2 = headset mic,
  ADC3 = second mic), open the AFE TX port at 48 kHz, route it to an ASM read session.
- iOS side: the RedwoodAudio plug-in needs an input stream (a second `AudioStream` object with
  direction input). Scion recorded from the mic on iOS 16.5 [web], so the iOS half is proven.
- Earpiece: on this phone the earpiece is the RX path's EAR output of WCD937x (or the same speaker amp in
  "receiver mode" on some Redmis [guess]); expose it as a second output in the plug-in.
- Headset detect: WCD937x MBHC (mic bias + HPH_L comparator) or the jack GPIO.
- Confidence **medium** for the mic (all pieces known, needs register work), **medium** for the earpiece.

### 10.9 Wi-Fi: WPA2-PSK only, slow, signal bars

- **WPA3**: needs SAE (Dragonfly) in our supplicant; hostap's `src/common/sae.c` is BSD-licensed and
  self-contained (needs big-number/ECC helpers, which corecrypto in iOS also has). Workaround today:
  set the router to WPA2/WPA3 mixed mode. Confidence **medium** for the port, **high** for the
  workaround.
- **Enterprise (802.1X)**: EAP-PEAP/MSCHAPv2 from hostap; low priority.
- **Slow** [guess, strong]: if our WMI peer-assoc does not set the HT/VHT flags and rate sets, the
  firmware stays on legacy 54 Mb/s or less. Fix: fill `WMI_PEER_HT`/`WMI_PEER_VHT` flags, HT caps and MCS
  sets from the AP's beacon in peer assoc, as Linux ath10k `ath10k_peer_assoc_h_ht/vht` does; check the
  rate with the firmware's peer stats. Confidence **medium**.
- **Signal bars empty** [repo]: 1022/1023 already push RSSI; bars come from the Apple80211 link-quality
  event, which must repeat (every few seconds) not only on join. Confidence **medium**.

### 10.10 Photos and Files

- **Photos** [repo]: assetsd crashed 7 times on the first boot (Z7). ios-sweet also saw a black Photos app
  with no diagnosis [web]. Likely causes: the photo library database creation needs data protection
  classes (our stub keystore) or the media analysis/Metal path. Workaround: let assetsd create its
  library once with its crash logged (`applog_name=assetsd`); if it fails on a keystore class, answer the
  class with "unlocked" in 0038. Confidence **medium** that the log names the cause.
- **Files** [no precedent found]: Files is a FileProvider host; with iCloud Drive gone it still shows "On
  My iPhone". Check `fileproviderd` in the live log; the same CommCenter/keystore causes as 10.4 apply.
  Confidence **low-medium**.

### 10.11 Settings: wrong storage size, system apps

- z3sios fixed the same "wrong/zero storage" by publishing `BSD Name` and `Size` on the block storage
  service (IOMedia) so `diskmanagementd`/CacheDelete can match it [web]; ios-sweet saw a crash where
  `volumeTotalCapacity` was nil [web]. Fix: publish both properties on our UFS IOMedia (`0028`).
  Confidence **high**.
  *Correction 2026-12-12 [repo]: we have no IOMedia. `bsd/dev/sweet_ufs.c` is a BSD-only disk
  (`/dev/ufsroot0`), so this needs a new IOService, and a wrong size has not been seen on rain. Confidence
  **low** until the wrong size is seen on the phone.*

### 10.12 Keyboard and text input

Typing works; the problem is the lines, which show up most on the keyboard because it redraws small
regions fast. Same fix as section 1. Nothing keyboard-specific found.

### 10.13 Camera

- New facts [src: fog kernel `techpack/camera`, khaje camera DT]: the camera block on khaje is the
  **TFE** ("thin front end") variant of Spectra with `tfe_csid` and `top_tpg`, i.e. the same family as
  QCM2290's Spectra 340. Upstream Linux has no SM6115 CAMSS, but a QCM2290 CAMSS series (2× TFE 340, 2×
  CSID 340, 2× CSIPHY 2-phase DPHY v2.0.1, test-pattern generators) is under review, and Shikra reuses it
  as register-compatible [web: LWN 1018052, Shikra EVK series]. That is the register reference.
- Sensors: Qualcomm's camera stack keeps sensor drivers in user space (CamX "sensor modules"), so the
  sensor names and their init register lists are not in the kernel tree; they are in the Android
  vendor partition (`/vendor/lib64/camera/com.qti.sensormodule.*.bin`) of the user's own backup [guess
  from the CamX layout]. Do not commit them.
- Plan: (1) CSIPHY + CSID + TFE RDI (raw dump, no ISP) of the TPG pattern: proves the receiver without a
  sensor; (2) power and init one sensor over CCI (I²C) with the register list from the vendor module;
  raw Bayer frames to memory; (3) debayer on the GPU (a shader), (4) iOS side through Scion's approach:
  a dylib in mediaserverd that replaces `+[BWFigCaptureDeviceVendor sharedCaptureDeviceVendor]` and
  feeds frames as CVPixelBuffers [web]. Confidence **medium** for (1)–(2), **low** for a usable Camera
  app. Months.

### 10.14 Sensors (rotation, proximity, light)

- Hardware plan in `docs/SENSORS-rain.md` (ADSP SSC, QMI service 400). Unchanged.
- iOS side is solved elsewhere [web]: Scion publishes an IOHIDEventService on vendor page `0xFF00`
  (usage 3 accelerometer, 9 gyroscope) and injects `o.dylib` into backboardd to replace
  `CMDeviceOrientationManager` methods, because the iPhone X normally gets motion from its coprocessor.
- Workaround to unblock rotation now: a fake accelerometer service driven by a boot-arg or the volume
  keys, to prove the iOS half before the ADSP half. Confidence **medium**.

### 10.15 Location (GPS)

- Modem side: QMI LOC (service 0x10) over the same QRTR link; `QMI_LOC_START` and position indications
  (needs step 1–2 of 10.7 first, no SIM needed for GPS itself).
- iOS side [web]: Scion patched locationd's `CLGnssDeviceFacade::create` to pick `CLGnssDaemonDevice` and
  feeds it over the `com.apple.gpsd` XPC protobuf, on iOS 16.5 with the same iPhone10,3 identity as ours.
- Warning [web]: fake positions get cached by locationd; clear its cache after tests.
- Confidence **medium**.

### 10.16 Fingerprint and passcode security

- Fingerprint: the fog kernel carries FPC1020 and Goodix `gf_spi` drivers, both "TEE" variants [src]:
  matching runs in a Qualcomm QSEE trusted app, so the CPU never sees templates. Using it needs the
  vendor trustlet and its Android-side protocol. **No** (not medium); Touch ID also needs the SEP.
- Passcode / keychain protection: Scion implemented a software keystore [web]: the passcode is
  stretched with Argon2id, class keys wrapped with RFC 3394 AES key wrap, AppleKeyStore selectors `0x0a`
  and `0x0b` answered, enabled by boot-arg `keystore_real`. Port to our stub 0038. Confidence **medium**.
  It also helps 2 (notifications) and 10.10 (data protection classes).

### 10.17 Installing apps

- Today: decrypted IPAs copied into the root image on a PC.
- Workaround 1 [web: Scion]: `ldid -S` (ad-hoc sign; AMFI is permissive here), copy the `.app` to
  `/Applications`, run `uicache`. Needs ldid and uicache on the phone (Procursus builds) and a shell
  (10.18). Confidence **high**.
- Workaround 2: Sileo with Procursus, as Scion ships; gives a package manager. Confidence **medium**.
- Workaround 3: an AppSync-Unified-style hook loaded into `installd` (through a wrapper like
  `bbd_wrap.c`) so `.ipa` files install from Files/SSH. Confidence **medium**.

### 10.18 USB connection to a computer

- We already have a USB CDC-ECM network link (0075–0077). lavender-ios16 runs **dropbear** SSH over USB
  networking on the same iOS build [web]. Fix: a launchd job for dropbear on the ECM address; then
  `scp`/`sftp`/`rsync` work from any PC (Linux and macOS have ECM drivers built in; Windows 10+ has an NCM driver but
  no built-in ECM one [guess, from Microsoft's UsbNcm docs]). Confidence **high**.
- Finder/iTunes/3uTools want usbmuxd over Apple's own USB protocol. Possible later: lockdownd on TCP
  62078 over the network link plus `netmuxd`/`usbmuxd2` on the PC with a planted pair record [guess].
  Confidence **low-medium**.

### 10.19 Updates and backup

- Updates: reflash `userdata` and `boot_a`, or, with SSH (10.18), `rsync` changed files only.
- Backup: `rsync -a` of `/var/mobile` over SSH, or `tar` piped over SSH. Confidence **high** once SSH works.

### 10.20 Apple ID, iCloud, App Store, push, iMessage, FaceTime, Siri

- Not possible on a hacktivated phone: all need Apple's activation record or FairPlay [web, every
  hacktivation port]. Local notifications work once section 2 is fixed; apps come from 10.17.
- Siri and dictation also need the mic (10.8). On-device dictation exists for some languages on iOS 16
  with a downloaded model, which needs Apple's servers to download [guess]. **No**.


## Sources

- ROCKNIX: https://github.com/ROCKNIX/distribution/pull/3689
- Linux: `drivers/gpu/drm/msm/adreno/a6xx_gpu.c`, `drivers/soc/qcom/ubwc_config.c`,
  `include/linux/soc/qcom/ubwc.h`, `drivers/bluetooth/btqca.[ch]`, `drivers/bluetooth/hci_qca.c` (master, 2026-12-03)
- freedreno list: https://www.mail-archive.com/freedreno@lists.freedesktop.org/msg29347.html (A610 hbb 13),
  https://www.mail-archive.com/freedreno@lists.freedesktop.org/msg32149.html (SM6115 noubwc question),
  http://www.mail-archive.com/freedreno@lists.freedesktop.org/msg42711.html (SSoT UBWC config)
- bluez: https://github.com/bluez/bluetooth-next/pull/975 (WCN3950 NVM baud byte), /pull/1018, /pull/1011,
  http://www.mail-archive.com/phone-devel@vger.kernel.org/msg01484.html (WCN3950 power-off)
- QcaBluetooth: https://github.com/witheredAd/QcaBluetooth (README, `native-ios27.md`, `src/qbt_core.c`)
- Scion: https://github.com/Scion-Project/hackios-xnu-kernel/pull/171, /pull/175, https://github.com/Scion-Project/scion-kernel/pull/275
- z3sios: https://github.com/N1709/z3sios (README, `docs/plans/06-wireless.md`)
- ios-sweet: https://github.com/dipa-studio/ios-sweet/blob/main/NOTES.md (the middle third was read only as a summary)
- AppleKeyStore (old numbering): https://github.com/nabla-c0d3/iphone-dataprotection/blob/master/ramdisk_tools/AppleKeyStore.h
- Notifications store: https://github.com/callstack/agent-device/issues/4668, https://github.com/h2nology/quiesco/issues/113,
  https://newly.app/guides/push-notification-permission-prompt
- Resolution: https://piunikaweb.com/2019/12/09/change-screen-resolution-older-a12-iphone-jailbreak-tweak/
- lavender-ios16 (Redmi Note 7, iOS 16.7.16): https://github.com/drinksomewarmwater/lavender-ios16 (README, `tools/posterboard-preview.m`, `docs/HARDWARE.md`)
- AdrenoMetal: https://github.com/UniXNU/AdrenoMetal (README, PRs 74, 75, 77, 80, 84)
- Scion iOS 27: https://github.com/Scion-Project/scion-kernel (README, `docs/ios27/INSTALL-S9.md`, `EIGHT-CORES.md`), PRs 255, 256, 316
- PosterBoard on the iOS 16 simulator: https://developer.apple.com/forums/thread/711121, https://developer.apple.com/forums/thread/711103
- ios-sweet issue 5 (Safari blank = no network): https://github.com/albrans1bas-beep/ios-sweet/issues/5
- Linux `drivers/clk/qcom/clk-smd-rpm.c`, `include/linux/soc/qcom/smd-rpm.h` (BIMC request format)
- Linux `arch/arm64/boot/dts/qcom/sm6115.dtsi` (idle states), `qrb4210-rb2.dts` (audio card), `drivers/net/ipa/ipa_main.c` (IPA v4.2 = sc7180), `drivers/usb/typec/wusb3801.c` (master, 2026-12-03)
- Fog/rain Android kernel: https://github.com/r0ddty/kernel_xiaomi_fog (`arch/arm64/boot/dts/vendor/qcom/rain.dtsi`, `techpack/camera`, `drivers/usb/typec/wusb3801x`, `drivers/input/fingerprint`, `drivers/input/touchscreen/nt36525b_spi`); postmarketOS: https://wiki.postmarketos.org/wiki/Xiaomi_Redmi_10C_(xiaomi-fog)
- QCM2290 CAMSS (Spectra 340, TFE/CSID 340): https://lwn.net/Articles/1018052/; Shikra reusing it: https://lkml.rescloud.iu.edu/hypermail/linux/kernel/2606.1/01366.html
- MIUI camera for fog (vendor camera blobs): https://awesome.ecosyste.ms/projects/github.com%2Fokineadev%2Fmiui-camera-fog
- topaz-woa SIM/LTE notes: `docs/P9_sim.md` in that project (QMI over QRTR, IPA blocker)
- Scion (camera vendor hook, SweetHIDSensors, locationd/gpsd, software keystore, scion-celld, Sileo/ldid/uicache, sweetc2 idle): https://github.com/Scion-Project
- hostap SAE: https://w1.fi/cgit/hostap/tree/src/common/sae.c; ath10k peer assoc: Linux `drivers/net/wireless/ath/ath10k/mac.c`

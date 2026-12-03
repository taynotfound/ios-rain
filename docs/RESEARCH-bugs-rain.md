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

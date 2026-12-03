# FAQ

Questions people asked under the Reddit posts and in messages, answered in one place.
For the full list of what works, see the [README](README.md); for what is missing, the [roadmap](ROADMAP-rain.md).

## Getting help

**I'm happy to help.** Please ask in public, in [my Discord server](https://discord.gg/GeYbxZ5QfW) or under the Reddit posts, so the answer helps
the next person too. Please **don't send Discord DMs**, and please don't chase me if I don't answer
straight away: this is a hobby and I may just be busy.

What makes a question easy to answer:

- Your phone model and what it says in fastboot (`fastboot getvar product`).
- What you tried, and what happened (a photo of the screen or the log).
- What you need from me, in one sentence.

## Is there a ROM I can install?

**No.** There is no ROM, no download and no installer. This is a developer project. Getting it onto a
phone means:

- A **Xiaomi Redmi 10C** (`rain`/`fog`, Snapdragon 680) with an **unlocked bootloader**.
- Building the kernel (GitHub Actions or a Mac with Xcode) and the boot image yourself.
- Downloading Apple's iPhone X IPSW yourself (iOS is Apple's and is not shared here) and building the
  root image from it.
- **Erasing Android's user data:** iOS goes into the `userdata` partition.
- Reading kernel logs when something goes wrong.

The steps are in the README under [Building and booting](README.md#building-and-booting). If those steps
don't make sense yet, wait: today the result isn't worth losing your Android setup for.

## "Claude doesn't see my phone"

Claude on the website or in the phone app runs in the cloud and cannot see anything plugged into your
computer. It needs to run **on the computer the phone is connected to**: Claude Code in a terminal or the
Claude desktop app, with `adb` and `fastboot` installed there.

"Clone" means copying this project to that computer:

```bash
git clone https://github.com/taynotfound/ios-rain.git
```

Then start Claude Code inside the `ios-rain` folder and ask it to read `AGENTS.md` and `PORTING-rain.md`
first. Check that `fastboot devices` lists the phone before asking Claude to flash anything.

## Does the SIM work? Calls, SMS, mobile data?

**No, not yet.** Cellular isn't started, and my phone has lost its SIM tray, so I can't test it right now.
It's not ruled out, but it's huge work: iOS doesn't know how to talk to a Qualcomm modem, so
SIM, network, data, SMS and call services would have to be written from scratch. If you have a tray and
want to help, the [roadmap](ROADMAP-rain.md#6-cellular) lists what's needed and [CONTRIBUTING.md](CONTRIBUTING.md) how to join.

## Will you port this to my phone?

**No.** I can only test on the Redmi 10C (`rain`). If you want it on another phone: GLHF (good luck, have fun), and you're
welcome to do it here in your own branch ([CONTRIBUTING.md](CONTRIBUTING.md)). The [porting log](PORTING-rain.md)
and [ios-topaz](https://github.com/MakrSas/ios-topaz) show how it was done, but I can't debug a phone I don't have.

## Does charging work?

**Yes.** On a wall charger it charges at full speed; on a PC port at 500 mA. iOS shows the battery
percentage. The phone never sleeps yet, so the battery drains faster than on Android.

## Can I install Android apps, or WhatsApp?

- **Android apps (Poweramp and so on): no, never.** This is iOS; Android apps can't run on it.
- **iOS apps:** only as an already-decrypted `.ipa` that you install yourself. App Store downloads are
  encrypted for real iPhones, and that part of iOS is switched off here. Some apps run this way (a Discord
  client and YouTube are on my home screen), many haven't been tried.
- **WhatsApp:** not tested. Signing up needs a phone number that gets an SMS, and notifications are broken
  right now, so don't count on it.

## Can I run modded apps?

If you have a decrypted `.ipa`, probably: they install the same way as any other app. Not tested.

## Can I use it as my daily phone?

**No.** Honest estimate: about [24 % of a daily phone](ROADMAP-rain.md#the-honest-number), and never
more than about 90 %: there will be no iCloud, App Store or iMessage. It boots, draws the interface, takes
touch, plays sound and joins Wi-Fi, but there are no calls, camera, Bluetooth, microphone or sleep, and the
picture glitches.

## Camera, touchscreen, sound, headphone jack?

| | State |
| --- | --- |
| Touchscreen | Works |
| Speaker | Works |
| Camera | Not started |
| Headphone jack | Not tried. The microphone and headset paths are not ported yet |
| Microphone | Not started |
| External USB DAC | Not supported (USB accessories aren't ported) |

## My touchscreen controller was replaced with a different chip. Can you support it?

The touch driver is written for the **Novatek NT36525B** that sits behind the BOE panel. Xiaomi's own
firmware knows three panel and touch combinations for this phone:

| Panel | Touch chip | State |
| --- | --- | --- |
| BOE | Novatek NT36525B | Works |
| Helitai | Novatek NT36528 | Not tried. Close relative; needs its own firmware file (`novatek_ts_hlt_fw.bin`) and testing |
| Xinli | FocalTech FT8006S | Needs a new driver |

A chip outside this list needs a new driver. First find out which chip you have: in Android, run
`adb shell dmesg | grep -i -E "nvt|novatek|focal|fts"` and post the output with your question.
If your phone is a **Realme** and not a Redmi, it is a different phone and is not supported.

## For porters: the GPU zap shader (PAS 13) and TrustZone

People porting to the same chip asked how the A610 zap shader gets loaded here.
`PIL_INIT_IMAGE` returning `SCM_INTERRUPTED` forever, or failing at once with an SHM bridge, was the
report. What this kernel does, taken from the code (patch `0901`, rain's region in `0986`):

1. **Power the GPU first, before any TrustZone call.** GPLL0 to the GPU clock controller, the GPU bus
   clocks, CX GDSC and its clocks, the SMMU vote, GX GDSC and gfx3d.
2. `PIL_SHUTDOWN(13)`, result ignored.
3. `PIL_INIT_IMAGE(13, metadata_pa)`, arginfo `0x82`. The `.mdt` (at most one page) is copied into a
   physically contiguous buffer that **XNU's VM does not manage**: the GPU pool, today at `0x80000000`,
   with the kernel's own RAM starting at `0xA0000000`. Mapped write-combined.
4. `PIL_MEM_SETUP(13, 0x56615000, size)`. `0x56615000` is rain's `pil_gpu_mem` (the Redmi Note 12 uses
   `0x55B15000`). Copy the `.b02` segment there.
5. `PIL_AUTH_RESET(13)`.

**Resume loop:** while `x0 == 1` (interrupted), call again with `x0 = 1`, `x1` = the original arginfo,
`x2`–`x4` = the original arguments, `x5 = 0`, **`x6` = the session value from the latest response**
(not the first one: it's re-read every round), `x7 = 0`. The loop is capped at 100 000 rounds.

**SHM bridge:** never used here. No `SHM_BRIDGE_ENABLE` or `CREATE` call. `auth_and_reset` returns 0/0.

**Firmware:** `a610_zap.mdt`, `a610_zap.b02` and `a630_sqe.fw` from the phone's own stock vendor image
(MIUI Global V14.0.9.0), on stock bootloader and TrustZone. If yours behaves differently, compare those
versions first. A different TrustZone or hypervisor build is a guess, not a checked cause.

## Where do the photos on this site come from?

They're from my own phone, taken during bring-up. The [Photos](#photos) tab has them in order, with what each one shows.

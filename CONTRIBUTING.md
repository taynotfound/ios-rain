# Contributing

Help is welcome. This is a hobby project and I can only test on **one phone: my own Redmi 10C (`rain`)**.
Everything below follows from that.

## You have a Redmi 10C

The most useful help there is. A second `rain` means a second set of eyes on every test image.

- **Test images.** Boot a test kernel with `fastboot boot` (nothing is written) and report what you see:
  a photo of the screen, or the USB live log (`sweetusb=2`, see the [README](README.md)).
- **Cellular.** My phone has lost its SIM tray. If yours has one, you are the person who can test the
  modem work in [roadmap item 6](ROADMAP-rain.md#6-cellular).
- **Different touch controller or panel.** Some units ship other chips. Tell me which (`fastboot getvar
  product` and the panel name from the console) before trying anything.

Read the warning in the README first: installing iOS erases Android's user data.

## You have another phone

Welcome, in **your own branch** of this repository (or your own fork), named after the device codename,
for example `topaz` or `sweet`. Keep the `rain` branch for the Redmi 10C.

- Start from the closest upstream: [ios-topaz](https://github.com/MakrSas/ios-topaz) (SM6225) or
  [ios-sweet](https://github.com/dipa-studio/ios-sweet) (SM7150).
- Keep your own porting log (`PORTING-<codename>.md`), like [PORTING-rain.md](PORTING-rain.md).
- Fixes that are not device specific (GPU user space, iOS-side workarounds) are welcome back in `rain`
  as a pull request.

I can't debug a phone I don't have. Questions about other devices are best asked in the Discord server,
where other porters can answer.

## You know XNU, Qualcomm, Mesa or iOS internals

Pick an item from the [roadmap](ROADMAP-rain.md) or an open lead in the
[research notes](docs/RESEARCH-bugs-rain.md). The most wanted right now:

1. The cause of the black/garbled lines (Adreno 610, UBWC, display timing).
2. The notification permission loop (AppleKeyStore selectors 8 and 32).
3. Sleep: CPU idle and panel off while locked.
4. Bluetooth (WCN3950 over UART, iOS expects Broadcom).

## You can't code or test

You can still help: this project costs real money. AI tokens for the porting work, replacement parts for
the phone, electricity for builds and test runs. [Support it on Ko-fi](https://ko-fi.com/taygotkofi).
Telling others about it helps too.

## How to send work

- **Pull request** against `rain` (or your device branch). Kernel changes go in as numbered patches in
  `xnu/patches/` (next free number after the newest file); CI builds them (`xnu.yml`).
- **Test reports** and ideas: in [the Discord server](https://discord.gg/GeYbxZ5QfW) or a GitHub issue.
  Please not in Discord DMs.
- Say what you saw and what you guess, separately. The porting log keeps the two apart, too.

## Please don't commit

- Apple files (IPSWs, firmware, root images, decrypted apps). iOS is Apple's and is not distributed here.
- Device dumps, serial numbers, IMEIs, partition backups.
- Photos with personal information visible. Strip metadata from photos.

## Licence

Your contributions are under the licences listed in [CREDITS.md](CREDITS.md) for the part you change.

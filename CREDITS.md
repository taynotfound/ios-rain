# Credits and licences

## This fork: Redmi 10C (`rain`)

This repository is a fork of **[MakrSas/ios-topaz](https://github.com/MakrSas/ios-topaz)** (forked at
`e477291`), which runs the same software on the Redmi Note 12 4G. ios-topaz is itself a port of
**[dipa-studio/ios-sweet](https://github.com/dipa-studio/ios-sweet)**. Everything below is their
credits text, unchanged; where it says "here" or "our changes for topaz" it means ios-topaz.
The Redmi 10C work (kernel patches `0960` and up, `build-rain/`, `PORTING-rain.md`) follows the
licences of the files it changes: APSL 2.0 for the XNU patches. The Novatek touch code follows
Xiaomi's published GPL-2.0 kernel driver (`nt36xxx`) as a hardware reference.

`userland/gpu/mkeagl.py`, `userland/gpu/eagl_slots.txt` and the recipe in `userland/gpu/build.sh` come from
HakiOS's `userland/` (<https://github.com/oosexgang/hakios-xnu-kernel>, MIT, Copyright (c) 2025-2026 the
HakiOS authors); upstream ios-topaz built its GPU user space with a private script.

`xnu/patches/1031-*` (GPU fence/free safety, surface size bound, Wi-Fi MAC on the `wlan` node) is adapted
from the Redmi Note 11 (spes) port **[duceboy/iosv2](https://github.com/duceboy/iosv2)**, patches
`0170`–`0172`, which in turn adapt HakiOS kernel commits `80f5042` and `7822f30`
(<https://github.com/oosexgang/hakios-xnu-kernel>, APSL 2.0).

## HackiOS (OOSEX GANG)

Much of the GPU, display, audio, Wi-Fi glue and sandbox work here started from **HackiOS**, which
boots XNU and the iOS 16.5 user space on the POCO X5 Pro (redwood):

- kernel: <https://github.com/oosexgang/hackios-xnu-kernel> — Apple Public Source License 2.0
- user space: <https://github.com/oosexgang/hackios-xnu-userland> — MIT License, Copyright (c) 2026 OOSEX GANG

Until HackiOS published its source (2026-10-22) these parts were kept in a private tree; they are
now here, with our changes for the Redmi Note 12 4G (topaz, SM6225 / Adreno 610).

### Kernel patches derived from HackiOS (APSL 2.0)

`xnu/patches/0900-*` and `0901-*` … `0947-*` contain, adapted and modified for topaz:
`RedwoodGPU.cpp` (msm-style GPU client), the `MiniIOMobileFramebuffer` presentation ideas
(SwapEnd handed to a presenter thread, vsync notification layout), `redwood_apple80211` /
`redwood_sta` / `redwood_net` (Apple80211 for wifid), the `/dev/redwood-audio` interface, the
minisandbox container path, and `kern.exec_inject`. Like XNU itself, these files are under the
APSL 2.0; every patch records what we changed in its commit message.

### User space derived from HackiOS (MIT)

`userland/gpu/eagl.c`, `userland/gpu/gl_osmesa.c`, `userland/gpu/inject.c`,
`userland/mesa/*` (freedreno Darwin patches, `redwood-drm`) and `userland/audio/*`
(the RedwoodAudio HAL plug-in) are based on HackiOS user space:

```
MIT License

Copyright (c) 2026 OOSEX GANG

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Others

- **ios-sweet** (dipa-studio): the XNU port this tree is built on.
- **Mesa / freedreno**: the OpenGL ES driver for the Adreno.
- **blacktop/darwin-xnu-build**: the XNU build scripts.
- **Font Awesome Free 6.7.2** (website icons, `site/vendor/fa/`): icons CC BY 4.0, fonts SIL OFL 1.1, code MIT.
- **marked** (website Markdown renderer, `site/vendor/marked.min.js`): MIT.

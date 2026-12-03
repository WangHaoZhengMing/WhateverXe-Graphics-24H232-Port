WhateverXe 0.8.7 + Graphics 0.4.6 local port for macOS 15.8.2 (24H232).

Updated vendored WhateverXe to upstream 9092eb48c4865df1136d5f472339ae5c8c735e5c (0.8.7) and WhateverXe-Graphics to v0.4.6.
Upstream 0.8.7 and Graphics 0.4.6 now include:
- native Display13 Combo eDP boot-handoff port qualification (`display13SSTPort` mode <= 1);
- signed Metal POSH command-buffer leak fix, stencil texture-view fix, MPS vector fix, and counter-set lifetime fix;
- standalone VA pixel/color conversion via Metal and factory rejection for standalone VPP contexts, plus TGL low-latency H.264 fixes.

Local customizations retained on top of 0.8.7 + 0.4.6:
- 2% PWM brightness floor (1311/65535) for Display13 PWM panels (leaving AUX panels untouched);
- runtime kernel `_cs_validate_page` safety guard for the 3 remaining unguarded `VphalRenderer` Vebox (`0x910`) null-pointer dereferences in `AppleIntelTGLGraphicsVADriver` (pages `0x130000`, `0x131000`, `0x133000`, `WEXLocalVaVppFixReady` / `WEXLocalVaVppFixLive`), preserving on-disk Mod signatures without `amfi=0x80`;
- optional ControlCenter preference workaround (`METAL_ERROR_MODE=5`).

Graphics 0.4.6 payloads remain upstream originals. Update both the EFI plugin (`WhateverXe.kext`) and Graphics package together, then reboot.

The pkg installs graphics components and stages the custom plugin under /Library/Application Support/WhateverXe-Port. It does not overwrite EFI automatically. Read README before installation. Other GPUs/panels are not hardware validated. Installer container is unsigned.

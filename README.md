# WhateverXe Graphics 0.4.6 — 本地移植包

本目录包含基于上游 WhateverXe 0.8.7（`9092eb48c4865df1136d5f472339ae5c8c735e5c`）的完整源码和本地修复。MacKernelSDK、Lilu 和官方 Graphics 0.4.6 pkg 由 bootstrap 下载并校验。**实际修改的是 WhateverXe 插件；Graphics 中的 Apple 图形二进制磁盘文件保持原样，并非重新开源或重新编译 Apple 驱动。**

## 适用范围

仅针对 macOS 15.8.2 build 24H232。旧版组合在 i7-13700H / A7A0 / 1920×1200 eDP 上已验证图形加速和 Metal 2；本次升级组合需重启后重新验证。其他电脑的面板、电源、接口可能不同，不能保证兼容。pkg 会限制系统版本；硬件条件继续由驱动检查。

## 上游整合与本地修改

### 已由上游正式整合 / 替代（不再保留旧补丁）

1. **24H232 固定调用偏移补丁**：由上游指令解码及调用目标检查接替。
2. **早期 eDP 内屏启动接管（Combo 端口 `mode <= 1`）**：上游 WhateverXe 0.8.6/0.8.7 已在 `XE::display13SSTPort` 中原生允许 Combo 端口在 `setPortMode` 前 `mode <= 1`，移除原先的 `display13BootPanelPort` 临时补丁与诊断。
3. **Metal POSH Command Buffer 内存泄漏（上游 #47，`AppleIntelTGLGraphicsMTLDriver`）**：上游 WhateverXe-Graphics 0.4.2–0.4.6 已在签名载荷内直接修复，同时还包含深度/模板采样视图、MPS 向量转换、CounterSet 生命周期以及 TGL 低延迟 H.264 编码等修复，因此移除原先对 `AppleIntelTGLGraphicsMTLDriver` 的运行时页补丁。

### 本版本保留的本地修改

1. **PWM 最低亮度下限 1311/65535（约 2% PWM）**：在 `XE::display13PanelBrightness` 的 PWM 分支保留 2% 最低可见亮度下限（VESA AUX 背光面板与熄屏电源路径保持独立）。
2. **内核态运行时内存页补丁（`XeVaVpp`，挂钩 `_cs_validate_page`）**：在签名哈希校验通过后，将 `AppleIntelTGLGraphicsVADriver` 中 `VphalRenderer` 仍未判空的 3 处 Vebox 渲染组件（`0x910`）访问点（页 `0x130000` 偏移 `0x130ea0`、页 `0x131000` 偏移 `0x131d42`、页 `0x133000` 偏移 `0x1336f3`）在内存中修正（诊断属性：`WEXLocalVaVppFixReady` / `WEXLocalVaVppFixLive`）。虽然 Graphics 0.4.6 已在工厂拦截独立 VPP（`config+0x14 == 0`）并改走 Metal 管线，但编码器缩放等路径（`config+0x14 != 0`）仍可能进入这 3 处位置。本补丁完整保留磁盘文件原始 Mod 签名链，无需 `amfi=0x80`。
3. **可选控制中心绕行脚本**：`METAL_ERROR_MODE=5`；这是用户偏好设置，不是 Metal 驱动修复，不自动全局应用。

## 在另一台机器安装

先备份该机器 EFI，准备可用的恢复启动方式。不要复制本机完整 config.plist。

1. 在本目录执行 `bash tools/install-efi.sh /Volumes/你的EFI分区/EFI/OC`，或手动复制 `artifacts/WhateverXe.kext`。脚本只备份和复制插件，不自动修改 config.plist。
2. 在该机 OpenCore 的 `Kernel/Add` 中启用 `WhateverXe.kext`（在 Lilu 之后），启用 `AMFIAnchor` + `AMFIAnchorInjector.kext`（或兼容 Mod CA 链的 `AMFIPass 1.4.1 Mod`），禁用 WhateverGreen。`csr-active-config` 使用 Data `03080000`；`boot-args` 添加 `-allow3d -disablegfxfirmware`。
3. DVMT 建议 BIOS 预分配 96 MB；只有固定 60 MB 时才添加 `-igfxdvmt`，并在实际 iGPU PCI 路径加入 Data：`framebuffer-patch-enable=01000000`、`framebuffer-stolenmem=0000C003`。不要对其他显存布局照搬。
4. 从该 EFI 启动 macOS 后安装 `target` 中的 pkg，重启。pkg 保留官方图形安装流程，另把本地插件和说明放到 `/Library/Application Support/WhateverXe-Port`。**pkg 不自动挂载/改写 EFI，也不替你启用插件。**
5. 如控制中心出现已确认的 `Target device architecture is nil` 崩溃，以登录用户运行 `bash tools/controlcenter-workaround.sh`。撤销：`defaults delete com.apple.controlcenter METAL_ERROR_MODE`，然后重启控制中心。

从旧版升级时，应同时更新本项目 EFI 插件和 Graphics 0.4.6，避免新旧组件混用。

## 构建

需要 Apple Command Line Tools、Python 3.9+。在本目录运行：

```
python3 tools/build.py --rebuild
```

重新编译插件、运行测试并打包到 `target`。仅重打包现有 `artifacts`：`python3 tools/build.py`。

安装包容器未签名/未公证；原始图形 payload 签名不变，本地 EFI 插件未签名。不要用自行编译的 `AppleIntelTGLCompat` 替换原始签名组件。

## 验证与回退

运行全量 CPU 回归测试（含 PWM 最低亮度与 VA VPP 运行时页补丁合约回归）以及本机 24H232 真实内核 `sequoia_pmap` 校验。测试不等于重启后或其他机器的硬件验证。原始工程 LICENSE.txt 及依赖许可证保留在 `source`。图形 payload 的权利归原权利人；本目录没有 Apple 驱动源码。

EFI 回退：从 `install-efi.sh` 产生的桌面备份恢复 `WhateverXe.kext` 和需要恢复的配置。Graphics 卸载使用上游工具 https://github.com/b00t0x/WhateverXe-Graphics 。

上游：https://github.com/b00t0x/WhateverXe （`0.8.7`）、https://github.com/b00t0x/WhateverXe-Graphics （`v0.4.6`）。

## GitHub 构建和发布

首次从 GitHub 克隆后，先运行 `python3 tools/bootstrap.py`，下载校验固定版本的依赖，再运行 `python3 tools/build.py --rebuild`。

`target`、`artifacts`、上游二进制 pkg 和编译依赖不提交 Git。Actions 使用 Intel macOS runner 构建及测试；推送 `v*` 标签会自动将 pkg 和 `SHA256SUMS` 上传到 GitHub Release。`main` 分支和手动触发只生成 Actions 构建产物。

这是独立的本地移植项目，不是上游官方版本。保留了 `source/WhateverXe` 中的上游版权和许可证。

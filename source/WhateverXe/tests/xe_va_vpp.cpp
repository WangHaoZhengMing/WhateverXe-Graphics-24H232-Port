// Copyright (c) 2026 local port contributors. BSD-3-Clause.
#include "kern_xe_va_vpp.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>

int main() {
    using namespace XeVaVpp;

    // 1. Offset, validation and taint gates.
    for (uint64_t offset : {VaPreparePageOffset, VaPrimaryPageOffset, VaPropertyPageOffset}) {
        assert(vaPageOffset(offset));
        assert(eligibleVaPage(offset, 1, 0));
        assert(eligibleVaPage(offset, 3, 0));
        assert(!eligibleVaPage(offset, 0, 0));
        assert(!eligibleVaPage(offset, 1, 1));
    }
    assert(!vaPageOffset(0x7E000ULL));
    assert(!eligibleVaPage(0x132000ULL, 1, 0));

    // 2. Exact path admission across root firmlink and Data mount, rejecting siblings/copies.
    assert(!vaTargetPath(nullptr));
    assert(vaTargetPath(
        "/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsVADriver"));
    assert(vaTargetPath(
        "/System/Volumes/Data/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsVADriver"));
    for (const char *rejected : {
        "",
        "/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/TGLVA",
        "/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/P",
        "/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsVADriver.bak",
        "/Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsMTLDriver",
        "/tmp/AppleIntelTGLGraphicsVADriver",
    }) {
        assert(!vaTargetPath(rejected));
    }

    // 3. Exact instruction signature verification and runtime patch application.
    struct VaCase {
        uint64_t pageOffset;
        size_t siteOffset;
        const uint8_t *expected;
        size_t expectedSize;
    } vaCases[] {
        {VaPreparePageOffset, VaPrepareSiteOffsetInPage, ExpectedVaPrepareSite, sizeof(ExpectedVaPrepareSite)},
        {VaPrimaryPageOffset, VaPrimarySiteOffsetInPage, ExpectedVaPrimarySite, sizeof(ExpectedVaPrimarySite)},
        {VaPropertyPageOffset, VaPropertySiteOffsetInPage, ExpectedVaPropertySite, sizeof(ExpectedVaPropertySite)},
    };
    for (const auto &c : vaCases) {
        std::array<uint8_t, PageBytes> vaPage {};
        assert(!matchesVaUnpatchedSite(c.pageOffset, nullptr));
        assert(!matchesVaPatchedSite(c.pageOffset, nullptr));
        assert(!matchesVaUnpatchedSite(c.pageOffset, vaPage.data()));
        assert(!matchesVaPatchedSite(c.pageOffset, vaPage.data()));

        std::memcpy(vaPage.data() + c.siteOffset, c.expected, c.expectedSize);
        assert(matchesVaUnpatchedSite(c.pageOffset, vaPage.data()));
        assert(!matchesVaPatchedSite(c.pageOffset, vaPage.data()));
        assert(!matchesVaUnpatchedSite(c.pageOffset, vaPage.data(), c.siteOffset + c.expectedSize - 1));

        for (size_t i = 0; i < c.expectedSize; ++i) {
            vaPage[c.siteOffset + i] ^= 0x01U;
            assert(!matchesVaUnpatchedSite(c.pageOffset, vaPage.data()));
            vaPage[c.siteOffset + i] ^= 0x01U;
        }

        applyVaSitePatch(c.pageOffset, vaPage.data());
        assert(!matchesVaUnpatchedSite(c.pageOffset, vaPage.data()));
        assert(matchesVaPatchedSite(c.pageOffset, vaPage.data()));
    }

    // 4. If installed on host, verify real VA driver pages match unpatched (disk) or patched (UBC).
    std::ifstream hostVaDriver(
        "/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsVADriver",
        std::ios::binary);
    if (hostVaDriver.good()) {
        for (const auto &c : vaCases) {
            std::array<uint8_t, PageBytes> realVaPage {};
            hostVaDriver.seekg(static_cast<std::streamoff>(c.pageOffset));
            hostVaDriver.read(reinterpret_cast<char *>(realVaPage.data()), static_cast<std::streamsize>(realVaPage.size()));
            assert(hostVaDriver.gcount() == static_cast<std::streamsize>(realVaPage.size()));
            assert(matchesVaUnpatchedSite(c.pageOffset, realVaPage.data()) ||
                matchesVaPatchedSite(c.pageOffset, realVaPage.data()));
            applyVaSitePatch(c.pageOffset, realVaPage.data());
            assert(matchesVaPatchedSite(c.pageOffset, realVaPage.data()));
        }
    }

    std::puts("PASS: VA VPP runtime page patch contracts verified");
    return 0;
}

// Copyright (c) 2026 local port contributors. BSD-3-Clause.
#include "kern_xe_metal_leak.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>

int main() {
    using namespace XeMetalLeak;

    // 1. Offset, validation and taint gates.
    assert(eligiblePage(0x7E000ULL, 1, 0));
    assert(eligiblePage(0x7E000ULL, 3, 0));
    assert(!eligiblePage(0x7D000ULL, 1, 0));
    assert(!eligiblePage(0x7F000ULL, 1, 0));
    assert(!eligiblePage(0x7E000ULL, 0, 0));
    assert(!eligiblePage(0x7E000ULL, 1, 1));

    // 2. Exact path admission across root firmlink and Data mount, rejecting siblings/copies.
    assert(!targetPath(nullptr));
    assert(targetPath(
        "/Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsMTLDriver"));
    assert(targetPath(
        "/System/Volumes/Data/Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsMTLDriver"));
    for (const char *rejected : {
        "",
        "/Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/impostor.dylib",
        "/Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/descriptor.dylib",
        "/Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsMTLDriver.bak",
        "/tmp/AppleIntelTGLGraphicsMTLDriver",
        "/System/Volumes/Data/tmp/AppleIntelTGLGraphicsMTLDriver",
    }) {
        assert(!targetPath(rejected));
    }

    // 3. Exact 43-byte instruction signature verification and 2-byte NOP replacement.
    std::array<uint8_t, PageBytes> page {};
    assert(!matchesUnpatchedSite(nullptr));
    assert(!matchesPatchedSite(nullptr));
    assert(!matchesUnpatchedSite(page.data()));
    assert(!matchesPatchedSite(page.data()));

    std::memcpy(page.data() + SiteOffsetInPage, ExpectedSite, sizeof(ExpectedSite));
    assert(matchesUnpatchedSite(page.data()));
    assert(!matchesPatchedSite(page.data()));
    assert(!matchesUnpatchedSite(page.data(), SiteOffsetInPage + sizeof(ExpectedSite) - 1));

    for (size_t i = 0; i < sizeof(ExpectedSite); ++i) {
        page[SiteOffsetInPage + i] ^= 0x01U;
        assert(!matchesUnpatchedSite(page.data()));
        page[SiteOffsetInPage + i] ^= 0x01U;
    }

    applySitePatch(page.data());
    assert(!matchesUnpatchedSite(page.data()));
    assert(matchesPatchedSite(page.data()));
    assert(page[0xD87] == 0x90 && page[0xD88] == 0x90);
    // Surrounding instructions (cmpb before, callq __ZdlPv after) remain untouched.
    assert(page[0xD86] == 0x00 && page[0xD89] == 0xE8);

    // 4. If installed on host, verify the real driver page at 0x7E000 matches (unpatched on disk or already patched in UBC).
    std::ifstream hostDriver(
        "/Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsMTLDriver",
        std::ios::binary);
    if (hostDriver.good()) {
        std::array<uint8_t, PageBytes> realPage {};
        hostDriver.seekg(static_cast<std::streamoff>(TargetPageOffset));
        hostDriver.read(reinterpret_cast<char *>(realPage.data()), static_cast<std::streamsize>(realPage.size()));
        assert(hostDriver.gcount() == static_cast<std::streamsize>(realPage.size()));
        assert(matchesUnpatchedSite(realPage.data()) || matchesPatchedSite(realPage.data()));
        applySitePatch(realPage.data());
        assert(matchesPatchedSite(realPage.data()));
    }

    // 5. VA VPP null-render-component runtime page patch contracts (pages 0x130000, 0x131000, 0x133000).
    for (uint64_t offset : {VaPreparePageOffset, VaPrimaryPageOffset, VaPropertyPageOffset}) {
        assert(vaPageOffset(offset));
        assert(eligibleVaPage(offset, 1, 0));
        assert(!eligibleVaPage(offset, 0, 0));
        assert(!eligibleVaPage(offset, 1, 1));
    }
    assert(!vaPageOffset(TargetPageOffset));
    assert(!eligibleVaPage(0x132000ULL, 1, 0));

    assert(!vaTargetPath(nullptr));
    assert(vaTargetPath(
        "/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsVADriver"));
    assert(vaTargetPath(
        "/System/Volumes/Data/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsVADriver"));
    for (const char *rejected : {
        "",
        "/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/TGLVA",
        "/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsVADriver.bak",
        "/Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsMTLDriver",
        "/tmp/AppleIntelTGLGraphicsVADriver",
    }) {
        assert(!vaTargetPath(rejected));
    }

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

    std::puts("PASS: Metal POSH command-buffer leak + VA VPP runtime page patch contracts verified");
    return 0;
}

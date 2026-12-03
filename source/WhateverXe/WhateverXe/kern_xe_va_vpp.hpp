// Copyright (c) 2026 local port contributors. BSD-3-Clause.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

class KernelPatcher;

namespace XeVaVpp {

void processKernel(KernelPatcher &p);

constexpr size_t PageBytes = 0x1000U;

// AppleIntelTGLGraphicsVADriver 16.0.32 (retained in Graphics 0.4.6 Sequoia):
// VphalRendererG12::AllocateRenderComponents (0x1b1bc0) allocates only Composite (0x920)
// and leaves Vebox slots 0x910/0x918 null. While Graphics 0.4.6 rejects standalone 0x800
// VPP contexts in the factory (config+0x14 == 0), codec scaler paths (config+0x14 != 0)
// still reach these three unguarded 0x910 dereferences in VphalRenderer:
// 1. 0x130ea0 (page 0x130000): PrepareRender (0x130dc0) calls 0x126520 with rdi = 0x910(%rax,%rdx,8) == NULL.
// 2. 0x131d42 (page 0x131000): RenderPrimaryStream (0x131d10) enters RenderVebox (0x12d280) when SurfType == 2.
// 3. 0x1336f3 (page 0x133000): SetProperty 0x800 helper (0x133690) writes 0x8(%rdi) with rdi = 0x910(%rcx) == NULL.
constexpr uint64_t VaPreparePageOffset = 0x130000ULL;
constexpr size_t VaPrepareSiteOffsetInPage = 0xE6DU;
constexpr size_t VaPreparePatchOffsetInSite = 51U;
constexpr uint8_t ExpectedVaPrepareSite[] {
    0x48, 0x8B, 0xB8, 0x20, 0x09, 0x00, 0x00,       // movq 0x920(%rax), %rdi
    0x48, 0x8B, 0x55, 0xF0,                         // movq -0x10(%rbp), %rdx
    0x48, 0x89, 0xC6,                               // movq %rax, %rsi
    0xE8, 0xA0, 0x56, 0xFF, 0xFF,                   // callq 0x126520
    0x48, 0x8B, 0x45, 0xA0,                         // movq -0x60(%rbp), %rax
    0x8B, 0x88, 0xBC, 0x09, 0x00, 0x00,             // movl 0x9bc(%rax), %ecx
    0x83, 0xC1, 0x00,                               // addl $0x0, %ecx
    0x89, 0xC9,                                     // movl %ecx, %ecx
    0x89, 0xCA,                                     // movl %ecx, %edx
    0x48, 0x8B, 0xBC, 0xD0, 0x10, 0x09, 0x00, 0x00, // movq 0x910(%rax,%rdx,8), %rdi
    0x48, 0x8B, 0x55, 0xF0,                         // movq -0x10(%rbp), %rdx
    0x48, 0x89, 0xC6,                               // movq %rax, %rsi
    0xE8, 0x7B, 0x56, 0xFF, 0xFF                    // callq 0x126520 -> patched to 90 90 90 90 90
};
constexpr uint8_t PatchedVaPrepareBytes[] {0x90, 0x90, 0x90, 0x90, 0x90};
static_assert(sizeof(ExpectedVaPrepareSite) == 56, "exact VphalRenderer::PrepareRender site length");

constexpr uint64_t VaPrimaryPageOffset = 0x131000ULL;
constexpr size_t VaPrimarySiteOffsetInPage = 0xD2FU;
constexpr size_t VaPrimaryPatchOffsetInSite = 19U;
constexpr uint8_t ExpectedVaPrimarySite[] {
    0x48, 0x8B, 0x4D, 0xE8,                         // movq -0x18(%rbp), %rcx
    0x48, 0x8B, 0x49, 0x10,                         // movq 0x10(%rcx), %rcx
    0x83, 0xB9, 0x34, 0x01, 0x00, 0x00, 0x02,       // cmpl $0x2, 0x134(%rcx)
    0x48, 0x89, 0x45, 0xD8,                         // movq %rax, -0x28(%rbp)
    0x0F, 0x85, 0xBC, 0x00, 0x00, 0x00,             // jne 0x131e04 -> patched to 90 E9 BC 00 00 00
    0x48, 0x8B, 0x45, 0xE8,                         // movq -0x18(%rbp), %rax
    0x48, 0x8B, 0x70, 0x38,                         // movq 0x38(%rax), %rsi
    0x48, 0x8B, 0x7D, 0xD8,                         // movq -0x28(%rbp), %rdi
    0xBA, 0x01, 0x00, 0x00, 0x00,                   // movl $0x1, %edx
    0xE8, 0x92, 0xE3, 0xFF, 0xFF,                   // callq 0x1300f0
    0x48, 0x8B, 0x75, 0xF0,                         // movq -0x10(%rbp), %rsi
    0x48, 0x8B, 0x55, 0xE8,                         // movq -0x18(%rbp), %rdx
    0x48, 0x8B, 0x7D, 0xD8,                         // movq -0x28(%rbp), %rdi
    0xE8, 0x11, 0xB5, 0xFF, 0xFF                    // callq 0x12d280
};
constexpr uint8_t PatchedVaPrimaryBytes[] {0x90, 0xE9, 0xBC, 0x00, 0x00, 0x00};
static_assert(sizeof(ExpectedVaPrimarySite) == 64, "exact VphalRenderer::RenderPrimaryStream site length");

constexpr uint64_t VaPropertyPageOffset = 0x133000ULL;
constexpr size_t VaPropertySiteOffsetInPage = 0x6D6U;
constexpr size_t VaPropertyPatchOffsetInSite = 29U;
constexpr uint8_t ExpectedVaPropertySite[] {
    0x48, 0x8B, 0xBA, 0x20, 0x09, 0x00, 0x00,       // movq 0x920(%rdx), %rdi
    0x48, 0x89, 0x4F, 0x08,                         // movq %rcx, 0x8(%rdi)
    0x48, 0x81, 0xC2, 0xB0, 0x2C, 0x00, 0x00,       // addq $0x2cb0, %rdx
    0x48, 0x8B, 0x4D, 0xD8,                         // movq -0x28(%rbp), %rcx
    0x48, 0x8B, 0xB9, 0x10, 0x09, 0x00, 0x00,       // movq 0x910(%rcx), %rdi
    0x48, 0x89, 0x57, 0x08,                         // movq %rdx, 0x8(%rdi) -> patched to 90 90 90 90
    0x8B, 0x45, 0xE4,                               // movl -0x1c(%rbp), %eax
    0x48, 0x83, 0xC4, 0x30,                         // addq $0x30, %rsp
    0x5D                                            // popq %rbp
};
constexpr uint8_t PatchedVaPropertyBytes[] {0x90, 0x90, 0x90, 0x90};
static_assert(sizeof(ExpectedVaPropertySite) == 41, "exact VphalRenderer property 0x800 site length");

struct VaSite {
    uint64_t pageOffset;
    size_t siteOffset;
    const uint8_t *expected;
    size_t expectedSize;
    size_t patchOffset;
    const uint8_t *patched;
    size_t patchedSize;
};

inline const VaSite *findVaSite(uint64_t pageOffset) {
    static constexpr VaSite sites[] {
        {VaPreparePageOffset, VaPrepareSiteOffsetInPage, ExpectedVaPrepareSite, sizeof(ExpectedVaPrepareSite),
            VaPreparePatchOffsetInSite, PatchedVaPrepareBytes, sizeof(PatchedVaPrepareBytes)},
        {VaPrimaryPageOffset, VaPrimarySiteOffsetInPage, ExpectedVaPrimarySite, sizeof(ExpectedVaPrimarySite),
            VaPrimaryPatchOffsetInSite, PatchedVaPrimaryBytes, sizeof(PatchedVaPrimaryBytes)},
        {VaPropertyPageOffset, VaPropertySiteOffsetInPage, ExpectedVaPropertySite, sizeof(ExpectedVaPropertySite),
            VaPropertyPatchOffsetInSite, PatchedVaPropertyBytes, sizeof(PatchedVaPropertyBytes)},
    };
    for (const auto &site : sites) {
        if (site.pageOffset == pageOffset) return &site;
    }
    return nullptr;
}

inline bool vaPageOffset(uint64_t pageOffset) {
    return findVaSite(pageOffset) != nullptr;
}

inline bool eligibleVaPage(uint64_t pageOffset, int validated, int tainted) {
    return vaPageOffset(pageOffset) && validated != 0 && tainted == 0;
}

inline bool vaTargetPath(const char *path) {
    if (!path) return false;
    constexpr const char data[] = "/System/Volumes/Data";
    if (!strncmp(path, data, sizeof(data) - 1)) path += sizeof(data) - 1;
    return !strcmp(path,
        "/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsVADriver");
}

inline bool matchesVaUnpatchedSite(uint64_t pageOffset, const void *page, size_t pageSize = PageBytes) {
    const auto *s = findVaSite(pageOffset);
    if (!s || !page || pageSize < s->siteOffset + s->expectedSize) return false;
    return !memcmp(static_cast<const uint8_t *>(page) + s->siteOffset, s->expected, s->expectedSize);
}

inline bool matchesVaPatchedSite(uint64_t pageOffset, const void *page, size_t pageSize = PageBytes) {
    const auto *s = findVaSite(pageOffset);
    if (!s || !page || pageSize < s->siteOffset + s->expectedSize) return false;
    const auto *bytes = static_cast<const uint8_t *>(page) + s->siteOffset;
    return !memcmp(bytes, s->expected, s->patchOffset) &&
        !memcmp(bytes + s->patchOffset, s->patched, s->patchedSize) &&
        !memcmp(bytes + s->patchOffset + s->patchedSize,
            s->expected + s->patchOffset + s->patchedSize,
            s->expectedSize - s->patchOffset - s->patchedSize);
}

inline void applyVaSitePatch(uint64_t pageOffset, uint8_t *page) {
    const auto *s = findVaSite(pageOffset);
    if (!s || !page) return;
    memcpy(page + s->siteOffset + s->patchOffset, s->patched, s->patchedSize);
}

} // namespace XeVaVpp

// Copyright (c) 2026 local port contributors. BSD-3-Clause.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

class KernelPatcher;

namespace XeMetalLeak {

void processKernel(KernelPatcher &p);

// AppleIntelTGLGraphicsMTLDriver 16.0.32 -[MTLIGAccelCommandBuffer dealloc] (0x7ecba):
// Queue m_pPoshUsedAsTarget is never populated, so "only active" command buffers
// allocate a private 0x12010-byte _pPoshUsedAsTarget buffer while keeping
// m_isOnlyActiveCommandBuffer == 1, then skip operator delete at 0x7ed87 (75 0d).
constexpr uint64_t TargetPageOffset = 0x7E000ULL;
constexpr size_t PageBytes = 0x1000U;
constexpr size_t SiteOffsetInPage = 0xD6BU;
constexpr size_t BranchOffsetInSite = 28U;

constexpr uint8_t ExpectedSite[] {
    0x48, 0x8B, 0x1D, 0x3E, 0xB1, 0x41, 0x00, // movq _pPoshUsedAsTarget(%rip), %rbx
    0x49, 0x8B, 0x3C, 0x1E,                   // movq (%r14,%rbx), %rdi
    0x48, 0x85, 0xFF,                         // testq %rdi, %rdi
    0x74, 0x1B,                               // je 0x7ed96
    0x48, 0x8B, 0x05, 0x26, 0xB1, 0x41, 0x00, // movq m_isOnlyActiveCommandBuffer(%rip), %rax
    0x41, 0x80, 0x3C, 0x06, 0x00,             // cmpb $0x0, (%r14,%rax)
    0x75, 0x0D,                               // jne 0x7ed96 -> patched to 90 90
    0xE8, 0x7A, 0xFA, 0x01, 0x00,             // callq __ZdlPv
    0x49, 0xC7, 0x04, 0x1E, 0x00, 0x00, 0x00, 0x00 // movq $0x0, (%r14,%rbx)
};

static_assert(sizeof(ExpectedSite) == 43, "exact MTLIGAccelCommandBuffer dealloc site length");
static_assert(ExpectedSite[BranchOffsetInSite] == 0x75 && ExpectedSite[BranchOffsetInSite + 1] == 0x0D,
    "expected jne rel8 at branch offset");

inline bool eligiblePage(uint64_t pageOffset, int validated, int tainted) {
    return pageOffset == TargetPageOffset && validated != 0 && tainted == 0;
}

inline bool targetPath(const char *path) {
    if (!path) return false;
    constexpr const char data[] = "/System/Volumes/Data";
    if (!strncmp(path, data, sizeof(data) - 1)) path += sizeof(data) - 1;
    return !strcmp(path,
        "/Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsMTLDriver");
}

inline bool matchesUnpatchedSite(const void *page, size_t pageSize = PageBytes) {
    if (!page || pageSize < SiteOffsetInPage + sizeof(ExpectedSite)) return false;
    return !memcmp(static_cast<const uint8_t *>(page) + SiteOffsetInPage, ExpectedSite, sizeof(ExpectedSite));
}

inline bool matchesPatchedSite(const void *page, size_t pageSize = PageBytes) {
    if (!page || pageSize < SiteOffsetInPage + sizeof(ExpectedSite)) return false;
    const auto *site = static_cast<const uint8_t *>(page) + SiteOffsetInPage;
    return !memcmp(site, ExpectedSite, BranchOffsetInSite) &&
        site[BranchOffsetInSite] == 0x90 && site[BranchOffsetInSite + 1] == 0x90 &&
        !memcmp(site + BranchOffsetInSite + 2, ExpectedSite + BranchOffsetInSite + 2,
            sizeof(ExpectedSite) - BranchOffsetInSite - 2);
}

inline void applySitePatch(uint8_t *page) {
    page[SiteOffsetInPage + BranchOffsetInSite] = 0x90;
    page[SiteOffsetInPage + BranchOffsetInSite + 1] = 0x90;
}

// AppleIntelTGLGraphicsVADriver 16.0.32 VphalRendererG12::AllocateRenderComponents (0x1b1bc0)
// allocates only Composite (0x920) and leaves Vebox slots 0x910/0x918 null.
// Upstream patched VphalRenderer::Initialize (0x13282a, 0x13286c), but left three
// runtime VPP paths dereferencing 0x910:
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

inline bool vaPageOffset(uint64_t pageOffset) {
    return pageOffset == VaPreparePageOffset ||
        pageOffset == VaPrimaryPageOffset ||
        pageOffset == VaPropertyPageOffset;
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
    if (!page) return false;
    const auto *bytes = static_cast<const uint8_t *>(page);
    if (pageOffset == VaPreparePageOffset) {
        return pageSize >= VaPrepareSiteOffsetInPage + sizeof(ExpectedVaPrepareSite) &&
            !memcmp(bytes + VaPrepareSiteOffsetInPage, ExpectedVaPrepareSite, sizeof(ExpectedVaPrepareSite));
    }
    if (pageOffset == VaPrimaryPageOffset) {
        return pageSize >= VaPrimarySiteOffsetInPage + sizeof(ExpectedVaPrimarySite) &&
            !memcmp(bytes + VaPrimarySiteOffsetInPage, ExpectedVaPrimarySite, sizeof(ExpectedVaPrimarySite));
    }
    if (pageOffset == VaPropertyPageOffset) {
        return pageSize >= VaPropertySiteOffsetInPage + sizeof(ExpectedVaPropertySite) &&
            !memcmp(bytes + VaPropertySiteOffsetInPage, ExpectedVaPropertySite, sizeof(ExpectedVaPropertySite));
    }
    return false;
}

inline bool matchesVaPatchedSite(uint64_t pageOffset, const void *page, size_t pageSize = PageBytes) {
    if (!page) return false;
    const auto *bytes = static_cast<const uint8_t *>(page);
    if (pageOffset == VaPreparePageOffset) {
        if (pageSize < VaPrepareSiteOffsetInPage + sizeof(ExpectedVaPrepareSite)) return false;
        const auto *site = bytes + VaPrepareSiteOffsetInPage;
        return !memcmp(site, ExpectedVaPrepareSite, VaPreparePatchOffsetInSite) &&
            !memcmp(site + VaPreparePatchOffsetInSite, PatchedVaPrepareBytes, sizeof(PatchedVaPrepareBytes)) &&
            !memcmp(site + VaPreparePatchOffsetInSite + sizeof(PatchedVaPrepareBytes),
                ExpectedVaPrepareSite + VaPreparePatchOffsetInSite + sizeof(PatchedVaPrepareBytes),
                sizeof(ExpectedVaPrepareSite) - VaPreparePatchOffsetInSite - sizeof(PatchedVaPrepareBytes));
    }
    if (pageOffset == VaPrimaryPageOffset) {
        if (pageSize < VaPrimarySiteOffsetInPage + sizeof(ExpectedVaPrimarySite)) return false;
        const auto *site = bytes + VaPrimarySiteOffsetInPage;
        return !memcmp(site, ExpectedVaPrimarySite, VaPrimaryPatchOffsetInSite) &&
            !memcmp(site + VaPrimaryPatchOffsetInSite, PatchedVaPrimaryBytes, sizeof(PatchedVaPrimaryBytes)) &&
            !memcmp(site + VaPrimaryPatchOffsetInSite + sizeof(PatchedVaPrimaryBytes),
                ExpectedVaPrimarySite + VaPrimaryPatchOffsetInSite + sizeof(PatchedVaPrimaryBytes),
                sizeof(ExpectedVaPrimarySite) - VaPrimaryPatchOffsetInSite - sizeof(PatchedVaPrimaryBytes));
    }
    if (pageOffset == VaPropertyPageOffset) {
        if (pageSize < VaPropertySiteOffsetInPage + sizeof(ExpectedVaPropertySite)) return false;
        const auto *site = bytes + VaPropertySiteOffsetInPage;
        return !memcmp(site, ExpectedVaPropertySite, VaPropertyPatchOffsetInSite) &&
            !memcmp(site + VaPropertyPatchOffsetInSite, PatchedVaPropertyBytes, sizeof(PatchedVaPropertyBytes)) &&
            !memcmp(site + VaPropertyPatchOffsetInSite + sizeof(PatchedVaPropertyBytes),
                ExpectedVaPropertySite + VaPropertyPatchOffsetInSite + sizeof(PatchedVaPropertyBytes),
                sizeof(ExpectedVaPropertySite) - VaPropertyPatchOffsetInSite - sizeof(PatchedVaPropertyBytes));
    }
    return false;
}

inline void applyVaSitePatch(uint64_t pageOffset, uint8_t *page) {
    if (pageOffset == VaPreparePageOffset) {
        memcpy(page + VaPrepareSiteOffsetInPage + VaPreparePatchOffsetInSite,
            PatchedVaPrepareBytes, sizeof(PatchedVaPrepareBytes));
    } else if (pageOffset == VaPrimaryPageOffset) {
        memcpy(page + VaPrimarySiteOffsetInPage + VaPrimaryPatchOffsetInSite,
            PatchedVaPrimaryBytes, sizeof(PatchedVaPrimaryBytes));
    } else if (pageOffset == VaPropertyPageOffset) {
        memcpy(page + VaPropertySiteOffsetInPage + VaPropertyPatchOffsetInSite,
            PatchedVaPropertyBytes, sizeof(PatchedVaPropertyBytes));
    }
}

} // namespace XeMetalLeak

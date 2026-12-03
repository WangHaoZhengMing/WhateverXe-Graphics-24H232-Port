// Copyright (c) 2026 local port contributors. BSD-3-Clause.
#include "kern_xe_va_vpp.hpp"
#include <Headers/kern_api.hpp>
#include <IOKit/IORegistryEntry.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSSerialize.h>

namespace XeVaVpp {
namespace {

int (*getPath)(void *, char *, int *);
mach_vm_address_t originalValidatePage;
// schema=1: [offsetSeen, targetPathSeen, alreadyPatched, patched]
uint32_t vaCounters[4] {};

bool supportedOS() {
    const auto v = getKernelVersion();
    return v >= KernelVersion::BigSur && v <= KernelVersion::Tahoe;
}

void wrapValidatePage(void *vp, void *pager, uint64_t pageOffset, const void *data,
    int *validated, int *tainted, int *nx) {
    FunctionCast(wrapValidatePage, originalValidatePage)(vp, pager, pageOffset, data, validated, tainted, nx);
    if (!vaPageOffset(pageOffset)) return;
    __atomic_fetch_add(&vaCounters[0], 1U, __ATOMIC_RELAXED);
    const int taint = tainted ? *tainted : 0;
    if (!vp || !data || !getPath || !validated || !eligibleVaPage(pageOffset, *validated, taint)) return;
    char path[256];
    int length = sizeof(path);
    if (getPath(vp, path, &length) || !vaTargetPath(path)) return;
    __atomic_fetch_add(&vaCounters[1], 1U, __ATOMIC_RELAXED);
    if (!matchesVaUnpatchedSite(pageOffset, data)) {
        if (matchesVaPatchedSite(pageOffset, data)) __atomic_fetch_add(&vaCounters[2], 1U, __ATOMIC_RELAXED);
        return;
    }
    if (MachInfo::setKernelWriting(true, KernelPatcher::kernelWriteLock) == KERN_SUCCESS) {
        auto *mutablePage = static_cast<uint8_t *>(const_cast<void *>(data));
        if (matchesVaUnpatchedSite(pageOffset, mutablePage)) {
            applyVaSitePatch(pageOffset, mutablePage);
            if (matchesVaPatchedSite(pageOffset, mutablePage))
                __atomic_fetch_add(&vaCounters[3], 1U, __ATOMIC_RELAXED);
        }
        MachInfo::setKernelWriting(false, KernelPatcher::kernelWriteLock);
    }
}

bool serializeVaCounters(void *, void *, OSSerialize *serializer) {
    uint32_t out[5] {1U};
    for (unsigned i = 0; i < 4; ++i)
        out[i + 1] = __atomic_load_n(&vaCounters[i], __ATOMIC_RELAXED);
    auto *bytes = OSData::withBytes(out, sizeof(out));
    if (!bytes) return false;
    const bool ok = bytes->serialize(serializer);
    bytes->release();
    return ok;
}

} // namespace

void processKernel(KernelPatcher &p) {
    if (!supportedOS()) return;
    getPath = reinterpret_cast<decltype(getPath)>(p.solveSymbol(KernelPatcher::KernelID, "_vn_getpath"));
    p.clearError();
    bool ready = false;
    if (getPath) {
        KernelPatcher::RouteRequest route("_cs_validate_page", wrapValidatePage, originalValidatePage);
        ready = p.routeMultipleLong(KernelPatcher::KernelID, &route, 1);
        p.clearError();
    }
    auto *root = IORegistryEntry::getRegistryRoot();
    if (root) {
        root->setProperty("WEXLocalVaVppFixReady", ready);
        if (auto *vaLive = OSSerializer::forTarget(nullptr, serializeVaCounters)) {
            root->setProperty("WEXLocalVaVppFixLive", vaLive);
            vaLive->release();
        }
    }
    SYSLOG("wex", "VA VPP runtime patch ready=%d", ready);
}

} // namespace XeVaVpp

#include "SystemUsageMonitor.hpp"

#if defined(__APPLE__)
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/task.h>

double SystemUsageMonitor::sampleCpuPercent() {
    host_cpu_load_info_data_t info;
    mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
    kern_return_t kr = host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO,
        reinterpret_cast<host_info_t>(&info), &count);
    if (kr != KERN_SUCCESS) {
        return -1.0;
    }

    const uint64_t idle = info.cpu_ticks[CPU_STATE_IDLE];
    const uint64_t busy = static_cast<uint64_t>(info.cpu_ticks[CPU_STATE_USER]) +
                          info.cpu_ticks[CPU_STATE_SYSTEM] +
                          info.cpu_ticks[CPU_STATE_NICE];

    if (!m_havePrevious) {
        m_prevIdle = idle;
        m_prevBusy = busy;
        m_havePrevious = true;
        return 0.0;
    }

    const uint64_t idleDelta = idle - m_prevIdle;
    const uint64_t busyDelta = busy - m_prevBusy;
    const uint64_t totalDelta = idleDelta + busyDelta;

    m_prevIdle = idle;
    m_prevBusy = busy;
    if (totalDelta == 0) {
        return 0.0;
    }
    return 100.0 * static_cast<double>(busyDelta) / static_cast<double>(totalDelta);
}

uint64_t SystemUsageMonitor::sampleProcessResidentBytes() {
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    kern_return_t kr = task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
        reinterpret_cast<task_info_t>(&info), &count);
    if (kr != KERN_SUCCESS) {
        return 0;
    }
    return info.resident_size;
}

uint64_t SystemUsageMonitor::sampleAvailableSystemMemoryBytes() {
    vm_size_t pageSize = 0;
    if (host_page_size(mach_host_self(), &pageSize) != KERN_SUCCESS) {
        return 0;
    }

    vm_statistics64_data_t vmStats;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    kern_return_t kr = host_statistics64(mach_host_self(), HOST_VM_INFO64,
        reinterpret_cast<host_info64_t>(&vmStats), &count);
    if (kr != KERN_SUCCESS) {
        return 0;
    }

    // "Dostupná" paměť = volné + neaktivní stránky (inactive lze uvolnit
    // bez zápisu na disk) — stejná definice jako Activity Monitor.
    const uint64_t availablePages = static_cast<uint64_t>(vmStats.free_count) +
                                    static_cast<uint64_t>(vmStats.inactive_count);
    return availablePages * static_cast<uint64_t>(pageSize);
}

#elif defined(_WIN32)
#include <windows.h>
#include <psapi.h>

double SystemUsageMonitor::sampleCpuPercent() {
    FILETIME idleTime, kernelTime, userTime;
    if (!GetSystemTimes(&idleTime, &kernelTime, &userTime)) {
        return -1.0;
    }

    ULARGE_INTEGER idle, kernel, user;
    idle.LowPart = idleTime.dwLowDateTime; idle.HighPart = idleTime.dwHighDateTime;
    kernel.LowPart = kernelTime.dwLowDateTime; kernel.HighPart = kernelTime.dwHighDateTime;
    user.LowPart = userTime.dwLowDateTime; user.HighPart = userTime.dwHighDateTime;

    // Pozor: kernelTime na Windows už zahrnuje idle čas, proto je "total"
    // rovnou kernel+user a busy se z něj dopočítá odečtením idle.
    const uint64_t total = kernel.QuadPart + user.QuadPart;

    if (!m_havePrevious) {
        m_prevIdle = idle.QuadPart;
        m_prevBusy = total;
        m_havePrevious = true;
        return 0.0;
    }

    const uint64_t idleDelta = idle.QuadPart - m_prevIdle;
    const uint64_t totalDelta = total - m_prevBusy;

    m_prevIdle = idle.QuadPart;
    m_prevBusy = total;
    if (totalDelta == 0) {
        return 0.0;
    }
    return 100.0 * static_cast<double>(totalDelta - idleDelta) / static_cast<double>(totalDelta);
}

uint64_t SystemUsageMonitor::sampleProcessResidentBytes() {
    PROCESS_MEMORY_COUNTERS pmc;
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return 0;
    }
    return static_cast<uint64_t>(pmc.WorkingSetSize);
}

uint64_t SystemUsageMonitor::sampleAvailableSystemMemoryBytes() {
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (!GlobalMemoryStatusEx(&status)) {
        return 0;
    }
    return static_cast<uint64_t>(status.ullAvailPhys);
}

#else
double SystemUsageMonitor::sampleCpuPercent() { return -1.0; }
uint64_t SystemUsageMonitor::sampleProcessResidentBytes() { return 0; }
uint64_t SystemUsageMonitor::sampleAvailableSystemMemoryBytes() { return 0; }
#endif

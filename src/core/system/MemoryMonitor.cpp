#include "core/system/MemoryMonitor.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#endif

namespace cf::sys {

std::optional<ProcessMemory> currentProcessMemory()
{
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                              sizeof(counters))) {
        return std::nullopt;
    }
    ProcessMemory m;
    m.workingSetBytes = counters.WorkingSetSize;
    m.peakWorkingSetBytes = counters.PeakWorkingSetSize;
    m.privateBytes = counters.PrivateUsage;
    return m;
#else
    return std::nullopt;
#endif
}

quint64 totalPhysicalMemory()
{
#ifdef Q_OS_WIN
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status))
        return status.ullTotalPhys;
#endif
    return 0;
}

} // namespace cf::sys

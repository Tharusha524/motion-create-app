#pragma once

#include <QtGlobal>

#include <optional>

namespace cf::sys {

struct ProcessMemory {
    quint64 workingSetBytes = 0;     ///< Physical RAM currently used by the process
    quint64 peakWorkingSetBytes = 0; ///< Highest working set so far
    quint64 privateBytes = 0;        ///< Committed private memory
};

/// Memory use of the current process, or nullopt if unavailable.
std::optional<ProcessMemory> currentProcessMemory();

/// Total physical RAM of the machine in bytes (0 if unknown).
quint64 totalPhysicalMemory();

} // namespace cf::sys

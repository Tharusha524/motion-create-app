#include "core/system/MemoryMonitor.h"

#include <gtest/gtest.h>

using namespace cf;

TEST(MemoryMonitor, ReportsProcessAndSystemMemory)
{
    const auto mem = sys::currentProcessMemory();
    ASSERT_TRUE(mem.has_value());
    EXPECT_GT(mem->workingSetBytes, 0u);
    EXPECT_GE(mem->peakWorkingSetBytes, mem->workingSetBytes);
    EXPECT_GT(sys::totalPhysicalMemory(), mem->workingSetBytes);
}

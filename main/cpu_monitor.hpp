#pragma once

// Performance debugging: every few seconds, logs which tasks use how much of
// each CPU core (FreeRTOS run-time statistics). Enabled by kRunCpuMonitor in
// main.cpp. A task at 100 % on a core would starve everything below it.

namespace cpu_monitor {

void start();

}  // namespace cpu_monitor

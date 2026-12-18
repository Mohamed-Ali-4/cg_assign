// Benchmark.h - automated CPU vs GPU performance and accuracy test.
#pragma once
#include <string>
// Writes a CSV with timings for several grid sizes. Returns 0 on success.
int runBenchmark(const std::string& csvPath, bool gpuAvailable, int maxN);

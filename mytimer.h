#include <chrono>

using myclock = std::chrono::high_resolution_clock;
using time_point = std::chrono::time_point<myclock>;
using ms = std::chrono::milliseconds;


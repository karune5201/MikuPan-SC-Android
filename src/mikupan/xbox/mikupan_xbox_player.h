#pragma once

#include <cstdint>
#include <string>

namespace MikuPan::Xbox
{
#if defined(_WIN32) || defined(__ANDROID__)
enum class PreparedMikuLoadResult { UseClassic, Loaded, WaitForUsers };

bool PreparedMikuModelsAvailable();
PreparedMikuLoadResult TryLoadPreparedMiku(std::uint8_t chapter, std::string& error);
std::uint8_t LoadedMikuAppearance();
std::uint64_t LoadedMikuGeneration();
std::int64_t LoadedMikuPackageTail();
void ReleasePreparedMiku();
#else
inline bool PreparedMikuModelsAvailable() { return false; }
#endif
} // namespace MikuPan::Xbox

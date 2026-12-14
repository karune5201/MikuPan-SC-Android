#pragma once

#include <filesystem>

namespace MikuPan::Xbox
{
/// Process identifier used to name temporary cache files.
unsigned long CurrentProcessId();

/// Installs `temporary` as `destination`, replacing any existing file.
/// POSIX rename() and Windows MoveFileEx both replace atomically, so a reader
/// never observes a partially written cache file.
bool ReplaceFileAtomically(const std::filesystem::path& temporary,
                           const std::filesystem::path& destination,
                           int* system_error = nullptr);
} // namespace MikuPan::Xbox
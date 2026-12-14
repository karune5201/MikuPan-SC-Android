#include "mikupan_xbox_platform.h"

#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace MikuPan::Xbox
{

unsigned long CurrentProcessId()
{
#ifdef _WIN32
    return static_cast<unsigned long>(GetCurrentProcessId());
#else
    return static_cast<unsigned long>(getpid());
#endif
}

bool ReplaceFileAtomically(const std::filesystem::path& temporary,
                           const std::filesystem::path& destination,
                           int* system_error)
{
#ifdef _WIN32
    if (MoveFileExW(temporary.c_str(), destination.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        return true;
    }

    if (system_error != nullptr)
    {
        *system_error = static_cast<int>(GetLastError());
    }
    return false;
#else
    std::error_code error;
    std::filesystem::rename(temporary, destination, error);
    if (!error)
    {
        return true;
    }

    if (system_error != nullptr)
    {
        *system_error = error.value();
    }
    return false;
#endif
}

} // namespace MikuPan::Xbox
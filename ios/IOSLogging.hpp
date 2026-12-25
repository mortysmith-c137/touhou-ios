#pragma once

#include <SDL3/SDL.h>

#include <cstdio>
#include <filesystem>
#include <string>

namespace IOSLogging
{
inline FILE *debugLog = nullptr;
inline FILE *errorLog = nullptr;

inline void Output(void *, int, SDL_LogPriority priority, const char *message)
{
    if (debugLog)
    {
        std::fprintf(debugLog, "%s\n", message);
        std::fflush(debugLog);
    }
    if (errorLog && priority >= SDL_LOG_PRIORITY_ERROR)
    {
        std::fprintf(errorLog, "%s\n", message);
        std::fflush(errorLog);
    }
    std::fprintf(stderr, "%s\n", message);
}

inline void Initialize(const char *gameName)
{
    const char *documents = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    if (!documents)
    {
        std::fprintf(stderr, "Could not resolve the iOS Documents directory: %s\n", SDL_GetError());
        return;
    }

    const std::filesystem::path gameDirectory = std::filesystem::path(documents) / gameName;
    std::error_code error;
    std::filesystem::create_directories(gameDirectory, error);
    if (error)
    {
        std::fprintf(stderr, "Could not create %s: %s\n", gameDirectory.string().c_str(), error.message().c_str());
        return;
    }

    debugLog = std::fopen((gameDirectory / "debug.log").string().c_str(), "a");
    errorLog = std::fopen((gameDirectory / "error.log").string().c_str(), "a");
    if (!debugLog || !errorLog)
    {
        std::fprintf(stderr, "Could not open diagnostic logs in %s\n", gameDirectory.string().c_str());
        if (debugLog)
            std::fclose(debugLog);
        if (errorLog)
            std::fclose(errorLog);
        debugLog = nullptr;
        errorLog = nullptr;
        return;
    }

    SDL_LogSetOutputFunction(Output, nullptr);
    SDL_Log("TouhouPort %s diagnostic logging started", gameName);
}

inline void Shutdown()
{
    if (debugLog)
        std::fclose(debugLog);
    if (errorLog)
        std::fclose(errorLog);
    debugLog = nullptr;
    errorLog = nullptr;
}
} // namespace IOSLogging

// debug_tools.h - Diagnostic and debugging tools
#pragma once

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <typeinfo>

#include <rex/kernel/title_runtime.h>

#include "game_constants.h"

namespace debug_tools
{
  // Logs the uncaught-exception message before the CRT's default terminate
  // handler fastfails the process (0xC0000409), which otherwise leaves no
  // trace of what actually threw (e.g. a REX_UNIMPLEMENTED opcode).
  inline void InstallCrashLogger()
  {
    std::set_terminate([]() noexcept
    {
      FILE *log = std::fopen("logs/terminate_crash.log", "w");
      if (log)
      {
        if (auto eptr = std::current_exception())
        {
          try
          {
            std::rethrow_exception(eptr);
          }
          catch (const std::exception &e)
          {
            std::fprintf(log, "terminate() after throw: %s (%s)\n", e.what(), typeid(e).name());
          }
          catch (...)
          {
            std::fprintf(log, "terminate() after throwing an unknown (non-std::exception) type\n");
          }
        }
        else
        {
          std::fprintf(log, "terminate() called with no active exception\n");
        }
        std::fflush(log);
        std::fclose(log);
      }
      std::abort();
    });
  }

  // The stub sweep that used to live here registered a logging stub for every
  // unregistered address through the old function dispatcher. The new SDK
  // exposes no public way to set a function (TitleRuntime::FindFunction only
  // reads), so the sweep is retired; the scan below still reports the gaps.

  // Missing function scan: logs all addresses without registered functions.
  // Call between TitleRuntime::Load and Unload (the app's OnTitleLaunch).
  inline void PerformMissingFunctionScan()
  {
    rex::kernel::TitleRuntime *runtime = REX_RUNTIME();
    if (!runtime)
    {
      return;
    }

    FILE *log = std::fopen("logs/missed_functions.txt", "w");
    if (!log)
    {
      return;
    }

    uint32_t missing = 0;
    uint32_t registered = 0;

    for (uint32_t addr = GameConstants::kCodeBase; addr < GameConstants::kCodeEnd; addr += 4)
    {
      if (runtime->FindFunction(addr))
      {
        ++registered;
      }
      else
      {
        ++missing;
        std::fprintf(log, "[missed] addr=0x%08X\n", addr);
      }
    }

    std::fprintf(log,
                 "=== scan: scanned=%u registered=%u missed=%u ===\n",
                 (GameConstants::kCodeEnd - GameConstants::kCodeBase) / 4,
                 registered,
                 missing);

    std::fclose(log);
  }
} // namespace debug_tools

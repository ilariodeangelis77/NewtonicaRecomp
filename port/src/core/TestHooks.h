// ntcore: environment-variable test hooks (docs/TESTING.md).
// All NEWTONICA_* / NUI_* test hooks go through nt::testEnv(). Release builds are configured with
// -DNEWTONICA_TEST_HOOKS=OFF, which compiles every hook out (testEnv always returns nullptr).
#pragma once
#include <SDL3/SDL_stdinc.h>

#ifndef NEWTONICA_TEST_HOOKS
#define NEWTONICA_TEST_HOOKS 1
#endif

namespace nt {

constexpr bool kTestHooks = NEWTONICA_TEST_HOOKS != 0;

inline const char* testEnv(const char* name) {
#if NEWTONICA_TEST_HOOKS
    const char* v = SDL_getenv(name);
    return v && *v ? v : nullptr;
#else
    (void)name;
    return nullptr;
#endif
}

}  // namespace nt

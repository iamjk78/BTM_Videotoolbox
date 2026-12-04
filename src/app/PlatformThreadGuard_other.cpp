#include "PlatformThreadGuard.hpp"


#if defined(_WIN32)
#include <windows.h>
#endif

// Windows/Linux — autorelease pool je čistě macOS/Cocoa koncept, jinde
// nemá co dělat. Priorita vlákna se mění jen na Windows (a platí jen pro
// toto vlákno — vlákna kodéru ji nedědí, tam omezuje zátěž počet vláken).
PlatformThreadGuard::PlatformThreadGuard(Priority priority) {
#if defined(_WIN32)
    if (priority == Priority::Throttled) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    } else if (priority == Priority::Background) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    }
#else
    (void)priority;
#endif
}
PlatformThreadGuard::~PlatformThreadGuard() = default;

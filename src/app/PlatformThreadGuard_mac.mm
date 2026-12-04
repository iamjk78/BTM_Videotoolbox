#include "PlatformThreadGuard.hpp"

#include <pthread.h>
#include <pthread/qos.h>

// Přímo runtime primitiva, do kterých se překládá @autoreleasepool { } —
// fungují stejně bez ohledu na to, jestli je tenhle konkrétní překladový
// modul ARC nebo ne (na rozdíl od ruční práce s NSAutoreleasePool*, která
// je pod ARC zakázaná).
extern "C" void *objc_autoreleasePoolPush(void);
extern "C" void objc_autoreleasePoolPop(void *ctxt);

PlatformThreadGuard::PlatformThreadGuard(Priority priority) {
    // QoS dědí i vlákna, která z tohohle vlákna vzniknou (např. kodér).
    if (priority == Priority::Throttled) {
        pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
    } else if (priority == Priority::Background) {
        pthread_set_qos_class_self_np(QOS_CLASS_BACKGROUND, 0);
    }
    m_impl = objc_autoreleasePoolPush();
}

PlatformThreadGuard::~PlatformThreadGuard() {
    objc_autoreleasePoolPop(m_impl);
}

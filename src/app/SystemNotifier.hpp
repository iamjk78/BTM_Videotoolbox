#pragma once

#include <string>

// Zobrazí nativní systémovou notifikaci (macOS Notification Center /
// Windows Action Center) po dokončení dlouho běžící úlohy (#32).
class SystemNotifier {
public:
    static void notify(const std::string &title, const std::string &body);
};

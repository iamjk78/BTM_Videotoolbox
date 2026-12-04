#include "SystemNotifier.hpp"
#import <Foundation/Foundation.h>
#import <UserNotifications/UserNotifications.h>

void SystemNotifier::notify(const std::string &title, const std::string &body) {
    UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];

    // Oprávnění se vyžádá jen jednou (systém si pamatuje odpověď) — při
    // prvním spuštění appky se uživateli zobrazí systémový dialog.
    [center requestAuthorizationWithOptions:(UNAuthorizationOptionAlert | UNAuthorizationOptionSound)
                          completionHandler:^(BOOL, NSError *) {}];

    UNMutableNotificationContent *content = [[UNMutableNotificationContent alloc] init];
    content.title = [NSString stringWithUTF8String:title.c_str()];
    content.body = [NSString stringWithUTF8String:body.c_str()];
    content.sound = [UNNotificationSound defaultSound];

    UNNotificationRequest *request = [UNNotificationRequest requestWithIdentifier:[[NSUUID UUID] UUIDString]
                                                                          content:content
                                                                          trigger:nil];
    [center addNotificationRequest:request withCompletionHandler:^(NSError *) {}];
}

#include "DockProgress.hpp"
#import <Cocoa/Cocoa.h>

void DockProgress::init(QWidget *) {
    // NSApp dockTile je globální, appka má na macOS jen jedno okno —
    // není co si pamatovat.
}

void DockProgress::setPercent(int percent) {
    NSDockTile *tile = [NSApp dockTile];
    if (percent < 0) {
        tile.badgeLabel = nil;
    } else {
        tile.badgeLabel = [NSString stringWithFormat:@"%d%%", percent];
    }
    [tile display];
}

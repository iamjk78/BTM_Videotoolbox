#include "SystemThermalState.hpp"
#import <Foundation/Foundation.h>

ThermalState currentThermalState() {
    switch ([NSProcessInfo processInfo].thermalState) {
    case NSProcessInfoThermalStateNominal: return ThermalState::Nominal;
    case NSProcessInfoThermalStateFair: return ThermalState::Fair;
    case NSProcessInfoThermalStateSerious: return ThermalState::Serious;
    case NSProcessInfoThermalStateCritical: return ThermalState::Critical;
    }
    return ThermalState::Unknown;
}

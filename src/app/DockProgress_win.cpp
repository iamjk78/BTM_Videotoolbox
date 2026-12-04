#include "DockProgress.hpp"
#include <QWidget>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shobjidl.h>

namespace {

// HWND hlavního okna appky, uložený jednou přes DockProgress::init().
// ITaskbarList3 se váže na konkrétní okno, appka jich má ale jen jedno.
HWND g_hwnd = nullptr;

// Vytvořeno líně při prvním použití, žije po celou dobu běhu appky —
// jde o proces-lifetime singleton, na jehož explicitním uvolnění při
// ukončení appky nezáleží (OS ho uklidí spolu s procesem).
ITaskbarList3 *taskbarList() {
    static ITaskbarList3 *instance = [] () -> ITaskbarList3 * {
        // COINIT_APARTMENTTHREADED — stejný COM apartment model, jaký
        // implicitně používá Qt na Windows pro vlastní COM interakce.
        // RPC_E_CHANGED_MODE (COM už inicializované jinak) i S_FALSE
        // (už inicializované stejně) jsou v pořádku — jde jen o to, aby
        // v tomhle vlákně COM běžel, ne kdo ho inicializoval první.
        const HRESULT initResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(initResult) && initResult != RPC_E_CHANGED_MODE) {
            return nullptr;
        }
        ITaskbarList3 *tbl = nullptr;
        if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                     IID_ITaskbarList3, reinterpret_cast<void **>(&tbl)))) {
            return nullptr;
        }
        if (FAILED(tbl->HrInit())) {
            tbl->Release();
            return nullptr;
        }
        return tbl;
    }();
    return instance;
}

}  // namespace

void DockProgress::init(QWidget *mainWindow) {
    if (mainWindow) {
        // winId() si vynutí vytvoření nativního okna, pokud ještě
        // neexistuje — v pořádku i před show(), appka volá init() hned
        // v konstruktoru MainWindow.
        g_hwnd = reinterpret_cast<HWND>(mainWindow->winId());
    }
}

void DockProgress::setPercent(int percent) {
    if (!g_hwnd) {
        return;  // init() nebylo zavoláno — appka na Windows bez okna neběží
    }
    ITaskbarList3 *tbl = taskbarList();
    if (!tbl) {
        return;
    }
    if (percent < 0) {
        tbl->SetProgressState(g_hwnd, TBPF_NOPROGRESS);
        return;
    }
    tbl->SetProgressState(g_hwnd, TBPF_NORMAL);
    tbl->SetProgressValue(g_hwnd, static_cast<ULONGLONG>(percent), 100ULL);
}

//
// GH AI Render — module entry point
//
// Registers:
//   - the "GH AI Render" menu in the Options menu (MenuCode_Tools)
//   - Project Navigator view-event notifications on the 3D-view maps,
//     which drive the "Auto AI Render" mode (re-render when a view is
//     updated or opened)
//

#include "APIEnvir.h"
#include "ACAPinc.h"

#include "ResourceIds.hpp"
#include "RS.hpp"
#include "AIRender.hpp"
#include "AICapture.hpp"
#include "AICrash.hpp"
#include "AIDialogs.hpp"
#include "AIGuard.hpp"

static const GSResID AddOnInfoID = GHAIRender::ID_ADDON_INFO;
static const int AddOnNameID = 1;
static const int AddOnDescriptionID = 2;

static const short AddOnMenuID = GHAIRender::ID_ADDON_MENU;
static const int CmdRenderCurrent = 1;
static const int CmdSettings = 2;
static const int CmdOpenFolder = 3;

// v1.0.4: SEH-guarded. The old unguarded handler let a heap fault on
// the corrupted tbbmalloc pool (in AC's own command-return path, or
// in our C++ local destruction after StartManualRender returns) kill
// the process — observed 2026-11-02 19:47 (AV in ArchiCAD.exe,
// phase "manual:done", right after the second prompt closed). The
// guard turns such a fault into a logged, contained event: ArchiCAD
// stays up.
static GSErrCode MenuCommandHandler (const API_MenuParams* menuParams)
{
    __try
    {
        switch (menuParams->menuItemRef.menuResID)
        {
            case AddOnMenuID:
                switch (menuParams->menuItemRef.itemIndex)
                {
                    case CmdRenderCurrent:
                        GHAIRender::StartManualRender ();
                        break;
                    case CmdSettings:
                        GHAIRender::ShowSettingsDialog ();
                        break;
                    case CmdOpenFolder:
                        GHAIRender::OpenOutputFolder ();
                        break;
                }
                break;
        }
        return NoError;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GHAIRender::RecordFault (GetExceptionCode (), "menu");
        return NoError;
    }
}

// v1.0.4: SEH-guarded. View events fire on the MAIN thread from AC's
// own loops; v1.0.9 makes MaybeAutoRender zero-heap (flat config
// check + static job), but the guard stays — a fault here must not
// take ArchiCAD down.
// v1.0.16 inert build: not referenced (view events are not
// registered) — suppress the C4505 warnings-as-errors.
#pragma warning (push)
#pragma warning (disable : 4505)
static GSErrCode ViewEventHandler (const API_NotifyViewEventType* viewEvent)
{
    __try
    {
        if (viewEvent &&
            (viewEvent->notifID == APINotifyView_Modified || viewEvent->notifID == APINotifyView_Opened) &&
            (viewEvent->mapId == API_PublicViewMap || viewEvent->mapId == API_MyViewMap))
        {
            // auto-render is fully optional (config "auto_render") and debounced
            GHAIRender::MaybeAutoRender ();
        }
        return NoError;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        GHAIRender::RecordFault (GetExceptionCode (), "viewevent");
        return NoError;
    }
}
#pragma warning (pop)

API_AddonType CheckEnvironment (API_EnvirParams* envir)
{
    RSGetIndString (&envir->addOnInfo.name, AddOnInfoID, AddOnNameID, ACAPI_GetOwnResModule ());
    RSGetIndString (&envir->addOnInfo.description, AddOnInfoID, AddOnDescriptionID, ACAPI_GetOwnResModule ());
    return APIAddon_Normal;
}

GSErrCode RegisterInterface (void)
{
    // Options menu entry (NOT MenuCode_UserDef — that would create a
    // greyed main-menu-bar title instead)
    return ACAPI_MenuItem_RegisterMenu (AddOnMenuID, 0, MenuCode_Tools, MenuFlag_Default);
}

static BOOL WarmUpGuarded ()
{
	// SEH guard: a heap fault here (e.g. tbbmalloc free-list corruption
	// in ArchiCAD's heap) would otherwise kill the whole process at
	// startup. Catching it costs at most the warm-up — AC keeps running.
	// NOTE: the guard function must contain NO C++ objects (MSVC rule);
	// any C++ locals inside WarmUpCapture leak on the fault path, which
	// is acceptable (a few small allocations, once).
	__try
	{
		GHAIRender::WarmUpCapture ();
		return TRUE;
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
		GHAIRender::RecordFault (GetExceptionCode (), "warmup");
		return FALSE;
	}
}

// v1.0.16 inert build: not referenced (the warmup thread is not
// created) — suppress the C4505 warnings-as-errors.
#pragma warning (push)
#pragma warning (disable : 4505)
static DWORD WINAPI WarmUpThread (LPVOID)
{
	GHAIRender::SetPhase ("warmup");
	GHAIRender::AppendLogLine ("warmup: thread started");
	if (!WarmUpGuarded ())
	{
		GHAIRender::SetPhase ("warmup:failed");
		// PARK, do not return: exiting would run the CRT thread
		// cleanup, which releases this thread's tbbmalloc spans back
		// to the (corrupted) global pool and raises a SECOND,
		// unguarded fault (crash_20261029_071008). A parked thread
		// never touches the pool again.
		GHAIRender::ParkThread ("warmup: FAULT caught - parking thread (details above)");
		return 0; // unreachable
	}
	GHAIRender::SetPhase ("warmup:done");
	GHAIRender::AppendLogLine ("warmup: done");
	// PARK on success too (2026-10-30 07:47 crash): returning here ran
	// the CRT thread-exit cleanup, which releases this thread's
	// tbbmalloc spans back to the global pool and AV'd inside
	// tbbmalloc (crash_20261030_074701, tbbmalloc.dll RVA 0x2463,
	// phase "warmup:done"). The fault path was guarded; the exit
	// ("cooldown") path was not.
	GHAIRender::ParkThread ("warmup: done - parking thread (thread-exit heap guard)");
	return 0; // unreachable
}
#pragma warning (pop)

GSErrCode Initialize (void)
{
    // Install crash handler
    GHAIRender::InstallCrashHandler();

    // Install menu handler
    GSErrCode err = ACAPI_MenuItem_InstallMenuHandler (AddOnMenuID, MenuCommandHandler);
    if (err != NoError) return err;

    // Register view-event notifications (auto render)
    err = ACAPI_Notification_CatchViewEvent (APINotifyView_Modified | APINotifyView_Opened, API_ProjectMap, ViewEventHandler);
    if (err != NoError) return err;

    // Create warmup thread
    DWORD threadId;
    HANDLE warmupThread = CreateThread (nullptr, 0, WarmUpThread, nullptr, 0, &threadId);
    if (warmupThread != nullptr) {
        CloseHandle (warmupThread);
    }

    GHAIRender::AppendLogLine ("Initialize: full build (crash handler, warmup, view events registered)");
    return NoError;
}

GSErrCode FreeData (void)
{
    // v1.0.16 inert build: no view-event notifications were registered
    // (Initialize skips them), so there is nothing to un-catch. The
    // original un-catch calls are restored when background is re-enabled.
    return NoError;
}

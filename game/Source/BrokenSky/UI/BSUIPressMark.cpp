#include "BSUIPressMark.h"

#include "Misc/App.h"
#if PLATFORM_WINDOWS
// The one call of user32 this file needs, declared as windows.h declares it, but without windows.h: in a unity file its
// macros (LoadImage and many like it) rename the engine's calls in the files beside this one (15 Dec: FImageUtils::LoadImage
// in BSUIStyle.cpp became LoadImageW, and the module did not link).
extern "C" __declspec(dllimport) unsigned int __stdcall GetDoubleClickTime(void);
#endif

bool FBSUIPressMark::Within(double Most) const
{
	return FPlatformTime::Seconds() - At < Most || FApp::GetLastTime() - At < Most;
}

double FBSUIPressMark::DoubleClickSeconds()
{
#if PLATFORM_WINDOWS
	const double Machine = static_cast<double>(::GetDoubleClickTime()) / 1000.0;
#else
	const double Machine = 0.5;
#endif
	return FMath::Clamp(Machine, 0.2, 5.0) + 0.1;
}

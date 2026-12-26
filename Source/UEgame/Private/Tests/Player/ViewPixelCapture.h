#pragma once
#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "CoreMinimal.h"

class FAutomationTestBase;
class FSlateRenderer;
class UGameViewportClient;

// Optional diagnostic. A pair describes the composed game window before
// Present. It cannot establish scan-out, occlusion or why pixels changed.
class FViewPixelCapture final
{
    struct FPair;
    TSharedPtr<FPair,ESPMode::ThreadSafe> Pair;
    FSlateRenderer* Renderer{};
    FDelegateHandle OnWindow,OnTexture;
    bool bEnabled{},bArmed{};
    FString Directory;
    void Detach();
public:
    FViewPixelCapture();
    ~FViewPixelCapture();
    bool WantsBaseline() const { return bArmed; }
    bool BeforeInput(uint64 CameraFrame,const TCHAR*& Failure);
    void OnDrawn(UGameViewportClient& View,bool bTarget,const TCHAR*& Failure,const FIntRect* MapRect=nullptr);
    bool Pending() const;
    bool Record(FAutomationTestBase& Test,int32 Sample,uint64 Input,uint64 Frame);
};
#endif

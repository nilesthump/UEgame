#if WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Tests/Player/ViewPixelCapture.h"
#include "DynamicRHI.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericWindow.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "RenderingThread.h"
#include "RenderGraphUtils.h"
#include "RHIGPUReadback.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

namespace
{
constexpr int32 Side=128;
constexpr int32 PixelCount=Side*Side;
constexpr int32 PlaneBytes=PixelCount*4;
}

struct FViewPixelCapture::FPair
{
    // Immutable identifiers. Never query a widget or UObject on the render thread.
    const uint64 Base;
    const SWindow* const Window;
    void* const Native;
    const FIntPoint Extent;
    const FIntPoint Corner;
    // Map updates are throttled. Wait for the first paint of the captured
    // map without substituting an adjacent frame or forcing a component tick.
    const bool bMap;
    TAtomic<uint64> TargetFrame{0};

    // Game thread only. Slate passes the resource of the window it actually
    // queued. Don't retain a viewport reference across a resize.
    bool bTargetDrawn{};
    int32 Windows[2]{};
    uint64 Chain{};
    bool bWindowError{};

    // Render thread owns both slots until Complete publishes the result.
    TSharedPtr<FRHIGPUTextureReadback,ESPMode::ThreadSafe> Copies[2];
    int32 Format{};
    bool bTextureError{};
    TArray<uint8> Bytes;
    TAtomic<bool> Complete{false};

    FPair(const SWindow& InWindow,void* InNative,FIntPoint Size,FIntPoint InCorner,bool bMapImage)
        : Base(GFrameCounter),Window(&InWindow),Native(InNative),Extent(Size),Corner(InCorner),bMap(bMapImage)
    {
        if (!bMap) TargetFrame.Store(Base+1);
    }

    void CheckWindow(SWindow& Actual,void* Resource)
    {
        if (&Actual!=Window || (GFrameCounter!=Base && GFrameCounter!=TargetFrame.Load())) return;
        const int32 Index=GFrameCounter==Base ? 0 : 1;
        // FSlateRHIRenderer::DrawWindows_Private passes &ViewportInfo->ViewportRHI.
        const auto* Viewport=static_cast<const FViewportRHIRef*>(Resource);
        if (++Windows[Index]!=1 || (Index && !bTargetDrawn) || !Viewport || !Viewport->IsValid() ||
            (*Viewport)->GetNativeWindow()!=Native || (*Viewport)->GetCustomPresent())
        {
            bWindowError=true;
            return;
        }
        const uint64 Address=reinterpret_cast<UPTRINT>((*Viewport)->GetNativeSwapChain());
        if (!Address || (Index && Chain!=Address)) bWindowError=true;
        if (!Index) Chain=Address;
    }

    void AddCopy(FRDGBuilder& Graph,SWindow& Actual,FRDGTexture* Texture)
    {
        const uint64 Frame=GFrameCounterRenderThread;
        if (&Actual!=Window || (Frame!=Base && Frame!=TargetFrame.Load())) return;
        const int32 Index=Frame==Base ? 0 : 1;
        if (!Texture || Copies[Index] || Texture->Desc.Extent!=Extent || Texture->Desc.NumSamples!=1)
        {
            bTextureError=true;
            return;
        }
        const int32 Bits=Texture->Desc.Format==PF_B8G8R8A8 ? 8 :
            Texture->Desc.Format==PF_A2B10G10R10 ? 10 : 0;
        if (!Bits || (Index && Format!=Bits))
        {
            bTextureError=true;
            return;
        }
        Format=Bits;
        const FResolveRect Rect(Corner.X,Corner.Y,Corner.X+Side,Corner.Y+Side);
        auto Copy=MakeShared<FRHIGPUTextureReadback,ESPMode::ThreadSafe>(FName(TEXT("ViewPixelRegion")));
        Copies[Index]=Copy;
        // Keep the destination alive through pass execution even if the test
        // is cancelled before the Slate graph runs.
        AddReadbackTexturePass(Graph,RDG_EVENT_NAME("ViewPixelRegion"),Texture,
            [Copy,Texture,Rect](FRHICommandListImmediate& Commands)
            {
                Copy->EnqueueCopy(Commands,Texture->GetRHI(),Rect);
            });
    }

    void Poll()
    {
        if (Complete.Load() || !TargetFrame.Load() || GFrameCounterRenderThread<=TargetFrame.Load()) return;
        if (bTextureError || !Copies[0] || !Copies[1])
        {
            Complete.Store(true);
            return;
        }
        if (!Copies[0]->IsReady() || !Copies[1]->IsReady()) return;
        Bytes.SetNumUninitialized(PlaneBytes*2);
        for (int32 Index=0;Index<2;++Index)
        {
            int32 Pitch=0,Height=0;
            const auto* Data=static_cast<const uint8*>(Copies[Index]->Lock(Pitch,&Height));
            if (!Data || Pitch<Side || Height<Side) bTextureError=true;
            else
                for (int32 Row=0;Row<Side;++Row)
                    FMemory::Memcpy(Bytes.GetData()+Index*PlaneBytes+Row*Side*4,Data+Row*Pitch*4,Side*4);
            if (Data) Copies[Index]->Unlock();
        }
        Complete.Store(true);
    }
};

FViewPixelCapture::FViewPixelCapture()
    :bEnabled(FParse::Param(FCommandLine::Get(),TEXT("ProbePixels")))
{
    if (bEnabled)
        Directory=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("ProbePixels"),
            FString::Printf(TEXT("%u"),FPlatformProcess::GetCurrentProcessId()));
}

FViewPixelCapture::~FViewPixelCapture()
{
    Detach();
}

void FViewPixelCapture::Detach()
{
    if (Renderer && FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer()==Renderer)
    {
        Renderer->OnSlateWindowRendered().Remove(OnWindow);
        Renderer->OnAddBackBufferReadyToPresentPass().Remove(OnTexture);
    }
    Renderer=nullptr;
    Pair.Reset();
}

// In the game loop the automation worker runs after Slate submission. Arm
// before a fresh OnDrawn and send the input at the end of that same tick.
bool FViewPixelCapture::BeforeInput(uint64 CameraFrame,const TCHAR*& Failure)
{
    if (!bEnabled) return true;
    if (!bArmed)
    {
        bArmed=true;
        return false;
    }
    if (!Pair || Pair->Base!=GFrameCounter || Pair->Base!=CameraFrame ||
        Pair->bWindowError || Pair->Windows[0]!=1 || !Pair->Chain)
    {
        Failure=TEXT("No unique pre-input draw and D3D12 game window in the input tick");
        return false;
    }
    bArmed=false;
    return true;
}

void FViewPixelCapture::OnDrawn(UGameViewportClient& View,bool bTarget,const TCHAR*& Failure,const FIntRect* MapRect)
{
    if (!bEnabled) return;
    const auto Window=View.GetWindow();
    const auto Native=Window ? Window->GetNativeWindow() : nullptr;
    const auto Extent=View.Viewport->GetSizeXY();
    auto* Slate=FSlateApplication::Get().GetRenderer();
    if (!Slate || !Native || !Native->GetOSWindowHandle() || Extent.X<Side || Extent.Y<Side*2 ||
        !GDynamicRHI || RHIGetInterfaceType()!=ERHIInterfaceType::D3D12)
    {
        Failure=TEXT("Pixel capture needs a D3D12 game window with an in-bounds region");
        return;
    }
    FIntPoint Corner(Extent.X/2-Side/2,Extent.Y*2/3-Side/2);
    if (MapRect)
    {
        if (MapRect->Min.X<0 || MapRect->Min.Y<0 || MapRect->Max.X>Extent.X || MapRect->Max.Y>Extent.Y ||
            MapRect->Width()<Side || MapRect->Height()<Side)
        {
            Failure=TEXT("Missing an in-bounds map image for pixel capture");
            return;
        }
        Corner=FIntPoint((MapRect->Min.X+MapRect->Max.X)/2-Side/2,(MapRect->Min.Y+MapRect->Max.Y)/2-Side/2);
    }
    if (bTarget)
    {
        if (!Pair || Pair->bTargetDrawn || Pair->bMap!=(MapRect!=nullptr) || Pair->Corner!=Corner ||
            (MapRect ? GFrameCounter<=Pair->Base : GFrameCounter!=Pair->Base+1) ||
            Renderer!=Slate || Pair->Window!=Window.Get() ||
            Pair->Native!=Native->GetOSWindowHandle() || Pair->Extent!=Extent)
        {
            Failure=TEXT("The changed draw does not match its baseline window, frame or region");
            return;
        }
        if (MapRect) Pair->TargetFrame.Store(GFrameCounter);
        Pair->bTargetDrawn=true;
        return;
    }
    if (!bArmed || Pair)
    {
        Failure=TEXT("Duplicate baseline draw for pixel capture");
        return;
    }
    Pair=MakeShared<FPair,ESPMode::ThreadSafe>(*Window,Native->GetOSWindowHandle(),Extent,Corner,MapRect!=nullptr);
    Renderer=Slate;
    OnWindow=Slate->OnSlateWindowRendered().AddLambda([State=Pair](SWindow& Actual,void* Resource)
    {
        State->CheckWindow(Actual,Resource);
    });
    OnTexture=Slate->OnAddBackBufferReadyToPresentPass().AddLambda(
        [State=Pair](FRDGBuilder& Graph,SWindow& Actual,FRDGTexture* Texture)
        {
            State->AddCopy(Graph,Actual,Texture);
        });
}

bool FViewPixelCapture::Pending() const
{
    if (!Pair || Pair->Complete.Load()) return false;
    ENQUEUE_RENDER_COMMAND(PollViewPixelRegion)([State=Pair](FRHICommandListImmediate&)
    {
        State->Poll();
    });
    return true;
}

bool FViewPixelCapture::Record(FAutomationTestBase& Test,int32 Sample,uint64 Input,uint64 Frame)
{
    if (!bEnabled) return true;
    const auto Result=Pair;
    Detach();
    if (!Result || !Result->Complete.Load() || Result->bTextureError || Result->Bytes.Num()!=2*PlaneBytes ||
        Result->bWindowError || !Result->bTargetDrawn || Result->TargetFrame.Load()!=Frame ||
        Result->Windows[0]!=1 || Result->Windows[1]!=1 || !Result->Chain)
    {
        Test.AddError(TEXT("Missing or ambiguous D3D12 backbuffer pair, resize or swap chain change"));
        return false;
    }
    const uint32 PID=FPlatformProcess::GetCurrentProcessId();
    const auto Path=FPaths::Combine(Directory,FString::Printf(TEXT("%u-%d-%llu.raw"),PID,Sample,Frame));
    if (!IFileManager::Get().MakeDirectory(*Directory,true) ||
        !FFileHelper::SaveArrayToFile(Result->Bytes,*Path,&IFileManager::Get(),FILEWRITE_NoReplaceExisting))
    {
        Test.AddError(TEXT("Could not save the unique pixel capture file"));
        return false;
    }
    // Two tightly packed planes in native little-endian BGRA8 or R10G10B10A2
    // order, baseline first. Ignore alpha. A zero count is valid evidence too.
    int32 Changed=0;
    const uint32 Mask=Result->Format==8 ? 0x00ffffffu : 0x3fffffffu;
    for (int32 I=0;I<PixelCount;++I)
    {
        uint32 Before,After;
        FMemory::Memcpy(&Before,Result->Bytes.GetData()+I*4,4);
        FMemory::Memcpy(&After,Result->Bytes.GetData()+PlaneBytes+I*4,4);
        if ((Before^After)&Mask) ++Changed;
    }
    Test.AddInfo(FString::Printf(TEXT("ViewPixels Sample=%d PID=%u Input=%llu Base=%llu Frame=%llu Chain=%llu ")
        TEXT("Width=%d Height=%d X=%d Y=%d Size=%d Format=%d Changed=%d"),
        Sample,PID,Input,Result->Base,Frame,Result->Chain,Result->Extent.X,Result->Extent.Y,
        Result->Corner.X,Result->Corner.Y,Side,Result->Format,Changed));
    return true;
}
#endif

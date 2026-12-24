#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Combat/CombatWorldFixture.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatAudioCheck,"UEgame.B06.World.CombatAudio",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FCombatAudioCheck::RunTest(const FString&)
{
    using Cue=EWorldAudioCue;
    using Domain=EWorldAudioDomain;
    FCombatWorldFixture F;
    if (!F.Open({92,0,0},{1000,600,0},{480,0,0})) return false;
    const auto Read=[&](FWorldAudioBinding Binding=FWorldAudioBinding{81,1,0})
    {
        FWorldAudioFrame Out;
        Out.World=Binding;
        F.Driver->AppendAudioFrame(Out);
        return Out;
    };
    const auto Empty=[](const FWorldAudioFrame& Frame)
    {
        return Frame.Sources.IsEmpty() && Frame.Events.IsEmpty() && Frame.Loops.IsEmpty();
    };
    if (!F.Queue(EPlayerAttack::Rock) || !F.Step(.01f)) return false;
    const auto Blocked=Read();
    if (!TestTrue(TEXT("A blocked muzzle keeps seven registered sources and emits nothing"),
        Blocked.Sources.Num()==7 && Blocked.Events.IsEmpty() && Blocked.Loops.IsEmpty())) return false;
    for (int32 I=0;I<Blocked.Sources.Num();++I)
    {
        const auto& Source=Blocked.Sources[I];
        if (!TestTrue(TEXT("Every combatant has its own persistent combat anchor"),
            Source.Entity==F.Keys[I].Entity && Source.Domain==Domain::Combat && Source.BindingRevision &&
            Source.Anchor.Get()==F.Characters[I]->GetRootComponent())) return false;
    }

    bool bEscaped=false;
    F.AcceptBatch=[&](const FCombatBatch&){bEscaped|=!Empty(Read());return true;};
    if (!F.Queue(EPlayerAttack::Horizontal) || !F.Step(.01f) || !F.Step(.17f)) return false;
    if (!TestTrue(TEXT("Unaccepted steps, foreign runs, epochs and recovery generations cannot drain the queue"),
        !bEscaped && Empty(Read({82,1,0})) && Empty(Read({81,2,0})) && Empty(Read({81,1,1})))) return false;
    const auto Strike=Read();
    if (!TestTrue(TEXT("Committed swing, hit and defeat are spatial and strictly ordered"),
        Strike.Events.Num()==3 && Strike.Events[0].Cue==WorldAudioCueId(Cue::SwordSwing) &&
        Strike.Events[0].Source.Entity==1 && Strike.Events[1].Cue==WorldAudioCueId(Cue::Hit) &&
        Strike.Events[1].Source.Entity==3 && Strike.Events[2].Cue==WorldAudioCueId(Cue::Defeat) &&
        Strike.Events[2].Source.Entity==3 && Strike.Events[0].Serial>0 &&
        Strike.Events[0].Serial<Strike.Events[1].Serial && Strike.Events[1].Serial<Strike.Events[2].Serial &&
        Strike.Events[1].Position.Equals(F.Characters[2]->GetActorLocation()) &&
        Strike.Events[2].Position.Equals(Strike.Events[1].Position) && Read().Events.IsEmpty())) return false;

    if (!F.Queue(EPlayerAttack::Rock) || !F.Queue(EPlayerAttack::Fireball,-FVector::ForwardVector) ||
        !F.Step(.01f)) return false;
    const auto Shots=Read();
    if (!TestTrue(TEXT("Two launches emit two distinct casts plus one loop per live projectile"),
        Shots.Events.Num()==2 && Shots.Loops.Num()==2 && Shots.Events[0].Cue==WorldAudioCueId(Cue::Cast) &&
        Shots.Events[1].Cue==Shots.Events[0].Cue && Shots.Events[0].Serial>Strike.Events[2].Serial &&
        Shots.Events[0].Serial<Shots.Events[1].Serial)) return false;
    for (int32 I=0;I<2;++I)
    {
        const auto& Loop=Shots.Loops[I];
        if (!TestTrue(TEXT("Projectile anchors track their own flight with a stable slot"),
            Loop.Source.Domain==Domain::Projectile && Loop.Source.Entity==uint64(101+I) &&
            Loop.Source.Anchor.IsValid() && Loop.Slot==TEXT("flight") &&
            Loop.Cue==WorldAudioCueId(Cue::ProjectileFlight))) return false;
    }
    if (!F.Step(.22f)) return false;
    const auto Impact=Read();
    if (!TestTrue(TEXT("First impact retires only its loop and emits the victim's damage once"),
        !bEscaped && Impact.Events.Num()==2 && Impact.Events[0].Cue==WorldAudioCueId(Cue::Hit) &&
        Impact.Events[0].Source.Entity==4 && Impact.Events[1].Cue==WorldAudioCueId(Cue::Defeat) &&
        Impact.Loops.Num()==1 && Impact.Loops[0].Source.Anchor==Shots.Loops[1].Source.Anchor)) return false;
    if (!F.Queue(EPlayerAttack::Rock,-FVector::RightVector) || !F.Step(.01f)) return false;
    F.Driver->DiscardPendingAudio();
    const auto Quiet=Read();
    if (!TestTrue(TEXT("Discarding short sounds preserves the current physical flights"),
        Quiet.Events.IsEmpty() && Quiet.Loops.Num()==2)) return false;

    F.AcceptBatch=[&](const FCombatBatch&){bEscaped|=!Empty(Read());return false;};
    if (!F.Queue(EPlayerAttack::Rock,-FVector::RightVector)) return false;
    AddExpectedError(TEXT("lost a required binding or failed validation"),EAutomationExpectedErrorFlags::Contains,1);
    if (!TestTrue(TEXT("A rejected settlement publishes neither its attack nor the uncommitted roster"),
        !F.Step(.01f) && !bEscaped && Empty(Read()))) return false;
    F.Driver->StopRun();
    return TestTrue(TEXT("A stopped run has no persistent audio sources"),Empty(Read()));
}
#endif

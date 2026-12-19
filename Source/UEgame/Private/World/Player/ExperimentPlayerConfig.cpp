#include "World/Player/ExperimentPlayerConfig.h"
#include "InputAction.h"
#include "InputMappingContext.h"

UInputAction* UExperimentPlayerConfig::Action(FName Name) const
{
    return Actions.FindRef(Name);
}
bool UExperimentPlayerConfig::IsConfigured() const
{
    for (const float Value : {WalkEnter,JogEnter,MouseDegrees,StickDegreesPerSecond,MaxPitchDegrees,ArmLengthCm,
        EyeHeightCm,EyeProbeCm,QuickstepCm,QuickstepSeconds,QuickstepProtection,RollCm,RollSeconds,RollProtection})
        if (!FMath::IsFinite(Value)) return false;
    if (!Gameplay || !MapInspect || Gameplay == MapInspect || !(0.f < WalkEnter && WalkEnter < JogEnter && JogEnter < 1.f) ||
        !(MaxPitchDegrees > 0 && MaxPitchDegrees < 90) || !(EyeProbeCm > 0 && EyeHeightCm > EyeProbeCm && ArmLengthCm > 0) ||
        !(MouseDegrees > 0 && StickDegreesPerSecond > 0 && QuickstepCm > 0 && RollCm > 0 && QuickstepSeconds > 0 &&
          RollSeconds > 0 && QuickstepProtection > 0 && RollProtection > 0)) return false;
    TSet<const UInputAction*> Seen;
    for (const auto& Pair : Actions)
    {
        if (!IsValid(Pair.Value) || Seen.Contains(Pair.Value)) return false;
        Seen.Add(Pair.Value);
    }
    const auto Present = [&](const UInputMappingContext* Context, FName Name) {
        const auto* Required = Action(Name);
        const bool bVector = Name == TEXT("Move") || Name == TEXT("MoveStick") || Name == TEXT("LookMouse") ||
            Name == TEXT("LookStick") || Name == TEXT("RotateMouse") || Name == TEXT("RotateStick");
        const auto Expected = bVector ? EInputActionValueType::Axis2D :
            Name == TEXT("Zoom") ? EInputActionValueType::Axis1D : EInputActionValueType::Boolean;
        return IsValid(Required) && Required->ValueType == Expected && Context->GetMappings().ContainsByPredicate(
            [Required](const auto& M) { return M.Action == Required && M.Key.IsValid(); });
    };
    for (const TCHAR* Name : {TEXT("Move"),TEXT("MoveStick"),TEXT("LookMouse"),TEXT("LookStick"),TEXT("Walk"),
        TEXT("Run"),TEXT("Jump"),TEXT("Dodge"),TEXT("SwitchView"),TEXT("Map"),TEXT("Horizontal"),TEXT("Vertical"),
        TEXT("Fireball"),TEXT("Rock")}) if (!Present(Gameplay,Name)) return false;
    for (const TCHAR* Name : {TEXT("Map"),TEXT("Drag"),TEXT("RotateMouse"),TEXT("RotateStick"),TEXT("Zoom")})
        if (!Present(MapInspect,Name)) return false;
    return true;
}

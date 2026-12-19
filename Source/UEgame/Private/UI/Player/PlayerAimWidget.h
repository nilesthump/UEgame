#pragma once
#include "Blueprint/UserWidget.h"
#include "PlayerAimWidget.generated.h"

UCLASS()
class UPlayerAimWidget final : public UUserWidget
{
    GENERATED_BODY()
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
};

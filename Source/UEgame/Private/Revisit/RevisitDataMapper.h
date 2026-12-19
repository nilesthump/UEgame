#pragma once
#include "experiment/Revisit/RevisitRules.h"

class UExperimentSubsystem;
class AExperimentWorldDirector;
class URevisitPresentationComponent;
struct FPreparedRevisitLayout;

struct FRevisitDataMapper
{
    static experiment::RevisitSample Capture(UExperimentSubsystem& Host, AExperimentWorldDirector& Director,
        const FPreparedRevisitLayout& Layout, URevisitPresentationComponent& Presentation);
};

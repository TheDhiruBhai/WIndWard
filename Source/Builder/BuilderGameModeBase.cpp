#include "BuilderGameModeBase.h"

#include "CityCameraPawn.h"
#include "CityPlayerController.h"

ABuilderGameModeBase::ABuilderGameModeBase()
{
	DefaultPawnClass = ACityCameraPawn::StaticClass();
	PlayerControllerClass = ACityPlayerController::StaticClass();
}

#include "BuilderGameModeBase.h"

#include "CityCameraPawn.h"
#include "CityPlayerController.h"
#include "WindwardHUD.h"

ABuilderGameModeBase::ABuilderGameModeBase()
{
	DefaultPawnClass = ACityCameraPawn::StaticClass();
	PlayerControllerClass = ACityPlayerController::StaticClass();
	HUDClass = AWindwardHUD::StaticClass();
}

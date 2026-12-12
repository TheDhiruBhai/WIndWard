#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "WindwardHUD.generated.h"

class AGridManager;
class AWindwardSimulation;

/**
 * Draws the Windward wind dial in the top-right corner: a white arrow for today's wind and a brown arrow
 * for where smoke drifts this month (longer = pushed harder). Arrows follow the camera, so they always
 * point the way the wind blows on screen. Set as the game mode's HUD class.
 */
UCLASS(Blueprintable)
class BUILDER_API AWindwardHUD : public AHUD
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Wind Dial")
	bool bShowWindDial = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Wind Dial", meta = (ClampMin = "16"))
	float DialRadius = 44.0f;

	/** Distance of the dial's centre from the top-right corner of the screen, in pixels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Wind Dial")
	FVector2D DialOffsetFromTopRight = FVector2D(84.0f, 84.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Wind Dial")
	FLinearColor WindColor = FLinearColor(0.92f, 0.95f, 0.96f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Wind Dial")
	FLinearColor SmokeColor = FLinearColor(0.69f, 0.54f, 0.38f, 1.0f);

	virtual void DrawHUD() override;

private:
	FVector2D ScreenDirection(float GridDegrees) const;
	void DrawArrow(const FVector2D& Center, const FVector2D& Dir, float Length, const FLinearColor& Color, float Thickness);

	UPROPERTY()
	TObjectPtr<AWindwardSimulation> Simulation;

	UPROPERTY()
	TObjectPtr<AGridManager> GridManager;
};

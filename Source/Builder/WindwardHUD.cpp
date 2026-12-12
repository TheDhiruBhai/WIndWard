#include "WindwardHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "GridManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "WindwardSimulation.h"

void AWindwardHUD::DrawHUD()
{
	Super::DrawHUD();

	// Developer aid: launch with -WindwardShot to save one screenshot to Saved/Screenshots after 12 seconds.
	static bool bShotTaken = false;
	if (!bShotTaken && GetWorld() && GetWorld()->GetTimeSeconds() > 12.0f && FParse::Param(FCommandLine::Get(), TEXT("WindwardShot")))
	{
		bShotTaken = true;
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots/WindwardShot.png"), false, false);
	}

	if (!bShowWindDial || !Canvas)
	{
		return;
	}
	if (!Simulation)
	{
		Simulation = Cast<AWindwardSimulation>(UGameplayStatics::GetActorOfClass(GetWorld(), AWindwardSimulation::StaticClass()));
		GridManager = Cast<AGridManager>(UGameplayStatics::GetActorOfClass(GetWorld(), AGridManager::StaticClass()));
		if (!Simulation)
		{
			return;
		}
	}

	const FWindwardMetrics M = Simulation->GetMetrics();
	const float R = DialRadius;
	const FVector2D Center(Canvas->SizeX - DialOffsetFromTopRight.X, DialOffsetFromTopRight.Y);

	// Backing panel and ring.
	DrawRect(FLinearColor(0.05f, 0.10f, 0.13f, 0.78f), Center.X - R - 14.0f, Center.Y - R - 14.0f, 2.0f * R + 28.0f, 2.0f * R + 58.0f);
	const int32 Segments = 40;
	for (int32 i = 0; i < Segments; ++i)
	{
		const float A0 = 2.0f * PI * i / Segments;
		const float A1 = 2.0f * PI * (i + 1) / Segments;
		DrawLine(Center.X + FMath::Cos(A0) * R, Center.Y + FMath::Sin(A0) * R, Center.X + FMath::Cos(A1) * R, Center.Y + FMath::Sin(A1) * R,
			FLinearColor(0.6f, 0.68f, 0.72f, 0.8f), 1.5f);
	}

	// Brown: where smoke drifts this month (longer = pushed harder). White: today's wind.
	const float SmokeLength = R * (0.35f + 0.3f * FMath::Clamp(M.SmokePush, 0.0f, 2.0f));
	DrawArrow(Center, ScreenDirection(M.SmokeDriftDegrees), SmokeLength, SmokeColor, 6.0f);
	DrawArrow(Center, ScreenDirection(M.WindTowardDegrees), R * 0.9f, WindColor, 2.5f);

	// Labels.
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	static const TCHAR* Strength[] = { TEXT("Calm"), TEXT("Medium"), TEXT("Strong") };
	const FString Line1 = FString::Printf(TEXT("Wind: %s"), Strength[static_cast<int32>(M.Wind)]);
	const FString Line2 = M.SmokePush < 0.3f ? TEXT("Smoke: hangs around") : TEXT("Brown: smoke drift");
	float W1 = 0.0f, H1 = 0.0f, W2 = 0.0f, H2 = 0.0f;
	GetTextSize(Line1, W1, H1, Font);
	GetTextSize(Line2, W2, H2, Font);
	DrawText(Line1, WindColor, Center.X - W1 * 0.5f, Center.Y + R + 8.0f, Font);
	DrawText(Line2, SmokeColor, Center.X - W2 * 0.5f, Center.Y + R + 10.0f + H1, Font);
}

FVector2D AWindwardHUD::ScreenDirection(float GridDegrees) const
{
	// Grid +X / +Y match world +X / +Y. Project a world-space step onto the screen so the arrow follows the camera.
	const float Rad = FMath::DegreesToRadians(GridDegrees);
	const FVector WorldDir(FMath::Cos(Rad), FMath::Sin(Rad), 0.0f);
	const FVector Origin = GridManager ? GridManager->GetActorLocation() : FVector::ZeroVector;
	FVector2D S0, S1;
	if (PlayerOwner && PlayerOwner->ProjectWorldLocationToScreen(Origin, S0) && PlayerOwner->ProjectWorldLocationToScreen(Origin + WorldDir * 1000.0f, S1))
	{
		const FVector2D Dir = S1 - S0;
		if (!Dir.IsNearlyZero())
		{
			return Dir.GetSafeNormal();
		}
	}
	return FVector2D(WorldDir.X, WorldDir.Y);
}

void AWindwardHUD::DrawArrow(const FVector2D& Center, const FVector2D& Dir, float Length, const FLinearColor& Color, float Thickness)
{
	const FVector2D Tail = Center - Dir * Length * 0.55f;
	const FVector2D Tip = Center + Dir * Length;
	DrawLine(Tail.X, Tail.Y, Tip.X, Tip.Y, Color, Thickness);
	const float Head = FMath::Max(8.0f, Thickness * 2.6f);
	for (const float Turn : { 2.5f, -2.5f })
	{
		const FVector2D Side(Dir.X * FMath::Cos(Turn) - Dir.Y * FMath::Sin(Turn), Dir.X * FMath::Sin(Turn) + Dir.Y * FMath::Cos(Turn));
		DrawLine(Tip.X, Tip.Y, Tip.X + Side.X * Head, Tip.Y + Side.Y * Head, Color, Thickness);
	}
}

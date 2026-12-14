#include "WindwardHUD.h"

#include "CityPlayerController.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "GridManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "WindwardBuildingData.h"
#include "WindwardSimulation.h"

namespace
{
	const FLinearColor ColText(0.90f, 0.94f, 0.95f, 1.0f);
	const FLinearColor ColMuted(0.55f, 0.64f, 0.68f, 1.0f);
	const FLinearColor ColGood(0.40f, 0.86f, 0.52f, 1.0f);
	const FLinearColor ColWarn(0.98f, 0.76f, 0.30f, 1.0f);
	const FLinearColor ColBad(0.97f, 0.42f, 0.36f, 1.0f);
	const FLinearColor ColTrack(1.0f, 1.0f, 1.0f, 0.10f);

	FLinearColor Grade(float Value, float Target)
	{
		return Value >= Target ? ColGood : Value >= Target * 0.75f ? ColWarn : ColBad;
	}

	FString Thousands(int32 Value)
	{
		return FText::AsNumber(Value).ToString();
	}

	const TCHAR* MonthName(int32 Month)
	{
		static const TCHAR* Names[] = { TEXT("Jan"), TEXT("Feb"), TEXT("Mar"), TEXT("Apr"), TEXT("May"), TEXT("Jun"),
			TEXT("Jul"), TEXT("Aug"), TEXT("Sep"), TEXT("Oct"), TEXT("Nov"), TEXT("Dec") };
		return Names[FMath::Clamp(Month - 1, 0, 11)];
	}
}

void AWindwardHUD::BeginPlay()
{
	Super::BeginPlay();
	EnsureRefs();
}

bool AWindwardHUD::EnsureRefs()
{
	if (!Simulation)
	{
		Simulation = Cast<AWindwardSimulation>(UGameplayStatics::GetActorOfClass(GetWorld(), AWindwardSimulation::StaticClass()));
		GridManager = Cast<AGridManager>(UGameplayStatics::GetActorOfClass(GetWorld(), AGridManager::StaticClass()));
	}
	if (Simulation && !bBoundEvents)
	{
		bBoundEvents = true;
		Simulation->OnMessage.AddDynamic(this, &AWindwardHUD::HandleSimMessage);
		Simulation->OnGameEnded.AddDynamic(this, &AWindwardHUD::HandleGameEnded);
		if (bReplaceDebugText)
		{
			Simulation->bShowDebugOnScreen = false;
		}
	}
	return Simulation != nullptr;
}

void AWindwardHUD::HandleSimMessage(const FText& Speaker, const FText& Message)
{
	PushToast(Message.ToString(), ColText, Speaker.ToString());
}

void AWindwardHUD::HandleGameEnded(bool bWon, const FText& Reason)
{
	EndBanner = FString::Printf(TEXT("%s\n%s"), bWon ? TEXT("The island made it!") : TEXT("Game over"), *Reason.ToString());
}

void AWindwardHUD::PushToast(const FString& Text, FLinearColor Color, const FString& Speaker)
{
	FToast T;
	T.Text = Text;
	T.Speaker = Speaker;
	T.Color = Color;
	T.Time = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	Toasts.Add(T);
	while (Toasts.Num() > 4)
	{
		Toasts.RemoveAt(0);
	}
}

void AWindwardHUD::AddWorldText(FVector WorldLocation, const FString& Text, FLinearColor Color)
{
	FWorldText T;
	T.Location = WorldLocation;
	T.Text = Text;
	T.Color = Color;
	T.Time = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	WorldTexts.Add(T);
}

void AWindwardHUD::DrawWorldTexts(float S)
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	WorldTexts.RemoveAll([Now](const FWorldText& T) { return Now - T.Time > 2.2; });
	UFont* Font = GEngine->GetSmallFont();
	for (const FWorldText& T : WorldTexts)
	{
		FVector2D P;
		if (!PlayerOwner || !PlayerOwner->ProjectWorldLocationToScreen(T.Location, P))
		{
			continue;
		}
		const float Age = static_cast<float>(Now - T.Time);
		const float Alpha = FMath::Clamp(FMath::Min(Age * 6.0f, (2.2f - Age) * 2.0f), 0.0f, 1.0f);
		const float Rise = 70.0f * S * FMath::Sqrt(Age / 2.2f);
		DrawLabel(T.Text, P.X + 1.5f * S, P.Y - Rise + 1.5f * S, FLinearColor(0, 0, 0, Alpha * 0.7f), Font, 1.5f * S, true);
		DrawLabel(T.Text, P.X, P.Y - Rise, FLinearColor(T.Color.R, T.Color.G, T.Color.B, Alpha), Font, 1.5f * S, true);
	}
}

bool AWindwardHUD::HandleClick(const FVector2D& ScreenPos)
{
	if (!bShowUI)
	{
		return false;
	}
	for (const FButton& B : Buttons)
	{
		if (B.Rect.IsInside(ScreenPos))
		{
			const TFunction<void()> Click = B.OnClick;
			if (Click)
			{
				Click();
			}
			return true;
		}
	}
	return IsOverUI(ScreenPos);
}

bool AWindwardHUD::IsOverUI(const FVector2D& ScreenPos) const
{
	if (!bShowUI)
	{
		return false;
	}
	for (const FBox2D& P : Panels)
	{
		if (P.IsInside(ScreenPos))
		{
			return true;
		}
	}
	return false;
}

float AWindwardHUD::Roll(FName Key, float Target)
{
	float* Current = Rolled.Find(Key);
	if (!Current)
	{
		Rolled.Add(Key, Target);
		return Target;
	}
	*Current = FMath::Abs(*Current - Target) < 0.05f ? Target : FMath::FInterpTo(*Current, Target, DeltaSeconds, NumberRollSpeed);
	return *Current;
}

// ============================================================ Drawing helpers

void AWindwardHUD::DrawPanel(float X, float Y, float W, float H, const FLinearColor& Color)
{
	DrawRect(Color, X, Y, W, H);
	Panels.Add(FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)));
}

void AWindwardHUD::DrawLabel(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale, bool bCentered)
{
	if (bCentered)
	{
		float W = 0.0f, H = 0.0f;
		GetTextSize(Text, W, H, Font, Scale);
		X -= W * 0.5f;
	}
	DrawText(Text, Color, X, Y, Font, Scale);
}

void AWindwardHUD::DrawStars(float X, float Y, int32 Stars, float S)
{
	const float Size = 7.0f * S;
	for (int32 i = 0; i < 3; ++i)
	{
		const float SX = X + i * (Size + 4.0f * S);
		DrawRect(i < Stars ? FLinearColor(1.0f, 0.82f, 0.30f, 1.0f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.15f), SX, Y, Size, Size);
	}
}

void AWindwardHUD::AddButton(float X, float Y, float W, float H, TFunction<void()> OnClick)
{
	FButton B;
	B.Rect = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H));
	B.OnClick = MoveTemp(OnClick);
	Buttons.Add(MoveTemp(B));
	Panels.Add(FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)));
}

void AWindwardHUD::DrawCard(float X, float Y, float W, float H, const FString& Label, const FString& Value, const FLinearColor& ValueColor,
	float Bar, const FLinearColor& BarColor, float Target, int32 Stars, float S)
{
	UFont* Small = GEngine->GetSmallFont();
	DrawRect(FLinearColor(1.0f, 1.0f, 1.0f, 0.05f), X, Y, W, H);
	DrawLabel(Label, X + 10.0f * S, Y + 6.0f * S, ColMuted, Small, 1.0f * S);
	DrawLabel(Value, X + 10.0f * S, Y + 20.0f * S, ValueColor, Small, 1.6f * S);
	if (Stars >= 0)
	{
		DrawStars(X + W - 40.0f * S, Y + 10.0f * S, Stars, S);
	}
	if (Bar >= 0.0f)
	{
		const float BX = X + 10.0f * S, BY = Y + H - 11.0f * S, BW = W - 20.0f * S, BH = 4.0f * S;
		DrawRect(ColTrack, BX, BY, BW, BH);
		DrawRect(BarColor, BX, BY, BW * FMath::Clamp(Bar, 0.0f, 1.0f), BH);
		if (Target > 0.0f)
		{
			DrawRect(ColText, BX + BW * FMath::Clamp(Target, 0.0f, 1.0f) - 1.0f, BY - 3.0f * S, 2.0f, BH + 6.0f * S);
		}
	}
}

// ============================================================ Main

void AWindwardHUD::DrawHUD()
{
	Super::DrawHUD();

	// Developer aid: launch with -WindwardShot to save one screenshot to Saved/Screenshots after 12 seconds.
	static bool bShotTaken = false;
	if (!bShotTaken && GetWorld() && GetWorld()->GetTimeSeconds() > 12.0f && FParse::Param(FCommandLine::Get(), TEXT("WindwardShot")))
	{
		bShotTaken = true;
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots/WindwardShot.png"), true, false);
	}

	Buttons.Reset();
	Panels.Reset();
	if (!Canvas || !GEngine || !EnsureRefs())
	{
		return;
	}

	const double Now = GetWorld()->GetRealTimeSeconds();
	DeltaSeconds = LastDrawTime > 0.0 ? static_cast<float>(Now - LastDrawTime) : 0.0f;
	LastDrawTime = Now;

	const float S = UIScale > 0.0f ? UIScale : FMath::Max(0.6f, Canvas->SizeY / 1080.0f);
	if (!bShowUI)
	{
		return;
	}

	DrawWorldTexts(S);
	DrawTopBar(S);
	DrawToolbar(S);
	DrawToasts(S);
	if (bShowWindDial)
	{
		DrawWindDial(S);
	}
	DrawHoverCard(S);

	if (!EndBanner.IsEmpty())
	{
		const float W = 520.0f * S, H = 110.0f * S;
		const float X = (Canvas->SizeX - W) * 0.5f, Y = Canvas->SizeY * 0.35f;
		DrawPanel(X, Y, W, H, PanelColor);
		DrawRect(AccentColor, X, Y, W, 3.0f * S);
		FString First, Rest;
		EndBanner.Split(TEXT("\n"), &First, &Rest);
		DrawLabel(First, X + W * 0.5f, Y + 20.0f * S, ColText, GEngine->GetSmallFont(), 2.2f * S, true);
		DrawLabel(Rest, X + W * 0.5f, Y + 70.0f * S, ColMuted, GEngine->GetSmallFont(), S, true);
	}
}

void AWindwardHUD::DrawTopBar(float S)
{
	const FWindwardMetrics M = Simulation->GetMetrics();
	int32 G7 = 0, G9 = 0, G11 = 0, G13 = 0;
	Simulation->GetGoalStars(G7, G9, G11, G13);
	UFont* Small = GEngine->GetSmallFont();

	const float H = 70.0f * S;
	DrawPanel(0.0f, 0.0f, Canvas->SizeX, H, PanelColor);
	DrawRect(AccentColor, 0.0f, H - 2.0f * S, Canvas->SizeX, 2.0f * S);

	// Title, date and speed.
	float X = 18.0f * S;
	DrawLabel(TEXT("WINDWARD"), X, 8.0f * S, AccentColor, Small, 1.7f * S);
	const FString Speed = Simulation->IsPaused() ? TEXT("PAUSED") : FString::Printf(TEXT("x%.0f"), Simulation->GetSpeed());
	DrawLabel(FString::Printf(TEXT("%s %d   %02d:00   %s"), MonthName(M.Month), M.Year, M.Hour, M.bDaylight ? TEXT("Day") : TEXT("Night")),
		X, 38.0f * S, ColText, Small, 1.0f * S);
	DrawLabel(Speed, X + 150.0f * S, 38.0f * S, Simulation->IsPaused() ? ColWarn : ColMuted, Small, 1.0f * S);
	X += 215.0f * S;

	const float CW = 150.0f * S, CH = 56.0f * S, CY = 7.0f * S, Gap = 8.0f * S;

	const int32 Money = FMath::RoundToInt(Roll(TEXT("Money"), static_cast<float>(M.Money)));
	DrawCard(X, CY, CW, CH, FString::Printf(TEXT("MONEY   %+d/mo"), M.LastMonthNet), Thousands(Money),
		M.Money >= 0 ? ColText : ColBad, -1.0f, ColText, 0.0f, -1, S);
	X += CW + Gap;

	const int32 People = FMath::RoundToInt(Roll(TEXT("People"), static_cast<float>(M.Population)));
	DrawCard(X, CY, CW, CH, TEXT("PEOPLE"), Thousands(People), ColText, -1.0f, ColText, 0.0f, -1, S);
	X += CW + Gap;

	const float Happy = Roll(TEXT("Happy"), M.Happiness);
	DrawCard(X, CY, CW, CH, TEXT("HAPPINESS"), FString::Printf(TEXT("%.0f"), Happy), Grade(Happy, Simulation->HappinessTarget),
		Happy / 100.0f, Grade(Happy, Simulation->HappinessTarget), Simulation->HappinessTarget / 100.0f, G11, S);
	X += CW + Gap;

	const float Clean = Roll(TEXT("Clean"), M.CleanPowerPercent);
	DrawCard(X, CY, CW, CH, TEXT("CLEAN POWER"), FString::Printf(TEXT("%.0f%%"), Clean), Grade(Clean, Simulation->CleanPowerTarget),
		Clean / 100.0f, Grade(Clean, Simulation->CleanPowerTarget), Simulation->CleanPowerTarget / 100.0f, G7, S);
	X += CW + Gap;

	const float Jobs = Roll(TEXT("Jobs"), M.JobsPercent);
	DrawCard(X, CY, CW, CH, TEXT("JOBS"), FString::Printf(TEXT("%.0f%%"), Jobs), Grade(Jobs, Simulation->JobsTarget),
		Jobs / 100.0f, Grade(Jobs, Simulation->JobsTarget), Simulation->JobsTarget / 100.0f, G9, S);
	X += CW + Gap;

	const float Used = Roll(TEXT("CO2"), M.CO2UsedTonnes);
	const float Rate = Roll(TEXT("CO2Rate"), M.CO2RateTonnesPerYear);
	const float UsedFrac = M.CarbonBudgetTonnes > 0.0f ? Used / M.CarbonBudgetTonnes : 0.0f;
	const FLinearColor CO2Color = UsedFrac < 0.5f ? ColGood : UsedFrac < 0.8f ? ColWarn : ColBad;
	DrawCard(X, CY, CW + 30.0f * S, CH, FString::Printf(TEXT("CO2   %s t/yr"), *Thousands(FMath::RoundToInt(Rate))),
		FString::Printf(TEXT("%s / %s t"), *Thousands(FMath::RoundToInt(Used)), *Thousands(FMath::RoundToInt(M.CarbonBudgetTonnes))),
		CO2Color, UsedFrac, CO2Color, 0.0f, G13, S);
	X += CW + 30.0f * S + Gap;

	// Power mix right now: stacked bar of where this hour's power comes from.
	const float Demand = Roll(TEXT("Demand"), M.DemandKW);
	const float PW = CW + 30.0f * S;
	DrawCard(X, CY, PW, CH, TEXT("POWER NOW"), FString::Printf(TEXT("%s kW"), *Thousands(FMath::RoundToInt(Demand))),
		M.ShortfallKW > 0.5f ? ColBad : ColText, -1.0f, ColText, 0.0f, -1, S);
	{
		const float Total = FMath::Max(1.0f, M.DemandKW);
		const float BX = X + 10.0f * S, BY = CY + CH - 11.0f * S, BW = PW - 20.0f * S, BH = 4.0f * S;
		DrawRect(ColTrack, BX, BY, BW, BH);
		float Off = 0.0f;
		const float UsedClean = FMath::Max(0.0f, M.SunAndWindKW - M.WastedKW);
		const TPair<float, FLinearColor> Parts[] = {
			{ UsedClean, ColGood }, { M.FromBatteriesKW, FLinearColor(0.35f, 0.65f, 0.98f, 1.0f) },
			{ M.FromCoalKW, FLinearColor(0.55f, 0.50f, 0.46f, 1.0f) }, { M.ShortfallKW, ColBad } };
		for (const TPair<float, FLinearColor>& P : Parts)
		{
			const float W = BW * FMath::Clamp(P.Key / Total, 0.0f, 1.0f - Off);
			DrawRect(P.Value, BX + BW * Off, BY, W, BH);
			Off += W / BW;
		}
		if (M.BatteryFill >= 0.0f)
		{
			DrawLabel(FString::Printf(TEXT("batt %.0f%%"), M.BatteryFill * 100.0f), X + PW - 70.0f * S, CY + 7.0f * S, ColMuted, GEngine->GetSmallFont(), 0.9f * S);
		}
	}
}

void AWindwardHUD::DrawToolbar(float S)
{
	ACityPlayerController* PC = Cast<ACityPlayerController>(PlayerOwner);
	if (!PC)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();

	struct FTool { const TCHAR* Name; EPlacementMode Mode; };
	const FTool Tools[] = {
		{ TEXT("1  Build"), EPlacementMode::Building }, { TEXT("2  Road"), EPlacementMode::Road },
		{ TEXT("3  Power line"), EPlacementMode::PowerLine }, { TEXT("4  Homes"), EPlacementMode::ZoneHomes },
		{ TEXT("5  Industry"), EPlacementMode::ZoneIndustry }, { TEXT("6  Bulldoze"), EPlacementMode::Bulldoze } };

	const float BW = 112.0f * S, BH = 40.0f * S, Gap = 6.0f * S;
	const int32 NumTools = UE_ARRAY_COUNT(Tools);
	const float RowW = NumTools * (BW + Gap) + 2.0f * (90.0f * S + Gap) + 14.0f * S;
	float X = (Canvas->SizeX - RowW) * 0.5f;
	const float Y = Canvas->SizeY - BH - 14.0f * S;
	DrawPanel(X - 10.0f * S, Y - 8.0f * S, RowW + 14.0f * S, BH + 16.0f * S, PanelColor);

	for (const FTool& T : Tools)
	{
		const bool bActive = PC->CurrentMode == T.Mode;
		DrawRect(bActive ? AccentColor * FLinearColor(1, 1, 1, 0.9f) : FLinearColor(1, 1, 1, 0.06f), X, Y, BW, BH);
		DrawLabel(T.Name, X + BW * 0.5f, Y + BH * 0.5f - 8.0f * S, bActive ? FLinearColor(0.03f, 0.08f, 0.09f, 1.0f) : ColText, Small, 1.0f * S, true);
		const EPlacementMode Mode = T.Mode;
		AddButton(X, Y, BW, BH, [PC, Mode]()
		{
			switch (Mode)
			{
			case EPlacementMode::Building: PC->SelectBuildingMode(); break;
			case EPlacementMode::Road: PC->SelectRoadMode(); break;
			case EPlacementMode::PowerLine: PC->SelectPowerLineMode(); break;
			case EPlacementMode::ZoneHomes: PC->SelectHomesZoneMode(); break;
			case EPlacementMode::ZoneIndustry: PC->SelectIndustryZoneMode(); break;
			case EPlacementMode::Bulldoze: PC->SelectBulldozeMode(); break;
			}
		});
		X += BW + Gap;
	}

	X += 14.0f * S;
	const float SW = 90.0f * S;
	const bool bPaused = Simulation->IsPaused();
	DrawRect(bPaused ? ColWarn * FLinearColor(1, 1, 1, 0.85f) : FLinearColor(1, 1, 1, 0.06f), X, Y, SW, BH);
	DrawLabel(bPaused ? TEXT("Play") : TEXT("Pause"), X + SW * 0.5f, Y + BH * 0.5f - 8.0f * S, bPaused ? FLinearColor(0.1f, 0.07f, 0.02f, 1.0f) : ColText, Small, S, true);
	AddButton(X, Y, SW, BH, [PC]() { PC->TogglePause(); });
	X += SW + Gap;
	DrawRect(FLinearColor(1, 1, 1, 0.06f), X, Y, SW, BH);
	DrawLabel(FString::Printf(TEXT("Speed x%.0f"), Simulation->GetSpeed()), X + SW * 0.5f, Y + BH * 0.5f - 8.0f * S, ColText, Small, S, true);
	AddButton(X, Y, SW, BH, [PC]() { PC->CycleSpeed(); });

	float StatusY = Y - 34.0f * S;

	// Building palette (Build mode).
	if (PC->CurrentMode == EPlacementMode::Building && PC->BuildMenu.Num() > 0)
	{
		const float CW = 168.0f * S, CH = 58.0f * S, CG = 6.0f * S;
		const int32 N = PC->BuildMenu.Num();
		const float PaletteW = N * (CW + CG) - CG;
		float PX = (Canvas->SizeX - PaletteW) * 0.5f;
		const float PY = Y - 8.0f * S - CH - 14.0f * S;
		DrawPanel(PX - 8.0f * S, PY - 8.0f * S, PaletteW + 16.0f * S, CH + 16.0f * S, PanelColor);
		for (UWindwardBuildingData* Data : PC->BuildMenu)
		{
			if (!Data)
			{
				continue;
			}
			const bool bSel = PC->SelectedBuilding == Data;
			const bool bAfford = Simulation->GetMetrics().Money >= Data->Cost;
			DrawRect(bSel ? FLinearColor(1, 1, 1, 0.16f) : FLinearColor(1, 1, 1, 0.05f), PX, PY, CW, CH);
			DrawRect(Data->GetCategoryColor(), PX, PY, CW, 4.0f * S);
			if (bSel)
			{
				DrawRect(AccentColor, PX, PY + CH - 3.0f * S, CW, 3.0f * S);
			}
			DrawLabel(Data->DisplayName.ToString(), PX + 9.0f * S, PY + 12.0f * S, ColText, Small, 1.0f * S);
			FString Info = FString::Printf(TEXT("%d coins"), Data->Cost);
			if (Data->MaxOutputKW > 0.0f)
			{
				Info += FString::Printf(TEXT("  %.0f kW"), Data->MaxOutputKW);
			}
			DrawLabel(Info, PX + 9.0f * S, PY + 33.0f * S, bAfford ? ColMuted : ColBad, Small, 0.9f * S);
			AddButton(PX, PY, CW, CH, [PC, Data]() { PC->SelectBuildingData(Data); });
			PX += CW + CG;
		}
		StatusY = PY - 34.0f * S;
	}

	// Status line: what the current tool will do.
	FString Status;
	FLinearColor StatusColor = ColText;
	switch (PC->CurrentMode)
	{
	case EPlacementMode::Building:
		Status = PC->PlacementStatus.IsEmpty() ? TEXT("Pick a building, then click beside a road.   Q / E switch,  R rotates") : PC->PlacementStatus;
		StatusColor = PC->PlacementStatus.IsEmpty() ? ColMuted : (PC->bPlacementOk ? ColGood : ColBad);
		break;
	case EPlacementMode::Road: Status = FString::Printf(TEXT("Road: click start, click end.   %d coins a cell.   Roads create buildable cells on both sides"), Simulation->RoadCostPerCell); break;
	case EPlacementMode::PowerLine: Status = TEXT("Power line: click start, click end"); break;
	case EPlacementMode::ZoneHomes: Status = TEXT("Homes zone: click two corners over road-side cells"); break;
	case EPlacementMode::ZoneIndustry: Status = TEXT("Industry zone: click two corners over road-side cells"); break;
	case EPlacementMode::Bulldoze: Status = TEXT("Bulldoze: click two corners (or one cell twice).   Esc cancels"); StatusColor = ColWarn; break;
	}
	float TW = 0.0f, TH = 0.0f;
	GetTextSize(Status, TW, TH, Small, S);
	DrawPanel((Canvas->SizeX - TW) * 0.5f - 12.0f * S, StatusY, TW + 24.0f * S, TH + 10.0f * S, PanelColor);
	DrawLabel(Status, Canvas->SizeX * 0.5f, StatusY + 5.0f * S, StatusColor, Small, S, true);
}

void AWindwardHUD::DrawHoverCard(float S)
{
	ACityPlayerController* PC = Cast<ACityPlayerController>(PlayerOwner);
	float MX = 0.0f, MY = 0.0f;
	if (!PC || !PC->GetMousePosition(MX, MY) || IsOverUI(FVector2D(MX, MY)))
	{
		return;
	}
	FWindwardBuilding B;
	if (!Simulation->GetBuildingAt(PC->GetHoveredCell(), B) || !B.Data)
	{
		return;
	}

	TArray<TPair<FString, FLinearColor>> Lines;
	const EWindwardRole BRole = B.Data->Role;
	if (BRole == EWindwardRole::Home)
	{
		Lines.Add({ B.bLivedIn ? FString::Printf(TEXT("Happiness %.0f"), B.Happiness) : FString(TEXT("Run-down, empty")),
			B.bLivedIn ? Grade(B.Happiness, Simulation->HappinessTarget) : ColMuted });
		TArray<FWindwardHappinessFactor> Factors = B.HappinessFactors;
		Factors.Sort([](const FWindwardHappinessFactor& A, const FWindwardHappinessFactor& C) { return FMath::Abs(A.Amount) > FMath::Abs(C.Amount); });
		for (int32 i = 0; i < FMath::Min(3, Factors.Num()); ++i)
		{
			Lines.Add({ FString::Printf(TEXT("%+d  %s"), Factors[i].Amount, *Factors[i].Reason.ToString()), Factors[i].Amount >= 0 ? ColGood : ColBad });
		}
	}
	else if (BRole == EWindwardRole::Solar || BRole == EWindwardRole::Wind)
	{
		Lines.Add({ FString::Printf(TEXT("Output now %.0f of %.0f kW"), Simulation->GetOutputNowKW(B.Id), B.Data->MaxOutputKW), ColGood });
		Lines.Add({ FString::Printf(TEXT("CO2 saved %.0f t"), B.CO2SavedTonnes), ColMuted });
	}
	else if (BRole == EWindwardRole::CoalPlant)
	{
		Lines.Add({ B.bOpen ? FString(TEXT("Burning coal")) : FString(TEXT("Closed")), B.bOpen ? ColBad : ColMuted });
	}
	else if (BRole == EWindwardRole::Battery)
	{
		Lines.Add({ FString::Printf(TEXT("Stored %.0f kWh"), B.BatteryChargeKWh), ColText });
	}
	if (B.Data->PowerUseKW > 0.0f)
	{
		Lines.Add({ B.bDark ? FString(TEXT("Blackout")) : B.bConnectedToPower ? FString(TEXT("Powered")) : FString(TEXT("No power connection")),
			B.bDark || !B.bConnectedToPower ? ColBad : ColMuted });
	}

	UFont* Small = GEngine->GetSmallFont();
	const float W = 270.0f * S;
	const float LineH = 19.0f * S;
	const float H = 38.0f * S + Lines.Num() * LineH;
	const float X = FMath::Min(MX + 20.0f * S, Canvas->SizeX - W - 8.0f);
	const float Y = FMath::Min(MY + 20.0f * S, Canvas->SizeY - H - 8.0f);
	DrawRect(PanelColor, X, Y, W, H);
	DrawRect(B.Data->GetCategoryColor(), X, Y, 4.0f * S, H);
	DrawLabel(B.Data->DisplayName.ToString(), X + 14.0f * S, Y + 8.0f * S, ColText, Small, 1.3f * S);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		DrawLabel(Lines[i].Key, X + 14.0f * S, Y + 34.0f * S + i * LineH, Lines[i].Value, Small, 0.95f * S);
	}
}

void AWindwardHUD::DrawToasts(float S)
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	Toasts.RemoveAll([Now](const FToast& T) { return Now - T.Time > 7.0; });
	UFont* Small = GEngine->GetSmallFont();
	const float W = 420.0f * S;
	float Y = Canvas->SizeY - 250.0f * S;
	for (int32 i = Toasts.Num() - 1; i >= 0; --i)
	{
		const FToast& T = Toasts[i];
		const float Age = static_cast<float>(Now - T.Time);
		const float Alpha = FMath::Clamp(FMath::Min(Age * 4.0f, 7.0f - Age), 0.0f, 1.0f);
		const bool bSpeaker = !T.Speaker.IsEmpty();
		const float H = (bSpeaker ? 46.0f : 30.0f) * S;
		Y -= H + 6.0f * S;
		FLinearColor Panel = PanelColor;
		Panel.A *= Alpha;
		DrawRect(Panel, 16.0f * S, Y, W, H);
		DrawRect(FLinearColor(T.Color.R, T.Color.G, T.Color.B, Alpha), 16.0f * S, Y, 3.0f * S, H);
		float TY = Y + 7.0f * S;
		if (bSpeaker)
		{
			DrawLabel(T.Speaker, 28.0f * S, TY, FLinearColor(AccentColor.R, AccentColor.G, AccentColor.B, Alpha), Small, 0.9f * S);
			TY += 17.0f * S;
		}
		FString Text = T.Text;
		if (Text.Len() > 70)
		{
			Text = Text.Left(67) + TEXT("...");
		}
		DrawLabel(Text, 28.0f * S, TY, FLinearColor(ColText.R, ColText.G, ColText.B, Alpha), Small, 0.95f * S);
	}
}

void AWindwardHUD::DrawWindDial(float S)
{
	const FWindwardMetrics M = Simulation->GetMetrics();
	const float R = DialRadius * S;
	const FVector2D Center(Canvas->SizeX - R - 26.0f * S, 70.0f * S + R + 22.0f * S);

	DrawPanel(Center.X - R - 14.0f * S, Center.Y - R - 12.0f * S, 2.0f * R + 28.0f * S, 2.0f * R + 58.0f * S, PanelColor);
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
	DrawArrow(Center, ScreenDirection(M.SmokeDriftDegrees), SmokeLength, SmokeColor, 6.0f * S);
	DrawArrow(Center, ScreenDirection(M.WindTowardDegrees), R * 0.9f, WindColor, 2.5f * S);

	UFont* Font = GEngine->GetSmallFont();
	static const TCHAR* Strength[] = { TEXT("Calm"), TEXT("Medium"), TEXT("Strong") };
	DrawLabel(FString::Printf(TEXT("Wind: %s"), Strength[static_cast<int32>(M.Wind)]), Center.X, Center.Y + R + 6.0f * S, WindColor, Font, 0.9f * S, true);
	DrawLabel(M.SmokePush < 0.3f ? TEXT("Smoke hangs") : TEXT("Brown: smoke"), Center.X, Center.Y + R + 22.0f * S, SmokeColor, Font, 0.9f * S, true);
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

#include "WindwardHUD.h"

#include "CityPlayerController.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "GridManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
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
	/** Goal scores and the Quotient. */
	const FLinearColor ColScore(1.0f, 0.82f, 0.30f, 1.0f);
	const FLinearColor ColTrack(1.0f, 1.0f, 1.0f, 0.10f);

	FLinearColor Grade(float Value, float Target)
	{
		return Value >= Target ? ColGood : Value >= Target * 0.75f ? ColWarn : ColBad;
	}

	FString Thousands(int32 Value)
	{
		return FText::AsNumber(Value).ToString();
	}

	/** Place of the Politics tab in the Town Hall panel. */
	constexpr int32 GPoliticsTab = 3;

	const TCHAR* GoalName(int32 Goal)
	{
		return Goal == 7 ? TEXT("SDG 7  Clean energy") : Goal == 9 ? TEXT("SDG 9  Jobs and industry") : Goal == 11 ? TEXT("SDG 11  Town and homes") : TEXT("SDG 13  Climate");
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
		Simulation->OnMonthPassed.AddDynamic(this, &AWindwardHUD::HandleMonthPassed);
		Simulation->OnGameReset.AddDynamic(this, &AWindwardHUD::HandleGameReset);
		Simulation->OnGameStarted.AddDynamic(this, &AWindwardHUD::OpenPromiseChoice);
		if (Simulation->HasActorBegunPlay())
		{
			// The game started before this HUD did.
			OpenPromiseChoice();
		}
		if (bReplaceDebugText)
		{
			Simulation->bShowDebugOnScreen = false;
		}
	}
	return Simulation != nullptr;
}

void AWindwardHUD::HandleMonthPassed(const FWindwardMetrics& M)
{
	if (Simulation->GetSpeed() >= HideReportFromSpeed)
	{
		return;
	}
	const FWindwardMonthReport R = Simulation->GetLastMonthReport();
	const FWindwardLedger Ledger = Simulation->GetLastLedger();
	// Monthly lines only, like the net: one-off spending is the player's own choice.
	const FWindwardLedgerLine* Income = nullptr;
	const FWindwardLedgerLine* Cost = nullptr;
	for (const FWindwardLedgerLine& L : Ledger.Lines)
	{
		if (!L.bOneOff)
		{
			Income = L.Amount > (Income ? Income->Amount : 0) ? &L : Income;
			Cost = L.Amount < (Cost ? Cost->Amount : 0) ? &L : Cost;
		}
	}
	auto LineText = [](const TCHAR* Name, const FWindwardLedgerLine* L)
	{
		return L ? FString::Printf(TEXT("%s: %s %+d"), Name, *L->Label.ToString().ToLower(), L->Amount) : FString::Printf(TEXT("%s: none"), Name);
	};
	PushToast(FString::Printf(TEXT("%+d coins | %s | %s | Clean power %.0f%% | Support %+.1f"), R.Net, *LineText(TEXT("Top income"), Income),
		*LineText(TEXT("Top cost"), Cost), R.CleanPercent, R.SupportChange), R.Net >= 0 ? ColGood : ColBad,
		FString::Printf(TEXT("%s report"), MonthName((R.Month - 1) % 12 + 1)));
	Toasts.Last().bOpensTownHall = true;
}

void AWindwardHUD::HandleSimMessage(const FText& Speaker, const FText& Message)
{
	PushToast(Message.ToString(), ColText, Speaker.ToString());
}

void AWindwardHUD::HandleGameEnded(bool bWon, const FText& Reason)
{
	// The end screen reads the rest from the simulation. An open panel would hide it.
	bShowEndScreen = true;
	bShowTownHallPanel = false;
	bShowGoalsPanel = false;
}

void AWindwardHUD::HandleGameReset()
{
	bShowEndScreen = false;
	MenuPage = EMenuPage::None;
	Toasts.Reset();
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

void AWindwardHUD::DrawCoverPanel(float X, float Y, float W, float H)
{
	const FBox2D Box(FVector2D(X, Y), FVector2D(X + W, Y + H));
	Buttons.RemoveAll([&Box](const FButton& B) { return B.Rect.Intersect(Box); });
	DrawPanel(X, Y, W, H, FLinearColor(PanelColor.R, PanelColor.G, PanelColor.B, 0.96f));
}

void AWindwardHUD::DrawRow(const FString& Label, const FString& Value, float X, float Y, float W, const FLinearColor& Color, const FLinearColor& LabelColor, float S)
{
	UFont* Small = GEngine->GetSmallFont();
	float TW = 0.0f, TH = 0.0f;
	GetTextSize(Value, TW, TH, Small, S);
	DrawLabel(Label, X, Y, LabelColor, Small, S);
	DrawLabel(Value, X + W - TW, Y, Color, Small, S);
}

void AWindwardHUD::DrawTextButton(const FString& Label, float X, float Y, float W, float H, float S, bool bStrong, TFunction<void()> OnClick)
{
	DrawRect(bStrong ? AccentColor * FLinearColor(1.0f, 1.0f, 1.0f, 0.9f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.12f), X, Y, W, H);
	DrawLabel(Label, X + W * 0.5f, Y + H * 0.5f - 8.0f * S, bStrong ? FLinearColor(0.03f, 0.08f, 0.09f, 1.0f) : ColText, GEngine->GetSmallFont(), 1.05f * S, true);
	AddButton(X, Y, W, H, MoveTemp(OnClick));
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

void AWindwardHUD::AddButton(float X, float Y, float W, float H, TFunction<void()> OnClick)
{
	FButton B;
	B.Rect = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H));
	B.OnClick = MoveTemp(OnClick);
	Buttons.Add(MoveTemp(B));
	Panels.Add(FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)));
}

void AWindwardHUD::DrawCard(float X, float Y, float W, float H, const FString& Label, const FString& Value, const FLinearColor& ValueColor,
	float Bar, const FLinearColor& BarColor, float Target, float Score, float S)
{
	UFont* Small = GEngine->GetSmallFont();
	DrawRect(FLinearColor(1.0f, 1.0f, 1.0f, 0.05f), X, Y, W, H);
	DrawLabel(Label, X + 10.0f * S, Y + 6.0f * S, ColMuted, Small, 1.0f * S);
	DrawLabel(Value, X + 10.0f * S, Y + 20.0f * S, ValueColor, Small, 1.6f * S);
	if (Score >= 0.0f)
	{
		const FString Text = FString::Printf(TEXT("%.0f"), Score);
		float TW = 0.0f, TH = 0.0f;
		GetTextSize(Text, TW, TH, Small, 1.3f * S);
		DrawLabel(Text, X + W - 10.0f * S - TW, Y + 23.0f * S, ColScore, Small, 1.3f * S);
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

	const float S = UIScale > 0.0f ? UIScale : FMath::Max(0.7f, Canvas->SizeY / 1080.0f) * 1.08f;
	const bool bCard = Simulation->IsCardOpen();
	if (bCard && !bHadCard)
	{
		// The game waits for the card, so make sure it can be seen.
		bShowUI = true;
		bShowGoalsPanel = false;
		bShowTownHallPanel = false;
	}
	bHadCard = bCard;
	if (!bShowUI)
	{
		return;
	}

	DrawWorldTexts(S);
	DrawTopBar(S);
	DrawToolbar(S);
	DrawToasts(S, DrawMonthHint(S));
	if (bShowWindDial)
	{
		DrawWindDial(S);
	}
	DrawConstruction(S);
	DrawDistrictNames(S);
	DrawOverlayPanel(S);
	DrawMilestonePanel(S);
	DrawFieldNote(S);
	DrawInspectPanel(S);
	DrawHoverCard(S);
	if (bShowGoalsPanel)
	{
		DrawGoalsPanel(S);
	}
	// The game waits for the promise choice, so it stays in view.
	if (bShowTownHallPanel || (Simulation->IsChoosingPromises() && !bShowGoalsPanel))
	{
		DrawTownHallPanel(S);
	}
	if (bCard && !bShowGoalsPanel && !bShowTownHallPanel)
	{
		// One after the other: the year first, then the event of the new month.
		if (Simulation->IsYearCardOpen())
		{
			DrawYearCard(S);
		}
		else
		{
			DrawEventCard(S);
		}
	}
	DrawMetricTooltip(S);

	if (bShowEndScreen && !bShowGoalsPanel && !bShowTownHallPanel)
	{
		DrawEndScreen(S);
	}
	else if (Simulation->IsGameOver() && !bShowEndScreen)
	{
		const float W = 180.0f * S, H = 30.0f * S, X = (Canvas->SizeX - W) * 0.5f, Y = 84.0f * S;
		DrawCoverPanel(X, Y, W, H);
		DrawTextButton(TEXT("Show the results"), X, Y, W, H, S, true, [this]() { bShowEndScreen = true; });
	}

	// Last, so nothing covers the way out.
	{
		const float W = 90.0f * S, H = 40.0f * S, X = Canvas->SizeX - W - 14.0f * S, Y = 14.0f * S;
		DrawCoverPanel(X, Y, W, H);
		DrawTextButton(TEXT("Menu"), X, Y, W, H, S, false, [this]() { OpenMenu(); });
	}
	if (IsMenuOpen())
	{
		DrawMenu(S);
	}
}

void AWindwardHUD::SetMenuPage(EMenuPage Page)
{
	MenuPage = Page;
	if (Simulation)
	{
		Simulation->SetMenuOpen(IsMenuOpen());
	}
}

void AWindwardHUD::OpenMenu()
{
	bShowUI = true;
	SetMenuPage(EMenuPage::Main);
}

void AWindwardHUD::MenuBack()
{
	SetMenuPage(MenuPage == EMenuPage::Main ? EMenuPage::None : EMenuPage::Main);
}

void AWindwardHUD::DrawMenu(float S)
{
	Buttons.Reset();
	DrawPanel(0.0f, 0.0f, Canvas->SizeX, Canvas->SizeY, FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));

	struct FMenuButton { const TCHAR* Label; TFunction<void()> OnClick; };
	const TCHAR* Title = TEXT("MENU");
	const TCHAR* Text = TEXT("The game is paused.");
	TArray<TPair<FString, FString>> Rows;
	TArray<FMenuButton> Actions;
	const TFunction<void()> Back = [this]() { MenuBack(); };
	switch (MenuPage)
	{
	case EMenuPage::Controls:
		Title = TEXT("CONTROLS");
		Text = TEXT("");
		Rows = {
			{ TEXT("Move the view"), TEXT("W A S D, or drag with the middle mouse button") },
			{ TEXT("Turn and tilt the view"), TEXT("Drag with the right mouse button") },
			{ TEXT("Zoom"), TEXT("Mouse wheel") },
			{ TEXT("Use the tool, or inspect a building"), TEXT("Left click") },
			{ TEXT("Inspect"), TEXT("0") }, { TEXT("Build"), TEXT("1") }, { TEXT("Road"), TEXT("2") }, { TEXT("Power line"), TEXT("3") },
			{ TEXT("Homes zone"), TEXT("4") }, { TEXT("Industry zone"), TEXT("5") }, { TEXT("Bulldoze"), TEXT("6") },
			{ TEXT("Previous or next building"), TEXT("Q / E") }, { TEXT("Rotate the building"), TEXT("R") },
			{ TEXT("Pause"), TEXT("Space") }, { TEXT("Game speed"), TEXT("T") }, { TEXT("Info views"), TEXT("O") },
			{ TEXT("UN goals"), TEXT("G") }, { TEXT("Town Hall"), TEXT("M") }, { TEXT("Hide or show the panels"), TEXT("H") },
			{ TEXT("Cancel the tool, or open the menu"), TEXT("Esc") } };
#if !UE_BUILD_SHIPPING
		// Demo keys, bound under the same condition in CityPlayerController.
		Rows.Append({ { TEXT("Demo: new game at once"), TEXT("F9") }, { TEXT("Demo: clean energy"), TEXT("F10") } });
#endif
		Actions = { { TEXT("Back"), Back } };
		break;
	case EMenuPage::ConfirmNewGame:
		Title = TEXT("START A NEW GAME?");
		Text = TEXT("You lose this town. The game can't be saved.");
		Actions = { { TEXT("Yes, start a new game"), [this]()
		{
			// The reset closes the menu.
			if (ACityPlayerController* PC = Cast<ACityPlayerController>(PlayerOwner))
			{
				PC->WindwardNewGame();
			}
		} }, { TEXT("No, go back"), Back } };
		break;
	case EMenuPage::ConfirmQuit:
		Title = TEXT("QUIT THE GAME?");
		Text = TEXT("You lose this town. The game can't be saved.");
		Actions = { { TEXT("Yes, quit"), [this]() { UKismetSystemLibrary::QuitGame(this, PlayerOwner, EQuitPreference::Quit, false); } }, { TEXT("No, go back"), Back } };
		break;
	default:
		Actions = {
			{ TEXT("Resume"), Back },
			{ TEXT("Controls"), [this]() { SetMenuPage(EMenuPage::Controls); } },
			{ TEXT("New game"), [this]() { SetMenuPage(EMenuPage::ConfirmNewGame); } },
			{ TEXT("Quit"), [this]() { SetMenuPage(EMenuPage::ConfirmQuit); } } };
		break;
	}

	UFont* Small = GEngine->GetSmallFont();
	const float Pad = 24.0f * S, RowH = 21.0f * S, BtnH = 38.0f * S, BtnGap = 8.0f * S;
	const float TextH = FCString::Strlen(Text) > 0 ? 28.0f * S : 0.0f;
	const float W = (Rows.Num() > 0 ? 620.0f : 400.0f) * S;
	const float H = 58.0f * S + TextH + Rows.Num() * RowH + 12.0f * S + Actions.Num() * (BtnH + BtnGap) + Pad - BtnGap;
	const float X = (Canvas->SizeX - W) * 0.5f;
	float Y = FMath::Max(10.0f * S, (Canvas->SizeY - H) * 0.42f);
	DrawPanel(X, Y, W, H, FLinearColor(PanelColor.R, PanelColor.G, PanelColor.B, 0.97f));
	DrawRect(AccentColor, X, Y, W, 3.0f * S);
	DrawLabel(Title, X + Pad, Y + 18.0f * S, ColText, Small, 1.6f * S);
	Y += 58.0f * S;
	if (TextH > 0.0f)
	{
		DrawLabel(Text, X + Pad, Y, ColMuted, Small, S);
		Y += TextH;
	}
	for (const TPair<FString, FString>& Row : Rows)
	{
		DrawRow(Row.Key, Row.Value, X + Pad, Y, W - 2.0f * Pad, ColText, ColMuted, S);
		Y += RowH;
	}
	Y += 12.0f * S;
	for (int32 i = 0; i < Actions.Num(); ++i)
	{
		// When it asks to confirm, the safe answer is the one that stands out.
		const bool bConfirm = MenuPage == EMenuPage::ConfirmNewGame || MenuPage == EMenuPage::ConfirmQuit;
		DrawTextButton(Actions[i].Label, X + Pad, Y, W - 2.0f * Pad, BtnH, S, i == (bConfirm ? 1 : 0), Actions[i].OnClick);
		Y += BtnH + BtnGap;
	}
}

void AWindwardHUD::DrawTopBar(float S)
{
	const FWindwardMetrics M = Simulation->GetMetrics();
	const FWindwardScores Scores = Simulation->GetScores();
	UFont* Small = GEngine->GetSmallFont();

	const float H = 70.0f * S;
	DrawPanel(0.0f, 0.0f, Canvas->SizeX, H, PanelColor);
	DrawRect(AccentColor, 0.0f, H - 2.0f * S, Canvas->SizeX, 2.0f * S);

	// Title, date and speed.
	auto SpeedName = [](float Spd) -> const TCHAR*
	{
		if (Spd >= 6.0f) return TEXT("Cheetah");
		if (Spd >= 2.0f) return TEXT("Llama");
		return TEXT("Turtle");
	};
	float X = 18.0f * S;
	DrawLabel(TEXT("WINDWARD"), X, 8.0f * S, AccentColor, Small, 1.7f * S);
	const float ExactH = Simulation->GetExactHourOfDay();
	const int32 TotalMins = FMath::FloorToInt(ExactH * 60.0f) % (24 * 60);
	const int32 DispH = TotalMins / 60;
	const int32 DispM = TotalMins % 60;
	const FString Speed = Simulation->IsPaused() ? TEXT("PAUSED") : SpeedName(Simulation->GetSpeed());
	DrawLabel(FString::Printf(TEXT("%s %d   %02d:%02d   %s"), MonthName(M.Month), M.Year, DispH, DispM, M.bDaylight ? TEXT("Day") : TEXT("Night")),
		X, 38.0f * S, ColText, Small, 1.0f * S);
	DrawLabel(Speed, X + 150.0f * S, 38.0f * S, Simulation->IsPaused() ? ColWarn : ColMuted, Small, 1.0f * S);
	X += 215.0f * S;

	const float CW = 150.0f * S, CH = 56.0f * S, CY = 7.0f * S, Gap = 8.0f * S;
	CardTips.Reset();
	auto Tip = [&](float TX, float TW, const FString& Text) { CardTips.Add(TPair<FBox2D, FString>(FBox2D(FVector2D(TX, CY), FVector2D(TX + TW, CY + CH)), Text)); };

	const int32 Money = FMath::RoundToInt(Roll(TEXT("Money"), static_cast<float>(M.Money)));
	DrawCard(X, CY, CW, CH, FString::Printf(TEXT("MONEY   %+d/mo"), M.LastMonthNet), Thousands(Money),
		M.Money >= 0 ? ColText : ColBad, -1.0f, ColText, 0.0f, -1.0f, S);
	AddButton(X, CY, CW, CH, [this]() { ToggleTownHallPanel(); });
	Tip(X, CW, TEXT("Money. Income: electricity sales, taxes from employed workers, and industry. Costs: coal fuel (rises every year), upkeep, loan payments and dividends on community shares. Blackouts cut sales and industry income. Click or press M for the Town Hall: power price, loan and grant."));
	X += CW + Gap;

	const int32 People = FMath::RoundToInt(Roll(TEXT("People"), static_cast<float>(M.Population)));
	DrawCard(X, CY, CW, CH, TEXT("PEOPLE"), Thousands(People), ColText, -1.0f, ColText, 0.0f, -1.0f, S);
	Tip(X, CW, TEXT("People. Homes grow in zones when the town is happy and has jobs. Families leave very unhappy homes; a happy town fills empty ones."));
	X += CW + Gap;

	const float Happy = Roll(TEXT("Happy"), M.Happiness);
	DrawCard(X, CY, CW, CH, TEXT("SDG 11  HAPPINESS"), FString::Printf(TEXT("%.0f"), Happy), Grade(Happy, Simulation->HappinessTarget),
		Happy / 100.0f, Grade(Happy, Simulation->HappinessTarget), Simulation->HappinessTarget / 100.0f, Scores.GetGoal(11), S);
	AddButton(X, CY, CW, CH, [this]() { ToggleGoalsPanel(); });
	Tip(X, CW, TEXT("SDG 11 Happiness. Up: parks, a busy market, insulation, pride in clean power. Down: smoke, noise, blackouts, high energy bills, too few jobs, a carbon budget running out. Yellow: the goal's score (0 to 100) at the last month end. Click for its parts."));
	X += CW + Gap;

	const float Clean = Roll(TEXT("Clean"), M.CleanPowerPercent);
	DrawCard(X, CY, CW, CH, TEXT("SDG 7  CLEAN POWER"), FString::Printf(TEXT("%.0f%%"), Clean), Grade(Clean, Simulation->CleanPowerTarget),
		Clean / 100.0f, Grade(Clean, Simulation->CleanPowerTarget), Simulation->CleanPowerTarget / 100.0f, Scores.GetGoal(7), S);
	AddButton(X, CY, CW, CH, [this]() { ToggleGoalsPanel(); });
	Tip(X, CW, TEXT("SDG 7 Clean power: share of this month's power from sun, wind and batteries. Raises happiness, cuts coal fuel costs and CO2. Yellow: the goal's score (0 to 100) at the last month end. Click for its parts."));
	X += CW + Gap;

	const float Jobs = Roll(TEXT("Jobs"), M.JobsPercent);
	DrawCard(X, CY, CW, CH, TEXT("SDG 9  JOBS"), FString::Printf(TEXT("%.0f%%"), Jobs), Grade(Jobs, Simulation->JobsTarget),
		Jobs / 100.0f, Grade(Jobs, Simulation->JobsTarget), Simulation->JobsTarget / 100.0f, Scores.GetGoal(9), S);
	AddButton(X, CY, CW, CH, [this]() { ToggleGoalsPanel(); });
	Tip(X, CW, FString::Printf(TEXT("SDG 9 Jobs: %d of %d workers have a job. Jobs on offer: fossil %d, industry %d, construction %d, clean operations %d, services %d. Coal workers retrained for other work: %d of %d. Industry zones grow when jobs run short, and after you announce the coal closure also when they would without the plant. Unemployment lowers happiness and tax income. Yellow: the goal's score (0 to 100) at the last month end. Click for its parts."),
		M.Employed, M.Workers, M.Jobs.Fossil, M.Jobs.Industry, M.Jobs.Construction, M.Jobs.CleanOperations, M.Jobs.Services, Simulation->GetRetrained(), Simulation->RetrainedMax));
	X += CW + Gap;

	const float Used = Roll(TEXT("CO2"), M.CO2UsedTonnes);
	const float Rate = Roll(TEXT("CO2Rate"), M.CO2RateTonnesPerYear);
	const float UsedFrac = M.CarbonBudgetTonnes > 0.0f ? Used / M.CarbonBudgetTonnes : 0.0f;
	const FLinearColor CO2Color = UsedFrac < 0.5f ? ColGood : UsedFrac < 0.8f ? ColWarn : ColBad;
	DrawCard(X, CY, CW + 30.0f * S, CH, FString::Printf(TEXT("SDG 13  CO2  %s t/yr"), *Thousands(FMath::RoundToInt(Rate))),
		FString::Printf(TEXT("%s / %s t"), *Thousands(FMath::RoundToInt(Used)), *Thousands(FMath::RoundToInt(M.CarbonBudgetTonnes))),
		CO2Color, UsedFrac, CO2Color, 0.0f, Scores.GetGoal(13), S);
	AddButton(X, CY, CW + 30.0f * S, CH, [this]() { ToggleGoalsPanel(); });
	Tip(X, CW + 30.0f * S, TEXT("SDG 13 Carbon budget: CO2 released since 2025 against the town's budget. Coal hours spend it; new turbines and panels cost a little to build. Past 60% people start to worry. Yellow: the goal's score (0 to 100) at the last month end. Click for its parts."));
	X += CW + 30.0f * S + Gap;

	// Power mix right now: stacked bar of where this hour's power comes from.
	const float Demand = Roll(TEXT("Demand"), M.DemandKW);
	const float PW = CW + 30.0f * S;
	Tip(X, PW, FString::Printf(TEXT("Power right now. The town needs %.0f kW by day and %.0f kW in the evening (%02d:00 to %02d:00), when homes and streetlights are lit. Bar: green sun and wind, blue batteries, grey coal, red shortfall (blackout). Batteries fill from spare clean power.%s"),
		Simulation->GetTownDemandKW(false), Simulation->GetTownDemandKW(true), Simulation->EveningStartHour, Simulation->EveningEndHour,
		M.StreetlightsOffKW > 0.01f ? TEXT(" Streetlights are off now to save power.") : TEXT("")));
	DrawCard(X, CY, PW, CH, TEXT("POWER NOW"), FString::Printf(TEXT("%s kW"), *Thousands(FMath::RoundToInt(Demand))),
		M.ShortfallKW > 0.5f ? ColBad : ColText, -1.0f, ColText, 0.0f, -1.0f, S);
	{
		const float Total = FMath::Max(1.0f, M.DemandKW);
		const float BX = X + 10.0f * S, BY = CY + CH - 11.0f * S, BW = PW - 20.0f * S, BH = 4.0f * S;
		DrawRect(ColTrack, BX, BY, BW, BH);
		float Off = 0.0f;
		const TPair<float, FLinearColor> Parts[] = {
			{ M.SunAndWindKW, ColGood }, { M.FromBatteriesKW, FLinearColor(0.35f, 0.65f, 0.98f, 1.0f) },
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

static FString CostText(int32 Cost)
{
	return Cost > 0 ? FString::Printf(TEXT("%d coins"), Cost) : FString(TEXT("Free"));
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
		{ TEXT("Inspect"), EPlacementMode::Inspect }, { TEXT("1  Build"), EPlacementMode::Building }, { TEXT("2  Road"), EPlacementMode::Road },
		{ TEXT("3  Power line"), EPlacementMode::PowerLine }, { TEXT("4  Homes"), EPlacementMode::ZoneHomes },
		{ TEXT("5  Industry"), EPlacementMode::ZoneIndustry }, { TEXT("6  Bulldoze"), EPlacementMode::Bulldoze } };

	const float BW = 104.0f * S, BH = 40.0f * S, Gap = 6.0f * S;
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
			case EPlacementMode::Inspect: PC->SelectInspectMode(); break;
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
	const TCHAR* SpeedText = bPaused ? TEXT("PAUSED") : (Simulation->GetSpeed() >= 6.0f ? TEXT("Cheetah") : Simulation->GetSpeed() >= 2.0f ? TEXT("Llama") : TEXT("Turtle"));
	DrawLabel(SpeedText, X + SW * 0.5f, Y + BH * 0.5f - 8.0f * S, bPaused ? ColWarn : ColText, Small, S, true);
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
			// The selected card shows the price of the chosen way to pay.
			const int32 Cost = Simulation->GetBuildCost(Data, bSel ? PC->GetBuildOwner() : EWindwardOwner::Town);
			const bool bAfford = Cost <= 0 || Simulation->GetMetrics().Money >= Cost;
			DrawRect(bSel ? FLinearColor(1, 1, 1, 0.16f) : FLinearColor(1, 1, 1, 0.05f), PX, PY, CW, CH);
			DrawRect(Data->GetCategoryColor(), PX, PY, CW, 4.0f * S);
			if (bSel)
			{
				DrawRect(AccentColor, PX, PY + CH - 3.0f * S, CW, 3.0f * S);
			}
			DrawLabel(Data->DisplayName.ToString(), PX + 9.0f * S, PY + 12.0f * S, ColText, Small, 1.0f * S);
			FString Info = CostText(Cost);
			if (Data->MaxOutputKW > 0.0f)
			{
				Info += FString::Printf(TEXT("  %.0f kW"), Data->MaxOutputKW);
			}
			DrawLabel(Info, PX + 9.0f * S, PY + 33.0f * S, bAfford ? ColMuted : ColBad, Small, 0.9f * S);
			AddButton(PX, PY, CW, CH, [PC, Data]() { PC->SelectBuildingData(Data); });
			PX += CW + CG;
		}
		StatusY = PY - 34.0f * S;

		// Ways to pay, for buildings that offer a choice. A blocked one shows why.
		if (Simulation->CanChooseOwner(PC->SelectedBuilding))
		{
			struct FWay { const TCHAR* Name; EWindwardOwner Owner; FString Hint; };
			const UWindwardBuildingData* Data = PC->SelectedBuilding;
			const FWay Ways[] = {
				{ TEXT("Town"), EWindwardOwner::Town, TEXT("The town owns it and sells its power.") },
				{ TEXT("Shares"), EWindwardOwner::Community, FString::Printf(TEXT("Residents raise %d in %d months, for %s%% a year."),
					Data->Cost - Simulation->GetBuildCost(Data, EWindwardOwner::Community), Simulation->SharesRaiseMonths,
					*FString::SanitizeFloat(FMath::RoundToFloat(Simulation->SharesDividendPerYear * 1000.0f) / 10.0f, 0)) },
				{ TEXT("Developer"), EWindwardOwner::Developer, TEXT("A private owner sells the power.") } };
			const float WW = 300.0f * S, WH = 50.0f * S;
			const int32 NumWays = UE_ARRAY_COUNT(Ways);
			const float WaysW = NumWays * (WW + CG) - CG;
			float WX = (Canvas->SizeX - WaysW) * 0.5f;
			const float WY = PY - 8.0f * S - WH - 14.0f * S;
			DrawPanel(WX - 8.0f * S, WY - 8.0f * S, WaysW + 16.0f * S, WH + 16.0f * S, PanelColor);
			for (const FWay& Way : Ways)
			{
				FText Why;
				const bool bOk = Simulation->CanPayAs(Data, Way.Owner, Why);
				const bool bChosen = PC->GetBuildOwner() == Way.Owner;
				const FString Price = CostText(Simulation->GetBuildCost(Data, Way.Owner));
				DrawRect(FLinearColor(1.0f, 1.0f, 1.0f, bChosen ? 0.16f : bOk ? 0.05f : 0.02f), WX, WY, WW, WH);
				if (bChosen)
				{
					DrawRect(AccentColor, WX, WY + WH - 3.0f * S, WW, 3.0f * S);
				}
				float TW = 0.0f, TH = 0.0f;
				GetTextSize(Price, TW, TH, Small, S);
				DrawLabel(Way.Name, WX + 9.0f * S, WY + 7.0f * S, bOk ? ColText : ColMuted, Small, S);
				DrawLabel(Price, WX + WW - 9.0f * S - TW, WY + 7.0f * S, bOk ? ColText : ColMuted, Small, S);
				DrawLabel(bOk ? Way.Hint : Why.ToString(), WX + 9.0f * S, WY + 27.0f * S, bOk ? ColMuted : ColWarn, Small, 0.85f * S);
				if (bOk)
				{
					const EWindwardOwner WayOwner = Way.Owner;
					AddButton(WX, WY, WW, WH, [PC, WayOwner]() { PC->SelectBuildOwner(WayOwner); });
				}
				WX += WW + CG;
			}
			StatusY = WY - 8.0f * S - 34.0f * S;
		}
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
	case EPlacementMode::Inspect: Status = TEXT("Inspect: hover a building for details | 1-6: Tools | Esc: Menu"); break;
	}
	float TW = 0.0f, TH = 0.0f;
	GetTextSize(Status, TW, TH, Small, S);
	DrawPanel((Canvas->SizeX - TW) * 0.5f - 12.0f * S, StatusY, TW + 24.0f * S, TH + 10.0f * S, PanelColor);
	DrawLabel(Status, Canvas->SizeX * 0.5f, StatusY + 5.0f * S, StatusColor, Small, S, true);
}

static FString RaisingText(int32 MonthsLeft)
{
	return FString::Printf(TEXT("Raising money, %d month%s left"), MonthsLeft, MonthsLeft == 1 ? TEXT("") : TEXT("s"));
}

/** Why nobody builds here yet. Empty if building has started. */
static FString WaitingText(const AWindwardSimulation& Sim, const FWindwardBuilding& B)
{
	if (B.bInConsultation)
	{
		return TEXT("In consultation");
	}
	if (B.ProtestHoursLeft > 0)
	{
		const int32 Months = Sim.HoursToMonths(B.ProtestHoursLeft);
		return FString::Printf(TEXT("Protest, %d month%s left"), Months, Months == 1 ? TEXT("") : TEXT("s"));
	}
	return B.RaisingHoursLeft > 0 ? RaisingText(Sim.GetRaisingMonthsLeft(B)) : FString();
}

static FString CoalStageText(const FWindwardBuilding& B)
{
	switch (B.CoalStage)
	{
	case EWindwardCoalStage::Announced:  return TEXT("Burning coal, closure announced");
	case EWindwardCoalStage::BackupOnly: return TEXT("Burning coal, backup only");
	case EWindwardCoalStage::Closed:     return TEXT("Closed. No smoke, no CO2.");
	case EWindwardCoalStage::Repurposed: return B.IsBuilt() ? TEXT("Old coal site, now a battery") : TEXT("Being turned into a battery");
	default:                             return TEXT("Burning coal");
	}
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
	if (B.IsWaitingToStart())
	{
		Lines.Add({ WaitingText(*Simulation, B), ColWarn });
	}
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
		Lines.Add({ FString::Printf(TEXT("Output now %.0f of %.0f kW"), Simulation->GetOutputNowKW(B.Id), B.MaxOutputKW), ColGood });
		Lines.Add({ FString::Printf(TEXT("CO2 saved %.0f t"), B.CO2SavedTonnes), ColMuted });
	}
	else if (BRole == EWindwardRole::CoalPlant)
	{
		Lines.Add({ CoalStageText(B), B.IsCoalRunning() ? ColBad : ColMuted });
		if (Simulation->GetBatteryCapacityKWh(B) > 0.0f)
		{
			Lines.Add({ FString::Printf(TEXT("Stored %.0f kWh"), B.BatteryChargeKWh), ColText });
		}
	}
	else if (BRole == EWindwardRole::Battery)
	{
		Lines.Add({ FString::Printf(TEXT("Stored %.0f kWh"), B.BatteryChargeKWh), ColText });
	}
	if (B.Data->PowerUseKW > 0.0f)
	{
		const bool bNeverConnected = !B.bEverPowered && !B.bConnectedToPower;
		Lines.Add({ B.bDark && !bNeverConnected ? FString(TEXT("Blackout")) : B.bConnectedToPower ? FString(TEXT("Powered")) : FString(TEXT("Not connected to power")),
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

void AWindwardHUD::DrawToasts(float S, float TopOffset)
{
	// Top centre, under the top bar, newest first. Long lines wrap onto a second line.
	const double Now = GetWorld()->GetRealTimeSeconds();
	Toasts.RemoveAll([Now](const FToast& T) { return Now - T.Time > 7.0; });
	UFont* Small = GEngine->GetSmallFont();
	const float W = 560.0f * S;
	const float X = (Canvas->SizeX - W) * 0.5f;
	float Y = 70.0f * S + 10.0f * S + TopOffset;
	for (int32 i = Toasts.Num() - 1; i >= 0; --i)
	{
		const FToast& T = Toasts[i];
		const float Age = static_cast<float>(Now - T.Time);
		const float Alpha = FMath::Clamp(FMath::Min(Age * 4.0f, 7.0f - Age), 0.0f, 1.0f);
		const bool bSpeaker = !T.Speaker.IsEmpty();
		float TW = 0.0f, TH = 0.0f;
		GetTextSize(T.Text, TW, TH, Small, S);
		// A little more than the width needs, because lines break between words.
		const int32 Lines = FMath::Max(1, FMath::CeilToInt(TW * (TW > W - 30.0f * S ? 1.08f : 1.0f) / (W - 28.0f * S)));
		const float H = (bSpeaker ? 26.0f : 10.0f) * S + Lines * 18.0f * S + 6.0f * S;
		FLinearColor Panel = PanelColor;
		Panel.A *= Alpha;
		DrawRect(Panel, X, Y, W, H);
		if (T.bOpensTownHall)
		{
			AddButton(X, Y, W, H, [this]()
			{
				bShowTownHallPanel = true;
				bShowGoalsPanel = false;
				TownHallTab = 0;
			});
		}
		DrawRect(FLinearColor(T.Color.R, T.Color.G, T.Color.B, Alpha), X, Y, 4.0f * S, H);
		float TY = Y + 7.0f * S;
		if (bSpeaker)
		{
			DrawLabel(T.Speaker, X + 14.0f * S, TY, FLinearColor(AccentColor.R, AccentColor.G, AccentColor.B, Alpha), Small, 0.95f * S);
			TY += 19.0f * S;
		}
		DrawWrapped(T.Text, X + 14.0f * S, TY, W - 28.0f * S, FLinearColor(ColText.R, ColText.G, ColText.B, Alpha), 1.0f * S, 18.0f * S);
		Y += H + 6.0f * S;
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

// ============================================================ Inspect panel, info views, UN goals

static const TCHAR* OwnerName(EWindwardOwner Owner)
{
	switch (Owner)
	{
	case EWindwardOwner::Community: return TEXT("Community");
	case EWindwardOwner::Developer: return TEXT("Private developer");
	case EWindwardOwner::Household: return TEXT("Household");
	default:                        return TEXT("Town");
	}
}

TArray<FString> AWindwardHUD::WrapText(const FString& Text, float MaxW, float Scale)
{
	UFont* Font = GEngine->GetSmallFont();
	TArray<FString> Words, Lines;
	Text.ParseIntoArray(Words, TEXT(" "));
	FString Line;
	for (const FString& W : Words)
	{
		const FString Try = Line.IsEmpty() ? W : Line + TEXT(" ") + W;
		float TW = 0.0f, TH = 0.0f;
		GetTextSize(Try, TW, TH, Font, Scale);
		if (TW > MaxW && !Line.IsEmpty())
		{
			Lines.Add(Line);
			Line = W;
		}
		else
		{
			Line = Try;
		}
	}
	if (!Line.IsEmpty())
	{
		Lines.Add(Line);
	}
	return Lines;
}

int32 AWindwardHUD::DrawWrapped(const FString& Text, float X, float Y, float MaxW, const FLinearColor& Color, float Scale, float LineH)
{
	const TArray<FString> Lines = WrapText(Text, MaxW, Scale);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		DrawText(Lines[i], Color, X, Y + i * LineH, GEngine->GetSmallFont(), Scale);
	}
	return Lines.Num();
}

float AWindwardHUD::DrawMonthHint(float S)
{
	const FString Hint = bHideHints ? FString() : Simulation->GetMonthHint().ToString();
	if (Hint.IsEmpty())
	{
		return 0.0f;
	}
	UFont* Small = GEngine->GetSmallFont();
	float TW = 0.0f, TH = 0.0f;
	GetTextSize(Hint, TW, TH, Small, S);
	const float Pad = 12.0f * S, BtnW = 90.0f * S, H = 28.0f * S;
	const float W = Pad + TW + Pad + BtnW, X = (Canvas->SizeX - W) * 0.5f, Y = 74.0f * S;
	DrawPanel(X, Y, W, H, PanelColor);
	DrawRect(AccentColor, X, Y, 3.0f * S, H);
	DrawLabel(Hint, X + Pad, Y + 6.0f * S, ColText, Small, S);
	DrawTextButton(TEXT("Hide hints"), X + W - BtnW, Y, BtnW, H, S, false, [this]() { bHideHints = true; });
	return H + 4.0f * S;
}

void AWindwardHUD::DrawFieldNote(float S)
{
	const FWindwardFieldNote* Note = Simulation->GetOpenNote();
	if (!Note || bShowEndScreen)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	const float Pad = 14.0f * S, LineH = 18.0f * S, W = 340.0f * S;
	const TArray<FString> Lines = WrapText(Note->Text.ToString(), W - 2.0f * Pad, S);
	const float H = 52.0f * S + Lines.Num() * LineH + 28.0f * S;
	// Above the toolbar, the building palette and its status line.
	const float X = 16.0f * S, Y = Canvas->SizeY - 176.0f * S - H;
	DrawCoverPanel(X, Y, W, H);
	DrawRect(AccentColor, X, Y, W, 3.0f * S);
	DrawLabel(TEXT("FIELD NOTE"), X + Pad, Y + 9.0f * S, AccentColor, Small, 0.9f * S);
	DrawLabel(Note->Title.ToString(), X + Pad, Y + 25.0f * S, ColText, Small, 1.35f * S);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		DrawLabel(Lines[i], X + Pad, Y + 52.0f * S + i * LineH, ColText, Small, S);
	}
	DrawLabel(TEXT("Kept in the Town Hall (M), Notes tab."), X + Pad, Y + H - 22.0f * S, ColMuted, Small, 0.9f * S);
	DrawLabel(TEXT("x"), X + W - 22.0f * S, Y + 8.0f * S, ColMuted, Small, 1.3f * S);
	AddButton(X + W - 34.0f * S, Y + 3.0f * S, 32.0f * S, 32.0f * S, [this]() { Simulation->CloseNote(); });
}

void AWindwardHUD::DrawInspectPanel(float S)
{
	ACityPlayerController* PC = Cast<ACityPlayerController>(PlayerOwner);
	if (!PC || PC->SelectedBuildingId == INDEX_NONE)
	{
		return;
	}
	FWindwardBuilding B;
	if (!Simulation->GetBuildingById(PC->SelectedBuildingId, B) || !B.Data)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	const UWindwardBuildingData* D = B.Data;
	const EWindwardRole R = D->Role;

	TArray<TPair<FString, FLinearColor>> Lines;
	auto Line = [&](const FString& T, const FLinearColor& C) { Lines.Add(TPair<FString, FLinearColor>(T, C)); };
	Line(FString::Printf(TEXT("Owner: %s"), OwnerName(B.Owner)), ColText);
	if (B.IsWaitingToStart())
	{
		Line(WaitingText(*Simulation, B), ColWarn);
	}
	if (B.bInConsultation)
	{
		const int32 Months = Simulation->HoursToMonths(B.ConsultationHoursLeft);
		Line(Months > 0 ? FString::Printf(TEXT("Decision in %d month%s"), Months, Months == 1 ? TEXT("") : TEXT("s")) : FString(TEXT("A petition waits for your answer")), ColMuted);
	}
	if (R == EWindwardRole::Home)
	{
		if (!B.bLivedIn)
		{
			Line(TEXT("Run-down and empty. Repair it to bring a family back."), ColBad);
		}
		else
		{
			Line(FString::Printf(TEXT("Happiness %.0f   Residents %d"), B.Happiness, D->Residents), Grade(B.Happiness, Simulation->HappinessTarget));
			TArray<FWindwardHappinessFactor> F = B.HappinessFactors;
			F.Sort([](const FWindwardHappinessFactor& A, const FWindwardHappinessFactor& C) { return FMath::Abs(A.Amount) > FMath::Abs(C.Amount); });
			for (int32 i = 0; i < FMath::Min(4, F.Num()); ++i)
			{
				Line(FString::Printf(TEXT("   %+d  %s"), F[i].Amount, *F[i].Reason.ToString()), F[i].Amount >= 0 ? ColGood : ColBad);
			}
			Line(FString::Printf(TEXT("Power use %.1f kW%s"), D->PowerUseKW * (B.bInsulated ? Simulation->InsulatedPowerMultiplier : 1.0f), B.bInsulated ? TEXT("  (insulated)") : TEXT("")), ColText);
			Line(FString::Printf(TEXT("   + %.1f kW lights in the evening"), Simulation->HomeLightingKW * Simulation->GetHouseholds(B)), ColMuted);
			if (B.LastBillPercent < 0.0f)
			{
				Line(TEXT("Energy bill: none yet"), ColMuted);
			}
			else
			{
				Line(FString::Printf(TEXT("Energy bill %.2f coins%s, %.1f%% of income"), B.LastBill,
					Simulation->GetHouseholds(B) > 1 ? TEXT(" per household") : TEXT(""), B.LastBillPercent), B.bEnergyPoor ? ColBad : ColText);
			}
			if (B.bRooftopSolar)
			{
				Line(FString::Printf(TEXT("Rooftop solar fitted, owner: %s"), OwnerName(B.GetPowerOwner())), ColGood);
			}
		}
	}
	else if (R == EWindwardRole::Industry)
	{
		Line(FString::Printf(TEXT("Jobs %d   Power use %.0f kW"), D->Jobs, D->PowerUseKW), ColText);
		Line(FString::Printf(TEXT("Smoke %.0f over %d cells downwind"), D->Pollution, D->PollutionRadius), D->Pollution > 0.0f ? ColWarn : ColMuted);
	}
	else if (R == EWindwardRole::Solar || R == EWindwardRole::Wind)
	{
		Line(FString::Printf(TEXT("Output now %.0f of %.0f kW"), Simulation->GetOutputNowKW(B.Id), B.MaxOutputKW), ColGood);
		Line(FString::Printf(TEXT("CO2 avoided so far %.1f t"), B.CO2SavedTonnes), ColGood);
		const float Payback = Simulation->GetCarbonPaybackMonths(B.Id);
		if (Payback > 0.0f)
		{
			Line(FString::Printf(TEXT("Pays back its build CO2 in about %.1f months"), Payback), ColMuted);
		}
	}
	else if (R == EWindwardRole::Battery)
	{
		Line(FString::Printf(TEXT("Stored %.0f of %.0f kWh"), B.BatteryChargeKWh, D->BatteryCapacityKWh), ColText);
	}
	else if (R == EWindwardRole::CoalPlant)
	{
		Line(CoalStageText(B), B.IsCoalRunning() ? ColBad : ColGood);
		if (B.IsCoalRunning())
		{
			Line(FString::Printf(TEXT("%.0f kW right now, %.1f t CO2 per MWh"), Simulation->GetOutputNowKW(B.Id), D->CO2PerMWh), ColMuted);
			if (Simulation->GetCoalMaxKW(B) < D->MaxOutputKW)
			{
				Line(FString::Printf(TEXT("Boiler failure: %.0f kW at most"), Simulation->GetCoalMaxKW(B)), ColBad);
			}
			const int32 NoticeLeft = B.CoalAnnouncedMonth + Simulation->CoalNoticeMonths - Simulation->GetCurrentLedger().Month;
			if (B.CoalStage != EWindwardCoalStage::Open && NoticeLeft > 0)
			{
				Line(FString::Printf(TEXT("Closing in the next %d month%s brings protests"), NoticeLeft, NoticeLeft == 1 ? TEXT("") : TEXT("s")), ColWarn);
			}
		}
		if (Simulation->GetBatteryCapacityKWh(B) > 0.0f)
		{
			Line(FString::Printf(TEXT("Stored %.0f of %.0f kWh"), B.BatteryChargeKWh, Simulation->GetBatteryCapacityKWh(B)), ColText);
		}
		Line(FString::Printf(TEXT("Coal workers retrained: %d of %d%s"), Simulation->GetRetrained(), Simulation->RetrainedMax,
			Simulation->IsRetrainingOpen() ? *FString::Printf(TEXT("   (%d coins a month)"), Simulation->RetrainingMonthlyCost) : TEXT("")), ColText);
	}
	if (D->PowerUseKW > 0.0f && R != EWindwardRole::CoalPlant)
	{
		const bool bNeverConnected = !B.bEverPowered && !B.bConnectedToPower;
		Line(B.bDark && !bNeverConnected ? FString(TEXT("Blackout right now")) : B.bConnectedToPower ? FString(TEXT("Connected to power")) : FString(TEXT("Not connected to power")),
			B.bDark || !B.bConnectedToPower ? ColBad : ColMuted);
	}

	// Actions this building offers, each tied to a goal.
	/** Blocked = why the button can't be used now (empty = it can). Shown under the button. */
	struct FAction { FString Label; TFunction<bool()> Run; FString Fail; FString Blocked; };
	TArray<FAction> Actions;
	AWindwardSimulation* Sim = Simulation;
	const int32 Id = B.Id;
	if (R == EWindwardRole::Home && !B.bLivedIn)
	{
		Actions.Add({ FString::Printf(TEXT("Repair home   %d coins   (SDG 11)"), Sim->RepairCost), [Sim, Id]() { return Sim->RepairHome(Id); }, TEXT("Not enough money to repair.") });
	}
	if (R == EWindwardRole::Home && B.bLivedIn && !B.bInsulated)
	{
		Actions.Add({ FString::Printf(TEXT("Insulate   %d coins   (SDG 7, 11)"), Sim->InsulateCost), [Sim, Id]() { return Sim->InsulateHome(Id); }, TEXT("Not enough money to insulate.") });
	}
	if (R == EWindwardRole::Home && B.bLivedIn && !B.bRooftopSolar)
	{
		Actions.Add({ FString::Printf(TEXT("Add rooftop solar   %d coins   (SDG 7)"), Sim->RooftopSolarCost), [Sim, Id]() { return Sim->AddRooftopSolar(Id); }, TEXT("Not enough money for panels.") });
	}
	if (R == EWindwardRole::CoalPlant)
	{
		// Every stage still to come, so the player can see the whole way.
		const TPair<EWindwardCoalStage, FString> Stages[] = {
			{ EWindwardCoalStage::Announced, TEXT("Announce the closure   free") },
			{ EWindwardCoalStage::BackupOnly, TEXT("Backup only   free   (SDG 13)") },
			{ EWindwardCoalStage::Closed, FString::Printf(TEXT("Close the plant   %d coins   (SDG 13)"), Sim->CoalCloseCost) },
			{ EWindwardCoalStage::Repurposed, FString::Printf(TEXT("Turn into a battery   %d coins   (SDG 7)"), Sim->RepurposeCost) } };
		for (const TPair<EWindwardCoalStage, FString>& Next : Stages)
		{
			if (Next.Key > B.CoalStage)
			{
				const EWindwardCoalStage Stage = Next.Key;
				FText Why;
				Sim->CanSetCoalStage(Id, Stage, Why);
				Actions.Add({ Next.Value, [Sim, Id, Stage]() { return Sim->SetCoalStage(Id, Stage); }, TEXT("Can't do that right now."), Why.ToString() });
			}
		}
	}
	if (R == EWindwardRole::CoalPlant && !Sim->IsRetrainingOpen() && Sim->GetRetrained() < Sim->RetrainedMax)
	{
		FText Why;
		Sim->CanOpenRetraining(Why);
		Actions.Add({ FString::Printf(TEXT("Open retraining centre   %d coins   (SDG 9)"), Sim->RetrainingOpenCost), [Sim]() { return Sim->OpenRetraining(); }, TEXT("Can't open it right now."), Why.ToString() });
	}
	FText NoWithdraw;
	if (Sim->CanWithdrawProject(Id, NoWithdraw))
	{
		Actions.Add({ FString::Printf(TEXT("Withdraw   +%d coins back"), B.PaidCost), [Sim, Id]() { return Sim->WithdrawProject(Id); }, TEXT("Can't withdraw this.") });
	}
	FText NoDemolish;
	if (B.bPlayerBuilt && Sim->CanRemoveBuilding(Id, NoDemolish))
	{
		Actions.Add({ FString::Printf(TEXT("Demolish   +%d coins back"), D->Cost / 2), [Sim, Id]() { return Sim->RemoveBuilding(Id); }, TEXT("Can't demolish this.") });
	}

	const float W = 330.0f * S;
	const float LineH = 19.0f * S, BtnH = 32.0f * S;
	int32 NumBlocked = 0;
	for (const FAction& A : Actions)
	{
		NumBlocked += A.Blocked.IsEmpty() ? 0 : 1;
	}
	const float H = 70.0f * S + Lines.Num() * LineH + (Actions.Num() > 0 ? 12.0f * S + Actions.Num() * (BtnH + 6.0f * S) + NumBlocked * LineH : 0.0f) + 26.0f * S;
	const float X = Canvas->SizeX - W - 16.0f * S;
	const float Y = 70.0f * S + 165.0f * S;
	DrawPanel(X, Y, W, H, PanelColor);
	DrawRect(D->GetCategoryColor(), X, Y, W, 4.0f * S);
	DrawLabel(D->DisplayName.ToString(), X + 14.0f * S, Y + 12.0f * S, ColText, Small, 1.35f * S);
	// Close.
	DrawLabel(TEXT("x"), X + W - 22.0f * S, Y + 10.0f * S, ColMuted, Small, 1.3f * S);
	AddButton(X + W - 34.0f * S, Y + 4.0f * S, 30.0f * S, 30.0f * S, [PC]() { PC->ClearSelection(); });
	DrawWrapped(D->Description.ToString(), X + 14.0f * S, Y + 38.0f * S, W - 28.0f * S, ColMuted, 0.9f * S, 15.0f * S);

	float LY = Y + 70.0f * S;
	for (const TPair<FString, FLinearColor>& L : Lines)
	{
		DrawLabel(L.Key, X + 14.0f * S, LY, L.Value, Small, 0.95f * S);
		LY += LineH;
	}
	if (Actions.Num() > 0)
	{
		LY += 12.0f * S;
	}
	for (const FAction& A : Actions)
	{
		const bool bBlocked = !A.Blocked.IsEmpty();
		DrawRect(FLinearColor(AccentColor.R, AccentColor.G, AccentColor.B, bBlocked ? 0.07f : 0.22f), X + 12.0f * S, LY, W - 24.0f * S, BtnH);
		DrawRect(bBlocked ? ColMuted : AccentColor, X + 12.0f * S, LY, 3.0f * S, BtnH);
		DrawLabel(A.Label, X + 24.0f * S, LY + BtnH * 0.5f - 8.0f * S, bBlocked ? ColMuted : ColText, Small, 1.0f * S);
		if (bBlocked)
		{
			LY += BtnH + 2.0f * S;
			DrawLabel(A.Blocked, X + 24.0f * S, LY, ColWarn, Small, 0.9f * S);
			LY += LineH + 4.0f * S;
			continue;
		}
		const TFunction<bool()> Run = A.Run;
		const FString Fail = A.Fail;
		AddButton(X + 12.0f * S, LY, W - 24.0f * S, BtnH, [this, Run, Fail]()
		{
			if (!Run())
			{
				PushToast(Fail, ColBad);
			}
		});
		LY += BtnH + 6.0f * S;
	}
}

void AWindwardHUD::DrawOverlayPanel(float S)
{
	ACityPlayerController* PC = Cast<ACityPlayerController>(PlayerOwner);
	if (!PC)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	struct FView { const TCHAR* Name; EWindwardOverlay Mode; };
	const FView Views[] = { { TEXT("Off"), EWindwardOverlay::None }, { TEXT("Pollution"), EWindwardOverlay::Pollution },
		{ TEXT("Noise"), EWindwardOverlay::Noise }, { TEXT("Power"), EWindwardOverlay::Power }, { TEXT("Happiness"), EWindwardOverlay::Happiness },
		{ TEXT("Districts"), EWindwardOverlay::Districts } };

	const EWindwardOverlay Current = Simulation->GetOverlay();
	TArray<TPair<FString, FLinearColor>> Legend;
	switch (Current)
	{
	case EWindwardOverlay::Pollution:
		Legend = { { TEXT("Light smoke"), FLinearColor(0.55f, 0.50f, 0.20f) }, { TEXT("Heavy smoke"), FLinearColor(0.30f, 0.10f, 0.05f) }, { TEXT("Choking"), FLinearColor(0.15f, 0.04f, 0.04f) } };
		break;
	case EWindwardOverlay::Noise:
		Legend = { { TEXT("Some noise"), FLinearColor(0.35f, 0.45f, 0.75f) }, { TEXT("Loud"), FLinearColor(0.75f, 0.12f, 0.55f) } };
		break;
	case EWindwardOverlay::Power:
		Legend = { { TEXT("Clean source"), FLinearColor(0.15f, 0.55f, 1.0f) }, { TEXT("Powered"), FLinearColor(0.2f, 0.8f, 0.25f) },
			{ TEXT("Rooftop solar"), FLinearColor(0.2f, 0.85f, 0.85f) }, { TEXT("Not connected"), FLinearColor(0.95f, 0.45f, 0.05f) },
			{ TEXT("Blackout"), FLinearColor(0.9f, 0.08f, 0.06f) }, { TEXT("Coal"), FLinearColor(0.35f, 0.22f, 0.15f) } };
		break;
	case EWindwardOverlay::Happiness:
		Legend = { { TEXT("Happy"), FLinearColor(0.15f, 0.8f, 0.25f) }, { TEXT("Getting by"), FLinearColor(0.95f, 0.8f, 0.1f) },
			{ TEXT("Unhappy"), FLinearColor(0.9f, 0.1f, 0.08f) }, { TEXT("Empty"), FLinearColor(0.12f, 0.12f, 0.12f) } };
		break;
	case EWindwardOverlay::Districts:
		for (const FWindwardDistrictArea& D : Simulation->Districts)
		{
			Legend.Emplace(D.Name.ToString(), D.Color);
		}
		Legend.Emplace(FString::Printf(TEXT("%s (can flood)"), *Simulation->RiversideName.ToString()), Simulation->RiversideColor);
		break;
	default:
		break;
	}

	const float X = 16.0f * S, BW = 150.0f * S, BH = 28.0f * S;
	float Y = 70.0f * S + 16.0f * S;
	const float H = 30.0f * S + UE_ARRAY_COUNT(Views) * (BH + 4.0f * S) + (Legend.Num() > 0 ? 10.0f * S + Legend.Num() * 20.0f * S : 0.0f) + 6.0f * S;
	DrawPanel(X - 8.0f * S, Y - 8.0f * S, BW + 16.0f * S, H, PanelColor);
	DrawLabel(TEXT("INFO VIEWS  (O)"), X, Y, ColMuted, Small, 0.95f * S);
	Y += 24.0f * S;
	for (const FView& V : Views)
	{
		const bool bOn = Current == V.Mode;
		DrawRect(bOn ? AccentColor * FLinearColor(1, 1, 1, 0.9f) : FLinearColor(1, 1, 1, 0.06f), X, Y, BW, BH);
		DrawLabel(V.Name, X + 10.0f * S, Y + BH * 0.5f - 8.0f * S, bOn ? FLinearColor(0.03f, 0.08f, 0.09f, 1.0f) : ColText, Small, S);
		AWindwardSimulation* Sim = Simulation;
		const EWindwardOverlay Mode = V.Mode;
		AddButton(X, Y, BW, BH, [Sim, Mode]() { Sim->SetOverlay(Mode); });
		Y += BH + 4.0f * S;
	}
	if (Legend.Num() > 0)
	{
		Y += 10.0f * S;
		for (const TPair<FString, FLinearColor>& L : Legend)
		{
			DrawRect(L.Value, X, Y + 2.0f * S, 14.0f * S, 14.0f * S);
			DrawLabel(L.Key, X + 22.0f * S, Y, ColText, Small, 0.95f * S);
			Y += 20.0f * S;
		}
	}
	OverlayPanelBottom = Y + 14.0f * S;
}

void AWindwardHUD::DrawDistrictNames(float S)
{
	if (!GridManager || !PlayerOwner || Simulation->GetOverlay() != EWindwardOverlay::Districts)
	{
		return;
	}
	// The middle of the cells each district really has: they can overlap and reach past the map.
	const int32 Num = Simulation->Districts.Num();
	TArray<FVector> Sum;
	TArray<int32> Cells;
	Sum.Init(FVector::ZeroVector, Num);
	Cells.Init(0, Num);
	for (int32 Y = 0; Y < GridManager->GridSizeY; ++Y)
	{
		for (int32 X = 0; X < GridManager->GridSizeX; ++X)
		{
			const int32 District = Simulation->GetDistrictAt(FIntPoint(X, Y));
			if (District != INDEX_NONE)
			{
				Sum[District] += GridManager->GridToWorld(FIntPoint(X, Y));
				++Cells[District];
			}
		}
	}
	UFont* Small = GEngine->GetSmallFont();
	for (int32 i = 0; i < Num; ++i)
	{
		FVector2D P;
		if (Cells[i] == 0 || !PlayerOwner->ProjectWorldLocationToScreen(Sum[i] / Cells[i], P))
		{
			continue;
		}
		const FString Name = Simulation->Districts[i].Name.ToString();
		float TW = 0.0f, TH = 0.0f;
		GetTextSize(Name, TW, TH, Small, 1.5f * S);
		DrawRect(PanelColor, P.X - TW * 0.5f - 10.0f * S, P.Y - 5.0f * S, TW + 20.0f * S, TH + 10.0f * S);
		DrawLabel(Name, P.X, P.Y, ColText, Small, 1.5f * S, true);
	}
	// Riverside lies across the districts, so its name goes on the outline, clear of theirs.
	const FVector Corner = GridManager->GridToWorld(FIntPoint(Simulation->RiversideMaxCell.X, Simulation->RiversideMinCell.Y));
	if (FVector2D P; PlayerOwner->ProjectWorldLocationToScreen(Corner, P))
	{
		DrawRect(PanelColor, P.X - 50.0f * S, P.Y - 4.0f * S, 100.0f * S, 24.0f * S);
		DrawLabel(Simulation->RiversideName.ToString(), P.X, P.Y, Simulation->RiversideColor, Small, 1.2f * S, true);
	}
}

void AWindwardHUD::DrawGoalsPanel(float S)
{
	const FWindwardScores Scores = Simulation->GetScores();
	UFont* Small = GEngine->GetSmallFont();

	struct FGoal { int32 Number; const TCHAR* Title; FLinearColor Color; TArray<FString> Tips; };
	const TArray<FGoal> Goals = {
		{ 7, TEXT("Affordable and Clean Energy"), FLinearColor::FromSRGBColor(FColor(0xFC, 0xC3, 0x0B)),
			{ TEXT("Build wind turbines and solar beside roads."), TEXT("Batteries store spare sun and wind for the night."), TEXT("Insulate homes and add rooftop solar with the Select tool.") } },
		{ 9, TEXT("Industry, Innovation and Infrastructure"), FLinearColor::FromSRGBColor(FColor(0xFD, 0x69, 0x25)),
			{ TEXT("Zone industry along roads so workshops grow."), TEXT("Close the coal plant and repurpose its site."), TEXT("Retrain coal workers before the plant closes.") } },
		{ 11, TEXT("Sustainable Cities and Communities"), FLinearColor::FromSRGBColor(FColor(0xFD, 0x9D, 0x24)),
			{ TEXT("Parks lift happiness and soak up smoke."), TEXT("Keep factories and coal smoke away from homes."), TEXT("Keep power bills low and hold public meetings.") } },
		{ 13, TEXT("Climate Action"), FLinearColor::FromSRGBColor(FColor(0x3F, 0x7E, 0x44)),
			{ TEXT("Every hour on coal spends the carbon budget."), TEXT("Build flood defences once a flood is forecast."), TEXT("Information campaigns raise Awareness.") } },
	};

	const float CW = 280.0f * S, CH = 384.0f * S, Gap = 12.0f * S;
	const float PW = Goals.Num() * CW + (Goals.Num() - 1) * Gap + 32.0f * S;
	const float PH = CH + 104.0f * S;
	const float PX = (Canvas->SizeX - PW) * 0.5f, PY = FMath::Max(80.0f * S, (Canvas->SizeY - PH) * 0.42f);
	DrawCoverPanel(PX, PY, PW, PH);
	DrawLabel(TEXT("UN SUSTAINABLE DEVELOPMENT GOALS"), PX + 16.0f * S, PY + 14.0f * S, ColText, Small, 1.4f * S);
	DrawLabel(TEXT("x"), PX + PW - 26.0f * S, PY + 12.0f * S, ColMuted, Small, 1.4f * S);
	AddButton(PX + PW - 40.0f * S, PY + 6.0f * S, 34.0f * S, 34.0f * S, [this]() { bShowGoalsPanel = false; });

	float X = PX + 16.0f * S;
	const float Y = PY + 52.0f * S;
	for (const FGoal& G : Goals)
	{
		const FWindwardGoalScore* Goal = Scores.Goals.FindByPredicate([&G](const FWindwardGoalScore& Row) { return Row.Goal == G.Number; });
		DrawRect(FLinearColor(1, 1, 1, 0.05f), X, Y, CW, CH);
		DrawRect(G.Color, X, Y, CW, 70.0f * S);
		DrawLabel(FString::FromInt(G.Number), X + 12.0f * S, Y + 8.0f * S, FLinearColor::White, Small, 3.0f * S);
		DrawWrapped(G.Title, X + 70.0f * S, Y + 12.0f * S, CW - 82.0f * S, FLinearColor::White, 1.05f * S, 17.0f * S);
		DrawLabel(Goal ? FString::Printf(TEXT("%.0f"), Goal->Score) : FString(TEXT("-")), X + 12.0f * S, Y + 78.0f * S, ColScore, Small, 1.8f * S);
		DrawLabel(Goal ? FString::Printf(TEXT("of 100, %.0f%% of the Quotient"), Goal->Weight) : FString(TEXT("No month has finished yet")),
			X + 58.0f * S, Y + 86.0f * S, ColMuted, Small, 0.9f * S);

		// One block for each part: name and score, then the figure behind it and its weight.
		float TY = Y + 112.0f * S;
		for (const FWindwardScorePart& Part : Goal ? Goal->Parts : TArray<FWindwardScorePart>())
		{
			const bool bCounts = Part.Weight > 0.0f;
			const float Right = X + CW - 12.0f * S;
			auto RightLabel = [&](const FString& Text, float LY, const FLinearColor& Color, float Scale)
			{
				float TW = 0.0f, TH = 0.0f;
				GetTextSize(Text, TW, TH, Small, Scale);
				DrawLabel(Text, Right - TW, LY, Color, Small, Scale);
			};
			DrawLabel(Part.Label.ToString(), X + 12.0f * S, TY, bCounts ? ColText : ColMuted, Small, 0.95f * S);
			RightLabel(bCounts ? FString::Printf(TEXT("%.0f"), Part.Score) : FString(TEXT("-")), TY, bCounts ? Grade(Part.Score, Simulation->GoldFrom) : ColMuted, 0.95f * S);
			DrawLabel(Part.Detail, X + 12.0f * S, TY + 15.0f * S, ColMuted, Small, 0.85f * S);
			RightLabel(bCounts ? FString::Printf(TEXT("weight %.0f%%"), Part.Weight) : FString(TEXT("not counted")), TY + 15.0f * S, ColMuted, 0.85f * S);
			TY += 37.0f * S;
		}

		DrawLabel(TEXT("HOW TO IMPROVE"), X + 12.0f * S, Y + 264.0f * S, ColMuted, Small, 0.85f * S);
		TY = Y + 282.0f * S;
		for (const FString& Tip : G.Tips)
		{
			DrawRect(G.Color, X + 12.0f * S, TY + 6.0f * S, 5.0f * S, 5.0f * S);
			DrawWrapped(Tip, X + 24.0f * S, TY, CW - 36.0f * S, ColText, 0.9f * S, 15.0f * S);
			TY += 33.0f * S;
		}
		X += CW + Gap;
	}
	DrawLabel(Scores.Month > 0 ? FString::Printf(TEXT("SUSTAINABILITY QUOTIENT  %.1f of 100"), Scores.Quotient) : FString(TEXT("SUSTAINABILITY QUOTIENT  -")),
		PX + 16.0f * S, Y + CH + 14.0f * S, ColScore, Small, 1.4f * S);
	DrawLabel(TEXT("Worked out at each month end."), PX + 400.0f * S, Y + CH + 18.0f * S, ColMuted, Small, 0.9f * S);
}

void AWindwardHUD::ToggleGoalsPanel()
{
	bShowGoalsPanel = !bShowGoalsPanel;
	bShowTownHallPanel = false;
}

void AWindwardHUD::ToggleTownHallPanel()
{
	bShowTownHallPanel = !bShowTownHallPanel;
	bShowGoalsPanel = false;
}

void AWindwardHUD::OpenPromiseChoice()
{
	if (Simulation && Simulation->BeginPromiseChoice())
	{
		bShowTownHallPanel = true;
		bShowGoalsPanel = false;
		TownHallTab = GPoliticsTab;
	}
}

void AWindwardHUD::DrawTownHallPanel(float S)
{
	const FWindwardLedger Last = Simulation->GetLastLedger();
	const FWindwardLedger Current = Simulation->GetCurrentLedger();
	UFont* Small = GEngine->GetSmallFont();

	struct FRow { FString Label; FString Value; FLinearColor Color; FLinearColor LabelColor = ColText; };
	/** Blocked = why the button can't be used now (empty = it can). Shown under the buttons. */
	struct FAction { FString Label; TFunction<void()> OnClick; bool bActive = false; FString Blocked; };
	/** To add a feature to this panel, add a section to a tab, or add rows and buttons to one below. A section's buttons share one line. bReasonOnButton = the buttons already say why they are blocked. Body = lines of plain text above the rows. */
	struct FSection { FString Title; FString EmptyText; TArray<FRow> Rows; TArray<FAction> Actions; bool bReasonOnButton = false; TArray<FString> Body; };
	/** Each tab has a left and a right column. To add a tab, add it to Tabs below; the tab buttons share the width. */
	struct FTab { FString Name; TArray<FSection> Columns[2]; };
	TArray<FTab> Tabs;
	Tabs.SetNum(6);
	FTab& MoneyTab = Tabs[0];
	FTab& FundingTab = Tabs[1];
	FTab& DistrictTab = Tabs[2];
	FTab& PoliticsTab = Tabs[GPoliticsTab];
	FTab& EventsTab = Tabs[4];
	FTab& NotesTab = Tabs[5];
	MoneyTab.Name = TEXT("Money");
	FundingTab.Name = TEXT("Funding");
	DistrictTab.Name = TEXT("Districts");
	NotesTab.Name = TEXT("Notes");
	PoliticsTab.Name = TEXT("Politics");
	EventsTab.Name = TEXT("Events");

	auto Coins = [](int32 Amount) { return (Amount > 0 ? TEXT("+") : TEXT("")) + Thousands(Amount); };
	auto LedgerRow = [&Coins](const FString& Label, int32 Amount) { return FRow{ Label, Coins(Amount), Amount >= 0 ? ColGood : ColBad }; };
	auto MonthLabel = [this](int32 Month) { return FString::Printf(TEXT("%s %d"), MonthName((Month - 1) % 12 + 1), Simulation->StartYear + (Month - 1) / 12); };

	FSection Income{ TEXT("INCOME"), TEXT("No income") };
	FSection Costs{ TEXT("COSTS"), TEXT("No costs") };
	for (const FWindwardLedgerLine& L : Last.Lines)
	{
		if (!L.bOneOff && L.Amount != 0)
		{
			(L.Amount >= 0 ? Income : Costs).Rows.Add(LedgerRow(L.Label.ToString(), L.Amount));
		}
	}
	FSection Total{ TEXT("TOTAL") };
	Total.Rows.Add(LedgerRow(TEXT("Income minus costs"), Last.Net));

	FSection OneOffs{ FString::Printf(TEXT("ONE-OFF MONEY SO FAR, %s"), *MonthLabel(Current.Month).ToUpper()), TEXT("Nothing yet") };
	int32 OneOffSum = 0;
	for (const FWindwardLedgerLine& L : Current.Lines)
	{
		if (L.bOneOff && L.Amount != 0)
		{
			OneOffs.Rows.Add(LedgerRow(L.Label.ToString(), L.Amount));
			OneOffSum += L.Amount;
		}
	}
	if (OneOffs.Rows.Num() > 1)
	{
		OneOffs.Rows.Add(LedgerRow(TEXT("Together"), OneOffSum));
	}

	if (Last.Month > 0)
	{
		MoneyTab.Columns[0] = { Income, Costs, Total };
	}
	MoneyTab.Columns[0].Add(OneOffs);

	FSection Price{ TEXT("POWER PRICE, COINS PER MWH") };
	Price.Rows.Add({ TEXT("Sold last month"),
		Last.Month > 0 ? FString::Printf(TEXT("%.0f MWh"), Simulation->GetLastMonthReport().SoldMWh) : FString(TEXT("-")), ColText });
	const FWindwardMetrics M = Simulation->GetMetrics();
	Price.Rows.Add({ TEXT("Average energy bill last month"),
		Last.Month > 0 ? FString::Printf(TEXT("%.1f%% of income"), M.AverageBillPercent) : FString(TEXT("-")), ColText });
	Price.Rows.Add({ FString::Printf(TEXT("Energy poor homes (bill over %.0f%%)"), Simulation->EnergyPoorAbovePercent),
		Last.Month > 0 ? FString::Printf(TEXT("%.0f%%"), M.EnergyPoorPercent) : FString(TEXT("-")), M.EnergyPoorPercent > 0.0f ? ColBad : ColText });
	AWindwardSimulation* Sim = Simulation;
	auto AddPrice = [&Price, Sim](const TCHAR* Name, EWindwardTariff T)
	{
		Price.Actions.Add({ FString::Printf(TEXT("%s  %s"), Name, *FString::SanitizeFloat(Sim->GetTariffPrice(T), 0)),
			[Sim, T]() { Sim->SetTariff(T); }, Sim->GetTariff() == T });
	};
	AddPrice(TEXT("Cheap"), EWindwardTariff::Cheap);
	AddPrice(TEXT("Fair"), EWindwardTariff::Fair);
	AddPrice(TEXT("Full cost"), EWindwardTariff::FullCost);
	MoneyTab.Columns[1].Add(Price);

	FSection Loan{ FString::Printf(TEXT("GREEN LOAN, %s%% A YEAR"), *FString::SanitizeFloat(FMath::RoundToFloat(Sim->LoanInterestPerYear * 1000.0f) / 10.0f, 0)) };
	Loan.Rows.Add({ TEXT("Owed"), Thousands(FMath::RoundToInt(Sim->GetLoanOwed())), ColText });
	Loan.Rows.Add({ TEXT("Monthly payment"), FString::Printf(TEXT("%.2f"), Sim->GetLoanPayment()), ColText });
	{
		const int32 Step = Sim->LoanButtonAmount;
		const int32 RepayCost = Sim->GetLoanRepayCost(Step);
		FText Why;
		Sim->CanTakeLoan(Step, Why);
		Loan.Actions.Add({ FString::Printf(TEXT("Borrow %d"), Step), [Sim, Step]() { Sim->TakeLoan(Step); }, false, Why.ToString() });
		Sim->CanRepayLoan(Step, Why);
		Loan.Actions.Add({ FString::Printf(TEXT("Repay %d"), RepayCost > 0 ? RepayCost : Step), [Sim, Step]() { Sim->RepayLoan(Step); }, false, Why.ToString() });
	}
	FundingTab.Columns[0].Add(Loan);

	FSection Grant{ FString::Printf(TEXT("CLEAN ISLANDS GRANT, %d COINS"), Sim->GrantAmount) };
	const EWindwardGrantStatus GrantStatus = Sim->GetGrantStatus();
	const bool bGrantTaken = GrantStatus != EWindwardGrantStatus::NotTaken;
	const FString CleanName = FString::Printf(TEXT("%.0f%% clean power"), Sim->GrantCleanTarget);
	const FString CoalName = TEXT("Coal closed");
	switch (GrantStatus)
	{
	case EWindwardGrantStatus::Active: Grant.Rows.Add({ TEXT("Status"), TEXT("Promise made"), ColWarn }); break;
	case EWindwardGrantStatus::Kept:   Grant.Rows.Add({ TEXT("Status"), TEXT("Promise kept"), ColGood }); break;
	case EWindwardGrantStatus::Missed: Grant.Rows.Add({ TEXT("Status"), FString::Printf(TEXT("Missed, %d paid back"), Sim->GrantClawback), ColBad }); break;
	default:
		Grant.Rows.Add({ TEXT("Status"), Current.Month < Sim->GrantOpensInMonth
			? FString::Printf(TEXT("Opens %s"), *MonthLabel(Sim->GrantOpensInMonth)) : FString(TEXT("Not taken")), ColText });
		break;
	}
	if (bGrantTaken)
	{
		const bool bClean = Sim->GetGrantPromise() == EWindwardGrantPromise::CleanPower;
		Grant.Rows.Add({ TEXT("Promise"), !bClean ? CoalName : GrantStatus == EWindwardGrantStatus::Active
			? FString::Printf(TEXT("%s (now %d%%)"), *CleanName, FMath::FloorToInt(Sim->GetGrantCleanPercent())) : CleanName, ColText });
		Grant.Rows.Add({ TEXT("Deadline"), FString::Printf(TEXT("End of %s"), *MonthLabel(Sim->GetGrantDeadlineMonth())), ColText });
	}
	else
	{
		Grant.Rows.Add({ TEXT("Promise"), FString::Printf(TEXT("Pick one, pay back %d if missed"), Sim->GrantClawback), ColText });
		Grant.Rows.Add({ TEXT("Deadline"), FString::Printf(TEXT("%d months, or the end of the term"), Sim->GrantDeadlineMonths), ColText });
	}
	if (!bGrantTaken)
	{
		auto NeedRow = [&Grant](const TCHAR* Label, float Now, float Needed)
		{
			Grant.Rows.Add({ Label, FString::Printf(TEXT("%d of %d"), FMath::FloorToInt(Now), FMath::CeilToInt(Needed)), Now >= Needed ? ColGood : ColWarn });
		};
		NeedRow(TEXT("Average Support"), Sim->GetAverageSupport(), Sim->GrantMinSupport);
		NeedRow(TEXT("Average Awareness"), Sim->GetAverageAwareness(), Sim->GrantMinAwareness);
	}
	auto AddPromise = [&Grant, Sim, bGrantTaken](const FString& Name, EWindwardGrantPromise P)
	{
		FText Why;
		Sim->CanApplyForGrant(P, Why);
		Grant.Actions.Add({ Name, [Sim, P]() { Sim->ApplyForGrant(P); }, bGrantTaken && Sim->GetGrantPromise() == P, Why.ToString() });
	};
	AddPromise(CleanName, EWindwardGrantPromise::CleanPower);
	AddPromise(CoalName, EWindwardGrantPromise::CoalClosed);
	FundingTab.Columns[1].Add(Grant);

	const TArray<FWindwardDistrict>& States = Sim->GetDistrictStates();
	for (int32 i = 0; i < States.Num(); ++i)
	{
		const FWindwardDistrict& D = States[i];
		FSection Sec{ Sim->Districts[i].Name.ToString().ToUpper() };
		Sec.Rows.Add({ TEXT("People"), Thousands(D.People), ColText });
		Sec.Rows.Add({ TEXT("Support"), FString::FromInt(FMath::FloorToInt(D.Support)), Grade(D.Support, Sim->SharesMinSupport) });
		Sec.Rows.Add({ TEXT("Awareness"), FString::FromInt(FMath::FloorToInt(D.Awareness)), Grade(D.Awareness, Sim->GrantMinAwareness) });
		Sec.Rows.Add({ TEXT("Main concern"), D.LastMeetingMonth > 0 ? FString::Printf(TEXT("%s (%s)"), *D.MainConcern.ToString(), *MonthLabel(D.LastMeetingMonth))
			: FString(TEXT("Hold a meeting to hear it")), D.LastMeetingMonth > 0 ? ColWarn : ColMuted });
		for (const FWindwardSupportReason& R : D.Reasons)
		{
			Sec.Rows.Add({ FString::Printf(TEXT("   %s, %s"), *R.Reason.ToString(), *MonthLabel(R.Month)), FString::Printf(TEXT("%+.0f"), R.Change),
				R.Change >= 0.0f ? ColGood : ColBad, ColMuted });
		}
		if (D.Reasons.Num() == 0)
		{
			Sec.Rows.Add({ TEXT("   No support changes yet"), FString(), ColMuted, ColMuted });
		}
		FText Why;
		Sim->CanHoldMeeting(i, Why);
		Sec.Actions.Add({ FString::Printf(TEXT("Public meeting  %d"), Sim->MeetingCost), [Sim, i]() { Sim->HoldMeeting(i); }, false, Why.ToString() });
		Sim->CanRunCampaign(i, Why);
		Sec.Actions.Add({ FString::Printf(TEXT("Campaign  %d"), Sim->CampaignCost), [Sim, i]() { Sim->RunCampaign(i); }, false, Why.ToString() });
		DistrictTab.Columns[i % 2].Add(Sec);
	}

	const bool bChoosing = Sim->IsChoosingPromises();
	auto PromiseText = [](const FText& Text, const FWindwardPromiseInfo& Info) { return FText::Format(Text, Info.Target, Info.MaxBlackoutMonths).ToString(); };
	if (bChoosing)
	{
		for (int32 i = 0; i < Sim->PromiseTable.Num(); ++i)
		{
			const FWindwardPromiseInfo& Info = Sim->PromiseTable[i];
			const FName Id = Info.Id;
			const bool bPicked = Sim->GetPromises().ContainsByPredicate([Id](const FWindwardPromise& P) { return P.Id == Id; });
			FSection Choice{ PromiseText(Info.Title, Info).ToUpper() };
			Choice.bReasonOnButton = true;
			Choice.Rows.Add({ PromiseText(Info.Detail, Info), FString(), ColText });
			if (bPicked)
			{
				Choice.Actions.Add({ TEXT("Promised. Click to take back"), [Sim, Id]() { Sim->DropPromise(Id); }, true });
			}
			else
			{
				FText Why;
				const bool bCan = Sim->CanPickPromise(Id, Why);
				Choice.Actions.Add({ bCan ? FString(TEXT("Promise this")) : Why.ToString(), [Sim, Id]() { Sim->PickPromise(Id); }, false, Why.ToString() });
			}
			PoliticsTab.Columns[i % 2].Add(Choice);
		}
		FSection Start{ FString::Printf(TEXT("YOUR PROMISES: %d OF %d"), Sim->GetPromises().Num(), Sim->MaxPromises) };
		Start.Rows.Add({ TEXT("At the election, on every vote"), FString::Printf(TEXT("Kept %+.0f, broken %+.0f"), Sim->KeptPromisePoints, -Sim->BrokenPromisePoints), ColText });
		Start.Actions.Add({ Sim->GetPromises().Num() > 0 ? TEXT("Start") : TEXT("Start without promises"), [this, Sim]() { Sim->StartTerm(); bShowTownHallPanel = false; }, true });
		PoliticsTab.Columns[0].Add(Start);
	}

	FSection Vote{ TEXT("IF THE ELECTION WERE TODAY") };
	const float Approval = Sim->GetApproval();
	Vote.Rows.Add({ TEXT("Approval"), FString::Printf(TEXT("%.1f of %.0f needed"), Approval, Sim->ReelectedAtApproval), Grade(Approval, Sim->ReelectedAtApproval) });
	for (const FWindwardDistrictVote& V : Sim->GetVotes())
	{
		Vote.Rows.Add({ FString::Printf(TEXT("   %s, %d people"), *V.Name.ToString(), V.People), FString::Printf(TEXT("%.1f"), V.Vote),
			V.People > 0 ? Grade(V.Vote, Sim->ReelectedAtApproval) : ColMuted, ColMuted });
	}
	Vote.Rows.Add({ TEXT("Election"), FString::Printf(TEXT("End of %s"), *MonthLabel((Sim->EndYear - Sim->StartYear + 1) * 12)), ColText });
	if (Sim->IsClimateEmergency())
	{
		Vote.Rows.Add({ TEXT("Climate emergency"), TEXT("Winning is no longer possible"), ColBad });
	}
	FSection Pledges{ TEXT("YOUR PROMISES"), TEXT("None made") };
	for (const FWindwardPromise& P : Sim->GetPromises())
	{
		if (const FWindwardPromiseInfo* Info = Sim->FindPromiseInfo(P.Id))
		{
			const bool bKept = P.State == EWindwardPromiseState::Kept, bBroken = P.State == EWindwardPromiseState::Broken;
			Pledges.Rows.Add({ PromiseText(Info->Title, *Info), bKept ? TEXT("Kept") : bBroken ? TEXT("Broken") : TEXT("Open"), bKept ? ColGood : bBroken ? ColBad : ColWarn });
			const float Points = Sim->GetPromisePoints(P);
			const FString Progress = bKept || bBroken ? FString() : Sim->GetPromiseProgress(P.Id).ToString();
			Pledges.Rows.Add({ TEXT("   ") + PromiseText(Info->Detail, *Info), FString::Printf(TEXT("%s%s%+.0f"), *Progress, Progress.IsEmpty() ? TEXT("") : TEXT(", "), Points),
				Points > 0.0f ? ColGood : ColBad, ColMuted });
		}
	}
	if (!bChoosing)
	{
		PoliticsTab.Columns[0].Add(Vote);
		PoliticsTab.Columns[1].Add(Pledges);
	}

	auto GroupSection = [&](const FString& Title, float Strength, float Max, int32 FromMonth, const TArray<FWindwardOppositionCause>& Causes, float Growth, float Decline)
	{
		FSection Group{ Title };
		Group.Rows.Add({ TEXT("Strength, taken off every vote"), FString::Printf(TEXT("%.2f of %.0f"), Strength, Max), Strength > 0.0f ? ColBad : ColText });
		const bool bCampaigning = Current.Month >= FromMonth;
		if (!bCampaigning)
		{
			Group.Rows.Add({ TEXT("Campaign starts"), MonthLabel(FromMonth), ColText });
		}
		bool bFed = false;
		for (const FWindwardOppositionCause& C : Causes)
		{
			bFed |= C.bActive;
			Group.Rows.Add({ FString::Printf(TEXT("   %s"), *C.Name.ToString()), !C.bActive ? FString(TEXT("No")) : bCampaigning ? FString::Printf(TEXT("%+.2f a month"), Growth) : FString(TEXT("Yes")),
				C.bActive ? ColBad : ColGood, ColMuted });
		}
		if (!bFed && Strength > 0.0f)
		{
			Group.Rows.Add({ TEXT("   Nothing feeds it"), FString::Printf(TEXT("%+.2f a month"), -Decline), ColGood, ColMuted });
		}
		return Group;
	};
	if (!bChoosing)
	{
		PoliticsTab.Columns[0].Add(GroupSection(FString::Printf(TEXT("OPPOSITION: %s"), *Sim->OppositionName.ToString().ToUpper()), Sim->GetOppositionStrength(), Sim->OppositionMax,
			Sim->OppositionFromMonth, Sim->GetOppositionCauses(), Sim->OppositionGrowth, Sim->OppositionDecline));
		PoliticsTab.Columns[1].Add(GroupSection(Sim->GreenTideName.ToString().ToUpper(), Sim->GetGreenTideStrength(), Sim->GreenTideMax,
			Sim->GreenTideFromMonth, Sim->GetGreenTideCauses(), Sim->GreenTideGrowth, Sim->GreenTideDecline));
	}

	FSection Now{ TEXT("HAPPENING NOW"), TEXT("Nothing special") };
	for (const FWindwardActiveEvent& A : Sim->GetActiveEvents())
	{
		Now.Rows.Add({ A.Title.ToString(), FString::Printf(TEXT("Until the end of %s"), *MonthLabel(A.LastMonth)), ColWarn });
	}
	FSection Coming{ TEXT("COMING EVENTS"), TEXT("Nothing is forecast") };
	TArray<const FWindwardStoryEvent*> Forecast;
	for (const FWindwardStoryEvent& E : Sim->StoryEvents)
	{
		if (Sim->IsEventForecast(E))
		{
			Forecast.Add(&E);
		}
	}
	Forecast.StableSort([](const FWindwardStoryEvent& A, const FWindwardStoryEvent& B) { return A.Month < B.Month; });
	for (const FWindwardStoryEvent* E : Forecast)
	{
		Coming.Rows.Add({ E->Title.ToString(), E->Months > 1 ? FString::Printf(TEXT("%s to %s"), *MonthLabel(E->Month), *MonthLabel(E->Month + E->Months - 1)) : MonthLabel(E->Month), ColWarn });
	}
	FSection Consulting{ TEXT("IN CONSULTATION"), TEXT("No projects") };
	for (const FWindwardBuilding& B : Sim->GetAllBuildings())
	{
		if (B.bInConsultation && B.Data)
		{
			const int32 District = Sim->GetDistrictAt(B.Origin);
			const int32 Months = Sim->HoursToMonths(B.ConsultationHoursLeft);
			Consulting.Rows.Add({ B.Data->DisplayName.ToString() + (Sim->Districts.IsValidIndex(District) ? TEXT(", ") + Sim->Districts[District].Name.ToString() : FString()),
				Months > 0 ? FString::Printf(TEXT("Decision in %d month%s"), Months, Months == 1 ? TEXT("") : TEXT("s")) : FString(TEXT("Petition")), ColWarn });
		}
	}
	EventsTab.Columns[0] = { Now, Coming, Consulting };

	FSection Defences{ FString::Printf(TEXT("FLOOD DEFENCES, %s"), *Sim->RiversideName.ToString().ToUpper()) };
	const int32 DefenceMonthsLeft = Sim->GetDefenceMonthsLeft();
	Defences.Rows.Add({ TEXT("Status"), Sim->AreDefencesFinished() ? FString(TEXT("Finished")) : Sim->AreDefencesBought()
		? FString::Printf(TEXT("Ready in %d month%s"), DefenceMonthsLeft, DefenceMonthsLeft == 1 ? TEXT("") : TEXT("s")) : FString(TEXT("Not built")),
		Sim->AreDefencesFinished() ? ColGood : Sim->AreDefencesBought() || !Sim->HasFlooded() ? ColWarn : ColBad });
	Defences.Rows.Add({ TEXT("Building takes"), FString::Printf(TEXT("%d months"), Sim->DefenceMonths), ColText });
	if (const FWindwardStoryEvent* Flood = Sim->GetComingFlood(); Flood && Sim->IsEventForecast(*Flood))
	{
		Defences.Rows.Add({ TEXT("Must be finished before"), MonthLabel(Flood->Month), ColText });
		Defences.Rows.Add({ TEXT("Repairs without them"), LedgerRow(FString(), -Flood->Cost).Value, ColBad });
	}
	if (Sim->HasFlooded())
	{
		Defences.Rows.Add({ TEXT("Riverside has flooded"), FString(), ColBad });
	}
	{
		FText Why;
		Sim->CanBuildDefences(Why);
		Defences.Actions.Add({ FString::Printf(TEXT("Build defences  %d"), Sim->DefenceCost), [Sim]() { Sim->BuildDefences(); }, false, Why.ToString() });
	}
	EventsTab.Columns[1].Add(Defences);

	const float ColW = 388.0f * S;
	for (const FWindwardNoteEntry& Entry : Sim->GetNotes())
	{
		if (Sim->FieldNotes.IsValidIndex(Entry.Row))
		{
			const FWindwardFieldNote& Note = Sim->FieldNotes[Entry.Row];
			FSection Sec{ FString::Printf(TEXT("%s, %s"), *Note.Title.ToString(), *MonthLabel(Entry.Month)).ToUpper() };
			Sec.Body = WrapText(Note.Text.ToString(), ColW, S);
			// Left, right, left: oldest at the top.
			NotesTab.Columns[NotesTab.Columns[0].Num() > NotesTab.Columns[1].Num() ? 1 : 0].Add(Sec);
		}
	}
	if (NotesTab.Columns[0].Num() == 0)
	{
		NotesTab.Columns[0].Add({ TEXT("FIELD NOTES"), TEXT("None yet. They come as things happen in the town.") });
	}

	TownHallTab = FMath::Clamp(TownHallTab, 0, Tabs.Num() - 1);
	const TArray<FSection>(&Columns)[2] = Tabs[TownHallTab].Columns;

	/** One line for each blocked button, or a single line if every button has the same reason. */
	auto BlockedLines = [](const FSection& Sec)
	{
		TArray<FString> Lines;
		if (Sec.bReasonOnButton)
		{
			return Lines;
		}
		bool bAllSame = Sec.Actions.Num() > 0;
		for (const FAction& Action : Sec.Actions)
		{
			bAllSame &= Action.Blocked == Sec.Actions[0].Blocked;
			if (!Action.Blocked.IsEmpty())
			{
				Lines.Add(FString::Printf(TEXT("%s: %s"), *Action.Label, *Action.Blocked));
			}
		}
		if (bAllSame && Lines.Num() > 0)
		{
			Lines = { Sec.Actions[0].Blocked };
		}
		return Lines;
	};

	const float Pad = 16.0f * S, HeadH = 24.0f * S, RowH = 20.0f * S, BtnH = 28.0f * S, SecGap = 12.0f * S, ColGap = 28.0f * S;
	const float PW = 2.0f * ColW + ColGap + 2.0f * Pad;
	float ColumnsH = 0.0f;
	// As tall as the tallest tab, so the tab buttons stay in place when you switch.
	for (const FTab& Tab : Tabs)
	{
		for (const TArray<FSection>& Column : Tab.Columns)
		{
			float H = 0.0f;
			for (const FSection& Sec : Column)
			{
				H += HeadH + FMath::Max(1, Sec.Body.Num() + Sec.Rows.Num()) * RowH + (Sec.Actions.Num() > 0 ? BtnH + 4.0f * S : 0.0f) + BlockedLines(Sec).Num() * RowH + SecGap;
			}
			ColumnsH = FMath::Max(ColumnsH, H);
		}
	}
	const float TabH = 30.0f * S;
	const float PH = 76.0f * S + TabH + 12.0f * S + Pad + ColumnsH;
	const float PX = (Canvas->SizeX - PW) * 0.5f, PY = FMath::Max(80.0f * S, (Canvas->SizeY - PH) * 0.42f);
	DrawCoverPanel(PX, PY, PW, PH);
	DrawLabel(TEXT("TOWN HALL"), PX + Pad, PY + 14.0f * S, ColText, Small, 1.4f * S);
	if (!bChoosing)
	{
		DrawLabel(TEXT("x"), PX + PW - 26.0f * S, PY + 12.0f * S, ColMuted, Small, 1.4f * S);
		AddButton(PX + PW - 40.0f * S, PY + 6.0f * S, 34.0f * S, 34.0f * S, [this]() { bShowTownHallPanel = false; });
	}
	DrawLabel(bChoosing ? FString(TEXT("Pick your election promises in the Politics tab, then press Start.")) : Last.Month > 0
		? FString::Printf(TEXT("Last month: %s"), *MonthLabel(Last.Month)) : FString(TEXT("The first month has not finished yet.")),
		PX + Pad, PY + 44.0f * S, ColMuted, Small, S);

	{
		const float TabGap = 6.0f * S;
		// Wide enough to read, narrower when there are many tabs.
		const float TabW = FMath::Min(150.0f * S, (PW - 2.0f * Pad - (Tabs.Num() - 1) * TabGap) / Tabs.Num());
		float TX = PX + Pad;
		for (int32 i = 0; i < Tabs.Num(); ++i)
		{
			const bool bOpen = i == TownHallTab;
			DrawRect(bOpen ? AccentColor * FLinearColor(1, 1, 1, 0.9f) : FLinearColor(1, 1, 1, 0.06f), TX, PY + 70.0f * S, TabW, TabH);
			DrawLabel(Tabs[i].Name, TX + TabW * 0.5f, PY + 70.0f * S + TabH * 0.5f - 8.0f * S, bOpen ? FLinearColor(0.03f, 0.08f, 0.09f, 1.0f) : ColText, Small, S, true);
			AddButton(TX, PY + 70.0f * S, TabW, TabH, [this, i]() { TownHallTab = i; });
			TX += TabW + TabGap;
		}
	}

	float X = PX + Pad;
	for (const TArray<FSection>& Column : Columns)
	{
		const float Right = X + ColW;
		float Y = PY + 72.0f * S + TabH + 12.0f * S;
		for (const FSection& Sec : Column)
		{
			DrawLabel(Sec.Title, X, Y, AccentColor, Small, 0.9f * S);
			DrawRect(ColTrack, X, Y + 18.0f * S, ColW, 1.0f);
			Y += HeadH;
			for (const FString& Line : Sec.Body)
			{
				DrawLabel(Line, X, Y, ColText, Small, S);
				Y += RowH;
			}
			if (Sec.Rows.Num() == 0 && Sec.Body.Num() == 0)
			{
				DrawLabel(Sec.EmptyText, X, Y, ColMuted, Small, S);
				Y += RowH;
			}
			for (const FRow& Row : Sec.Rows)
			{
				float TW = 0.0f, TH = 0.0f;
				GetTextSize(Row.Value, TW, TH, Small, S);
				DrawLabel(Row.Label, X, Y, Row.LabelColor, Small, S);
				DrawLabel(Row.Value, Right - TW, Y, Row.Color, Small, S);
				Y += RowH;
			}
			if (Sec.Actions.Num() > 0)
			{
				const float BtnGap = 6.0f * S;
				const float BtnW = (ColW - (Sec.Actions.Num() - 1) * BtnGap) / Sec.Actions.Num();
				float BX = X;
				for (const FAction& Action : Sec.Actions)
				{
					const bool bBlocked = !Action.Blocked.IsEmpty();
					DrawRect(FLinearColor(1.0f, 1.0f, 1.0f, Action.bActive ? 0.22f : bBlocked ? 0.03f : 0.08f), BX, Y, BtnW, BtnH);
					if (Action.bActive)
					{
						DrawRect(AccentColor, BX, Y + BtnH - 3.0f * S, BtnW, 3.0f * S);
					}
					DrawLabel(Action.Label, BX + 10.0f * S, Y + 6.0f * S, Action.bActive ? ColText
						: bBlocked ? ColMuted * FLinearColor(1.0f, 1.0f, 1.0f, 0.5f) : ColMuted, Small, S);
					if (!bBlocked)
					{
						AddButton(BX, Y, BtnW, BtnH, Action.OnClick);
					}
					BX += BtnW + BtnGap;
				}
				Y += BtnH + 4.0f * S;
			}
			for (const FString& Why : BlockedLines(Sec))
			{
				DrawLabel(Why, X, Y, ColWarn, Small, 0.9f * S);
				Y += RowH;
			}
			Y += SecGap;
		}
		X = Right + ColGap;
	}
}

void AWindwardHUD::DrawYearCard(float S)
{
	const FWindwardMonthReport R = Simulation->GetLastMonthReport();
	const FWindwardScores Scores = Simulation->GetScores();
	const FWindwardMetrics M = Simulation->GetMetrics();
	UFont* Small = GEngine->GetSmallFont();
	const float Pad = 24.0f * S, RowH = 22.0f * S, BtnH = 34.0f * S;
	const float W = 460.0f * S, H = 74.0f * S + (4 + Scores.Goals.Num()) * RowH + 34.0f * S + BtnH + Pad;
	const float X = (Canvas->SizeX - W) * 0.5f, Y = Canvas->SizeY * 0.24f;
	DrawCoverPanel(X, Y, W, H);
	DrawRect(AccentColor, X, Y, W, 3.0f * S);
	const int32 Year = Simulation->StartYear + (R.Month - 1) / 12;
	DrawLabel(FString::Printf(TEXT("Year %d of %d"), (R.Month - 1) / 12 + 1, Simulation->GetTermMonths() / 12), X + Pad, Y + 14.0f * S, ColMuted, Small, 0.95f * S);
	DrawLabel(FString::Printf(TEXT("Windward in %d"), Year), X + Pad, Y + 32.0f * S, ColText, Small, 1.7f * S);

	float RowY = Y + 74.0f * S;
	auto Row = [&](const FString& Label, const FString& Value, const FLinearColor& Color)
	{
		DrawRow(Label, Value, X + Pad, RowY, W - 2.0f * Pad, Color, ColText, S);
		RowY += RowH;
	};
	const float Clean = Simulation->GetCleanPercentLastYear();
	Row(TEXT("Money"), FString::Printf(TEXT("%s coins"), *Thousands(R.Money)), R.Money >= 0 ? ColText : ColBad);
	Row(TEXT("Clean power this year"), FString::Printf(TEXT("%.0f%% (target %.0f%%)"), Clean, Simulation->CleanPowerTarget), Grade(Clean, Simulation->CleanPowerTarget));
	Row(TEXT("CO2 used of the budget"), FString::Printf(TEXT("%s of %s t"), *Thousands(FMath::RoundToInt(R.CO2TotalTonnes)), *Thousands(FMath::RoundToInt(M.CarbonBudgetTonnes))), ColText);
	Row(TEXT("Support"), FString::Printf(TEXT("%.0f of 100"), R.Support), Grade(R.Support, Simulation->ReelectedAtApproval));
	RowY += 14.0f * S;
	for (const FWindwardGoalScore& G : Scores.Goals)
	{
		Row(GoalName(G.Goal), FString::Printf(TEXT("%.0f"), G.Score), ColScore);
	}
	DrawTextButton(TEXT("Continue"), X + Pad, RowY + 20.0f * S, W - 2.0f * Pad, BtnH, S, true, [this]() { Simulation->CloseYearCard(); });
}

void AWindwardHUD::DrawEventCard(float S)
{
	const FWindwardStoryEvent* E = Simulation->GetOpenEvent();
	if (!E)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	TArray<int32> Shown;
	for (int32 i = 0; i < E->Buttons.Num(); ++i)
	{
		if (Simulation->IsEventButtonShown(i))
		{
			Shown.Add(i);
		}
	}
	const int32 NumButtons = Shown.Num();
	const float Pad = 24.0f * S, LineH = 19.0f * S, BtnH = 34.0f * S, BtnGap = 8.0f * S;
	const float W = 560.0f * S, TextY = 74.0f * S;
	const float X = (Canvas->SizeX - W) * 0.5f, Y = Canvas->SizeY * 0.28f;
	// The panel must be drawn before the text, so its height comes from the lines counted in the last frame.
	const float H = TextY + EventTextLines * LineH + 16.0f * S + NumButtons * (BtnH + BtnGap) + 30.0f * S;
	DrawCoverPanel(X, Y, W, H);
	DrawRect(ColWarn, X, Y, W, 3.0f * S);
	const FWindwardMetrics M = Simulation->GetMetrics();
	DrawLabel(FString::Printf(TEXT("%s %d"), MonthName(M.Month), M.Year), X + Pad, Y + 16.0f * S, ColMuted, Small, 0.95f * S);
	DrawLabel(E->Title.ToString(), X + Pad, Y + 34.0f * S, ColText, Small, 1.7f * S);
	EventTextLines = DrawWrapped(Simulation->GetOpenCardText().ToString(), X + Pad, Y + TextY, W - 2.0f * Pad, ColText, 1.05f * S, LineH);
	if (const FText Warning = Simulation->GetOpenCardWarning(); !Warning.IsEmpty())
	{
		EventTextLines += DrawWrapped(Warning.ToString(), X + Pad, Y + TextY + (EventTextLines + 0.5f) * LineH, W - 2.0f * Pad, ColBad, 1.05f * S, LineH) + 1;
	}

	float BY = Y + TextY + EventTextLines * LineH + 16.0f * S;
	AWindwardSimulation* Sim = Simulation;
	for (const int32 i : Shown)
	{
		FText Why;
		const bool bCan = Sim->CanPickEventButton(i, Why);
		const FString Label = FText::Format(E->Buttons[i].Label, Sim->GetEventButtonCost(E->Buttons[i])).ToString();
		DrawRect(bCan ? FLinearColor(1.0f, 1.0f, 1.0f, 0.12f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.04f), X + Pad, BY, W - 2.0f * Pad, BtnH);
		DrawLabel(bCan ? Label : FString::Printf(TEXT("%s   %s"), *Label, *Why.ToString()), X + Pad + 12.0f * S, BY + 9.0f * S, bCan ? ColText : ColMuted, Small, 1.05f * S);
		if (bCan)
		{
			AddButton(X + Pad, BY, W - 2.0f * Pad, BtnH, [Sim, i]() { Sim->PickEventButton(i); });
		}
		BY += BtnH + BtnGap;
	}
	DrawLabel(TEXT("The game waits for your choice. M opens the Town Hall."), X + Pad, BY + 2.0f * S, ColMuted, Small, 0.9f * S);
}

void AWindwardHUD::DrawEndScreen(float S)
{
	const FWindwardGameResult R = Simulation->GetGameResult();
	const FWindwardScores Scores = Simulation->GetScores();
	UFont* Small = GEngine->GetSmallFont();
	const float Pad = 24.0f * S, RowH = 21.0f * S, HeadH = 24.0f * S, SecGap = 14.0f * S, BtnH = 36.0f * S;
	const float W = 860.0f * S, ColGap = 36.0f * S, ColW = (W - 2.0f * Pad - ColGap) * 0.5f;
	// Left: election (if there was one) and carbon. Right: scores. Below, over both: the big moves and the question.
	const float LeftH = (R.bElectionHeld ? HeadH + (3 + R.Votes.Num()) * RowH + SecGap : 0.0f) + HeadH + 3 * RowH;
	const float RightH = HeadH + (Scores.Goals.Num() + 2) * RowH;
	const float TopH = 110.0f * S, ColumnsH = FMath::Max(LeftH, RightH) + SecGap;
	const float MovesH = HeadH + FMath::Max(1, R.Moves.Num()) * RowH + SecGap;
	const float QuestionH = HeadH + 4.0f * S + R.Outcomes.Num() * RowH + SecGap;
	const float H = TopH + ColumnsH + MovesH + QuestionH + BtnH + Pad;
	const float X = (Canvas->SizeX - W) * 0.5f, Y = FMath::Max(78.0f * S, (Canvas->SizeY - H) * 0.4f);
	DrawCoverPanel(X, Y, W, H);
	DrawRect(R.bWon ? ColGood : R.bReelected ? ColWarn : ColBad, X, Y, W, 3.0f * S);
	DrawLabel(R.bWon ? TEXT("Re-elected. You win!") : R.bReelected ? TEXT("Re-elected, but not a win") : R.bElectionHeld ? TEXT("Voted out") : TEXT("Bankrupt"),
		X + W * 0.5f, Y + 16.0f * S, ColText, Small, 2.2f * S, true);
	DrawWrapped(R.Reason.ToString(), X + Pad, Y + 62.0f * S, W - 2.0f * Pad, ColText, S, 18.0f * S);

	float RowX = X + Pad, RowW = ColW, RowY = Y + TopH;
	auto Head = [&](const TCHAR* Title)
	{
		DrawLabel(Title, RowX, RowY, AccentColor, Small, 0.9f * S);
		DrawRect(ColTrack, RowX, RowY + 18.0f * S, RowW, 1.0f);
		RowY += HeadH;
	};
	auto Row = [&](const FString& Label, const FString& Value, const FLinearColor& Color, const FLinearColor& LabelColor = ColText)
	{
		DrawRow(Label, Value, RowX, RowY, RowW, Color, LabelColor, S);
		RowY += RowH;
	};
	auto MonthLabel = [this](int32 Month) { return FString::Printf(TEXT("%s %d"), MonthName((Month - 1) % 12 + 1), Simulation->StartYear + (Month - 1) / 12); };

	if (R.bElectionHeld)
	{
		const float Needed = Simulation->ReelectedAtApproval;
		Head(TEXT("ELECTION"));
		Row(TEXT("Approval"), FString::Printf(TEXT("%.1f of %.0f needed"), R.Approval, Needed), Grade(R.Approval, Needed));
		for (const FWindwardDistrictVote& V : R.Votes)
		{
			Row(FString::Printf(TEXT("   %s, %d people"), *V.Name.ToString(), V.People), FString::Printf(TEXT("%.1f"), V.Vote), V.People > 0 ? Grade(V.Vote, Needed) : ColMuted, ColMuted);
		}
		auto GroupRow = [&Row](const FText& Name, float Strength, float Max)
		{
			Row(FString::Printf(TEXT("%s, taken off every vote"), *Name.ToString()), FString::Printf(TEXT("%.2f of %.0f"), Strength, Max), Strength > 0.0f ? ColBad : ColText);
		};
		GroupRow(Simulation->OppositionName, Simulation->GetOppositionStrength(), Simulation->OppositionMax);
		GroupRow(Simulation->GreenTideName, Simulation->GetGreenTideStrength(), Simulation->GreenTideMax);
		RowY += SecGap;
	}
	Head(TEXT("CARBON"));
	Row(TEXT("CO2 used"), FString::Printf(TEXT("%s t"), *Thousands(FMath::RoundToInt(R.CO2UsedTonnes))), ColText);
	Row(TEXT("If coal had made all the power"), FString::Printf(TEXT("%s t"), *Thousands(FMath::RoundToInt(R.CO2IfAllCoalTonnes))), ColText);
	Row(TEXT("Clean power in the final year"), FString::Printf(TEXT("%.0f%% (target %.0f%%)"), R.FinalYearCleanPercent, Simulation->CleanPowerTarget),
		Grade(R.FinalYearCleanPercent, Simulation->CleanPowerTarget));

	RowX += ColW + ColGap;
	RowY = Y + TopH;
	Head(TEXT("GOALS"));
	for (const FWindwardGoalScore& G : Scores.Goals)
	{
		Row(GoalName(G.Goal), FString::Printf(TEXT("%.0f"), G.Score), ColScore);
	}
	Row(TEXT("Sustainability Quotient"), FString::Printf(TEXT("%.1f"), Scores.Quotient), ColScore);
	Row(TEXT("Medal"), StaticEnum<EWindwardMedal>()->GetDisplayNameTextByValue(static_cast<int64>(R.Medal)).ToString(), R.Medal == EWindwardMedal::None ? ColMuted : ColScore);

	RowX = X + Pad;
	RowW = W - 2.0f * Pad;
	RowY = Y + TopH + ColumnsH;
	Head(TEXT("WHEN THE QUOTIENT MOVED MOST"));
	for (const FWindwardQuotientMove& Move : R.Moves)
	{
		Row(FString::Printf(TEXT("%s   %s"), *MonthLabel(Move.Month), *Move.Cause.ToString()), FString::Printf(TEXT("%+.1f"), Move.Change), Move.Change > 0.0f ? ColGood : ColBad);
	}
	if (R.Moves.Num() == 0)
	{
		DrawLabel(TEXT("It never moved."), RowX, RowY, ColMuted, Small, S);
	}

	RowY = Y + TopH + ColumnsH + MovesH;
	DrawLabel(TEXT("Which district paid the most for your transition, and was that fair?"), RowX, RowY, ColText, Small, 1.15f * S);
	RowY += HeadH + 4.0f * S;
	for (const FWindwardDistrictOutcome& D : R.Outcomes)
	{
		Row(FString::Printf(TEXT("%s: %s"), *D.Name.ToString(), *D.Concern.ToString()), FString::Printf(TEXT("People %d to %d   Support %.0f to %.0f"), D.StartPeople, D.EndPeople, D.StartSupport, D.EndSupport),
			D.EndSupport >= D.StartSupport ? ColGood : ColBad, ColMuted);
	}

	const float BtnW = (W - 2.0f * Pad - 12.0f * S) * 0.5f, BtnY = Y + H - BtnH - Pad * 0.7f;
	DrawTextButton(TEXT("New game"), X + Pad, BtnY, BtnW, BtnH, S, true, [this]()
	{
		if (ACityPlayerController* PC = Cast<ACityPlayerController>(GetOwningPlayerController()))
		{
			PC->WindwardNewGame();
		}
	});
	DrawTextButton(TEXT("Keep looking"), X + Pad + BtnW + 12.0f * S, BtnY, BtnW, BtnH, S, false, [this]() { bShowEndScreen = false; });
}

// ============================================================ Milestones, construction, metric help

void AWindwardHUD::DrawMilestonePanel(float S)
{
	FText Title, Hint;
	float Progress = 0.0f;
	FString ProgressText;
	int32 Index = 0, Total = 0;
	UFont* Small = GEngine->GetSmallFont();
	const float X = 16.0f * S, W = 270.0f * S;
	const float Y = FMath::Max(OverlayPanelBottom, 300.0f * S);
	if (!Simulation->GetCurrentMilestone(Title, Hint, Progress, ProgressText, Index, Total))
	{
		DrawPanel(X - 8.0f * S, Y, W, 40.0f * S, PanelColor);
		DrawLabel(TEXT("All milestones complete!"), X, Y + 10.0f * S, ColGood, Small, 1.1f * S);
		return;
	}
	const float H = 128.0f * S;
	DrawPanel(X - 8.0f * S, Y, W, H, PanelColor);
	DrawRect(FLinearColor(1.0f, 0.82f, 0.3f, 1.0f), X - 8.0f * S, Y, 4.0f * S, H);
	DrawLabel(FString::Printf(TEXT("MILESTONE %d OF %d"), Index + 1, Total), X + 4.0f * S, Y + 8.0f * S, ColMuted, Small, 0.9f * S);
	DrawWrapped(Title.ToString(), X + 4.0f * S, Y + 26.0f * S, W - 24.0f * S, ColText, 1.2f * S, 19.0f * S);
	DrawWrapped(Hint.ToString(), X + 4.0f * S, Y + 66.0f * S, W - 24.0f * S, ColMuted, 0.88f * S, 14.0f * S);
	const float BX = X + 4.0f * S, BY = Y + H - 18.0f * S, BW = W - 24.0f * S - 80.0f * S;
	DrawRect(ColTrack, BX, BY, BW, 6.0f * S);
	DrawRect(FLinearColor(1.0f, 0.82f, 0.3f, 1.0f), BX, BY, BW * Progress, 6.0f * S);
	DrawLabel(ProgressText, BX + BW + 8.0f * S, BY - 6.0f * S, ColText, Small, 0.9f * S);
}

void AWindwardHUD::DrawConstruction(float S)
{
	if (!GridManager)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	const float Tile = GridManager->TileSize;
	TSet<int32> Now;
	for (const FWindwardBuilding& B : Simulation->GetAllBuildings())
	{
		const FVector Center = GridManager->GridToWorld(B.Origin) + FVector((B.Size.X - 1) * Tile * 0.5f, (B.Size.Y - 1) * Tile * 0.5f, Tile * 0.9f);
		if (B.IsBuilt())
		{
			if (UnderConstruction.Contains(B.Id) && B.Data)
			{
				AddWorldText(Center, B.Data->Role == EWindwardRole::CoalPlant ? FString(TEXT("Coal site battery ready!")) : FString::Printf(TEXT("%s built!"), *B.Data->DisplayName.ToString()), ColGood);
			}
			continue;
		}
		Now.Add(B.Id);
		FVector2D P;
		if (!PlayerOwner || !PlayerOwner->ProjectWorldLocationToScreen(Center, P))
		{
			continue;
		}
		const float W = 90.0f * S, H = 8.0f * S;
		DrawRect(FLinearColor(0, 0, 0, 0.55f), P.X - W * 0.5f - 2.0f, P.Y - 2.0f, W + 4.0f, H + 4.0f);
		DrawRect(FLinearColor(1.0f, 0.72f, 0.2f, 1.0f), P.X - W * 0.5f, P.Y, W * B.BuildProgress, H);
		DrawLabel(B.IsWaitingToStart() ? WaitingText(*Simulation, B)
			: FString::Printf(TEXT("Building %.0f%%"), B.BuildProgress * 100.0f), P.X, P.Y - 18.0f * S, ColText, Small, 0.9f * S, true);
	}
	UnderConstruction = MoveTemp(Now);
}

void AWindwardHUD::DrawMetricTooltip(float S)
{
	float MX = 0.0f, MY = 0.0f;
	if (!PlayerOwner || !PlayerOwner->GetMousePosition(MX, MY))
	{
		return;
	}
	for (const TPair<FBox2D, FString>& T : CardTips)
	{
		if (!T.Key.IsInside(FVector2D(MX, MY)))
		{
			continue;
		}
		const float W = 340.0f * S;
		const float X = FMath::Clamp(T.Key.Min.X, 8.0f, Canvas->SizeX - W - 8.0f);
		const float Y = T.Key.Max.Y + 8.0f * S;
		// Measure the wrapped height roughly: ~48 characters a line.
		const int32 Lines = FMath::Max(1, T.Value.Len() / 48 + 1);
		const float H = 16.0f * S + Lines * 16.0f * S;
		DrawRect(FLinearColor(0.02f, 0.04f, 0.05f, 0.95f), X, Y, W, H);
		DrawRect(AccentColor, X, Y, W, 2.0f * S);
		DrawWrapped(T.Value, X + 10.0f * S, Y + 8.0f * S, W - 20.0f * S, ColText, 0.92f * S, 16.0f * S);
		break;
	}
}

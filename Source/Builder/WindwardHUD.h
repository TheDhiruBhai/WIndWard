#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "WindwardHUD.generated.h"

class AGridManager;
class AWindwardSimulation;
class ACityPlayerController;
class UFont;

/**
 * The Windward game UI, drawn on the canvas (no widget assets needed):
 * - top bar: date, speed, and metric cards (money, people, happiness, clean power, jobs, CO2 budget, power mix) with goal scores
 * - bottom toolbar: clickable tools, the building palette (Build mode) and a placement status line
 * - hover card for the building under the cursor, toasts for citizen messages and warnings
 * - wind dial (top right): white = today's wind, brown = where smoke drifts this month
 * - game menu (button top right, or Esc without a tool): Resume, Controls, New game, Quit. Pauses the game
 * H hides the whole UI for clean recordings. Set as the game mode's HUD class.
 */
UCLASS(Blueprintable)
class BUILDER_API AWindwardHUD : public AHUD
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|UI")
	bool bShowUI = true;

	/** The UN Sustainable Development Goals panel (G, or click a goal card). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|UI")
	bool bShowGoalsPanel = false;

	/** The Town Hall panel with the money ledger (M, or click the Money card). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|UI")
	bool bShowTownHallPanel = false;

	/** Open tab of the Town Hall panel, counted from 0 (Money, Funding, Districts, Politics, Events, Notes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|UI", meta = (ClampMin = "0"))
	int32 TownHallTab = 0;

	/** Hides the simulation's on-screen debug text while this UI is up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|UI")
	bool bReplaceDebugText = true;

	/** Scales the whole UI (1 = designed for 1080p). 0 = automatic from screen height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|UI", meta = (ClampMin = "0"))
	float UIScale = 0.0f;

	/** How fast displayed numbers roll toward their real value (higher = snappier). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|UI", meta = (ClampMin = "0.1"))
	float NumberRollSpeed = 4.0f;

	/** No monthly report from this game speed up: the months pass too fast to read it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|UI", meta = (ClampMin = "0"))
	float HideReportFromSpeed = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|UI")
	FLinearColor PanelColor = FLinearColor(0.035f, 0.07f, 0.09f, 0.82f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|UI")
	FLinearColor AccentColor = FLinearColor(0.36f, 0.84f, 0.72f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Wind Dial")
	bool bShowWindDial = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Wind Dial", meta = (ClampMin = "16"))
	float DialRadius = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Wind Dial")
	FLinearColor WindColor = FLinearColor(0.92f, 0.95f, 0.96f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Wind Dial")
	FLinearColor SmokeColor = FLinearColor(0.69f, 0.54f, 0.38f, 1.0f);

	virtual void BeginPlay() override;
	virtual void DrawHUD() override;

	/** Shows a short message above the toolbar. */
	UFUNCTION(BlueprintCallable, Category = "Windward|UI")
	void PushToast(const FString& Text, FLinearColor Color, const FString& Speaker = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Windward|UI")
	void ToggleUI() { bShowUI = !bShowUI; }

	/** Opening one of these two panels closes the other. */
	UFUNCTION(BlueprintCallable, Category = "Windward|UI")
	void ToggleGoalsPanel();

	UFUNCTION(BlueprintCallable, Category = "Windward|UI")
	void ToggleTownHallPanel();

	/** Opens the Politics tab with the promise choices. The clock waits until the player presses Start. */
	UFUNCTION(BlueprintCallable, Category = "Windward|UI")
	void OpenPromiseChoice();

	/** The game menu. The clock waits while it is open. */
	UFUNCTION(BlueprintCallable, Category = "Windward|UI")
	void OpenMenu();

	UFUNCTION(BlueprintPure, Category = "Windward|UI")
	bool IsMenuOpen() const { return MenuPage != EMenuPage::None; }

	/** Esc in the menu: from a page back to the menu, from the menu back to the game. */
	UFUNCTION(BlueprintCallable, Category = "Windward|UI")
	void MenuBack();

	/** Text that floats up from a point in the world and fades (placement feedback: cost, kW, people). */
	UFUNCTION(BlueprintCallable, Category = "Windward|UI")
	void AddWorldText(FVector WorldLocation, const FString& Text, FLinearColor Color);

	/** Called by the controller on left click. Returns true if the click hit the UI (and was handled). */
	bool HandleClick(const FVector2D& ScreenPos);

	/** True if the point is over a UI panel (the world shouldn't react to the mouse there). */
	bool IsOverUI(const FVector2D& ScreenPos) const;

private:
	enum class EMenuPage : uint8 { None, Main, Controls, ConfirmNewGame, ConfirmQuit };
	EMenuPage MenuPage = EMenuPage::None;
	void SetMenuPage(EMenuPage Page);
	/** Covers the whole screen, so nothing behind it can be clicked. */
	void DrawMenu(float S);

	struct FButton
	{
		FBox2D Rect;
		TFunction<void()> OnClick;
	};
	struct FWorldText
	{
		FVector Location;
		FString Text;
		FLinearColor Color;
		double Time = 0.0;
	};
	TArray<FWorldText> WorldTexts;
	void DrawWorldTexts(float S);

	struct FToast
	{
		FString Speaker;
		FString Text;
		FLinearColor Color;
		double Time = 0.0;
		/** Clicking it opens the Money tab of the Town Hall. */
		bool bOpensTownHall = false;
	};

	bool EnsureRefs();
	void DrawTopBar(float S);
	void DrawToolbar(float S);
	void DrawHoverCard(float S);
	/** TopOffset = room to leave under the top bar. */
	void DrawToasts(float S, float TopOffset);
	void DrawWindDial(float S);
	void DrawInspectPanel(float S);
	void DrawOverlayPanel(float S);
	/** District names on the map, in the District view. */
	void DrawDistrictNames(float S);
	void DrawGoalsPanel(float S);
	void DrawTownHallPanel(float S);
	void DrawMilestonePanel(float S);
	void DrawEndScreen(float S);
	/** The card after a finished year. */
	void DrawYearCard(float S);
	/** The line for this month under the top bar, in the first months. Returns the height it takes. */
	float DrawMonthHint(float S);
	/** The open Field Note, bottom left. The game goes on behind it. */
	void DrawFieldNote(float S);
	/** The card of the story event that waits for a choice. */
	void DrawEventCard(float S);
	void DrawConstruction(float S);
	void DrawMetricTooltip(float S);

	UFUNCTION()
	void HandleMonthPassed(const FWindwardMetrics& Metrics);

	/** Top-bar cards this frame, for hover explanations. */
	TArray<TPair<FBox2D, FString>> CardTips;
	TSet<int32> UnderConstruction;
	float OverlayPanelBottom = 0.0f;
	/** Breaks the text between words into lines of at most MaxW. */
	TArray<FString> WrapText(const FString& Text, float MaxW, float Scale);
	/** Returns the number of lines. */
	int32 DrawWrapped(const FString& Text, float X, float Y, float MaxW, const FLinearColor& Color, float Scale, float LineH);
	void DrawCard(float X, float Y, float W, float H, const FString& Label, const FString& Value, const FLinearColor& ValueColor,
		float Bar, const FLinearColor& BarColor, float Target, float Score, float S);
	void DrawPanel(float X, float Y, float W, float H, const FLinearColor& Color);
	/** A panel that also takes away the buttons it covers. */
	void DrawCoverPanel(float X, float Y, float W, float H);
	/** Label on the left, value against the right edge. */
	void DrawRow(const FString& Label, const FString& Value, float X, float Y, float W, const FLinearColor& Color, const FLinearColor& LabelColor, float S);
	/** A button with a centred label. */
	void DrawTextButton(const FString& Label, float X, float Y, float W, float H, float S, bool bStrong, TFunction<void()> OnClick);
	void DrawLabel(const FString& Text, float X, float Y, const FLinearColor& Color, UFont* Font, float Scale, bool bCentered = false);
	void AddButton(float X, float Y, float W, float H, TFunction<void()> OnClick);
	float Roll(FName Key, float Target);
	FVector2D ScreenDirection(float GridDegrees) const;
	void DrawArrow(const FVector2D& Center, const FVector2D& Dir, float Length, const FLinearColor& Color, float Thickness);

	UFUNCTION()
	void HandleSimMessage(const FText& Speaker, const FText& Message);

	UFUNCTION()
	void HandleGameEnded(bool bWon, const FText& Reason);

	UFUNCTION()
	void HandleGameReset();

	UPROPERTY()
	TObjectPtr<AWindwardSimulation> Simulation;

	UPROPERTY()
	TObjectPtr<AGridManager> GridManager;

	TArray<FButton> Buttons;
	TArray<FBox2D> Panels;
	TArray<FToast> Toasts;
	TMap<FName, float> Rolled;
	double LastDrawTime = 0.0;
	float DeltaSeconds = 0.0f;
	/** True from the end of the game until a reset, or until the player chooses to keep looking. */
	bool bShowEndScreen = false;
	/** The player pressed "Hide hints". Stays on after a new game, until the level is loaded again. */
	bool bHideHints = false;
	/** A yearly or event card was open in the last frame. */
	bool bHadCard = false;
	/** Lines of text on the event card, counted while drawing. */
	int32 EventTextLines = 3;
	bool bBoundEvents = false;
};

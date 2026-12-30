#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WindwardSimulation.h"
#include "CityPlayerController.generated.h"

class AGridManager;
class AStaticMeshActor;
class AWindwardSimulation;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UWindwardBuildingData;

UENUM(BlueprintType)
enum class EPlacementMode : uint8
{
	Inspect      UMETA(DisplayName = "Select / Inspect"),
	Building     UMETA(DisplayName = "Building Placement"),
	Road         UMETA(DisplayName = "Road Placement"),
	PowerLine    UMETA(DisplayName = "Power Line"),
	ZoneHomes    UMETA(DisplayName = "Homes Zone"),
	ZoneIndustry UMETA(DisplayName = "Industry Zone"),
	Bulldoze     UMETA(DisplayName = "Bulldoze")
};

UCLASS(Blueprintable)
class BUILDER_API ACityPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ACityPlayerController();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement")
	EPlacementMode CurrentMode = EPlacementMode::Inspect;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement|Assets")
	TObjectPtr<UStaticMesh> BuildingMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement|Assets")
	TObjectPtr<UStaticMesh> RoadMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement|Materials")
	TObjectPtr<UMaterialInterface> GhostBuildingMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement|Materials")
	TObjectPtr<UMaterialInterface> BuildingSolidMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement|Materials")
	TObjectPtr<UMaterialInterface> RoadTileMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement|Visuals")
	FLinearColor GhostFreeColor = FLinearColor(0.12f, 0.92f, 0.25f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement|Visuals")
	FLinearColor GhostBlockedColor = FLinearColor(0.95f, 0.12f, 0.12f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Placement|Visuals")
	float RoadElevationOffset = 2.0f;

	UFUNCTION(BlueprintCallable, Category = "Placement")
	void SelectBuildingMode();

	UFUNCTION(BlueprintCallable, Category = "Placement")
	void SelectRoadMode();

	UFUNCTION(BlueprintCallable, Category = "Placement")
	void CancelRoadDrag();

	// ---------- Windward simulation hooks (used when an AWindwardSimulation is in the level) ----------

	/** Buildings the player can pick with Q / E (or from the UI). The first one is selected at start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	TArray<TObjectPtr<UWindwardBuildingData>> BuildMenu;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	TObjectPtr<UWindwardBuildingData> SelectedBuilding;

	/** Shows where smoke lands (this month's wind) when placing a polluting building or hovering over one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Plume Preview")
	bool bShowPlumePreview = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Plume Preview")
	FLinearColor PlumePreviewColor = FLinearColor(0.45f, 0.33f, 0.22f, 1.0f);

	/** Pollution at which a preview square reaches full size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Plume Preview", meta = (ClampMin = "1"))
	float PlumeFullSizeAt = 60.0f;

	/** Outline around the selected building. Real meshes: debug drawing does not exist in Shipping builds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Selection")
	FLinearColor SelectionColor = FLinearColor(FColor(92, 214, 184));

	/** Thickness of the outline, as a part of a cell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Selection", meta = (ClampMin = "0.001"))
	float SelectionLineWidth = 0.03f;

	/** R toggles. Swaps the footprint's width and depth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	bool bRotateBuilding = false;

	/** Picking another building goes back to paying as the town. */
	UFUNCTION(BlueprintCallable, Category = "Windward")
	void SelectBuildingData(UWindwardBuildingData* Data);

	/** How to pay for the selected building, if it offers a choice. */
	UFUNCTION(BlueprintCallable, Category = "Windward")
	void SelectBuildOwner(EWindwardOwner NewOwner) { ChosenOwner = NewOwner; }

	/** Who will own the next building placed: the chosen owner, or the town if there is no choice. */
	UFUNCTION(BlueprintPure, Category = "Windward")
	EWindwardOwner GetBuildOwner() const;

	UFUNCTION(BlueprintCallable, Category = "Windward")
	void SelectPowerLineMode();

	UFUNCTION(BlueprintCallable, Category = "Windward")
	void SelectHomesZoneMode();

	UFUNCTION(BlueprintCallable, Category = "Windward")
	void SelectIndustryZoneMode();

	UFUNCTION(BlueprintCallable, Category = "Windward")
	void SelectBulldozeMode();

	UFUNCTION(BlueprintCallable, Category = "Windward")
	void NextBuilding();

	UFUNCTION(BlueprintCallable, Category = "Windward")
	void PreviousBuilding();

	UFUNCTION(BlueprintCallable, Category = "Windward")
	void ToggleRotate();

	UFUNCTION(BlueprintCallable, Category = "Windward")
	void TogglePause();

	/** Cycles 1x, 2x, 4x, 8x. */
	UFUNCTION(BlueprintCallable, Category = "Windward")
	void CycleSpeed();

	UFUNCTION(BlueprintPure, Category = "Windward")
	AWindwardSimulation* GetSimulation() const;

	/** Console test: builds a road with a power line, Homes and Industry zones beside it, and a wind turbine. */
	UFUNCTION(Exec)
	void WindwardTestTown();

	/**
	 * Console: WindwardEconTest <Plan> [Seed] [NoEvents]. Starts a new game, plays the plan's scripted actions to the end of
	 * the game and writes one row a month to Saved/EconTest/<Plan>_<Seed>.csv,
	 * and one row per money line to <Plan>_<Seed>_ledger.csv. Plans are in GetEconPlans().
	 * With NoEvents the story events are off and the files are called <Plan>_<Seed>_NoEvents.
	 */
	UFUNCTION(Exec)
	void WindwardEconTest(const FString& Plan, int32 Seed = 0, const FString& Option = TEXT(""));

	/** Console test: WindwardEvent <Id> <Month> turns a story event on in that month, or off with 0. Until the level is loaded again. */
	UFUNCTION(Exec)
	void WindwardEvent(FName Id, int32 Month);

	/** Console test: WindwardPlace <Data Asset> <X> <Y> [Town|Community|Developer] places a building from the build menu, as a click would. */
	UFUNCTION(Exec)
	void WindwardPlace(const FString& Building, int32 X, int32 Y, const FString& ForOwner = TEXT("Town"));

	/** Console test: WindwardWithdraw <Id> withdraws a project before building starts. WindwardPlace logs the id. */
	UFUNCTION(Exec)
	void WindwardWithdraw(int32 BuildingId);

	/** Console test: WindwardPick <Button> picks a button (1 = the first) on the open event card. Without -unattended, WindwardSkip stops at cards. */
	UFUNCTION(Exec)
	void WindwardPick(int32 Button);

	/** Console test: prints a patch of noise-generated terrain to the log (~ water, ^ hills, . land). */
	UFUNCTION(Exec)
	void WindwardTerrainSample(int32 OriginX = -40, int32 OriginY = -20);

	UFUNCTION(BlueprintPure, Category = "Windward")
	FIntPoint GetHoveredCell() const { return HoveredCell; }

	/** What placing the selected building here would do (for the HUD's status line). Empty when not placing. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	FString PlacementStatus;

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bPlacementOk = false;

	/** Console: jumps the simulation forward (WindwardSkip 6 = six months). For growing a town on camera. */
	UFUNCTION(Exec)
	void WindwardSkip(int32 Months = 1);

	/** Building picked with the Select tool (INDEX_NONE = none). The HUD shows its panel and actions. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 SelectedBuildingId = INDEX_NONE;

	/** 0 or the toolbar: click buildings to inspect them and act on them (insulate, rooftop solar, close coal). */
	UFUNCTION(BlueprintCallable, Category = "Windward")
	void SelectInspectMode();

	UFUNCTION(BlueprintCallable, Category = "Windward")
	void ClearSelection() { SelectedBuildingId = INDEX_NONE; }

	/** O: cycles the info views (off, pollution, noise, power, happiness, districts). */
	UFUNCTION(Exec, BlueprintCallable, Category = "Windward")
	void CycleOverlay();

	/** G: shows or hides the UN goals panel. */
	UFUNCTION(Exec, BlueprintCallable, Category = "Windward")
	void ToggleGoalsPanel();

	/** M: shows or hides the Town Hall panel (last month's money and this month's spending). */
	UFUNCTION(Exec, BlueprintCallable, Category = "Windward")
	void ToggleTownHallPanel();

	/** H: hides or shows the game UI (for clean recordings). */
	UFUNCTION(BlueprintCallable, Category = "Windward")
	void ToggleGameUI();

	/** F9 (not in Shipping builds), the menu, or WindwardNewGame in the console: resets the town and lets the player pick promises before the clock starts. */
	UFUNCTION(Exec, BlueprintCallable, Category = "Windward")
	void WindwardNewGame();

	/** Console test: a new game with these promises (ids joined by +, or none), without the choice screen. */
	UFUNCTION(Exec)
	void WindwardPromises(const FString& Ids);

	/** Console: resets the town to the smoky start, without the promise choice and without a pause. */
	UFUNCTION(Exec, BlueprintCallable, Category = "Windward")
	void ResetDemoTown();

	/** F10 (not in Shipping builds), or DemoCleanEnergy in the console: places 2 wind turbines and 1 solar plant and closes the coal plant by force. */
	UFUNCTION(Exec, BlueprintCallable, Category = "Windward")
	void DemoCleanEnergy();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupInputComponent() override;

private:
	void EnsureAssetsLoaded();
	void EnsureGhostBuildingActor();
	void ResetActiveDrags();
	void ResetTown();
	/** For test commands: if the player is still picking promises, start the game with the ones picked so far. */
	void SkipPromiseChoice();
	/** Picks these and starts the clock. Right after ResetTown(). */
	void StartTermWith(const TArray<FName>& Ids);
	bool TraceCursorToGround(FVector& OutHitLocation) const;
	void UpdateBuildingPreview(const FVector& GroundLocation);
	void UpdateRoadPreview(const FVector& GroundLocation);
	void ApplyRoadTransformAndUV(AStaticMeshActor* RoadActor, UMaterialInstanceDynamic* RoadMID, const FIntPoint& StartCell, const FIntPoint& EndCell) const;
	void HandleLeftClick();
	/** Cancels the current tool. Without one, opens the menu, or goes back a step in it. */
	void HandleEscape();
	void UpdateSelectionOutline();
	/** An empty set of flat-coloured mesh instances on its own actor. */
	class UInstancedStaticMeshComponent* MakeMarkerISM(const TCHAR* Name, UStaticMesh* Mesh, const FLinearColor& Color) const;
	void PlaceBuildingAtCell(const FIntPoint& Cell);
	void HandleAreaClick(const FIntPoint& ClickedCell);
	void ShowMessage(const FString& Text, const FColor& Color = FColor(255, 150, 120)) const;
	bool IsAreaMode() const;
	void FloatText(const FIntPoint& Cell, const FIntPoint& Size, float Height, const FString& Text, const FLinearColor& Color) const;
	/** Where the selected building goes for a cursor cell: snapped flush to the nearest road when the road-driven grid is on. */
	void ResolveBuildingPlacement(const FIntPoint& Cursor, FIntPoint& OutOrigin, bool& bOutRotated) const;
	/** Keeps roads straight on the grid (along X or Y) when the simulation runs. */
	FIntPoint ConstrainRoadEnd(const FIntPoint& Start, const FIntPoint& End) const;

	UPROPERTY()
	TObjectPtr<AWindwardSimulation> Simulation;

	EWindwardOwner ChosenOwner = EWindwardOwner::Town;

	bool bIsDraggingArea = false;
	FIntPoint AreaStartCell = FIntPoint::ZeroValue;

	void UpdatePlumePreview();
	void ClearPlumePreview();

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> OutlineISM;

	/** The building the outline is drawn around now. */
	int32 OutlinedBuildingId = INDEX_NONE;

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> PlumeISM;

	FString LastPlumeKey;

	UPROPERTY()
	TObjectPtr<AGridManager> GridManager;

	UPROPERTY()
	TObjectPtr<AStaticMeshActor> GhostBuildingActor;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> GhostBuildingMID;

	UPROPERTY()
	TObjectPtr<AStaticMeshActor> RoadPreviewActor;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> RoadPreviewMID;

	bool bHasValidCursorHit = false;
	FVector LastGroundHitLocation = FVector::ZeroVector;
	FIntPoint HoveredCell = FIntPoint::ZeroValue;

	bool bIsDraggingRoad = false;
	FIntPoint RoadStartCell = FIntPoint::ZeroValue;
};

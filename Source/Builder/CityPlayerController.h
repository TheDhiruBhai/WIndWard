#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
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
	EPlacementMode CurrentMode = EPlacementMode::Building;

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

	/** R toggles. Swaps the footprint's width and depth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	bool bRotateBuilding = false;

	UFUNCTION(BlueprintCallable, Category = "Windward")
	void SelectBuildingData(UWindwardBuildingData* Data);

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

	UFUNCTION(BlueprintPure, Category = "Windward")
	FIntPoint GetHoveredCell() const { return HoveredCell; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupInputComponent() override;

private:
	void EnsureAssetsLoaded();
	void EnsureGhostBuildingActor();
	bool TraceCursorToGround(FVector& OutHitLocation) const;
	void UpdateBuildingPreview(const FVector& GroundLocation);
	void UpdateRoadPreview(const FVector& GroundLocation);
	void ApplyRoadTransformAndUV(AStaticMeshActor* RoadActor, UMaterialInstanceDynamic* RoadMID, const FIntPoint& StartCell, const FIntPoint& EndCell) const;
	void HandleLeftClick();
	void PlaceBuildingAtCell(const FIntPoint& Cell);
	void HandleAreaClick(const FIntPoint& ClickedCell);
	void ShowMessage(const FString& Text, const FColor& Color = FColor(255, 150, 120)) const;
	bool IsAreaMode() const;

	UPROPERTY()
	TObjectPtr<AWindwardSimulation> Simulation;

	bool bIsDraggingArea = false;
	FIntPoint AreaStartCell = FIntPoint::ZeroValue;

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

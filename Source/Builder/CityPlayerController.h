#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "CityPlayerController.generated.h"

class AGridManager;
class AStaticMeshActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;

UENUM(BlueprintType)
enum class EPlacementMode : uint8
{
	Building UMETA(DisplayName = "Building Placement"),
	Road     UMETA(DisplayName = "Road Placement")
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

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GridManager.generated.h"

class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;

UCLASS(Blueprintable)
class BUILDER_API AGridManager : public AActor
{
	GENERATED_BODY()

public:
	AGridManager();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grid", meta = (ClampMin = "1", UIMin = "1"))
	int32 GridSizeX = 12;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grid", meta = (ClampMin = "1", UIMin = "1"))
	int32 GridSizeY = 12;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grid", meta = (ClampMin = "10.0", UIMin = "10.0"))
	float TileSize = 200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grid|Visuals")
	bool bDrawDebugGrid = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grid|Visuals")
	FLinearColor GridLineColor = FLinearColor(0.32f, 0.45f, 0.58f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grid|Visuals", meta = (ClampMin = "0.5", UIMin = "0.5"))
	float GridLineThickness = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grid|Visuals")
	TObjectPtr<UMaterialInterface> GroundMaterial;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Grid")
	TMap<FIntPoint, bool> OccupancyMap;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Grid|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Grid|Components")
	TObjectPtr<UStaticMeshComponent> GroundPlaneMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Grid|Components")
	TObjectPtr<UInstancedStaticMeshComponent> NonRoadGroundISM;

	UFUNCTION(BlueprintPure, Category = "Grid")
	FIntPoint WorldToGrid(FVector WorldLocation) const;

	UFUNCTION(BlueprintPure, Category = "Grid")
	FVector GridToWorld(FIntPoint GridCoords) const;

	UFUNCTION(BlueprintPure, Category = "Grid")
	bool IsCellInBounds(FIntPoint GridCoords) const;

	UFUNCTION(BlueprintPure, Category = "Grid")
	bool IsCellValidAndFree(FIntPoint GridCoords) const;

	UFUNCTION(BlueprintCallable, Category = "Grid")
	void SetCellOccupied(FIntPoint GridCoords, bool bOccupied);

	UFUNCTION(BlueprintCallable, Category = "Grid")
	void ResetGrid();

	UFUNCTION(BlueprintCallable, Category = "Grid")
	TArray<FIntPoint> GetCellsOverlappedBySegment(FVector WorldStart, FVector WorldEnd, float RoadWidth) const;

	UFUNCTION(BlueprintPure, Category = "Grid")
	FIntPoint ClampCellToBounds(FIntPoint GridCoords) const;

	UFUNCTION(BlueprintPure, Category = "Grid")
	float GetGroundZ() const;

	UFUNCTION(BlueprintPure, Category = "Grid")
	FVector GetGridOriginWorld() const;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool ShouldTickIfViewportsOnly() const override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	/** True once ResetGrid has run in this game, so BeginPlay does not clear cells that are already in use. */
	bool bGridReady = false;

	void UpdateGroundPlane();
	void DrawDebugGridLines() const;
	static float DistanceSqSegmentToAABB2D(const FVector2D& SegA, const FVector2D& SegB, const FVector2D& BoxMin, const FVector2D& BoxMax);
};

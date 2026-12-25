#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WindwardSimulation.h"
#include "WindwardCitizens.generated.h"

class AGridManager;
class UInstancedStaticMeshComponent;

/**
 * Visible townspeople: low-poly walkers on the pavements and cars in the lanes, travelling the road
 * network between real buildings. Numbers follow the simulation (walkers from population, cars from
 * employed workers). Daytime trips go from home to work, the market or a park; evenings head home;
 * nights are quiet. Purely visual: the simulation's numbers don't depend on them.
 * Lives on the WindwardSimulation actor.
 */
UCLASS(ClassGroup = (Windward), meta = (BlueprintSpawnableComponent))
class BUILDER_API UWindwardCitizensComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWindwardCitizensComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Citizens")
	bool bShowCitizens = true;

	/** One walker on screen per this many residents. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Citizens", meta = (ClampMin = "1"))
	int32 ResidentsPerWalker = 5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Citizens", meta = (ClampMin = "0"))
	int32 MaxWalkers = 140;

	/** One car on screen per this many employed workers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Citizens", meta = (ClampMin = "1"))
	int32 WorkersPerCar = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Citizens", meta = (ClampMin = "0"))
	int32 MaxCars = 45;

	/** Tiles a second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Citizens", meta = (ClampMin = "0.05"))
	float WalkSpeed = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Citizens", meta = (ClampMin = "0.1"))
	float CarSpeed = 1.7f;

	UFUNCTION(BlueprintPure, Category = "Windward|Citizens")
	int32 GetWalkersOnScreen() const;

	UFUNCTION(BlueprintPure, Category = "Windward|Citizens")
	int32 GetCarsOnScreen() const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FAgent
	{
		TArray<FIntPoint> Path;
		int32 Seg = 0;
		float Along = 0.0f;
		FVector Pos = FVector::ZeroVector;
		float Yaw = 0.0f;
		bool bCar = false;
		float Side = 0.4f;
		int32 Look = 0;
		float Speed = 1.0f;
		float Phase = 0.0f;
		int32 HomeId = INDEX_NONE;
		int32 AtId = INDEX_NONE;
		float Wait = 0.0f;
		bool bArrived = false;
	};

	/** Sends everyone from the old town away and forgets its roads and buildings. */
	UFUNCTION()
	void HandleGameReset();

	bool Setup();
	void RefreshRoads();
	bool AccessCell(const FWindwardBuilding& B, FIntPoint& Out) const;
	bool FindPath(const FIntPoint& From, const FIntPoint& To, TArray<FIntPoint>& Out) const;
	bool PlanTrip(FAgent& A);
	bool SpawnAgent(bool bCar);
	FVector CellPos(const FIntPoint& Cell) const;
	void Render();

	TArray<FAgent> Agents;
	TSet<FIntPoint> Roads;
	int32 LastRoadCount = -1;
	float PopulationTimer = 0.0f;
	float CacheTimer = 0.0f;
	TArray<FWindwardBuilding> CachedBuildings;

	UPROPERTY()
	TObjectPtr<AWindwardSimulation> Sim;

	UPROPERTY()
	TObjectPtr<AGridManager> Grid;

	/** 0-3 walker shirts, 4 heads, 5-8 car bodies, 9 car cabins. */
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
};

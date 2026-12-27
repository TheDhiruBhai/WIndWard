#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WindwardBuildingData.generated.h"

class UStaticMesh;
class UMaterialInterface;

/** What a building does in the simulation. Drives which rules apply to it. */
UENUM(BlueprintType)
enum class EWindwardRole : uint8
{
	Home       UMETA(DisplayName = "Home"),
	Industry   UMETA(DisplayName = "Industry (workshop, factory)"),
	Service    UMETA(DisplayName = "Town service (hall, school, clinic)"),
	Market     UMETA(DisplayName = "Market square"),
	Park       UMETA(DisplayName = "Park"),
	CoalPlant  UMETA(DisplayName = "Coal power station"),
	Solar      UMETA(DisplayName = "Solar"),
	Wind       UMETA(DisplayName = "Wind"),
	Battery    UMETA(DisplayName = "Battery")
};

/** Colour-coding group shown to the player (map key, outlines, icons). */
UENUM(BlueprintType)
enum class EWindwardCategory : uint8
{
	Home,
	Industry,
	TownService,
	CleanPower,
	FossilPower,
	Park
};

/**
 * One Data Asset per building type (design doc: "Building settings live in Data Assets").
 * Create in the Content Browser: Miscellaneous > Data Asset > WindwardBuildingData.
 * All numbers are starting values from the design doc and the browser demo; tune freely.
 */
UCLASS(BlueprintType)
class BUILDER_API UWindwardBuildingData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// ---------- Info ----------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info")
	FText DisplayName;

	/** One plain line shown in hover cards, e.g. "Works in daylight only." */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Info")
	EWindwardRole Role = EWindwardRole::Home;

	// ---------- Placement ----------
	/** Width x depth in grid cells. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	FIntPoint Footprint = FIntPoint(1, 1);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0"))
	int32 Cost = 0;

	/** Months it takes to build. 0 = instantly. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement", meta = (ClampMin = "0"))
	int32 BuildMonths = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	bool bPlayerCanPlace = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	bool bPlayerCanRemove = true;

	/** Design doc rule: every building needs a road touching its footprint. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placement")
	bool bNeedsRoadAccess = true;

	// ---------- Power ----------
	/** Average power this building uses (kW). Homes use 70% of this once insulated. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power", meta = (ClampMin = "0"))
	float PowerUseKW = 0.0f;

	/** Maximum output for Solar, Wind and CoalPlant roles (kW). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power", meta = (ClampMin = "0"))
	float MaxOutputKW = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power|Battery", meta = (ClampMin = "0"))
	float BatteryCapacityKWh = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power|Battery", meta = (ClampMin = "0"))
	float BatteryRateKW = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power|Battery", meta = (ClampMin = "0", ClampMax = "1"))
	float BatteryEfficiency = 0.9f;

	/** Tonnes of CO2 per MWh produced (coal = 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power", meta = (ClampMin = "0"))
	float CO2PerMWh = 0.0f;

	// ---------- People and money ----------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "People", meta = (ClampMin = "0"))
	int32 Residents = 0;

	/** Jobs provided. For the market this is the "Busy" figure; Partly open gives a third. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "People", meta = (ClampMin = "0"))
	int32 Jobs = 0;

	/** Coins a month (industry). Reduced by the share of the month spent in blackout. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "People", meta = (ClampMin = "0"))
	int32 MonthlyIncome = 0;

	// ---------- Effects on nearby homes (rings, in cells, measured from the footprint edge) ----------
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects", meta = (ClampMin = "0"))
	float Pollution = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects", meta = (ClampMin = "0"))
	int32 PollutionRadius = 0;

	/** Happiness lost inside the noise ring. Only the loudest ring counts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects", meta = (ClampMin = "0"))
	int32 NoisePenalty = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects", meta = (ClampMin = "0"))
	int32 NoiseRadius = 0;

	/** Happiness gained inside the ring (park +10 within 3, market +10 within 10). Counts once per source type. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects", meta = (ClampMin = "0"))
	int32 HappinessBonus = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects", meta = (ClampMin = "0"))
	int32 HappinessRadius = 0;

	/** Pollution removed from each cell in range (park = 5 within 2). Capped at 30 per cell overall. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects", meta = (ClampMin = "0"))
	float PollutionCleaning = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects", meta = (ClampMin = "0"))
	int32 PollutionCleaningRadius = 0;

	// ---------- Climate ----------
	/** CO2 released when the player builds it (counts against the carbon budget). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Climate", meta = (ClampMin = "0"))
	float EmbodiedCO2Tonnes = 0.0f;

	// ---------- Visuals ----------
	/** Leave empty to use a coloured placeholder cube sized to the footprint. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UMaterialInterface> Material;

	/** Placeholder cube height, in cells. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals", meta = (ClampMin = "0.05"))
	float PlaceholderHeight = 0.6f;

	UFUNCTION(BlueprintPure, Category = "Windward")
	EWindwardCategory GetCategory() const;

	/** Colour for this building's category (design doc map key). */
	UFUNCTION(BlueprintPure, Category = "Windward")
	FLinearColor GetCategoryColor() const;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("WindwardBuilding"), GetFName());
	}
};

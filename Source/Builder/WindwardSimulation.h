#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WindwardBuildingData.h"
#include "WindwardSimulation.generated.h"

class ADirectionalLight;
class AExponentialHeightFog;
class AGridManager;

UENUM(BlueprintType)
enum class EWindwardZone : uint8
{
	None,
	Homes,
	Industry
};

/** Info views, like a city builder's data overlays. */
UENUM(BlueprintType)
enum class EWindwardOverlay : uint8
{
	None,
	Pollution,
	Noise,
	Power,
	Happiness,
	/** Keep last: CycleOverlay counts up to it. */
	Districts
};

UENUM(BlueprintType)
enum class EWindwardWind : uint8
{
	Calm,
	Medium,
	Strong
};

UENUM(BlueprintType)
enum class EWindwardMarketState : uint8
{
	Empty,
	PartlyOpen,
	Busy
};

/** What the town charges for electricity. */
UENUM(BlueprintType)
enum class EWindwardTariff : uint8
{
	Cheap,
	Fair,
	FullCost UMETA(DisplayName = "Full cost")
};

/** What the town promises in return for the Clean Islands Grant. */
UENUM(BlueprintType)
enum class EWindwardGrantPromise : uint8
{
	CleanPower UMETA(DisplayName = "Clean power"),
	CoalClosed UMETA(DisplayName = "Coal closed")
};

UENUM(BlueprintType)
enum class EWindwardGrantStatus : uint8
{
	NotTaken UMETA(DisplayName = "Not taken"),
	Active,
	Kept,
	Missed
};

/** Steps to close the coal plant, in order. There is no way back. */
UENUM(BlueprintType)
enum class EWindwardCoalStage : uint8
{
	Open,
	Announced,
	/** Fewer jobs and less smoke. It still fills any gap in the power. */
	BackupOnly UMETA(DisplayName = "Backup only"),
	Closed,
	/** The site is, or is being turned into, a battery. */
	Repurposed
};

/** Who owns a building, and so who earns from its power. */
UENUM(BlueprintType)
enum class EWindwardOwner : uint8
{
	Town,
	/** Residents: the town still runs it, sells its power and pays the upkeep. */
	Community,
	/** Private: sells its own power and pays its own upkeep. */
	Developer,
	/** Rooftop solar. */
	Household
};

/** Given at the end of the game for the Quotient. */
UENUM(BlueprintType)
enum class EWindwardMedal : uint8
{
	None UMETA(DisplayName = "No medal"),
	Bronze,
	Silver,
	Gold,
	Platinum
};

/** Jobs on offer in town, by sector. */
USTRUCT(BlueprintType)
struct FWindwardJobs
{
	GENERATED_BODY()

	/** At the coal plant. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 9") int32 Fossil = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 9") int32 Industry = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 9") int32 Construction = 0;
	/** Running finished community wind and solar, whoever owns it. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 9") int32 CleanOperations = 0;
	/** Market, school, clinic and town hall. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 9") int32 Services = 0;

	int32 Other() const { return Industry + Construction + CleanOperations + Services; }
	int32 Total() const { return Fossil + Other(); }
};

/** One line of a home's "Why is Happiness X?" breakdown. */
USTRUCT(BlueprintType)
struct FWindwardHappinessFactor
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	FText Reason;

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 Amount = 0;
};

/** A placed building and its live state. */
USTRUCT(BlueprintType)
struct FWindwardBuilding
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 Id = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	TObjectPtr<UWindwardBuildingData> Data = nullptr;

	/** Lowest-X, lowest-Y cell of the footprint. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	FIntPoint Origin = FIntPoint::ZeroValue;

	/** Footprint after rotation. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	FIntPoint Size = FIntPoint(1, 1);

	/** Homes only: false = run-down and empty. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bLivedIn = true;

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bInsulated = false;

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bRooftopSolar = false;

	/** Coal plant only. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	EWindwardCoalStage CoalStage = EWindwardCoalStage::Open;

	/** Coal plant: it still burns coal when the town needs it. */
	bool IsCoalRunning() const { return CoalStage < EWindwardCoalStage::Closed; }

	/** Coal plant: month its closure was announced (1 = the first month). 0 = not announced. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 CoalAnnouncedMonth = 0;

	/** Coal plant: the climate emergency or F10 closed it, not the player, so it does not count for the milestone or the grant. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bForcedClosed = false;

	/** Placed by the player, whoever owns it (counts embodied CO2 and refunds on removal). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bPlayerBuilt = false;

	/** Owner of the building itself. For its power use GetPowerOwner(). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	EWindwardOwner Owner = EWindwardOwner::Town;

	/** Owner of the power made here: rooftop solar belongs to the household, not to the owner of the building. */
	EWindwardOwner GetPowerOwner() const { return bRooftopSolar ? EWindwardOwner::Household : Owner; }

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float BatteryChargeKWh = 0.0f;

	/** Part of BatteryChargeKWh that came from developers' generators. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float DeveloperChargeKWh = 0.0f;

	/** Community shares: coins residents put in. The town pays a dividend on this once the building is finished. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 SharesRaised = 0;

	/** Community shares: in-game hours until all the money is raised and building starts. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 RaisingHoursLeft = 0;

	/** It had to go through a planning consultation. Until building starts, it can be withdrawn. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bConsulted = false;

	/** Waiting for the district's answer, or for the player's answer to a petition. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bInConsultation = false;

	/** In-game hours until Support is checked. 0 = a petition waits for the player. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 ConsultationHoursLeft = 0;

	/** Approved, but a protest holds up the start for this many in-game hours. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 ProtestHoursLeft = 0;

	/** Coins the player paid when placing it. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 PaidCost = 0;

	/** Support its owner brought the district on approval. Lost again if the project is withdrawn. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 OwnerSupport = 0;

	/** Real maximum output (kW). The Data Asset's, unless this one was built smaller. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float MaxOutputKW = 0.0f;

	/** Happiness lost inside its noise ring. The Data Asset's, unless this one was built quieter. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 NoisePenalty = 0;

	/** Placed, but nobody builds yet. */
	bool IsWaitingToStart() const { return bInConsultation || ProtestHoursLeft > 0 || RaisingHoursLeft > 0; }

	/** Its consultation gets a petition whatever the Support is. False again once that has happened. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bCertainPetition = false;

	/** Road with a power line that the company builds for free on approval. Nothing else can be built there until then. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	TArray<FIntPoint> CompanyRoad;

	/** Clean buildings: CO2 avoided so far by replacing coal power (tonnes). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float CO2SavedTonnes = 0.0f;

	// ----- Updated by the simulation -----
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 NetworkId = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bConnectedToPower = false;

	/** True for the current hour if this building is in a blackout. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bDark = false;

	/** True once this building has received power. If false and its network has no source, being dark is not a town blackout. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bEverPowered = false;

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int32 BlackoutHoursThisMonth = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float Happiness = 50.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	TArray<FWindwardHappinessFactor> HappinessFactors;

	/** Homes: coins owed for grid power so far this month, for the whole building. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float MonthBill = 0.0f;

	/** Homes: last month's energy bill of one household, in coins. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float LastBill = 0.0f;

	/** Homes: LastBill as a % of household income. Below 0 = this family has had no bill yet. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float LastBillPercent = -1.0f;

	/** Homes: last month's bill was too high a share of income. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	bool bEnergyPoor = false;

	/** 0-1. Buildings do nothing (no power, jobs, homes, smoke) until construction reaches 1. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float BuildProgress = 1.0f;

	/** In-game hours this building takes to build (the Data Asset's BuildMonths). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float BuildHours = 0.0f;

	bool IsBuilt() const { return BuildProgress >= 1.0f; }

	/** Game hour when construction finished (0 = it was never under construction). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	int64 FinishedAtHour = 0;

	/** Which way the building's front faces (degrees; 0 = +X). Chosen so the front faces a road. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	float FacingYaw = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Windward")
	TWeakObjectPtr<AActor> Visual;

	int32 DistanceToSource = MAX_int32;

	/** Homes: hours this month with power. */
	int32 PoweredHoursThisMonth = 0;
	/** Homes: energy wanted this month, and what the same households would have wanted at the start of the game (kWh). */
	float MonthEnergyKWh = 0.0f;
	float MonthStartEnergyKWh = 0.0f;

	bool Contains(const FIntPoint& Cell) const
	{
		return Cell.X >= Origin.X && Cell.Y >= Origin.Y && Cell.X < Origin.X + Size.X && Cell.Y < Origin.Y + Size.Y;
	}
};

/** Everything the HUD needs, refreshed every in-game hour. */
USTRUCT(BlueprintType)
struct FWindwardMetrics
{
	GENERATED_BODY()

	// Date
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Time") int32 Year = 2025;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Time") int32 Month = 1;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Time") int32 Hour = 8;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Time") int32 MonthsElapsed = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Time") EWindwardWind Wind = EWindwardWind::Medium;
	/** Today's wind direction: degrees the wind blows TOWARD on the grid (0 = +X, 90 = +Y). For the HUD wind arrow. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Time") float WindTowardDegrees = 180.0f;
	/** Direction smoke drifts this month (last month's average wind), in the same degrees. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Time") float SmokeDriftDegrees = 180.0f;
	/** How hard smoke is pushed this month: 0 = calm (round cloud), 1 = medium, 2 = strong (long thin plume). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Time") float SmokePush = 1.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Time") bool bDaylight = true;

	// Goal 7: clean energy
	/** Share of power used this month that came from sun, wind or batteries (0-100). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 7") float CleanPowerPercent = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 7") int32 BlackoutMonthsInLastYear = 0;

	// Goal 9: jobs
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 9") float JobsPercent = 100.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 9") int32 Workers = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 9") int32 Employed = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 9") int32 JobsAvailable = 0;
	/** JobsAvailable, split by sector. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 9") FWindwardJobs Jobs;

	// Goal 11: liveable town
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 11") float Happiness = 50.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 11") int32 Population = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 11") EWindwardMarketState Market = EWindwardMarketState::PartlyOpen;

	// Goal 13: climate (carbon budget)
	/** Total CO2 released since the start of 2025 (coal + embodied). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 13") float CO2UsedTonnes = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 13") float CarbonBudgetTonnes = 0.0f;
	/** Current rate, as tonnes a year, so players can see the trend. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Goal 13") float CO2RateTonnesPerYear = 0.0f;

	// Money
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") int32 Money = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") int32 LastMonthNet = 0;
	/** Share of households whose energy bill last month was over EnergyPoorAbovePercent of income (0-100). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") float EnergyPoorPercent = 0.0f;
	/** Average energy bill last month, as a % of household income. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") float AverageBillPercent = 0.0f;

	// Power right now (this hour)
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Power") float DemandKW = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Power") float SunAndWindKW = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Power") float FromBatteriesKW = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Power") float FromCoalKW = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Power") float ShortfallKW = 0.0f;
	/** Streetlights switched off because there is not enough power. Not a blackout, so not part of ShortfallKW. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Power") float StreetlightsOffKW = 0.0f;
	/** Spare clean power nothing could use or store this hour. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Power") float WastedKW = 0.0f;
	/** 0-1, or -1 when no batteries are built. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Power") float BatteryFill = -1.0f;
};

/** Figures for one finished month, taken when its money was counted (before families move in or out). */
USTRUCT(BlueprintType)
struct FWindwardMonthReport
{
	GENERATED_BODY()

	/** 1 = the first month of the game. 0 = no month has finished yet. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 Month = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") EWindwardWind Wind = EWindwardWind::Medium;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 Money = 0;
	/** Income minus costs. Money also changes by what the player spends. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 Net = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float CleanPercent = 0.0f;
	/** All CO2 since the start of the game (coal + embodied). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float CO2TotalTonnes = 0.0f;
	/** Power the town wanted, including any it did not get in a blackout. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float DemandMWh = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float CoalMWh = 0.0f;
	/** Clean power used (sun, wind and batteries), not counting wasted power. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float CleanMWh = 0.0f;
	/** Power the town sold. Leaves out what homes use from their own rooftop solar and what developers sell. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float SoldMWh = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float Happiness = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 Workers = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 Employed = 0;
	/** Jobs on offer when Employed was counted. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") FWindwardJobs Jobs;
	/** Coal workers already retrained when Employed was counted. This month's course counts from the next month. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 Retrained = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 People = 0;
	/** Simulated hours with a blackout somewhere in town (a month has 24, the first one 16). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 BlackoutHours = 0;
	/** Simulated hours in this month. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 Hours = 0;
	/** Green loan still owed after this month's payment. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float LoanOwed = 0.0f;
	/** Same as in the metrics, for this month's bills. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float EnergyPoorPercent = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float AverageBillPercent = 0.0f;
	/** Averages over the districts, weighted by people. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float Support = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float Awareness = 0.0f;
	/** Support against the month before (for month 1: against the start). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float SupportChange = 0.0f;
	/** Approval if the election were held at this month end, and the opposition's strength. After families moved, as in the election. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float Approval = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float Opposition = 0.0f;
	/** Green Tide's strength at the same moment. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float GreenTide = 0.0f;
};

/** What a story event does while it lasts. */
UENUM(BlueprintType)
enum class EWindwardEventType : uint8
{
	/** Nothing: only its card or message. */
	Message,
	/** Coal plants make at most Amount kW, and buildings in District go dark first. */
	BoilerFailure,
	/** The wind is Calm. */
	CalmSpell,
	/** Riverside has no power, repairs cost Cost and every flooded district gets Support. Nothing happens if the defences are finished. */
	Flood,
	/** Evening demand is Amount higher (0.2 = 20%). Homes near a park get only part of that. */
	Heatwave,
	/** Coal fuel costs Amount more (0.25 = 25%). */
	FuelShock,
	/** The card for a project whose consultation failed. It has no month: the consultation opens it. */
	Petition,
	/** A company offers a free Building that it will own. It claims ClaimKW, but the building makes RealKW. */
	Offer,
	/** Every district gets Support. Only if the offer with Id Offer was accepted without checking its claim. */
	Scandal
};

/** What an event's button does besides starting the event. */
UENUM(BlueprintType)
enum class EWindwardButtonAction : uint8
{
	None,
	/** Petition: hold a public meeting (costs MeetingCost, not Cost), then check Support again. */
	HoldMeeting,
	/** Petition: approve a smaller and quieter project. */
	SmallerDesign,
	/** Petition: approve it as it is, at the cost of Support and maybe a protest. */
	PushThrough,
	/** Offer: the company builds it. */
	AcceptOffer,
	/** Offer: show the real figure and raise Awareness. The card stays open. */
	CheckClaim
};

/** An event that is changing the town now. */
USTRUCT(BlueprintType)
struct FWindwardActiveEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Windward") EWindwardEventType Type = EWindwardEventType::Message;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") FText Title;
	/** It stops when this month ends (1 = the first month of the game). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 LastMonth = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") float Amount = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 District = -1;
};

/** One part of a goal's score. */
USTRUCT(BlueprintType)
struct FWindwardScorePart
{
	GENERATED_BODY()

	/** Fixed name for code, logs and tests, e.g. "CleanPower". */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") FName Key;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") FText Label;
	/** The figure behind the score, for the player. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") FString Detail;
	/** 0-100. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") float Score = 0.0f;
	/** Share of the goal's score (0-100). All parts of a goal together are 100. 0 = left out this month. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") float Weight = 0.0f;
};

/** Score of one Sustainable Development Goal. */
USTRUCT(BlueprintType)
struct FWindwardGoalScore
{
	GENERATED_BODY()

	/** 7, 9, 11 or 13. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") int32 Goal = 0;
	/** 0-100. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") float Score = 0.0f;
	/** Share of the Quotient (0-100). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") float Weight = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") TArray<FWindwardScorePart> Parts;
};

/** All goal scores at one month end. */
USTRUCT(BlueprintType)
struct FWindwardScores
{
	GENERATED_BODY()

	/** 1 = the first month of the game. 0 = no month has finished yet. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") int32 Month = 0;
	/** SDG 7, 9, 11 and 13. Empty until a month has finished. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") TArray<FWindwardGoalScore> Goals;
	/** Story events that ran in this month. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") TArray<FWindwardActiveEvent> Events;
	/** The four goals together (0-100), rounded to one decimal so what the player reads is what the medals use. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") float Quotient = 0.0f;

	/** 0-100, or -1 if no month has finished yet. */
	float GetGoal(int32 Goal) const
	{
		const FWindwardGoalScore* Found = Goals.FindByPredicate([Goal](const FWindwardGoalScore& G) { return G.Goal == Goal; });
		return Found ? Found->Score : -1.0f;
	}
};

/** One kind of income or cost in a month. */
USTRUCT(BlueprintType)
struct FWindwardLedgerLine
{
	GENERATED_BODY()

	/** Fixed name for code and CSV files, e.g. "Tax". */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") FName Key;
	/** Name shown to the player. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") FText Label;
	/** Whole coins. Above 0 = income, below 0 = cost. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") int32 Amount = 0;
	/** True for something the player did (building, repairs, refunds), false for monthly income and costs. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") bool bOneOff = false;
};

/** Every money change in one month. All lines together = the change in money that month. */
USTRUCT(BlueprintType)
struct FWindwardLedger
{
	GENERATED_BODY()

	/** 1 = the first month of the game. 0 = no month has finished yet. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") int32 Month = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") TArray<FWindwardLedgerLine> Lines;
	/** Monthly income minus monthly costs, without one-off lines (same as LastMonthNet). 0 until the month ends. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Money") int32 Net = 0;
};

/** A building the level designer places in the starting town. */
USTRUCT(BlueprintType)
struct FWindwardStartingBuilding
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	TObjectPtr<UWindwardBuildingData> Data = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	FIntPoint Origin = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	bool bRotated = false;

	/** Homes only: untick for a run-down, empty house. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	bool bLivedIn = true;
};

/** A part of town with its own opinion: a block of cells. */
USTRUCT(BlueprintType)
struct FWindwardDistrictArea
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	FText Name;

	/** Lowest cell in the district. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	FIntPoint MinCell = FIntPoint::ZeroValue;

	/** Highest cell in the district (included). May be past the edge of the map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	FIntPoint MaxCell = FIntPoint::ZeroValue;

	/** Support at the start of the game. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward", meta = (ClampMin = "0", ClampMax = "100"))
	float StartSupport = 50.0f;

	/** Ground colour in the District view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	FLinearColor Color = FLinearColor(0.3f, 0.3f, 0.3f);

	bool Contains(const FIntPoint& Cell) const
	{
		return Cell.X >= MinCell.X && Cell.Y >= MinCell.Y && Cell.X <= MaxCell.X && Cell.Y <= MaxCell.Y;
	}
};

/** Something that changed a district's Support at once. */
USTRUCT(BlueprintType)
struct FWindwardSupportReason
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") FText Reason;
	/** What it really changed, so less than asked for near 0 and 100. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") float Change = 0.0f;
	/** 1 = the first month of the game. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") int32 Month = 0;
};

/** Live state of one district. Same order as AWindwardSimulation::Districts. */
USTRUCT(BlueprintType)
struct FWindwardDistrict
{
	GENERATED_BODY()

	/** How much people here support the town's plans (0-100). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") float Support = 0.0f;
	/** How much people here know about clean energy (0-100). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") float Awareness = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") int32 People = 0;
	/** Lived-in homes. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") int32 Homes = 0;
	/** Newest first, at most DistrictReasonsKept. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") TArray<FWindwardSupportReason> Reasons;
	/** Month of the last public meeting and information campaign (1 = the first month). 0 = none yet. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") int32 LastMeetingMonth = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") int32 LastCampaignMonth = 0;
	/** What the last public meeting complained about most. Empty before the first one. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") FText MainConcern;
	/** The real main concern at the last month end. Named after a lost election. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Districts") FText MonthConcern;
};

/** How an election promise is checked. */
UENUM(BlueprintType)
enum class EWindwardPromiseRule : uint8
{
	/** Broken by the first month with a blackout. */
	NoBlackouts,
	/** The average energy bill of the last 12 months is Target % of income or less. A climate emergency or too many blackout months break it. */
	LowBills,
	/** Broken if the coal plant offers fewer than Target jobs before BeforeMonth. */
	KeepCoalJobs,
	/** At least Target % clean power over the last 12 months. */
	CleanPower,
	/** The player closes the coal plant. A forced closure breaks it, also the one in a climate emergency. */
	CloseCoal,
	/** Broken when building starts on any wind, solar or battery building in District. */
	ProtectDistrict,
	/** The flood defences are finished before the flood. */
	FloodProof
};

UENUM(BlueprintType)
enum class EWindwardPromiseState : uint8
{
	Open,
	Kept,
	Broken
};

/** One row of the promise table. */
USTRUCT(BlueprintType)
struct FWindwardPromiseInfo
{
	GENERATED_BODY()

	/** Fixed name for code and test plans. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") FName Id;
	/** Shown to the player. {0} is replaced by Target, and in Detail {1} by MaxBlackoutMonths. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") FText Detail;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") EWindwardPromiseRule Rule = EWindwardPromiseRule::NoBlackouts;
	/** Percent or jobs, see Rule. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") float Target = 0.0f;
	/** KeepCoalJobs: kept once this month starts (1 = the first month of the game). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") int32 BeforeMonth = 0;
	/** LowBills: broken by more months with a blackout than this in the last 12. Shown as {1} in Detail. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") int32 MaxBlackoutMonths = 0;
	/** ProtectDistrict: index in Districts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") int32 District = 0;
	/** Ids of promises that can't be picked together with this one. Naming it on one side is enough. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") TArray<FName> NotWith;
};

/** A promise the player made. */
USTRUCT(BlueprintType)
struct FWindwardPromise
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") EWindwardPromiseState State = EWindwardPromiseState::Open;
};

/** How one district votes. */
USTRUCT(BlueprintType)
struct FWindwardDistrictVote
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") FText Name;
	/** Support plus promise points minus opposition and Green Tide (0-100). */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") float Vote = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") int32 People = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") FText Concern;
};

/** A month in which the Quotient moved a lot. */
USTRUCT(BlueprintType)
struct FWindwardQuotientMove
{
	GENERATED_BODY()

	/** 1 = the first month of the game. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") int32 Month = 0;
	/** Against the month before. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") float Change = 0.0f;
	/** The score part that did most of it, and the event behind it if there was one. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Scores") FText Cause;
};

/** What the transition did to one district. */
USTRUCT(BlueprintType)
struct FWindwardDistrictOutcome
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") float StartSupport = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") float EndSupport = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") int32 StartPeople = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") int32 EndPeople = 0;
	/** Main concern at the last month end. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") FText Concern;
};

/** How the game ended, for the end screen. */
USTRUCT(BlueprintType)
struct FWindwardGameResult
{
	GENERATED_BODY()

	/** False while the game runs, and if the town went bankrupt before the election. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") bool bElectionHeld = false;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") bool bReelected = false;
	/** Re-elected without a climate emergency. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") bool bWon = false;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") FText Reason;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") float Approval = 0.0f;
	/** Same order as the districts. Empty if there was no election. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") TArray<FWindwardDistrictVote> Votes;
	/** Clean share (0-100) of the power used in the last 12 months. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") float FinalYearCleanPercent = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") EWindwardMedal Medal = EWindwardMedal::None;
	/** The months where the Quotient moved most, in order of time. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") TArray<FWindwardQuotientMove> Moves;
	/** All CO2 of the game (coal + embodied), and what the same power would have cost if coal had made all of it. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") float CO2UsedTonnes = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") float CO2IfAllCoalTonnes = 0.0f;
	/** Same order as the districts. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") TArray<FWindwardDistrictOutcome> Outcomes;
};

/** One thing that can make a pressure group (the opposition or Green Tide) stronger. */
USTRUCT(BlueprintType)
struct FWindwardOppositionCause
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") FText Name;
	/** True if it makes the group grow now. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward|Politics") bool bActive = false;
};

/** One choice on an event's card. */
USTRUCT(BlueprintType)
struct FWindwardEventButton
{
	GENERATED_BODY()

	/** {0} is replaced by the cost. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") FText Label;
	/** Coins to pay. At least one button on a card must be free, or the player could get stuck. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward", meta = (ClampMin = "0")) int32 Cost = 0;
	/** How many months the event lasts after this choice, counting the first one. 0 = the event's own Months. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward", meta = (ClampMin = "0")) int32 Months = 0;
	/** Builds the flood defences. The cost is then DefenceCost, not Cost. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") bool bBuildsDefences = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") EWindwardButtonAction Action = EWindwardButtonAction::None;
};

/** One row of the event table. */
USTRUCT(BlueprintType)
struct FWindwardStoryEvent
{
	GENERATED_BODY()

	/** Fixed name for code and test plans. Also the money line's key if a button costs money. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") FName Id;
	/** Starts with this month (1 = the first month of the game, 2 = the earliest that works). 0 = never. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward", meta = (ClampMin = "0")) int32 Month = 0;
	/** Off = it never starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") bool bEnabled = true;
	/** The Events tab lists it as coming from this month on. 0 = never, so it is a surprise. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward", meta = (ClampMin = "0")) int32 ShownFromMonth = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") EWindwardEventType Type = EWindwardEventType::Message;
	/** How many months it lasts, counting the first one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward", meta = (ClampMin = "1")) int32 Months = 1;
	/** See Type. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") float Amount = 0.0f;
	/** Index in Districts, see Type. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") int32 District = -1;
	/** Coins, see Type. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") int32 Cost = 0;
	/** AddSupport() amount, see Type. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") int32 Support = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") FText Text;
	/** With buttons (up to 3) a card holds the clock until the player picks one. Without, it is a message. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") TArray<FWindwardEventButton> Buttons;
	/** Button (0 = the first) that test commands pick if they have no choice for this event. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward", meta = (ClampMin = "0")) int32 TestButton = 0;

	/** Offer: what the company builds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Offer") TSoftObjectPtr<UWindwardBuildingData> Building;
	/** Offer: maximum output the company claims, {0} in Text and CheckedText... */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Offer", meta = (ClampMin = "0")) float ClaimKW = 0.0f;
	/** ...and what it really is, {1} in CheckedText. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Offer", meta = (ClampMin = "0")) float RealKW = 0.0f;
	/** Offer: added to Text once the claim is checked. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Offer") FText CheckedText;
	/** Offer: no part of the site may be in this district (index in Districts). -1 = anywhere. If District is set, all of the site is in that one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Offer") int32 AvoidDistrict = -1;
	/** Offer: it goes to consultation and always gets a petition. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Offer") bool bCertainPetition = false;
	/** Offer: the company builds a road with a power line north from RoadFrom, up to its site in District. Otherwise the site is beside a powered road. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Offer") bool bBuildsRoad = false;
	/** Offer: the road cell its own road starts from. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Offer") FIntPoint RoadFrom = FIntPoint::ZeroValue;
	/** Scandal: Id of the offer it is about. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Offer") FName Offer;
};

/** A card that waits for the player. */
USTRUCT()
struct FWindwardCard
{
	GENERATED_BODY()

	/** Row in StoryEvents. */
	UPROPERTY() int32 Event = INDEX_NONE;
	/** Petition: the building it is about. */
	UPROPERTY() int32 BuildingId = INDEX_NONE;
	/** Offer: the player has seen the real figure. */
	UPROPERTY() bool bChecked = false;
};

/** What makes a Field Note appear, the first time it happens in a game. */
UENUM(BlueprintType)
enum class EWindwardNoteTrigger : uint8
{
	/** The town is short of power and buildings go dark. Not through the boiler failure or the flood. */
	Blackout,
	/** The sun sets and there is a finished solar building or a home with rooftop solar. */
	SolarSunset,
	/** A network with users makes more clean power than it can use or store. */
	WastedPower,
	/** A battery is full. */
	BatteryFull,
	/** The player changes the power price. */
	PriceChange,
	/** More than Amount percent of homes are energy poor at a month end. */
	EnergyPoor,
	/** A building with community shares is placed. */
	CommunityShares,
	/** The closing of the coal plant is announced. */
	CoalAnnounced,
	/** Amount percent of the carbon budget is used. */
	CarbonBudget,
	/** The Events tab lists a flood as coming. */
	FloodForecast,
	/** A project goes into consultation. */
	Consultation,
	/** An investor makes an offer. */
	InvestorOffer
};

/** One row of the Field Note table. */
USTRUCT(BlueprintType)
struct FWindwardFieldNote
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") EWindwardNoteTrigger Trigger = EWindwardNoteTrigger::Blackout;
	/** Percent. Only for EnergyPoor and CarbonBudget. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward", meta = (ClampMin = "0", ClampMax = "100")) float Amount = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward") FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward", meta = (MultiLine = "true")) FText Text;
};

/** A Field Note the player got in this game. */
USTRUCT(BlueprintType)
struct FWindwardNoteEntry
{
	GENERATED_BODY()

	/** Row in FieldNotes. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 Row = 0;
	/** Month of the game, counted from 1. */
	UPROPERTY(BlueprintReadOnly, Category = "Windward") int32 Month = 0;
};

/** A straight road the level designer places in the starting town. */
USTRUCT(BlueprintType)
struct FWindwardRoadSegment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	FIntPoint Start = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	FIntPoint End = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward")
	bool bWithPowerLine = true;
};

UENUM(BlueprintType)
enum class EWindwardTerrain : uint8
{
	Land,
	Water,
	Hill
};

/**
 * A sparse per-cell layer: only cells that differ from the default are stored.
 * Empty land costs no memory and no time, so the grid can grow without limit (infinite, noise-generated maps).
 */
template <typename T>
struct TWindwardLayer
{
	T Default = T();
	TMap<FIntPoint, T> Cells;

	T Get(const FIntPoint& C) const
	{
		const T* V = Cells.Find(C);
		return V ? *V : Default;
	}
	void Set(const FIntPoint& C, const T& V)
	{
		if (V == Default) { Cells.Remove(C); } else { Cells.Add(C, V); }
	}
	void Reset(const T& InDefault)
	{
		Default = InDefault;
		Cells.Reset();
	}
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FWindwardMetricsEvent, const FWindwardMetrics&, Metrics);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FWindwardMessageEvent, const FText&, Speaker, const FText&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FWindwardGameEndEvent, bool, bWon, const FText&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FWindwardGameResetEvent);

/**
 * The Windward town simulation: time, power, pollution, happiness, jobs, money, zones and the four goals.
 * Place ONE in the level next to the GridManager. Rules follow "Windward - Core Design" (Phase 1 + 2a).
 * All tuning numbers are editable on the actor under "Windward|Tuning".
 */
UCLASS(Blueprintable)
class BUILDER_API AWindwardSimulation : public AActor
{
	GENERATED_BODY()

public:
	AWindwardSimulation();

	// ================= Level setup (level design) =================
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Starting Town")
	TArray<FWindwardRoadSegment> StartingRoads;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Starting Town")
	TArray<FWindwardStartingBuilding> StartingBuildings;

	/** Parts of town with their own Support and Awareness. A cell belongs to the first one in the list that contains it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Districts")
	TArray<FWindwardDistrictArea> Districts;

	/** The part of town by the river that can flood. It lies across several districts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Riverside")
	FText RiversideName;

	/** Lowest cell of Riverside. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Riverside")
	FIntPoint RiversideMinCell = FIntPoint(8, 17);

	/** Highest cell of Riverside (included). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Riverside")
	FIntPoint RiversideMaxCell = FIntPoint(24, 22);

	/** Outline in the District view. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Riverside")
	FLinearColor RiversideColor = FLinearColor(0.05f, 0.75f, 0.95f);

	/** Promises the player can make at the start of a game. Add a row to add a promise. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Politics")
	TArray<FWindwardPromiseInfo> PromiseTable;

	/** Things that happen in a set month. Add a row to add an event. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Story Events")
	TArray<FWindwardStoryEvent> StoryEvents;

	/** Off = none of the story events start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Story Events")
	bool bStoryEvents = true;

	/** Short lessons, each shown once a game when its trigger first happens. Add a row to add a note. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Field Notes")
	TArray<FWindwardFieldNote> FieldNotes;

	/** For testing: also give notes while a test command moves the clock. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Field Notes")
	bool bNotesInTestCommands = false;

	/** One line under the top bar for each of the first months of a game, starting with month 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Field Notes", meta = (MultiLine = "true"))
	TArray<FText> MonthHints;

	/** True while a test command plays the game. No Field Notes then, unless bNotesInTestCommands is on. */
	bool bTestCommandRuns = false;

	// ================= World size and terrain =================
	/**
	 * Ignore the GridManager's bounds so the town can grow in every direction forever.
	 * The simulation only stores and processes cells that hold something, so its cost grows with the town, not the map.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|World")
	bool bUnboundedWorld = false;

	/** Generate land, water and hills from noise (Minecraft-style), so any cell's terrain is known without storing it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|World")
	bool bUseNoiseTerrain = false;

	/** Size of terrain features in cells (bigger = larger lakes and hills). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|World", meta = (ClampMin = "4"))
	float NoiseFeatureSize = 40.0f;

	/** Noise below this is water (-1 to 1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|World")
	float WaterBelow = -0.25f;

	/** Noise above this is hills, too steep to build on (-1 to 1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|World")
	float HillsAbove = 0.45f;

	/** Cells around the origin kept as flat land so the starting town always fits. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|World")
	int32 GuaranteedLandRadius = 24;

	/** What grows in zones. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Zone Growth")
	TObjectPtr<UWindwardBuildingData> GrowHouse;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Zone Growth")
	TObjectPtr<UWindwardBuildingData> GrowFlatBlock;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Zone Growth")
	TObjectPtr<UWindwardBuildingData> GrowWorkshop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Windward|Zone Growth")
	TObjectPtr<UWindwardBuildingData> GrowFactory;

	// ================= Tuning =================
	/** Real seconds per in-game hour at 1x (Turtle) speed (0.625 = a 15-second day). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Time", meta = (ClampMin = "0.01"))
	float SecondsPerGameHour = 0.625f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Time", meta = (ClampMin = "1"))
	int32 DaysPerMonth = 1;

	/** Hours in the calendar month that the simulated days stand for. Energy and coal CO2 are scaled up to this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Time", meta = (ClampMin = "1"))
	float HoursPerCalendarMonth = 720.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Time")
	int32 StartYear = 2025;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Time")
	int32 EndYear = 2028;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Time")
	int32 StartHour = 8;

	/** At this speed or faster the sun holds its midday look, so day and night do not flash. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Time", meta = (ClampMin = "0"))
	float HoldSunAtSpeed = 4.0f;

	/** Hour of the day the sun is held at while fast-forwarding. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Time", meta = (ClampMin = "0", ClampMax = "24"))
	float HeldSunHour = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy")
	int32 SunriseHour = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy")
	int32 SunsetHour = 18;

	/** Share of max output solar makes in daylight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy")
	float SolarDaylightFactor = 0.35f;

	/** Share of max output wind makes on Calm, Medium and Strong days. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy")
	FVector WindFactors = FVector(0.1f, 0.3f, 0.6f);

	/** Chance of a calm day. Doc says 0.3; the browser playtest found 0.2 fairer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy", meta = (ClampMin = "0", ClampMax = "1"))
	float CalmDayChance = 0.2f;

	/** Chance of a strong-wind day. The rest are medium. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy", meta = (ClampMin = "0", ClampMax = "1"))
	float StrongDayChance = 0.4f;

	/**
	 * Direction the wind usually blows TOWARD, in degrees on the grid: 0 = toward +X, 90 = toward +Y, 180 = toward -X.
	 * Default 180: wind from the east, so the starting coal plant's smoke drifts over the town.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Wind and Pollution")
	float PrevailingWindTowardDegrees = 180.0f;

	/** Each day's direction varies up to this many degrees either side of the prevailing wind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Wind and Pollution", meta = (ClampMin = "0", ClampMax = "180"))
	float DailyWindWobbleDegrees = 45.0f;

	/** How far smoke reaches downwind, as a multiple of the source's pollution radius (on a medium-wind month). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Wind and Pollution", meta = (ClampMin = "1"))
	float DownwindStretch = 2.0f;

	/** How far smoke reaches upwind, as a multiple of the radius (on a medium-wind month). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Wind and Pollution", meta = (ClampMin = "0.1", ClampMax = "1"))
	float UpwindShrink = 0.5f;

	/** Extra pollution strength in a fully calm month, when smoke sits round the source (0.25 = 25% heavier). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Wind and Pollution", meta = (ClampMin = "0"))
	float CalmPollutionBoost = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy")
	float RooftopSolarKW = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy")
	float InsulatedPowerMultiplier = 0.7f;

	/** Lights are on from this hour... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Lighting", meta = (ClampMin = "0", ClampMax = "24"))
	int32 EveningStartHour = 18;

	/** ...until this hour (24 = midnight). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Lighting", meta = (ClampMin = "0", ClampMax = "24"))
	int32 EveningEndHour = 24;

	/** Evening lighting of one household. Insulation does not reduce it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Lighting", meta = (ClampMin = "0"))
	float HomeLightingKW = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Lighting", meta = (ClampMin = "0"))
	float StreetlightKW = 0.1f;

	/** One streetlight for this many road cells. Only roads on a power network have them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Lighting", meta = (ClampMin = "1"))
	int32 RoadCellsPerStreetlight = 2;

	/** Phase 1 shortcut: roads carry power, so a separate power line is optional. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy")
	bool bRoadsCarryPower = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money")
	int32 StartingMoney = 2000;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money")
	int32 TaxPerEmployedWorker = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money")
	int32 MarketIncomePerHomeInRing = 0;

	/** Coins per MWh sold at each power price. The player picks one with SetTariff(). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money", meta = (ClampMin = "0"))
	float CheapPricePerMWh = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money", meta = (ClampMin = "0"))
	float FairPricePerMWh = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money", meta = (ClampMin = "0"))
	float FullCostPricePerMWh = 3.5f;

	/** Coins one household earns a month. Its energy bill is compared with this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy Bills", meta = (ClampMin = "0.01"))
	float HouseholdIncome = 20.0f;

	/** A home is energy poor if its bill is over this % of income. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy Bills", meta = (ClampMin = "0"))
	float EnergyPoorAbovePercent = 10.0f;

	/** Happiness an energy poor home loses in the month after the bill. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy Bills", meta = (ClampMin = "0"))
	int32 HighBillPenalty = 5;

	/** A home building holds Residents / this households (a house 1, a flat block 3). Each has its own income, bill and lights. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Energy Bills", meta = (ClampMin = "1"))
	int32 ResidentsPerHousehold = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money")
	float CoalFuelCostPerMWh = 3.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money")
	float FuelPriceRisePerYear = 0.1f;

	/** Monthly upkeep = build cost / this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money", meta = (ClampMin = "1"))
	float UpkeepDivisor = 200.0f;

	/** The most the town can owe on the green loan at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Loan", meta = (ClampMin = "0"))
	int32 LoanMaxOwed = 4000;

	/** 0.05 = 5% a year, charged monthly on what is still owed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Loan", meta = (ClampMin = "0"))
	float LoanInterestPerYear = 0.05f;

	/** Equal monthly payments, starting the month after borrowing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Loan", meta = (ClampMin = "1"))
	int32 LoanPayments = 48;

	/** Coins the Borrow and Repay buttons in the Town Hall panel move at a time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Loan", meta = (ClampMin = "1"))
	int32 LoanButtonAmount = 1000;

	/** The Clean Islands Grant can be taken from this month on (1 = the first month). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Grant", meta = (ClampMin = "1"))
	int32 GrantOpensInMonth = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Grant", meta = (ClampMin = "0"))
	int32 GrantAmount = 3000;

	/** Coins to pay back if the promise is missed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Grant", meta = (ClampMin = "0"))
	int32 GrantClawback = 1500;

	/** Coins the town must have in hand to apply. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Grant", meta = (ClampMin = "0"))
	int32 GrantMinMoney = 600;

	/** Average Support needed to apply... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Grant", meta = (ClampMin = "0", ClampMax = "100"))
	float GrantMinSupport = 45.0f;

	/** ...and average Awareness. Both are weighted by people. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Grant", meta = (ClampMin = "0", ClampMax = "100"))
	float GrantMinAwareness = 35.0f;

	/** Clean power promise: this average share (%)... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Grant", meta = (ClampMin = "0", ClampMax = "100"))
	float GrantCleanTarget = 50.0f;

	/** ...over this many full months. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Grant", meta = (ClampMin = "1", ClampMax = "12"))
	int32 GrantCleanMonths = 3;

	/** Months to keep the promise. The last month of the game is the latest deadline. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Grant", meta = (ClampMin = "1"))
	int32 GrantDeadlineMonths = 24;

	/** Data Assets the player can also build with community shares or a private developer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Ownership")
	TArray<FName> OwnerChoiceBuildings = { FName(TEXT("DA_CommunityWind")), FName(TEXT("DA_CommunitySolar")) };

	/** Community shares need Support above this in the district they are built in. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Ownership", meta = (ClampMin = "0", ClampMax = "100"))
	float SharesMinSupport = 50.0f;

	/** Part of the cost the town pays at once with community shares. Residents raise the rest. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Ownership", meta = (ClampMin = "0", ClampMax = "1"))
	float SharesTownPart = 0.6f;

	/** Months residents need to raise their part. Building starts after that. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Ownership", meta = (ClampMin = "0"))
	int32 SharesRaiseMonths = 3;

	/** 0.06 = the town pays residents 6% a year on what they raised, monthly, once the building works. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Ownership", meta = (ClampMin = "0"))
	float SharesDividendPerYear = 0.06f;

	/** AddSupport() amount when the player picks community shares. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Ownership")
	int32 SharesSupport = 15;

	/** AddSupport() amount when the player picks a private developer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Ownership")
	int32 DeveloperSupport = 5;

	/** Off = projects the player places start at once, without a consultation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Planning")
	bool bConsultations = true;

	/** Data Assets that need a consultation when the player places them, whoever owns them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Planning")
	TArray<FName> ConsultedBuildings = { FName(TEXT("DA_CommunityWind")) };

	/** Months until Support is checked, and checked again after a public meeting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Planning", meta = (ClampMin = "1"))
	int32 ConsultationMonths = 1;

	/** Support in the district needed for approval. Below this there is a petition. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Planning", meta = (ClampMin = "0", ClampMax = "100"))
	float ConsultationMinSupport = 50.0f;

	/** Smaller design: output lost (0.15 = 15%)... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Planning", meta = (ClampMin = "0", ClampMax = "1"))
	float SmallerDesignOutputCut = 0.15f;

	/** ...and noise lost. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Planning", meta = (ClampMin = "0", ClampMax = "1"))
	float SmallerDesignNoiseCut = 0.5f;

	/** AddSupport() amount when the player pushes a project through. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Planning")
	int32 PushThroughSupport = -10;

	/** Chance of a protest after that... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Planning", meta = (ClampMin = "0", ClampMax = "1"))
	float ProtestChance = 0.3f;

	/** ...and the months it delays the start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Planning", meta = (ClampMin = "0"))
	int32 ProtestMonths = 2;

	/** Awareness every district gains when the player checks an investor's claim. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Events")
	float ClaimCheckAwareness = 5.0f;

	/** AddSupport() amount around the plant when its closure is announced. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal")
	int32 CoalAnnounceSupport = -10;

	/** Months after the announcement before the plant can go to backup only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0"))
	int32 CoalBackupMonths = 6;

	/** Jobs left at the plant on backup only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0"))
	int32 CoalBackupJobs = 40;

	/** Smoke on backup only, as a share of the normal amount. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0", ClampMax = "1"))
	float CoalBackupPollution = 0.5f;

	/** Coins to close the plant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0"))
	int32 CoalCloseCost = 1000;

	/** Closing with fewer months of notice than this brings protests... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0"))
	int32 CoalNoticeMonths = 12;

	/** ...and this AddTownSupport() amount. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal")
	int32 CoalEarlyCloseSupport = -15;

	/** Coins to turn the closed plant into a battery. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0"))
	int32 RepurposeCost = 1500;

	/** Months the conversion takes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0"))
	int32 RepurposeMonths = 2;

	/** Battery on the old coal site. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0"))
	float RepurposeBatteryKWh = 2000.0f;

	/** Most power that battery takes or gives. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0"))
	float RepurposeBatteryKW = 500.0f;

	/** Share of the power put in that is stored. Same as the community battery. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0.01", ClampMax = "1"))
	float RepurposeBatteryEfficiency = 0.9f;

	/** Tonnes of CO2 to build that battery. Its upkeep is RepurposeCost / UpkeepDivisor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0"))
	float RepurposeCO2Tonnes = 40.0f;

	/** Clean operations jobs at the old coal site once the battery works. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Coal", meta = (ClampMin = "0"))
	int32 RepurposeJobs = 40;

	/** Awareness in every district at the start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts", meta = (ClampMin = "0", ClampMax = "100"))
	float StartAwareness = 20.0f;

	/** Each month Support moves this part of the way to its target (0.1 = 10%). The target starts at the homes' average Happiness. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts", meta = (ClampMin = "0", ClampMax = "1"))
	float SupportMovePart = 0.1f;

	/** Target: lost if more than this % of the district's homes are energy poor... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts", meta = (ClampMin = "0", ClampMax = "100"))
	float SupportEnergyPoorAbovePercent = 20.0f;

	/** ...by this much. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts", meta = (ClampMin = "0"))
	float SupportEnergyPoorPenalty = 10.0f;

	/** Target: lost for each 1% of town unemployment... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts", meta = (ClampMin = "0"))
	float SupportPerUnemployedPercent = 0.25f;

	/** ...above this %. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts", meta = (ClampMin = "0", ClampMax = "100"))
	float SupportUnemploymentAbovePercent = 15.0f;

	/** Target: gained while a finished community wind or solar plant stands in the district. More plants do not add more. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts")
	float SupportCommunityGenerator = 15.0f;

	/** The same for a developer's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts")
	float SupportDeveloperGenerator = 5.0f;

	/** Support changes each district remembers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts", meta = (ClampMin = "0"))
	int32 DistrictReasonsKept = 5;

	/** Coins for a public meeting in one district. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts", meta = (ClampMin = "0"))
	int32 MeetingCost = 100;

	/** AddSupport() amount of a public meeting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts")
	int32 MeetingSupport = 8;

	/** Coins for an information campaign in one district. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts", meta = (ClampMin = "0"))
	int32 CampaignCost = 150;

	/** Awareness an information campaign adds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts")
	float CampaignAwareness = 15.0f;

	/** A district can have one meeting and one campaign in this many months. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Districts", meta = (ClampMin = "1"))
	int32 DistrictActionMonths = 6;

	// Election and opposition
	/** Average vote needed to be re-elected. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0", ClampMax = "100"))
	float ReelectedAtApproval = 50.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	int32 MaxPromises = 3;

	/** Added to every vote for each kept promise... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	float KeptPromisePoints = 5.0f;

	/** ...and taken off for each broken one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	float BrokenPromisePoints = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics")
	FText OppositionName;

	/** First month the opposition campaigns (1 = the first month of the game). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "1"))
	int32 OppositionFromMonth = 25;

	/** Strength the opposition gains each month for each cause. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	float OppositionGrowth = 0.25f;

	/** Strength it loses in a month without any cause. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	float OppositionDecline = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	float OppositionMax = 8.0f;

	/** Warn once when the opposition is stronger than this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	float OppositionWarnAbove = 4.0f;

	/** Cause: more than this share of homes is energy poor... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0", ClampMax = "100"))
	float OppositionEnergyPoorAbovePercent = 20.0f;

	/** ...or more than this share of workers has no job. (The third cause is a blackout month in the last 12.) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0", ClampMax = "100"))
	float OppositionUnemploymentAbovePercent = 15.0f;

	// Green Tide: a second group, against coal. It works like the opposition and also comes off every vote.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics")
	FText GreenTideName;

	/** First month Green Tide campaigns (1 = the first month of the game). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "1"))
	int32 GreenTideFromMonth = 25;

	/** Strength it gains each month for each cause. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	float GreenTideGrowth = 0.25f;

	/** Strength it loses in a month without any cause. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	float GreenTideDecline = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	float GreenTideMax = 8.0f;

	/** Warn once when Green Tide is stronger than this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	float GreenTideWarnAbove = 4.0f;

	/** Cause: the coal plant is Open, or still runs more than this many months after its closure was announced... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	int32 GreenTideCoalNoticeMonths = 24;

	/** ...or this investor offer (Id in StoryEvents) was accepted without checking its claim... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics")
	FName GreenTideOffer = TEXT("WrenhallowOffer");

	/** ...and this month has passed... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0"))
	int32 GreenTideOfferAfterMonth = 30;

	/** ...or average clean power over the last 12 months is below this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Politics", meta = (ClampMin = "0", ClampMax = "100"))
	float GreenTideCleanBelowPercent = 50.0f;

	/** Coins to build the flood defences. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Events", meta = (ClampMin = "0"))
	int32 DefenceCost = 1000;

	/** Months the defences take. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Events", meta = (ClampMin = "0"))
	int32 DefenceMonths = 2;

	/** In a heatwave, homes within this many cells of a park... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Events", meta = (ClampMin = "0"))
	int32 HeatParkRadius = 3;

	/** ...get this share of the extra evening demand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Events", meta = (ClampMin = "0", ClampMax = "1"))
	float HeatParkShare = 0.5f;

	/** Jobs on each building site. Community shares count from the start of building, not while money is raised. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Jobs", meta = (ClampMin = "0"))
	int32 ConstructionJobsPerProject = 10;

	/** Data Assets that need people to run them once finished, whoever owns them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Jobs")
	TArray<FName> CleanJobsBuildings = { FName(TEXT("DA_CommunityWind")), FName(TEXT("DA_CommunitySolar")) };

	/** Jobs for each MW of maximum output of those buildings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Jobs", meta = (ClampMin = "0"))
	float CleanJobsPerMW = 8.0f;

	/** Jobs at each town service (school, clinic, town hall). The market's jobs are in its Data Asset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Jobs", meta = (ClampMin = "0"))
	int32 TownServiceJobs = 5;

	/** Coins to open the retraining centre. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Jobs", meta = (ClampMin = "0"))
	int32 RetrainingOpenCost = 800;

	/** Coins a month while the retraining centre is open. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Jobs", meta = (ClampMin = "0"))
	int32 RetrainingMonthlyCost = 20;

	/** Coal workers retrained each month. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Jobs", meta = (ClampMin = "1"))
	int32 RetrainedPerMonth = 8;

	/** The centre closes by itself once this many are retrained. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Jobs", meta = (ClampMin = "0"))
	int32 RetrainedMax = 80;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money")
	int32 RoadCostPerCell = 5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money")
	int32 PowerLineCostPerCell = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money")
	int32 RepairCost = 100;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money")
	int32 InsulateCost = 100;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money")
	int32 RooftopSolarCost = 220;

	/** Finished months the money ledger keeps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Money", meta = (ClampMin = "1"))
	int32 LedgerMonthsKept = 48;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness")
	int32 BaseHappiness = 50;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness")
	int32 InsulatedBonus = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness")
	int32 BlackoutPenalty = 15;

	/** Happiness lost per point of pollution on the home's cell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness")
	float PollutionHappinessFactor = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness")
	float MaxPollutionCleaningPerCell = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness")
	float MarketPartlyOpenAt = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness")
	float MarketBusyAt = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Zones", meta = (ClampMin = "1"))
	int32 ZoneDepth = 3;

	/** New buildings a month = this x Happiness / 50. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Zones")
	float GrowthPerMonthAtHappiness50 = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Zones")
	float FlatBlocksFromHappiness = 60.0f;

	/**
	 * Industry grows while Jobs is below this %; homes grow while it is at or above it.
	 * Once the coal closure is announced, industry also grows while the jobs outside the plant are below this % of the workers.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Zones")
	float IndustryGrowsBelowJobsPercent = 90.0f;

	/** The town's clean power target: the mark on the clean power card and the goal on the end screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals")
	float CleanPowerTarget = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals")
	float JobsTarget = 85.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals")
	float HappinessTarget = 60.0f;

	/** Budget = 2025 yearly CO2 x number of years x this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals")
	float CarbonBudgetFraction = 0.75f;

	/** Set above zero to use a fixed budget instead of the formula. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals")
	float CarbonBudgetOverrideTonnes = 0.0f;

	/** Warn once when this share of the carbon budget is used. At 100% the climate emergency closes the coal plant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals", meta = (ClampMin = "0", ClampMax = "1"))
	float CarbonWarningAtBudgetShare = 0.8f;

	/** The clean-power milestones use the average of this many full months, and wait until that many have passed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals", meta = (ClampMin = "1"))
	int32 CleanMilestoneMonths = 3;

	/** An average in a goal score covers this many months, or as many as exist. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "1", ClampMax = "12"))
	int32 ScoreMonths = 12;

	/** Weights of the four goals in the Quotient. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float Goal7Weight = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float Goal9Weight = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float Goal11Weight = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float Goal13Weight = 25.0f;

	/** SDG 7: average clean power. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreCleanPowerWeight = 40.0f;

	/** SDG 7: average share of hours without a blackout anywhere in town. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreNoBlackoutWeight = 30.0f;

	/** SDG 7: energy used per household against the start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreEnergyUseWeight = 15.0f;

	/** SDG 7: homes with a bill of EnergyPoorAbovePercent of income or less. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreFairBillsWeight = 15.0f;

	/** Energy use per household has to fall by this share for a score of 100. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0.01", ClampMax = "1"))
	float EnergyCutForFullScore = 0.3f;

	/** SDG 9: employed against the larger of workers now and workers at the start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreJobsWeight = 50.0f;

	/** SDG 9: how far the coal plant is on its way out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreCleanIndustryWeight = 50.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores")
	TMap<EWindwardCoalStage, float> CoalStageScores = {
		{ EWindwardCoalStage::Open, 0.0f }, { EWindwardCoalStage::Announced, 0.0f }, { EWindwardCoalStage::BackupOnly, 25.0f },
		{ EWindwardCoalStage::Closed, 50.0f }, { EWindwardCoalStage::Repurposed, 100.0f } };

	/** Clean industry score of a plant that the climate emergency (or F10) closed, also if its site is repurposed later. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ForcedCloseScore = 0.0f;

	/** SDG 11: 100 minus the pollution over lived-in homes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreCleanAirWeight = 35.0f;

	/** SDG 11: homes that are not energy poor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreNotEnergyPoorWeight = 35.0f;

	/** SDG 11: average Support. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreSupportWeight = 30.0f;

	/** SDG 13: CO2 against what the budget allows by now. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreCarbonWeight = 50.0f;

	/** SDG 13: flood defences finished. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreFloodWeight = 30.0f;

	/** SDG 13: average Awareness. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float ScoreAwarenessWeight = 20.0f;

	/** Carbon on track scores 0 at this share of the whole budget above the allowed CO2. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0.01"))
	float CarbonOverForZero = 0.25f;

	/** Flood protection is left out before this month, and the other parts of SDG 13 share its weight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "1"))
	int32 FloodScoreFromMonth = 24;

	/** Quotient needed at the end of the game for each medal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float BronzeFrom = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float SilverFrom = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float GoldFrom = 80.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0", ClampMax = "100"))
	float PlatinumFrom = 95.0f;

	/** The end screen names this many months where the Quotient moved most. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Scores", meta = (ClampMin = "0"))
	int32 QuotientMovesShown = 3;

	/** A yearly card holds the clock after these months. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Reports")
	TArray<int32> YearCardMonths = { 12, 24, 36 };

	/** Clean power for the last clean power milestone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals", meta = (ClampMin = "0", ClampMax = "100"))
	float CleanMilestoneTarget = 70.0f;

	/** Quotient for the last milestone, which counts from the end of QuotientMilestoneFromMonth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals", meta = (ClampMin = "0", ClampMax = "100"))
	float QuotientMilestoneTarget = 80.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals", meta = (ClampMin = "1"))
	int32 QuotientMilestoneFromMonth = 12;

	/** A month counts towards bankruptcy if it ends with money below minus this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals", meta = (ClampMin = "0"))
	int32 DebtLimit = 1000;

	/** The game is lost after this many months in a row past the debt limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals", meta = (ClampMin = "1"))
	int32 BankruptAfterMonths = 6;

	/** Months past the debt limit (1 = the first) that show a warning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Goals")
	TArray<int32> BankruptcyWarningMonths = { 1, 3, 5 };

	// ================= Road-driven grid (Cities: Skylines style) =================

	/** Roads create the buildable cells beside them: the world grid lines are hidden, buildings snap flush to the nearest road and face it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Road Grid")
	bool bRoadDrivenGrid = true;

	/** Buildings without a Mesh get a low-poly model built from basic shapes (off = plain coloured boxes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Road Grid")
	bool bLowPolyPlaceholders = true;

	/** Draws the road-side cells as tiles, tinted by zone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Road Grid")
	bool bShowRoadGrid = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Road Grid")
	FLinearColor RoadGridEmptyColor = FLinearColor(0.30f, 0.36f, 0.42f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Road Grid")
	FLinearColor RoadGridHomesColor = FLinearColor(0.55f, 0.42f, 0.10f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Road Grid")
	FLinearColor RoadGridIndustryColor = FLinearColor(0.55f, 0.20f, 0.08f, 1.0f);

	/** Tile size as a fraction of a cell, so gaps between tiles read as grid lines. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Road Grid", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float RoadGridTileScale = 0.9f;

	/** Optional material for the tiles (needs a "Color" vector parameter). Defaults to M_WW_Flat. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Road Grid")
	TObjectPtr<UMaterialInterface> RoadGridMaterial;

	// ================= Construction, links between goals, milestones =================

	/** SDG 9 -> 11: happiness lost per % of jobs missing below the jobs target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness", meta = (ClampMin = "0"))
	float UnemploymentHappinessFactor = 0.3f;

	/** SDG 7 -> 11: happiness bonus at 100% clean power (scaled by last month's clean share). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness", meta = (ClampMin = "0"))
	int32 CleanEnergyPrideBonus = 8;

	/** SDG 13 -> 11: happiness lost once this share of the carbon budget is used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness", meta = (ClampMin = "0", ClampMax = "1"))
	float ClimateWorryAtBudgetShare = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness", meta = (ClampMin = "0"))
	int32 ClimateWorryPenalty = 6;

	/** Families leave homes this unhappy (chance each month). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness")
	float MoveOutBelowHappiness = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness", meta = (ClampMin = "0", ClampMax = "1"))
	float MoveOutChance = 0.3f;

	/** Above this town happiness, empty run-down homes may get new families (chance each month). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness")
	float MoveInAboveHappiness = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Tuning|Happiness", meta = (ClampMin = "0", ClampMax = "1"))
	float MoveInChance = 0.25f;

	/** Current milestone (the next thing to aim for). Returns false once all are done. */
	UFUNCTION(BlueprintPure, Category = "Windward|Milestones")
	bool GetCurrentMilestone(FText& Title, FText& Hint, float& Progress, FString& ProgressText, int32& Index, int32& Total) const;

	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	void GetRoadCells(TArray<FIntPoint>& OutCells) const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Windward|Citizens")
	TObjectPtr<class UWindwardCitizensComponent> Citizens;

	// ================= Visual effects =================

	/** Chimneys smoke and cooling towers steam. The coal plant's smoke follows how much power coal supplies right now. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Effects")
	bool bChimneySmoke = true;

	/** Puffs a second from the coal plant's chimney at full coal output. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Effects", meta = (ClampMin = "0"))
	float CoalSmokeRate = 7.0f;

	/** Puffs a second from each factory or workshop chimney. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Effects", meta = (ClampMin = "0"))
	float IndustrySmokeRate = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Effects")
	FLinearColor SmokeColor = FLinearColor(0.10f, 0.095f, 0.09f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Effects")
	FLinearColor SteamColor = FLinearColor(0.85f, 0.86f, 0.88f, 1.0f);

	/** Turbine blades turn with today's wind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Effects")
	bool bTurbinesFollowWind = true;

	/** New buildings and roads rise out of the ground (seconds; 0 = appear at once). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Effects", meta = (ClampMin = "0"))
	float BuildPopSeconds = 0.25f;

	/** Debug: brown dots where pollution lands (the HUD and smoke replace them). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Debug")
	bool bShowPollutionDots = false;

	/** Debug: wind arrows near the grid corner (the HUD's wind dial replaces them). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Debug")
	bool bShowDebugWindArrows = false;

	/** Current info view. Pollution / Noise / Districts tint the ground; Power / Happiness recolour buildings. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Overlay")
	void SetOverlay(EWindwardOverlay InOverlay);

	UFUNCTION(BlueprintPure, Category = "Windward|Overlay")
	EWindwardOverlay GetOverlay() const { return Overlay; }

	/** Overlay colour for a building (Power / Happiness views). */
	FLinearColor GetOverlayColor(const FWindwardBuilding& B) const;

	/** Prints date, goals, power and money in the top-left until the real HUD exists. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Debug")
	bool bShowDebugOnScreen = true;

	/** Power line marks: the colour of a line with a power source, and of one without. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Visuals")
	FLinearColor PoweredLineColor = FLinearColor(FColor(90, 220, 120));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Visuals")
	FLinearColor UnpoweredLineColor = FLinearColor(FColor(255, 90, 70));

	/** Thickness of the marks, as a part of a cell. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Visuals", meta = (ClampMin = "0.001"))
	float PowerMarkWidth = 0.01f;

	/** Debug: wind arrows, pollution dots, and zones when the road grid is off. Debug lines do not exist in Shipping builds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Debug")
	bool bDrawDebugLayers = true;

	/** Same seed = same weather, whatever the player builds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Windward|Debug")
	int32 RandomSeed = 424242;

	// ================= Events for UI (bind in UMG / Blueprint) =================
	UPROPERTY(BlueprintAssignable, Category = "Windward|Events")
	FWindwardMetricsEvent OnHourPassed;

	UPROPERTY(BlueprintAssignable, Category = "Windward|Events")
	FWindwardMetricsEvent OnMonthPassed;

	/** Citizen lines and Field Notes. Speaker is e.g. "Pensioner" or "Field note". */
	UPROPERTY(BlueprintAssignable, Category = "Windward|Events")
	FWindwardMessageEvent OnMessage;

	UPROPERTY(BlueprintAssignable, Category = "Windward|Events")
	FWindwardGameEndEvent OnGameEnded;

	/** The town was reset to the start. Clear anything remembered from the old game. */
	UPROPERTY(BlueprintAssignable, Category = "Windward|Events")
	FWindwardGameResetEvent OnGameReset;

	/** The level has started its first game. Resets fire OnGameReset instead. */
	UPROPERTY(BlueprintAssignable, Category = "Windward|Events")
	FWindwardGameResetEvent OnGameStarted;

	// ================= Time =================
	UFUNCTION(BlueprintCallable, Category = "Windward|Time")
	void SetPaused(bool bInPaused) { bPaused = bInPaused; }

	UFUNCTION(BlueprintPure, Category = "Windward|Time")
	bool IsPaused() const { return bPaused || bMenuOpen || bChoosingPromises || IsCardOpen(); }

	/** The game menu holds the clock while it is open. Closing it leaves the player's own pause as it was. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Time")
	void SetMenuOpen(bool bOpen) { bMenuOpen = bOpen; }

	/** 1, 2, 4 or 8. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Time")
	void SetSpeed(float InSpeed) { Speed = FMath::Max(0.0f, InSpeed); }

	UFUNCTION(BlueprintPure, Category = "Windward|Time")
	float GetSpeed() const { return Speed; }

	UFUNCTION(BlueprintPure, Category = "Windward|Time")
	float GetExactHourOfDay() const { return ExactHourOfDay; }

	/** Starts a new game in the same level, exactly like a fresh start, then fires OnGameReset (F9). */
	UFUNCTION(BlueprintCallable, Category = "Windward|Debug")
	void ResetToStartingTown();

	/**
	 * Runs the simulation forward instantly (testing and balancing). Stops when a card waits for the player, and returns the hours done.
	 * Only a run with -unattended answers cards itself: see SetEventChoices.
	 */
	UFUNCTION(BlueprintCallable, Category = "Windward|Time")
	int32 AdvanceHours(int32 Hours);

	/** True while a card with buttons is open. The clock waits for the player. */
	UFUNCTION(BlueprintPure, Category = "Windward|Time")
	bool IsCardOpen() const { return IsYearCardOpen() || GetOpenEvent(); }

	/** The yearly card, about the last finished month and the year before it. It comes before any event card. */
	UFUNCTION(BlueprintPure, Category = "Windward|Time")
	bool IsYearCardOpen() const { return bYearCardOpen; }

	UFUNCTION(BlueprintCallable, Category = "Windward|Time")
	void CloseYearCard();

	UFUNCTION(BlueprintPure, Category = "Windward|Time")
	bool IsGameOver() const { return bGameOver; }

	/** Clean share (0-100) of the power used in the last 12 months, or as many as exist. */
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	float GetCleanPercentLastYear() const { return AverageCleanPercent(12); }

	/** Runs the simulation to the end of the current month, answering event cards itself. False if the game was already over. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Time")
	bool AdvanceToMonthEnd();

	/** Figures for the last finished month. */
	UFUNCTION(BlueprintPure, Category = "Windward|Time")
	FWindwardMonthReport GetLastMonthReport() const { return ReportHistory.Num() > 0 ? ReportHistory.Last() : FWindwardMonthReport(); }

	/** Goal scores at the last month end. */
	UFUNCTION(BlueprintPure, Category = "Windward|Scores")
	FWindwardScores GetScores() const { return ScoreHistory.Num() > 0 ? ScoreHistory.Last() : FWindwardScores(); }

	/** Medal for this Quotient. Only given at the end of the game: see GetGameResult. */
	UFUNCTION(BlueprintPure, Category = "Windward|Scores")
	EWindwardMedal GetMedalFor(float Quotient) const;

	/** Months from the start to the election. */
	UFUNCTION(BlueprintPure, Category = "Windward|Time")
	int32 GetTermMonths() const { return FMath::Max(1, EndYear - StartYear + 1) * 12; }

	/** Money lines of the last finished month. Month is 0 if none has finished yet. */
	UFUNCTION(BlueprintPure, Category = "Windward|Money")
	FWindwardLedger GetLastLedger() const { return LedgerHistory.Num() > 0 ? LedgerHistory.Last() : FWindwardLedger(); }

	/** The month being played: one-off lines so far. */
	UFUNCTION(BlueprintPure, Category = "Windward|Money")
	FWindwardLedger GetCurrentLedger() const { return CurrentLedger; }

	/** Finished months, oldest first. */
	UFUNCTION(BlueprintPure, Category = "Windward|Money")
	TArray<FWindwardLedger> GetLedgerHistory() const { return LedgerHistory; }

	/** Changes the power price from the next simulated hour on. Hours already sold keep their old price. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Money")
	void SetTariff(EWindwardTariff NewTariff);

	UFUNCTION(BlueprintPure, Category = "Windward|Money")
	EWindwardTariff GetTariff() const { return Tariff; }

	/** Coins per MWh at this power price. */
	UFUNCTION(BlueprintPure, Category = "Windward|Money")
	float GetTariffPrice(EWindwardTariff ForTariff) const;

	/** Power the connected town needs (kW), in the evening with the lights on or during the day. */
	UFUNCTION(BlueprintPure, Category = "Windward|Power")
	float GetTownDemandKW(bool bEvening) const;

	/** Households in this home building (at least 1). */
	int32 GetHouseholds(const FWindwardBuilding& B) const;

	// ================= Green loan =================
	/** False if this amount can't be borrowed now; OutReason says why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Loan")
	bool CanTakeLoan(int32 Amount, FText& OutReason) const;

	/** Borrows Amount. It adds to the one balance and to the monthly payment, which starts next month. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Loan")
	bool TakeLoan(int32 Amount);

	/** False if this amount can't be repaid now; OutReason says why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Loan")
	bool CanRepayLoan(int32 Amount, FText& OutReason) const;

	/** Pays back early (never more than is owed) and lowers the monthly payment in proportion. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Loan")
	bool RepayLoan(int32 Amount);

	/** Coins RepayLoan(Amount) would take: Amount, or the whole debt if that is less. */
	UFUNCTION(BlueprintPure, Category = "Windward|Loan")
	int32 GetLoanRepayCost(int32 Amount) const;

	UFUNCTION(BlueprintPure, Category = "Windward|Loan")
	float GetLoanOwed() const { return static_cast<float>(LoanOwed); }

	UFUNCTION(BlueprintPure, Category = "Windward|Loan")
	float GetLoanPayment() const { return static_cast<float>(LoanPayment); }

	// ================= Clean Islands Grant =================
	/** False if the grant can't be taken with this promise now; OutReason says why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Grant")
	bool CanApplyForGrant(EWindwardGrantPromise Promise, FText& OutReason) const;

	UFUNCTION(BlueprintCallable, Category = "Windward|Grant")
	bool ApplyForGrant(EWindwardGrantPromise Promise);

	UFUNCTION(BlueprintPure, Category = "Windward|Grant")
	EWindwardGrantStatus GetGrantStatus() const { return GrantStatus; }

	/** Only means something once the grant is taken. */
	UFUNCTION(BlueprintPure, Category = "Windward|Grant")
	EWindwardGrantPromise GetGrantPromise() const { return GrantPromise; }

	/** The promise is checked for the last time at the end of this month (1 = the first month). 0 = grant not taken. */
	UFUNCTION(BlueprintPure, Category = "Windward|Grant")
	int32 GetGrantDeadlineMonth() const { return GrantDeadlineMonth; }

	/** Clean share (0-100) that counts for the clean power promise. 0 until enough full months exist. */
	UFUNCTION(BlueprintPure, Category = "Windward|Grant")
	float GetGrantCleanPercent() const;

	// ================= Districts =================
	/** Index in Districts of the district that holds this cell, or -1 if none does. */
	UFUNCTION(BlueprintPure, Category = "Windward|Districts")
	int32 GetDistrictAt(FIntPoint Cell) const;

	/** Live state of each district, in the order of Districts. */
	const TArray<FWindwardDistrict>& GetDistrictStates() const { return DistrictStates; }

	/** Support over all districts, weighted by people (0-100). */
	UFUNCTION(BlueprintPure, Category = "Windward|Districts")
	float GetAverageSupport() const;

	/** Awareness over all districts, weighted by people (0-100). */
	UFUNCTION(BlueprintPure, Category = "Windward|Districts")
	float GetAverageAwareness() const;

	/** False if a public meeting can't be held here now; OutReason says why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Districts")
	bool CanHoldMeeting(int32 DistrictIndex, FText& OutReason) const;

	/** Raises Support in this district and finds out its main concern. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Districts")
	bool HoldMeeting(int32 DistrictIndex);

	/** False if an information campaign can't be run here now; OutReason says why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Districts")
	bool CanRunCampaign(int32 DistrictIndex, FText& OutReason) const;

	/** Raises Awareness in this district. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Districts")
	bool RunCampaign(int32 DistrictIndex);

	/** Changes Support in the district of this cell at once and remembers why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Districts")
	void AddSupport(FIntPoint Cell, int32 Amount, const FText& Reason);

	/** The same in every district. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Districts")
	void AddTownSupport(int32 Amount, const FText& Reason);

	// ================= Election and opposition =================
	/** How each district would vote now, in the order of Districts. */
	UFUNCTION(BlueprintPure, Category = "Windward|Politics")
	TArray<FWindwardDistrictVote> GetVotes() const;

	/** Average vote weighted by people (0-100) if the election were today. 0 if nobody lives here. */
	UFUNCTION(BlueprintPure, Category = "Windward|Politics")
	float GetApproval() const;

	UFUNCTION(BlueprintPure, Category = "Windward|Politics")
	float GetOppositionStrength() const { return Opposition; }

	UFUNCTION(BlueprintPure, Category = "Windward|Politics")
	float GetGreenTideStrength() const { return GreenTide; }

	/** Opens the promise choice, which holds the clock until StartTerm(). Only before the first hour of a game has passed. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Politics")
	bool BeginPromiseChoice();

	UFUNCTION(BlueprintPure, Category = "Windward|Politics")
	bool IsChoosingPromises() const { return bChoosingPromises; }

	/** False if this promise can't be picked now; OutReason says why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Politics")
	bool CanPickPromise(FName Id, FText& OutReason) const;

	UFUNCTION(BlueprintCallable, Category = "Windward|Politics")
	bool PickPromise(FName Id);

	/** Takes a pick back. Only while choosing. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Politics")
	void DropPromise(FName Id);

	/** Ends the choice, with or without promises. After this they are fixed until the next game. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Politics")
	void StartTerm();

	/** The promises the player made. */
	const TArray<FWindwardPromise>& GetPromises() const { return Promises; }

	/** Row of the promise table, or null. */
	const FWindwardPromiseInfo* FindPromiseInfo(FName Id) const;

	/** What this promise would add to every vote if the election were today. Below 0 if it would count as broken. */
	UFUNCTION(BlueprintPure, Category = "Windward|Politics")
	float GetPromisePoints(const FWindwardPromise& Promise) const;

	/** The figure a promise is checked against, e.g. "now 38%". Empty if it has none. */
	UFUNCTION(BlueprintPure, Category = "Windward|Politics")
	FText GetPromiseProgress(FName Id) const;

	// ================= Story events =================
	/** The event whose card waits for the player's choice, or null. It holds the clock. */
	const FWindwardStoryEvent* GetOpenEvent() const { return EventQueue.Num() > 0 && StoryEvents.IsValidIndex(EventQueue[0].Event) ? &StoryEvents[EventQueue[0].Event] : nullptr; }

	/** Text of the open card, with names and figures filled in. */
	FText GetOpenCardText() const;

	/** A warning for the open card: accepting would break a promise. Empty if not. */
	FText GetOpenCardWarning() const;

	/** False for a button that is no longer on the open card: the check of a claim that is already checked. */
	bool IsEventButtonShown(int32 Button) const;

	/** False if this button (0 = the first) of the open card can't be picked now; OutReason says why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Story Events")
	bool CanPickEventButton(int32 Button, FText& OutReason) const;

	/** Pays for this button of the open card, starts the event and closes the card. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Story Events")
	bool PickEventButton(int32 Button);

	/**
	 * Buttons (0 = the first) that AdvanceHours and AdvanceToMonthEnd pick, by event Id. For other events they pick the row's
	 * TestButton, or the last one with bLastForOthers. Until the next new game.
	 */
	void SetEventChoices(const TMap<FName, int32>& Choices, bool bLastForOthers = false) { EventChoices = Choices; bPickLastButton = bLastForOthers; }

	// ================= Field Notes and hints =================
	/** The notes of this game, oldest first. */
	const TArray<FWindwardNoteEntry>& GetNotes() const { return Notes; }

	/** The note whose card is on screen, or null. The next one follows when it is closed. It never holds the clock. */
	const FWindwardFieldNote* GetOpenNote() const { return Notes.IsValidIndex(NotesClosed) && FieldNotes.IsValidIndex(Notes[NotesClosed].Row) ? &FieldNotes[Notes[NotesClosed].Row] : nullptr; }

	/** Closes the card on screen. The note stays in GetNotes(). */
	UFUNCTION(BlueprintCallable, Category = "Windward|Field Notes")
	void CloseNote();

	/** The hint for this month, or empty. */
	UFUNCTION(BlueprintPure, Category = "Windward|Field Notes")
	FText GetMonthHint() const;

	/** Events that are changing the town now. */
	const TArray<FWindwardActiveEvent>& GetActiveEvents() const { return ActiveEvents; }

	/** Most this coal plant can make now (kW). Less during a boiler failure. */
	float GetCoalMaxKW(const FWindwardBuilding& Plant) const;

	/** Coins this button takes. */
	int32 GetEventButtonCost(const FWindwardEventButton& Button) const { return Button.bBuildsDefences ? DefenceCost : Button.Action == EWindwardButtonAction::HoldMeeting ? MeetingCost : Button.Cost; }

	/** True if the Events tab may list this event as coming. */
	bool IsEventForecast(const FWindwardStoryEvent& Event) const;

	/** Turns the event on in this month, or off with 0, for this and later games. False if there is no such event. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Story Events")
	bool SetEventMonth(FName Id, int32 Month);

	/** The next flood that has not come yet, or null. */
	const FWindwardStoryEvent* GetComingFlood() const;

	/** False if the flood defences can't be built now; OutReason says why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Story Events")
	bool CanBuildDefences(FText& OutReason) const;

	UFUNCTION(BlueprintCallable, Category = "Windward|Story Events")
	bool BuildDefences();

	/** The flood defences are paid for: finished, or still being built. */
	UFUNCTION(BlueprintPure, Category = "Windward|Story Events")
	bool AreDefencesBought() const { return DefencesReadyAtHour >= 0; }

	UFUNCTION(BlueprintPure, Category = "Windward|Story Events")
	bool AreDefencesFinished() const { return AreDefencesBought() && TotalHours >= DefencesReadyAtHour; }

	/** Months until the defences are finished, rounded up. 0 = finished or not bought. */
	UFUNCTION(BlueprintPure, Category = "Windward|Story Events")
	int32 GetDefenceMonthsLeft() const;

	/** True if a flood has damaged Riverside in this game. */
	UFUNCTION(BlueprintPure, Category = "Windward|Story Events")
	bool HasFlooded() const { return bFlooded; }

	static constexpr int32 MaxEventButtons = 3;

	/** Everything that can feed the opposition, and whether it does now. */
	UFUNCTION(BlueprintPure, Category = "Windward|Politics")
	TArray<FWindwardOppositionCause> GetOppositionCauses() const;

	/** The same for Green Tide. */
	UFUNCTION(BlueprintPure, Category = "Windward|Politics")
	TArray<FWindwardOppositionCause> GetGreenTideCauses() const;

	/** Only filled in once the game is over. */
	UFUNCTION(BlueprintPure, Category = "Windward|Politics")
	FWindwardGameResult GetGameResult() const { return Result; }

	// ================= Building =================
	/** Coins the town pays to build this for this owner. */
	UFUNCTION(BlueprintPure, Category = "Windward|Build")
	int32 GetBuildCost(const UWindwardBuildingData* Data, EWindwardOwner ForOwner) const;

	/** True if the player can pick who builds and owns this (town, community shares or a developer). */
	UFUNCTION(BlueprintPure, Category = "Windward|Build")
	bool CanChooseOwner(const UWindwardBuildingData* Data) const;

	/**
	 * False if this can't be paid for this way now; OutReason says why.
	 * Without a place yet, community shares only need one district with enough Support. CanPlaceBuilding checks the district itself.
	 */
	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	bool CanPayAs(const UWindwardBuildingData* Data, EWindwardOwner ForOwner, FText& OutReason) const;

	/** Months until residents have raised their part (0 = nothing left to raise). */
	UFUNCTION(BlueprintPure, Category = "Windward|Build")
	int32 GetRaisingMonthsLeft(const FWindwardBuilding& Building) const;

	/** Returns true if it fits. OutReason is the one-line message for the placement preview. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	bool CanPlaceBuilding(UWindwardBuildingData* Data, FIntPoint Origin, bool bRotated, FText& OutReason, bool bIgnoreCost = false, EWindwardOwner ForOwner = EWindwardOwner::Town) const;

	/** Places, charges and spawns the building. Returns its Id, or -1 if it can't go there. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	int32 PlaceBuilding(UWindwardBuildingData* Data, FIntPoint Origin, bool bRotated, bool bPlayerBuilt = true, bool bLivedIn = true, EWindwardOwner ForOwner = EWindwardOwner::Town);

	/** False if this building can't be demolished; OutReason says why. Only what the town owns can be. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	bool CanRemoveBuilding(int32 BuildingId, FText& OutReason) const;

	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	bool RemoveBuilding(int32 BuildingId);

	/** False if this project can't be withdrawn; OutReason says why. Only one that needed a consultation, until building starts. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Planning")
	bool CanWithdrawProject(int32 BuildingId, FText& OutReason) const;

	/** Takes the project off the map and pays back everything the town paid for it. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Planning")
	bool WithdrawProject(int32 BuildingId);

	/** In-game hours as months, rounded up. */
	int32 HoursToMonths(int32 Hours) const { return FMath::DivideAndRoundUp(Hours, HoursPerMonth()); }

	/** Returns how many cells were built (stops when money runs out). */
	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	int32 AddRoadCells(const TArray<FIntPoint>& Cells, bool bChargeCost = true, bool bWithPowerLine = false);

	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	int32 AddPowerLineCells(const TArray<FIntPoint>& Cells, bool bChargeCost = true);

	/** Removes a road or power line on this cell, or clears its zone. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	void ClearCell(FIntPoint Cell);

	/** Removes a road cell (and any power line on it), its mesh, and zones no longer near a road. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	bool RemoveRoadCell(FIntPoint Cell);

	/** Rebuilds NonRoadGroundISM instances so M_GridGround only renders on non-road cells. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	void RebuildNonRoadGroundTiles();

	/**
	 * Road-driven placement: finds the nearest road to Cursor and puts the footprint flush against it, front facing the road.
	 * Returns false if no road is close enough (OutOrigin = Cursor, bOutRotated = bPreferRotated then).
	 */
	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	bool FindRoadSnap(UWindwardBuildingData* Data, FIntPoint Cursor, bool bPreferRotated, FIntPoint& OutOrigin, bool& bOutRotated) const;

	/** True for an empty buildable cell created by a road (what the road grid draws). */
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	bool IsRoadSideCell(FIntPoint Cell) const;

	/** Paints the zone on every cell that can take it. Returns how many cells were zoned. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Build")
	int32 PaintZone(const TArray<FIntPoint>& Cells, EWindwardZone Zone);

	// ================= Building actions (Inspect card buttons) =================
	UFUNCTION(BlueprintCallable, Category = "Windward|Actions")
	bool RepairHome(int32 BuildingId);

	UFUNCTION(BlueprintCallable, Category = "Windward|Actions")
	bool InsulateHome(int32 BuildingId);

	UFUNCTION(BlueprintCallable, Category = "Windward|Actions")
	bool AddRooftopSolar(int32 BuildingId);

	/** False if the coal plant can't go to this stage now; OutReason says why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Coal")
	bool CanSetCoalStage(int32 BuildingId, EWindwardCoalStage NewStage, FText& OutReason) const;

	/** Moves the coal plant on to this stage and pays for it. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Coal")
	bool SetCoalStage(int32 BuildingId, EWindwardCoalStage NewStage);

	/** Closes every running coal plant at once, free and without checks (climate emergency, F10). False if none was running. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Coal")
	bool ForceCloseCoal();

	/** kWh missing to get this plant's network through a calm night on full batteries and wind alone. 0 = enough. */
	UFUNCTION(BlueprintPure, Category = "Windward|Coal")
	float GetNightShortfallKWh(int32 BuildingId) const;

	/** kWh this building can store: a finished battery, or the finished battery on the old coal site. Others 0. */
	float GetBatteryCapacityKWh(const FWindwardBuilding& B) const { return GetBattery(B).CapacityKWh; }

	// ================= Retraining centre =================
	/** False if the retraining centre can't be opened now; OutReason says why. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Jobs")
	bool CanOpenRetraining(FText& OutReason) const;

	/** Opens the centre. It retrains coal workers for other jobs every month, then closes by itself. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Jobs")
	bool OpenRetraining();

	UFUNCTION(BlueprintPure, Category = "Windward|Jobs")
	bool IsRetrainingOpen() const { return bRetrainingOpen; }

	/** Coal workers who can do other jobs. */
	UFUNCTION(BlueprintPure, Category = "Windward|Jobs")
	int32 GetRetrained() const { return Retrained; }

	/** True once the carbon budget has run out. This closes the coal plant for good. */
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	bool IsClimateEmergency() const { return bClimateEmergency; }

	// ================= Queries (HUD, hover cards, overlays) =================
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	FWindwardMetrics GetMetrics() const { return Metrics; }

	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	bool GetBuildingAt(FIntPoint Cell, FWindwardBuilding& OutBuilding) const;

	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	bool GetBuildingById(int32 BuildingId, FWindwardBuilding& OutBuilding) const;

	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	TArray<FWindwardBuilding> GetAllBuildings() const { return Buildings; }

	/** 0-100. */
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	float GetPollutionAt(FIntPoint Cell) const;

	/** Happiness penalty from the loudest noise ring on this cell. */
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	int32 GetNoiseAt(FIntPoint Cell) const;

	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	EWindwardZone GetZoneAt(FIntPoint Cell) const;

	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	bool HasRoad(FIntPoint Cell) const;

	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	bool HasPowerLine(FIntPoint Cell) const;

	/** True if this cell is part of a network that has a power source. */
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	bool IsCellPowered(FIntPoint Cell) const;

	/** Current output of a power building (kW). */
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	float GetOutputNowKW(int32 BuildingId) const;

	/** Months until a clean building has paid back its embodied CO2, using no more power than the town needs (0 = paid back, -1 = never at current output). */
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	float GetCarbonPaybackMonths(int32 BuildingId) const;

	/**
	 * This month's smoke plume shape, for the placement preview: drift direction (degrees toward),
	 * and how far smoke reaches downwind and upwind as multiples of a building's pollution radius.
	 */
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	void GetPlumeShape(float& DriftTowardDegrees, float& DownwindReach, float& UpwindReach, float& StrengthMultiplier) const;

	/** Terrain of any cell, generated from noise on demand (always Land when noise terrain is off). */
	UFUNCTION(BlueprintPure, Category = "Windward|Query")
	EWindwardTerrain GetTerrainAt(FIntPoint Cell) const;

	/** Where a building's smoke would land if placed here, using this month's wind. For the placement preview. */
	UFUNCTION(BlueprintCallable, Category = "Windward|Query")
	void PreviewPlume(UWindwardBuildingData* Data, FIntPoint Origin, bool bRotated, TArray<FIntPoint>& OutCells, TArray<float>& OutPollution) const;

	/** Where an existing building's smoke lands this month. Empty if it doesn't pollute (or a coal plant is closed). */
	UFUNCTION(BlueprintCallable, Category = "Windward|Query")
	void PreviewPlumeOfBuilding(int32 BuildingId, TArray<FIntPoint>& OutCells, TArray<float>& OutPollution) const;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

private:
	// ----- Setup -----
	/** Sets ALL simulation state. New state must be set here too. */
	void StartNewGame();
	void InitGrid();
	void BuildStartingTown();
	void SpawnVisual(FWindwardBuilding& B);

	// ----- Simulation steps -----
	void StepHour();
	void StepMonth();
	void RebuildNetworks();
	void RecalculateEnvironment();
	void GrowZones();
	bool GrowOne(EWindwardZone Zone);
	void RefreshMetrics();
	void CheckGameEnd();
	/** Starts the opposition's campaign and makes it stronger or weaker. Called once a month, after the bills. */
	void StepOpposition();
	/** The same for Green Tide. */
	void StepGreenTide();
	/** Strength of a pressure group after the month that just ended: Growth for each active cause, or minus Decline without any. */
	float NextGroupStrength(const TCHAR* LogName, float Strength, const TArray<FWindwardOppositionCause>& Causes, float Growth, float Decline, float Max) const;
	/** True once the coal closure is announced and the jobs outside the plant are too few for the town's workers. */
	bool NeedsJobsAfterCoal() const;
	/** State of a promise now. bAtElection also decides the ones that stay open until the election. */
	EWindwardPromiseState JudgePromise(const FWindwardPromiseInfo& Info, bool bAtElection) const;
	/** Works out the goal scores of the month that just ended. Called once a month, after its report and before families move. */
	void StepScores();
	/** The months where the Quotient moved most, with what did it. */
	TArray<FWindwardQuotientMove> FindQuotientMoves(int32 Count) const;
	/** Called every hour and month. A broken promise stays broken. */
	void UpdatePromises(bool bAtElection);
	/** Average bill (% of income) over the last 12 months that had homes. -1 if there were none. */
	float AverageBillOverYear() const;
	/** Jobs at this coal plant now: fewer on backup, none once it is closed. */
	int32 CoalJobsNow(const FWindwardBuilding& B) const;
	/** Fills in Result. The reason names the districts that were lost. */
	void HoldElection();
	/** Ends the events that are over and starts the ones of the month that begins now. Called once a month, last. */
	void StepEvents();
	/** Gives every note with this trigger that the player does not have yet. Value is compared with the row's Amount. */
	void GiveNotes(EWindwardNoteTrigger Trigger, float Value = MAX_flt);
	/** Starts what the event does, for this many months. */
	void StartEvent(const FWindwardStoryEvent& Event, int32 Months);
	/** Picks a button on every open card, for test commands. */
	void AnswerEvents();
	/** Checks Support for projects whose consultation is over, and approves them or opens a petition. Called every hour, last. */
	void StepConsultations();
	/** Ends the consultation. Building or fundraising starts, unless a protest delays it. */
	void ApproveProject(FWindwardBuilding& B, bool bProtest);
	/** Support and the Field Note that come with who owns the project. */
	void WelcomeOwner(FWindwardBuilding& B);
	/** Building starts: from here on it counts for promises and, after a consultation, for the build CO2. */
	void StartBuilding(const FWindwardBuilding& B);
	/** Removes the building from the map, without any money. */
	void TakeDownBuilding(int32 Index);
	/** Land, and nothing built, planned or blocked on any of these cells. */
	bool IsSiteFree(const FIntPoint& Origin, const FIntPoint& Size, FText& OutReason) const;
	/** A company will build its road here once its project is approved. */
	bool IsKeptForRoad(const FIntPoint& C) const;
	/** Where an offer's building and its own road would go now. False if there is no room; OutReason says why. */
	bool FindOfferSite(const FWindwardStoryEvent& Offer, FIntPoint& OutOrigin, TArray<FIntPoint>& OutRoad, FText& OutReason) const;
	/** PlaceBuilding without the checks. With an Offer it gets that company's real output, petition and road. */
	int32 PlaceUnchecked(UWindwardBuildingData* Data, FIntPoint Origin, bool bRotated, bool bPlayerBuilt, bool bLivedIn, EWindwardOwner ForOwner,
		const FWindwardStoryEvent* Offer = nullptr, const TArray<FIntPoint>& Road = TArray<FIntPoint>());
	/** The running event of this type, or null. */
	const FWindwardActiveEvent* FindActiveEvent(EWindwardEventType Type) const;
	bool IsInRiverside(const FIntPoint& C) const { return C.X >= RiversideMinCell.X && C.Y >= RiversideMinCell.Y && C.X <= RiversideMaxCell.X && C.Y <= RiversideMaxCell.Y; }
	/** Any part of it stands in Riverside during a flood. It makes, stores and gets no power. */
	bool IsUnderWater(const FWindwardBuilding& B) const;
	/** Warns near the end of the carbon budget and closes coal for good when it runs out. */
	void CheckCarbonBudget();
	/** Counts months past the debt limit and shows the warnings. Called once a month. */
	void UpdateBankruptcy();
	/** Adds a month's interest, takes the payment off the balance and returns the coins to pay. Called once a month. */
	int32 StepLoan();
	void ClearLoan();
	/** Retrains this month's group and closes the centre when everyone is done. Called once a month, after Employed is counted. */
	void StepRetraining();
	/** True if the player closed every coal plant. A forced closure does not count. */
	bool IsCoalClosedByTown() const;
	/** Month-end check of the grant promise. Must run before the month's ledger closes. */
	void CheckGrantPromise();
	/** Clean share (0-100) of all power used in the last full months, up to MaxMonths or as many as exist. */
	float AverageCleanPercent(int32 MaxMonths) const;
	/** The same for the milestones: 0 until CleanMilestoneMonths full months exist. */
	float MilestoneCleanPercent() const;
	void Say(const TCHAR* Speaker, const TCHAR* Text, FName OnceFlag);

	// ----- Helpers -----
	bool InBounds(const FIntPoint& C) const { return !bBounded || (C.X >= 0 && C.Y >= 0 && C.X < Width && C.Y < Height); }
	bool IsBuildable(const FIntPoint& C) const { return InBounds(C) && GetTerrainAt(C) == EWindwardTerrain::Land; }
	bool GridBlocked(const FIntPoint& C) const;
	void SetGridOccupied(const FIntPoint& C, bool bOccupied);
	void RebuildIdIndex();
	template <typename Fn> void ForEachPlumeCell(const FIntPoint& Origin, const FIntPoint& Size, float Pollution, int32 Radius, Fn&& Callback) const;
	FWindwardBuilding* FindBuilding(int32 Id);
	const FWindwardBuilding* FindBuilding(int32 Id) const;
	/** Makes power now or could: sun, wind, open coal. A battery only stores power, so it is not a source. */
	bool IsSource(const FWindwardBuilding& B) const;
	struct FBattery
	{
		float CapacityKWh = 0.0f;
		float RateKW = 0.0f;
		float Efficiency = 1.0f;
	};
	FBattery GetBattery(const FWindwardBuilding& B) const;
	/** Smoke this building makes now. Less for a coal plant on backup, none once it is closed. */
	float PollutionNow(const FWindwardBuilding& B) const;
	/** Shared by the player's closure and a forced one. */
	void MarkCoalClosed(FWindwardBuilding& B, bool bForced);
	/** Power use without lighting (kW). The same every hour. */
	float PowerUse(const FWindwardBuilding& B) const;
	/** Lights of a lived-in home while it is evening (kW). */
	float HomeLightingUse(const FWindwardBuilding& B) const;
	/** Everything this building uses now (kW), with evening lights and the extra demand of a heatwave. */
	float UseAt(const FWindwardBuilding& B, bool bEvening) const;
	bool IsEvening(int32 Hour) const { return Hour >= EveningStartHour && Hour < EveningEndHour; }
	/** Moves each district's Support towards its target. Called once a month, after CloseEnergyBills. */
	void StepDistricts();
	void ChangeSupport(int32 DistrictIndex, int32 Amount, const FText& Reason);
	/** One thing that pulls a district's Support target up (above 0) or down. */
	struct FSupportFactor
	{
		FText Reason;
		float Amount = 0.0f;
	};
	/** Everything in the target besides the homes' Happiness. */
	TArray<FSupportFactor> GetSupportFactors(int32 DistrictIndex) const;
	/** The biggest negative here: the homes' average happiness factors and the support factors together. */
	FText FindMainConcern(int32 DistrictIndex) const;
	float AverageOverPeople(float FWindwardDistrict::* Value) const;
	/** Shared by meetings and campaigns: money, and once every DistrictActionMonths. */
	bool CanActInDistrict(int32 DistrictIndex, int32 LastMonth, int32 Cost, FText& OutReason) const;
	/** Turns this month's bills into LastBill, energy poverty and the town averages. */
	void CloseEnergyBills();
	bool IsConductor(const FIntPoint& C) const;
	bool TouchesRoad(const FIntPoint& Origin, const FIntPoint& Size) const;
	bool TouchesPoweredCell(const FIntPoint& Origin, const FIntPoint& Size) const;
	bool IsNearRoad(const FIntPoint& C) const;
	bool LotIsFree(const FIntPoint& Origin, const FIntPoint& Size, EWindwardZone Zone) const;
	bool IsDaylight(int32 Hour) const { return Hour >= SunriseHour && Hour < SunsetHour; }
	float WindFactor() const;
	int32 HoursPerMonth() const { return DaysPerMonth * 24; }
	/** Hours simulated in the month that contains this hour. The first month is shorter: the game starts at StartHour. */
	int32 HoursSimulatedInMonthOf(int64 HourIndex) const;
	/** Calendar hours that one simulated hour of the current month stands for. Applied once, in StepHour. */
	float MonthScale() const;
	/** Power all finished buildings use without lighting (kW). The carbon budget is based on this. */
	float TownDemandKW() const;
	static float RingDistance(const FWindwardBuilding& B, const FIntPoint& C);
	template <typename Fn> void ForEachInRing(const FWindwardBuilding& B, int32 Radius, Fn&& Callback) const;
	/** Random numbers for everything except the weather. */
	float NextRandom();
	/** Random numbers for wind only, so what the player builds cannot change the weather. */
	float NextWeatherRandom();
	/** The only place money changes after the start. Adds to this month's line with the same Key. */
	void AddLedger(FName Key, const FText& Label, int32 Amount, bool bOneOff);
	/** Pays a one-off cost, or returns false if there is not enough money. */
	bool TrySpend(int32 Amount, FName Key, const FText& Label);
	float OutputNow(const FWindwardBuilding& B, float SunFactor, float WindF) const;
	void SpawnRoadVisual(const FIntPoint& Cell);
	void OrientRoadVisual(const FIntPoint& Cell);
	void SpawnPowerLineVisual(const FIntPoint& Cell);
	void DestroyPowerLineVisual(const FIntPoint& Cell);
	void RefreshPowerLineAndNeighbors(const FIntPoint& Cell);
	void UpdateDayNightAndFog(float DeltaTime);
	bool SideTouchesRoad(const FIntPoint& Origin, const FIntPoint& Size, const FIntPoint& Dir) const;
	bool FrontTouchesRoad(const FIntPoint& Origin, const FIntPoint& Size, bool bRotated) const;
	float ChooseFacingYaw(const FIntPoint& Origin, const FIntPoint& Size, bool bRotated) const;
	void RebuildRoadGrid();
	void UpdateVisual(const FWindwardBuilding& B);

	TMap<FIntPoint, TWeakObjectPtr<AActor>> RoadVisuals;
	TMap<FIntPoint, TWeakObjectPtr<AActor>> PowerLineVisuals;

	TWeakObjectPtr<ADirectionalLight> CachedSunLight;
	TWeakObjectPtr<AExponentialHeightFog> CachedHeightFog;

	struct FSmokePuff
	{
		FVector Pos = FVector::ZeroVector;
		FVector Vel = FVector::ZeroVector;
		float Age = 0.0f;
		float Life = 4.0f;
		float Size = 1.0f;
		bool bSteam = false;
	};
	TArray<FSmokePuff> Puffs;
	struct FBuildPop
	{
		TWeakObjectPtr<AActor> Actor;
		float Time = 0.0f;
		FVector BaseScale = FVector::OneVector;
	};
	TArray<FBuildPop> Pops;
	int32 LastSpinWind = -1;
	/** A property so the console command "set" can jump to a milestone in tests. */
	UPROPERTY()
	int32 MilestoneIndex = 0;
	/** False while the starting town is laid out (those buildings are already standing). */
	bool bStartingTownPlaced = false;
	void CheckMilestones();
	void UpdateConstruction();
	float MilestoneValue(int32 Index, float& Target) const;
	EWindwardOverlay Overlay = EWindwardOverlay::None;
	float OverlayRefreshTimer = 0.0f;
	void RefreshOverlay();
	void UpdateRooftopSolarVisual(const FWindwardBuilding& B);

	UPROPERTY()
	TArray<TObjectPtr<class UInstancedStaticMeshComponent>> OverlayISMs;
	void UpdateSmoke(float DeltaTime);
	void UpdatePops(float DeltaTime);
	void UpdateTurbineSpin();

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> SmokeISM;

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> SteamISM;
	bool bRoadGridDirty = true;

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> PoweredLineISM;

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> UnpoweredLineISM;

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> RoadGridEmptyISM;

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> RoadGridHomesISM;

	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> RoadGridIndustryISM;
	/** Marks each power line green (has a source) or red. Real meshes, so they also show in Shipping builds. */
	void RebuildPowerMarks();
	void DrawDebugLayers() const;
	void ShowDebugText() const;

	UPROPERTY()
	TObjectPtr<AGridManager> GridManager;

	UPROPERTY()
	TArray<FWindwardBuilding> Buildings;

	int32 Width = 0;
	int32 Height = 0;
	bool bBounded = true;
	TMap<int32, int32> IdToIndex;
	int32 NextBuildingId = 1;

	// Sparse cell layers: only cells that hold something are stored.
	TWindwardLayer<int32> CellBuilding;
	TWindwardLayer<uint8> RoadLayer;
	TWindwardLayer<uint8> LineLayer;
	TWindwardLayer<uint8> ZoneLayer;
	TWindwardLayer<int32> NetworkOf;
	TArray<bool> NetworkHasSource;
	/** Streetlights on each network. */
	TArray<int32> NetworkStreetlights;
	TWindwardLayer<float> PollutionLayer;
	TWindwardLayer<int32> NoiseLayer;
	TWindwardLayer<uint8> ParkRing;
	TWindwardLayer<uint8> MarketRing;

	/** A property, so "getall" can show it in tests. */
	UPROPERTY()
	FWindwardMetrics Metrics;
	bool bPaused = false;
	bool bMenuOpen = false;
	float Speed = 1.0f;
	float HourAccumulator = 0.0f;
	float ExactHourOfDay = 8.5f;
	int64 TotalHours = 0;
	bool bNetworkDirty = true;
	/** The coloured power line marks must be rebuilt. */
	bool bPowerMarksDirty = true;
	bool bEnvironmentDirty = true;
	bool bGameOver = false;
	/** Months in a row that ended past the debt limit. */
	int32 MonthsPastDebtLimit = 0;
	bool bClimateEmergency = false;
	uint32 Seed = 1;
	uint32 WeatherSeed = 1;
	/** Every finished month, oldest first. */
	UPROPERTY()
	TArray<FWindwardMonthReport> ReportHistory;
	UPROPERTY()
	TArray<FWindwardScores> ScoreHistory;
	UPROPERTY()
	bool bYearCardOpen = false;
	/** Month of the climate emergency (1 = the first month). 0 = none. */
	int32 EmergencyMonth = 0;
	/** The starting town, for the first report and the end screen. */
	float StartAverageSupport = 0.0f;
	TArray<int32> StartDistrictPeople;
	/** Workers in the starting town. */
	int32 StartWorkers = 0;
	/** Average power use of a household in the starting town (kW), by day and in the evening. */
	float StartHouseholdDayKW = 0.0f;
	float StartHouseholdEveningKW = 0.0f;
	EWindwardTariff Tariff = EWindwardTariff::Fair;

	// Green loan. The first two include what was borrowed this month; the "New" ones are only that part,
	// which has no interest or payment until next month. Properties, so "getall" can show them in tests.
	UPROPERTY()
	double LoanOwed = 0.0;
	UPROPERTY()
	double LoanPayment = 0.0;
	UPROPERTY()
	double LoanOwedNew = 0.0;
	UPROPERTY()
	double LoanPaymentNew = 0.0;
	/** Part of a coin not paid yet (or paid too early), because the ledger uses whole coins. */
	UPROPERTY()
	double LoanCoinCarry = 0.0;

	UPROPERTY()
	EWindwardGrantStatus GrantStatus = EWindwardGrantStatus::NotTaken;
	UPROPERTY()
	EWindwardGrantPromise GrantPromise = EWindwardGrantPromise::CleanPower;
	UPROPERTY()
	int32 GrantDeadlineMonth = 0;

	/** Same order as Districts. */
	UPROPERTY()
	TArray<FWindwardDistrict> DistrictStates;

	UPROPERTY()
	float Opposition = 0.0f;
	UPROPERTY()
	float GreenTide = 0.0f;
	UPROPERTY()
	FWindwardGameResult Result;
	UPROPERTY()
	TArray<FWindwardPromise> Promises;
	UPROPERTY()
	bool bChoosingPromises = false;
	/** No more promises in this game. */
	UPROPERTY()
	bool bTermStarted = false;
	/** Months so far with a blackout that counts for the "No blackouts" promise: not one caused by the boiler failure. */
	int32 PromiseBlackoutMonths = 0;
	/** The same for the month being played. */
	bool bMonthPromiseBlackout = false;
	/** AverageBillPercent of the last 12 months, oldest first. -1 for a month without homes. */
	TArray<float> BillMonths;
	/** Districts where building started on wind, solar or a battery, also if it is gone again. */
	TSet<int32> DistrictsWithNewPower;

	/** Cards still to answer. The first one is on screen. */
	UPROPERTY()
	TArray<FWindwardCard> EventQueue;
	/** Ids of the investor offers the player accepted, and of those whose claim the player checked. */
	UPROPERTY()
	TArray<FName> AcceptedOffers;
	UPROPERTY()
	TArray<FName> CheckedOffers;
	UPROPERTY()
	TArray<FWindwardActiveEvent> ActiveEvents;
	/** See SetEventChoices. */
	TMap<FName, int32> EventChoices;
	bool bPickLastButton = false;
	UPROPERTY()
	TArray<FWindwardNoteEntry> Notes;
	/** How many of Notes the player has closed. The next one is on screen. */
	UPROPERTY()
	int32 NotesClosed = 0;
	/** Hour the flood defences are finished. -1 = not bought. */
	UPROPERTY()
	int64 DefencesReadyAtHour = -1;
	/** See HasFlooded. */
	UPROPERTY()
	bool bFlooded = false;
	/** True while a run that must not stop at cards moves the clock: economy tests and -unattended. */
	bool bAnswerEvents = false;

	UPROPERTY()
	bool bRetrainingOpen = false;
	UPROPERTY()
	int32 Retrained = 0;

	UPROPERTY()
	FWindwardLedger CurrentLedger;
	/** Finished months, oldest first, at most LedgerMonthsKept. */
	UPROPERTY()
	TArray<FWindwardLedger> LedgerHistory;
	TArray<bool> BlackoutMonths;

	struct FCleanMonth
	{
		float CleanKWh = 0.0f;
		float UsedKWh = 0.0f;
	};
	/** The last 12 full months of power, oldest first. */
	TArray<FCleanMonth> CleanMonths;
	TSet<FName> SaidFlags;

	// Month-to-date accumulators (kWh, tonnes), already scaled to a calendar month by MonthScale()
	float MonthDemandKWh = 0.0f;
	float MonthUsedKWh = 0.0f;
	float MonthCleanKWh = 0.0f;
	float MonthCoalKWh = 0.0f;
	float MonthSoldKWh = 0.0f;
	/** Coins earned from electricity, each hour at the price of that hour. */
	float MonthSales = 0.0f;
	float MonthCoalCO2 = 0.0f;
	int32 MonthBlackoutHours = 0;
	float BaselineCO2PerYear = 0.0f;
	float CO2Committed = 0.0f;
	float LastMonthCleanPercent = 0.0f;
	float LastMonthCO2Rate = 0.0f;
	float CoalReferenceCO2PerMWh = 1.0f;
	int32 HomesInMarketRing = 0;
	EWindwardWind TodayWind = EWindwardWind::Medium;

	// Wind direction and this month's smoke plume.
	float TodayWindTowardDegrees = 180.0f;
	FVector2D MonthWindSum = FVector2D::ZeroVector;
	float MonthWindFactorSum = 0.0f;
	int32 MonthWindDays = 0;
	FVector2D PlumeDir = FVector2D(-1.0f, 0.0f);
	float PlumePush = 1.0f;
	void UpdatePlumeFromMonth();
	void PlumeMultipliers(float& Down, float& Up, float& Strength) const;
};

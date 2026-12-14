#pragma once

#include "CoreMinimal.h"

class AActor;
class UMaterialInterface;
class UWindwardBuildingData;
class UWorld;

/**
 * Low-poly placeholder models built from the engine's basic shapes (cube, cylinder, cone, sphere),
 * one design per building type: houses with gable roofs, flat blocks, workshops and factories with
 * chimneys, town hall, school, clinic, market stalls, park trees, coal plant with cooling towers,
 * solar panel rows, wind turbines with spinning blades, battery containers.
 *
 * The model is built in the building's own frame (front facing +X, footprint = Data->Footprint) and
 * the actor is turned by Yaw. Parts that show the building's state (run-down, closed) carry the
 * component tag "Body" so the simulation can recolour them.
 * Replaced by real art as soon as a building's Data Asset has a Mesh.
 */
namespace WindwardPlaceholderArt
{
	/** Component tag on the parts tinted by the building's state. */
	extern const FName BodyTag;

	/** Scene components marking where chimney smoke / cooling-tower steam leaves the model. */
	extern const FName SmokeTag;
	extern const FName SteamTag;

	/** The colour a "Body" part was built with (to restore it after a state tint). */
	bool GetBodyColor(const class UActorComponent* Component, FLinearColor& OutColor);

	AActor* Spawn(UWorld* World, const UWindwardBuildingData* Data, const FVector& GroundCenter, float Yaw, float TileSize,
		int32 VariationSeed, UMaterialInterface* FlatMaterial);
}

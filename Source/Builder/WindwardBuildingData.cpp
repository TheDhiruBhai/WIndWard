#include "WindwardBuildingData.h"

EWindwardCategory UWindwardBuildingData::GetCategory() const
{
	switch (Role)
	{
	case EWindwardRole::Home:      return EWindwardCategory::Home;
	case EWindwardRole::Industry:  return EWindwardCategory::Industry;
	case EWindwardRole::Service:
	case EWindwardRole::Market:    return EWindwardCategory::TownService;
	case EWindwardRole::Park:      return EWindwardCategory::Park;
	case EWindwardRole::CoalPlant: return EWindwardCategory::FossilPower;
	default:                       return EWindwardCategory::CleanPower;
	}
}

FLinearColor UWindwardBuildingData::GetCategoryColor() const
{
	// Clean power gets one colour per kind, so solar, wind and batteries read apart on the map.
	switch (Role)
	{
	case EWindwardRole::Home:      return FLinearColor::FromSRGBColor(FColor(0xFF, 0xD1, 0x66));
	case EWindwardRole::Industry:  return FLinearColor::FromSRGBColor(FColor(0xFF, 0x8C, 0x5A));
	case EWindwardRole::Service:   return FLinearColor::FromSRGBColor(FColor(0x7C, 0xB8, 0xFF));
	case EWindwardRole::Market:    return FLinearColor::FromSRGBColor(FColor(0xC0, 0x9C, 0xFF));
	case EWindwardRole::Park:      return FLinearColor::FromSRGBColor(FColor(0x6F, 0xC8, 0x5A));
	case EWindwardRole::CoalPlant: return FLinearColor::FromSRGBColor(FColor(0x5A, 0x4A, 0x46));
	case EWindwardRole::Solar:     return FLinearColor::FromSRGBColor(FColor(0x2F, 0x5F, 0xD0));
	case EWindwardRole::Wind:      return FLinearColor::FromSRGBColor(FColor(0x56, 0xE0, 0xC4));
	case EWindwardRole::Battery:   return FLinearColor::FromSRGBColor(FColor(0xE0, 0x5C, 0xC8));
	default:                       return FLinearColor::FromSRGBColor(FColor(0xDD, 0xDD, 0xDD));
	}
}

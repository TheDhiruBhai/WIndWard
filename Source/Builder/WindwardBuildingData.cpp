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
	switch (GetCategory())
	{
	case EWindwardCategory::Home:        return FLinearColor::FromSRGBColor(FColor(0xFF, 0xD1, 0x66));
	case EWindwardCategory::Industry:    return FLinearColor::FromSRGBColor(FColor(0xFF, 0x8C, 0x5A));
	case EWindwardCategory::TownService: return FLinearColor::FromSRGBColor(FColor(0x7C, 0xB8, 0xFF));
	case EWindwardCategory::FossilPower: return FLinearColor::FromSRGBColor(FColor(0xFF, 0x5A, 0x5A));
	case EWindwardCategory::Park:        return FLinearColor::FromSRGBColor(FColor(0x8F, 0xDC, 0x7A));
	default:                             return FLinearColor::FromSRGBColor(FColor(0x56, 0xE0, 0xC4));
	}
}

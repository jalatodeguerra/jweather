// Copyright JWeather. All Rights Reserved.

#include "Time/JWeatherCalendarTypes.h"

namespace JWeatherCalendarConstants
{
	static constexpr int32 DaysPerYear = 365;
	static constexpr int32 SpringStartDay = 80;
	static constexpr int32 SummerStartDay = 172;
	static constexpr int32 AutumnStartDay = 265;
	static constexpr int32 WinterStartDay = 355;
	static constexpr float HoursPerDay = 24.0f;
	static constexpr float AxialTiltDegrees = 23.44f;
}

EJWeatherSeason FJWeatherCalendarDate::GetSeason(bool bSouthernHemisphere) const
{
	const int32 WrappedDay = ((DayOfYear - 1) % JWeatherCalendarConstants::DaysPerYear + JWeatherCalendarConstants::DaysPerYear)
		% JWeatherCalendarConstants::DaysPerYear + 1;

	EJWeatherSeason Season = EJWeatherSeason::Winter;
	if (WrappedDay >= JWeatherCalendarConstants::SpringStartDay && WrappedDay < JWeatherCalendarConstants::SummerStartDay)
	{
		Season = EJWeatherSeason::Spring;
	}
	else if (WrappedDay >= JWeatherCalendarConstants::SummerStartDay && WrappedDay < JWeatherCalendarConstants::AutumnStartDay)
	{
		Season = EJWeatherSeason::Summer;
	}
	else if (WrappedDay >= JWeatherCalendarConstants::AutumnStartDay && WrappedDay < JWeatherCalendarConstants::WinterStartDay)
	{
		Season = EJWeatherSeason::Autumn;
	}

	if (bSouthernHemisphere)
	{
		Season = static_cast<EJWeatherSeason>((static_cast<uint8>(Season) + 2) % 4);
	}

	return Season;
}

float FJWeatherCalendarDate::GetSolarDeclinationDegrees() const
{
	const float ClampedDay = static_cast<float>(FMath::Clamp(DayOfYear, 1, JWeatherCalendarConstants::DaysPerYear));
	const float PhaseRadians = 2.0f * PI * (ClampedDay - static_cast<float>(JWeatherCalendarConstants::SpringStartDay))
		/ static_cast<float>(JWeatherCalendarConstants::DaysPerYear);
	return JWeatherCalendarConstants::AxialTiltDegrees * FMath::Sin(PhaseRadians);
}

void FJWeatherCalendarDate::AdvanceHours(float DeltaHours)
{
	const double TotalHours = static_cast<double>(TimeOfDayHours) + static_cast<double>(DeltaHours);
	int32 DayDelta = FMath::FloorToInt(TotalHours / static_cast<double>(JWeatherCalendarConstants::HoursPerDay));
	double NewTimeOfDay = TotalHours - static_cast<double>(DayDelta) * static_cast<double>(JWeatherCalendarConstants::HoursPerDay);

	if (NewTimeOfDay < 0.0)
	{
		NewTimeOfDay += static_cast<double>(JWeatherCalendarConstants::HoursPerDay);
		--DayDelta;
	}
	else if (NewTimeOfDay >= static_cast<double>(JWeatherCalendarConstants::HoursPerDay))
	{
		NewTimeOfDay -= static_cast<double>(JWeatherCalendarConstants::HoursPerDay);
		++DayDelta;
	}

	TimeOfDayHours = FMath::Clamp(static_cast<float>(NewTimeOfDay), 0.0f, JWeatherCalendarConstants::HoursPerDay);
	if (TimeOfDayHours >= JWeatherCalendarConstants::HoursPerDay)
	{
		TimeOfDayHours = 0.0f;
		++DayDelta;
	}

	int32 ZeroBasedDay = (DayOfYear - 1) + DayDelta;
	const int32 YearDelta = FMath::FloorToInt(static_cast<double>(ZeroBasedDay) / static_cast<double>(JWeatherCalendarConstants::DaysPerYear));
	ZeroBasedDay -= YearDelta * JWeatherCalendarConstants::DaysPerYear;

	Year = FMath::Max(1, Year + YearDelta);
	DayOfYear = ZeroBasedDay + 1;
}

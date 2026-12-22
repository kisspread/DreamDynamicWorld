#pragma once
#include "CoreMinimal.h"
#include "DreamRiverFlow.h"

/** Linear foam coverage in a regular (station, cross-stream) chart, distances in metres.
 * Advects the previous coverage with a midpoint backtrace, dissipates old bubbles, then
 * injects fresh foam. SourcePerSecond has the same row-major layout as the hydraulics. */
struct DREAMWATER_API FDreamWhitewater
{
	void Reset();
	bool Advance(const FDreamRiverFlow& Field, float Length, float Width, TConstArrayView<float> SourcePerSecond, float Seconds, float Lifetime = 1.35f);
	TConstArrayView<float> Coverage() const { return Current; }
private:
	int32 Rows=0, Columns=0;
	TArray<float> Current, Next;
};

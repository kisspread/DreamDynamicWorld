#include "DreamWhitewater.h"

void FDreamWhitewater::Reset()
{
	Rows=Columns=0;
	Current.Reset();
	Next.Reset();
}

bool FDreamWhitewater::Advance(const FDreamRiverFlow& Field, float Length, float Width,
	TConstArrayView<float> SourcePerSecond, float Seconds, float Lifetime)
{
	const int32 Count = Field.Depth.Num();
	if (Field.Rows < 2 || Field.Columns < 2 || int64(Field.Rows)*Field.Columns != Count ||
		Field.Along.Num()!=Count || Field.Across.Num()!=Count || SourcePerSecond.Num()!=Count ||
		!FMath::IsFinite(Length) || !FMath::IsFinite(Width) || !FMath::IsFinite(Lifetime) ||
		!FMath::IsFinite(Seconds) || Seconds<0 || Seconds>1 || Length<=0 || Width<=0 || Lifetime<=0)
		return false;

	if (Rows!=Field.Rows || Columns!=Field.Columns)
	{
		Rows=Field.Rows;
		Columns=Field.Columns;
		Current.Init(0, Count);
		Next.SetNumUninitialized(Count);
	}
	if (!Field.bOpen) { Current.Init(0,Count); return true; }
	if (Seconds==0) return true;

	const int32 Steps=FMath::CeilToInt(Seconds*24.f);
	const float Dt=Seconds/Steps, Ds=Dt*(Rows-1)/Length, Dy=Dt*Columns/Width;
	const float Decay=FMath::Exp(-Dt/Lifetime);
	auto Read=[this](const TArray<float>& Data,float X,float Y)
	{
		if (!(X>=0 && Y>=0 && X<=Rows-1 && Y<=Columns-1)) return 0.f;
		const int32 I=FMath::Min(int32(X),Rows-2), J=FMath::Min(int32(Y),Columns-2), K=I*Columns+J;
		return FMath::Lerp(FMath::Lerp(Data[K],Data[K+1],Y-J),
			FMath::Lerp(Data[K+Columns],Data[K+Columns+1],Y-J),X-I);
	};
	for (int32 Pass=0; Pass<Steps; ++Pass)
	{
		for (int32 K=0; K<Count; ++K)
		{
			if (Field.Depth[K]<=.001f) {Next[K]=0;continue;}
			const float X=K/Columns, Y=K%Columns;
			const float M=X-.5f*Ds*Field.Along[K], N=Y-.5f*Dy*Field.Across[K];
			float Old=0;
			if (Read(Field.Depth,M,N)>.001f)
				Old=Decay*Read(Current,X-Ds*Read(Field.Along,M,N),Y-Dy*Read(Field.Across,M,N));
			const float Fresh=1.f-FMath::Exp(-FMath::Max(0.f,SourcePerSecond[K])*Dt);
			Next[K]=FMath::Lerp(Old,1.f,Fresh);
		}
		Swap(Current,Next);
	}
	return true;
}

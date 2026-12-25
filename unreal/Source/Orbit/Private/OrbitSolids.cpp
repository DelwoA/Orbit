#include "OrbitSolids.h"

#include "Engine/CollisionProfile.h"
#include "OrbitParts.h"
#include "PhysicsEngine/BodySetup.h"

UOrbitSolids::UOrbitSolids(const FObjectInitializer& Init) : Super(Init)
{
	PrimaryComponentTick.bCanEverTick = false;
	SetMobility(EComponentMobility::Static);
	SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	bHiddenInGame = true;
	CastShadow = false;
}

void UOrbitSolids::Take(TConstArrayView<orbit::Solid> Solids)
{
	Body = NewObject<UBodySetup>(this, NAME_None, RF_Transient);
	Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
	Body->bGenerateMirroredCollision = false;
	Body->AggGeom.BoxElems.Reserve(Solids.Num());
	for (const orbit::Solid& S : Solids)
	{
		FKBoxElem& B = Body->AggGeom.BoxElems.Emplace_GetRef(FMath::Max(S.half.x, 0.01f) * 200, FMath::Max(S.half.z, 0.01f) * 200, FMath::Max(S.half.y, 0.01f) * 200);
		const FTransform At(OrbitParts::Turn(S.yaw, S.pitch), OrbitMap::ToUnreal(S.at));
		B.SetTransform(At);
		Around += B.CalcAABB(FTransform::Identity, 1);            // the box knows its own place already
	}
	Body->CreatePhysicsMeshes();
}

FBoxSphereBounds UOrbitSolids::CalcBounds(const FTransform& ToWorld) const
{
	return FBoxSphereBounds(Around.IsValid ? Around : FBox(FVector::ZeroVector, FVector::ZeroVector)).TransformBy(ToWorld);
}

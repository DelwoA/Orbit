// The photo mode: the world stands still, the camera flies.
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "OrbitInput.h"
#include "OrbitSky.h"
#include "OrbitUi.h"
#include "OrbitWorld.h"
#include "UiScreen.h"
#include "UiTexts.h"
#include "UnrealClient.h"

namespace
{
constexpr double Leash = 12000;                              // the world is only loaded round the player, so the camera stays near them

class FPhoto : public FUiScreen
{
public:
	explicit FPhoto(UOrbitUi& InUi) : FUiScreen(InUi)
	{
		UWorld* World = Ui.GetWorld();
		APlayerController* Player = World->GetFirstPlayerController();
		if (!Player || !Player->PlayerCameraManager) { return; }
		if (Ui.IsTour()) { Fill(); return; }     // a tour moves the camera itself
		Eye = World->SpawnActor<ACameraActor>(Player->PlayerCameraManager->GetCameraLocation(), Player->PlayerCameraManager->GetCameraRotation());
		Home = Eye->GetActorLocation();
		Look = Eye->GetActorRotation();
		Fov = Player->PlayerCameraManager->GetFOVAngle();
		Eye->GetCameraComponent()->SetFieldOfView(Fov);
		Eye->GetCameraComponent()->SetConstraintAspectRatio(false);
		Eye->SetTickableWhenPaused(true);
		Was = Player->GetViewTarget();
		Player->SetViewTarget(Eye.Get());
		if (const AOrbitSky* Sky = AOrbitSky::Get(World)) { Hour = Sky->Hour; Weather = Sky->Weather; }
		Fill();
	}

	virtual void Closed() override
	{
		UWorld* World = Ui.GetWorld();
		if (AOrbitSky* Sky = World ? AOrbitSky::Get(World) : nullptr)
		{
			if (Sky->Weather != Weather) { Sky->SetWeather(Weather, true); }
			Sky->SetHour(Hour);
		}
		if (APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr)
		{
			Player->SetViewTarget(Was.IsValid() ? Was.Get() : Player->GetPawn());
		}
		if (Eye.IsValid()) { Eye->Destroy(); }
	}

	virtual FName Name() const override { return TEXT("Photo"); }
	virtual bool Flies() const override { return true; }
	virtual bool ShowsCursor() const override { return false; }

	virtual void Step(float Seconds) override
	{
		const FUiInput& In = Ui.Input();
		const AOrbitWorld* World = AOrbitWorld::Get(Ui.GetWorld());
		if (!Eye.IsValid()) { return; }
		// A narrow view turns more slowly, or one could not aim with it.
		const float Turn = Fov / 75;
		Look.Yaw += In.Axis(EKeys::Gamepad_RightX) * 100 * Turn * Seconds;
		Look.Pitch = FMath::Clamp(Look.Pitch + In.Axis(EKeys::Gamepad_RightY) * 70 * Turn * Seconds, -88.0, 88.0);
		const FVector2f D = In.Direction(true);
		const float Up = (In.Down(EKeys::E) ? 1 : 0) - (In.Down(EKeys::Q) ? 1 : 0) + In.Axis(EKeys::Gamepad_RightTriggerAxis) - In.Axis(EKeys::Gamepad_LeftTriggerAxis);
		const FRotationMatrix Way(FRotator(Look.Pitch, Look.Yaw, 0));
		const FVector Wish = (Way.GetUnitAxis(EAxis::X) * -D.Y + Way.GetUnitAxis(EAxis::Y) * D.X + FVector(0, 0, Up)) * (In.Down(EKeys::LeftShift) || In.Down(EKeys::Gamepad_LeftThumbstick) ? 1400 : 300);
		Speed = FMath::VInterpTo(Speed, Wish, Seconds, 9);

		FVector At = Eye->GetActorLocation(), Step = Speed * Seconds;
		const FCollisionShape Ball = FCollisionShape::MakeSphere(14);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitPhoto), false, Eye.Get());
		for (int32 Try = 0; Try < 2 && Step.SizeSquared() > 0.001; ++Try)
		{
			FHitResult Hit;
			if (!Ui.GetWorld()->SweepSingleByChannel(Hit, At, At + Step, FQuat::Identity, ECC_Camera, Ball, Params) || Hit.bStartPenetrating) { At += Step; break; }
			At += Step * FMath::Max(Hit.Time - 0.01f, 0.0f);
			Step = FVector::VectorPlaneProject(Step * (1 - Hit.Time), Hit.ImpactNormal);       // along the wall
		}
		At = Home + (At - Home).GetClampedToMaxSize(Leash);
		if (World) { At.Z = FMath::Max(At.Z, World->GroundHeight(At.X, At.Y) + 15); }
		Look.Roll = Tilt;
		Eye->SetActorLocationAndRotation(At, Look);
		Eye->GetCameraComponent()->SetFieldOfView(Fov);
		// Unreal does not move the camera of a world that stands still.
		if (APlayerController* Player = Ui.GetWorld()->GetFirstPlayerController()) { Player->UpdateCameraManager(Seconds); }
		Flash = FMath::Max(Flash - Seconds * 4, 0.0f);
	}

	virtual void Act(EUiAct What) override
	{
		if (What == EUiAct::Accept) { Take(); return; }
		if (What == EUiAct::First) { bRows = !bRows; return; }
		if (bRows && (What == EUiAct::Up || What == EUiAct::Down || What == EUiAct::Left || What == EUiAct::Right)) { Rows.Act(What); return; }
		if (What == EUiAct::Back) { Ui.Back(); }
	}
	virtual void Mouse(const FUiMouse& M) override
	{
		if (M.What == FUiMouse::EWhat::Move)
		{
			Look.Yaw += M.Moved.X * 0.09f * Fov / 75;
			Look.Pitch = FMath::Clamp(Look.Pitch - M.Moved.Y * 0.09f * Fov / 75, -88.0, 88.0);
		}
		else if (M.What == FUiMouse::EWhat::Wheel || M.What == FUiMouse::EWhat::Slide) { Fov = FMath::Clamp(Fov - M.Wheel * 2, 12.0f, 100.0f); }
		else if (M.What == FUiMouse::EWhat::Press) { Take(); }
	}
	virtual void Take(const FString& Argument) override { bRows = Argument != TEXT("clear"); }

	virtual void Paint(FUiPen& Pen) override
	{
		if (Flash > 0) { Pen.Fill(FUiBox(0, 0, Pen.Size.X, Pen.Size.Y), OrbitStyle::With(OrbitStyle::Paper, Flash * 0.5f)); Pen.Up(); }
		if (!bRows) { return; }
		Pen.Alpha = Opening();
		FUiMesh Mesh = Pen.Mesh();
		Mesh.Shade(FUiBox(0, Pen.Size.Y - 420, Pen.Size.X, 420), OrbitStyle::With(OrbitStyle::Ink, 0), OrbitStyle::With(OrbitStyle::Ink, 0.85f), false);
		Pen.Draw(Mesh);
		Pen.Up();
		const float High = Rows.Height(Pen);
		Rows.Paint(Pen, FUiBox(86, Pen.Size.Y - 116 - High, Pen.T(720), High + 2));
		Pen.Up();
		const bool bPad = Ui.Input().UsesPad();
		if (bPad)
		{
			UiKeys::Help(Pen, {104, Pen.Size.Y - 50}, {{EKeys::Gamepad_FaceButton_Bottom, TXT("photo_take", "Take the picture")}, {EKeys::Gamepad_Left2D, TXT("photo_fly", "Fly")}, {EKeys::Gamepad_LeftTrigger, TXT("photo_down", "Down")},
				{EKeys::Gamepad_RightTrigger, TXT("photo_up", "Up")}, {EKeys::Gamepad_FaceButton_Top, TXT("photo_hide", "Hide this")}, {EKeys::Gamepad_FaceButton_Right, TXT("do_back", "Back")}}, Ui.Input().Pad());
		}
		else
		{
			UiKeys::Help(Pen, {104, Pen.Size.Y - 50}, {{EKeys::Enter, TXT("photo_take", "Take the picture")}, {EKeys::W, FText::GetEmpty()}, {EKeys::A, FText::GetEmpty()}, {EKeys::S, FText::GetEmpty()}, {EKeys::D, TXT("photo_fly", "Fly")},
				{EKeys::Q, TXT("photo_down", "Down")}, {EKeys::E, TXT("photo_up", "Up")}, {EKeys::LeftShift, TXT("photo_fast", "Faster")}, {EKeys::Tab, TXT("photo_hide", "Hide this")}, {EKeys::Escape, TXT("do_back", "Back")}}, Ui.Input().Pad());
		}
	}

private:
	void Take()
	{
		if (Ui.IsTour()) { return; }
		const FString Folder = FString(FPlatformProcess::UserHomeDir()) / TEXT("Pictures/Orbit");
		if (!IFileManager::Get().MakeDirectory(*Folder, true))
		{
			Ui.Say(TXT("photo_failed", "The picture could not be saved in Pictures, Orbit."));
			return;
		}
		FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("Orbit %s.png"), *FDateTime::Now().ToString(TEXT("%Y-%m-%d %H.%M.%S.%s"))), false, false);
		Flash = 1;
		Ui.Say(TXT("photo_saved", "Saved in Pictures, Orbit"));
	}

	void Fill()
	{
		const auto Number = [this](const FText& Label, float Least, float Most, float Step, TFunction<float()> Read, TFunction<void(float)> Write, TFunction<FText(float)> Say)
		{
			FUiRow& R = Rows.Rows.AddDefaulted_GetRef();
			R.Label = Label;
			R.Least = Least;
			R.Most = Most;
			R.Step = Step;
			R.Read = MoveTemp(Read);
			R.Write = MoveTemp(Write);
			R.Say = MoveTemp(Say);
		};
		const auto Degrees = [](float V) { return FText::Format(TXT("degrees", "{0}\u00B0"), FMath::RoundToInt32(V)); };
		Number(TXT("graphics_view", "Field of view"), 12, 100, 2, [this] { return Fov; }, [this](float V) { Fov = V; }, Degrees);
		Number(TXT("photo_tilt", "Tilt"), -45, 45, 1, [this] { return Tilt; }, [this](float V) { Tilt = V; }, Degrees);
		if (AOrbitSky* Sky = AOrbitSky::Get(Ui.GetWorld()))
		{
			Number(TXT("world_time", "Time of day"), 0, 23.75f, 0.25f, [Sky] { return Sky->Hour; }, [Sky](float V) { Sky->SetHour(V); }, OrbitTexts::Clock);
			FUiRow& R = Rows.Rows.AddDefaulted_GetRef();
			R.Label = TXT("world_weather", "Weather");
			R.Names = {TXT("weather_clear", "Clear"), TXT("weather_cloudy", "Cloudy"), TXT("weather_rain", "Monsoon rain")};
			R.Get = [Sky] { return int32(Sky->Weather); };
			R.Put = [Sky](int32 To) { Sky->SetWeather(EOrbitWeather(To), true); Sky->SetHour(Sky->Hour); };
		}
	}

	TWeakObjectPtr<ACameraActor> Eye;
	TWeakObjectPtr<AActor> Was;
	FVector Home = FVector::ZeroVector, Speed = FVector::ZeroVector;
	FRotator Look = FRotator::ZeroRotator;
	float Fov = 75, Tilt = 0, Flash = 0, Hour = 12;
	EOrbitWeather Weather = EOrbitWeather::Clear;
	FUiRows Rows;
	bool bRows = true;
};
}

TSharedRef<FUiScreen> MakePhoto(UOrbitUi& Ui) { return MakeShared<FPhoto>(Ui); }

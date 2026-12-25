#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "OrbitCore/Math.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"

#include "OrbitUi.generated.h"

class AOrbitVehicle;
class FUiAtlas;
class FUiHud;
class FUiInput;
class FUiScreen;
class IOrbitUpdates;
class SOrbitUi;
class SWindow;
enum class EUiAct : uint8;
struct FSlateBrush;
struct FUiMouse;
struct FUiOptions;
struct FUiSave;
struct FUiWay;

/** Everything on the screen: title, menus, map, display, photo mode, and with them the options and the saves. It starts by itself with the game. */
UCLASS()
class ORBITUI_API UOrbitUi : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	static UOrbitUi* Get(const UObject* World);

	// ---- For the rest of the game ---------------------------------------------------------------------------------------------------------

	/** A short message at the top. */
	void Say(const FText& Message, float Seconds = 4);
	/** What somebody says, at the bottom. Not shown when the player has turned subtitles off. `Who` may be empty. */
	void Subtitle(const FText& Who, const FText& What, float Seconds = 4);

	/** Opens a screen as the console command orbit.Screen does: Title, Slots, Options, Credits, Pause, Map, Photo. None closes everything. */
	void Show(FName Screen, const FString& Argument = FString());
	/** Covers the screen, loads the world there and puts the player, or their vehicle, beside the nearest road. Metres on the map. */
	void Travel(orbit::Vec2 To, const FText& Name);

	// ---- For the parts of this module -----------------------------------------------------------------------------------------------------

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual ETickableTickType GetTickableTickType() const override { return IsTemplate() ? ETickableTickType::Never : ETickableTickType::Always; }
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual UWorld* GetTickableGameObjectWorld() const override { return GetWorld(); }

	/** A menu, the map or the photo mode is open. */
	bool IsOpen() const { return !Stack.IsEmpty(); }
	/** The screen is covered: nothing takes keys. */
	bool IsBusy() const { return bCovering; }
	/** The player walks or drives. */
	bool IsPlaying() const { return bPlaying && Stack.IsEmpty() && !bCovering; }
	bool HasGame() const { return bPlaying; }
	bool Typing() const;
	bool Flies() const;
	void Typed(TCHAR Letter);
	void Act(EUiAct What);
	void Mouse(const FUiMouse& What);
	void Back();
	/** Closes every screen and goes on playing. */
	void Resume();
	TSharedPtr<SWindow> Window() const;
	const FGeometry& ScreenGeometry() const;
	void Paint(class FUiPen& Pen);

	void NewGame(int32 Slot);
	/** A new game in an empty slot, or without one, at this place. */
	void StartAt(orbit::Vec2 At, const FText& Name);
	void Continue(int32 Slot);
	void ToTitle();
	void Quit();
	/** Before the game that runs now ends: saves it. False when it would be lost: the player hears of it, and may do the same again to end it all the same. */
	bool MayEnd();
	/** Writes the game into its slot. False when there is nothing to save. */
	bool SaveNow();
	void UseOptions();                           // after a change

	/** A mark on the maps, and the way there by road if it is wanted. */
	void SetGoal(orbit::Vec2 To, const FString& Name, bool bByRoad);
	void ClearGoal();
	const FUiWay& Way() const { return *Path; }

	/** Where the player is on the map and which way they look, in radians as Unreal's yaw. In a tour, the camera. */
	orbit::Vec2 Here() const { return HereAt; }
	float Looks() const { return Looking; }
	class AOrbitPlayer* Player() const;
	/** The vehicle that the player drives or left last. */
	AOrbitVehicle* OwnVehicle() const { return Own.Get(); }

	const FUiAtlas* Atlas() const { return bAtlas ? Map.Get() : nullptr; }
	const FSlateBrush* Sheet() const { return SheetBrush.Get(); }
	const FSlateBrush* Ground() const { return GroundBrush.Get(); }
	FUiInput& Input() const { return *Keys; }
	FUiOptions& Options() const { return *Set; }
	IOrbitUpdates* News() const { return Updates.Get(); }
	const TSet<uint32>& Found() const { return FoundPlaces; }
	int32 CurrentSlot() const { return Slot; }
	/** Seconds since the last save, or below 0. */
	double SinceSave() const { return SavedAt > 0 ? FPlatformTime::Seconds() - SavedAt : -1; }
	/** Files are read and the world is there. */
	bool IsReady() const;
	/** The program runs to take pictures: nothing opens by itself and nothing is saved. */
	bool IsTour() const { return bTour; }

private:
	friend class FUiHud;
	void Begin(UWorld& World);
	void LoadPictures();
	void FinishAtlas();
	void WatchPlayer();
	void WatchGoal(float Dt);
	void WatchPlaces();
	void WatchPictures();

	void Open(const TSharedRef<FUiScreen>& Screen);
	void CloseAll();
	void Changed();                              // a screen came or went: pause, cursor, keys
	void OpenTitle();

	/** Covers the screen, does something slow and uncovers it. */
	void Cover(const FText& Title, TFunction<void()> Then);
	void StepCover(float Dt);

	struct FSpot { FVector Ground = FVector::ZeroVector; float Yaw = 0; };
	/** Where one stands, or a vehicle, to be at this place. */
	FSpot SpotFor(orbit::Vec2 To, bool bVehicle) const;
	/** Loads the world there and finds the floor, at most a little above this height. */
	FVector Floor(const FVector& At) const;
	/** A new body for the player, without anything that happened to the old one. */
	void NewBody(const FSpot& At);
	void Start(int32 InSlot, const FUiSave* From, const orbit::Vec2* Place);
	void Restore(const FUiSave& From);
	void Snapshot(FUiSave& Into) const;
	void FindRoute();
	class APlayerController* Controller() const;

	TSharedPtr<SOrbitUi> Host;
	TSharedPtr<FUiInput> Keys;
	TSharedPtr<FUiHud> Hud;
	TSharedPtr<FUiOptions> Set;
	TSharedPtr<IOrbitUpdates> Updates;
	TArray<TSharedRef<FUiScreen>> Stack;
	TWeakObjectPtr<UWorld> In;

	TSharedPtr<FUiAtlas> Map;
	TFuture<bool> Loading;                       // valid while a worker reads the map
	bool bAtlas = false;
	UPROPERTY() TObjectPtr<class UTexture2D> SheetPicture;
	UPROPERTY() TObjectPtr<class UTexture2D> GroundPicture;
	TSharedPtr<FSlateBrush> SheetBrush, GroundBrush;

	bool bTour = false, bPlaying = false;
	bool bInPicture = false;                     // the next picture of the tour shows the interface
	int32 Slot = -1;
	double SavedAt = 0;
	bool bSaveFailed = false;                    // the last time
	bool bToldLost = false;                      // the player knows that the game would be lost
	double Played = 0;                           // seconds of this game
	float SinceWritten = 0, SinceLook = 0;
	TSharedPtr<FUiSave> Last;                    // as the player was a moment ago, to write when the program ends

	bool bCovering = false;
	float CoverNow = 0;                          // 0 clear, 1 covered
	enum class ECover : uint8 { Closing, Closed, Opening } CoverStep = ECover::Closing;
	int32 CoverFrames = 0;
	float CoverHeld = 0;                         // seconds since the place has been there
	FText CoverTitle;
	TFunction<void()> CoverThen;

	orbit::Vec2 HereAt;
	float Looking = 0;
	TWeakObjectPtr<AOrbitVehicle> Own;
	TWeakObjectPtr<class ACameraActor> TitleEye;
	TSet<uint32> FoundPlaces;

	TSharedPtr<FUiWay> Path;
};

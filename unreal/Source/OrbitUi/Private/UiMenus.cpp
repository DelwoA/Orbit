// The title, the pause menu, the list of saved games and the credits.
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "OrbitMap.h"
#include "OrbitUi.h"
#include "OrbitUpdates.h"
#include "UiSaves.h"
#include "UiScreen.h"
#include "UiTexts.h"

namespace
{
FString OwnVersion()
{
	FString V;
	GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), V, GGameIni);
	return V;
}

FText Ago(const FDateTime& Then)
{
	const FTimespan T = FDateTime::UtcNow() - Then;
	if (T.GetTotalMinutes() < 2) { return TXT("ago_now", "saved just now"); }
	if (T.GetTotalHours() < 1) { return FText::Format(TXT("ago_minutes", "saved {0} minutes ago"), int32(T.GetTotalMinutes())); }
	if (T.GetTotalHours() < 36) { return FText::Format(TXT("ago_hours", "saved {0}|plural(one=1 hour,other={0} hours) ago"), FMath::Max(1, int32(T.GetTotalHours()))); }
	return FText::Format(TXT("ago_days", "saved {0} days ago"), FMath::RoundToInt32(T.GetTotalDays()));
}

/** Two rows about a new version, when there is one: get it, or not now. */
void AddUpdate(TArray<FUiRow>& To, UOrbitUi& Ui)
{
	IOrbitUpdates* News = Ui.News();
	if (!News || News->State() == EOrbitUpdate::Off || News->State() == EOrbitUpdate::Current) { return; }
	const FText Version = FText::FromString(News->Version());
	FUiRow R;
	R.bGap = true;
	R.Hint = News->Note();
	// To install it ends the game, so a game that would be lost is asked about first, as with Quit.
	R.Press = [News, &Ui] { if (News->State() != EOrbitUpdate::Ready || Ui.MayEnd()) { News->Act(); } };
	switch (News->State())
	{
	case EOrbitUpdate::Found:
		R.Label = News->Megabytes() > 0 ? FText::Format(TXT("update_found_size", "Get version {0} ({1} MB)"), Version, News->Megabytes()) : FText::Format(TXT("update_found", "Get version {0}"), Version);
		break;
	case EOrbitUpdate::Loading: R.Label = FText::Format(TXT("update_loading", "Loading version {0}: {1} %"), Version, FMath::RoundToInt32(News->Percent())); R.bOff = true; break;
	case EOrbitUpdate::Ready: R.Label = FText::Format(TXT("update_ready", "Install version {0} and restart"), Version); break;
	default: R.Label = TXT("update_failed", "Try the update again"); break;
	}
	To.Add(MoveTemp(R));
	if (!News->MayWait()) { return; }
	FUiRow& Later = To.AddDefaulted_GetRef();
	Later.Label = TXT("update_later", "Not now");
	Later.Hint = TXT("update_later_hint", "Orbit asks again the next time it starts.");
	Later.Press = [News] { News->Later(); };
}

/** The menus with big rows: they only differ in their rows. */
class FBigMenu : public FUiScreen
{
public:
	explicit FBigMenu(UOrbitUi& InUi) : FUiScreen(InUi) { Rows.bBig = true; }

	virtual void Act(EUiAct What) override
	{
		if (!Rows.Act(What) && What == EUiAct::Back) { Leave(); }
	}
	virtual void Mouse(const FUiMouse& M) override { Rows.Mouse(M); }

protected:
	virtual void Fill() = 0;
	virtual void Leave() { Ui.Back(); }

	void PaintRows(FUiPen& Pen, const FUiBox& Box)
	{
		// Anew each frame: an update, a save or the language may have changed a row.
		Rows.Rows.Reset();
		Fill();
		Rows.Paint(Pen, Box);
		Pen.Up();
		const float Left = Box.At.X + Pen.T(18), Down = Pen.Size.Y - 64;
		if (const FUiRow* R = Rows.Chosen(); R && !R->Hint.IsEmpty())
		{
			Pen.Text({Left, Down - Pen.T(52)}, R->Hint, FUiType{EUiFont::Text, 22, OrbitStyle::Paper}.WithHalo(2), EUiAlign::Left, Pen.Size.X * 0.7f);
		}
		TArray<UiKeys::FHelp> Help{{UiKeys::For(EUiAct::Accept, Ui.Input().UsesPad()), TXT("do_choose", "Choose")}};
		More(Help);
		UiKeys::Help(Pen, {Left, Down}, Help, Ui.Input().Pad());
	}
	virtual void More(TArray<UiKeys::FHelp>& Help) { Help.Add({UiKeys::For(EUiAct::Back, Ui.Input().UsesPad()), TXT("do_back", "Back")}); }

	void Row(const FText& Label, TFunction<void()> Press, const FText& Hint = FText())
	{
		FUiRow R;
		R.Label = Label;
		R.Press = MoveTemp(Press);
		R.Hint = Hint;
		Rows.Rows.Add(MoveTemp(R));
	}
	FUiRows Rows;
};

FText Describe(const FUiSave& S)
{
	return FText::Format(TXT("save_line", "{0}, {1}. {2} places found, {3}."), FText::FromString(S.Area), OrbitTexts::Clock(S.Hour), S.Found.Num(), Ago(S.Written));
}

// ---- Title -------------------------------------------------------------------------------------------------------------------------------

class FTitle : public FBigMenu
{
public:
	explicit FTitle(UOrbitUi& InUi) : FBigMenu(InUi) { Look(); }
	virtual FName Name() const override { return TEXT("Title"); }
	virtual bool Pauses() const override { return false; }
	virtual void Leave() override {}
	virtual void Act(EUiAct What) override { if (Ui.IsReady()) { FBigMenu::Act(What); } }
	virtual void Mouse(const FUiMouse& M) override { if (Ui.IsReady()) { FBigMenu::Mouse(M); } }
	virtual void Step(float Seconds) override
	{
		// Another screen was on top of this one, where the player may have deleted a game.
		if (GFrameCounter > Stepped + 1) { Look(); }
		Stepped = GFrameCounter;
		// The place appears when all of it is there.
		if (Ui.IsReady() || Ui.IsTour()) { Clear = FMath::Min(Clear + Seconds / 1.2f, 1.0f); }
	}

	virtual void Paint(FUiPen& Pen) override
	{
		if (Clear < 1) { Pen.Fill(FUiBox(0, 0, Pen.Size.X, Pen.Size.Y), OrbitStyle::With(OrbitStyle::Ink, 1 - FMath::SmoothStep(0.0f, 1.0f, Clear))); Pen.Up(); }
		FUiBox Box = PaintSide(Pen, FText::GetEmpty(), 1);
		Pen.Text({Box.At.X + Pen.T(18), 268}, FString(TEXT("Orbit")), {EUiFont::Heavy, 168 / Pen.TextSize, OrbitStyle::Paper});
		Box.At.Y += 62;
		Box.Size.Y -= 62;
		if (Clear > 0) { PaintRows(Pen, Box); }
		else { Pen.Text({Box.At.X + Pen.T(18), Box.At.Y + Pen.T(30)}, TXT("title_loading", "Loading the map"), {EUiFont::Text, 24, OrbitStyle::Faded}); }
		Pen.Text({Pen.Size.X - 64, Pen.Size.Y - 64}, OwnVersion(), FUiType{EUiFont::Text, 20, OrbitStyle::Paper}.WithHalo(2), EUiAlign::Right);
	}

private:
	virtual void Fill() override
	{
		if (Last) { Row(TXT("title_continue", "Continue"), [this] { Ui.Continue(Newest); }, Describe(*Last)); }
		Row(TXT("title_new", "New game"), [this]
		{
			for (int32 i = 0; i < OrbitSaves::Slots; ++i) { if (OrbitSaves::IsFree(OrbitSaves::Path(i))) { Ui.NewGame(i); return; } }
			Ui.Show(TEXT("Slots"), TEXT("new"));
		}, TXT("title_new_hint", "Start on foot at the clock tower of Piliyandala."));
		if (Last) { Row(TXT("title_load", "Saved games"), [this] { Ui.Show(TEXT("Slots")); }); }
		Row(TXT("title_map", "Map"), [this] { Ui.Show(TEXT("Map")); }, TXT("title_map_hint", "Look round, search, and start anywhere."));
		Row(TXT("title_options", "Options"), [this] { Ui.Show(TEXT("Options")); });
		Row(TXT("title_credits", "Credits"), [this] { Ui.Show(TEXT("Credits")); });
		Row(TXT("title_quit", "Quit"), [this] { Ui.Quit(); });
		AddUpdate(Rows.Rows, Ui);
	}
	virtual void More(TArray<UiKeys::FHelp>&) override {}

	void Look()
	{
		Newest = OrbitSaves::Newest();
		Last = Newest >= 0 ? OrbitSaves::Read(OrbitSaves::Path(Newest)) : TOptional<FUiSave>();
	}

	int32 Newest = -1;
	TOptional<FUiSave> Last;
	uint64 Stepped = 0;
	float Clear = 0;
};

// ---- Pause -------------------------------------------------------------------------------------------------------------------------------

class FPause : public FBigMenu
{
public:
	using FBigMenu::FBigMenu;
	virtual FName Name() const override { return TEXT("Pause"); }
	virtual void Paint(FUiPen& Pen) override { PaintRows(Pen, PaintSide(Pen, TXT("pause_title", "Paused"), Opening())); }

private:
	virtual void Fill() override
	{
		Row(TXT("pause_resume", "Go on"), [this] { Ui.Resume(); }, Saved());
		Row(TXT("title_map", "Map"), [this] { Ui.Show(TEXT("Map")); });
		Row(TXT("pause_photo", "Take a photo"), [this] { Ui.Show(TEXT("Photo")); });
		Row(TXT("title_options", "Options"), [this] { Ui.Show(TEXT("Options")); });
		Row(TXT("title_load", "Saved games"), [this] { Ui.Show(TEXT("Slots")); });
		const FText Kept = Ui.CurrentSlot() >= 0 ? TXT("pause_to_title_hint", "Your game is saved first.") : TXT("pause_unsaved_hint", "This game is not saved.");
		Row(TXT("pause_to_title", "Back to the title"), [this] { Ui.ToTitle(); }, Kept);
		Row(TXT("title_quit", "Quit"), [this] { Ui.Quit(); }, Kept);
		AddUpdate(Rows.Rows, Ui);
	}
	FText Saved() const
	{
		return Ui.CurrentSlot() >= 0 && Ui.SinceSave() >= 0 ? FText::Format(TXT("pause_saved", "Saved in slot {0}."), Ui.CurrentSlot() + 1) : FText::GetEmpty();
	}
};

// ---- Saved games -------------------------------------------------------------------------------------------------------------------------

class FSlots : public FBigMenu
{
public:
	explicit FSlots(UOrbitUi& InUi) : FBigMenu(InUi) { Read(); }
	virtual FName Name() const override { return TEXT("Slots"); }
	virtual void Take(const FString& Argument) override { bNew = Argument == TEXT("new"); }
	virtual void Paint(FUiPen& Pen) override { PaintRows(Pen, PaintSide(Pen, bNew ? TXT("slots_new", "Which game to replace?") : TXT("title_load", "Saved games"), Opening(), 760)); }
	virtual void Act(EUiAct What) override
	{
		if (What == EUiAct::Second && IsTaken(Rows.At))
		{
			// It would be written again at the next save.
			if (Rows.At == Ui.CurrentSlot()) { Ui.Say(TXT("slots_running", "This is the game you are playing.")); }
			else if (Remove == Rows.At)
			{
				OrbitSaves::Delete(Rows.At);
				Read();
				Remove = -1;
			}
			else { Remove = Rows.At; Replace = -1; }
			return;
		}
		if (What == EUiAct::Up || What == EUiAct::Down) { Remove = Replace = -1; }
		FBigMenu::Act(What);
	}

private:
	void Read()
	{
		for (int32 i = 0; i < OrbitSaves::Slots; ++i)
		{
			Games[i] = OrbitSaves::Read(OrbitSaves::Path(i));
			bFree[i] = OrbitSaves::IsFree(OrbitSaves::Path(i));
		}
	}
	bool IsTaken(int32 i) const { return i >= 0 && i < OrbitSaves::Slots && !bFree[i]; }
	virtual void Fill() override
	{
		for (int32 i = 0; i < OrbitSaves::Slots; ++i)
		{
			const TOptional<FUiSave>& G = Games[i];
			const FText Area = G ? FText::FromString(G->Area) : bFree[i] ? TXT("slots_empty", "Empty") : TXT("slots_unread", "Cannot be read");
			FUiRow R;
			R.Label = Remove == i ? TXT("slots_sure_delete", "Press again to delete it") : Replace == i ? TXT("slots_sure_replace", "Press again to replace it")
				: FText::Format(TXT("slots_row", "{0}  {1}"), i + 1, Area);
			R.Hint = G ? Describe(*G) : bFree[i] ? TXT("slots_empty_hint", "A new game starts here.")
				: TXT("slots_unread_hint", "This game may be from a newer version of Orbit. A new game would replace it.");
			R.Press = [this, i]
			{
				if (bFree[i]) { Ui.NewGame(i); }
				else if (!bNew && Games[i]) { Ui.Continue(i); }
				else if (Replace == i) { Ui.NewGame(i); }
				else { Replace = i; Remove = -1; }
			};
			Rows.Rows.Add(MoveTemp(R));
		}
	}
	virtual void More(TArray<UiKeys::FHelp>& Help) override
	{
		if (IsTaken(Rows.At) && Rows.At != Ui.CurrentSlot()) { Help.Add({UiKeys::For(EUiAct::Second, Ui.Input().UsesPad()), TXT("do_delete", "Delete")}); }
		FBigMenu::More(Help);
	}

	TOptional<FUiSave> Games[OrbitSaves::Slots];
	bool bFree[OrbitSaves::Slots] = {};
	bool bNew = false;
	int32 Remove = -1, Replace = -1;
};

// ---- Credits -----------------------------------------------------------------------------------------------------------------------------

class FCredits : public FUiScreen
{
public:
	explicit FCredits(UOrbitUi& InUi) : FUiScreen(InUi)
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *FPaths::Combine(OrbitMap::Folder(), TEXT("ui/credits.txt")));
		Text.ParseIntoArrayLines(Lines, false);
	}
	virtual FName Name() const override { return TEXT("Credits"); }

	virtual void Paint(FUiPen& Pen) override
	{
		const FUiBox Side = PaintSide(Pen, TXT("title_credits", "Credits"), Opening(), 1100, true);
		const FUiBox Box(Side.At.X + Pen.T(18), Side.At.Y, FMath::Min(Side.Size.X, Pen.Size.X - 220), Side.Size.Y);
		Pen.Clip(Box);
		float Y = Box.At.Y - Scroll;
		for (const FString& L : Lines)
		{
			const bool bHead = L.StartsWith(TEXT("# "));
			const FUiType Type = bHead ? FUiType{EUiFont::Title, 32, OrbitStyle::Paper} : FUiType{EUiFont::Text, 21, OrbitStyle::With(OrbitStyle::Paper, 0.86f)};
			if (L.IsEmpty()) { Y += Pen.T(16); continue; }
			Y += Pen.Paragraph({Box.At.X, Y}, Box.Size.X, bHead ? L.Mid(2) : L, Type, 1.45f, Y > Box.At.Y - 400 && Y < Box.Bottom());
		}
		Pen.Unclip();
		Most = FMath::Max(Y + Scroll - Box.Bottom(), 0.0f);
		Scroll = FMath::Clamp(Scroll, 0.0f, Most);
		Pen.ScrollBar(Box, Box.Size.Y + Most, Scroll);
		const bool bPad = Ui.Input().UsesPad();
		UiKeys::Help(Pen, {Box.At.X, Pen.Size.Y - 64}, {{bPad ? EKeys::Gamepad_DPad_Down : EKeys::Down, TXT("do_further", "Further down")}, {UiKeys::For(EUiAct::Back, bPad), TXT("do_back", "Back")}}, Ui.Input().Pad());
	}
	virtual void Step(float Seconds) override { Scroll += Ui.Input().Direction().Y * Seconds * 900; }
	virtual void Act(EUiAct What) override { if (What == EUiAct::Back || What == EUiAct::Accept) { Ui.Back(); } }
	virtual void Mouse(const FUiMouse& M) override
	{
		if (M.What == FUiMouse::EWhat::Slide) { Scroll -= M.Moved.Y; }
		else if (M.What == FUiMouse::EWhat::Wheel) { Scroll -= M.Wheel * 90; }
	}

private:
	TArray<FString> Lines;
	float Scroll = 0, Most = 0;
};
}

TSharedRef<FUiScreen> MakeTitle(UOrbitUi& Ui) { return MakeShared<FTitle>(Ui); }
TSharedRef<FUiScreen> MakePause(UOrbitUi& Ui) { return MakeShared<FPause>(Ui); }
TSharedRef<FUiScreen> MakeSlots(UOrbitUi& Ui) { return MakeShared<FSlots>(Ui); }
TSharedRef<FUiScreen> MakeCredits(UOrbitUi& Ui) { return MakeShared<FCredits>(Ui); }

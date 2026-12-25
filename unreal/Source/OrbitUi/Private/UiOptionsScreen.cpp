// The options, in six pages.
#include "GameFramework/GameUserSettings.h"
#include "OrbitInput.h"
#include "OrbitSky.h"
#include "OrbitUi.h"
#include "UiOptions.h"
#include "UiScreen.h"
#include "UiTexts.h"

namespace
{
FText Percent(float V) { return FText::Format(TXT("percent", "{0} %"), FMath::RoundToInt32(V * 100)); }

class FOptionsScreen : public FUiScreen
{
	enum class EPage : uint8 { Graphics, Sound, Controls, Keys, Game, World, Count };

public:
	explicit FOptionsScreen(UOrbitUi& InUi) : FUiScreen(InUi), Set(InUi.Options()) { Fill(); }
	virtual FName Name() const override { return TEXT("Options"); }
	virtual void Take(const FString& Argument) override
	{
		if (Argument.IsNumeric()) { Turn(FCString::Atoi(*Argument)); }
	}
	virtual void Closed() override { if (!Ui.IsTour()) { Set.Save(); } }

	virtual void Paint(FUiPen& Pen) override
	{
		if (bStale) { bStale = false; Fill(); }
		const FUiBox Side = PaintSide(Pen, TXT("title_options", "Options"), Opening(), 1060, true);
		const float Pad = Pen.T(18), Left = Side.At.X + Pad;
		// Side by side in every language and size.
		FString Names;
		for (int32 i = 0; i < int32(EPage::Count); ++i) { Names += PageName(EPage(i)).ToString(); }
		const float Gaps = Pen.T(38) * (int32(EPage::Count) - 1);
		const FUiType Tab = Pen.Fitted(Names, {EUiFont::Title, 32}, Pen.Size.X - Left * 2 - Gaps, 0.5f);
		float X = Left;
		for (int32 i = 0; i < int32(EPage::Count); ++i)
		{
			const FString Name = PageName(EPage(i)).ToString();
			const bool bOn = i == int32(Page);
			const float Wide = Pen.Text({X, Side.At.Y + Pen.T(8)}, Name, Tab.With(OrbitStyle::With(OrbitStyle::Paper, bOn ? 1 : 0.72f)));
			if (bOn) { Pen.Fill(FUiBox(X, Side.At.Y + Pen.T(20), Wide, 4), OrbitStyle::Plate, 2); }
			Tabs[i] = FUiBox(X - 14, Side.At.Y - Pen.T(34), Wide + 28, Pen.T(64));
			X += Wide + Pen.T(38);
		}
		const FUiBox Box(Side.At.X, Side.At.Y + Pen.T(56), FMath::Min(Pen.T(980), Pen.Size.X - 220), Pen.Size.Y - Side.At.Y - Pen.T(56) - Pen.T(150));
		if (Page == EPage::Keys) { PaintKeys(Pen, FUiBox(Left, Box.At.Y, Pen.Size.X - Left - 100, Box.Size.Y)); }
		else
		{
			Rows.Paint(Pen, Box);
			Pen.Up();
			if (const FUiRow* R = Rows.Chosen(); R && !R->Hint.IsEmpty())
			{
				Pen.Paragraph({Left, Pen.Size.Y - 64 - Pen.T(84)}, Box.Size.X, R->Hint.ToString(), {EUiFont::Text, 20, OrbitStyle::With(OrbitStyle::Paper, 0.86f)}, 1.35f);
			}
		}
		const bool bPad = Ui.Input().UsesPad();
		TArray<UiKeys::FHelp> Help{{UiKeys::For(EUiAct::Before, bPad), FText::GetEmpty()}, {UiKeys::For(EUiAct::After, bPad), TXT("do_page", "Other page")}};
		if (Page != EPage::Keys) { Help.Add({bPad ? EKeys::Gamepad_DPad_Right : EKeys::Right, TXT("do_change", "Change")}); }
		Help.Add({UiKeys::For(EUiAct::Back, bPad), TXT("do_back", "Back")});
		UiKeys::Help(Pen, {Left, Pen.Size.Y - 50}, Help, Ui.Input().Pad());
	}

	virtual void Act(EUiAct What) override
	{
		if (What == EUiAct::Before) { Turn((int32(Page) + int32(EPage::Count) - 1) % int32(EPage::Count)); }
		else if (What == EUiAct::After) { Turn((int32(Page) + 1) % int32(EPage::Count)); }
		else if (!(Page != EPage::Keys && Rows.Act(What)) && What == EUiAct::Back) { Ui.Back(); }
	}
	virtual void Mouse(const FUiMouse& M) override
	{
		if (M.What == FUiMouse::EWhat::Press)
		{
			for (int32 i = 0; i < int32(EPage::Count); ++i) { if (Tabs[i].Holds(M.At)) { Turn(i); return; } }
		}
		if (Page != EPage::Keys) { Rows.Mouse(M); }
	}

private:
	static FText PageName(EPage P)
	{
		switch (P)
		{
		case EPage::Graphics: return TXT("page_graphics", "Graphics");
		case EPage::Sound: return TXT("page_sound", "Sound");
		case EPage::Controls: return TXT("page_controls", "Controls");
		case EPage::Keys: return TXT("page_keys", "Keys");
		case EPage::Game: return TXT("page_game", "Language and text");
		default: return TXT("page_world", "World");
		}
	}
	void Turn(int32 To)
	{
		Page = EPage(FMath::Clamp(To, 0, int32(EPage::Count) - 1));
		Rows = {};
		Fill();
	}

	// ---- Rows --------------------------------------------------------------------------------------------------------------------------

	FUiRow& Choice(const FText& Label, TArray<FText> Names, TFunction<int32()> Get, TFunction<void(int32)> Put, const FText& Hint = FText())
	{
		FUiRow& R = Rows.Rows.AddDefaulted_GetRef();
		R.Label = Label;
		R.Hint = Hint;
		R.Names = MoveTemp(Names);
		R.Get = MoveTemp(Get);
		R.Put = [this, Do = MoveTemp(Put)](int32 To) { Do(To); Ui.UseOptions(); };
		return R;
	}
	FUiRow& Switch(const FText& Label, bool& Value, const FText& Hint = FText())
	{
		return Choice(Label, {TXT("off", "Off"), TXT("on", "On")}, [&Value] { return Value ? 1 : 0; }, [&Value](int32 To) { Value = To == 1; }, Hint);
	}
	FUiRow& Number(const FText& Label, float& Value, float Least, float Most, float Step, TFunction<FText(float)> Say = Percent, const FText& Hint = FText())
	{
		FUiRow& R = Rows.Rows.AddDefaulted_GetRef();
		R.Label = Label;
		R.Hint = Hint;
		R.Least = Least;
		R.Most = Most;
		R.Step = Step;
		R.Read = [&Value] { return Value; };
		R.Write = [this, &Value](float To) { Value = To; Ui.UseOptions(); };
		R.Say = MoveTemp(Say);
		return R;
	}

	void Fill()
	{
		Rows.Rows.Reset();
		switch (Page)
		{
		case EPage::Graphics: FillGraphics(); break;
		case EPage::Sound:
			Number(TXT("sound_all", "Everything"), Set.Master, 0, 1, 0.05f);
			Number(TXT("sound_vehicles", "Vehicles"), Set.Vehicles, 0, 1, 0.05f, Percent, TXT("sound_vehicles_hint", "Engines, tyres and horns.")).bGap = true;
			Number(TXT("sound_effects", "Steps and things"), Set.Effects, 0, 1, 0.05f);
			Number(TXT("sound_surroundings", "Surroundings"), Set.Surroundings, 0, 1, 0.05f, Percent, TXT("sound_surroundings_hint", "Birds, rain, wind, shops and temples."));
			Number(TXT("sound_voices", "Voices"), Set.Voices, 0, 1, 0.05f);
			Number(TXT("sound_music", "Music"), Set.Music, 0, 1, 0.05f);
			break;
		case EPage::Controls:
			Number(TXT("control_mouse", "Mouse speed"), Set.MouseSpeed, 0.2f, 3, 0.1f);
			Number(TXT("control_stick", "Stick speed"), Set.StickSpeed, 0.2f, 3, 0.1f);
			Switch(TXT("control_invert", "Turn up and down round"), Set.bInvert, TXT("control_invert_hint", "Forwards looks down, as in an aeroplane."));
			Switch(TXT("control_vibration", "Vibration of the gamepad"), Set.bVibration);
			Switch(TXT("control_life", "Camera moves with the steps"), Set.bLife, TXT("control_life_hint", "Turn it off if it makes you feel sick."));
			break;
		case EPage::Game:
		{
			// Each language is called what its own readers call it.
			static const TCHAR* const Codes[] = {TEXT(""), TEXT("en"), TEXT("si"), TEXT("ta")};
			Choice(TXT("game_language", "Language"), {TXT("game_language_own", "As this Mac"), INVTEXT("English"), INVTEXT("\u0DC3\u0DD2\u0D82\u0DC4\u0DBD"), INVTEXT("\u0BA4\u0BAE\u0BBF\u0BB4\u0BCD")},
				[this] { for (int32 i = 1; i < 4; ++i) { if (Set.Language == Codes[i]) { return i; } } return 0; }, [this](int32 To) { Set.Language = Codes[To]; bStale = true; },
				TXT("game_language_hint", "The Sinhala and Tamil texts have not been checked by a person yet."));
			Number(TXT("game_text_size", "Text size"), Set.TextSize, 1, 1.5f, 0.05f);
			Switch(TXT("game_subtitles", "Subtitles"), Set.bSubtitles);
			Choice(TXT("game_small_map", "Small map"), {TXT("never", "Never"), TXT("when_needed", "When it helps"), TXT("always", "Always")}, [this] { return Set.SmallMap; }, [this](int32 To) { Set.SmallMap = To; },
				TXT("game_small_map_hint", "It helps in a vehicle, on the way to a place, and for a moment in a new street."));
			Choice(TXT("game_map_top", "Top of the small map"), {TXT("game_map_north", "North"), TXT("game_map_ahead", "Where you look")}, [this] { return Set.bMapTurns ? 1 : 0; }, [this](int32 To) { Set.bMapTurns = To == 1; });
			break;
		}
		case EPage::World: FillWorld(); break;
		default: break;
		}
	}

	void FillGraphics()
	{
		UGameUserSettings* G = FUiOptions::Graphics();
		if (!G) { return; }
		const TArray<FText> Levels{TXT("level_low", "Low"), TXT("level_medium", "Medium"), TXT("level_high", "High"), TXT("level_ultra", "Ultra")};
		TArray<FText> Presets = Levels;
		Presets.Add(TXT("level_custom", "Custom"));
		Choice(TXT("graphics_all", "Graphics"), Presets, [this] { const int32 P = FUiOptions::Preset(); return Set.bCustom || P < 0 || P > 3 ? 4 : P; }, [this](int32 To)
		{
			Set.bCustom = To == 4;
			if (To < 4) { FUiOptions::SetPreset(To); }
			bStale = true;
		}, TXT("graphics_all_hint", "Medium is made for a MacBook Air M2, High for a MacBook Pro M3 Pro. Custom shows the single settings."));
		if (Set.bCustom || FUiOptions::Preset() < 0)
		{
			using FLevels = Scalability::FQualityLevels;
			const auto Group = [&](const FText& Label, int32 FLevels::* Which, const FText& Hint = FText())
			{
				Choice(Label, Levels, [G, Which] { return FMath::Clamp(G->ScalabilityQuality.*Which, 0, 3); }, [this, G, Which](int32 To)
				{
					Set.bCustom = true;
					G->ScalabilityQuality.*Which = To;
					G->ApplyNonResolutionSettings();
				}, Hint);
			};
			FUiRow& R = Rows.Rows.AddDefaulted_GetRef();
			R.Label = TXT("graphics_scale", "Sharpness of the picture");
			R.Hint = TXT("graphics_scale_hint", "How many of the screen's dots are really drawn along each side. The rest is worked out from the pictures before. This changes the speed most.");
			R.Least = 40;
			R.Most = 100;
			R.Step = 2;
			// 0 means "as Unreal thinks best", which is how files from before the first start have it.
			R.Read = [G] { return G->ScalabilityQuality.ResolutionQuality > 0 ? G->ScalabilityQuality.ResolutionQuality : G->GetDefaultResolutionScale(); };
			R.Write = [this, G](float To) { Set.bCustom = true; G->ScalabilityQuality.ResolutionQuality = To; G->ApplyNonResolutionSettings(); };
			R.Say = [](float V) { return Percent(V / 100); };
			Group(TXT("graphics_far", "Distance"), &FLevels::ViewDistanceQuality, TXT("graphics_far_hint", "How far away small things, houses and vehicles are shown."));
			Group(TXT("graphics_light", "Bounced light"), &FLevels::GlobalIlluminationQuality);
			Group(TXT("graphics_reflections", "Reflections"), &FLevels::ReflectionQuality, TXT("graphics_reflections_hint", "In wet streets, windows and paint."));
			Group(TXT("graphics_shadows", "Shadows"), &FLevels::ShadowQuality, TXT("graphics_shadows_hint", "Also how many street lamps cast them."));
			Group(TXT("graphics_textures", "Surfaces"), &FLevels::TextureQuality, TXT("graphics_textures_hint", "Needs memory more than speed."));
			Group(TXT("graphics_plants", "Grass and plants"), &FLevels::FoliageQuality);
			Group(TXT("graphics_effects", "Sky, haze and street life"), &FLevels::EffectsQuality, TXT("graphics_effects_hint", "Also how many vehicles and people there are."));
			Group(TXT("graphics_materials", "Materials"), &FLevels::ShadingQuality);
			Group(TXT("graphics_lens", "Lens"), &FLevels::PostProcessQuality, TXT("graphics_lens_hint", "Glow, blur of far things and shade in corners."));
			Group(TXT("graphics_edges", "Smooth edges"), &FLevels::AntiAliasingQuality);
		}
		static const float Limits[] = {30, 40, 60, 120, 0};
		Choice(TXT("graphics_limit", "Most pictures a second"), {INVTEXT("30"), INVTEXT("40"), INVTEXT("60"), INVTEXT("120"), TXT("no_limit", "No limit")},
			[G] { for (int32 i = 0; i < 4; ++i) { if (FMath::IsNearlyEqual(G->GetFrameRateLimit(), Limits[i], 0.5f)) { return i; } } return 4; }, [G](int32 To) { G->SetFrameRateLimit(Limits[To]); G->ApplyNonResolutionSettings(); },
			TXT("graphics_limit_hint", "A steady 30 or 40 feels better than a number that jumps, and the Mac stays cooler.")).bGap = true;
		Choice(TXT("graphics_window", "Window"), {TXT("graphics_window_full", "Full screen"), TXT("graphics_window_own", "In a window")}, [G] { return G->GetFullscreenMode() == EWindowMode::Windowed ? 1 : 0; }, [this, G](int32 To)
		{
			const FIntPoint Desk = G->GetDesktopResolution();
			G->SetFullscreenMode(To == 1 ? EWindowMode::Windowed : EWindowMode::WindowedFullscreen);
			G->SetScreenResolution(To == 1 ? FIntPoint(Desk.X * 3 / 4, Desk.Y * 3 / 4) : Desk);
			if (!Ui.IsTour()) { G->ApplyResolutionSettings(false); G->ConfirmVideoMode(); }
		});
		Number(TXT("graphics_view", "Field of view"), Set.FieldOfView, 60, 100, 1, [](float V) { return FText::Format(TXT("degrees", "{0}\u00B0"), FMath::RoundToInt32(V)); });
		Switch(TXT("graphics_blur", "Motion blur"), Set.bMotionBlur);
		Switch(TXT("graphics_grain", "Film grain"), Set.bFilmGrain);
	}

	void FillWorld()
	{
		if (AOrbitSky* Sky = AOrbitSky::Get(Ui.GetWorld()))
		{
			Choice(TXT("world_weather", "Weather"), {TXT("weather_clear", "Clear"), TXT("weather_cloudy", "Cloudy"), TXT("weather_rain", "Monsoon rain")}, [Sky] { return int32(Sky->Weather); }, [Sky](int32 To)
			{
				Sky->SetWeather(EOrbitWeather(To), true);
				Sky->SetHour(Sky->Hour);                          // shows it now, although the world stands still
			});
			FUiRow& R = Rows.Rows.AddDefaulted_GetRef();
			R.Label = TXT("world_time", "Time of day");
			R.Least = 0;
			R.Most = 23.75f;
			R.Step = 0.25f;
			R.Read = [Sky] { return Sky->Hour; };
			R.Write = [Sky](float To) { Sky->SetHour(To); };
			R.Say = OrbitTexts::Clock;
		}
		Number(TXT("world_traffic", "Traffic"), Set.Traffic, 0, 2, 0.1f, Percent, TXT("world_traffic_hint", "More than 100 % needs a fast Mac.")).bGap = true;
		Number(TXT("world_people", "People"), Set.People, 0, 2, 0.1f, Percent, TXT("world_traffic_hint", "More than 100 % needs a fast Mac."));
	}

	// ---- The list of keys --------------------------------------------------------------------------------------------------------------

	void PaintKeys(FUiPen& Pen, const FUiBox& Box) const
	{
		const UOrbitInput* I = UOrbitInput::Get(Ui.GetWorld());
		if (!I) { return; }
		struct FLine { FText Does; const UInputAction* Action; FKey Other[4]; };
		const FLine Lines[] = {
			{TXT("keys_move", "Move, drive"), nullptr, {EKeys::W, EKeys::A, EKeys::S, EKeys::D}}, {TXT("keys_look", "Look round"), I->Look, {}}, {TXT("keys_run", "Run"), I->Run, {}},
			{TXT("keys_stroll", "Stroll"), I->Stroll, {}}, {TXT("keys_jump", "Jump, climb, handbrake"), I->Jump, {}}, {TXT("keys_use", "Get in or out, open"), I->Use, {}},
			{TXT("keys_attack", "Punch"), I->Attack, {}}, {TXT("keys_kick", "Kick"), I->Kick, {}}, {TXT("keys_guard", "Guard"), I->Guard, {}},
			{TXT("keys_horn", "Horn"), I->Horn, {}}, {TXT("keys_lights", "Lights"), I->Lights, {}}, {TXT("keys_flip", "Put a fallen vehicle upright"), I->Flip, {}},
			{TXT("keys_view", "Other camera"), I->View, {}}, {TXT("keys_map", "Map"), I->Map, {}}, {TXT("keys_pause", "Pause"), I->Pause, {}},
			{TXT("keys_photo", "Photo"), I->Photo, {}}, {TXT("keys_weather", "Other weather"), I->Weather, {}}, {TXT("keys_time", "An hour later"), I->Time, {}}};
		const float High = Pen.T(46), Wide = Box.Size.X / 2;
		const int32 Half = (UE_ARRAY_COUNT(Lines) + 1) / 2;
		for (int32 n = 0; n < UE_ARRAY_COUNT(Lines); ++n)
		{
			const FLine& L = Lines[n];
			const FVector2f At(Box.At.X + (n / Half) * Wide, Box.At.Y + High * (n % Half + 0.8f));
			FVector2f K = At;
			if (L.Action)
			{
				for (const bool bPad : {false, true})
				{
					if (const FKey Key = L.Action == I->Look && bPad ? EKeys::Gamepad_Right2D : FUiInput::KeyOf(L.Action, bPad); Key.IsValid()) { UiKeys::Paint(Pen, K, Key, Ui.Input().Pad(), 18); }
					K.X = At.X + Pen.T(130);
				}
			}
			else { for (const FKey& Key : L.Other) { K.X += UiKeys::Paint(Pen, K, Key, Ui.Input().Pad(), 18) + 4; } }
			Pen.Text({At.X + Pen.T(272), At.Y}, L.Does, {EUiFont::Text, 22, OrbitStyle::Paper}, EUiAlign::Left, Wide - Pen.T(290));
		}
	}

	FUiOptions& Set;
	EPage Page = EPage::Graphics;
	FUiRows Rows;
	FUiBox Tabs[int32(EPage::Count)];
	bool bStale = false;
};
}

TSharedRef<FUiScreen> MakeOptions(UOrbitUi& Ui) { return MakeShared<FOptionsScreen>(Ui); }

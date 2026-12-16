#include "BSAudioSettings.h"

UBSAudioSettings::UBSAudioSettings()
{
	// The engine's surface types as Tools/Audio/ue_setup_surfaces.py makes them (Config/DefaultEngine.ini names them too).
	SurfaceTypeNames = { TEXT("grass"), TEXT("dirt"), TEXT("stone"), TEXT("wood") };

	// Ground without a physical material, by name. The first match wins; nothing matching sounds as the data's fallback.
	auto Rule = [this](const TCHAR* Contains, const TCHAR* Surface)
	{
		FBSSurfaceNameRule Made;
		Made.Contains = Contains;
		Made.Surface = Surface;
		SurfaceNameRules.Add(Made);
	};
	Rule(TEXT("Wood"), TEXT("wood"));
	Rule(TEXT("Plank"), TEXT("wood"));
	Rule(TEXT("Timber"), TEXT("wood"));
	Rule(TEXT("Jetty"), TEXT("wood"));
	Rule(TEXT("Porch"), TEXT("wood"));
	Rule(TEXT("Stall"), TEXT("wood"));
	Rule(TEXT("Bridge"), TEXT("stone"));
	Rule(TEXT("Highcrown"), TEXT("stone"));
	Rule(TEXT("Stone"), TEXT("stone"));
	Rule(TEXT("Rock"), TEXT("stone"));
	Rule(TEXT("Stair"), TEXT("stone"));
	Rule(TEXT("Fountain"), TEXT("stone"));
	Rule(TEXT("Wall"), TEXT("stone"));
	Rule(TEXT("Tower"), TEXT("stone"));
	Rule(TEXT("Paving"), TEXT("stone"));
	Rule(TEXT("Grass"), TEXT("grass"));

	EmitterMaps = { TEXT("L_Zone") };
	HoofBones = { TEXT("LeftFrontFoot"), TEXT("RightFrontFoot"), TEXT("LeftHindFoot"), TEXT("RightHindFoot") };
	HorseMountIds = { TEXT("RidingHorse") };

	// The weakest takes of the first set stay silent until someone has listened (Tools/Audio/audio_map.json, weak_slots):
	// the snort was heard as "a metal golf club striking a ball", the armour as "a plastic bottle being crushed".
	MutedEvents = { TEXT("mount.snort"), TEXT("hero.armour") };
}

float& UBSAudioUserSettings::Slider(EBSAudioClass Class)
{
	switch (Class)
	{
	case EBSAudioClass::Music: return Music;
	case EBSAudioClass::Ambience: return Ambience;
	case EBSAudioClass::Effects: return Effects;
	case EBSAudioClass::Interface: return Interface;
	default: return Master;
	}
}

bool& UBSAudioUserSettings::Mute(EBSAudioClass Class)
{
	switch (Class)
	{
	case EBSAudioClass::Music: return bMuteMusic;
	case EBSAudioClass::Ambience: return bMuteAmbience;
	case EBSAudioClass::Effects: return bMuteEffects;
	case EBSAudioClass::Interface: return bMuteInterface;
	default: return bMuteMaster;
	}
}

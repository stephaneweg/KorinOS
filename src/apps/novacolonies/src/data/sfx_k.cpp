// sfx_k.cpp -- généré par tools/gen_consts.py : ne pas modifier à la main.
#include "data/sfx_k.h"

namespace SfxK {
Var MUSIC_TRACKS;
Var SOUNDS;
Var NOISY_JOBS;

static const char *const s_parts[] = {
	R"__json__({"MUSIC_TRACKS":["horizon","derive","colonie","nebuleuse","aube"],"SOUNDS":{"click":[["ui/click_002","ui/click_003"],-10.0,0.04],"tick":[["ui/tick_001","ui/tick_002"],-16.0,0.08],"open":[["ui/open_001","ui/open_002"],-12.0,0.1],"close":[["ui/close_001","ui/close_002"],-12.0,0.1],"error":[["ui/error_004","ui/error_006"],-8.0,0.3],"info":[["ui/tick_001","ui/tick_004"],-14.0,0.2],"build_done":[["ui/confirmation_001","ui/confirmation_002"],-8.0,0.3],"research":[["ui/maximize_006","ui/maximize_008"],-8.0,0.3],"quest":[["ui/confirmation_004","ui/maximize_003"],-6.0,0.5],"explore":[["scifi/computerNoise_000","scifi/computerNoise_002"],-12.0,0.5],"alarm":[["ui/error_008","ui/glitch_002"],-4.0,1.0],"pop":[["ui/drop_002","ui/drop_003","ui/pluck_001","ui/pluck_002"],-16.0,0.03],"build_start":[["scifi/impactMetal_001","scifi/impactMetal_003"],-6.0,0.15],"build_tap":[["scifi/impactMetal_000","scifi/impactMetal_002","scifi/impactMetal_004"],-20.0,0.2],"laser_small":[["scifi/laserSmall_000","scifi/laserSmall_001","scifi/laserSmall_002","scifi/laserSmall_003","scifi/laserSmall_004"],-14.0,0.045],"laser_large":[["scifi/laserLarge_000","scifi/laserLarge_001","scifi/laserLarge_002","scifi/laserLarge_003","scifi/laserLarge_004"],-12.0,0.07],"shield":[["scifi/forceField_000","scifi/forceField_001","scifi/forceField_002"],-18.0,0.08],"explosion":[["scifi/explosionCrunch_000","scifi/explosionCrunch_001","scifi/explosionCrunch_002","scifi/explosionCrunch_003","scifi/explosionCrunch_004"],-8.0,0.06],"explosion_big":[["scifi/lowFrequency_explosion_000","scifi/lowFrequency_explosion_001"],-4.0,0.2],"thruster":[["scifi/thrusterFire_000","scifi/thrusterFire_001","scifi/thrusterFire_002"],-10.0,0.25],"engine":[["scifi/spaceEngineSmall_000","scifi/spaceEngineSmall_001","scifi/spaceEngineSmall_002"],-12.0,0.4]},"NOISY_JOBS":["build","upgrade","demolish","repair","move","clear","terraform"]})__json__",
};

void load_consts ()
{
	std::string s;
	for (const char *p : s_parts) s += p;
	Var d = json_parse (s);
	MUSIC_TRACKS = d.at ("MUSIC_TRACKS");
	SOUNDS = d.at ("SOUNDS");
	NOISY_JOBS = d.at ("NOISY_JOBS");
}
}

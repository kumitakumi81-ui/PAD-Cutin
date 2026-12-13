// BF Heredity - Beeing Female NG: the player's children inherit both parents' looks, and keep the name you give them.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// How it works
//  * BFHeredity.esp holds a pool of copies of the player-baby actors of every race (Beeing Female RS patch). A copy has no
//    pre-baked FaceGen, so the game builds its head from the actor data at run time.
//  * Before each birth the race lists Beeing Female reads (StorageUtil FormList "FW.AddOn.BabyActor_FemalePlayer" /
//    "..._MalePlayer" on the race) are pointed at a free copy, so every child gets its own actor base.
//  * When the child appears, its mother / father (StorageUtil "FW.Child.Mother" / "FW.Child.Father") are read and the copy
//    gets a mix of both: hair colour, hair / eyes / brows (when the part fits the child race), face sliders, skin tone, weight.
//    The mix is rebuilt from a stored seed on every load (SKSE co-save), so it never changes.
//  * Naming: a text box (UIExtensions) when the child is born, and the rename key while looking at any Beeing Female child.
//    The name goes through FWChildActor.SetName, which writes FW.Child.Name, so it survives loading.

#include "PoolData.h"
#include <bit>
#include "MenuApi.h"
#include "BodyTex.h"

#include "Video.h"
#include "Orb.h"

namespace
{
	// ------------------------------------------------------------------ logging
	std::mutex    g_logLock;
	std::ofstream g_log;

	void OpenLog()
	{
		auto dir = SKSE::log::log_directory();
		if (!dir) {
			return;
		}
		std::filesystem::create_directories(*dir);
		g_log.open(*dir / L"BFHeredity.log", std::ios::out | std::ios::trunc);
	}

	template <class... Args>
	void Log(std::format_string<Args...> a_fmt, Args&&... a_args)
	{
		std::scoped_lock l(g_logLock);
		if (!g_log.is_open()) {
			return;
		}
		g_log << std::format(a_fmt, std::forward<Args>(a_args)...) << '\n';
		g_log.flush();
	}

	// ------------------------------------------------------------------ settings
	struct Settings
	{
		bool          inherit = true;
		bool          nameOnBirth = true;
		std::uint32_t renameKey = 0x31;  // N
		bool          useOCum = true;           // OCum Ascended: its look on her after insertion
		bool          conceptionVideo = true;   // the moment she conceives: Data/BFHeredity/Video/conception.mp4 + .wav
		bool          softAbs = true;           // while pregnant, take the abs morphs back (Skill Based Muscle's + the ones built into the body)
		float         bakedAbs = 1.0f;          // MuscleAbs / MuscleMoreAbs_v2 built into the body in BodySlide (Wonder Woman preset = 1.0)
		float         softAbsStrength = 1.0f;   // 1 = flat at the last stage
		int           childSurname = 0;         // 0.18.64: 0 none, 1 the father's last name, 2 childHouse (Beeing Female always gives " Dovahkiir")
		std::string   childHouse;               // 0.18.64: the house name for childSurname 2
		bool          soloScene = true;
		std::string   markName = "060";          // Bal's Mark: LewdMarks design (SlaveTats sections LewdMarks / LewdMarks-glow)
		float         markDays = 7.0f;           // days per stage of the curse
		bool          blush = true;              // raise SexLab Aroused exposure at those moments, so Blush When Aroused reddens her face
		bool          insertFace = true;        // her face during insertion (nervous, the moment it goes in, relief)
		bool          insertShake = true;       // camera shake + controller rumble the moment it goes in
		bool          leakAfterInsert = true;   // after a vial is poured in, some may come back out later (closed-legs walk + drip)
		float         leakChance = 0.6f;
		float         leakSeconds = 45.0f;
		bool          leakCamera = true;        // the moment it starts: third person, camera eases in low and gives a small jolt
		bool          leakReaction = true;      // the moment it starts: she stops short, flinches, glances around, a small gasp
		float         leakSlowmo = 0.35f;       // the moment it starts: time runs at this speed for half a second (1 = off)
		bool          leakTrail = true;         // wet trails flowing down the inner thighs while she leaks
		bool          condomGuard = true;       // a man wearing a TRX condom does not get Beeing Female sperm into her
		float         condomBreak = 0.03f;      // ...unless it breaks (0 = never)
		bool          condomCollect = true;     // when he takes the used condom off, what is in it goes into a DNA bottle for her
		bool          needVial = true;          // collecting takes an empty vial (immersive); without one nothing can be caught
		float         condomFreshDays = 0.5f;   // a used condom kept without a vial dries out after this many days
		float         potionVial = 0.5f;        // chance a drunk potion leaves its empty vial behind
		float         lactHours = 24.0f;        // 0.18.24: how long one injection keeps her milk flowing (not with child)
		std::uint32_t photoShoot = 28, photoCancel = 14, photoPose = 199, photoBigger = 201, photoSmaller = 209, photoShoot2 = 258;  // 0.18.46: photo mode keys (MCM)
		std::uint32_t bookKey = 0;              // 0.18.43: 血統の書
		std::uint32_t shelfKey = 0;             // 0.18.42: 種の標本棚・乳の棚
		std::uint32_t previewKey = 0;           // 0.18.32: optional key: aim at an NPC and press for a try-on child (0 = MCM only)
		float         manPace = 0.5f;           // 0.18.38: how fast the man's OStim excitement rises (1 = OStim's own)
		bool          ladiesFirst = false;      // 0.18.36: hold his climax until she has come this many times
		int           ladiesCount = 2;
		bool          sweatBridge = true;
		bool          sweatLife = true;         // 0.18.39: sweat in everyday situations (running, combat, heat, arousal...)
		float         sweatAmount = 1.0f;       // overall amount of sweat       // 0.18.37: DripSim sweat beads during / after OStim scenes
		bool          seductiveIdle = true;     // 0.18.41: seductive idles (OAR, BFH Seductive Idles) when aroused / dressed to tempt
		bool          outfitFx = true;          // 0.18.41: men react to what she wears
		bool          dangerCutin = true;       // 0.18.41: 今日は危険日 when a scene starts on her fertile days
		bool          tiredAfter = true;
		bool          sfx = true;               // 0.18.42: hand-lettered onomatopoeia in her scenes
		bool          sfxAtBody = true;         // ... at the spot on her body (else on the right)
		bool          popArt = true;            // ... and the notice pops (孕 etc.) in the same hand
		bool          reactVoice = true;        // 0.18.42: she cries out when slapped / sucked hard (SexLab voices)
		bool          tiredCam = true;          // 0.18.40: during the pose, the camera comes round to her face, then down her body        // 0.18.33: SL Too Tired To Move pose after a scene she climaxed in
		int           tiredClimax = 2;          // climaxes in one scene needed for it
		int           testFilm = 0;             // 0.18.30: MCM テスト page - which scene to play once the menu closes
		bool          shimeGame = true;         // 締めるミニゲーム in OStim scenes with penetration
		std::uint32_t shimeKey = 260;           // 0.18.52: the squeeze key (SkyUI key code: keyboard scan code, mouse 256+, pad 266+). Mouse button 5 (was Left Shift)
		bool          shimeFx = true;           // 0.18.6: heartbeat, flashes, rumble, voice, slow motion at his climax
		bool          fhuCondom = true;         // 0.18.9: Fill Her Up - nothing stays inside when he wore a condom
		bool          fhuLeak = true;           // 0.18.9: Fill Her Up - running out after a scene also empties her belly a little
		bool          askGradual = true;        // 0.18.17: the ways to ask men open little by little
		bool          recordLive = true;        // 0.18.18: 体の記録 shows her real self in the middle (the camera turns to her front)
		bool          shimeEdge = true;         // 0.18.8: climax control - near his limit she holds him back until she lets him
		int           shimeEdgeMax = 5;         // how many times he can be held back before he can't any more (0 = no limit)
		float         shimeFxStrength = 1.0f;   // 0 .. 2
		bool          hairGrowth = true;        // her hair down there grows back slowly (Cubic Hairs Renewal)
		float         hairSpeed = 1.0f;         // 1.0 = about two weeks to grow back, a month to get thick
		std::uint32_t bodyKey = 0x25;          // 体の記録 (K)
		bool          outfitGuard = false;      // NPCs left naked for no reason get dressed again
		bool          wombHud = true;           // the womb HUD (cycle, what is inside, whose child) and the floating lines
		float         hudScale = 1.0f;
		std::int32_t  hudCorner = 0;            // 0 bottom left, 1 bottom right, 2 top left, 3 top right
		bool          moodFace = true;          // flushed face when aroused
		bool          shameFace = true;         // embarrassed face and blush when seen naked
		bool          spiritAllies = true;      // Bal's Mark: Karen, Lilian and Taranis fight Molag Bal with her
		bool          fetusModel = true;        // a 3D child of the father's race inside her womb (seen through Pseudo X-Ray)
		float         fetusX = 0.0f, fetusY = -5.0f, fetusZ = -3.0f;  // from the belly bone, in her own frame (right / forward / up)
		float         fetusScale = 1.0f;
		float         fetusPitch = 0.0f, fetusYaw = 0.0f;  // degrees, turn the child inside her
		// live chaurus egg
		bool          liveEgg = true;           // the item drops at all
		float         eggSacChance = 0.15f;     // harvesting a chaurus egg sac also gives a live egg
		float         eggKillChance = 0.10f;    // a chaurus the player kills carries one
		float         eggDays = 5.0f;           // days she carries them (without Estrus Unified)
		std::int32_t  eggCount = 3;             // eggs she lays         // "collect" plays a SexLab / OStim solo scene (OStrands etc. draw it) instead of Soulgem Oven's animation
		bool          autoSpank = true;         // 0.18.54: in her scene the man spanks her now and then, without being asked
		int           spankClimaxes = 3;
		bool          spankFlow = true;         // 0.18.60: she is spanked red first (in a scene that really shows it), may ovulate, then he takes her
		int           spankFlowChance = 25;     // ...how often that happens on its own in an ordinary scene (%)
		bool          spankFlowSure = false;    // ...the red bottom always brings an egg down (else the usual chance)
		std::uint32_t bookVoiceKey = 0x22;      // 0.18.60: while reading a book, this key asks for the player's thought (0 = off)        // 0.18.54: ...he holds back until she has come this many times; then she ovulates and he asks to go bare
		bool          autoCondom = true;        // 0.18.52: before he goes inside, she has him put on her best condom
		bool          condomAsk = true;         // 0.18.52: a hard man who can't finish asks to take it off
		std::uint32_t rawKey = 0;               // 0.18.52: optional direct key to have it off (the scene menu has it too)
		std::uint32_t actKey = 259;             // 0.18.52: the scene menu (mouse button 4)
		bool          assistUndress = true;     // 0.18.51: in a collection scene he takes his top off (SOS shows)
		int           herAge = 22;              // 0.18.51: her age when the story began (18 and up)
		bool          manTraits = true;         // 0.18.51: every man has his own stamina and weak spots
		int           assistFramework = 0;      // "help him" collection: 0 = OStim if loaded else SexLab, 1 = SexLab, 2 = OStim
		bool          naturalConception = true;  // the DNA goes in as Beeing Female sperm: a child only when she ovulates (BF's own rules)
		float         testMinDays = 1.0f;        // a pregnancy test shows positive this many days after conception
		float         gentleMinHours = 6.0f, gentleMaxHours = 12.0f;  // the gentle ovulation drug works after this long
		bool          ovulationVideo = true;  // a short video in a corner window when the player starts to ovulate (Beeing Female)
		std::uint32_t videoTestKey = 0;       // plays it at once (0 = off)
		bool          hairStyle = true;
		bool          eyes = true;
		bool          faceShape = true;
		bool          skinTone = true;
		// DNA
		bool          dna = true;
		std::uint32_t collectKey = 0;  // optional hotkey (0 = only through dialogue)
		float         virility100 = 0.9f;  // Beeing Female virility (stored sperm, 0.02 - 1.0) at or above this: 100 %
		float         virility50 = 0.5f;   // at or above this: 50 %, below: 30 %
		float         fhuAmount = 1.0f;
		bool          maleOnly = true;
		bool          animations = true;      // Soulgem Oven's extraction / insertion animations
		float         collectSeconds = 8.0f;  // length of the extraction animation before the DNA drops
		float         insertSeconds = 4.0f;   // length of the insertion animation before it is in
		bool          sounds = true;          // SexLab voices during collection / insertion
		float         voiceInterval = 2.5f;
		// camera (PAD Cutin / KSAB camera work): whole body -> circle -> face -> back
		bool  camera = true;
		float insertCameraSeconds = 7.0f;  // insertion shot: behind -> front -> whole body -> face
		float insertCameraZoom = 1.0f;     // insertion camera distance (smaller = closer)
		bool  dropBottle = true;           // the collected bottle drops at the giver's feet (otherwise straight into the inventory)
		// fields read by Cutin.h
		bool  cutinPlayer = true;
		float cutinSlowMo = 0.6f;
		float cutinLength = 2.4f;
		float cutinPartDistance = 150.0f;
		float cutinFaceDistance = 75.0f;
		float cutinHitStop = 0.0f;
		bool  cutinFlash = false;
		float cutinFlashStrength = 0.3f;
		bool  cutinLetterbox = true;
		bool  cutinBlur = false;
		float cutinShake = 0.0f;
		bool  cutinRandomAngle = true;
		bool  cutinFaceAction = false;
		float cutinDutch = 4.0f;
		bool  cutinSpeedLines = false;
		bool  cutinVignette = true;
		float cutinCooldown = 0.0f;
		bool  cutinHold = true;
		float cutinHoldRadius = 24.0f;
	};
	Settings g_settings;

	std::string Trim(std::string s)
	{
		s.erase(0, s.find_first_not_of(" \t\r"));
		s.erase(s.find_last_not_of(" \t\r") + 1);
		return s;
	}

	void LoadSettingsFile(const char* a_path)
	{
		std::ifstream f(a_path);
		std::string   line;
		while (std::getline(f, line)) {
			if (auto sc = line.find(';'); sc != std::string::npos) {
				line.erase(sc);
			}
			auto eq = line.find('=');
			if (eq == std::string::npos) {
				continue;
			}
			auto key = Trim(line.substr(0, eq));
			auto val = Trim(line.substr(eq + 1));
			for (auto& c : key) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			auto b = [&] { return val == "1" || val == "true" || val == "True" || val == "TRUE"; };
			if (key == "binherit") {
				g_settings.inherit = b();
			} else if (key == "bnameonbirth") {
				g_settings.nameOnBirth = b();
			} else if (key == "fmanpace") {
				g_settings.manPace = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bladiesfirst") {
				g_settings.ladiesFirst = b();
			} else if (key == "iladiescount") {
				g_settings.ladiesCount = std::atoi(val.c_str());
			} else if (key == "bautospank") {
				g_settings.autoSpank = b();
			} else if (key == "ispankclimaxes") {
				g_settings.spankClimaxes = std::atoi(val.c_str());
			} else if (key == "bspankflow") {
				g_settings.spankFlow = b();
			} else if (key == "ispankflowchance") {
				g_settings.spankFlowChance = std::clamp(std::atoi(val.c_str()), 0, 100);
			} else if (key == "bspankflowsure") {
				g_settings.spankFlowSure = b();
			} else if (key == "ibookvoicekey") {
				g_settings.bookVoiceKey = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "bautocondom") {
				g_settings.autoCondom = b();
			} else if (key == "bcondomask") {
				g_settings.condomAsk = b();
			} else if (key == "iactkey") {
				g_settings.actKey = static_cast<std::uint32_t>(std::atoi(val.c_str()));
			} else if (key == "irawkey") {
				g_settings.rawKey = static_cast<std::uint32_t>(std::atoi(val.c_str()));
			} else if (key == "bassistundress") {
				g_settings.assistUndress = b();
			} else if (key == "iherage") {
				g_settings.herAge = std::max(18, std::atoi(val.c_str()));
			} else if (key == "bmantraits") {
				g_settings.manTraits = b();
			} else if (key == "bsweatlife") {
				g_settings.sweatLife = b();
			} else if (key == "fsweatamount") {
				g_settings.sweatAmount = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bsweatbridge") {
				g_settings.sweatBridge = b();
			} else if (key == "iphotoshoot") {
				g_settings.photoShoot = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "iphotoshoot2") {
				g_settings.photoShoot2 = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "iphotocancel") {
				g_settings.photoCancel = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "iphotopose") {
				g_settings.photoPose = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "iphotobigger") {
				g_settings.photoBigger = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "iphotosmaller") {
				g_settings.photoSmaller = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "ibookkey") {
				g_settings.bookKey = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "ishelfkey") {
				g_settings.shelfKey = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "bsfx") {
				g_settings.sfx = b();
			} else if (key == "bsfxbody") {
				g_settings.sfxAtBody = b();
			} else if (key == "bpopart") {
				g_settings.popArt = b();
			} else if (key == "breactvoice") {
				g_settings.reactVoice = b();
			} else if (key == "btiredcam") {
				g_settings.tiredCam = b();
			} else if (key == "bseductiveidle") {
				g_settings.seductiveIdle = b();
			} else if (key == "boutfitfx") {
				g_settings.outfitFx = b();
			} else if (key == "bdangercutin") {
				g_settings.dangerCutin = b();
			} else if (key == "btiredafter") {
				g_settings.tiredAfter = b();
			} else if (key == "itiredclimax") {
				g_settings.tiredClimax = std::atoi(val.c_str());
			} else if (key == "ichildpreviewkey") {
				g_settings.previewKey = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "irenamekey") {
				g_settings.renameKey = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "bhairstyle") {
				g_settings.hairStyle = b();
			} else if (key == "beyes") {
				g_settings.eyes = b();
			} else if (key == "bfaceshape") {
				g_settings.faceShape = b();
			} else if (key == "bskintone") {
				g_settings.skinTone = b();
			} else if (key == "bdna") {
				g_settings.dna = b();
			} else if (key == "icollectkey") {
				g_settings.collectKey = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			}
			if (key == "fvirility100") {
				g_settings.virility100 = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "fvirility50") {
				g_settings.virility50 = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "ffhuamount") {
				g_settings.fhuAmount = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bmaleonly") {
				g_settings.maleOnly = b();
			} else if (key == "bcamera") {
				g_settings.camera = b();
				g_settings.cutinPlayer = g_settings.camera;
			} else if (key == "finsertcamerazoom") {
				g_settings.insertCameraZoom = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bconceptionvideo") {
				g_settings.conceptionVideo = b();
			} else if (key == "bsoftabs") {
				g_settings.softAbs = b();
			} else if (key == "fbakedabs") {
				g_settings.bakedAbs = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "ichildsurname") {
				g_settings.childSurname = std::clamp(std::atoi(val.c_str()), 0, 2);
			} else if (key == "schildhouse") {
				g_settings.childHouse = val;
			} else if (key == "fsoftabsstrength") {
				g_settings.softAbsStrength = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bliveegg") {
				g_settings.liveEgg = b();
			} else if (key == "feggsacchance") {
				g_settings.eggSacChance = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "feggkillchance") {
				g_settings.eggKillChance = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "feggdays") {
				g_settings.eggDays = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "ieggcount") {
				g_settings.eggCount = std::atoi(val.c_str());
			} else if (key == "smarkname") {
				g_settings.markName = val;
			} else if (key == "fmarkdays") {
				g_settings.markDays = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bblush") {
				g_settings.blush = b();
			} else if (key == "binsertface") {
				g_settings.insertFace = b();
			} else if (key == "binsertshake") {
				g_settings.insertShake = b();
			} else if (key == "bleakafterinsert") {
				g_settings.leakAfterInsert = b();
			} else if (key == "fleakchance") {
				g_settings.leakChance = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "fleakseconds") {
				g_settings.leakSeconds = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bleakcamera") {
				g_settings.leakCamera = b();
			} else if (key == "bleakreaction") {
				g_settings.leakReaction = b();
			} else if (key == "bneedvial") {
				g_settings.needVial = b();
			} else if (key == "fcondomfreshdays") {
				g_settings.condomFreshDays = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "itestfilm") {
				g_settings.testFilm = std::atoi(val.c_str());
			} else if (key == "flacthours") {
				g_settings.lactHours = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "fpotionvial") {
				g_settings.potionVial = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bcondomguard") {
				g_settings.condomGuard = b();
			} else if (key == "fcondombreak") {
				g_settings.condomBreak = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bcondomcollect") {
				g_settings.condomCollect = b();
			} else if (key == "bleaktrail") {
				g_settings.leakTrail = b();
			} else if (key == "fleakslowmo") {
				g_settings.leakSlowmo = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bshimegame") {
				g_settings.shimeGame = b();
			} else if (key == "ishimekey") {
				g_settings.shimeKey = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "bfhucondom") {
				g_settings.fhuCondom = b();
			} else if (key == "bfhuleak") {
				g_settings.fhuLeak = b();
			} else if (key == "baskgradual") {
				g_settings.askGradual = b();
			}
			if (key == "brecordlive") {
				g_settings.recordLive = b();
			} else if (key == "bshimeedge") {
				g_settings.shimeEdge = b();
			} else if (key == "ishimeedgemax") {
				g_settings.shimeEdgeMax = std::clamp(std::atoi(val.c_str()), 0, 99);
			} else if (key == "bshimefx") {
				g_settings.shimeFx = b();
			} else if (key == "fshimefx") {
				g_settings.shimeFxStrength = std::clamp(static_cast<float>(std::atof(val.c_str())), 0.0f, 2.0f);
			} else if (key == "bhairgrowth") {
				g_settings.hairGrowth = b();
			} else if (key == "fhairspeed") {
				g_settings.hairSpeed = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "ibodykey") {
				g_settings.bodyKey = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "boutfitguard") {
				g_settings.outfitGuard = b();
			} else if (key == "bwombhud") {
				g_settings.wombHud = b();
			} else if (key == "fhudscale") {
				g_settings.hudScale = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "ihudcorner") {
				g_settings.hudCorner = std::atoi(val.c_str());
			} else if (key == "bmoodface") {
				g_settings.moodFace = b();
			} else if (key == "bshameface") {
				g_settings.shameFace = b();
			} else if (key == "bfetusmodel") {
				g_settings.fetusModel = b();
			} else if (key == "ffetusx") {
				g_settings.fetusX = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "ffetusy") {
				g_settings.fetusY = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "ffetusz") {
				g_settings.fetusZ = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "ffetusscale") {
				g_settings.fetusScale = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "ffetuspitch") {
				g_settings.fetusPitch = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "ffetusyaw") {
				g_settings.fetusYaw = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bspiritallies") {
				g_settings.spiritAllies = b();
			} else if (key == "bsoloscene") {
				g_settings.soloScene = b();
			} else if (key == "buseocum") {
				g_settings.useOCum = b();
			} else if (key == "iassistframework") {
				g_settings.assistFramework = std::atoi(val.c_str());
			} else if (key == "bnaturalconception") {
				g_settings.naturalConception = b();
			} else if (key == "ftestmindays") {
				g_settings.testMinDays = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "fgentleminhours") {
				g_settings.gentleMinHours = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "fgentlemaxhours") {
				g_settings.gentleMaxHours = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bovulationvideo") {
				g_settings.ovulationVideo = b();
			} else if (key == "ivideotestkey") {
				g_settings.videoTestKey = static_cast<std::uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
			} else if (key == "fvideowidth") {
				Video::g_cfg.width = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bvideosound") {
				Video::g_cfg.sound = b();
			} else if (key == "bdropbottle") {
				g_settings.dropBottle = b();
			} else if (key == "finsertcameraseconds") {
				g_settings.insertCameraSeconds = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "fcameraslowmo") {
				g_settings.cutinSlowMo = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "fcamerabodydistance") {
				g_settings.cutinPartDistance = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "fcamerafacedistance") {
				g_settings.cutinFaceDistance = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "bcameraletterbox") {
				g_settings.cutinLetterbox = b();
			} else if (key == "bcameravignette") {
				g_settings.cutinVignette = b();
			}
			if (key == "bsounds") {
				g_settings.sounds = b();
			} else if (key == "fvoiceinterval") {
				g_settings.voiceInterval = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "banimations") {
				g_settings.animations = b();
			} else if (key == "fcollectseconds") {
				g_settings.collectSeconds = static_cast<float>(std::atof(val.c_str()));
			} else if (key == "finsertseconds") {
				g_settings.insertSeconds = static_cast<float>(std::atof(val.c_str()));
			}
		}
	}

	// the plugin ini, then MCM Helper's defaults and the player's MCM choices on top
	void LoadSettings(bool a_log = true)
	{
		LoadSettingsFile("Data/SKSE/Plugins/BFHeredity.ini");
		LoadSettingsFile("Data/MCM/Config/BFHeredity/settings.ini");
		LoadSettingsFile("Data/MCM/Settings/BFHeredity.ini");
		g_settings.cutinPlayer = g_settings.camera;
		if (!a_log) {
			return;
		}
		Log("settings: inherit={} nameOnBirth={} renameKey=0x{:X} hair={} eyes={} face={} skin={}", g_settings.inherit, g_settings.nameOnBirth,
			g_settings.renameKey, g_settings.hairStyle, g_settings.eyes, g_settings.faceShape, g_settings.skinTone);
	}

#include "Cutin.h"
#include "WombHud.h"

	// whole body (body slot) -> face, the cut lasting about a_seconds
	void Camera(RE::Actor* a, float a_seconds, bool a_orbit = false, float a_orbitFrom = 0.0f, std::uint32_t a_mask = 1u << (32 - 30))
	{
		if (!a || !g_settings.camera) {
			return;
		}
		g_settings.cutinLength = std::clamp(a_seconds / 3.25f, 0.3f, 4.0f);
		Cutin::Request(a, a_mask, a_orbit, a_orbitFrom);
	}

	// ------------------------------------------------------------------ Papyrus calls
	using Callback = std::function<void(const RE::BSScript::Variable&)>;

	class Functor : public RE::BSScript::IStackCallbackFunctor
	{
	public:
		explicit Functor(Callback a_cb) :
			_cb(std::move(a_cb)) {}
		void operator()(RE::BSScript::Variable a_result) override
		{
			if (_cb) {
				auto cb = _cb;
				auto v = a_result;
				SKSE::GetTaskInterface()->AddTask([cb, v] { cb(v); });
			}
		}
		void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}

	private:
		Callback _cb;
	};

	template <class... Args>
	bool CallStatic(const char* a_class, const char* a_fn, Callback a_cb, Args&&... a_args)
	{
		auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
		if (!vm) {
			return false;
		}
		RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb(new Functor(std::move(a_cb)));
		auto args = RE::MakeFunctionArguments(static_cast<std::decay_t<Args>>(a_args)...);
		return vm->DispatchStaticCall(a_class, a_fn, args, cb);
	}

	// 0.18.3: our quests carry no script, so Papyrus calls on them can silently do nothing (no journal entry, objectives never shown).
	// Mirror the quest calls natively / through the console compiler so the journal always follows.
	inline void RunConsole(const std::string& a_cmd)
	{
		auto factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::Script>();
		auto script = factory ? factory->Create() : nullptr;
		if (!script) {
			return;
		}
		script->SetCommand(a_cmd);
		script->CompileAndRun(nullptr);
		delete script;
	}
	inline void QuestObjectiveNative(RE::TESQuest* q, std::int32_t a_index, bool a_done)
	{
		for (auto obj : q->objectives) {
			if (obj && obj->index == static_cast<std::uint16_t>(a_index)) {
				obj->state = a_done ? RE::QUEST_OBJECTIVE_STATE::kCompletedDisplayed : RE::QUEST_OBJECTIVE_STATE::kDisplayed;
			}
		}
		// 0.18.15: a quest with a shown objective is listed in the journal and its markers are on (like a vanilla quest just given)
		if (!a_done && !q->IsCompleted()) {
			q->data.flags.set(RE::QuestFlag::kDisplayedInHUD, RE::QuestFlag::kActive);
		}
	}
	template <class... Args>
	void QuestMirror(RE::TESQuest* q, std::string_view a_fn, Args&&... a_args)
	{
		std::int32_t first = -1;
		bool         have = false;
		auto take = [&](auto&& v) {
			using T = std::decay_t<decltype(v)>;
			if constexpr (std::is_integral_v<T> && !std::is_same_v<T, bool>) {
				if (!have) {
					first = static_cast<std::int32_t>(v);
					have = true;
				}
			}
		};
		(take(a_args), ...);
		const auto id = std::format("{:08X}", q->GetFormID());
		if (a_fn == "SetCurrentStageID" || a_fn == "SetStage" || a_fn == "Start" || a_fn == "CompleteQuest") {
			const char* ed = q->GetFormEditorID();
			Log("quest {}: {} {} (stage now {}, running {})", ed && *ed ? ed : id.c_str(), a_fn, have ? first : -1, q->GetCurrentStageID(), q->IsRunning());
		}
		if (a_fn == "Start") {
			if (!q->IsRunning()) {
				q->Start();  // 0.18.15: natively first
				if (!q->IsRunning()) {
					RunConsole("startquest " + id);
				}
			}
		} else if (a_fn == "SetCurrentStageID" || a_fn == "SetStage") {
			if (have && q->GetCurrentStageID() != first) {
				RunConsole(std::format("setstage {} {}", id, first));
			}
		} else if (a_fn == "SetObjectiveDisplayed") {
			if (have) {
				QuestObjectiveNative(q, first, false);
			}
		} else if (a_fn == "SetObjectiveCompleted") {
			if (have) {
				QuestObjectiveNative(q, first, true);
			}
		} else if (a_fn == "CompleteQuest") {
			RunConsole("completequest " + id);
		}
	}

	template <class... Args>
	bool CallMethod(RE::TESForm* a_obj, const char* a_class, const char* a_fn, Callback a_cb, Args&&... a_args)
	{
		if (a_obj && a_class && a_fn && std::string_view(a_class) == "Quest") {
			if (auto q = a_obj->As<RE::TESQuest>()) {
				QuestMirror(q, a_fn, a_args...);
			}
		}
		auto vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
		if (!vm || !a_obj) {
			return false;
		}
		auto policy = vm->GetObjectHandlePolicy();
		auto handle = policy->GetHandleForObject(a_obj->GetFormType(), a_obj);
		if (handle == policy->EmptyHandle()) {
			return false;
		}
		RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb(new Functor(std::move(a_cb)));
		auto args = RE::MakeFunctionArguments(static_cast<std::decay_t<Args>>(a_args)...);
		return vm->DispatchMethodCall(handle, a_class, a_fn, args, cb);
	}

	RE::TESForm* AsForm(const RE::BSScript::Variable& v)
	{
		if (!v.IsObject() || v.IsNoneObject()) {
			return nullptr;
		}
		return v.Unpack<RE::TESForm*>();
	}

	void Notify(const std::string& a_text)
	{
		CallStatic("Debug", "Notification", nullptr, std::string(a_text));
	}

	// ------------------------------------------------------------------ pool state
	enum class State : std::uint8_t
	{
		kFree = 0,
		kBorn = 1,     // actor seen, parents not read yet
		kApplied = 2,  // looks inherited
	};

	// the inherited result, stored as-is so it never depends on the parents still existing / looking the same
	struct Looks
	{
		RE::FormID   hairColor = 0;
		RE::FormID   hair = 0;
		RE::FormID   eyes = 0;
		RE::FormID   brows = 0;
		bool         face = false;
		float        morphs[RE::TESNPC::FaceData::Morphs::kTotal]{};
		std::int32_t presets[RE::TESNPC::FaceData::Parts::kTotal]{};
		bool         skin = false;
		std::uint8_t rgb[3]{};
		bool         hasWeight = false;
		float        weight = 50.0f;
	};

	struct Slot
	{
		RE::FormID    base = 0;  // runtime id of the copy
		int           orig = 0;  // index into PoolData::kOrigs
		State         state = State::kFree;
		RE::FormID    actor = 0;
		RE::FormID    mother = 0;
		RE::FormID    father = 0;
		std::uint32_t seed = 0;
		bool          named = false;
		float         bornAt = 0.0f;
		bool          querying = false;
		int           asks = 0;  // 0.18.65: how many times we asked for its mother (not saved)
		bool          retried = false, hatched = false;  // 0.18.65 (not saved)
		Looks         looks;
	};

	std::vector<Slot>                     g_slots;
	RE::FormID                            g_lastTalk = 0;    // the last NPC she spoke to (MCM お試し without aiming)
	RE::FormID                            g_previewRef = 0;  // 0.18.32: the try-on child (never a real birth)
	constexpr const char*                 kPreviewName = "（お試し）子供";
	constexpr float                       kPreviewMark = 7351.0f;  // 0.18.48: Variable10 of a try-on child (Beeing Female renames it, so the name is not enough)
	std::unordered_map<RE::FormID, int>   g_slotByBase;
	std::atomic_bool                      g_ready = false;
	std::atomic_bool                      g_prompting = false;
	std::uint64_t                         g_promptTick = 0;
	std::deque<RE::FormID>                g_namingQueue;
	std::atomic<std::uint64_t>            g_tick = 0;

	constexpr const char* kPlugin = "BFHeredity.esp";

	void BuildSlots()
	{
		g_slots.clear();
		g_slotByBase.clear();
		auto dh = RE::TESDataHandler::GetSingleton();
		if (!dh || !dh->LookupModByName(kPlugin)) {
			Log("ERROR: {} is not active", kPlugin);
			return;
		}
		for (int o = 0; o < static_cast<int>(std::size(PoolData::kOrigs)); ++o) {
			for (auto id : PoolData::kOrigs[o].clones) {
				auto npc = dh->LookupForm<RE::TESNPC>(id, kPlugin);
				if (!npc) {
					Log("missing pool actor {:X}", id);
					continue;
				}
				Slot s;
				s.base = npc->GetFormID();
				s.orig = o;
				g_slotByBase[s.base] = static_cast<int>(g_slots.size());
				g_slots.push_back(s);
			}
		}
		Log("pool: {} copies", g_slots.size());
	}

	// ------------------------------------------------------------------ appearance
	struct Snapshot  // the copy's own data, to undo our changes on revert
	{
		RE::BGSColorForm*         hairColor = nullptr;
		std::vector<RE::BGSHeadPart*> parts;
		float                     morphs[RE::TESNPC::FaceData::Morphs::kTotal]{};
		std::int32_t              presets[RE::TESNPC::FaceData::Parts::kTotal]{};
		bool                      hasFace = false;
		RE::Color                 skin{};
		float                     weight = 50.0f;
	};
	std::unordered_map<RE::FormID, Snapshot> g_snap;

	void TakeSnapshot(RE::TESNPC* a_npc)
	{
		if (g_snap.contains(a_npc->GetFormID())) {
			return;
		}
		Snapshot s;
		s.hairColor = a_npc->headRelatedData ? a_npc->headRelatedData->hairColor : nullptr;
		for (std::int8_t i = 0; i < a_npc->numHeadParts; ++i) {
			s.parts.push_back(a_npc->headParts[i]);
		}
		if (a_npc->faceData) {
			s.hasFace = true;
			std::memcpy(s.morphs, a_npc->faceData->morphs, sizeof(s.morphs));
			std::memcpy(s.presets, a_npc->faceData->parts, sizeof(s.presets));
		}
		s.skin = a_npc->bodyTintColor;
		s.weight = a_npc->weight;
		g_snap[a_npc->GetFormID()] = std::move(s);
	}

	void RestoreSnapshot(RE::TESNPC* a_npc)
	{
		auto it = g_snap.find(a_npc->GetFormID());
		if (it == g_snap.end()) {
			return;
		}
		auto& s = it->second;
		if (s.hairColor) {
			a_npc->SetHairColor(s.hairColor);
		}
		for (auto p : s.parts) {
			if (p) {
				a_npc->ChangeHeadPart(p);
			}
		}
		if (s.hasFace && a_npc->faceData) {
			std::memcpy(a_npc->faceData->morphs, s.morphs, sizeof(s.morphs));
			std::memcpy(a_npc->faceData->parts, s.presets, sizeof(s.presets));
		}
		a_npc->bodyTintColor = s.skin;
		a_npc->weight = s.weight;
	}

	bool FitsRace(RE::BGSHeadPart* a_part, RE::TESRace* a_race)
	{
		if (!a_part || !a_race) {
			return false;
		}
		return !a_part->validRaces || a_part->validRaces->HasForm(a_race);
	}

	std::vector<RE::BGSHeadPart*> PartsForRace(RE::BGSHeadPart::HeadPartType a_type, RE::TESRace* a_race, bool a_female)
	{
		std::vector<RE::BGSHeadPart*> out;
		auto dh = RE::TESDataHandler::GetSingleton();
		if (!dh || !a_race) {
			return out;
		}
		for (auto p : dh->GetFormArray<RE::BGSHeadPart>()) {
			if (!p || p->type.get() != a_type || !p->flags.all(RE::BGSHeadPart::Flag::kPlayable) || p->flags.all(RE::BGSHeadPart::Flag::kIsExtraPart) || !p->validRaces || !p->validRaces->HasForm(a_race)) {
				continue;
			}
			const bool male = p->flags.all(RE::BGSHeadPart::Flag::kMale);
			const bool female = p->flags.all(RE::BGSHeadPart::Flag::kFemale);
			if ((a_female && !female && male) || (!a_female && !male && female)) {
				continue;
			}
			out.push_back(p);
		}
		// 0.18.55: beast hair on a human head (an orc girl got a Khajiit child's hair and looked bald) - keep only the parts
		// named for this race's kind; child parts first
		auto low = [](const char* a) { std::string t = a ? a : ""; for (auto& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return t; };
		const std::string rn = low(a_race->GetFormEditorID());
		const bool        beastK = rn.find("khajiit") != std::string::npos, beastA = rn.find("argonian") != std::string::npos;
		std::vector<RE::BGSHeadPart*> fit, kids;
		for (auto p : out) {
			const std::string n = low(p->GetFormEditorID());
			const bool k = n.find("khajiit") != std::string::npos, ar = n.find("argonian") != std::string::npos;
			if ((k && !beastK) || (ar && !beastA)) continue;
			fit.push_back(p);
			if (n.find("child") != std::string::npos || n.find("kid") != std::string::npos) kids.push_back(p);
		}
		if (!kids.empty()) return kids;
		if (!fit.empty()) return fit;
		return out;
	}

	// does this parent's (adult) race give the copy's child race? (PoolData race table)
	bool RaceMatches(const Slot& a_slot, RE::TESNPC* a_parent)
	{
		if (!a_parent || !a_parent->race) {
			return false;
		}
		auto dh = RE::TESDataHandler::GetSingleton();
		for (auto& r : PoolData::kRaces) {
			if (r.female != a_slot.orig && r.male != a_slot.orig) {
				continue;
			}
			if (dh->LookupForm<RE::TESRace>(r.id, r.plugin) == a_parent->race) {
				return true;
			}
		}
		return false;
	}

	RE::TESNPC* LooksOf(RE::FormID a_id)
	{
		auto a = a_id ? RE::TESForm::LookupByID<RE::Actor>(a_id) : nullptr;
		return a ? a->GetActorBase() : nullptr;
	}

	// mix the parents into a Looks (called once, at birth)
	Looks ComputeLooks(const Slot& a_slot, RE::TESRace* a_race)
	{
		Looks L;
		auto  mom = LooksOf(a_slot.mother);
		auto  dad = LooksOf(a_slot.father);
		if (!mom && !dad) {
			return L;
		}
		std::mt19937 rng(a_slot.seed);
		auto         coin = [&] { return (rng() & 1u) != 0; };
		auto         pick = [&](bool a_dad) -> RE::TESNPC* { return a_dad ? (dad ? dad : mom) : (mom ? mom : dad); };

		bool hairFromDad = coin();
		if (mom && dad && mom->race != dad->race) {
			const bool momRace = RaceMatches(a_slot, mom);
			const bool dadRace = RaceMatches(a_slot, dad);
			if (momRace != dadRace) {
				hairFromDad = momRace;  // the child looks like one parent's race, the hair comes from the other one
			}
		}
		if (auto src = pick(hairFromDad); src && src->headRelatedData && src->headRelatedData->hairColor) {
			L.hairColor = src->headRelatedData->hairColor->GetFormID();
		}
		auto selfNpc = RE::TESForm::LookupByID<RE::TESNPC>(a_slot.base);
		const bool kidGirl = selfNpc && selfNpc->IsFemale();
		auto sexOk = [&](RE::BGSHeadPart* p) {  // 0.18.66: a daughter never takes her father's men-only hair or brows, a son never his mother's
			if (!p) return false;
			const bool m = p->flags.all(RE::BGSHeadPart::Flag::kMale), f = p->flags.all(RE::BGSHeadPart::Flag::kFemale);
			return !((kidGirl && m && !f) || (!kidGirl && f && !m));
		};
		auto part = [&](RE::BGSHeadPart::HeadPartType a_type) -> RE::FormID {
			const bool first = coin();
			for (bool d : { first, !first }) {
				auto src = pick(d);
				auto p = src ? src->GetHeadPartByType(a_type) : nullptr;
				if (FitsRace(p, a_race) && sexOk(p)) {
					return p->GetFormID();
				}
			}
			return 0;
		};
		if (g_settings.hairStyle) {
			L.hair = part(RE::BGSHeadPart::HeadPartType::kHair);
			if (!L.hair) {
				auto self = RE::TESForm::LookupByID<RE::TESNPC>(a_slot.base);
				auto list = PartsForRace(RE::BGSHeadPart::HeadPartType::kHair, a_race, self && self->IsFemale());
				if (!list.empty()) {
					L.hair = list[rng() % list.size()]->GetFormID();
				}
			}
			if (!L.hair) {  // 0.18.55: still none - any human child hair of her sex (RS Children / BF), whatever race it lists
				auto self = RE::TESForm::LookupByID<RE::TESNPC>(a_slot.base);
				const bool fem = self && self->IsFemale();
				std::vector<RE::BGSHeadPart*> any;
				if (auto dh = RE::TESDataHandler::GetSingleton()) {
					for (auto p : dh->GetFormArray<RE::BGSHeadPart>()) {
						if (!p || p->type.get() != RE::BGSHeadPart::HeadPartType::kHair || p->flags.all(RE::BGSHeadPart::Flag::kIsExtraPart)) continue;
						std::string n = p->GetFormEditorID() ? p->GetFormEditorID() : "";
						for (auto& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
						if (n.find("child") == std::string::npos || n.find("khajiit") != std::string::npos || n.find("argonian") != std::string::npos) continue;
						const bool m = p->flags.all(RE::BGSHeadPart::Flag::kMale), f = p->flags.all(RE::BGSHeadPart::Flag::kFemale);
						if ((fem && m && !f) || (!fem && f && !m)) continue;
						any.push_back(p);
					}
				}
				if (!any.empty()) L.hair = any[rng() % any.size()]->GetFormID();
			}
			L.brows = part(RE::BGSHeadPart::HeadPartType::kEyebrows);
		}
		if (g_settings.eyes) {
			L.eyes = part(RE::BGSHeadPart::HeadPartType::kEyes);
		}
		auto mf = mom ? mom->faceData : nullptr;
		auto df = dad ? dad->faceData : nullptr;
		if (g_settings.faceShape && (mf || df)) {
			L.face = true;
			std::uniform_real_distribution<float> w(0.25f, 0.75f);
			for (std::size_t i = 0; i < RE::TESNPC::FaceData::Morphs::kTotal; ++i) {
				const float t = w(rng);
				L.morphs[i] = (mf && df) ? mf->morphs[i] * t + df->morphs[i] * (1.0f - t) : (mf ? mf : df)->morphs[i];
			}
			for (std::size_t i = 0; i < RE::TESNPC::FaceData::Parts::kTotal; ++i) {
				auto src = coin() ? (df ? df : mf) : (mf ? mf : df);
				L.presets[i] = src->parts[i];
			}
		}
		if (g_settings.skinTone) {
			L.skin = true;
			std::uniform_real_distribution<float> w(0.3f, 0.7f);
			const float t = w(rng);
			auto        a = mom ? mom->bodyTintColor : dad->bodyTintColor;
			auto        b = dad ? dad->bodyTintColor : mom->bodyTintColor;
			auto        mix = [&](std::uint8_t x, std::uint8_t y) { return static_cast<std::uint8_t>(std::lround(x * t + y * (1.0f - t))); };
			L.rgb[0] = mix(a.red, b.red);
			L.rgb[1] = mix(a.green, b.green);
			L.rgb[2] = mix(a.blue, b.blue);
		}
		if (mom && dad) {
			L.hasWeight = true;
			L.weight = (mom->weight + dad->weight) * 0.5f;
		}
		// 0.18.55: a half child shows it - the child is of one parent's race, and plainly carries the other's colouring
		// (skin tinge, hair colour, eye colour); Orc blood gives tusks (HalfMouth). An orc child of a human gets the human skin.
		if (mom && dad && mom->race && dad->race && mom->race != dad->race) {
			RE::TESNPC* same = RaceMatches(a_slot, mom) ? mom : (RaceMatches(a_slot, dad) ? dad : nullptr);
			RE::TESNPC* other = same == mom ? dad : (same == dad ? mom : nullptr);
			if (same && other) {
				std::mt19937 hr(a_slot.seed ^ 0x5A17C0DEu);
				auto         low = [](const char* a) { std::string t = a ? a : ""; for (auto& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return t; };
				const std::string sr = low(same->race->GetFormEditorID()), orr = low(other->race->GetFormEditorID());
				auto has = [](const std::string& a, const char* b) { return a.find(b) != std::string::npos; };
				const bool beastO = has(orr, "khajiit") || has(orr, "argonian");
				const bool beastS = has(sr, "khajiit") || has(sr, "argonian");
				if (g_settings.skinTone && !beastO && !beastS) {
					std::uniform_real_distribution<float> w(0.35f, 0.5f);  // the other's share: a clear tinge
					float t = w(hr);
					if (has(sr, "orc")) t = std::uniform_real_distribution<float>(0.8f, 0.95f)(hr);  // orc child, human skin
					auto a = same->bodyTintColor, b = other->bodyTintColor;
					auto mix = [&](std::uint8_t x, std::uint8_t y) { return static_cast<std::uint8_t>(std::lround(x * (1.0f - t) + y * t)); };
					L.skin = true;
					L.rgb[0] = mix(a.red, b.red);
					L.rgb[1] = mix(a.green, b.green);
					L.rgb[2] = mix(a.blue, b.blue);
				}
				// hair colour and eyes: always the other parent's (a Nord's blond hair and blue eyes on an orc child)
				const bool hairO = true, eyesO = true;
				if (hairO && other->headRelatedData && other->headRelatedData->hairColor) {
					L.hairColor = other->headRelatedData->hairColor->GetFormID();
				}
				if (eyesO && g_settings.eyes) {
					if (auto oe = other->GetHeadPartByType(RE::BGSHeadPart::HeadPartType::kEyes)) {
						static const char* kCol[] = { "blue", "brown", "green", "grey", "gray", "red", "moss", "hazel", "ice", "amber", "yellow", "orange", "violet", "purple", "black", "gold" };
						const std::string en = low(oe->GetFormEditorID());
						for (auto c : kCol) {
							if (!has(en, c)) continue;
							for (auto e : PartsForRace(RE::BGSHeadPart::HeadPartType::kEyes, a_race, [&] { auto me = RE::TESForm::LookupByID<RE::TESNPC>(a_slot.base); return me ? me->IsFemale() : true; }())) {
								if (has(low(e->GetFormEditorID()), c)) { L.eyes = e->GetFormID(); break; }
							}
							break;
						}
						if (FitsRace(oe, a_race)) L.eyes = oe->GetFormID();
					}
				}
			}
		}
		return L;
	}

	// 0.18.55: more clothes for the children - every body garment that has a model for this child race and sex (RS Children's
	// barkeeper, blacksmith, wanderer, wild, Skaal... and any child clothing mod), one picked per child from its seed.
	// Never adult clothes: they are not made for a child's body.
	namespace KidWear
	{
		std::vector<RE::TESObjectARMO*> Pool(RE::TESRace* a_race, bool a_female)
		{
			static std::unordered_map<std::uint64_t, std::vector<RE::TESObjectARMO*>> cache;
			const std::uint64_t key = (static_cast<std::uint64_t>(a_race ? a_race->GetFormID() : 0) << 1) | (a_female ? 1u : 0u);
			if (auto it = cache.find(key); it != cache.end()) return it->second;
			std::vector<RE::TESObjectARMO*> out;
			auto dh = RE::TESDataHandler::GetSingleton();
			if (!dh || !a_race) return out;
			auto low = [](const char* a) { std::string t = a ? a : ""; for (auto& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return t; };
			for (auto arm : dh->GetFormArray<RE::TESObjectARMO>()) {
				if (!arm || arm == a_race->skin || !arm->bipedModelData.bipedObjectSlots.any(RE::BIPED_MODEL::BipedObjectSlot::kBody)) continue;
				if (arm->IsHeavyArmor() || arm->IsLightArmor()) continue;  // clothes only
				const std::string n = low(arm->GetFormEditorID()) + " " + low(arm->GetName());
				if (n.find("skin") != std::string::npos || n.find("naked") != std::string::npos || !arm->GetName() || !*arm->GetName()) continue;
				bool fits = false;
				for (auto aa : arm->armorAddons) {
					if (!aa) continue;
					bool race = aa->race == a_race;
					for (auto r : aa->additionalRaces) race = race || r == a_race;
					if (!race) continue;
					const char* m = aa->bipedModels[a_female ? 1 : 0].GetModel();
					if (m && *m) { fits = true; break; }
				}
				if (fits) out.push_back(arm);
			}
			Log("kid wear: {} garments for {} ({})", out.size(), a_race->GetFormEditorID() ? a_race->GetFormEditorID() : "?", a_female ? "girl" : "boy");
			cache[key] = out;
			return out;
		}
		void Dress(RE::Actor* a_kid, std::uint32_t a_seed)
		{
			if (!a_kid) return;
			auto base = a_kid->GetActorBase();
			auto list = Pool(a_kid->GetRace(), base && base->IsFemale());
			if (list.size() < 2) return;  // nothing to choose from: leave BF's own
			auto pick = list[(a_seed * 2654435761u >> 7) % list.size()];
			if (a_kid->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) == pick) return;
			CallMethod(a_kid, "Actor", "EquipItem", nullptr, static_cast<RE::TESForm*>(pick), false, true);
			Log("kid wear: {:08X} in {}", a_kid->GetFormID(), pick->GetName());
		}
	}

	// 0.18.55: tusks for a child with Orc blood (the Orc child mouth of BF's RS patch; all child heads share one mesh)
	void HalfMouth(const Slot& a_slot, RE::TESNPC* a_npc)
	{
		auto mom = LooksOf(a_slot.mother), dad = LooksOf(a_slot.father);
		if (!a_npc || !mom || !dad || !mom->race || !dad->race || mom->race == dad->race) return;
		auto low = [](const char* a) { std::string t = a ? a : ""; for (auto& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return t; };
		const bool orcBlood = low(mom->race->GetFormEditorID()).find("orc") != std::string::npos || low(dad->race->GetFormEditorID()).find("orc") != std::string::npos;
		if (!orcBlood) return;
		static RE::BGSHeadPart* tusk = nullptr;
		if (!tusk) {
			if (auto dh = RE::TESDataHandler::GetSingleton()) {
				for (auto p : dh->GetFormArray<RE::BGSHeadPart>()) {
					if (p && low(p->GetFormEditorID()) == "_bf_0rcoorcchildmouth") { tusk = p; break; }
				}
			}
		}
		if (tusk) {
			a_npc->ChangeHeadPart(tusk);
			Log("half: tusks on {:08X}", a_npc->GetFormID());
		}
	}

	void WriteLooks(RE::TESNPC* a_npc, const Looks& L)
	{
		if (!a_npc) {
			return;
		}
		TakeSnapshot(a_npc);
		if (auto c = L.hairColor ? RE::TESForm::LookupByID<RE::BGSColorForm>(L.hairColor) : nullptr) {
			a_npc->SetHairColor(c);
		}
		for (auto id : { L.hair, L.eyes, L.brows }) {
			if (auto p = id ? RE::TESForm::LookupByID<RE::BGSHeadPart>(id) : nullptr) {
				a_npc->ChangeHeadPart(p);
			}
		}
		if (L.face && a_npc->faceData) {
			std::memcpy(a_npc->faceData->morphs, L.morphs, sizeof(L.morphs));
			std::memcpy(a_npc->faceData->parts, L.presets, sizeof(L.presets));
		}
		if (L.skin) {
			a_npc->bodyTintColor.red = L.rgb[0];
			a_npc->bodyTintColor.green = L.rgb[1];
			a_npc->bodyTintColor.blue = L.rgb[2];
		}
		if (L.hasWeight) {
			a_npc->weight = L.weight;
		}
	}

	void Refresh3D(RE::FormID a_actor)
	{
		auto a = a_actor ? RE::TESForm::LookupByID<RE::Actor>(a_actor) : nullptr;
		if (a && a->Is3DLoaded()) {
			a->DoReset3D(false);
		}
	}

	// ------------------------------------------------------------------ race lists
	// Beeing Female picks the player baby actor from StorageUtil FormList "FW.AddOn.BabyActor_<Sex>Player" on the race.
	// Point it at the next free copy (or back at the original once the pool for that race is used up).
	RE::TESNPC* NextBase(int a_orig)
	{
		for (auto& s : g_slots) {
			if (s.orig == a_orig && s.state == State::kFree) {
				return RE::TESForm::LookupByID<RE::TESNPC>(s.base);
			}
		}
		auto& o = PoolData::kOrigs[a_orig];
		return RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESNPC>(o.id, o.plugin);
	}

	void SetRaceList(RE::TESRace* a_race, const char* a_key, RE::TESNPC* a_base)
	{
		if (!a_race || !a_base) {
			return;
		}
		std::string key = a_key;
		CallStatic("StorageUtil", "FormListClear",
			[a_race, key, a_base](const RE::BSScript::Variable&) {
				CallStatic("StorageUtil", "FormListAdd", nullptr, a_race, std::string(key), a_base, true);
			},
			a_race, std::string(key));
	}

	void RefreshRaceLists()
	{
		if (!g_ready || !g_settings.inherit || g_slots.empty()) {
			return;
		}
		auto dh = RE::TESDataHandler::GetSingleton();
		std::map<RE::TESRace*, const PoolData::RaceMap*> one;  // 0.18.64: a race listed twice got two copies (BF then picked at random)
		for (auto& r : PoolData::kRaces) {
			if (auto race = dh->LookupForm<RE::TESRace>(r.id, r.plugin)) one[race] = &r;
		}
		for (auto& [race, r] : one) {
			SetRaceList(race, "FW.AddOn.BabyActor_FemalePlayer", NextBase(r->female));
			SetRaceList(race, "FW.AddOn.BabyActor_MalePlayer", NextBase(r->male));
		}
	}

	void Later(float a_seconds, std::function<void()> a_fn);
	namespace Babies { int Count(); std::vector<RE::FormID> Fathers(); }  // 0.18.65: babies she carries (Beeing Female baby items)
	void PromptBaby(int a_idx);
	namespace Tell { void Birth(RE::FormID a_father, const std::string& a_name, int a_sex); void Named(RE::FormID a_father, const std::string& a_name); void Grew(RE::FormID a_father, const std::string& a_name); void Died(RE::FormID a_father, const std::string& a_name); }

	// 0.18.64: Beeing Female NG rewrites its add-on lists when the game loads (RefreshAddOn), and looks at a parent's own
	// list before the race's. Right before a birth (BF's "dhlp-Suspend" ModEvent, sent when the birth is committed and
	// before the child is placed; her labor state as a backup) our free copy goes into every list BF can pick from:
	// her race and each father's race, her own and each father's actor list, and the global list.
	// Actor and global lists that held something are kept and given back once the birth is over.
	namespace BirthPrep
	{
		struct Saved
		{
			RE::FormID              owner = 0;  // 0 = the global list
			std::string             key;
			std::vector<RE::FormID> items;
		};
		std::vector<Saved>             g_saved;  // main thread only
		std::vector<RE::FormID>        g_fathers;
		bool                           g_armed = false;
		std::uint64_t                  g_armedTick = 0, g_applyTick = 0, g_laborTick = 0;
		std::atomic<int>               g_state{ -1 };  // Beeing Female's state for her (7 = labor)
		std::unordered_set<RE::FormID> g_seen, g_reported;
		constexpr const char*          kF = "FW.AddOn.BabyActor_FemalePlayer";
		constexpr const char*          kM = "FW.AddOn.BabyActor_MalePlayer";

		bool Armed() { return g_armed; }

		const PoolData::RaceMap* EntryFor(RE::TESRace* a_race)
		{
			if (!a_race) return nullptr;
			auto                     dh = RE::TESDataHandler::GetSingleton();
			const PoolData::RaceMap* hit = nullptr;
			for (auto& r : PoolData::kRaces) {
				if (dh->LookupForm<RE::TESRace>(r.id, r.plugin) == a_race) hit = &r;  // the last match, as RefreshRaceLists
			}
			return hit;
		}
		RE::TESForm* Owner(RE::FormID a_id) { return a_id ? RE::TESForm::LookupByID(a_id) : nullptr; }
		void Put(RE::FormID a_owner, std::string a_key, RE::TESNPC* a_base)
		{
			auto owner = Owner(a_owner);
			if (!a_base || (a_owner && !owner)) return;
			CallStatic("StorageUtil", "FormListClear",
				[owner, a_key, a_base](const RE::BSScript::Variable&) {
					CallStatic("StorageUtil", "FormListAdd", nullptr, owner, std::string(a_key), static_cast<RE::TESForm*>(a_base), true);
				},
				owner, std::string(a_key));
		}
		void ReadList(RE::TESForm* a_owner, std::string a_key, int a_n, int a_i, std::shared_ptr<std::vector<RE::FormID>> a_items, std::function<void()> a_done)
		{
			if (a_i >= a_n) {
				a_done();
				return;
			}
			CallStatic("StorageUtil", "FormListGet",
				[=](const RE::BSScript::Variable& v) {
					if (auto f = AsForm(v)) a_items->push_back(f->GetFormID());
					ReadList(a_owner, a_key, a_n, a_i + 1, a_items, a_done);
				},
				a_owner, std::string(a_key), static_cast<std::int32_t>(a_i));
		}
		// keep what the list holds (once per birth), then put our copy in
		void SaveThenPut(RE::FormID a_owner, const std::string& a_key, RE::TESNPC* a_base)
		{
			if (!a_base) return;
			if (std::any_of(g_saved.begin(), g_saved.end(), [&](const Saved& x) { return x.owner == a_owner && x.key == a_key; })) {
				Put(a_owner, a_key, a_base);
				return;
			}
			auto owner = Owner(a_owner);
			if (a_owner && !owner) return;
			g_saved.push_back({ a_owner, a_key, {} });  // taken now, so a second call never keeps our own copy as "theirs"
			const RE::FormID baseId = a_base->GetFormID();
			CallStatic("StorageUtil", "FormListCount",
				[a_owner, a_key, baseId, owner](const RE::BSScript::Variable& v) {
					const int n = v.IsInt() ? v.GetSInt() : 0;
					auto      items = std::make_shared<std::vector<RE::FormID>>();
					ReadList(owner, a_key, std::max(0, n), 0, items, [a_owner, a_key, baseId, items] {
						SKSE::GetTaskInterface()->AddTask([a_owner, a_key, baseId, items] {
							if (!g_armed) return;
							for (auto& x : g_saved) {
								if (x.owner == a_owner && x.key == a_key) {
									for (auto id : *items) {
										if (!g_slotByBase.count(id)) x.items.push_back(id);  // never keep one of our copies
									}
								}
							}
							if (!items->empty()) Log("birth prep: {:08X} {} held {} entr(y/ies), kept", a_owner, a_key, items->size());
							Put(a_owner, a_key, RE::TESForm::LookupByID<RE::TESNPC>(baseId));
						});
					});
				},
				owner, std::string(a_key));
		}
		void Apply()
		{
			if (!g_armed || !g_ready || g_slots.empty()) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return;
			g_applyTick = g_tick;
			RefreshRaceLists();  // every race we know
			auto me = EntryFor(pc->GetRace());
			auto baseFor = [&](RE::Actor* a, bool a_female) -> RE::TESNPC* {
				auto e = a ? EntryFor(a->GetRace()) : nullptr;
				if (!e) e = me;
				return e ? NextBase(a_female ? e->female : e->male) : nullptr;
			};
			for (auto id : Babies::Fathers()) {  // 0.18.65: a baby in her arms grows into a child later: its father's lists too
				if (id && std::find(g_fathers.begin(), g_fathers.end(), id) == g_fathers.end()) g_fathers.push_back(id);
			}
			std::vector<RE::Actor*> who{ pc };
			for (auto id : g_fathers) {
				if (auto f = RE::TESForm::LookupByID<RE::Actor>(id); f && f != pc) who.push_back(f);
			}
			for (auto a : who) {
				if (a != pc && me && a->GetRace() && !EntryFor(a->GetRace())) {  // a father of a race we have no copy for: her kind
					SetRaceList(a->GetRace(), kF, NextBase(me->female));
					SetRaceList(a->GetRace(), kM, NextBase(me->male));
				}
				SaveThenPut(a->GetFormID(), kF, baseFor(a, true));
				SaveThenPut(a->GetFormID(), kM, baseFor(a, false));
			}
			if (me) {
				SaveThenPut(0, "FW.AddOn.Global_BabyActor_FemalePlayer", NextBase(me->female));
				SaveThenPut(0, "FW.AddOn.Global_BabyActor_MalePlayer", NextBase(me->male));
			}
		}
		void Arm(const char* a_why)
		{
			if (!g_ready || !g_settings.inherit || g_slots.empty()) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return;
			if (!g_armed) {
				g_armed = true;
				g_seen.clear();
				if (auto pl = RE::ProcessLists::GetSingleton()) {
					for (auto& h : pl->highActorHandles) {
						if (auto a = h.get()) g_seen.insert(a->GetFormID());
					}
				}
				Log("birth prep: armed ({})", a_why);
			}
			g_armedTick = g_tick;
			auto left = std::make_shared<std::atomic<int>>(3);
			for (int i = 0; i < 3; ++i) {
				CallStatic("StorageUtil", "FormListGet",
					[left](const RE::BSScript::Variable& v) {
						const RE::FormID id = AsForm(v) ? AsForm(v)->GetFormID() : 0;
						SKSE::GetTaskInterface()->AddTask([id] {
							if (id && std::find(g_fathers.begin(), g_fathers.end(), id) == g_fathers.end()) g_fathers.push_back(id);
						});
						if (--*left == 0) {
							SKSE::GetTaskInterface()->AddTask([] {
								Apply();
								Log("birth prep: our copies set (her race and {} father(s))", g_fathers.size());
							});
						}
					},
					static_cast<RE::TESForm*>(pc), std::string("FW.ChildFather"), static_cast<std::int32_t>(i));
			}
		}
		void Disarm(const char* a_why)
		{
			if (!g_armed) return;
			g_armed = false;
			for (auto& x : g_saved) {
				auto owner = Owner(x.owner);
				if (x.owner && !owner) continue;
				auto items = x.items;
				auto key = x.key;
				CallStatic("StorageUtil", "FormListClear",
					[owner, key, items](const RE::BSScript::Variable&) {
						for (auto id : items) {
							if (auto f = RE::TESForm::LookupByID(id)) CallStatic("StorageUtil", "FormListAdd", nullptr, owner, std::string(key), f, true);
						}
					},
					owner, std::string(key));
			}
			Log("birth prep: done ({}), {} list(s) given back", a_why, g_saved.size());
			g_saved.clear();
			g_fathers.clear();
			RefreshRaceLists();
		}
		// once a second (main thread)
		void Tick()
		{
			const bool labor = g_state.load() == 7;
			const bool babies = Babies::Count() > 0;  // 0.18.65: a baby in her arms turns into a child when it has grown
			if (labor || babies) {
				g_laborTick = g_tick;
				if (!g_armed) Arm(labor ? "labor state" : "a baby in her arms");
				else if (g_tick - g_applyTick >= (labor ? 10u : 30u)) Apply();  // in case Beeing Female reloaded its lists meanwhile
			}
			if (!g_armed) return;
			// say so when a child that is not one of our copies turns up while a birth is going on
			if (auto pl = RE::ProcessLists::GetSingleton()) {
				for (auto& h : pl->highActorHandles) {
					auto a = h.get();
					if (!a || g_seen.count(a->GetFormID())) continue;
					g_seen.insert(a->GetFormID());
					auto base = a->GetActorBase();
					if (!a->IsChild() || !base || g_slotByBase.count(base->GetFormID()) || g_reported.count(a->GetFormID())) continue;
					g_reported.insert(a->GetFormID());
					auto file = base->GetFile(0);
					Log("birth: a child {:08X} turned up on base {:08X} ({}, race {:08X}): NOT one of our copies",
						a->GetFormID(), base->GetFormID(), file ? file->GetFilename() : std::string_view("?"), base->race ? base->race->GetFormID() : 0);
				}
			}
			if (!labor && g_tick - g_laborTick > 120 && g_tick - g_armedTick > 120) Disarm("labor over");
		}
	}

	// 0.18.65: the child she gave birth to is the one who stays. Beeing Female places its child next to her during the
	// birth; it is kept out of sight while our newborn lies there joined by the cord, and when she takes the newborn up
	// (a short fade) Beeing Female's child, with the parents' looks, is where the newborn was.
	namespace KidReveal
	{
		RE::FormID    g_kid = 0;
		std::uint64_t g_since = 0;
		bool Hiding() { return g_kid != 0; }
		void Shown(RE::FormID) {}
		void Hide(RE::FormID a_kid)
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_kid);
			if (!a || g_kid) return;
			g_kid = a_kid;
			g_since = g_tick;
			CallMethod(a, "ObjectReference", "Disable", nullptr, false);
			CallStatic("StorageUtil", "SetIntValue", nullptr, static_cast<RE::TESForm*>(a), std::string("BFH.Hidden"), static_cast<std::int32_t>(1));  // 0.18.67: kept in the save
			Log("birth: Beeing Female's child {:08X} kept out of sight until she takes her newborn up", a_kid);
		}
		void Reveal(std::optional<RE::NiPoint3> a_at, bool a_fade)
		{
			if (!g_kid) return;
			const RE::FormID id = g_kid;
			g_kid = 0;
			auto go = [id, a_at] {
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!a) return;
				CallStatic("StorageUtil", "SetIntValue", nullptr, static_cast<RE::TESForm*>(a), std::string("BFH.Hidden"), static_cast<std::int32_t>(0));
				CallMethod(a, "ObjectReference", "Enable", [id, a_at](const RE::BSScript::Variable&) {
					SKSE::GetTaskInterface()->AddTask([id, a_at] {
						auto a = RE::TESForm::LookupByID<RE::Actor>(id);
						auto pc = RE::PlayerCharacter::GetSingleton();
						if (!a || !pc) return;
						RE::NiPoint3 p = a_at ? *a_at : pc->GetPosition();
						if (!a_at) {
							const float h = pc->GetAngleZ();
							p.x += std::sin(h) * 45.0f, p.y += std::cos(h) * 45.0f;
						}
						CallMethod(a, "ObjectReference", "SetPosition", nullptr, p.x, p.y, p.z + 2.0f);
						Later(1.0f, [id] { Refresh3D(id); });
						Log("birth: her child {:08X} is shown at {:.0f},{:.0f},{:.0f}", id, p.x, p.y, p.z);
					});
				}, false);
			};
			if (a_fade) {
				CallStatic("Game", "FadeOutGame", nullptr, true, true, 0.0f, 0.8f);
				Later(1.0f, [go] {
					go();
					Later(0.8f, [] { CallStatic("Game", "FadeOutGame", nullptr, false, true, 0.0f, 1.5f); });
				});
			} else {
				go();
			}
		}
		// she takes the newborn up: Beeing Female's child actor (hidden till now), or its baby item, which she then wears
		void TakeUp(RE::NiPoint3 a_at)
		{
			if (g_kid) {
				Reveal(a_at, true);
				return;
			}
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return;
			CallStatic("Game", "FadeOutGame", nullptr, true, true, 0.0f, 0.8f);
			CallStatic("StorageUtil", "FormListCount",
				[](const RE::BSScript::Variable& v) {
					const int n = v.IsInt() ? v.GetSInt() : 0;
					if (n <= 0) {
						SKSE::GetTaskInterface()->AddTask([] {
							Log("birth: no Beeing Female baby to take up (is Baby Spawn set to Item?)");
							Later(1.0f, [] { CallStatic("Game", "FadeOutGame", nullptr, false, true, 0.0f, 1.5f); });
						});
						return;
					}
					const int idx = n - 1;
					CallStatic("StorageUtil", "FormListGet",
						[idx](const RE::BSScript::Variable& g) {
							const RE::FormID armId = AsForm(g) ? AsForm(g)->GetFormID() : 0;
							SKSE::GetTaskInterface()->AddTask([idx, armId] {
								Later(1.0f, [idx, armId] {
									auto pc = RE::PlayerCharacter::GetSingleton();
									auto arm = RE::TESForm::LookupByID<RE::TESObjectARMO>(armId);
									if (pc && arm) {
										CallMethod(pc, "Actor", "EquipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
										Log("birth: she holds her baby ({:08X}, baby {})", armId, idx);
									}
									Later(0.8f, [] { CallStatic("Game", "FadeOutGame", nullptr, false, true, 0.0f, 1.5f); });
									Later(4.0f, [idx] { PromptBaby(idx); });
								});
							});
						},
						static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("FW.BabyItemArmor"), static_cast<std::int32_t>(idx));
				},
				static_cast<RE::TESForm*>(pc), std::string("FW.BabyItemArmor"));
		}
		// 0.18.67: a child we hid and the game was saved meanwhile: after loading, nobody remembers it - show it again
		void Rescue()
		{
			for (auto& sl : g_slots) {
				if (sl.state == State::kFree || !sl.actor || sl.actor == g_kid) continue;
				auto a = RE::TESForm::LookupByID<RE::Actor>(sl.actor);
				if (!a || !a->IsDisabled()) continue;
				const RE::FormID id = sl.actor;
				CallStatic("StorageUtil", "GetIntValue",
					[id](const RE::BSScript::Variable& v) {
						if (!v.IsInt() || v.GetSInt() != 1 || id == g_kid) return;
						auto a = RE::TESForm::LookupByID<RE::Actor>(id);
						if (!a || !a->IsDisabled()) return;
						CallStatic("StorageUtil", "SetIntValue", nullptr, static_cast<RE::TESForm*>(a), std::string("BFH.Hidden"), static_cast<std::int32_t>(0));
						CallMethod(a, "ObjectReference", "Enable", nullptr, false);
						Later(1.5f, [id] { Refresh3D(id); });
						Log("birth: child {:08X} was still hidden from before the load; shown", id);
					},
					static_cast<RE::TESForm*>(a), std::string("BFH.Hidden"), static_cast<std::int32_t>(0));
			}
		}
		// once a second: never keep the child hidden for long if the newborn scene is not running
		void Tick(bool a_sceneOn)
		{
			if (!g_kid) return;
			if (a_sceneOn) g_since = g_tick.load();  // counted from the end of the newborn scene
			if (g_tick - g_since > 150) {
				Log("birth: the newborn scene did not reach its end; the child is shown");
				Reveal(std::nullopt, false);
			}
		}
	}

	// 0.18.65: the babies she carries: Beeing Female's baby items, with what it recorded at the birth (StorageUtil lists on her)
	namespace Babies
	{
		struct B
		{
			RE::FormID  armor = 0, father = 0;
			float       dob = 0;
			int         sex = -1;
			std::string name;
		};
		std::vector<B> g_list;  // main thread
		bool           g_busy = false;
		int Count() { return static_cast<int>(g_list.size()); }
		std::vector<RE::FormID> Fathers()
		{
			std::vector<RE::FormID> v;
			for (auto& b : g_list) if (b.father) v.push_back(b.father);
			return v;
		}
		void ReadOne(int a_i, int a_n, std::shared_ptr<std::vector<B>> a_out)
		{
			auto pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
			if (a_i >= a_n) {
				SKSE::GetTaskInterface()->AddTask([a_out] { g_list = *a_out; g_busy = false; });
				return;
			}
			auto b = std::make_shared<B>();
			CallStatic("StorageUtil", "FormListGet", [=](const RE::BSScript::Variable& v1) {
				b->armor = AsForm(v1) ? AsForm(v1)->GetFormID() : 0;
				CallStatic("StorageUtil", "FormListGet", [=](const RE::BSScript::Variable& v2) {
					b->father = AsForm(v2) ? AsForm(v2)->GetFormID() : 0;
					CallStatic("StorageUtil", "FloatListGet", [=](const RE::BSScript::Variable& v3) {
						b->dob = v3.IsFloat() ? v3.GetFloat() : 0.0f;
						CallStatic("StorageUtil", "IntListGet", [=](const RE::BSScript::Variable& v4) {
							b->sex = v4.IsInt() ? v4.GetSInt() : -1;
							CallStatic("StorageUtil", "StringListGet", [=](const RE::BSScript::Variable& v5) {
								b->name = v5.IsString() ? std::string(v5.GetString()) : std::string();
								a_out->push_back(*b);
								ReadOne(a_i + 1, a_n, a_out);
							}, pc, std::string("FW.BabyItemName"), static_cast<std::int32_t>(a_i));
						}, pc, std::string("FW.BabyItemSex"), static_cast<std::int32_t>(a_i));
					}, pc, std::string("FW.BabyItemDOB"), static_cast<std::int32_t>(a_i));
				}, pc, std::string("FW.BabyItemFather"), static_cast<std::int32_t>(a_i));
			}, pc, std::string("FW.BabyItemArmor"), static_cast<std::int32_t>(a_i));
		}
		void Refresh()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || g_busy) return;
			g_busy = true;
			CallStatic("StorageUtil", "FormListCount", [](const RE::BSScript::Variable& v) {
				const int n = std::clamp(v.IsInt() ? v.GetSInt() : 0, 0, 12);
				ReadOne(0, n, std::make_shared<std::vector<B>>());
			}, static_cast<RE::TESForm*>(pc), std::string("FW.BabyItemArmor"));
			Later(20.0f, [] { g_busy = false; });  // never stuck
		}
	}

	// 0.18.64: Beeing Female names the player's children "<name> Dovahkiir" (FWChildActor.GetLastName) and puts it back on
	// every load. We keep the first name and give the surname chosen in the MCM: none, the father's, or a house name.
	namespace ChildNames
	{
		constexpr std::string_view kDov = " Dovahkiir";
		constexpr std::string_view kDot = "\xE3\x83\xBB";  // ・
		bool Ascii(const std::string& s) { return std::all_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; }); }
		bool EndsWith(const std::string& s, std::string_view t) { return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0; }
		std::string LastNameOf(RE::Actor* a)
		{
			const char* n = a ? a->GetDisplayFullName() : nullptr;
			if (!n || !*n) return {};
			const std::string s(n);
			std::size_t at = std::string::npos, len = 0;
			if (auto sp = s.rfind(' '); sp != std::string::npos) at = sp, len = 1;
			if (auto dt = s.rfind(kDot); dt != std::string::npos && (at == std::string::npos || dt > at)) at = dt, len = kDot.size();
			if (at == std::string::npos || at == 0 || at + len >= s.size()) return {};
			return s.substr(at + len);
		}
		std::string Surname(RE::FormID a_father)
		{
			if (g_settings.childSurname == 2) return Trim(g_settings.childHouse);
			if (g_settings.childSurname == 1) {
				auto f = a_father ? RE::TESForm::LookupByID<RE::Actor>(a_father) : nullptr;
				if (f && !f->IsPlayerRef()) return LastNameOf(f);
			}
			return {};
		}
		std::string Compose(const std::string& a_first, const std::string& a_last)
		{
			if (a_last.empty()) return a_first;
			return a_first + (Ascii(a_first) && Ascii(a_last) ? std::string(" ") : std::string(kDot)) + a_last;
		}
		// the first name out of whatever is shown now
		std::string FirstOf(std::string a_cur, RE::FormID a_father)
		{
			if (auto p = a_cur.find(kDov); p != std::string::npos) a_cur.erase(p);
			const auto last = Surname(a_father);
			if (!last.empty()) {
				for (std::string_view sep : { std::string_view(" "), kDot }) {
					const std::string tail = std::string(sep) + last;
					if (EndsWith(a_cur, tail)) {
						a_cur.erase(a_cur.size() - tail.size());
						break;
					}
				}
			}
			return Trim(a_cur);
		}
		void Fix(RE::FormID a_child, RE::FormID a_father)
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_child);
			if (!a) return;
			CallStatic("StorageUtil", "GetStringValue",
				[a_child, a_father](const RE::BSScript::Variable& v) {
					const std::string stored = v.IsString() ? std::string(v.GetString()) : std::string();
					SKSE::GetTaskInterface()->AddTask([a_child, a_father, stored] {
						auto a = RE::TESForm::LookupByID<RE::Actor>(a_child);
						if (!a) return;
						const std::string cur = a->GetDisplayFullName() ? a->GetDisplayFullName() : "";
						std::string first = Trim(stored);
						if (first.empty()) first = FirstOf(cur, a_father);
						if (first.empty()) return;
						const auto want = Compose(first, Surname(a_father));
						if (cur != want) {
							a->SetDisplayName(want.c_str(), true);
							Log("child name {:08X}: '{}' -> '{}'", a_child, cur, want);
						}
					});
				},
				static_cast<RE::TESForm*>(a), std::string("FW.Child.Name"), std::string(""));
		}
		void FixLater(RE::FormID a_child, RE::FormID a_father, float a_s) { Later(a_s, [a_child, a_father] { Fix(a_child, a_father); }); }
		// every few seconds (main thread): our children who are around, and any child shown as "... Dovahkiir"
		void Tick()
		{
			for (auto& sl : g_slots) {
				if (sl.state == State::kBorn && sl.actor) {
					auto a = RE::TESForm::LookupByID<RE::Actor>(sl.actor);
					if (a && a->Is3DLoaded()) Fix(sl.actor, sl.father);
				}
			}
			if (auto pl = RE::ProcessLists::GetSingleton()) {
				for (auto& h : pl->highActorHandles) {
					auto a = h.get();
					const char* n = a ? a->GetDisplayFullName() : nullptr;
					if (!n || !EndsWith(n, kDov)) continue;
					auto base = a->GetActorBase();
					if (base && g_slotByBase.count(base->GetFormID())) continue;  // done above
					const RE::FormID id = a->GetFormID();
					CallStatic("StorageUtil", "GetFormValue",
						[id](const RE::BSScript::Variable& v) {
							const RE::FormID fa = AsForm(v) ? AsForm(v)->GetFormID() : 0;
							SKSE::GetTaskInterface()->AddTask([id, fa] { Fix(id, fa); });
						},
						static_cast<RE::TESForm*>(a.get()), std::string("FW.Child.Father"), static_cast<RE::TESForm*>(nullptr));
				}
			}
		}
	}


	// ------------------------------------------------------------------ naming
	void ApplyName(RE::FormID a_actor, const std::string& a_name)
	{
		auto a = RE::TESForm::LookupByID<RE::Actor>(a_actor);
		if (!a || a_name.empty()) {
			return;
		}
		// FWChildActor.SetName stores FW.Child.Name and sets "<name> <last name>"; other children only get the storage + display name
		const bool viaScript = CallMethod(a, "FWChildActor", "SetName", nullptr, std::string(a_name));
		if (!viaScript) {
			CallStatic("StorageUtil", "SetStringValue", nullptr, a, std::string("FW.Child.Name"), std::string(a_name));
			a->SetDisplayName(a_name.c_str(), true);
		}
		if (auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](auto& s) { return s.actor == a_actor; }); it != g_slots.end()) {
			it->named = true;
		}
		Log("named {:08X}: {}", a_actor, a_name);
		Notify(a_name + "と名付けました");
		RE::FormID father = 0;
		if (auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](auto& s) { return s.actor == a_actor; }); it != g_slots.end()) father = it->father;
		Tell::Named(father, a_name);  // 0.18.65
		ChildNames::FixLater(a_actor, father, 1.5f);  // 0.18.64: after FWChildActor has put " Dovahkiir" on it
		ChildNames::FixLater(a_actor, father, 5.0f);
	}

	void PromptName(RE::FormID a_actor)
	{
		auto a = RE::TESForm::LookupByID<RE::Actor>(a_actor);
		if (!a) {
			return;
		}
		if (g_prompting.exchange(true)) {
			return;
		}
		g_promptTick = g_tick;
		std::string current = a->GetDisplayFullName() ? a->GetDisplayFullName() : "";
		{
			RE::FormID father = 0;
			if (auto it = std::find_if(g_slots.begin(), g_slots.end(), [&](auto& s) { return s.actor == a_actor; }); it != g_slots.end()) father = it->father;
			current = ChildNames::FirstOf(current, father);  // 0.18.64: only the first name in the box
		}
		const std::string menu = "UITextEntryMenu";
		Log("name prompt for {:08X} ({})", a_actor, current);
		const bool ok = CallStatic("UIExtensions", "InitMenu",
			[a_actor, current, menu](const RE::BSScript::Variable&) {
				CallStatic("UIExtensions", "SetMenuPropertyString",
					[a_actor, menu](const RE::BSScript::Variable&) {
						CallStatic("UIExtensions", "OpenMenu",
							[a_actor, menu](const RE::BSScript::Variable&) {
								CallStatic("UIExtensions", "GetMenuResultString",
									[a_actor](const RE::BSScript::Variable& v) {
										std::string name = v.IsString() ? std::string(v.GetString()) : "";
										name = Trim(name);
										if (!name.empty()) {
											ApplyName(a_actor, name);
										}
										g_prompting = false;
									},
									std::string(menu));
							},
							std::string(menu), static_cast<RE::TESForm*>(nullptr), static_cast<RE::TESForm*>(nullptr));
					},
					std::string(menu), std::string("text"), std::string(current));
			},
			std::string(menu));
		if (!ok) {
			Log("UIExtensions is not available: cannot open the name box");
			g_prompting = false;
		}
	}

	// 0.18.65: what SkyrimNet is told, so that the people in it know whose child it is (kept in memory; no one is made to speak)
	namespace Tell
	{
		void Event(const std::string& a_text, RE::FormID a_father)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto dad = a_father ? RE::TESForm::LookupByID<RE::Actor>(a_father) : nullptr;
			if (!pc || a_text.empty()) return;
			CallStatic("SkyrimNetApi", "RegisterPersistentEvent", nullptr, std::string(a_text), static_cast<RE::Actor*>(pc), dad);
			Log("skyrimnet: {}", a_text);
		}
		std::string Her()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			return pc && pc->GetDisplayFullName() ? pc->GetDisplayFullName() : "彼女";
		}
		std::string Him(RE::FormID a_father)
		{
			auto dad = a_father ? RE::TESForm::LookupByID<RE::Actor>(a_father) : nullptr;
			return dad && dad->GetDisplayFullName() ? dad->GetDisplayFullName() : std::string();
		}
		void Birth(RE::FormID a_father, const std::string& a_name, int a_sex)
		{
			const auto him = Him(a_father);
			const std::string kind = a_sex == 1 ? "女の子" : a_sex == 0 ? "男の子" : "赤ん坊";
			std::string t = him.empty() ? Her() + "は子を産んだ。" : Her() + "は" + him + "の子を産んだ。";
			t += kind + (a_name.empty() ? "だ。" : "で、名前は" + a_name + "。");
			if (!him.empty()) t += him + "が、この子の父親だ。";
			Event(t, a_father);
		}
		void Named(RE::FormID a_father, const std::string& a_name)
		{
			const auto him = Him(a_father);
			Event(him.empty() ? Her() + "は、わが子を" + a_name + "と名付けた。" : Her() + "は、" + him + "との子を" + a_name + "と名付けた。", a_father);
		}
		void Died(RE::FormID a_father, const std::string& a_name)  // 0.18.68
		{
			const auto him = Him(a_father);
			Event((him.empty() ? Her() + "の子、" : Her() + "と" + him + "の子、") + a_name + "が亡くなった。" + (him.empty() ? std::string() : him + "は、この子の父親だった。"), a_father);
		}
		void Grew(RE::FormID a_father, const std::string& a_name)
		{
			const auto him = Him(a_father);
			Event((him.empty() ? Her() + "の子、" : Her() + "と" + him + "の子、") + a_name + "は、赤ん坊から子供へと育った。", a_father);
		}
	}

	// a text box (UIExtensions), the answer comes back on the main thread
	void TextBox(const std::string& a_current, std::function<void(std::string)> a_done)
	{
		if (g_prompting.exchange(true)) return;
		g_promptTick = g_tick;
		{
			const std::uint64_t t = g_promptTick;  // 0.18.67: the box never came back: do not stay "busy" for good
			Later(60.0f, [t] { if (g_prompting && g_promptTick == t) { g_prompting = false; Log("name box: no answer, freed"); } });
		}
		const std::string menu = "UITextEntryMenu";
		const bool ok = CallStatic("UIExtensions", "InitMenu",
			[a_current, menu, a_done](const RE::BSScript::Variable&) {
				CallStatic("UIExtensions", "SetMenuPropertyString",
					[menu, a_done](const RE::BSScript::Variable&) {
						CallStatic("UIExtensions", "OpenMenu",
							[menu, a_done](const RE::BSScript::Variable&) {
								CallStatic("UIExtensions", "GetMenuResultString",
									[a_done](const RE::BSScript::Variable& v) {
										std::string name = v.IsString() ? std::string(v.GetString()) : "";
										name = Trim(name);
										g_prompting = false;
										if (!name.empty()) SKSE::GetTaskInterface()->AddTask([a_done, name] { a_done(name); });
									},
									std::string(menu));
							},
							std::string(menu), static_cast<RE::TESForm*>(nullptr), static_cast<RE::TESForm*>(nullptr));
					},
					std::string(menu), std::string("text"), std::string(a_current));
			},
			std::string(menu));
		if (!ok) {
			Log("UIExtensions is not available: cannot open the name box");
			g_prompting = false;
		}
	}

	// 0.18.65: naming the baby she carries: the name Beeing Female keeps for it (it is the child's name when it grows)
	void PromptBaby(int a_idx)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) return;
		if (g_settings.nameOnBirth) CallStatic("StorageUtil", "StringListGet",
			[a_idx](const RE::BSScript::Variable& v) {
				const std::string cur = v.IsString() ? std::string(v.GetString()) : std::string();
				SKSE::GetTaskInterface()->AddTask([a_idx, cur] {
					Notify("赤ちゃんが生まれました。名前をつけてください");
					TextBox(cur, [a_idx](std::string name) {
						auto pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
						CallStatic("StorageUtil", "StringListSet", nullptr, pc, std::string("FW.BabyItemName"), static_cast<std::int32_t>(a_idx), std::string(name));
						CallStatic("StorageUtil", "FormListGet",
							[name](const RE::BSScript::Variable& f) {
								const RE::FormID fa = AsForm(f) ? AsForm(f)->GetFormID() : 0;
								SKSE::GetTaskInterface()->AddTask([fa, name] { Tell::Named(fa, name); Babies::Refresh(); });
							},
							pc, std::string("FW.BabyItemFather"), static_cast<std::int32_t>(a_idx));
						Log("baby {} named: {}", a_idx, name);
						Notify(name + "と名付けました");
					});
				});
			},
			static_cast<RE::TESForm*>(pc), std::string("FW.BabyItemName"), static_cast<std::int32_t>(a_idx));
		// SkyrimNet: the birth, with what Beeing Female recorded for this baby
		CallStatic("StorageUtil", "FormListGet",
			[a_idx](const RE::BSScript::Variable& f) {
				const RE::FormID fa = AsForm(f) ? AsForm(f)->GetFormID() : 0;
				CallStatic("StorageUtil", "IntListGet",
					[fa, a_idx](const RE::BSScript::Variable& sx) {
						const int sex = sx.IsInt() ? sx.GetSInt() : -1;
						CallStatic("StorageUtil", "StringListGet",
							[fa, sex](const RE::BSScript::Variable& nm) {
								const std::string name = nm.IsString() ? std::string(nm.GetString()) : std::string();
								SKSE::GetTaskInterface()->AddTask([fa, sex, name] { Tell::Birth(fa, name, sex); });
							},
							static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("FW.BabyItemName"), static_cast<std::int32_t>(a_idx));
					},
					static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("FW.BabyItemSex"), static_cast<std::int32_t>(a_idx));
			},
			static_cast<RE::TESForm*>(pc), std::string("FW.BabyItemFather"), static_cast<std::int32_t>(a_idx));
	}

	bool CanPrompt()
	{
		auto ui = RE::UI::GetSingleton();
		auto pc = RE::PlayerCharacter::GetSingleton();
		return ui && pc && !ui->GameIsPaused() && !ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) && !pc->IsInCombat() && !g_prompting;
	}

	// rename key: whoever the crosshair is on, if Beeing Female knows them as a child
	// 0.18.66: her children can travel with her as ordinary followers (Skyrim's own follower system, DialogueFollower):
	// the usual follower talk (trade, wait, part ways) works for them. While following they are brave enough to fight,
	// and what they took from their father shows in how they fight (once per child).
	// 0.18.68: when one of her children dies: the day is kept on the child (StorageUtil, in the save), the book shows it,
	// and SkyrimNet is told (with the father), so that the people in it remember
	float GameDays();
	namespace KidDeath
	{
		std::unordered_map<RE::FormID, float> g_day;  // child -> the day it died (main thread)
		std::unordered_set<RE::FormID>        g_asked;
		float DayOf(RE::FormID a_kid)
		{
			auto it = g_day.find(a_kid);
			return it == g_day.end() ? -1.0f : it->second;
		}
		void Tick()
		{
			for (auto& sl : g_slots) {
				if (sl.state != State::kApplied || !sl.actor || g_day.count(sl.actor) || g_asked.count(sl.actor)) continue;
				auto a = RE::TESForm::LookupByID<RE::Actor>(sl.actor);
				if (!a || !a->IsDead()) continue;
				g_asked.insert(sl.actor);
				const RE::FormID id = sl.actor, dad = sl.father;
				CallStatic("StorageUtil", "GetFloatValue",
					[id, dad](const RE::BSScript::Variable& v) {
						float day = v.IsFloat() ? v.GetFloat() : 0.0f;
						auto a = RE::TESForm::LookupByID<RE::Actor>(id);
						if (day <= 0.0f) {  // it has just happened
							day = GameDays();
							if (a) CallStatic("StorageUtil", "SetFloatValue", nullptr, static_cast<RE::TESForm*>(a), std::string("BFH.DiedDay"), day);
							const std::string name = a ? ChildNames::FirstOf(a->GetDisplayFullName() ? a->GetDisplayFullName() : "", dad) : std::string();
							Tell::Died(dad, name);
							Log("child {:08X} died (day {:.1f})", id, day);
						}
						g_day[id] = day;
					},
					static_cast<RE::TESForm*>(a), std::string("BFH.DiedDay"), 0.0f);
			}
		}
	}

	// 0.18.68: a small list (UIExtensions) - the answer (index, -1 if none) on the main thread
	void ListMenu(std::vector<std::string> a_items, std::function<void(int)> a_done)
	{
		if (g_prompting.exchange(true)) return;
		g_promptTick = g_tick;
		const std::uint64_t mine = g_promptTick;
		const std::string menu = "UIListMenu";
		CallStatic("UIExtensions", "InitMenu", [a_items, a_done, menu](const RE::BSScript::Variable&) {
			for (int i = 0; i < static_cast<int>(a_items.size()); ++i) {
				CallStatic("UIExtensions", "SetMenuPropertyIndexString", nullptr, std::string(menu), std::string("entryName"), static_cast<std::int32_t>(i), std::string(a_items[i]));
				CallStatic("UIExtensions", "SetMenuPropertyIndexInt", nullptr, std::string(menu), std::string("entryId"), static_cast<std::int32_t>(i), static_cast<std::int32_t>(i));
				CallStatic("UIExtensions", "SetMenuPropertyIndexInt", nullptr, std::string(menu), std::string("entryParent"), static_cast<std::int32_t>(i), static_cast<std::int32_t>(-1));
				CallStatic("UIExtensions", "SetMenuPropertyIndexInt", nullptr, std::string(menu), std::string("entryCallback"), static_cast<std::int32_t>(i), static_cast<std::int32_t>(-1));
			}
			CallStatic("UIExtensions", "SetMenuPropertyInt", [a_done, menu](const RE::BSScript::Variable&) {
				CallStatic("UIExtensions", "OpenMenu", [a_done, menu](const RE::BSScript::Variable&) {
					CallStatic("UIExtensions", "GetMenuResultInt", [a_done](const RE::BSScript::Variable& r) {
						g_prompting = false;
						a_done(r.IsInt() ? r.GetSInt() : -1);
					}, std::string(menu));
				}, std::string(menu), static_cast<RE::TESForm*>(nullptr), static_cast<RE::TESForm*>(nullptr));
			}, std::string(menu), std::string("totalEntries"), static_cast<std::int32_t>(a_items.size()));
		}, std::string(menu));
		Later(60.0f, [mine] { if (g_prompting && g_promptTick == mine) g_prompting = false; });
	}

	namespace Chron { std::uint8_t RollTrait(RE::FormID a_kid, RE::FormID a_father); }
	namespace KidParty
	{
		constexpr RE::FormID kDialogueFollower = 0x000750BA;
		constexpr RE::FormID kCurrentFollowerFaction = 0x0005C84E;
		std::unordered_set<RE::FormID> g_with;  // children we made followers (this session)
		bool Following(RE::Actor* a)
		{
			auto f = RE::TESForm::LookupByID<RE::TESFaction>(kCurrentFollowerFaction);
			return a && f && a->IsInFaction(f);
		}
		RE::FormID FatherOf(RE::FormID a_kid)
		{
			for (auto& sl : g_slots) if (sl.actor == a_kid) return sl.father;
			return 0;
		}
		void Talent(RE::Actor* a)
		{
			const RE::FormID id = a->GetFormID();
			CallStatic("StorageUtil", "GetIntValue",
				[id](const RE::BSScript::Variable& v) {
					if (v.IsInt() && v.GetSInt() != 0) return;
					auto a = RE::TESForm::LookupByID<RE::Actor>(id);
					if (!a) return;
					const auto tr = Chron::RollTrait(id, FatherOf(id));
					auto mod = [a](const char* av, float n) { CallMethod(a, "Actor", "ModActorValue", nullptr, std::string(av), n); };
					switch (tr) {
					case 1: mod("OneHanded", 25.0f); mod("TwoHanded", 15.0f); break;            // 父ゆずりの強い腕
					case 2: mod("Marksman", 25.0f); mod("Sneak", 25.0f); break;                 // すばしこい脚
					case 3:                                                                     // 父の魔力
						mod("Magicka", 50.0f);
						if (auto sp = RE::TESForm::LookupByID<RE::SpellItem>(0x00012FCD)) CallMethod(a, "Actor", "AddSpell", nullptr, static_cast<RE::TESForm*>(sp), false);  // Flames
						if (auto sp = RE::TESForm::LookupByID<RE::SpellItem>(0x00012FCC)) CallMethod(a, "Actor", "AddSpell", nullptr, static_cast<RE::TESForm*>(sp), false);  // Healing
						break;
					case 4: mod("Block", 20.0f); mod("Health", 30.0f); break;                   // 槌の音
					case 5: mod("Health", 80.0f); break;                                        // 丈夫な子
					default: mod("Health", 30.0f); mod("OneHanded", 10.0f); break;
					}
					CallStatic("StorageUtil", "SetIntValue", nullptr, static_cast<RE::TESForm*>(a), std::string("BFH.Talent"), static_cast<std::int32_t>(1));
					Log("kid party: {:08X} talent {}", id, tr);
				},
				static_cast<RE::TESForm*>(a), std::string("BFH.Talent"), static_cast<std::int32_t>(0));
		}
		void Brave(RE::Actor* a, bool a_on)
		{
			auto av = a->AsActorValueOwner();
			const RE::FormID id = a->GetFormID();
			if (a_on) {
				CallStatic("StorageUtil", "SetFloatValue", nullptr, static_cast<RE::TESForm*>(a), std::string("BFH.Conf"), av->GetBaseActorValue(RE::ActorValue::kConfidence));
				CallStatic("StorageUtil", "SetFloatValue", nullptr, static_cast<RE::TESForm*>(a), std::string("BFH.Aggr"), av->GetBaseActorValue(RE::ActorValue::kAggression));
				av->SetBaseActorValue(RE::ActorValue::kConfidence, 3.0f);  // brave
				av->SetBaseActorValue(RE::ActorValue::kAggression, 1.0f);  // aggressive
				CallStatic("StorageUtil", "SetIntValue", nullptr, static_cast<RE::TESForm*>(a), std::string("BFH.Following"), static_cast<std::int32_t>(1));
				g_with.insert(id);
			} else {
				g_with.erase(id);
				CallStatic("StorageUtil", "GetFloatValue", [id](const RE::BSScript::Variable& c) {
					const float conf = c.IsFloat() ? c.GetFloat() : 0.0f;
					CallStatic("StorageUtil", "GetFloatValue", [id, conf](const RE::BSScript::Variable& g) {
						auto a = RE::TESForm::LookupByID<RE::Actor>(id);
						if (!a) return;
						a->AsActorValueOwner()->SetBaseActorValue(RE::ActorValue::kConfidence, conf);
						a->AsActorValueOwner()->SetBaseActorValue(RE::ActorValue::kAggression, g.IsFloat() ? g.GetFloat() : 0.0f);
						CallStatic("StorageUtil", "SetIntValue", nullptr, static_cast<RE::TESForm*>(a), std::string("BFH.Following"), static_cast<std::int32_t>(0));
						Log("kid party: {:08X} back to how it was", id);
					}, static_cast<RE::TESForm*>(RE::TESForm::LookupByID<RE::Actor>(id)), std::string("BFH.Aggr"), 0.0f);
				}, static_cast<RE::TESForm*>(a), std::string("BFH.Conf"), 0.0f);
			}
		}
		void Join(RE::FormID a_kid)
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_kid);
			auto q = RE::TESForm::LookupByID<RE::TESQuest>(kDialogueFollower);
			if (!a || !q) return;
			auto cnt = RE::TESForm::LookupByEditorID<RE::TESGlobal>("PlayerFollowerCount");
			if (cnt && cnt->value >= 1.0f) {
				Notify("もう仲間がいます。先にその人と別れてください");
				return;
			}
			const std::string name = a->GetDisplayFullName() ? a->GetDisplayFullName() : "";
			CallMethod(q, "DialogueFollowerScript", "SetFollower",
				[a_kid, name](const RE::BSScript::Variable&) {
					auto a = RE::TESForm::LookupByID<RE::Actor>(a_kid);
					if (!a) return;
					Brave(a, true);
					Talent(a);
					a->EvaluatePackage();
					Notify(name + "が仲間になった");
					Log("kid party: {:08X} follows her (Skyrim's follower system)", a_kid);
				},
				static_cast<RE::TESObjectREFR*>(a));
		}
		void Leave(RE::FormID a_kid)
		{
			auto q = RE::TESForm::LookupByID<RE::TESQuest>(kDialogueFollower);
			if (!q) return;
			CallMethod(q, "DialogueFollowerScript", "DismissFollower", nullptr, static_cast<std::int32_t>(0), static_cast<std::int32_t>(0));
		}
		// a list (UIExtensions) on her own child: name it, take it along, part ways
		void Menu(RE::FormID a_kid)
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_kid);
			if (!a || g_prompting.exchange(true)) return;
			g_promptTick = g_tick;
			const bool with = Following(a);
			const std::vector<std::string> items = { "名前をつける", with ? "別れる" : "仲間にする", "やめる" };
			const std::string menu = "UIListMenu";
			CallStatic("UIExtensions", "InitMenu", [a_kid, items, with, menu](const RE::BSScript::Variable&) {
				for (int i = 0; i < static_cast<int>(items.size()); ++i) {
					CallStatic("UIExtensions", "SetMenuPropertyIndexString", nullptr, std::string(menu), std::string("entryName"), static_cast<std::int32_t>(i), std::string(items[i]));
					CallStatic("UIExtensions", "SetMenuPropertyIndexInt", nullptr, std::string(menu), std::string("entryId"), static_cast<std::int32_t>(i), static_cast<std::int32_t>(i));
					CallStatic("UIExtensions", "SetMenuPropertyIndexInt", nullptr, std::string(menu), std::string("entryParent"), static_cast<std::int32_t>(i), static_cast<std::int32_t>(-1));
					CallStatic("UIExtensions", "SetMenuPropertyIndexInt", nullptr, std::string(menu), std::string("entryCallback"), static_cast<std::int32_t>(i), static_cast<std::int32_t>(-1));
				}
				CallStatic("UIExtensions", "SetMenuPropertyInt", [a_kid, with, menu](const RE::BSScript::Variable&) {
					CallStatic("UIExtensions", "OpenMenu", [a_kid, with, menu](const RE::BSScript::Variable&) {
						CallStatic("UIExtensions", "GetMenuResultInt", [a_kid, with](const RE::BSScript::Variable& r) {
							g_prompting = false;
							const int pick = r.IsInt() ? r.GetSInt() : -1;
							if (pick == 0) PromptName(a_kid);
							else if (pick == 1) { if (with) Leave(a_kid); else Join(a_kid); }
						}, std::string(menu));
					}, std::string(menu), static_cast<RE::TESForm*>(nullptr), static_cast<RE::TESForm*>(nullptr));
				}, std::string(menu), std::string("totalEntries"), static_cast<std::int32_t>(items.size()));
			}, std::string(menu));
			Later(60.0f, [] { g_prompting = false; });
		}
		// every few seconds: a child who has been sent away (the follower talk) gets back its own nature
		void Tick()
		{
			for (auto it = g_with.begin(); it != g_with.end();) {
				auto a = RE::TESForm::LookupByID<RE::Actor>(*it);
				if (a && !Following(a)) {
					const RE::FormID id = *it;
					++it;
					Brave(a, false);
					Log("kid party: {:08X} parted from her", id);
				} else {
					++it;
				}
			}
			// after a load: our followers are known again from what was saved on them
			for (auto& sl : g_slots) {
				if (sl.state != State::kApplied || !sl.actor || g_with.count(sl.actor)) continue;
				auto a = RE::TESForm::LookupByID<RE::Actor>(sl.actor);
				if (a && Following(a)) g_with.insert(sl.actor);
			}
		}
	}

	void TryRenameTarget()
	{
		auto pick = RE::CrosshairPickData::GetSingleton();
		auto ref = pick ? pick->GetActiveTarget().get() : nullptr;
		auto a = ref ? ref->As<RE::Actor>() : nullptr;
		if (!a) {
			return;
		}
		const RE::FormID id = a->GetFormID();
		CallStatic("StorageUtil", "GetFormValue",
			[id](const RE::BSScript::Variable& v) {
				if (AsForm(v)) {
					auto pc = RE::PlayerCharacter::GetSingleton();
					if (pc && AsForm(v) == pc) KidParty::Menu(id);  // 0.18.66: her own child: name / take along / part
					else PromptName(id);
					return;
				}
				CallStatic("StorageUtil", "GetFormValue",
					[id](const RE::BSScript::Variable& v2) {
						if (AsForm(v2)) {
							PromptName(id);
							return;
						}
						// 0.18.68: a grown man, on her fertile days: she may tell him
						auto a = RE::TESForm::LookupByID<RE::Actor>(id);
						auto npc = a ? a->GetActorBase() : nullptr;
						int st = -1;
						{
							std::scoped_lock l(Womb::g_lock);
							st = Womb::g_data.state;
						}
						if (a && npc && !a->IsChild() && !a->IsPlayerRef() && npc->GetSex() == RE::SEX::kMale && st == 1) {
							ListMenu({ "今日は危ない日だと打ち明ける", "やめる" }, [id](int pick) { if (pick == 0) Intim::Confess(id); });
						}
					},
					RE::TESForm::LookupByID<RE::Actor>(id), std::string("FW.Child.Father"), static_cast<RE::TESForm*>(nullptr));
			},
			a, std::string("FW.Child.Mother"), static_cast<RE::TESForm*>(nullptr));
	}

	void CollectDna();
	namespace Chron { void Inside(RE::FormID a_who); void Conceived(); void Seed(RE::FormID a_who); void How(RE::FormID a_who, std::uint8_t a_how); }
	namespace Birth { void Born(); void Tick(); bool Active(); }
	namespace SpankFlow { bool Begin(RE::FormID a_him, bool a_startThread, const char* a_sex, bool a_punish); void OnScene(const std::string& a_scene, bool a_metaSpank); void ThreadStart(); void ThreadEnd(); bool Active(); bool LoopNow(); void Probe(); }
	namespace Night { void Start(); void Man(RE::FormID a_id); void Act(std::uint32_t a_bits); void Inside(RE::FormID a_who); void Climax(); void Raw(); void End(); void Conceived(RE::FormID a_man); void Reset(); void Write(SKSE::SerializationInterface* a_ser); void Read(SKSE::SerializationInterface* a_ser, std::uint32_t a_len); }
	namespace Intim { void Tick(); void Confess(RE::FormID a_man); }
	namespace Kin { void OnConceive(RE::FormID a_father); void Open(); void Tick(); void Reset(); void Write(SKSE::SerializationInterface* a_ser); void Read(SKSE::SerializationInterface* a_ser, std::uint32_t a_len); }

	void BodyToggle();
	void QueueSnap(std::wstring a_path, float a_x0, float a_y0, float a_x1, float a_y1);  // 0.18.44: taken on the next frame
	void PhotoStart(int a_kind);  // 0.18.46: free-angle photo of her (0 figure, 1 face, 2.. a body part)
	bool PhotoKey(std::uint32_t a_code);
	bool RawKeyHit();
	void QuickOpen();
	bool QuickKey(std::uint32_t a_code);
	std::atomic_bool g_photoSeduce{ false };
	void ShelfToggle();
	void BookToggle();
	void PreviewKey();
	void PreviewTest(int a_sex);
	// 0.18.59: the player's thought on a book, by choice. SkyrimNet's own automatic thought on reading is off; while a book is
	// open, G asks for one, and it comes after the book is closed (nothing is asked of SkyrimNet while the book is open)
	namespace BookVoice
	{
		std::atomic_bool g_open{ false }, g_want{ false };
		inline std::uint32_t Key() { return g_settings.bookVoiceKey; }
	}

	class InputSink : public RE::BSTEventSink<RE::InputEvent*>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
		{
			for (auto e = a_event ? *a_event : nullptr; e; e = e->next) {
				auto b = e->AsButtonEvent();
				if (b && b->IsDown() && BookVoice::g_open.load() && BookVoice::Key() != 0 &&
					((b->GetDevice() == RE::INPUT_DEVICE::kKeyboard && b->GetIDCode() == BookVoice::Key()) || (b->GetDevice() == RE::INPUT_DEVICE::kMouse && 256 + b->GetIDCode() == BookVoice::Key()))) {
					BookVoice::g_want = !BookVoice::g_want.load();
					continue;
				}
				if (b && b->IsDown() && b->GetDevice() == RE::INPUT_DEVICE::kMouse && PhotoKey(256 + b->GetIDCode())) {  // 0.18.46: mouse buttons too (MCM numbers them 256+)
					continue;
				}
				if (b && b->IsDown() && b->GetDevice() == RE::INPUT_DEVICE::kMouse && QuickKey(256 + b->GetIDCode())) {  // 0.18.52
					continue;
				}
				if (!b || b->GetDevice() != RE::INPUT_DEVICE::kKeyboard || !b->IsDown()) {
					continue;
				}
				const auto code = b->GetIDCode();
				if (PhotoKey(code)) {
					continue;
				}
				if (QuickKey(code)) {  // 0.18.52
					continue;
				}
				if (g_settings.rawKey != 0 && code == g_settings.rawKey && RawKeyHit()) {  // 0.18.52
					continue;
				}
				if (g_settings.videoTestKey != 0 && code == g_settings.videoTestKey) {
					static bool odd = false;  // each press: ovulation, conception, ovulation, ...
					Video::Play((odd = !odd) ? L"ovulation" : L"conception");
					continue;
				}
				if (g_settings.previewKey != 0 && code == g_settings.previewKey) {
					auto ui = RE::UI::GetSingleton();
					if (!(ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME) || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)))) {
						SKSE::GetTaskInterface()->AddTask([] { PreviewKey(); });
					}
					continue;
				}
				if (g_settings.bookKey != 0 && code == g_settings.bookKey) {
					auto ui = RE::UI::GetSingleton();
					if (!(ui && (ui->IsMenuOpen(RE::Console::MENU_NAME) || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)))) {
						SKSE::GetTaskInterface()->AddTask([] { BookToggle(); });
					}
					continue;
				}
				if (g_settings.shelfKey != 0 && code == g_settings.shelfKey) {
					auto ui = RE::UI::GetSingleton();
					if (!(ui && (ui->IsMenuOpen(RE::Console::MENU_NAME) || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)))) {
						SKSE::GetTaskInterface()->AddTask([] { ShelfToggle(); });
					}
					continue;
				}
				if (g_settings.bodyKey != 0 && code == g_settings.bodyKey) {
					auto ui = RE::UI::GetSingleton();
					if (!(ui && (ui->IsMenuOpen(RE::Console::MENU_NAME) || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)))) {
						SKSE::GetTaskInterface()->AddTask([] { BodyToggle(); });
					}
					continue;
				}
				if (code != g_settings.renameKey && (g_settings.collectKey == 0 || code != g_settings.collectKey)) {
					continue;
				}
				auto ui = RE::UI::GetSingleton();
				if (ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME))) {
					continue;
				}
				if (code == g_settings.renameKey) {
					SKSE::GetTaskInterface()->AddTask(TryRenameTarget);
				} else {
					SKSE::GetTaskInterface()->AddTask(CollectDna);
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};
	InputSink g_input;


	// ------------------------------------------------------------------ DNA
	// "J" while aiming at an NPC: collect their DNA. Every NPC gets one of the 128 DNA items in BFHeredity.esp, renamed to
	// "<name>の精液（<race>・<n>%）". Using (drinking) it puts it inside: Fill Her Up inflates with that NPC as the injector, and
	// Beeing Female makes the player pregnant by that NPC with the item's chance (30 / 50 / 100 %, fixed per NPC).
	struct Dna
	{
		RE::FormID    item = 0;
		RE::FormID    owner = 0;
		RE::FormID    race = 0;
		std::uint8_t  tier = 0;  // 30 / 50 / 100, 0 = free
		float         lastDay = -100.0f;
		std::string   name;
	};
	std::vector<Dna> g_dna;

	void BuildDna()
	{
		g_dna.clear();
		auto dh = RE::TESDataHandler::GetSingleton();
		for (auto id : PoolData::kDna) {
			if (auto f = dh ? dh->LookupForm<RE::AlchemyItem>(id, kPlugin) : nullptr) {
				Dna d;
				d.item = f->GetFormID();
				g_dna.push_back(d);
			}
		}
		Log("DNA: {} item slots", g_dna.size());
	}

	void NameDnaItem(const Dna& d)
	{
		if (auto f = RE::TESForm::LookupByID<RE::AlchemyItem>(d.item); f && !d.name.empty()) {
			f->SetFullName(d.name.c_str());
		}
	}

	Dna* DnaByItem(RE::FormID a_item)
	{
		for (auto& d : g_dna) {
			if (d.item == a_item && d.tier) {
				return &d;
			}
		}
		return nullptr;
	}

	// ModEvent.Create / Push* / Send, one after another
	using Step = std::function<void(std::int32_t, std::function<void()>)>;
	void RunModEvent(const std::string& a_name, std::vector<Step> a_steps)
	{
		CallStatic("ModEvent", "Create",
			[a_steps](const RE::BSScript::Variable& v) {
				const std::int32_t h = v.IsInt() ? v.GetSInt() : 0;
				if (!h) {
					Log("ModEvent.Create failed");
					return;
				}
				auto steps = std::make_shared<std::vector<Step>>(a_steps);
				auto idx = std::make_shared<std::size_t>(0);
				auto next = std::make_shared<std::function<void()>>();
				*next = [steps, idx, next, h] {
					if (*idx < steps->size()) {
						auto& st = (*steps)[(*idx)++];
						st(h, *next);
					} else {
						CallStatic("ModEvent", "Send", nullptr, h);
					}
				};
				(*next)();
			},
			std::string(a_name));
	}

	Step PushForm(RE::TESForm* f) { return [f](std::int32_t h, std::function<void()> n) { CallStatic("ModEvent", "PushForm", [n](const RE::BSScript::Variable&) { n(); }, h, f); }; }
	Step PushBool(bool b) { return [b](std::int32_t h, std::function<void()> n) { CallStatic("ModEvent", "PushBool", [n](const RE::BSScript::Variable&) { n(); }, h, b); }; }
	Step PushInt(std::int32_t i) { return [i](std::int32_t h, std::function<void()> n) { CallStatic("ModEvent", "PushInt", [n](const RE::BSScript::Variable&) { n(); }, h, i); }; }
	Step PushFloat(float x) { return [x](std::int32_t h, std::function<void()> n) { CallStatic("ModEvent", "PushFloat", [n](const RE::BSScript::Variable&) { n(); }, h, x); }; }
	Step PushString(std::string s) { return [s](std::int32_t h, std::function<void()> n) { CallStatic("ModEvent", "PushString", [n](const RE::BSScript::Variable&) { n(); }, h, std::string(s)); }; }

	// 0.18.11: the playable races (and their vampire forms) in Japanese - the game's own names can be in a script the
	// menu font cannot draw (e.g. Simplified Chinese 诺德人 showed as "??人")
	std::string RaceName(RE::TESRace* r)
	{
		static const std::pair<RE::FormID, const char*> kJa[] = { { 0x013740, "アルゴニアン" }, { 0x013741, "ブレトン" }, { 0x013742, "ダンマー" },
			{ 0x013743, "アルトマー" }, { 0x013744, "インペリアル" }, { 0x013745, "カジート" }, { 0x013746, "ノルド" }, { 0x013747, "オーク" },
			{ 0x013748, "レッドガード" }, { 0x013749, "ボズマー" }, { 0x08883A, "アルゴニアン" }, { 0x08883C, "ブレトン" }, { 0x08883D, "ダンマー" },
			{ 0x088840, "アルトマー" }, { 0x088844, "インペリアル" }, { 0x088845, "カジート" }, { 0x088794, "ノルド" }, { 0x0A82B9, "オーク" },
			{ 0x088846, "レッドガード" }, { 0x088884, "ボズマー" } };
		if (r) {
			for (auto& [id, ja] : kJa) {
				if (r->GetFormID() == id) {
					return ja;
				}
			}
		}
		const char* n = r ? r->GetFullName() : nullptr;
		return n && *n ? n : "?";
	}

	// run a_fn on the main thread after a_seconds
	// 0.18.7: bumped on every load / new game. LaterSave callbacks from the previous save are dropped,
	// so a pending quest stage, reward or leak never lands in a different save after a quick load.
	std::atomic_int g_saveGen{ 0 };
	void            Later(float a_seconds, std::function<void()> a_fn);
	void            LaterSave(float a_seconds, std::function<void()> a_fn)
	{
		const int gen = g_saveGen.load();
		Later(a_seconds, [gen, a_fn] {
			if (gen == g_saveGen.load()) {
				a_fn();
			}
		});
	}
	void Later(float a_seconds, std::function<void()> a_fn)
	{
		std::thread([a_seconds, a_fn] {
			std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(a_seconds * 1000.0f)));
			SKSE::GetTaskInterface()->AddTask(a_fn);
		}).detach();
	}

	bool Anim(RE::Actor* a_actor, const char* a_event)
	{
		if (!a_actor || !g_settings.animations) {
			return false;
		}
		const bool ok = a_actor->NotifyAnimationGraph(a_event);
		Log("anim {} on {:08X}: {}", a_event, a_actor->GetFormID(), ok ? "ok" : "not available");
		return ok;
	}

	void HoldNpc(RE::Actor* a, bool a_hold)
	{
		CallMethod(a, "Actor", "SetDontMove", nullptr, a_hold);
		CallMethod(a, "Actor", "SetRestrained", nullptr, a_hold);
	}

	void HoldPlayer(bool a_hold);

	// controls come back only once the cut-in camera has fully let go: the free camera restores the control state it saw when it
	// was entered (disabled), so enabling them while it is still active leaves the player stuck
	void ReleasePlayerAfterCamera(int a_tries = 0)
	{
		if ((Cutin::g.active || Cutin::g_pending) && a_tries < 60) {
			Later(0.25f, [a_tries] { ReleasePlayerAfterCamera(a_tries + 1); });
			return;
		}
		Later(0.2f, [] { HoldPlayer(false); });
	}

	std::atomic_bool g_holding = false;
	void HoldPlayer(bool a_hold)
	{
		g_holding = a_hold;
		if (a_hold) {
			CallStatic("Game", "DisablePlayerControls", nullptr, true, true, false, false, false, true, true, false, static_cast<std::int32_t>(0));
		} else {
			CallStatic("Game", "EnablePlayerControls", nullptr, true, true, true, true, true, true, true, true, static_cast<std::int32_t>(0));
		}
	}

	// SexLab's voice sounds (SexLab.esm): Male01-04 / Female01-08, each Hot / Medium / Mild
	enum class Heat
	{
		kMild,
		kMedium,
		kHot
	};
	void Voice(RE::Actor* a_actor, Heat a_heat)
	{
		if (!a_actor || !g_settings.sounds) {
			return;
		}
		const bool    female = a_actor->GetActorBase() && a_actor->GetActorBase()->GetSex() == RE::SEX::kFemale;
		const auto    n = static_cast<std::uint32_t>((a_actor->GetFormID() * 2654435761u) >> 16) % (female ? 8u : 4u);
		const auto    first = female ? 0x67546u : 0x6755Eu;
		const auto    off = a_heat == Heat::kHot ? 0u : (a_heat == Heat::kMedium ? 1u : 2u);
		auto          snd = RE::TESDataHandler::GetSingleton()->LookupForm(first + n * 3u + off, "SexLab.esm");
		if (snd) {
			CallMethod(snd, "Sound", "Play", nullptr, static_cast<RE::TESObjectREFR*>(a_actor));
		}
	}

	// keeps voicing a_id every voiceInterval while a_until says so, getting hotter over a_total seconds
	void VoiceLoop(RE::FormID a_id, float a_elapsed, float a_total, std::function<bool()> a_until)
	{
		if (!g_settings.sounds || !a_until()) {
			return;
		}
		const float t = a_total > 0.0f ? a_elapsed / a_total : 1.0f;
		Voice(RE::TESForm::LookupByID<RE::Actor>(a_id), t < 0.4f ? Heat::kMild : (t < 0.8f ? Heat::kMedium : Heat::kHot));
		const float step = std::max(1.0f, g_settings.voiceInterval);
		Later(step, [a_id, a_elapsed, a_total, a_until, step] { VoiceLoop(a_id, a_elapsed + step, a_total, a_until); });
	}

	std::atomic_bool g_dnaBusy = false;
	std::atomic_bool g_collecting = false;
	std::atomic_bool g_inserting = false;
	void             GiveDna(RE::FormID a_id);

	void CollectFrom(RE::Actor* a);
	RE::FormID Own(std::uint32_t a_local);

	// ------------------------------------------------------------------ 0.14.6: an empty vial is needed to catch it
	bool IsEmptyVial(RE::TESBoundObject* a_obj)
	{
		if (!a_obj) {
			return false;
		}
		if (a_obj->GetFormID() == Own(PoolData::kEmptyVial)) {
			return true;
		}
		if (!a_obj->Is(RE::FormType::Misc)) {
			return false;
		}
		const std::string n = a_obj->GetName() ? a_obj->GetName() : "";
		for (const char* k : { "空の小瓶", "空き瓶", "空の瓶", "空瓶", "Empty Bottle", "Empty Vial", "Empty Potion", "empty bottle", "empty vial" }) {
			if (n.find(k) != std::string::npos) {
				return true;
			}
		}
		return false;
	}
	RE::TESBoundObject* FindEmptyVial()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		RE::TESBoundObject* other = nullptr;
		for (auto& [obj, data] : pc->GetInventory([](RE::TESBoundObject& o) { return o.Is(RE::FormType::Misc); })) {
			if (data.first > 0 && IsEmptyVial(obj)) {
				if (obj->GetFormID() == Own(PoolData::kEmptyVial)) {
					return obj;
				}
				other = obj;
			}
		}
		return other;
	}
	bool TakeEmptyVial()
	{
		auto v = FindEmptyVial();
		if (!v) {
			return false;
		}
		RE::PlayerCharacter::GetSingleton()->RemoveItem(v, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
		return true;
	}
	bool NeedVialMissing()
	{
		return g_settings.needVial && !FindEmptyVial();
	}

	void CollectDna()
	{
		auto pick = RE::CrosshairPickData::GetSingleton();
		auto ref = pick ? pick->GetActiveTarget().get() : nullptr;
		CollectFrom(ref ? ref->As<RE::Actor>() : nullptr);
	}

	// 0.18.51: every man has his own stamina and weak spots (stable, from his id, race and level); what she has found out
	// about him is kept in the co-save ('MKNW'). The kinds of touch: hand, mouth, breasts, thighs, the real thing, behind.
	namespace Stud
	{
		enum Act : std::uint32_t { kHand = 1, kMouth = 2, kBreast = 4, kThigh = 8, kVag = 16, kAnal = 32 };
		inline const char* kActName[] = { "手", "口", "胸", "太もも", "本番", "お尻" };
		inline std::atomic<std::uint32_t> g_act{ 0 };    // what her scene does to him right now
		inline float                      g_conquer = 1.0f;  // the next bottle's bonus for how she won him
		struct Know { RE::FormID id = 0; std::uint8_t mask = 0; std::uint8_t tier = 0xFF; std::uint16_t pad = 0; };
		inline std::array<Know, 96> g_know{};
		struct Prof { int tier; float endure; int weak; int weak2; int strong; };
		inline Prof Of(RE::Actor* a)
		{
			Prof p{ 1, 1.0f, 0, -1, 1 };
			if (!a) return p;
			std::uint32_t h = a->GetFormID() * 2654435761u;
			h ^= h >> 15;
			h *= 2246822519u;
			h ^= h >> 13;
			p.weak = static_cast<int>(h % 6);
			p.strong = static_cast<int>((h / 6) % 5);
			if (p.strong >= p.weak) ++p.strong;
			p.weak2 = ((h >> 20) & 3) == 0 ? static_cast<int>((h >> 22) % 6) : -1;
			if (p.weak2 == p.weak || p.weak2 == p.strong) p.weak2 = -1;
			float score = static_cast<float>((h >> 8) % 100);
			if (auto r = a->GetRace(); r && r->GetFormID() == 0x13747) score += 25.0f;  // orc
			if (auto r = a->GetRace(); r && r->GetFormID() == 0x13746) score += 10.0f;  // nord
			score += std::min(30.0f, static_cast<float>(a->GetLevel()) * 0.6f);
			p.tier = score < 45.0f ? 0 : score < 85.0f ? 1 : score < 115.0f ? 2 : 3;
			static constexpr float kEndure[] = { 1.35f, 1.0f, 0.6f, 0.38f };
			p.endure = kEndure[p.tier];
			return p;
		}
		inline const char* TierName(int t) { return t == 0 ? "イきやすい" : t == 1 ? "ふつう" : t == 2 ? "手強い" : "難攻不落"; }
		inline Know* Find(RE::FormID a_id, bool a_make)
		{
			for (auto& k : g_know) if (k.id == a_id) return &k;
			if (!a_make) return nullptr;
			for (auto& k : g_know) if (!k.id) { k = Know{ a_id, 0, 0xFF }; return &k; }
			return &g_know[a_id % g_know.size()];
		}
		inline int Lovers()  // men who have really been inside her (hands, breasts, thighs or a spanking don't count)
		{
			int n = 0;
			for (auto& k : g_know) n += (k.id && (k.pad & 4)) ? 1 : 0;
			return n;
		}
		inline void Flag(RE::FormID a_id, std::uint16_t a_bit) { if (auto k = Find(a_id, true)) k->id = a_id, k->pad |= a_bit; }  // 1 last raw, 2 a condom broke
		inline void Learn(RE::FormID a_id, int a_kind, int a_tier)
		{
			auto k = Find(a_id, true);
			k->id = a_id;
			if (a_kind >= 0) k->mask |= static_cast<std::uint8_t>(1u << a_kind);
			if (a_tier >= 0) k->tier = static_cast<std::uint8_t>(a_tier);
		}
	}
	// ------------------------------------------------------------------ 0.18.54: who he is - his age, his temper, his size
	// Read from his voice type (old / young / brute / sly...), his race and level, and SOS's own bone scale when he is in sight.
	// It colours what he says bare inside her, what she feels, and his diary and her records in the book.
	namespace Persona
	{
		struct P { int age = 1; int mood = 0; int size = 1; };  // age 0 young 1 prime 2 middle 3 old; mood 0 plain 1 rough 2 gentle 3 sly 4 lewd; size 0 small 1 average 2 big
		inline std::unordered_map<RE::FormID, std::uint8_t> g_size;  // seen with SOS: his size (kept for the session)
		inline void SeeSize(RE::Actor* a)
		{
			auto root = a ? a->Get3D(false) : nullptr;
			if (!root) return;
			auto b = root->GetObjectByName("NPC GenitalsBase [GenBase]");
			auto g1 = root->GetObjectByName("NPC Genitals01 [Gen01]");
			if (!b) return;
			const float sc = b->local.scale * (g1 ? g1->local.scale : 1.0f);
			g_size[a->GetFormID()] = static_cast<std::uint8_t>(sc >= 1.12f ? 2 : sc <= 0.9f ? 0 : 1);
		}
		inline P Of(RE::FormID a_id)
		{
			P p;
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_id);
			auto n = a ? a->GetActorBase() : nullptr;
			std::string v, r, race;
			if (n && n->voiceType && n->voiceType->GetFormEditorID()) v = n->voiceType->GetFormEditorID();
			if (a && a->GetRace() && a->GetRace()->GetFormEditorID()) r = a->GetRace()->GetFormEditorID();
			auto has = [&](const char* k) { return v.find(k) != std::string::npos; };
			const std::uint32_t h = a_id * 2654435761u;
			if (has("Old") || has("Elder") || r.find("Elder") != std::string::npos) p.age = 3;
			else if (has("Young")) p.age = 0;
			else if (has("Commander") || has("Condescending") || has("Drunk") || has("Grumpy") || has("Commoner") && (h >> 7) % 3 == 0) p.age = 2;
			else if (a && a->GetLevel() >= 30 && (h >> 9) % 2 == 0) p.age = 2;
			if (has("Brute") || has("Orc") || has("Soldier") || has("Guard") || has("Nord") || has("Bandit") || r.find("Orc") != std::string::npos) p.mood = 1;
			else if (has("EvenToned") || has("Kindly") || has("Eager")) p.mood = 2;
			else if (has("Sly") || has("Condescending") || has("Warlock") || has("Coward")) p.mood = 3;
			else if (has("Drunk") || has("Khajiit")) p.mood = 4;
			else p.mood = static_cast<int>((h >> 11) % 5);
			if (auto it = g_size.find(a_id); it != g_size.end()) p.size = it->second;
			else p.size = r.find("Orc") != std::string::npos || r.find("Nord") != std::string::npos ? ((h >> 13) % 3 ? 2 : 1) : static_cast<int>((h >> 13) % 3);
			return p;
		}
		inline const char* AgeWord(int a) { static const char* k[] = { "若い", "壮年の", "中年の", "老いた" }; return k[std::clamp(a, 0, 3)]; }
		inline const char* SizeTag(int s) { static const char* k[] = { "控えめ", "並", "逞しい" }; return k[std::clamp(s, 0, 2)]; }
		template <class T, std::size_t N>
		inline const char* Pick(const T (&a)[N], std::uint32_t salt) { return a[salt % N]; }

		// ---- in the scene
		inline std::string HerEnter(const P& p, bool a_first, std::uint32_t r)
		{
			if (a_first) {
				static const char* k[4][2] = {
					{ "……若い彼の、はやる熱が、膜も隔てずに押し入ってくる……", "……余裕のない若い腰が、生のまま、いきなり奥まで……" },
					{ "……膜が、ない。彼の形が、そのまま奥まで……熱い……", "……何も隔てない。彼の脈が、じかに入り口を押し広げて……" },
					{ "……親子ほど歳の違う人の、生の熱……逆らえないまま、奥まで……", "……歳上の人の慣れた腰つきで、生のまま、ゆっくり沈められていく……" },
					{ "……皺だらけの手に腰を引かれて……老いた熱が、生のまま沈んでくる……", "……枯れているはずの老人の熱が、膜もなく、奥へ、奥へ……" } };
				return k[p.age][r % 2];
			}
			static const char* k[4][2] = {
				{ "……また、若い彼の生の熱が、がむしゃらに奥を叩く……", "……覚えたての腰が、生のまま、何度も……" },
				{ "……この人の生の形、もう体が覚えてる……", "……迎え入れた瞬間、奥がきゅうっと吸い付いた……" },
				{ "……また、この歳上の人の形に、奥を押し広げられていく……", "……慣れた手つきで脚を開かされて、生のまま、深く……" },
				{ "……枯れない執念が、また生のまま、ゆっくり奥へ……", "……老人のしつこい熱に、もう体が勝手に開いてしまう……" } };
			return k[p.age][r % 2];
		}
		inline std::string HerSize(const P& p)
		{
			if (p.size == 2) return "……っ、太い……入り口が、めいっぱい押し広げられて……";
			if (p.size == 0) return "……ぴったり吸い付くみたいに、隙間なく、彼に絡みつく……";
			return {};
		}
		inline std::string HisEnter(const P& p, std::uint32_t r)
		{
			if (p.age == 2 && r % 2 == 0) return Pick({ "「……娘ほどの歳の子に、生で入れることになるとはな」", "「若い中は、きついな……生だと、余計に」" }, r >> 1);
			if (p.age == 3 && r % 2 == 0) return Pick({ "「ほっほ……この歳で、若い娘の生の味を知るとはのう」", "「おお……若い胎は、こんなに熱かったかのう」" }, r >> 1);
			if (p.age == 0 && r % 2 == 0) return Pick({ "「っ……やばい、すぐ出そうだ……」", "「生って、こんな……っ、うそだろ……」" }, r >> 1);
			static const char* k[5][2] = {
				{ "「……っ、絡みついてくる……」", "「……すごいな、生は」" },
				{ "「……ああ、これだ。ゴム越しとは比べ物にならねぇ」", "「奥まで、ぶち込んでやる」" },
				{ "「……すごく温かい。……痛くないか？」", "「……ゆっくり、動くからな」" },
				{ "「自分から脚を開くとはな。……いい子だ」", "「生で欲しかったんだろう？　顔に書いてある」" },
				{ "「へへ……生の娘っ子は、たまらねぇな」", "「ぬるぬるだ……ほら、聞こえるか、この音」" } };
			return k[p.mood][r % 2];
		}
		inline std::string HerDuring(const P& p, int a_stage, bool a_ovul, std::uint32_t r)
		{
			if (a_ovul && a_stage == 2) return "……今、出されたら……できちゃう……わかってるのに、腰が止まらない……";
			if (a_stage == 1) {
				static const char* k[4] = { "……がむしゃらな若い腰に、何度も奥を突き上げられる……", "……奥を擦られるたび、じかに熱が伝わる……",
					"……落ち着いた腰つきで、弱いところばかり、ねっとり抉られる……", "……老人とは思えないしつこさで、奥ばかり、執拗に……" };
				return k[p.age];
			}
			if (a_stage == 2) return r % 2 ? "……彼の脈まで、わかる……どくどく、中で跳ねてる……" : "……ぐちゅ、ぐちゅって……自分の音が、恥ずかしい……";
			return r % 2 ? "……もう、何も隔てるものがない……ぜんぶ、彼のかたちに……" : "……奥が、彼の先にキスされてるみたいに……吸い付いて、離れない……";
		}
		inline std::string HerFinish(const P& p, std::uint32_t r)
		{
			if (p.age == 2) return "……歳上の人の濃い種が、若い胎の奥に、たっぷりと……";
			if (p.age == 3) return "……老いても衰えない種が、どくどくと、奥へ流し込まれていく……";
			if (p.age == 0) return "……若い勢いのまま、びゅくびゅく、何度も奥に……";
			return r % 2 ? "……熱いのが、奥に……びゅくびゅく注がれて……溢れる……" : "……奥で、彼のが弾けた……中が、彼の熱でいっぱいに……";
		}
		inline std::string HisFinish(const P& p, std::uint32_t r)
		{
			if (p.age == 3) return "「ふぅ……この老いぼれの種、しっかり孕んでくれよ」";
			if (p.age == 2) return "「……若い胎に、出し切ってやったぞ」";
			static const char* k[5][2] = { { "「……っ、出る……！」", "「……全部、中に……」" },
				{ "「……全部、奥で受け止めろ」", "「孕むまで、何度でも注いでやる」" },
				{ "「……っ、ごめん、中に……」", "「……君の中が、気持ちよすぎて……」" },
				{ "「……孕めよ」", "「これで、俺のものだ」" },
				{ "「へへ……一滴残らず、くれてやる」", "「たっぷり出たぞ……溢れさせるなよ」" } };
			return k[p.mood][r % 2];
		}

		// ---- in her book
		inline std::string RawSummary(const P& p, int a_n)
		{
			if (a_n >= 10) return "生でなければ満たされない体に、されてしまった。";
			if (a_n >= 5) {
				static const char* k[4] = { "若い彼は、もう膜の着け方を忘れてしまった。", "もはや膜を着けることを忘れた仲。", "歳の離れた男の形を、もう膜越しには思い出せない。", "老いた男の生の熱なしでは、もう眠れない。" };
				return k[p.age];
			}
			static const char* k[4] = { "余裕のない若い腰に、生のまま突き上げられた。", "膜を隔てず、はじめて彼を奥まで受け入れた。", "親子ほど歳の離れた男に、膜も着けさせず脚を開いた。", "白髪の老人の、枯れぬ執念を生のまま受け入れた。" };
			return k[p.age];
		}
		inline std::string RawEvent(const P& p, int a_nth)
		{
			if (a_nth <= 1) return RawSummary(p, 1);
			static const char* k[] = { "膜を隔てず、また生のまま奥まで受け入れた", "彼の生の熱に、何度も奥を擦り上げられた", "生のまま、彼の形を深く刻み込まれた", "膜もなく、彼の種を奥に塗り込まれた" };
			if (p.age == 2 && a_nth % 3 == 0) return "歳上の男の手管に、生のまま何度も果てさせられた";
			if (p.age == 3 && a_nth % 3 == 0) return "老人のねちっこい腰に、生のまま一晩中弄ばれた";
			return k[a_nth % 4];
		}
		inline std::vector<std::string> Diary(const P& p, int a_raw, bool a_kids, const std::string& a_her)
		{
			if (a_kids) {
				if (p.age == 3) return { "「この老いぼれに、まだ子が授かるとは。」", std::format("「{}の腹は、わしの最後の自慢だ。」", a_her) };
				if (p.age == 2) return { std::format("「あの若い{}が、俺の子を産んだ。」", a_her), "「この歳で、また父親になるとはな。」" };
				return { std::format("「{}が、俺の子を抱いている。」", a_her), "「次の子も、生のまま仕込んでやる。」" };
			}
			if (a_raw <= 0) {
				static const char* k[4] = { "「あいつの肌、まだ指に残ってる。」", "「次は、膜なしで抱いてみたい。」", "「娘ほどの歳の女に、年甲斐もなく……」", "「若い肌に触れたのは、何十年ぶりか。」" };
				return { k[p.age] };
			}
			switch (p.age) {
			case 0: return { std::format("「{}が、生でいいって……頭が真っ白になった。」", a_her), "「次はもっと長くもたせたい。……たぶん無理だ。」" };
			case 2: return { "「娘ほどの歳の女が、自分から脚を開いた。」", "「膜も着けずに沈めると、若い胎が吸い付いてきた。」" };
			case 3: return { std::format("「老いぼれの種を、{}は生のまま欲しがった。」", a_her), "「若い肌の熱を、死ぬまで忘れられそうにない。」" };
			default: break;
			}
			switch (p.mood) {
			case 1: return { std::format("「{}は、生で突くと良い声で鳴く。」", a_her), "「次も、奥にたっぷり出してやる。」" };
			case 2: return { "「膜越しじゃない温もりを、彼女はくれた。」", "「大事にしたいのに、また奥に出してしまった。」" };
			case 3: return { "「自分から生を許した。もう俺のものだ。」", "「次は、孕むまで帰さない。」" };
			case 4: return { "「生の味を知ったら、もう戻れん。」", "「あの奥の吸い付き……思い出すだけで滾る。」" };
			default: return { std::format("「{}の中は、膜越しとはまるで違った。」", a_her), "「また、生で抱きたい。」" };
			}
		}
	}
	float  g_amountMul = 1.0f;  // how the sample was asked for changes how much comes out (strip dance > panties > plain ask)
	namespace Lact { bool Buffed(RE::FormID a_him); }
	void CollectFrom(RE::Actor* a)
	{
		if (!g_settings.dna) {
			return;
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!a || a == pc || a->IsChild()) {
			return;
		}
		auto base = a->GetActorBase();
		auto race = a->GetRace();
		if (!base || !race || !race->HasKeywordString("ActorTypeNPC")) {
			Notify("この相手からは採取できません");
			return;
		}
		if (g_settings.maleOnly && base->GetSex() != RE::SEX::kMale) {
			Notify("男性からのみ採取できます");
			return;
		}
		if (NeedVialMissing()) {
			Notify("空の小瓶を持っていない。これでは受け止められない");
			return;
		}
		if (g_dnaBusy.exchange(true)) {
			return;
		}
		LoadSettings(false);  // MCM changes take effect at once
		const RE::FormID id = a->GetFormID();
		// extraction: animation (when registered), voice, camera, then the DNA drops after collectSeconds
		const bool anim = Anim(a, "dse-sgo-wanking01-01");
		HoldNpc(a, true);
		g_collecting = true;
		VoiceLoop(id, 0.0f, g_settings.collectSeconds, [] { return g_collecting.load(); });
		Camera(a, g_settings.collectSeconds, true, 0.5f);  // close on his hands from the side, round to the front, waist-up, face
		Later(g_settings.collectSeconds, [id, anim] {
			auto a = RE::TESForm::LookupByID<RE::Actor>(id);
			g_collecting = false;
			Voice(a, Heat::kHot);
			if (anim) {
				Anim(a, "dse-sgo-wanking01-03");
			}
			const float mul = std::exchange(g_amountMul, 1.0f);  // keep this ask's amount until the bottle is made
			Later(anim ? 2.5f : 0.5f, [id, anim, mul] {
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				if (anim) {
					Anim(a, "IdleForceDefaultState");
				}
				HoldNpc(a, false);
				Later(1.5f, [id, mul] {  // only once it is over does the bottle appear
					g_amountMul = mul;
					GiveDna(id);
					g_dnaBusy = false;
				});
			});
		});
	}

	double g_aphUntil = 0.0;  // honey oil worked deep: her own fluid comes with it until then
	double g_sureUntil = 0.0;
	std::atomic<RE::FormID> g_spankRawWho{ 0 };  // 0.18.54: the man she let in bare after he spanked her to climax
	double g_spankRawAt = 0.0;
	std::uint32_t g_spankScene = 0;   // ...in which scene
	bool          g_spankSeeded = false;  // ...and he did finish inside her in that same scene
	std::atomic<int> g_spankBred{ 0 };  // how many times she conceived that way (StorageUtil BFH.SpankBred)
	void SpankBredTitle();  // 0.18.54: 孕みの霊薬 - she ovulates, and the first seed inside her takes, without fail, until then
	inline double DaysNow() { auto c = RE::Calendar::GetSingleton(); return c ? c->GetDaysPassed() : 0.0; }
	namespace Oil { void Open(); int Mask(); void Tick(); void Init(); void Load(); void Touch(RE::Actor* a_him, std::uint32_t a_act, std::uint32_t& a_told, bool a_bare); }
	namespace Offer { void Init(); bool Key(std::uint32_t a_code); void OpenFor(RE::FormID a_who); }
	namespace SpTitle { void Tick(); void Load(); }
	namespace Arena { bool GiveUp(); bool Fighting(); void Open(RE::FormID a_who); void Tick(); void Load(); void Init(); void OnSceneEnd(RE::FormID a); bool IsNightHim(RE::FormID a); std::string Tag(RE::FormID a); }
	namespace Kept { void OnRaw(RE::FormID a); void OnInside(RE::FormID a, bool a_anal); void OnSceneEnd(RE::FormID a); void Offer(RE::FormID a); bool IsHim(RE::FormID a); bool PunishNow(); void Tick(); void Load(); void Init(); std::vector<std::string> Cert(RE::FormID a_man, const std::string& a_her); std::string Title(); }
	void SureConceive(RE::FormID a_who, const char* a_why);
	void HipGrow(float a_by);
	float g_virOverride = -1.0f;  // OCum's stored share for the next GiveDnaBF (-1 = ask Beeing Female)
	bool  g_dnaToPlayer = false;  // the next GiveDnaBF puts the bottle straight into her bag (condom contents)

	void GiveDnaBF(RE::FormID id)
	{
		auto a = RE::TESForm::LookupByID<RE::Actor>(id);
		if (!a) {
			return;
		}
		// how much the NPC has stored = Beeing Female's virility (recovers with time since his last sex)
		auto ctrl = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x182A, "BeeingFemale.esm");
		const bool ok = CallMethod(ctrl, "FWController", "GetVirility",
			[id](const RE::BSScript::Variable& v) {
				auto a = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!a) {
					return;
				}
				float vir = g_virOverride >= 0.0f ? g_virOverride : (v.IsFloat() ? v.GetFloat() : 1.0f);
				g_virOverride = -1.0f;
				float mul = std::exchange(g_amountMul, 1.0f);
				if (RE::Calendar::GetSingleton()->GetDaysPassed() < g_aphUntil) {
					mul *= 1.2f;  // heat in the air: he gives more
				}
				if (Lact::Buffed(id)) {
					mul *= 1.35f;  // 0.18.26: fed on her milk, his seed is richer
				}
				mul *= std::exchange(Stud::g_conquer, 1.0f);  // 0.18.51: a hard man won gives richer seed
				vir *= mul;
				if (g_settings.needVial && !TakeEmptyVial()) {
					Notify("空の小瓶がなく、受け止められなかった");
					return;
				}
				const std::uint8_t tier = vir >= g_settings.virility100 ? 100 : (vir >= g_settings.virility50 ? 50 : 30);
				// one item per NPC and grade
				Dna* d = nullptr;
				for (auto& x : g_dna) {
					if (x.tier == tier && x.owner == id) {
						d = &x;
						break;
					}
				}
				if (!d) {
					for (auto& x : g_dna) {
						if (!x.tier) {
							d = &x;
							break;
						}
					}
					if (!d) {
						Notify("精液の保管枠がいっぱいです");
						return;
					}
					auto race = a->GetRace();
					d->tier = tier;
					d->owner = id;
					d->race = race ? race->GetFormID() : 0;
					d->name = std::string(a->GetDisplayFullName() ? a->GetDisplayFullName() : "?") + "の精液（" + RaceName(race) + "・" + std::to_string(tier) + "%）";
					NameDnaItem(*d);
				}
				d->lastDay = RE::Calendar::GetSingleton()->GetDaysPassed();
				bool dropped = false;
				if (auto item = RE::TESForm::LookupByID<RE::AlchemyItem>(d->item)) {
					// the bottle drops at his feet, a little in front of him; the player picks it up
					const bool toPlayer = std::exchange(g_dnaToPlayer, false);
					if (g_settings.dropBottle && !toPlayer) {
						if (auto ref = a->PlaceObjectAtMe(item, false)) {
							const float  h = a->GetAngleZ();
							RE::NiPoint3 at = a->GetPosition() + RE::NiPoint3{ std::sin(h) * 40.0f, std::cos(h) * 40.0f, 12.0f };
							ref->SetPosition(at);
							dropped = true;
						}
					}
					if (!dropped) {
						RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(item, nullptr, 1, nullptr);
					}
				}
				// he has given it: Beeing Female's virility starts recovering from now
				CallStatic("StorageUtil", "SetFloatValue", nullptr, a, std::string("FW.LastSexTime"), d->lastDay);
				Log("DNA collected: {:08X} virility {:.2f} -> {}  {}", id, vir, tier, d->name);
				if (auto g = RE::TESForm::LookupByID<RE::TESGlobal>(Own(PoolData::kCollectCount))) {  // 0.18.17: how many she has collected (opens the bolder ways to ask)
					g->value += 1.0f;
				}
				Notify(dropped ? d->name + "の瓶が足元に落ちた" : d->name + "を採取しました");
				Notify(tier >= 100 ? "量：たっぷり。瓶の口まで白く満ちている" : tier >= 50 ? "量：ふつう。瓶の半分ほど" : "量：少なめ。底に溜まる程度");
			},
			a);
		if (!ok) {
			Notify("Beeing Female が見つからないため、採取できません");
		}
	}

	// the grade always comes from Beeing Female's virility (OCum, OStrands and the like only draw it)
	void GiveDna(RE::FormID id) { GiveDnaBF(id); }

	float g_fhuOwnAt = -1000.0f;  // 0.18.9: real seconds of our own Fill Her Up inflation (the condom check leaves it alone)
	inline float RealSeconds() { return static_cast<float>(RE::GetDurationOfApplicationRunTime()) / 1000.0f; }
	void InjectDna(Dna& d)
	{
		g_fhuOwnAt = RealSeconds();
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto owner = RE::TESForm::LookupByID<RE::Actor>(d.owner);
		Log("DNA used: {} (owner {:08X} {})", d.name, d.owner, owner ? "found" : "missing");
		Chron::Seed(d.owner);
		// Fill Her Up: inflate with the owner as the injector, by Fill Her Up's own amount for his race
		// (StorageUtil "sr.inflater.race.cum.amount" on the race, 0.75 when not set) x the grade x fFHUAmount
		auto race = RE::TESForm::LookupByID<RE::TESRace>(d.race);
		const float grade = d.tier >= 100 ? 1.0f : (d.tier >= 50 ? 0.75f : 0.5f);
		CallStatic("StorageUtil", "GetFloatValue",
			[pc, owner, grade](const RE::BSScript::Variable& v) {
				const float raceAmount = v.IsFloat() ? v.GetFloat() : 0.75f;
				const float amount = raceAmount * grade * g_settings.fhuAmount;
				Log("Fill Her Up: race amount {:.2f} x grade {:.2f} x {:.2f} = {:.2f}", raceAmount, grade, g_settings.fhuAmount, amount);
				RunModEvent("SR_InflateInjectorEvent", { PushForm(pc), PushForm(owner), PushBool(true), PushInt(1), PushFloat(amount), PushInt(2), PushString("") });
			},
			race, std::string("sr.inflater.race.cum.amount"), 0.75f);
		auto ctrl0 = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x182A, "BeeingFemale.esm");
		if (g_settings.naturalConception && owner) {
			// Beeing Female's own sperm: it stays some days, a child only if she ovulates meanwhile, contraception counts
			const float amount = d.tier >= 100 ? 1.0f : (d.tier >= 50 ? 0.6f : 0.35f);
			const bool  ok = CallMethod(ctrl0, "FWController", "AddSperm", nullptr, static_cast<RE::Actor*>(pc), owner, amount);
			Log("DNA: sperm of {:08X} x{:.2f} -> {}", d.owner, amount, ok ? "Beeing Female" : "Beeing Female controller not found");
			if (ok) {
				Womb::Pop("精", Womb::Pluses(amount >= 0.7f ? 3 : amount >= 0.35f ? 2 : 1), Womb::Col(255, 245, 250, 1.0f));
			}
			if (DaysNow() < g_sureUntil) SureConceive(owner->GetFormID(), "a poured bottle");  // 0.18.54
			return;
		}
		// Beeing Female: pregnant by the owner with the DNA's chance
		const int roll = static_cast<int>(std::random_device{}() % 100u);
		if (owner && DaysNow() < g_sureUntil) {  // 0.18.54: the potion: it takes
			SureConceive(owner->GetFormID(), "a poured bottle");
			return;
		}
		if (!owner || roll >= d.tier) {
			Log("DNA: no conception (roll {} / {}%)", roll, d.tier);
			return;
		}
		auto ctrl = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x182A, "BeeingFemale.esm");
		const bool ok = CallMethod(ctrl, "FWController", "Impregnate", nullptr, static_cast<RE::Actor*>(pc), owner, static_cast<std::int32_t>(1));
		Log("DNA: conception by {:08X} (roll {} / {}%) -> {}", d.owner, roll, d.tier, ok ? "sent to Beeing Female" : "Beeing Female controller not found");
	}

	std::deque<RE::FormID> g_pendingDna;
	std::multiset<RE::FormID> g_shelfPour;  // 0.18.48: bottles poured from the shelf leave her bag only when the scene starts

	// ------------------------------------------------------------------ pregnancy items (0.6)
	RE::FormID Own(std::uint32_t a_local)
	{
		auto f = RE::TESDataHandler::GetSingleton()->LookupForm(a_local, kPlugin);
		return f ? f->GetFormID() : 0;
	}
	RE::TESQuest* BFController() { return RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x182A, "BeeingFemale.esm"); }
	float         GameDays()
	{
		auto c = RE::Calendar::GetSingleton();
		return c ? c->GetDaysPassed() : 0.0f;
	}

	// Beeing Female's state of the player: 0 follicular, 1 ovulation, 2 luteal, 3 menstruation, 4-7 pregnant (trimesters, labour), 8 recovery
	void CycleState(std::function<void(int)> a_cb)
	{
		CallStatic(
			"StorageUtil", "GetIntValue", [a_cb](const RE::BSScript::Variable& v) { a_cb(v.IsInt() ? v.GetSInt() : -1); },
			static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("FW.CurrentState"), static_cast<std::int32_t>(-1));
	}

	double g_ovulationDue = 0.0;  // game days; the gentle drug's ovulation (co-save)

	// whether a drug can still start an ovulation in this cycle; says why not
	bool DrugCanWork(int a_state)
	{
		if (a_state < 0) {
			Notify("体に変化はなかった（Beeing Female の状態が分からない）");
		} else if (a_state >= 4) {
			Notify("……お腹の子がいる今は、何も起こらないようだ");
		} else if (a_state == 1) {
			Notify("もう体は準備ができている気がする");
		} else if (a_state == 2) {
			Notify("今の周期では、もう効かないようだ");
		} else {
			return true;
		}
		return false;
	}

	void StartOvulation(const char* a_why)
	{
		CallMethod(BFController(), "FWController", "ChangeState", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), static_cast<std::int32_t>(1));
		Log("cycle: ovulation started by {}", a_why);
		Notify("お腹の奥が、じんわりと熱い……");
	}

	void UseDrugInstant()
	{
		CycleState([](int st) {
			if (DrugCanWork(st)) {
				StartOvulation("the instant drug");
			}
		});
	}

	void UseDrugGentle()
	{
		CycleState([](int st) {
			if (!DrugCanWork(st)) {
				return;
			}
			if (g_ovulationDue > 0.0) {
				Notify("前の薬がまだ効いている途中だ");
				return;
			}
			static std::mt19937 s_rng{ std::random_device{}() };
			const float lo = std::max(g_settings.gentleMinHours, 0.0f), hi = std::max(g_settings.gentleMaxHours, lo);
			const float hours = std::uniform_real_distribution<float>(lo, hi)(s_rng);
			g_ovulationDue = GameDays() + hours / 24.0;
			Log("cycle: the gentle drug works in {:.1f} h", hours);
			Notify("苦い薬だ……効くまで、少し時間がかかりそうだ");
		});
	}

	void CheckGentleDrug()
	{
		if (g_ovulationDue <= 0.0 || GameDays() < g_ovulationDue) {
			return;
		}
		g_ovulationDue = 0.0;
		CycleState([](int st) {
			if (st == 0 || st == 3) {
				StartOvulation("the gentle drug");
			}
		});
	}

	// SexLab Aroused exposure through its "slaUpdateExposure" mod event (Blush When Aroused reads it and reddens her face)
	void Blush(float a_amount)
	{
		if (!g_settings.blush || !RE::TESDataHandler::GetSingleton()->LookupModByName("SexLabAroused.esm")) {
			return;
		}
		CallStatic(
			"ModEvent", "Create",
			[a_amount](const RE::BSScript::Variable& v) {
				const std::int32_t h = v.IsInt() ? v.GetSInt() : 0;
				if (!h) {
					return;
				}
				CallStatic(
					"ModEvent", "PushForm",
					[h, a_amount](const RE::BSScript::Variable&) {
						CallStatic(
							"ModEvent", "PushFloat",
							[h](const RE::BSScript::Variable&) { CallStatic("ModEvent", "Send", nullptr, h); },
							h, a_amount);
					},
					h, static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()));
			},
			std::string("slaUpdateExposure"));
	}

	// ------------------------------------------------------------------ quest: Bal's Mark
	struct BalState
	{
		double       start = 0.0;  // game day the curse took hold (0 = none)
		std::int32_t qstage = 0;   // our copy of the quest's stage
		std::uint8_t trials = 0;   // 1 Dibella, 2 Mara, 4 the tainted blood
		std::uint8_t slow = 0;     // the Vigilant's charm: half speed
		std::uint8_t spawned = 0;  // the first avatar has appeared
		std::uint8_t final = 0;    // the ritual's avatar is out
		std::uint8_t dormant = 0;  // lifted by the short road (the root sleeps)
		std::uint8_t blood = 0;    // a vampire already carries the tainted blood
	};
	BalState     g_bal;
	std::int32_t g_balShown = -1;  // stage * 2 + glow, as worn now
	// 0.9: relapse, the Vigilant's road, the champion, the dark road (separate record so older saves still load)
	struct BalExtra
	{
		double        failDay = 0.0;      // DA10 failed: the nightmare comes a couple of days later
		double        dormantAt = 0.0;    // the short road put the anchor to sleep
		double        stage4Since = 0.0;  // the mark has been complete since
		double        nextChamp = 0.0;    // the champion's next visit
		RE::FormID    lastSpawn = 0;      // the avatar we placed last (ref)
		RE::FormID    champRef = 0;       // the champion now out (ref)
		std::uint16_t vigMask = 0;        // Vigilant main quests already counted
		std::uint8_t  relapsed = 0;
		std::uint8_t  cured = 0;          // the root is gone (stage 100)
		std::uint8_t  dark = 0;           // yielded (stage 200)
		std::uint8_t  chSeen = 0;         // the mark answered Coldharbour
		std::uint8_t  alliesOut = 0;      // Karen, Lilian and Taranis came to the fight
	};
	std::vector<RE::FormID> g_spirits;  // their refs, this session
	BalExtra g_balx;

	RE::TESQuest* BalQuest() { return RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(PoolData::kBalQuest, kPlugin); }
	void          BalStage(std::int32_t a_stage)
	{
		g_bal.qstage = a_stage;
		if (auto q = BalQuest()) {
			CallMethod(q, "Quest", "SetCurrentStageID", nullptr, a_stage);
		}
		Log("bal: stage {}", a_stage);
	}
	void BalObjective(std::int32_t a_index, bool a_done)
	{
		if (auto q = BalQuest()) {
			if (a_done) {
				CallMethod(q, "Quest", "SetObjectiveCompleted", nullptr, a_index, true);
			} else {
				CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, a_index, true, false);
			}
		}
	}
	void Fade(float a_hold)
	{
		CallStatic("Game", "FadeOutGame", nullptr, true, true, 0.0f, 1.2f);
		Later(a_hold, [] { CallStatic("Game", "FadeOutGame", nullptr, false, true, 0.0f, 1.5f); });
	}
	int BalCurseStage()
	{
		if (g_bal.start <= 0.0 || g_bal.dormant) {
			return 0;
		}
		const double rate = g_bal.slow ? 0.5 : 1.0;
		const double p = (GameDays() - g_bal.start) * rate / std::max(0.5f, g_settings.markDays);
		return std::clamp(1 + static_cast<int>(p), 1, 4);
	}
	void BalWear(int a_stage, bool a_glow)
	{
		const std::int32_t key = a_stage * 2 + (a_glow ? 1 : 0);
		if (key == g_balShown) {
			return;
		}
		g_balShown = key;
		auto        pc = static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton());
		std::string name = g_settings.markName;
		for (const char* sec : { "LewdMarks", "LewdMarks-glow" }) {
			CallStatic("SlaveTats", "simple_remove_tattoo", nullptr, pc, std::string(sec), name, true, true);
		}
		if (a_stage > 0) {
			static const float kAlpha[] = { 0.35f, 0.55f, 0.8f, 1.0f };
			CallStatic("SlaveTats", "simple_add_tattoo", nullptr, pc, std::string(a_glow ? "LewdMarks-glow" : "LewdMarks"), name, static_cast<std::int32_t>(0), true, true, kAlpha[std::clamp(a_stage, 1, 4) - 1]);
		}
		CallStatic("SlaveTats", "synchronize_tattoos", nullptr, pc, true);
		Log("bal: mark stage {} glow {}", a_stage, a_glow);
	}
	// Molag Bal himself when Vigilant is installed (its Coldharbour boss, no scripts on it); else our Dremora avatar
	RE::TESNPC* BalVigilantBoss() { return RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESNPC>(0x08DE94, "Vigilant.esm"); }
	bool IsBalAvatar(RE::Actor* a)
	{
		if (!a) {
			return false;
		}
		auto base = a->GetActorBase();
		return a->GetFormID() == g_balx.lastSpawn || a->GetFormID() == g_balx.champRef || (base && base->GetFormID() == Own(PoolData::kBalAvatar));
	}
	// the Vigilant's own Molag Bal, met in Coldharbour (not one we placed)
	bool IsVigilantMolagBal(RE::Actor* a)
	{
		auto boss = BalVigilantBoss();
		return a && boss && a->GetActorBase() == boss && !IsBalAvatar(a);
	}
	RE::TESObjectREFR* SpawnAvatar(RE::TESObjectREFR* a_at, float a_dx, float a_dy, float a_scale, bool a_dremora = false)
	{
		RE::TESNPC* npc = a_dremora ? nullptr : BalVigilantBoss();
		if (npc) {
			a_scale = 1.0f;  // the boss is already tall
		} else {
			npc = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESNPC>(PoolData::kBalAvatar, kPlugin);
		}
		if (!a_at || !npc) {
			return nullptr;
		}
		auto ref = a_at->PlaceObjectAtMe(npc, false);
		if (!ref) {
			return nullptr;
		}
		RE::TESObjectREFR* r = ref.get();
		g_balx.lastSpawn = r->GetFormID();
		CallMethod(r, "ObjectReference", "MoveTo", nullptr, a_at, a_dx, a_dy, 0.0f, true);
		CallMethod(r, "ObjectReference", "SetScale", nullptr, a_scale);
		CallMethod(r, "Actor", "StartCombat", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()));
		return r;
	}
	void Face(std::int32_t a_mood, std::int32_t a_strength, std::int32_t a_eyes);

	// the curse taking hold: she sinks to her knees, black smoke is drawn into her lower belly, the mark surfaces.
	// a_full = first time (long); relapse uses the short one
	// attach a vanilla art object to the lower belly so the effect converges there instead of on the whole body
	void BellyArt(RE::FormID a_art, float a_seconds)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto art = RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSArtObject>(a_art, "Skyrim.esm");
		auto root = pc ? pc->Get3D(false) : nullptr;
		if (!art || !root) {
			return;
		}
		RE::NiAVObject* node = root->GetObjectByName("NPC Belly");
		if (!node) {
			node = root->GetObjectByName("NPC Pelvis [Pelv]");
		}
		if (!node) {
			node = root->GetObjectByName("NPC Spine [Spn0]");
		}
		pc->ApplyArtObject(art, a_seconds, nullptr, false, false, node, false);
	}
	// a short swell of the belly, as if something went in
	void BellyPulse(float a_amount)
	{
		auto ref = static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton());
		CallStatic("NiOverride", "SetBodyMorph", nullptr, ref, std::string("PregnancyBelly"), std::string("BFHeredity.Curse"), a_amount);
		CallStatic("NiOverride", "UpdateModelWeight", nullptr, ref);
		Later(0.45f, [ref] {
			CallStatic("NiOverride", "ClearBodyMorph", nullptr, ref, std::string("PregnancyBelly"), std::string("BFHeredity.Curse"));
			CallStatic("NiOverride", "UpdateModelWeight", nullptr, ref);
		});
	}

	void BalCurseFx(bool a_full)
	{
		auto  pc = static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton());
		auto  ref = static_cast<RE::TESObjectREFR*>(pc);
		auto* dh = RE::TESDataHandler::GetSingleton();
		const float len = a_full ? 6.0f : 3.5f;
		HoldPlayer(true);
		// camera: circles from her side to the front, settles on the belly, ends on her face
		Camera(pc, len, true, 0.5f, 1u << (49 - 30));
		if (auto idle = dh->LookupForm<RE::TESIdleForm>(0x0E8E52, "Skyrim.esm")) {  // IdleKneelingEnter
			CallMethod(pc, "Actor", "PlayIdle", nullptr, idle);
		}
		if (auto imod = dh->LookupForm<RE::TESImageSpaceModifier>(0x10F503, "Skyrim.esm")) {  // NightingaleStrifeCastImod: dark pulse
			CallMethod(imod, "ImageSpaceModifier", "Apply", nullptr, a_full ? 1.0f : 0.6f);
		}
		if (auto vfx = dh->LookupForm<RE::BGSReferenceEffect>(0x10F506, "Skyrim.esm")) {  // NightingaleStrifeAbsorbTargetVFX: dark streams drawn in
			CallMethod(vfx, "VisualEffect", "Play", nullptr, ref, len * 0.7f, static_cast<RE::TESObjectREFR*>(nullptr));
		}
		if (auto sh = dh->LookupForm<RE::TESEffectShader>(0x075272, "Skyrim.esm")) {  // ReanimateFXShader: black-violet haze on the body
			CallMethod(sh, "EffectShader", "Play", nullptr, ref, len * 0.45f);  // only at first, then it gathers at the belly
		}
		// the haze gathers and is drawn into the lower belly
		Later(len * 0.15f, [len] {
			BellyArt(0x10F507, len * 0.35f);  // NightingaleStrifeAbsorbTargetPointFX: dark point the streams converge on
			BellyArt(0x0531AE, len * 0.35f);  // SoulTrapTargetPointFX: violet swirl sinking in
		});
		Face(9, 70, 30);  // fear
		CallStatic("Game", "ShakeCamera", nullptr, static_cast<RE::TESObjectREFR*>(nullptr), 0.25f, len * 0.4f);
		CallStatic("Game", "ShakeController", nullptr, 0.3f, 0.5f, len * 0.4f);
		Later(len * 0.45f, [len] {
			Blush(35);
			Face(11, 80, 60);  // pain / sorrow, eyes half shut
			CallStatic("Game", "ShakeCamera", nullptr, static_cast<RE::TESObjectREFR*>(nullptr), 0.5f, 0.6f);
			CallStatic("Game", "ShakeController", nullptr, 0.6f, 0.8f, 0.5f);
			BellyPulse(0.12f);
			BalWear(1, true);  // mark surfaces, glowing
		});
		Later(len, [] {
			auto pc = static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton());
			if (auto idle = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESIdleForm>(0x0E8E53, "Skyrim.esm")) {  // IdleKneelingExit
				CallMethod(pc, "Actor", "PlayIdle", nullptr, idle);
			}
			Face(-1, 0, -1);
			ReleasePlayerAfterCamera();
		});
		Later(len + 4.0f, [] { BalWear(BalCurseStage(), false); });
	}

	void BalBegin()
	{
		BalCurseFx(true);
		Notify("黒い煙が下腹部に染み込んでいく……");
		Later(3.0f, [] {
			g_bal.start = GameDays();
			BalStage(10);
			Later(2.0f, [] {
				Notify("「勝ったのはお前だ。だが、お前の胎はもう我がものだ」");
				BalStage(20);
				BalObjective(20, false);
			});
		});
	}
	void BalTrial(std::uint8_t a_bit, std::int32_t a_stage)
	{
		g_bal.trials |= a_bit;
		BalStage(a_stage);
		BalObjective(a_stage, true);
		// the mark fades by one stage: progress set back to the start of the stage below
		const int    now = BalCurseStage();
		const double rate = g_bal.slow ? 0.5 : 1.0;
		const double p = std::max(0, now - 2) * static_cast<double>(std::max(0.5f, g_settings.markDays));
		g_bal.start = GameDays() - p / rate;
		Notify("紋様が少し薄くなった");
		if ((g_bal.trials & 7) == 7) {
			Later(2.0f, [] {
				BalStage(50);
				BalObjective(50, false);
			});
		}
	}
	void          BalCure();
	bool          HasVigilant();
	std::uint16_t VigilantDoneMask();
	void          BalEnd()
	{
		if (g_balx.relapsed) {  // second ritual (no Vigilant installed): the root goes too
			BalCure();
			return;
		}
		g_balx.dormantAt = GameDays();
		g_balx.vigMask = HasVigilant() ? VigilantDoneMask() : 0;
		g_bal.dormant = 1;
		g_bal.final = 0;
		BalWear(0, false);
		BalStage(60);
		BalObjective(50, true);
		Notify("胎に繋がれた鎖が砕けた。紋様がゆっくりと消えていく……");
	}

	// Vigilant main quests: the Skyrim chapters, Children of Oblivion, Coldharbour
	constexpr RE::FormID kVigQuests[] = { 0x005CE2, 0x005CE3, 0x006271, 0x00627F, 0x0082EA, 0x0098C9, 0x009E68, 0x00A3FE,
		0x00EA8A, 0x00EFF7, 0x011B75, 0x065932, 0x12F24E, 0x1363DB, 0x08F2F4 };
	std::uint16_t VigilantDoneMask()
	{
		std::uint16_t m = 0;
		auto          dh = RE::TESDataHandler::GetSingleton();
		for (std::size_t i = 0; i < std::size(kVigQuests); ++i) {
			auto q = dh->LookupForm<RE::TESQuest>(kVigQuests[i], "Vigilant.esm");
			if (q && q->IsCompleted()) {
				m |= static_cast<std::uint16_t>(1u << i);
			}
		}
		return m;
	}
	bool HasVigilant() { return RE::TESDataHandler::GetSingleton()->LookupModByName("Vigilant.esm") != nullptr; }

	void BalCure()
	{
		for (auto id : g_spirits) {
			if (auto r = RE::TESForm::LookupByID<RE::TESObjectREFR>(id)) {
				CallMethod(r, "ObjectReference", "Disable", nullptr, true);
			}
		}
		g_spirits.clear();
		g_balx.cured = 1;
		g_balx.relapsed = 0;
		g_bal.dormant = 1;
		g_bal.final = 0;
		BalWear(0, false);
		BalStage(100);
		BalObjective(70, true);
		BalObjective(80, true);
		BalObjective(85, true);
		BalObjective(50, true);
		if (auto q = BalQuest()) {
			CallMethod(q, "Quest", "CompleteQuest", nullptr);
		}
		Fade(2.5f);
		Notify("錨は根ごと砕けた。胎は、もう誰のものでもない");
	}

	void BalCurseFx(bool a_full);
	void BalRelapse(const char* a_why)
	{
		if (!g_bal.dormant || g_balx.cured || g_balx.dark || g_balx.dormantAt <= 0.0) {
			return;
		}
		Log("bal: relapse ({})", a_why);
		g_bal.dormant = 0;
		g_balx.relapsed = 1;
		g_balx.vigMask = VigilantDoneMask();
		const double rate = g_bal.slow ? 0.5 : 1.0;
		g_bal.start = GameDays() - std::max(0.5f, g_settings.markDays) / rate;  // back at stage 2
		g_balShown = -1;
		BalStage(70);
		BalObjective(70, false);
		Notify(a_why);
		BalCurseFx(false);
	}

	void BalDark()
	{
		g_balx.dark = 1;
		g_bal.slow = 0;
		g_bal.start = GameDays() - 10.0 * std::max(0.5f, g_settings.markDays);  // stays complete
		BalStage(200);
		if (auto q = BalQuest()) {
			CallMethod(q, "Quest", "CompleteQuest", nullptr);
		}
		Blush(40.0f);
		BalCurseFx(false);
		Notify("「よかろう。お前の胎は、永遠に我が主のものだ」");
	}

	void BalChampion()
	{
		auto msg = RE::TESForm::LookupByID(Own(PoolData::kBalChampionMsg));
		if (!msg) {
			return;
		}
		g_balx.nextChamp = GameDays() + 1.0;  // not again while the box is up
		CallMethod(msg, "Message", "Show",
			[](const RE::BSScript::Variable& v) {
				const int pick = v.IsInt() ? v.GetSInt() : 0;
				if (pick == 1) {
					BalDark();
					return;
				}
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (auto r = SpawnAvatar(pc, 0.0f, 500.0f, 1.2f, true)) {
					g_balx.champRef = r->GetFormID();
					r->SetDisplayName("モラグ・バルの勇者", true);
				}
				g_balx.nextChamp = GameDays() + 5.0;
			},
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	// every poll: the first avatar at the altar, the mark's stage and glow
	void CheckBal()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) {
			return;
		}
		if (!g_bal.spawned && g_bal.start <= 0.0) {
			auto da10 = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x22F08, "Skyrim.esm");
			auto cell = pc->GetParentCell();
			if (da10 && da10->GetCurrentStageID() >= 200 && da10->GetCurrentStageID() < 500 && cell && cell->GetFormID() == 0x18BE9) {
				if (SpawnAvatar(RE::TESForm::LookupByID<RE::TESObjectREFR>(0xC7B73), 220.0f, 0.0f, 1.3f)) {
					g_bal.spawned = 1;
					Notify("「我が器にふさわしいか、試してやろう」");
					Log("bal: avatar at the altar");
				}
			}
		}
		const float now = GameDays();
		// failure route: DA10 failed -> nightmare a couple of days later (see the sleep sink)
		if (!g_bal.spawned && g_bal.start <= 0.0 && g_balx.failDay <= 0.0) {
			auto da10 = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x22F08, "Skyrim.esm");
			if (da10 && da10->GetCurrentStageID() >= 500) {
				g_balx.failDay = now;
				Log("bal: DA10 failed, nightmare pending");
			}
		}
		if (g_bal.dormant && g_bal.start > 0.0 && g_balx.dormantAt <= 0.0 && !g_balx.cured && !g_balx.dark) {
			g_balx.dormantAt = now;  // a 0.8 save, lifted before this version
			g_balx.vigMask = HasVigilant() ? VigilantDoneMask() : 0;
		}
		// the sleeping anchor wakes
		if (g_bal.dormant && !g_balx.cured && !g_balx.dark && g_balx.dormantAt > 0.0) {
			static auto sanguinare = RE::TESDataHandler::GetSingleton()->LookupForm<RE::SpellItem>(0x0B8780, "Skyrim.esm");
			if (sanguinare && pc->HasSpell(sanguinare)) {
				BalRelapse("噛まれた首筋から、下腹部へ冷たい疼きが走る。紋様が戻ってきた……");
				return;
			}
			if (now - g_balx.dormantAt >= 30.0f) {
				Fade(2.0f);
				BalRelapse("夢の中で囁きが聞こえた。「まだ終わっていない」……目覚めると、紋様が戻っていた");
				return;
			}
			if (HasVigilant() && (VigilantDoneMask() & ~g_balx.vigMask)) {
				BalRelapse("モラグ・バルの手下と戦ううちに、下腹部が疼き始めた。紋様が戻ってきた……");
				return;
			}
			CycleState([](int c) {
				if (c >= 4 && c <= 7) {
					BalRelapse("身ごもった瞬間、下腹部に紋様が浮かび上がった……");
				}
			});
		} else if (g_bal.dormant) {
			g_balx.vigMask = HasVigilant() ? VigilantDoneMask() : 0;  // baseline while asleep
		}
		const int st = BalCurseStage();
		if (st == 0) {
			if (g_balShown > 0) {
				BalWear(0, false);
			}
			return;
		}
		// the Vigilant's road: each main quest done thins the mark; Coldharbour wakes it
		if (g_balx.relapsed && g_bal.qstage == 80 && g_settings.spiritAllies) {
			auto fall = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x00EFF7, "Vigilant.esm");  // "Endless Fall": mother, daughter, the cursed knight
			if (fall && fall->IsCompleted()) {
				BalObjective(80, true);
				BalStage(85);
				BalObjective(85, false);
				Notify("カレンとリリアン、呪われた騎士タラニスの魂が囁いた。「コールドハーバーで、私たちも共に」");
			}
		}
		if (g_bal.qstage == 85 && !g_balx.alliesOut && pc->IsInCombat()) {
			auto boss = BalVigilantBoss();
			if (auto pl = RE::ProcessLists::GetSingleton(); boss && pl) {
				for (auto& h : pl->highActorHandles) {
					auto a = h.get();
					if (!a || a->IsDead() || a->GetActorBase() != boss || IsBalAvatar(a.get()) || a->GetPosition().GetDistance(pc->GetPosition()) > 5000.0f) {
						continue;
					}
					g_balx.alliesOut = 1;
					auto* dh = RE::TESDataHandler::GetSingleton();
					auto  ghost = dh->LookupForm<RE::TESEffectShader>(0x03B6CB, "Skyrim.esm");  // GhostFXShader
					const RE::FormID who[3] = { 0x170A33, 0x170A32, 0x170A31 };  // mother, daughter, knight (Vigilant's own spirits of them)
					const float      off[3][2] = { { -220.0f, -120.0f }, { 220.0f, -120.0f }, { 0.0f, 260.0f } };
					for (int i = 0; i < 3; ++i) {
						auto npc = dh->LookupForm<RE::TESNPC>(who[i], "Vigilant.esm");
						auto ref = npc ? pc->PlaceObjectAtMe(npc, false) : nullptr;
						if (!ref) {
							continue;
						}
						RE::TESObjectREFR* r = ref.get();
						g_spirits.push_back(r->GetFormID());
						CallMethod(r, "ObjectReference", "MoveTo", nullptr, static_cast<RE::TESObjectREFR*>(pc), off[i][0], off[i][1], 0.0f, true);
						CallMethod(r, "Actor", "SetPlayerTeammate", nullptr, true, true);
						CallMethod(r, "Actor", "IgnoreFriendlyHits", nullptr, true);
						if (ghost) {
							CallMethod(ghost, "EffectShader", "Play", nullptr, r, -1.0f);
						}
						CallMethod(r, "Actor", "StartCombat", nullptr, a.get());
					}
					Notify("「娘には指一本触れさせない」「お母さん、一緒に！」「我が剣、今度こそ主のために」");
					break;
				}
			}
		}
		if (g_balx.relapsed && g_bal.qstage >= 80 && g_bal.qstage < 100) {
			const std::uint16_t m = VigilantDoneMask();
			if (const std::uint16_t fresh = m & ~g_balx.vigMask) {
				g_balx.vigMask = m;
				const double rate = g_bal.slow ? 0.5 : 1.0;
				g_bal.start = std::min(static_cast<double>(now), g_bal.start + 0.5 * std::max(0.5f, g_settings.markDays) / rate);
				Notify("警戒者として戦うたび、紋様が少し薄くなる");
			}
			auto ch = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x12F24E, "Vigilant.esm");
			if (!g_balx.chSeen && ch && (ch->IsRunning() || ch->IsCompleted())) {
				g_balx.chSeen = 1;
				BalWear(st, true);
				Blush(25.0f);
				Notify("コールドハーバーの空気に、紋様が強く光って応えた……");
			}
		}
		// the champion comes for a complete mark
		if (st == 4 && !g_balx.dark && !g_bal.final) {
			if (g_balx.stage4Since <= 0.0) {
				g_balx.stage4Since = now;
			} else if (now - g_balx.stage4Since >= 7.0 && now >= g_balx.nextChamp && !pc->IsInCombat()) {
				BalChampion();
			}
		} else if (st < 4) {
			g_balx.stage4Since = 0.0;
		}
		CycleState([st](int cycle) {
			const bool glow = cycle == 1;
			if (glow && st >= 3 && g_balShown >= 0 && !(g_balShown & 1)) {
				Notify("下腹部の紋様が熱を帯びて光っている……");
				Blush(20.0f);
			}
			BalWear(st, glow);
		});
	}

	void UseContraceptive()
	{
		if (BalCurseStage() >= 2) {
			Notify("紋様が熱を帯び、避妊の備えが焼け落ちた……");
			Log("bal: contraception refused by the mark");
			return;
		}
		CallMethod(BFController(), "FWController", "AddContraception", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), 100.0f);
		Log("contraception +100");
		Notify("避妊の備えをした");
	}

	void UsePregnancyTest()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		CycleState([pc](int st) {
			if (st < 4 || st > 7) {
				Notify("……陰性。印は浮かばなかった");
				Log("pregnancy test: negative (state {})", st);
				return;
			}
			CallStatic(
				"StorageUtil", "GetFloatValue",
				[pc, st](const RE::BSScript::Variable& v) {
					const float since = GameDays() - (v.IsFloat() ? v.GetFloat() : 0.0f);
					if (since < g_settings.testMinDays) {
						Notify("……陰性？　まだ早すぎるのかもしれない");
						Log("pregnancy test: too early ({:.2f} days)", since);
						return;
					}
					if (auto pos = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kPositiveTest))) {
						pc->AddObjectToContainer(pos, nullptr, 1, nullptr);
					}
					Notify("……陽性。くっきりと印が浮かんだ");
					Log("pregnancy test: positive (state {}, {:.1f} days)", st, since);
					// the father may now be told: he joins BFH_FatherFaction, which opens his dialogue line
					CallStatic(
						"StorageUtil", "FormListGet",
						[](const RE::BSScript::Variable& f) {
							auto dad = AsForm(f) ? AsForm(f)->As<RE::Actor>() : nullptr;
							auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kFatherFaction));
							if (dad && fac && !dad->IsInFaction(fac)) {
								dad->AddToFaction(fac, 0);
								Log("father {:08X} can be told", dad->GetFormID());
							}
						},
						static_cast<RE::TESForm*>(pc), std::string("FW.ChildFather"), static_cast<std::int32_t>(0));
				},
				static_cast<RE::TESForm*>(pc), std::string("FW.LastConception"), 0.0f);
		});
	}

	// ------------------------------------------------------------------ live chaurus egg
	// Estrus Unified (when installed) carries them: its own belly, eggs moving, laying, hatchlings. Without it a
	// simple version: the belly grows for eggDays, then she lays eggCount chaurus eggs.
	double g_eggStart = 0.0, g_eggDue = 0.0;  // game days (co-save); 0 = not carrying (simple version)
	float  g_eggMorph = -1.0f;

	bool HasEstrusUnified() { return RE::TESDataHandler::GetSingleton()->LookupModByName("EstrusUnified.esp") != nullptr; }

	bool IsChaurus(RE::Actor* a)
	{
		auto r = a ? a->GetRace() : nullptr;
		if (!r) {
			return false;
		}
		auto dh = RE::TESDataHandler::GetSingleton();
		static const std::pair<RE::FormID, const char*> kRaces[] = {
			{ 0x131EB, "Skyrim.esm" }, { 0xA5601, "Skyrim.esm" }, { 0x15136, "Dawnguard.esm" }, { 0x51FB, "Dawnguard.esm" }
		};
		for (auto& [id, plugin] : kRaces) {
			if (dh->LookupForm(id, plugin) == r) {
				return true;
			}
		}
		return false;
	}

	void EggMorph(float a_value)
	{
		if (std::abs(a_value - g_eggMorph) < 0.04f) {
			return;
		}
		g_eggMorph = a_value;
		auto ref = static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton());
		if (a_value <= 0.0f) {
			CallStatic("NiOverride", "ClearBodyMorph", nullptr, ref, std::string("PregnancyBelly"), std::string("BFHeredity.Egg"));
		} else {
			CallStatic("NiOverride", "SetBodyMorph", nullptr, ref, std::string("PregnancyBelly"), std::string("BFHeredity.Egg"), a_value);
		}
		CallStatic("NiOverride", "UpdateModelWeight", nullptr, ref);
	}

	void LayEggsSimple(int a_count)
	{
		g_eggStart = g_eggDue = 0.0;
		EggMorph(0.0f);
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (auto eggs = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESBoundObject>(0x3AD56, "Skyrim.esm"); eggs && a_count > 0) {
			pc->AddObjectToContainer(eggs, nullptr, a_count, nullptr);
		}
		Notify(a_count > 0 ? "シャウラスの卵を産み落とした……" : "卵が流れ出た……");
		Log("egg: laid {} (simple)", a_count);
	}

	void CarryEggs()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto simple = [] {
			LoadSettings(false);
			g_eggStart = GameDays();
			g_eggDue = g_eggStart + std::max(0.5f, g_settings.eggDays);
			g_eggMorph = -1.0f;
			EggMorph(0.05f);
			Notify("お腹の奥で、卵がかすかに動いた……");
			Log("egg: carrying (simple), lays on day {:.2f}", g_eggDue);
		};
		if (g_eggDue > 0.0) {
			Notify("もう卵を宿している");
			return;
		}
		if (!HasEstrusUnified()) {
			simple();
			return;
		}
		CallStatic(
			"EstrusUnifiedAPI", "RequestPregnancy",
			[simple](const RE::BSScript::Variable& v) {
				if (v.IsBool() && v.GetBool()) {
					Notify("お腹の奥で、卵がかすかに動いた……");
					Log("egg: carrying (Estrus Unified)");
				} else {
					Log("egg: Estrus Unified said no, simple version");
					simple();
				}
			},
			static_cast<RE::Actor*>(pc), static_cast<std::int32_t>(1));
	}

	void UseVermifuge()
	{
		if (g_eggDue > 0.0) {
			LayEggsSimple(1);  // they come out early and few
			return;
		}
		if (!HasEstrusUnified()) {
			Notify("何も起こらなかった");
			return;
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		CallStatic(
			"EstrusUnifiedAPI", "GetPregnancyType",
			[](const RE::BSScript::Variable& v) {
				const int type = v.IsInt() ? v.GetSInt() : 0;
				if (type <= 0) {
					Notify("何も起こらなかった");
					return;
				}
				CallStatic("EstrusUnifiedAPI", "PlayBirth", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), static_cast<std::int32_t>(type), static_cast<std::int32_t>(1));
				Log("egg: vermifuge, Estrus Unified birth (type {})", type);
			},
			static_cast<RE::Actor*>(pc));
	}

	void CheckEggs()
	{
		if (g_eggDue <= 0.0) {
			return;
		}
		const double now = GameDays();
		if (now >= g_eggDue) {
			LoadSettings(false);
			LayEggsSimple(std::max(1, g_settings.eggCount));
			return;
		}
		const double span = std::max(0.01, g_eggDue - g_eggStart);
		EggMorph(static_cast<float>(std::clamp((now - g_eggStart) / span, 0.05, 1.0)));
	}

	// where live eggs come from: an egg sac's harvest, a chaurus the player kills

	// ------------------------------------------------------------------ 0.10: Blood Pact (Lordbound's Garshakur)
	struct PactState
	{
		std::int32_t stage = 0;
		float        armedDay = 0.0f;
		float        snoozeUntil = 0.0f;
		RE::FormID   captives[3]{};
		RE::FormID   borak = 0;
		RE::FormID   rival = 0;
		std::uint8_t route = 0;  // 1 Imperial, 2 Stormcloak, 3 Orc
		std::uint8_t partner = 0;  // 1 Gorek, 2 Borak
		std::uint8_t talked = 0;   // 1 Eira, 2 Livia, 4 Helga
		std::uint8_t escaped = 0;
		std::uint8_t maiden = 0;
		// 0.14: acts 3-5
		RE::FormID   spy = 0;
		RE::FormID   boss = 0;
		std::int32_t kids = -1;     // children she had when the forge birth was awaited
		float        nextAct = 0.0f;
		std::uint8_t wave = 0;
	};
	PactState g_pact;
	constexpr std::uint32_t kPactV1Size = offsetof(PactState, spy);
	struct NightState
	{
		std::int32_t stage = 0;
		std::uint8_t offered = 0;
		std::uint8_t method = 0;   // 1 in her body, 2 a bottle
		std::uint8_t place = 0;    // where the bottle is: 1 boots 2 corset 3 hair 4 inside 5 buried
		std::uint8_t pad = 0;
		RE::FormID   vial = 0;     // the bottle's item while it is out of the inventory
		float        offerAt = 0.0f;
		float        retryAt = 0.0f;
		float        t0 = 0.0f;    // when the seed was taken (her scent grows from here)
		float        lastCheck = 0.0f;
	};
	NightState g_night;
	RE::Actor* NightBorak();
	void       NightStage(std::int32_t a_stage);
	void       NightLoveScene(RE::Actor* a);

	constexpr const char* kLordbound = "Druadach.esm";
	bool          HasLordbound() { return RE::TESDataHandler::GetSingleton()->LookupModByName(kLordbound) != nullptr; }
	RE::TESQuest* PactQuest() { return RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(PoolData::kPactQuest, kPlugin); }
	RE::Actor*    Gorek() { return RE::TESDataHandler::GetSingleton()->LookupForm<RE::Actor>(0x02FB3D, kLordbound); }
	// Gorek, or the keep's marker when his reference is not loaded
	RE::TESObjectREFR* GorekOrKeep()
	{
		if (auto g = Gorek()) {
			return g;
		}
		return RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectREFR>(0x040973, kLordbound);
	}
	RE::TESFaction* OwnFaction(std::uint32_t a_id) { return RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESFaction>(a_id, kPlugin); }
	void          JoinFaction(RE::Actor* a, std::uint32_t a_id)
	{
		if (auto f = OwnFaction(a_id); a && f) {
			CallMethod(a, "Actor", "AddToFaction", nullptr, f);
		}
	}
	void PactStage(std::int32_t a_stage)
	{
		static constexpr std::int32_t kObj[] = { 5, 20, 25, 30, 35, 40, 42, 43, 45, 50, 60, 65, 70, 75, 80, 90, 100, 110 };
		auto       q = PactQuest();
		const auto has = [](std::int32_t st) { return std::find(std::begin(kObj), std::end(kObj), st) != std::end(kObj); };
		if (q && has(g_pact.stage)) {
			CallMethod(q, "Quest", "SetObjectiveCompleted", nullptr, g_pact.stage, true);
		}
		g_pact.stage = a_stage;
		if (q) {
			CallMethod(q, "Quest", "SetCurrentStageID", nullptr, a_stage);
			if (has(a_stage)) {
				CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, a_stage, true, false);
			}
			if (a_stage == 150 || a_stage == 200) {
				CallMethod(q, "Quest", "CompleteQuest", nullptr);
			}
		}
		Log("pact: stage {}", a_stage);
	}
	RE::TESObjectREFR* PlaceOwn(std::uint32_t a_npc, RE::TESObjectREFR* a_at, float a_dx, float a_dy)
	{
		auto npc = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESNPC>(a_npc, kPlugin);
		if (!npc || !a_at) {
			return nullptr;
		}
		auto ref = a_at->PlaceObjectAtMe(npc, false);
		if (!ref) {
			return nullptr;
		}
		CallMethod(ref.get(), "ObjectReference", "MoveTo", nullptr, a_at, a_dx, a_dy, 0.0f, true);
		return ref.get();
	}
	void PactAbduct()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		JoinFaction(pc, g_pact.route == 1 ? PoolData::kPactImperial : g_pact.route == 2 ? PoolData::kPactStorm : PoolData::kPactOrc);
		JoinFaction(Gorek(), PoolData::kPactChief);
		Fade(3.5f);
		PactStage(10);
		Notify("襲撃隊の縄が手首に食い込む。他にも捕まった女たちがいる……");
		Later(1.5f, [] {
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto marker = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectREFR>(0x081BD5, kLordbound);  // the stockade
			if (!marker) {
				return;
			}
			CallMethod(pc, "ObjectReference", "MoveTo", nullptr, marker, 0.0f, 0.0f, 0.0f, true);
			Later(1.5f, [marker] {
				const std::uint32_t who[3] = { PoolData::kPactEira, PoolData::kPactLivia, PoolData::kPactHelga };
				for (int i = 0; i < 3; ++i) {
					if (auto r = PlaceOwn(who[i], marker, -120.0f + 120.0f * i, 160.0f)) {
						g_pact.captives[i] = r->GetFormID();
					}
				}
				PactStage(20);
			});
		});
	}
	void PactSummoned()
	{
		Notify("オークの戦士が囲いの扉を開けた。「族長がお呼びだ」");
		Later(2.0f, [] {
			Fade(2.5f);
			Later(1.2f, [] {
				JoinFaction(Gorek(), PoolData::kPactChief);
				if (auto g = GorekOrKeep()) {
					CallMethod(RE::PlayerCharacter::GetSingleton(), "ObjectReference", "MoveTo", nullptr, g, 0.0f, -180.0f, 0.0f, true);
				}
				PactStage(30);
			});
		});
	}
	void PactEscape()
	{
		Fade(4.0f);
		Notify("見張りの交代の隙に、エイラと崖を下りた。西へ、マルカルスへ……");
		g_pact.escaped = 1;
		Later(1.8f, [] {
			if (auto hamal = RE::TESForm::LookupByID<RE::TESObjectREFR>(0x01E766)) {
				CallMethod(RE::PlayerCharacter::GetSingleton(), "ObjectReference", "MoveTo", nullptr, hamal, 0.0f, -200.0f, 0.0f, true);
			}
			PactStage(25);
		});
	}
	void PactCleanse()
	{
		CycleState([](int st) {
			if (st >= 4 && st <= 7) {
				Notify("「お腹の子が生まれてから、もう一度いらっしゃい。それまでここで休んで」");
				return;
			}
			Fade(5.0f);
			Blush(25.0f);
			Later(2.5f, [] {
				g_pact.maiden = 1;
				PactStage(150);
				Notify("香油と湯気の中で祈りが満ちる。……乙女の祝福を受けた");
			});
		});
	}
	// ---- acts 3-5 (0.14)
	RE::TESObjectREFR* PlaceBase(std::uint32_t a_base, RE::TESObjectREFR* a_at, float a_dx, float a_dy)
	{
		auto base = RE::TESForm::LookupByID<RE::TESNPC>(a_base);
		if (!base || !a_at) {
			return nullptr;
		}
		auto ref = a_at->PlaceObjectAtMe(base, false);
		if (!ref) {
			return nullptr;
		}
		CallMethod(ref.get(), "ObjectReference", "MoveTo", nullptr, a_at, a_dx, a_dy, 0.0f, true);
		return ref.get();
	}
	void PactSpawnSpy()
	{
		auto at = GorekOrKeep();
		auto spy = PlaceBase(0x0ABEE2, at, 260.0f, 120.0f);  // LvlThalmorMageMale, in a merchant's clothes
		if (!spy) {
			return;
		}
		auto a = spy->As<RE::Actor>();
		CallMethod(spy, "ObjectReference", "SetDisplayName", nullptr, std::string("流れの行商人ファリンデル"), true);
		CallMethod(spy, "ObjectReference", "RemoveAllItems", nullptr, static_cast<RE::TESObjectREFR*>(nullptr), false, false);
		for (std::uint32_t id : { 0x04223Cu, 0x04223Du, 0x04223Bu }) {
			if (auto arm = RE::TESForm::LookupByID<RE::TESObjectARMO>(id)) {
				CallMethod(a, "Actor", "EquipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
			}
		}
		JoinFaction(a, PoolData::kPactSpyFaction);
		g_pact.spy = spy->GetFormID();
		PactStage(65);
	}
	void PactSpyUnmasked()
	{
		auto spy = RE::TESForm::LookupByID<RE::Actor>(g_pact.spy);
		if (!spy) {
			return;
		}
		Notify("行商人が袖から短剣を抜いた。その耳は……アルトマーだ！");
		CallMethod(spy, "ObjectReference", "SetDisplayName", nullptr, std::string("サルモールの密偵"), true);
		CallMethod(spy, "Actor", "StartCombat", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()));
		PactStage(70);
	}
	void PactSpyDead(RE::Actor* a)
	{
		if (auto note = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kPactLetter))) {
			a->AddObjectToContainer(note, nullptr, 1, nullptr);
		}
		g_pact.spy = 0;
		Notify("密偵の懐に、封蝋の押された書状がある");
	}
	void PactRaid()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		Notify("見張りの角笛が鳴り響く！「サルモールだ！　門を守れ！」");
		const std::uint32_t troops[] = { 0x02B35E, 0x02B35E, 0x02B361, 0x02B362 };
		for (int i = 0; i < 4; ++i) {
			if (auto r = PlaceBase(troops[i], pc, -500.0f + 330.0f * i, 1400.0f)) {
				CallMethod(r, "Actor", "StartCombat", nullptr, static_cast<RE::Actor*>(pc));
			}
		}
		Later(25.0f, [] {
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (auto b = PlaceBase(0x07DCAA, pc, 0.0f, 1600.0f)) {  // LvlThalmorBoss
				CallMethod(b, "ObjectReference", "SetDisplayName", nullptr, std::string("審問官ヴァランディル"), true);
				CallMethod(b, "Actor", "StartCombat", nullptr, static_cast<RE::Actor*>(pc));
				g_pact.boss = b->GetFormID();
				Notify("「その子を渡せ。自治領の名において」――審問官ヴァランディルが現れた");
				PactStage(100);
			}
		});
	}
	void PactForgeBirth()
	{
		Fade(5.0f);
		Blush(30.0f);
		Notify("炉の火が赤々と燃える中、一族の女たちに手を握られて、子が産声を上げた");
		Later(1.5f, [] {
			if (auto keep = GorekOrKeep()) {
				CallMethod(RE::PlayerCharacter::GetSingleton(), "ObjectReference", "MoveTo", nullptr, keep, 0.0f, -220.0f, 0.0f, true);
			}
		});
		LaterSave(3.0f, [] { PactStage(90); });
		Later(14.0f, [] { PactRaid(); });
	}
	void PactReward()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x00000F)) {
			pc->AddObjectToContainer(gold, nullptr, 1500, nullptr);
		}
		JoinFaction(pc, PoolData::kPactOrc);
		Fade(3.0f);
		const char* end = g_pact.route == 1 ? "ガルシャクールの戦士団は、帝国軍の側で戦うと誓った" :
		                  g_pact.route == 2 ? "ガルシャクールの戦士団は、ウルフリックのもとへ馬を進めた" :
		                                      "ガルシャクールの炉に、二つの民の子の名が刻まれた";
		Notify(end);
		PactStage(200);
	}

	void CheckPact()
	{
		if (!HasLordbound()) {
			return;
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		static bool s_elig = false;
		if (!s_elig) {
			s_elig = true;
			JoinFaction(pc, PoolData::kPactEligible);
		}
		const float now = GameDays();
		auto        dh = RE::TESDataHandler::GetSingleton();
		if (g_pact.stage == 0 && g_pact.route == 0) {
			auto orc = dh->LookupForm<RE::TESQuest>(0x05C571, kLordbound);
			auto imp = dh->LookupForm<RE::TESQuest>(0x018784, kLordbound);
			if (orc && orc->IsCompleted()) {
				g_pact.route = 3;
			} else if (imp && imp->IsCompleted()) {
				g_pact.route = 1;
			}
			if (g_pact.route) {
				g_pact.armedDay = now;
				Log("pact: armed (route {})", g_pact.route);
			}
		}
		// the raiders come while she is out in the Druadach mountains
		if (((g_pact.stage == 0 && g_pact.route) || g_pact.stage == 5) && now >= g_pact.snoozeUntil &&
			(g_pact.stage == 5 || now - g_pact.armedDay >= 0.5f) && !pc->IsInCombat() && pc->GetParentCell() && !pc->GetParentCell()->IsInteriorCell()) {
			auto ws = pc->GetWorldspace();
			auto file = ws ? ws->GetFile(0) : nullptr;
			if (file && std::string_view(file->GetFilename()) == kLordbound) {
				g_pact.snoozeUntil = now + 0.1f;
				if (auto msg = RE::TESForm::LookupByID(Own(PoolData::kPactAbductMsg))) {
					CallMethod(msg, "Message", "Show",
						[](const RE::BSScript::Variable& v) {
							if ((v.IsInt() ? v.GetSInt() : 1) == 0) {
								PactAbduct();
							} else {
								g_pact.snoozeUntil = GameDays() + 3.0f;
							}
						},
						0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
				}
			}
		}
		// a child of any orc, at any point before the trials are done, also counts
		if (g_pact.stage >= 10 && g_pact.stage < 45 && !g_pact.escaped) {
			CycleState([](int st) {
				if (st < 4 || st > 7) {
					return;
				}
				CallStatic(
					"StorageUtil", "FormListGet",
					[](const RE::BSScript::Variable& v) {
						auto dad = AsForm(v) ? AsForm(v)->As<RE::Actor>() : nullptr;
						auto race = dad ? dad->GetRace() : nullptr;
						const char* rn = race ? race->GetFullName() : "";
						const bool  orc = race && (race->GetFormID() == 0x013747 || race->GetFormID() == 0x0A82B9 || std::strstr(rn, "Orc") || std::strstr(rn, "オーク"));
						if (!orc || g_pact.stage >= 45 || g_pact.stage < 10) {
							return;
						}
						if (!g_pact.partner) {
							g_pact.partner = 3;
						}
						Blush(25.0f);
						Notify(std::string("下腹部に新しい命の気配がある。") + dad->GetDisplayFullName() + "の子……オークの血を引く子だ");
						PactStage(50);
					},
					static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("FW.ChildFather"), static_cast<std::int32_t>(0));
			});
		}
		if (g_pact.stage == 45) {
			CycleState([](int st) {
				if (st >= 4 && st <= 7 && g_pact.stage == 45) {
					Blush(25.0f);
					Notify("下腹部に新しい命の気配がある。二つの民の血を引く子だ");
					PactStage(50);
				}
			});
		}
		// act 3: a day after the father heard the news, the rumours have a face
		if (g_pact.stage == 60 && !g_pact.escaped) {
			if (g_pact.nextAct <= 0.0f) {
				g_pact.nextAct = now + 1.0f;
			} else if (now >= g_pact.nextAct && Gorek() && Gorek()->Is3DLoaded()) {
				g_pact.nextAct = 0.0f;
				Notify("要塞の女たちが囁いている。「よそ者の産む子は谷に災いを呼ぶ」……そんな噂を、誰が？");
				PactSpawnSpy();
			}
		}
		// anyone may have killed them, not only her
		if (g_pact.stage == 70 && g_pact.spy) {
			if (auto spy = RE::TESForm::LookupByID<RE::Actor>(g_pact.spy); spy && spy->IsDead()) {
				PactSpyDead(spy);
			}
		}
		if (g_pact.stage == 100 && g_pact.boss) {
			if (auto b = RE::TESForm::LookupByID<RE::Actor>(g_pact.boss); b && b->IsDead()) {
				g_pact.boss = 0;
				Notify("審問官が崩れ落ちた。残ったサルモール兵は谷へ逃げていく");
				PactStage(110);
			}
		}
		// act 4: wait for the birth (any birth while the forge watch is on)
		if (g_pact.stage == 80) {
			CallStatic(
				"StorageUtil", "GetIntValue",
				[](const RE::BSScript::Variable& v) {
					const int n = v.IsInt() ? v.GetSInt() : 0;
					if (g_pact.stage != 80) {
						return;
					}
					if (g_pact.kids < 0) {
						g_pact.kids = n;
					} else if (n > g_pact.kids) {
						PactForgeBirth();
					}
				},
				static_cast<RE::TESForm*>(pc), std::string("FW.NumChilds"), static_cast<std::int32_t>(0));
		}
	}

	// failure route: a nightmare after DA10 failed
	class BalSleepSink : public RE::BSTEventSink<RE::TESSleepStopEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::TESSleepStopEvent*, RE::BSTEventSource<RE::TESSleepStopEvent>*) override
		{
			SKSE::GetTaskInterface()->AddTask([] {
				if (g_bal.spawned || g_bal.start > 0.0 || g_balx.failDay <= 0.0 || GameDays() - g_balx.failDay < 2.0f) {
					return;
				}
				g_bal.spawned = 1;
				Fade(2.5f);
				Notify("眠りの中で、冷たい鎖の音がした。「逃げられると思ったか」");
				Later(2.0f, [] {
					SpawnAvatar(RE::PlayerCharacter::GetSingleton(), 0.0f, 350.0f, 1.3f);
				});
			});
			return RE::BSEventNotifyControl::kContinue;
		}
	};
	BalSleepSink g_balSleep;

	void PickUsedCondom(RE::FormID a_ref);
	class EggSourceSink : public RE::BSTEventSink<RE::TESContainerChangedEvent>, public RE::BSTEventSink<RE::TESDeathEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
		{
			if (a_event && a_event->newContainer == 0x14 && a_event->baseObj == Own(PoolData::kUsedCondom)) {
				auto            r = a_event->reference.get();
				const RE::FormID rid = r ? r->GetFormID() : 0;
				SKSE::GetTaskInterface()->AddTask([rid] { PickUsedCondom(rid); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (a_event && a_event->newContainer == 0x14 && a_event->baseObj == Own(PoolData::kPactLetter) && g_pact.stage == 70) {
				SKSE::GetTaskInterface()->AddTask([] { PactStage(75); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (a_event && a_event->newContainer == 0x14 && a_event->baseObj == Own(PoolData::kTaintedBlood) && !(g_bal.trials & 4)) {
				SKSE::GetTaskInterface()->AddTask([] { BalTrial(4, 43); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (!a_event || a_event->newContainer != 0x14 || a_event->oldContainer != 0 || a_event->baseObj != 0x3AD56) {
				return RE::BSEventNotifyControl::kContinue;
			}
			SKSE::GetTaskInterface()->AddTask([] {
				LoadSettings(false);
				static std::mt19937 rng{ std::random_device{}() };
				if (!g_settings.liveEgg || std::uniform_real_distribution<float>(0, 1)(rng) >= g_settings.eggSacChance) {
					return;
				}
				if (auto egg = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kLiveEgg))) {
					RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(egg, nullptr, 1, nullptr);
					Log("egg: from a sac");
				}
			});
			return RE::BSEventNotifyControl::kContinue;
		}
		RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* a_event, RE::BSTEventSource<RE::TESDeathEvent>*) override
		{
			if (!a_event || !a_event->dead || !a_event->actorDying || !a_event->actorKiller || !a_event->actorKiller->IsPlayerRef()) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const RE::FormID who = a_event->actorDying->GetFormID();
			SKSE::GetTaskInterface()->AddTask([who] {
				auto a = RE::TESForm::LookupByID<RE::Actor>(who);
				if (a && IsVigilantMolagBal(a) && g_bal.qstage >= 70 && g_bal.qstage < 100) {
					BalCure();
					return;
				}
				if (a && g_pact.spy && a->GetFormID() == g_pact.spy) {
					PactSpyDead(a);
					return;
				}
				if (a && g_pact.boss && a->GetFormID() == g_pact.boss && g_pact.stage == 100) {
					g_pact.boss = 0;
					Notify("審問官が崩れ落ちた。残ったサルモール兵は谷へ逃げていく");
					PactStage(110);
					return;
				}
				if (a && g_pact.rival && a->GetFormID() == g_pact.rival && g_pact.stage == 43) {
					g_pact.rival = 0;
					Notify("ボラク「よくやった。これで誰も文句は言えん」");
					PactStage(45);
					return;
				}
				if (a && a->GetFormID() == g_balx.champRef && g_balx.champRef) {
					g_balx.champRef = 0;
					g_balx.nextChamp = GameDays() + 5.0;
					Notify("勇者は黒い煙になって消えた。「また来る……」");
					return;
				}
				if (a && IsBalAvatar(a)) {
					if (g_bal.final) {
						BalEnd();
					} else if (g_bal.start <= 0.0) {
						BalBegin();
					}
					return;
				}
				if (a && g_bal.qstage >= 40 && g_bal.qstage < 60 && !(g_bal.trials & 4) && !g_bal.blood) {
					auto vamp = RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSKeyword>(0xA82BB, "Skyrim.esm");
					auto blood = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kTaintedBlood));
					if (vamp && blood && a->HasKeyword(vamp)) {
						a->AddObjectToContainer(blood, nullptr, 1, nullptr);
						g_bal.blood = 1;
						Notify("吸血鬼の亡骸から、黒い血の気配がする");
					}
				}
				LoadSettings(false);
				static std::mt19937 rng{ std::random_device{}() };
				if (!a || !g_settings.liveEgg || !IsChaurus(a) || std::uniform_real_distribution<float>(0, 1)(rng) >= g_settings.eggKillChance) {
					return;
				}
				if (auto egg = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kLiveEgg))) {
					a->AddObjectToContainer(egg, nullptr, 1, nullptr);
					Log("egg: in a chaurus {:08X}", who);
				}
			});
			return RE::BSEventNotifyControl::kContinue;
		}
	};
	EggSourceSink g_eggSources;




	// ------------------------------------------------------------------ 0.15.2: aphrodisiacs (worn or drunk by her; never slipped to anyone)
	void AphOvulationRoll(float a_chance, const char* a_why)
	{
		CycleState([a_chance, a_why](int st) {
			static std::mt19937 s_rng{ std::random_device{}() };
			if (DrugCanWork(st) && std::uniform_real_distribution<float>(0, 1)(s_rng) < a_chance) {
				StartOvulation(a_why);
			}
		});
	}
	// 0.18.54: 孕みの霊薬. She ovulates at once; seed already inside her takes now, and otherwise the first that comes in a day
	void SureConceive(RE::FormID a_who, const char* a_why)
	{
		if (DaysNow() >= g_sureUntil || !a_who) return;
		g_sureUntil = 0.0;
		Later(3.0f, [a_who, why = std::string(a_why)] {
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto him = RE::TESForm::LookupByID<RE::Actor>(a_who);
			if (!pc || !him) return;
			const bool ok = CallMethod(BFController(), "FWController", "Impregnate", nullptr, static_cast<RE::Actor*>(pc), him, static_cast<std::int32_t>(1));
			Blush(40.0f);
			Notify("……下腹の奥で、何かが確かに結ばれた。熱が、ゆっくり広がっていく");
			Log("sure potion: conceived by {:08X} ({}) -> {}", a_who, why, ok ? "sent" : "no controller");
		});
	}
	void UseSure()
	{
		Blush(30.0f);
		Notify("……喉を通ると、下腹の奥がかっと熱くなった。体が、子を欲しがっている");
		StartOvulation("the sure potion");
		g_sureUntil = DaysNow() + 1.0;
		// seed already inside her: it takes now (Beeing Female keeps who in FW.SpermName, newest last)
		auto pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
		CallStatic("StorageUtil", "FormListCount", [pc](const RE::BSScript::Variable& v) {
			const int n = v.IsInt() ? v.GetSInt() : 0;
			if (n <= 0) return;
			CallStatic("StorageUtil", "FormListGet", [](const RE::BSScript::Variable& w) {
				auto f = AsForm(w);
				auto a = f ? f->As<RE::Actor>() : nullptr;
				if (!a) return;
				const RE::FormID id = a->GetFormID();
				SKSE::GetTaskInterface()->AddTask([id] { SureConceive(id, "already inside"); });
			}, pc, std::string("FW.SpermName"), static_cast<std::int32_t>(n - 1));
		}, pc, std::string("FW.SpermName"));
	}
	void SpankBredTitle()
	{
		const int n = ++g_spankBred;
		CallStatic("StorageUtil", "SetIntValue", nullptr, static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("BFH.SpankBred"), static_cast<std::int32_t>(n));
		static const char* kTitle[] = { "紅桃の小娘", "打たれ咲きの孕み娘", "孕み尻の姫君" };
		const char* t = kTitle[n >= 5 ? 2 : n >= 3 ? 1 : 0];
		HipGrow(6.0f);  // her hips learned it; like any sensitivity it settles back over days
		Blush(60.0f);
		Later(4.0f, [t] {
			Womb::Push(std::format("♥ 称号「{}」 ♥", t).c_str(), "お尻を真っ赤に叩かれ、何度もイかされ、生のまま種付けされて――孕んだ", Womb::Col(255, 120, 170, 1.0f));
			Notify("……しばらくは、叩かれるたびに疼いてしまいそう（お尻の感度が上がった。日が経つと落ち着く）");
		});
		Log("title: spank-bred x{}", n);
	}
	void UseAphOil()
	{
		auto msg = RE::TESForm::LookupByID(Own(PoolData::kAphOilMsg));
		if (!msg) {
			return;
		}
		CallMethod(msg, "Message", "Show",
			[](const RE::BSScript::Variable& v) {
				switch (v.IsInt() ? v.GetSInt() : 3) {
				case 0:
					Blush(10.0f);
					Notify("指先に取って、薄く塗る。……ほんのり甘い香りがする");
					break;
				case 1:
					Blush(30.0f);
					Notify("外まわりに、しっかりと塗り広げる。肌が少し火照ってきた");
					AphOvulationRoll(0.10f, "the honey oil");
					break;
				case 2:
					Blush(60.0f);
					Notify("……奥まで。じわりと熱が広がって、体の芯が疼く");
					g_aphUntil = GameDays() + 6.0 / 24.0;
					AphOvulationRoll(0.30f, "the honey oil (deep)");
					break;
				default:
					if (auto oil = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kAphOil))) {  // put back
						RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(oil, nullptr, 1, nullptr);
					}
					break;
				}
			},
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	void UseAphDrink()
	{
		Blush(40.0f);
		Notify("甘い蜜酒が喉を落ちていく。……頬が、熱い");
	}

	void TakeHoney();
	namespace Hair { void UseRazor(); void ThicketAsk(RE::FormID a_who); void ThicketGive(RE::FormID a_who); }
	namespace Bite { void Tick(); }
	namespace Tired { void Start(); void Climax(); void End(); void Play(bool a_test); void AfterBirth(); }
	namespace Sweat { void Start(); void Climax(RE::Actor* a); void End(); void Life(); }
	// 0.18.48: her clothes coming off makes DripSim rebuild the water on her skin (its overlay shape is lost and captured
	// again); a burst of sweat at that moment, on top of rain, stalled the game. No sweat is sent for 4 s after any change
	// of what she wears.
	inline std::atomic<std::int64_t> g_sweatHoldMs{ 0 };
	inline std::int64_t SweatNowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
	namespace Ladies { void Start(); void Climax(); void End(); }
	namespace Rear { bool Hold(); void Fill(RE::FormID a_who); void OnEquip(RE::FormID a_item, bool a_on); }
	namespace RearPull { void Notice(); void Pull(bool a_byHim); }
	void QuickPickIdx(int a_i);
	namespace Allure { int Level(); void Tick(); void SceneHim(RE::Actor* him); }
	namespace Sfx { void Climax(); void Tick(); void Update(float a_dt); void Spawn(const wchar_t* a_tex, int a_node, int a_style); }
	namespace Bare { void Finish(RE::FormID a_who, bool a_anal); }
	namespace Lact { bool On(); float Full(); float HoursLeft(); bool Pregnant(); void Inject(); void Climax(); void Tick(); void Load(); void Reset(); bool Fan(RE::Actor* a); }
	// 0.18.42: drinks brewed at the alchemy lab. Our three effects (排卵誘発・火照り・乳の張り) sit on three ingredients that
	// apothecaries stock; whatever the game names the brew, the DLL reads its effects when she drinks it.
	namespace Brew
	{
		bool Use(RE::FormID a_item)
		{
			auto alch = RE::TESForm::LookupByID<RE::AlchemyItem>(a_item);
			if (!alch || alch->IsFood()) {
				return false;
			}
			bool ovul = false, heat = false, milk = false;
			for (auto e : alch->effects) {
				auto m = e ? e->baseEffect : nullptr;
				if (!m) {
					continue;
				}
				const auto id = m->GetFormID();
				if (id == Own(PoolData::kEffOvulate)) ovul = true;
				else if (id == Own(PoolData::kEffHeat)) heat = true;
				else if (id == Own(PoolData::kEffMilk)) milk = true;
			}
			if (!ovul && !heat && !milk) {
				return false;
			}
			auto        pc = RE::PlayerCharacter::GetSingleton();
			const float skill = pc ? pc->AsActorValueOwner()->GetActorValue(RE::ActorValue::kAlchemy) : 0.0f;
			Log("brew: drank {:08X} ovul={} heat={} milk={} alchemy={}", a_item, ovul, heat, milk, skill);
			float delay = 0.3f;
			if (ovul) {
				if (skill >= 60.0f) {
					UseDrugInstant();
				} else {
					UseDrugGentle();
				}
				delay += 1.5f;
			}
			if (heat) {
				Later(delay, [] { UseAphDrink(); });
				delay += 1.5f;
			}
			if (milk) {
				Later(delay, [] { Lact::Inject(); });
			}
			return true;
		}
		const RE::FormID kIngr[] = { PoolData::kIngrMoon, PoolData::kIngrMilk, PoolData::kIngrHeat };
		void Keywords()
		{
			static bool s_done = false;
			if (s_done) {
				return;
			}
			s_done = true;
			auto kw = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("VendorItemIngredient");
			for (auto id : kIngr) {
				auto in = RE::TESForm::LookupByID<RE::IngredientItem>(Own(id));
				if (in && kw && !in->HasKeyword(kw)) {
					in->AddKeyword(kw);
				}
			}
		}
		std::unordered_map<RE::FormID, int> g_stocked;  // vendor faction -> the game day its chest was topped up
		void Stock(RE::Actor* a)
		{
			Keywords();
			auto fac = a ? a->GetVendorFaction() : nullptr;
			if (!fac) {
				return;
			}
			auto kw = RE::TESForm::LookupByEditorID<RE::BGSKeyword>("VendorItemIngredient");
			auto list = fac->vendorData.vendorSellBuyList;
			auto chest = fac->vendorData.merchantContainer;
			if (!kw || !list || !chest || fac->vendorData.vendorValues.notBuySell || !list->HasForm(kw)) {
				return;
			}
			const int day = static_cast<int>(GameDays());
			auto&     last = g_stocked[fac->GetFormID()];
			if (last == day) {
				return;
			}
			last = day;
			static std::mt19937 s_rng{ std::random_device{}() };
			auto                counts = chest->GetInventoryCounts();
			for (auto id : kIngr) {
				auto in = RE::TESForm::LookupByID<RE::IngredientItem>(Own(id));
				if (!in) {
					continue;
				}
				int have = 0;
				if (auto it = counts.find(in); it != counts.end()) {
					have = it->second;
				}
				const int want = 2 + static_cast<int>(s_rng() % 3);
				if (have < want) {
					chest->AddObjectToContainer(in, nullptr, want - have, nullptr);
				}
			}
			if (auto sure = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kSurePotion))) {  // 0.18.54: a bottle or two of 孕みの霊薬
				int have = 0;
				if (auto it = counts.find(sure); it != counts.end()) have = it->second;
				if (have < 2) chest->AddObjectToContainer(sure, nullptr, 2 - have, nullptr);
			}
			Log("brew: stocked the ingredients for {:08X}", fac->GetFormID());
		}
	}

	bool UsePregnancyItem(RE::FormID a_item)
	{
		if (a_item == Own(PoolData::kLactInject)) {  // 0.18.24
			Later(0.4f, [] { Lact::Inject(); });
			return true;
		}
		if (a_item == Own(PoolData::kAphOil)) {
			Later(0.5f, [] { Oil::Open(); });  // 0.18.54: where to rub it in
			return true;
		}
		if (a_item == Own(PoolData::kSurePotion)) {
			Later(0.4f, [] { UseSure(); });
			return true;
		}
		if (a_item == Own(PoolData::kAphDrink)) {
			UseAphDrink();
			return true;
		}
		if (a_item == Own(PoolData::kRazor)) {
			Later(0.3f, [] { Hair::UseRazor(); });
			return true;
		}
		if (a_item == Own(PoolData::kHoneyTool)) {
			Later(0.5f, [] { TakeHoney(); });
			return true;
		}
		if (a_item == Own(PoolData::kVermifuge)) {
			UseVermifuge();
			return true;
		}
		if (a_item == Own(PoolData::kDrugInstant)) {
			UseDrugInstant();
		} else if (a_item == Own(PoolData::kDrugGentle)) {
			UseDrugGentle();
		} else if (a_item == Own(PoolData::kPregnancyTest)) {
			UsePregnancyTest();
		} else if (a_item == Own(PoolData::kContraceptive)) {
			UseContraceptive();
		} else {
			return Brew::Use(a_item);
		}
		return true;
	}

	// ------------------------------------------------------------------ "I'll help you": collection through SexLab or OStim
	void GiveDna(RE::FormID id);

	// asks a_running every second (after a short start) until it says no, then a_done; gives up after ~10 minutes
	void WaitWhile(std::function<void(std::function<void(bool)>)> a_running, std::function<void()> a_done, int a_left = 600)
	{
		Later(1.0f, [a_running, a_done, a_left] {
			a_running([a_running, a_done, a_left](bool running) {
				if (running && a_left > 0) {
					WaitWhile(a_running, a_done, a_left - 1);
				} else {
					a_done();
				}
			});
		});
	}

	RE::FormID g_assistCondom = 0;  // the condom she gave him for this scene (0 = none)
	std::int32_t CountOf(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_obj);
	std::pair<RE::FormID, RE::FormID> g_assistCloth{ 0, 0 };  // 0.18.51: the man and the top he took off for the scene
	bool       IsCondom(RE::TESForm* a_form);
	void       GiveUsedCondom(RE::FormID a_him, bool a_found);
	bool       HasUsedCondom(RE::FormID a_him);
	std::atomic_bool g_spankAfter{ false };
	std::atomic_int  g_cumOn{ 0 };  // 1 bottom, 2 chest  // 0.18.18: the scene was a spanking: afterwards it stings, and sometimes she is wet
	void SpankAfter();
	void AssistDone(RE::FormID a_npc)
	{
		if (g_spankAfter.exchange(false)) {
			Later(4.0f, [] { SpankAfter(); });
		}
		if (const int on = g_cumOn.exchange(0)) {  // 0.18.18: he finished on her: she scoops it up
			Later(1.0f, [on] { Notify(on == 1 ? "……お尻に、熱いものが伝っていく。指で掬って、小瓶に落とした" : "……胸元を、白いものが伝う。指で掬って、小瓶に落とした"); });
		}
		Log("assist: scene over, collecting from {:08X}", a_npc);
		if (const auto cl = std::exchange(g_assistCloth, { 0, 0 }); cl.first) {  // 0.18.51: he dresses again
			Later(6.0f, [cl] {
				auto him = RE::TESForm::LookupByID<RE::Actor>(cl.first);
				auto arm = RE::TESForm::LookupByID(cl.second);
				if (him && arm && CountOf(him, arm->As<RE::TESBoundObject>()) > 0) CallMethod(him, "Actor", "EquipItem", nullptr, arm, false, true);
			});
		}
		const float mul = std::exchange(g_amountMul, 1.0f);
		const RE::FormID condom = std::exchange(g_assistCondom, 0);
		// wait a moment after the scene: the bottle appears once it is really over (and other mods have finished with the climax)
		Later(3.0f, [a_npc, mul, condom] {
			auto him = RE::TESForm::LookupByID<RE::Actor>(a_npc);
			if (condom) {
				auto c = RE::TESForm::LookupByID(condom);
				if (him && c && HasUsedCondom(a_npc)) {
					Notify("彼が、使い終わった避妊具をそっと外して手渡してくれた");
					g_amountMul = mul;
					CallMethod(him, "Actor", "UnequipItem", nullptr, c, false, true);  // the equip event empties it into her bottle
				} else {
					if (him && c) {
						CallMethod(him, "Actor", "UnequipItem", nullptr, c, false, true);
					}
					Notify("……避妊具の中には、何も残っていなかった");
				}
				g_dnaBusy = false;
				return;
			}
			g_amountMul = mul;
			GiveDna(a_npc);
			g_dnaBusy = false;
		});
	}

	bool g_sceneOral = false;  // the next assist scene is by mouth
	bool g_sceneVaginal = false;  // the next assist scene is with her (he wears the condom she gave him)
	std::string g_sceneAction;    // the next assist scene's OStim action, when a favour asks for a particular one (boobjob, thighjob...)
	std::string SexLabTagOf(const std::string& a_action)
	{
		if (a_action == "boobjob") return "Boobjob";
		if (a_action == "thighjob") return "Thighjob";
		if (a_action == "blowjob") return "Blowjob";
		if (a_action == "malemasturbation") return "Masturbation";
		return "Handjob";
	}
	bool StartSceneOStim(RE::Actor* a_npc, bool a_solo)
	{
		if (!RE::TESDataHandler::GetSingleton()->LookupModByName("OStim.esp")) {
			return false;
		}
		const RE::FormID           id = a_npc->GetFormID();
		std::vector<RE::Actor*> actors{ a_npc };
		if (!a_solo) {
			actors.push_back(RE::PlayerCharacter::GetSingleton());
		}
		CallStatic(
			"OLibrary", "GetRandomSceneWithAction",
			[id, a_solo](const RE::BSScript::Variable& v) {
				const std::string scene = v.IsString() ? std::string(v.GetString()) : std::string();
				auto              npc = RE::TESForm::LookupByID<RE::Actor>(id);
				if (scene.empty() || !npc) {
					Notify("OStim に合うアニメーションが見つかりません");
					Log("assist: OStim has no handjob scene");
					g_dnaBusy = false;
					return;
				}
				std::vector<RE::Actor*> actors{ npc };
				if (!a_solo) {
					actors.push_back(RE::PlayerCharacter::GetSingleton());
				}
				CallStatic(
					"OThread", "QuickStart",
					[id, scene](const RE::BSScript::Variable& t) {
						const int tid = t.IsInt() ? t.GetSInt() : -1;
						Log("assist: OStim scene {} thread {}", scene, tid);
						if (tid < 0) {
							Notify("OStim のシーンを始められませんでした");
							g_dnaBusy = false;
							return;
						}
						if (g_settings.assistUndress) {  // 0.18.51: his top comes off, so SOS shows; it goes back on afterwards
							Later(1.5f, [id] {
								auto him = RE::TESForm::LookupByID<RE::Actor>(id);
								auto arm = him ? him->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) : nullptr;
								if (arm && !IsCondom(arm)) {
									g_assistCloth = { id, arm->GetFormID() };
									CallMethod(him, "Actor", "UnequipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
									Log("assist: {:08X} took off {:08X}", id, arm->GetFormID());
								}
							});
						}
						WaitWhile([tid](std::function<void(bool)> a_answer) {
							CallStatic("OThread", "IsRunning", [a_answer](const RE::BSScript::Variable& r) { a_answer(r.IsBool() && r.GetBool()); }, static_cast<std::int32_t>(tid));
						},
							[id] { AssistDone(id); });
					},
					actors, scene, static_cast<RE::TESObjectREFR*>(nullptr));
			},
			actors, a_solo ? std::string("malemasturbation") : !g_sceneAction.empty() ? std::exchange(g_sceneAction, std::string()) : std::string(std::exchange(g_sceneVaginal, false) ? "vaginalsex" : std::exchange(g_sceneOral, false) ? "blowjob" : "handjob"));
		return true;
	}

	bool StartSceneSexLab(RE::Actor* a_npc, bool a_solo)
	{
		auto sl = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xD62, "SexLab.esm");
		if (!sl) {
			return false;
		}
		const RE::FormID id = a_npc->GetFormID();
		RE::Actor*       none = nullptr;
		const bool       ok = CallMethod(
            sl, "SexLabFramework", "QuickStart",
            [id](const RE::BSScript::Variable&) {
                Log("assist: SexLab scene asked");
                // the thread takes a moment to pick up the actors; then wait while he is in it
                Later(4.0f, [id] {
                    WaitWhile([id](std::function<void(bool)> a_answer) {
                        auto sl2 = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xD62, "SexLab.esm");
                        CallMethod(sl2, "SexLabFramework", "IsActorActive", [a_answer](const RE::BSScript::Variable& r) { a_answer(r.IsBool() && r.GetBool()); },
                            RE::TESForm::LookupByID<RE::Actor>(id));
                    },
                        [id] { AssistDone(id); });
                });
            },
            a_solo ? a_npc : static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), a_solo ? none : a_npc, none, none, none, none, std::string("BFHCollect"),
            a_solo ? std::string("Masturbation") : !g_sceneAction.empty() ? SexLabTagOf(std::exchange(g_sceneAction, std::string())) : std::string(std::exchange(g_sceneVaginal, false) ? "Vaginal" : std::exchange(g_sceneOral, false) ? "Blowjob" : "Handjob"));
		return ok;
	}

	// a_solo: he does it himself in a SexLab / OStim scene (so OStrands, OCum, 3D CumFX and the like draw it); else the player helps
	// panties handed over, or a strip dance in front of him: he gives more the more he is shown
	void DonorCount(RE::Actor* a)
	{
		if (auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kDonorFaction)); fac && a) {
			const auto rank = a->IsInFaction(fac) ? a->GetFactionRank(fac, false) + 1 : 0;
			if (!a->IsInFaction(fac)) {
				CallMethod(a, "Actor", "AddToFaction", nullptr, fac);
			}
			CallMethod(a, "Actor", "SetFactionRank", nullptr, fac, static_cast<std::int32_t>(std::min(rank, 100)));
		}
	}
	bool WearsPanties()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		return pc && pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kModPelvisSecondary) != nullptr;
	}
	// 0.18.18: OStim leaves slot 52 on (it is SOS's slot), so her panties stayed on in the scene: off at the start, back on at the end
	RE::FormID g_sceneUndies = 0;
	std::int32_t CountOf(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_obj);
	void UndiesOff()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto base = pc ? pc->GetActorBase() : nullptr;
		if (!base || base->GetSex() != RE::SEX::kFemale || g_sceneUndies) {
			return;
		}
		if (auto u = pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kModPelvisSecondary)) {
			g_sceneUndies = u->GetFormID();
			CallMethod(static_cast<RE::Actor*>(pc), "Actor", "UnequipItem", nullptr, static_cast<RE::TESForm*>(u), false, true);
			Log("scene: her panties off ({:08X})", g_sceneUndies);
		}
	}
	void UndiesOn()
	{
		const RE::FormID id = std::exchange(g_sceneUndies, 0);
		auto u = id ? RE::TESForm::LookupByID(id) : nullptr;
		if (!u) {
			return;
		}
		Later(1.5f, [id] {
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto u2 = RE::TESForm::LookupByID<RE::TESObjectARMO>(id);
			if (pc && u2 && CountOf(pc, u2) > 0 && !pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kModPelvisSecondary)) {
				CallMethod(static_cast<RE::Actor*>(pc), "Actor", "EquipItem", nullptr, static_cast<RE::TESForm*>(u2), false, true);
			}
		});
	}
	// a_mode: 0 panties handed over, 1 strip dance, 2 lifting the hem with nothing underneath
	void AskWithShow(RE::FormID a_who, int a_mode)
	{
		LoadSettings(false);
		auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!a || !pc) {
			return;
		}
		DonorCount(a);
		if (a_mode == 2) {
			Blush(18.0f);
			Notify(pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) ? "裾をそっと持ち上げる。……その下には、何もない。彼の喉が鳴った" : "隠すものは、最初から何もない。脚を少し開いて、彼の目の前に立つ");
			g_amountMul = 1.15f;
			CollectFrom(a);
			return;
		}
		if (a_mode == 0) {
			if (!WearsPanties()) {
				Notify("……今日は、下着を履いていなかった");
				return;
			}
			// the underwear she has on (slot 52) goes to him; without any, she hands over the thin cloth under her clothes
			if (auto worn = pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kModPelvisSecondary)) {
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(worn), static_cast<std::int32_t>(1), true,
					static_cast<RE::TESObjectREFR*>(a));
			}
			Blush(12.0f);
			Notify("脱いだばかりの下着を、彼の手に握らせた。……まだ、温かい");
			g_amountMul = 1.0f;
			CollectFrom(a);
			return;
		}
		// strip dance: clothes off, a dance from Let's Dance Again while he watches and finishes into the vial
		CallMethod(pc, "Actor", "UnequipItemSlot", nullptr, static_cast<std::int32_t>(32));
		static const char* kDances[] = { "lda004", "lda017", "lda020", "lda024", "lda016" };
		static std::mt19937 s_rng{ std::random_device{}() };
		const char* dance = kDances[std::uniform_int_distribution<int>(0, 4)(s_rng)];
		const bool danced = Anim(pc, dance);
		Blush(20.0f);
		Notify(danced ? "服を一枚ずつ落としながら、彼の前で腰を揺らす……視線が肌に貼りつく" : "服を落として、彼の前でゆっくり体を揺らす……視線が肌に貼りつく");
		g_amountMul = WearsPanties() ? 1.3f : 1.4f;  // nothing underneath from the start: the last cloth falls and there is only skin
		if (!WearsPanties()) {
			Notify("……最後の一枚は、最初から無かった");
		}
		CollectFrom(a);
		Later(g_settings.collectSeconds + 1.5f, [] {
			auto pc = RE::PlayerCharacter::GetSingleton();
			Anim(pc, "IdleForceDefaultState");
			Notify("……服を着直すのを忘れずに");
		});
	}

	void SceneCollect(RE::Actor* a, bool a_solo)
	{
		if (!g_settings.dna || !a) {
			return;
		}
		LoadSettings(false);
		if (NeedVialMissing()) {
			Notify("空の小瓶を持っていない。これでは受け止められない");
			return;
		}
		if (g_dnaBusy.exchange(true)) {
			return;
		}
		LoadSettings(false);
		const bool hasOStim = RE::TESDataHandler::GetSingleton()->LookupModByName("OStim.esp") != nullptr;
		if (g_settings.assistFramework == 3) {  // 0.18: ask every time
			auto msg = RE::TESForm::LookupByID(Own(PoolData::kFrameworkMsg));
			if (msg) {
				const RE::FormID id = a->GetFormID();
				CallMethod(msg, "Message", "Show",
					[id, a_solo](const RE::BSScript::Variable& v) {
						const int pick = v.IsInt() ? v.GetSInt() : 2;
						SKSE::GetTaskInterface()->AddTask([id, a_solo, pick] {
							auto a = RE::TESForm::LookupByID<RE::Actor>(id);
							if (pick > 1 || !a) {
								g_dnaBusy = false;
								g_sceneAction.clear();
								g_amountMul = 1.0f;
								Notify("……今日は、やめておいた");
								return;
							}
							const int  which = pick == 0 ? 2 : 1;
							const bool ok = which == 2 ? StartSceneOStim(a, a_solo) : StartSceneSexLab(a, a_solo);
							if (!ok) {
								Notify(which == 2 ? "OStim が見つかりません" : "SexLab が見つかりません");
								g_dnaBusy = false;
							}
						});
					},
					0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
				return;
			}
		}
		const int  which = g_settings.assistFramework == 0 || g_settings.assistFramework == 3 ? (hasOStim ? 2 : 1) : g_settings.assistFramework;
		const bool ok = which == 2 ? StartSceneOStim(a, a_solo) : StartSceneSexLab(a, a_solo);
		Log("scene collect ({}): {} with {:08X}: {}", a_solo ? "solo" : "assist", which == 2 ? "OStim" : "SexLab", a->GetFormID(), ok ? "asked" : "not available");
		if (!ok) {
			Notify(which == 2 ? "OStim が見つかりません" : "SexLab が見つかりません");
			g_dnaBusy = false;
		}
	}

	// the "collect" dialogue line in BFHeredity.esp: when the NPC finishes answering, start collecting from him

	// ------------------------------------------------------------------ 0.15.0: Celestine, chapter 1 "ミッデンの灯"
	RE::TESQuest* CelQuest() { return RE::TESForm::LookupByID<RE::TESQuest>(Own(PoolData::kCelQuest)); }
	void CelStage(std::int32_t a_stage)
	{
		auto q = CelQuest();
		if (!q) {
			return;
		}
		if (!q->IsRunning()) {
			CallMethod(q, "Quest", "Start", nullptr);
		}
		const auto prev = static_cast<std::int32_t>(q->GetCurrentStageID());
		if (prev == 20 && a_stage > 20) {
			CallMethod(q, "Quest", "SetObjectiveCompleted", nullptr, static_cast<std::int32_t>(20), true);
		}
		CallMethod(q, "Quest", "SetCurrentStageID", nullptr, a_stage);
		if (a_stage == 20) {
			CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, static_cast<std::int32_t>(20), true, true);
		}
		if (a_stage == 30) {
			CallMethod(q, "Quest", "CompleteQuest", nullptr);
		}
		Log("celestine: stage {}", a_stage);
	}
	// she lives by the Atronach Forge in the Midden; placed once, the first time the player walks in

	std::int32_t CountOf(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_obj);
	RE::TESQuest* QuestOf(std::uint32_t a_local);
	void QuestStage(RE::TESQuest* q, std::int32_t a_stage, std::initializer_list<std::int32_t> a_objectives, std::int32_t a_done);
	// ------------------------------------------------------------------ 0.18.14: Celestine's hideout under the Midden
	namespace Hideout
	{
		RE::TESObjectREFR* Ref(std::uint32_t a_local) { return RE::TESForm::LookupByID<RE::TESObjectREFR>(Own(a_local)); }
		bool               InHideout(RE::TESObjectCELL* c) { return c && c->GetFormID() == Own(PoolData::kHideoutCell); }
		RE::FormID         g_hatch = 0;  // the hatch in the Midden (placed at run time, persistent)
		float              g_scanAt = -1000.0f;
		float              Now() { return static_cast<float>(RE::GetDurationOfApplicationRunTime()) / 1000.0f; }
		RE::TESObjectREFR* Hatch()
		{
			if (auto r = g_hatch ? RE::TESForm::LookupByID<RE::TESObjectREFR>(g_hatch) : nullptr; r && !r->IsDeleted() && !r->IsDisabled()) {
				return r;
			}
			if (Now() - g_scanAt < 15.0f) {
				return nullptr;
			}
			g_scanAt = Now();
			const RE::FormID base = Own(PoolData::kHideoutHatch);
			auto [map, lock] = RE::TESForm::GetAllForms();
			RE::BSReadLockGuard guard{ lock.get() };
			for (auto& [id, form] : *map) {
				auto r = form ? form->As<RE::TESObjectREFR>() : nullptr;
				if (r && r->GetBaseObject() && r->GetBaseObject()->GetFormID() == base && !r->IsDeleted() && !r->IsDisabled()) {
					g_hatch = r->GetFormID();
					return r;
				}
			}
			return nullptr;
		}
		void PlaceHatchHere()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto base = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kHideoutHatch));
			if (!pc || !base || pc->GetParentCell() == nullptr || pc->GetParentCell()->GetFormID() != 0x0002BCD7) {
				Notify("隠れ家の入口は、ミッデンの中にしか作れない");
				return;
			}
			if (auto old = Hatch()) {
				old->MoveTo(pc);
				old->data.angle.x = old->data.angle.y = 0.0f;
				Notify("……落とし戸を、ここに移した");
				return;
			}
			if (auto r = pc->PlaceObjectAtMe(base, true)) {
				r->data.angle.x = r->data.angle.y = 0.0f;
				g_hatch = r->GetFormID();
				Log("hideout: hatch placed in the Midden at ({:.0f}, {:.0f}, {:.0f})", r->GetPositionX(), r->GetPositionY(), r->GetPositionZ());
			}
		}
		RE::TESQuest* IntroQuest() { return QuestOf(PoolData::kHideoutQuest); }
		void          IntroStage(std::int32_t a_stage) { QuestStage(IntroQuest(), a_stage, { 5, 10, 20 }, 30); }
		// the note, wherever it lies (for the marker)
		RE::TESObjectREFR* NoteRef()
		{
			static RE::FormID s_id = 0;
			static float      s_at = -1000.0f;
			if (auto r = s_id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(s_id) : nullptr; r && !r->IsDeleted() && !r->IsDisabled()) {
				return r;
			}
			if (Now() - s_at < 10.0f) {
				return nullptr;
			}
			s_at = Now();
			const RE::FormID base = Own(PoolData::kHideoutNote);
			auto [map, lock] = RE::TESForm::GetAllForms();
			RE::BSReadLockGuard guard{ lock.get() };
			for (auto& [id, form] : *map) {
				auto r = form ? form->As<RE::TESObjectREFR>() : nullptr;
				if (r && r->GetBaseObject() && r->GetBaseObject()->GetFormID() == base && !r->IsDeleted() && !r->IsDisabled()) {
					s_id = r->GetFormID();
					return r;
				}
			}
			return nullptr;
		}
		// the way in is known: she read the note, or (older saves) she already met Celestine
		bool Known()
		{
			auto iq = IntroQuest();
			auto cq = CelQuest();
			return (iq && iq->GetCurrentStageID() >= 10) || (cq && cq->GetCurrentStageID() >= 5);
		}
		// 0.18.15: like a vanilla quest, it is given to her: the first time she is in the College, the rumour starts it
		void College(RE::TESObjectCELL* a_cell)
		{
			auto iq = IntroQuest();
			if (!a_cell || !iq || iq->GetCurrentStageID() > 0 || Known()) {
				return;
			}
			const char* ed = a_cell->GetFormEditorID();
			const bool  college = ed && std::string_view(ed).starts_with("WinterholdCollege");
			if (college) {
				IntroStage(5);
				Notify("……廊下の見習いたちが囁いている。「アルケイナエウムの机に、変な紙が置きっぱなしで……魔女がどうとか」");
			}
		}
		// the note lies on a table in the Arcanaeum until she reads it
		void Arcanaeum()
		{
			static float s_next = 0.0f;
			if (Now() < s_next) {
				return;
			}
			s_next = Now() + 5.0f;
			auto iq = IntroQuest();
			if (!iq || iq->GetCurrentStageID() >= 10 || Known()) {
				return;
			}
			if (iq->GetCurrentStageID() < 5) {
				IntroStage(5);
			}
			auto note = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kHideoutNote));
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!note || CountOf(pc, note) > 0) {
				return;
			}
			{  // already lying somewhere?
				auto [map, lock] = RE::TESForm::GetAllForms();
				RE::BSReadLockGuard guard{ lock.get() };
				for (auto& [id, form] : *map) {
					auto r = form ? form->As<RE::TESObjectREFR>() : nullptr;
					if (r && r->GetBaseObject() == note && !r->IsDeleted() && !r->IsDisabled()) {
						return;
					}
				}
			}
			auto table = RE::TESForm::LookupByID<RE::TESObjectREFR>(0x00077F9C);  // a square table in the Arcanaeum
			if (!table || !table->Is3DLoaded()) {
				return;
			}
			if (auto r = table->PlaceObjectAtMe(note, true)) {
				auto p = table->GetPosition();
				p.z += 95.0f;  // just above the table top; it settles onto it
				r->SetPosition(p);
				Log("hideout: the note lies on a table in the Arcanaeum");
			}
		}
		// in the Midden: put the hatch down the first time she stands near the forge, and tidy up stray copies of Celestine
		void Midden()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			static float s_next = 0.0f;
			if (Now() < s_next || pc->IsInCombat()) {
				return;
			}
			s_next = Now() + 3.0f;
			if (Hatch()) {
				if (auto iq = IntroQuest(); iq && iq->GetCurrentStageID() == 10) {
					IntroStage(20);
				}
			} else if (Known() && Now() - g_scanAt < 1.0f) {  // a fresh scan found none
				auto box = RE::TESForm::LookupByID<RE::TESObjectREFR>(0x000CE735);
				if (box && box->Is3DLoaded() && pc->GetPosition().GetDistance(box->GetPosition()) < 900.0f && !pc->IsInMidair()) {
					PlaceHatchHere();
					Notify("……足元の石畳に、古い落とし戸がある。下から、甘い香の匂いがする");
					if (auto iq = IntroQuest(); iq && iq->GetCurrentStageID() == 10) {
						IntroStage(20);
					}
				}
			}
			// earlier versions put her in the Midden itself: those copies go, the one in her hideout stays
			const RE::FormID base = Own(PoolData::kCelestine), keep = Own(PoolData::kCelestineRef);
			std::vector<RE::Actor*> strays;
			{
				auto [map, lock] = RE::TESForm::GetAllForms();
				RE::BSReadLockGuard guard{ lock.get() };
				for (auto& [id, form] : *map) {
					if (form && form->GetFormType() == RE::FormType::ActorCharacter && id != keep) {
						auto a = static_cast<RE::Actor*>(form);
						if (a->GetActorBase() && a->GetActorBase()->GetFormID() == base && !a->IsDisabled() && !a->IsDeleted()) {
							strays.push_back(a);
						}
					}
				}
			}
			for (auto a : strays) {
				CallMethod(static_cast<RE::TESObjectREFR*>(a), "ObjectReference", "Disable", nullptr, false);
				Log("hideout: an older copy of Celestine ({:08X}) put away - she lives below now", a->GetFormID());
			}
		}
		// in the hideout: the first visit starts her story; she is always home
		void Inside()
		{
			if (auto iq = IntroQuest(); iq && iq->GetCurrentStageID() >= 10 && iq->GetCurrentStageID() < 30) {
				IntroStage(30);
			}
			auto q = CelQuest();
			if (q && !q->IsRunning() && q->GetCurrentStageID() == 0) {
				CelStage(5);
			}
			auto her = RE::TESForm::LookupByID<RE::Actor>(Own(PoolData::kCelestineRef));
			if (her && her->IsDisabled()) {
				CallMethod(static_cast<RE::TESObjectREFR*>(her), "ObjectReference", "Enable", nullptr, false);
			}
		}
		// the two hatches: the player goes down / up
		class ActivateSink : public RE::BSTEventSink<RE::TESActivateEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* a_ev, RE::BSTEventSource<RE::TESActivateEvent>*) override
			{
				if (!a_ev || !a_ev->objectActivated || !a_ev->actionRef || !a_ev->actionRef->IsPlayerRef()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto base = a_ev->objectActivated->GetBaseObject();
				const RE::FormID b = base ? base->GetFormID() : 0;
				if (b == Own(PoolData::kHideoutHatch)) {
					SKSE::GetTaskInterface()->AddTask([] {
						if (auto m = Ref(PoolData::kHideoutMarker)) {
							RE::PlayerCharacter::GetSingleton()->MoveTo(m);
						}
					});
				} else if (b == Own(PoolData::kHideoutLadder)) {
					SKSE::GetTaskInterface()->AddTask([] {
						auto pc = RE::PlayerCharacter::GetSingleton();
						if (auto h = Hatch()) {
							pc->MoveTo(h);
						} else if (auto box = RE::TESForm::LookupByID<RE::TESObjectREFR>(0x000CE735)) {
							pc->MoveTo(box);
						}
					});
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		ActivateSink g_activate;
		// reading the note (from the table or from her pack) starts the little quest
		class BookSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_ev, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_ev && !a_ev->opening && a_ev->menuName == RE::BookMenu::MENU_NAME) {  // 0.18.59
					BookVoice::g_open = false;
					if (BookVoice::g_want.exchange(false)) {
						Later(1.0f, [] { CallStatic("SkyrimNetApi", "TriggerPlayerThought", [](const RE::BSScript::Variable&) {}); });
					}
				}
				if (a_ev && a_ev->opening && a_ev->menuName == RE::BookMenu::MENU_NAME) {
					BookVoice::g_open = true;
					BookVoice::g_want = false;
					auto book = RE::BookMenu::GetTargetForm();
					if (book && book->GetFormID() == Own(PoolData::kHideoutNote)) {
						SKSE::GetTaskInterface()->AddTask([] {
							if (auto iq = IntroQuest(); iq && iq->GetCurrentStageID() < 10) {
								IntroStage(10);
							}
						});
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		BookSink g_book;
	}
	void CheckCelestine()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto cell = pc ? pc->GetParentCell() : nullptr;
		if (Hideout::InHideout(cell)) {
			Hideout::Inside();
			return;
		}
		if (cell && cell->GetFormID() == 0x00013810) {  // WinterholdCollegeArcanaeum
			Hideout::Arcanaeum();
			return;
		}
		Hideout::College(cell);
		if (!cell || cell->GetFormID() != 0x0002BCD7 || pc->IsInCombat()) {  // WinterholdCollegeMidden01
			return;
		}
		// 0.18.14: she lives in her hideout now (BFHeredity.esp, under the Midden). Here in the Midden: the hatch down, and
		// any older copy of her that was placed by hand / by earlier versions is put away.
		Hideout::Midden();
		return;
	}
	void CelGive()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto salts = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0003AD5F);  // Frost Salts
		auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F);
		auto oil = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kCelReward));
		if (salts) {
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(salts), static_cast<std::int32_t>(1), false,
				static_cast<RE::TESObjectREFR*>(nullptr));
		}
		if (gold) {
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "AddItem", nullptr, static_cast<RE::TESForm*>(gold), static_cast<std::int32_t>(300), false);
		}
		if (oil) {
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "AddItem", nullptr, static_cast<RE::TESForm*>(oil), static_cast<std::int32_t>(1), false);
		}
		CelStage(30);
	}


	// ------------------------------------------------------------------ 0.15.1: chapter 2 "禁じられた頁"
	RE::TESQuest* Cel2Quest() { return RE::TESForm::LookupByID<RE::TESQuest>(Own(PoolData::kCel2Quest)); }
	void Cel2Stage(std::int32_t a_stage)
	{
		auto q = Cel2Quest();
		if (!q) {
			return;
		}
		if (!q->IsRunning()) {
			CallMethod(q, "Quest", "Start", nullptr);
		}
		const auto prev = static_cast<std::int32_t>(q->GetCurrentStageID());
		if ((prev == 10 || prev == 20) && a_stage > prev) {
			CallMethod(q, "Quest", "SetObjectiveCompleted", nullptr, prev, true);
		}
		CallMethod(q, "Quest", "SetCurrentStageID", nullptr, a_stage);
		if (a_stage == 10 || a_stage == 20) {
			CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, a_stage, true, true);
		}
		if (a_stage == 30) {
			CallMethod(q, "Quest", "CompleteQuest", nullptr);
		}
		Log("celestine 2: stage {}", a_stage);
	}
	RE::Actor* FindLoaded(RE::FormID a_base)
	{
		if (auto pl = RE::ProcessLists::GetSingleton()) {
			for (auto& h : pl->highActorHandles) {
				auto a = h.get();
				if (a && a->GetActorBase() && a->GetActorBase()->GetFormID() == a_base) {
					return a.get();
				}
			}
		}
		return nullptr;
	}
	std::int32_t CountOf(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_obj)
	{
		if (!a_ref || !a_obj) {
			return 0;
		}
		auto inv = a_ref->GetInventoryCounts([a_obj](RE::TESBoundObject& o) { return &o == a_obj; });
		auto it = inv.find(a_obj);
		return it == inv.end() ? 0 : it->second;
	}
	// Urag keeps the codex on him (so it can be pickpocketed); once it is in the player's bag the objective moves on
	void CheckCelestine2()
	{
		auto q = Cel2Quest();
		if (!q || static_cast<std::int32_t>(q->GetCurrentStageID()) != 10) {
			return;
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto codex = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kBloodCodex));
		if (!codex) {
			return;
		}
		if (CountOf(pc, codex) > 0) {
			Cel2Stage(20);
			return;
		}
		if (auto urag = FindLoaded(0x0001C193); urag && !urag->IsDead() && CountOf(urag, codex) == 0) {
			urag->AddObjectToContainer(codex, nullptr, 1, nullptr);
		}
	}
	void UragHandsCodex(bool a_paid)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto codex = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kBloodCodex));
		if (auto urag = FindLoaded(0x0001C193); urag && codex && CountOf(urag, codex) > 0) {
			CallMethod(static_cast<RE::TESObjectREFR*>(urag), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(codex), static_cast<std::int32_t>(1), true,
				static_cast<RE::TESObjectREFR*>(nullptr));
		}
		if (a_paid) {
			if (auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F)) {
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(gold), static_cast<std::int32_t>(500), false,
					static_cast<RE::TESObjectREFR*>(nullptr));
			}
		}
		if (codex) {
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "AddItem", nullptr, static_cast<RE::TESForm*>(codex), static_cast<std::int32_t>(1), false);
		}
		Cel2Stage(20);
	}
	void Cel2Give()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (auto codex = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kBloodCodex))) {
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(codex), static_cast<std::int32_t>(1), false,
				static_cast<RE::TESObjectREFR*>(nullptr));
		}
		if (auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F)) {
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "AddItem", nullptr, static_cast<RE::TESForm*>(gold), static_cast<std::int32_t>(400), false);
		}
		Cel2Stage(30);
	}

	void Cel3Stage(std::int32_t a_stage);
	void Cel45(int a_what);
	void AskWithCondom(RE::FormID a_who);
	void AskSumata(RE::FormID a_who);
	void Propose(RE::FormID a_who);
	void FavorAsk(RE::FormID a_who);
	void FavorDone(RE::FormID a_who);
	void ShareFrom(RE::FormID a_her);
	void Dib2(int a_what);
	void Dib3(int a_what, RE::FormID a_who);
	void Dib3Start();
	void Dib3Stage(std::int32_t a_stage);
	void CarrierTick();
	void CheckDibella3();
	void RawScene(RE::FormID a_who);
	void GiftTuft(RE::FormID a_who);
	void GiftHoney(RE::FormID a_who);
	void Cel13Start(); void Cel13Give(); void Dib4Stage(std::int32_t a_stage); void Dib4Advise(); void Dib4Ritual(); void Dib4Check(); void CheckDibella4();
	void TakeHoney();
	void CelBuyHoney();
	int  BestHoney();
	bool GiveBestHoney(RE::Actor* a_to, float* a_mul, std::string* a_name);
	void Cel810Give(int a_ch);
	RE::TESQuest* QuestOf(std::uint32_t a_local);
	void QuestStage(RE::TESQuest* q, std::int32_t a_stage, std::initializer_list<std::int32_t> a_objectives, std::int32_t a_done);
	void Dib1Stage(std::int32_t a_stage);
	void ShelfStart();
	void ShelfGive();
	void Cel3Back();
	void Cel3Give();

	class TopicSink : public RE::BSTEventSink<RE::TESTopicInfoEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::TESTopicInfoEvent* a_event, RE::BSTEventSource<RE::TESTopicInfoEvent>*) override
		{
			if (!a_event || !a_event->speakerRef || a_event->type.get() != RE::TESTopicInfoEvent::TopicInfoEventType::kTopicEnd) {
				return RE::BSEventNotifyControl::kContinue;
			}
			static RE::FormID s_info = [] {
				auto f = RE::TESDataHandler::GetSingleton()->LookupForm(PoolData::kCollectInfo, kPlugin);
				return f ? f->GetFormID() : 0u;
			}();
			const RE::FormID who = a_event->speakerRef->GetFormID();
			if (a_event->topicInfoFormID == Own(PoolData::kAssistInfo)) {
				g_amountMul = 1.2f;  // her hands help
				LaterSave(1.0f, [who] { SceneCollect(RE::TESForm::LookupByID<RE::Actor>(who), false); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (const auto ci = a_event->topicInfoFormID; ci == Own(PoolData::kCelMeet)) {
				CelStage(10);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCelAsk)) {
				CelStage(20);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCelGive)) {
				LaterSave(0.5f, [] { CelGive(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel6Next)) {
				Cel45(60);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel6Give)) {
				LaterSave(0.5f, [] { Cel45(61); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kAskFavor)) {
				LaterSave(0.5f, [who] { FavorAsk(who); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kAskFavorDone)) {
				LaterSave(0.5f, [who] { FavorDone(who); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci >= Own(PoolData::kAskShareFirst) && ci <= Own(PoolData::kAskShareLast)) {
				LaterSave(0.5f, [who] { ShareFrom(who); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kAskSumata)) {
				LaterSave(0.5f, [who] { AskSumata(who); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci >= Own(PoolData::kThicketAsk) && ci <= Own(PoolData::kThicketAskLast)) {
				LaterSave(0.3f, [who] { Hair::ThicketAsk(who); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci >= Own(PoolData::kThicketGive) && ci <= Own(PoolData::kThicketGiveLast)) {
				LaterSave(0.6f, [who] { Hair::ThicketGive(who); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCelBuyHoney)) {
				LaterSave(0.8f, [] { CelBuyHoney(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLys3Start)) {
				Dib3Start();
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLys3Report)) {
				Dib3Stage(30);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel13Next)) {  // 0.18.18
				LaterSave(0.5f, [] { Cel13Start(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel13Give)) {
				LaterSave(0.5f, [] { Cel13Give(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLys4Start)) {
				LaterSave(0.3f, [] { Dib4Stage(10); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLys4Advise)) {
				LaterSave(0.6f, [] { Dib4Advise(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLys4Ritual)) {
				LaterSave(0.8f, [] { Dib4Ritual(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci >= Own(PoolData::kLys4Check) && ci <= Own(PoolData::kLys4CheckLast)) {
				LaterSave(0.8f, [] { Dib4Check(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCelianTalk)) {
				LaterSave(1.0f, [who] { Dib3(0, who); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kHalvarTalk)) {
				LaterSave(1.0f, [who] { Dib3(1, who); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kZaidTalk)) {
				LaterSave(0.8f, [who] { Dib3(2, who); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kZaidDrink)) {
				LaterSave(0.8f, [who] { Dib3(3, who); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLys2Start)) {
				Dib2(0);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLys2Oil)) {
				LaterSave(0.8f, [] { Dib2(1); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLys2Dance)) {
				LaterSave(0.8f, [] { Dib2(2); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLys2Skin)) {
				LaterSave(0.8f, [] { Dib2(3); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLys2Oath)) {
				LaterSave(0.8f, [] { Dib2(4); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel11Next)) {
				QuestStage(QuestOf(PoolData::kCel11Quest), 10, { 10, 20, 25 }, 30);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel11Give)) {
				LaterSave(0.5f, [] { Cel810Give(11); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel12Next)) {
				QuestStage(QuestOf(PoolData::kCel12Quest), 10, { 10, 20 }, 30);
				if (auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kCodexCopy))) {
					RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(it, nullptr, 1, nullptr);
				}
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel12Give)) {
				LaterSave(0.5f, [] { Cel810Give(12); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kUragTrade)) {
				LaterSave(1.0f, [who] {
					auto u = RE::TESForm::LookupByID<RE::Actor>(who);
					auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kCodexCopy));
					if (!u || !it) {
						return;
					}
					CallMethod(static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton()), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(it),
						static_cast<std::int32_t>(1), true, static_cast<RE::TESObjectREFR*>(u));
					DonorCount(u);
					g_amountMul = 1.0f;
					CollectFrom(u);
				});
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel8Next)) {
				QuestStage(QuestOf(PoolData::kCel8Quest), 10, { 10, 20, 25 }, 30);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel9Next)) {
				QuestStage(QuestOf(PoolData::kCel9Quest), 10, { 10, 20, 25 }, 30);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel10Next)) {
				QuestStage(QuestOf(PoolData::kCel10Quest), 10, { 10, 20, 25 }, 30);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel8Give)) {
				LaterSave(0.5f, [] { Cel810Give(8); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel9Give)) {
				LaterSave(0.5f, [] { Cel810Give(9); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel10Give)) {
				LaterSave(0.5f, [] { Cel810Give(10); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel7Dibella)) {
				Dib1Stage(5);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLysMeet)) {
				Dib1Stage(20);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kLysAsk)) {
				Dib1Stage(30);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kShelfStart)) {
				ShelfStart();
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kShelfGive)) {
				LaterSave(0.5f, [] { ShelfGive(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel7Next)) {
				Cel45(70);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel7Give)) {
				LaterSave(0.5f, [] { Cel45(71); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel4Next)) {
				Cel45(40);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel4Mead)) {
				LaterSave(0.5f, [] { Cel45(41); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel4Wash)) {
				LaterSave(0.5f, [] { Cel45(42); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel4Give)) {
				LaterSave(0.5f, [] { Cel45(43); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel5Next)) {
				Cel45(50);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel5Win1) || ci == Own(PoolData::kCel5Win2) || ci == Own(PoolData::kCel5Heal)) {
				LaterSave(0.5f, [] { Cel45(51); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel5Give)) {
				LaterSave(0.5f, [] { Cel45(53); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel3Next)) {
				if (auto pocket = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kPocketFaction))) {
					RE::PlayerCharacter::GetSingleton()->AddToFaction(pocket, 0);
				}
				Cel3Stage(10);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel3Buy)) {
				LaterSave(0.5f, [] {
					auto pc = RE::PlayerCharacter::GetSingleton();
					if (auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F)) {
						CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(gold), static_cast<std::int32_t>(300), false,
							static_cast<RE::TESObjectREFR*>(nullptr));
					}
					if (auto gem = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kWhisperGem))) {
						CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "AddItem", nullptr, static_cast<RE::TESForm*>(gem), static_cast<std::int32_t>(1), false);
					}
					Cel3Stage(20);
				});
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel3Back)) {
				LaterSave(0.5f, [] { Cel3Back(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel3Give)) {
				LaterSave(0.5f, [] { Cel3Give(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel2Next)) {
				Cel2Stage(10);
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel2Persuade)) {
				LaterSave(0.5f, [] { UragHandsCodex(false); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel2Bribe)) {
				LaterSave(0.5f, [] { UragHandsCodex(true); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (ci == Own(PoolData::kCel2Give)) {
				LaterSave(0.5f, [] { Cel2Give(); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (const auto info = a_event->topicInfoFormID; info == Own(PoolData::kBalAsk) || info == Own(PoolData::kBalAsk2)) {
				BalObjective(20, true);
				BalStage(30);
				BalObjective(30, false);
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kBalVigil)) {
				BalObjective(30, true);
				g_bal.slow = 1;
				if (auto charm = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kBalCharm))) {
					RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(charm, nullptr, 1, nullptr);
				}
				BalStage(40);
				for (std::int32_t o : { 41, 42, 43 }) {
					BalObjective(o, false);
				}
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kBalDibella)) {
				Fade(4.0f);
				Blush(20.0f);
				LaterSave(2.0f, [] { BalTrial(1, 41); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kBalMara)) {
				LaterSave(1.0f, [] { BalTrial(2, 42); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kPactOrder)) {
				g_pact.route = 2;
				PactStage(5);
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kPactEiraTalk) || info == Own(PoolData::kPactLiviaTalk) || info == Own(PoolData::kPactHelgaTalk)) {
				g_pact.talked |= info == Own(PoolData::kPactEiraTalk) ? 1 : info == Own(PoolData::kPactLiviaTalk) ? 2 : 4;
				if (g_pact.talked == 7 && g_pact.stage == 20) {
					LaterSave(3.0f, [] { PactSummoned(); });
				}
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kPactEscape)) {
				LaterSave(1.0f, [] { PactEscape(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kPactDeal1) || info == Own(PoolData::kPactDeal2) || info == Own(PoolData::kPactDeal3)) {
				PactStage(35);
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kPactBlood)) {
				PactStage(40);
				LaterSave(0.5f, [] {
					if (!g_pact.borak) {
						if (auto r = PlaceOwn(PoolData::kPactBorak, GorekOrKeep(), 200.0f, 0.0f)) {
							g_pact.borak = r->GetFormID();
						}
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kPactPickChief)) {
				g_pact.partner = 1;
				PactStage(42);
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kPactPickBorak)) {
				g_pact.partner = 2;
				PactStage(43);
				LaterSave(2.0f, [] {
					auto pc = RE::PlayerCharacter::GetSingleton();
					if (auto r = PlaceOwn(PoolData::kPactRival, pc, 0.0f, 450.0f)) {
						g_pact.rival = r->GetFormID();
						CallMethod(r, "Actor", "StartCombat", nullptr, static_cast<RE::Actor*>(pc));
						Notify("「よそ者の女を連れて族長気取りか、ボラク！」");
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kPactCup)) {
				Fade(3.0f);
				Blush(20.0f);
				LaterSave(1.5f, [] { PactStage(45); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kPactTellChief) || info == Own(PoolData::kPactTellBorak)) {
				PactStage(60);
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kNightPrice)) {
				LaterSave(1.0f, [] {
					auto b = NightBorak();
					Fade(3.0f);
					NightStage(20);
					LaterSave(3.0f, [] {
						auto msg = RE::TESForm::LookupByID(Own(PoolData::kNightHowMsg));
						if (!msg) {
							return;
						}
						CallMethod(msg, "Message", "Show",
							[](const RE::BSScript::Variable& v) {
								auto b = NightBorak();
								if (!b) {
									return;
								}
								if ((v.IsInt() ? v.GetSInt() : 0) == 0) {
									NightLoveScene(b);
								} else {
									NightStage(25);
									SceneCollect(b, true);
								}
							},
							0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
					});
					(void)b;
				});
			} else if (info == Own(PoolData::kNightPry)) {
				g_night.retryAt = static_cast<float>(GameDays()) + 2.0f;
				NightStage(35);
			} else if (info == Own(PoolData::kPactSpyTalk)) {
				LaterSave(1.0f, [] { PactSpyUnmasked(); });
			} else if (info == Own(PoolData::kPactLetterChief) || info == Own(PoolData::kPactLetterBorak)) {
				g_pact.kids = -1;
				PactStage(80);
			} else if (info == Own(PoolData::kPactEndChief) || info == Own(PoolData::kPactEndBorak)) {
				LaterSave(1.5f, [] { PactReward(); });
			} else if (info == Own(PoolData::kPactCleanse)) {
				LaterSave(1.0f, [] { PactCleanse(); });
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kBalRelapse)) {
				BalObjective(70, true);
				if (HasVigilant()) {
					g_balx.vigMask = VigilantDoneMask();
					BalStage(80);
					BalObjective(80, false);
				} else {  // no Coldharbour to go to: a second, stronger ritual takes the root
					BalStage(50);
					BalObjective(50, false);
					Notify("警戒者は、もう一度最後の儀式を行うと言った");
				}
				return RE::BSEventNotifyControl::kContinue;
			} else if (info == Own(PoolData::kBalRitual)) {
				Fade(3.0f);
				LaterSave(2.0f, [] {
					g_bal.final = 1;
					Notify("コールドハーバーの冷たい風が吹きつける……");
					SpawnAvatar(RE::PlayerCharacter::GetSingleton(), 0.0f, 400.0f, 1.45f);
				});
				return RE::BSEventNotifyControl::kContinue;
			}
			for (std::size_t i = 0; i < std::size(PoolData::kTellInfos); ++i) {
				if (a_event->topicInfoFormID == Own(PoolData::kTellInfos[i])) {
					Log("told {:08X} (line {})", who, i);
					return RE::BSEventNotifyControl::kContinue;
				}
			}
			if (const auto ai = a_event->topicInfoFormID; (ai >= Own(PoolData::kAskHonestFirst) && ai <= Own(PoolData::kAskHonestLast)) ||
															(ai >= Own(PoolData::kAskTradeFirst) && ai <= Own(PoolData::kAskTradeLast)) ||
															(ai >= Own(PoolData::kAskSeduceFirst) && ai <= Own(PoolData::kAskSeduceLast))) {
				const bool seduce = ai >= Own(PoolData::kAskSeduceFirst);
				const bool trade = !seduce && ai >= Own(PoolData::kAskTradeFirst);
				g_amountMul = seduce ? 1.2f : 0.8f;  // her hands > a plain ask or a paid one
				LaterSave(1.0f, [who, seduce, trade] {
					LoadSettings(false);
					auto a = RE::TESForm::LookupByID<RE::Actor>(who);
					if (!a) {
						return;
					}
					auto pc = RE::PlayerCharacter::GetSingleton();
					if (trade) {
						if (auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F)) {
							CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(gold), static_cast<std::int32_t>(100), false,
								static_cast<RE::TESObjectREFR*>(a));
						}
					}
					if (auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kDonorFaction))) {  // how many times he has given (his lines change from the 3rd time)
						const auto rank = a->IsInFaction(fac) ? a->GetFactionRank(fac, false) + 1 : 0;
						if (!a->IsInFaction(fac)) {
							CallMethod(a, "Actor", "AddToFaction", nullptr, fac);
						}
						CallMethod(a, "Actor", "SetFactionRank", nullptr, fac, static_cast<std::int32_t>(std::min(rank, 100)));
					}
					static std::mt19937 s_prng{ std::random_device{}() };
					if (seduce) {
						SceneCollect(a, false);
					} else if (std::uniform_real_distribution<float>(0, 1)(s_prng) < 0.35f) {
						Propose(who);  // "a vial, sure... but how about..."
					} else if (g_settings.soloScene && !a->IsChild()) {
						SceneCollect(a, true);
					} else {
						CollectFrom(a);
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			}
			if (const auto ai = a_event->topicInfoFormID; ai >= Own(PoolData::kAskMouthFirst) && ai <= Own(PoolData::kAskMouthLast)) {
				LaterSave(1.0f, [who] {
					auto a = RE::TESForm::LookupByID<RE::Actor>(who);
					if (!a) {
						return;
					}
					DonorCount(a);
					g_amountMul = 1.4f;  // by mouth
					g_sceneOral = true;
					SceneCollect(a, false);
				});
				return RE::BSEventNotifyControl::kContinue;
			}
			if (const auto ti = a_event->topicInfoFormID; ti == Own(PoolData::kLetBreast) || ti == Own(PoolData::kLetSpank) || ti == Own(PoolData::kLetGrope) ||
															ti == Own(PoolData::kLetButt) || ti == Own(PoolData::kLetChest) || ti == Own(PoolData::kLetSuck) || ti == Own(PoolData::kLetMilk)) {
				// 0.18.18: he touches / spanks her / finishes on her in an OStim scene with that action; she scoops it into the vial at the end
				const char* act = ti == Own(PoolData::kLetBreast) ? "gropingbreast" : ti == Own(PoolData::kLetSpank) ? "spanking" : ti == Own(PoolData::kLetGrope) ? "gropingbutt" :
				                  ti == Own(PoolData::kLetButt)   ? "cumonbutt" :
				                  ti == Own(PoolData::kLetSuck) || ti == Own(PoolData::kLetMilk) ? "suckingnipple" :
				                                                    "cumonchest";
				LaterSave(1.0f, [who, act] {
					if (auto a = RE::TESForm::LookupByID<RE::Actor>(who)) {
						Blush(25.0f);
						g_sceneAction = act;
						g_spankAfter = std::string_view(act) == "spanking";
						g_cumOn = std::string_view(act) == "cumonbutt" ? 1 : std::string_view(act) == "cumonchest" ? 2 : 0;
						g_amountMul = 1.2f;
						DonorCount(a);
						SceneCollect(a, false);
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			}
			if (a_event->topicInfoFormID == Own(PoolData::kAskTuft)) {  // 0.18.18: a tuft of her hair, for his seed
				LaterSave(1.0f, [who] { GiftTuft(who); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (a_event->topicInfoFormID == Own(PoolData::kAskHoneyGive)) {  // her honey, for his seed
				LaterSave(1.0f, [who] { GiftHoney(who); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (a_event->topicInfoFormID == Own(0xF34)) {  // 0.18.56: Habia - the contract fighters
				LaterSave(0.6f, [who] { Arena::Open(who); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (a_event->topicInfoFormID == Own(0xF30)) {  // 0.18.54: she leans in - he answers - and she offers
				LaterSave(0.8f, [who] { Offer::OpenFor(who); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (a_event->topicInfoFormID == Own(PoolData::kAskRaw)) {  // 0.18.18: bare, as he asked
				LaterSave(1.0f, [who] { RawScene(who); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (const auto ai = a_event->topicInfoFormID; ai >= Own(PoolData::kAskCondomFirst) && ai <= Own(PoolData::kAskCondomLast)) {
				LaterSave(1.0f, [who] { AskWithCondom(who); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (const auto ai = a_event->topicInfoFormID; ai >= Own(PoolData::kAskBareFirst) && ai <= Own(PoolData::kAskBareLast)) {
				LaterSave(1.0f, [who] { AskWithShow(who, 2); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (const auto ai = a_event->topicInfoFormID; (ai >= Own(PoolData::kAskPantsFirst) && ai <= Own(PoolData::kAskPantsLast)) || (ai >= Own(PoolData::kAskStripFirst) && ai <= Own(PoolData::kAskStripLast))) {
				const bool strip = ai >= Own(PoolData::kAskStripFirst);
				LaterSave(1.0f, [who, strip] { AskWithShow(who, strip ? 1 : 0); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (!s_info || a_event->topicInfoFormID != s_info) {
				return RE::BSEventNotifyControl::kContinue;
			}
			LaterSave(1.0f, [who] {  // let the dialogue menu close first
				LoadSettings(false);
				auto a = RE::TESForm::LookupByID<RE::Actor>(who);
				if (g_settings.soloScene && a && !a->IsChild() && a->GetActorBase() && (!g_settings.maleOnly || a->GetActorBase()->GetSex() == RE::SEX::kMale)) {
					SceneCollect(a, true);
				} else {
					CollectFrom(a);
				}
			});
			return RE::BSEventNotifyControl::kContinue;
		}
	};
	TopicSink g_topic;

	// her face: SetExpressionOverride moods (12 surprise, 13 puzzled, 10 happy); eyes through Mfg Fix when it is there
	void Face(std::int32_t a_mood, std::int32_t a_strength, std::int32_t a_eyes = -1)
	{
		auto pc = static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton());
		if (a_mood < 0) {
			CallMethod(pc, "Actor", "ClearExpressionOverride", nullptr);
			CallStatic("MfgConsoleFunc", "ResetPhonemeModifier", nullptr, pc);
			return;
		}
		CallMethod(pc, "Actor", "SetExpressionOverride", nullptr, a_mood, a_strength);
		if (a_eyes >= 0) {
			CallStatic("MfgConsoleFunc", "SetModifier", nullptr, pc, static_cast<std::int32_t>(0), a_eyes);  // blink left
			CallStatic("MfgConsoleFunc", "SetModifier", nullptr, pc, static_cast<std::int32_t>(1), a_eyes);  // blink right
		}
	}

	// the moment it goes in: a short shake, the pad rumbles, her face reacts
	void InsertMoment()
	{
		LoadSettings(false);
		if (g_settings.insertShake) {
			CallStatic("Game", "ShakeCamera", nullptr, static_cast<RE::TESObjectREFR*>(nullptr), 0.35f, 0.45f);
			CallStatic("Game", "ShakeController", nullptr, 0.45f, 0.6f, 0.35f);
		}
		Blush(25.0f);
		if (g_settings.insertFace) {
			Face(12, 90, 55);  // surprise, eyes half shut
			Later(1.6f, [] { Face(10, 45, 25); });  // then a soft, relieved look
		}
	}

	// ------------------------------------------------------------------ 0.15: leaking (closed-legs walk via OAR, Fill Her Up's drip)
	// While she is in BFH_LeakingFaction our OAR sub-mod swaps in the Modesty pack's closed-legs walk / run / idle.
	// Fill Her Up's own drip armour (sr_vagLeak / sr_analLeak) shows it on her body; she keeps walking.
	struct LeakState
	{
		bool          on = false;
		int           kind = 0;     // 1 front, 2 back
		RE::FormID    armour = 0;   // the drip piece we put on
		RE::FormID    displaced = 0;  // what it pushed off that slot
		std::uint32_t serial = 0;
	};
	LeakState g_leak;
	RE::FormID g_leakOwner = 0;  // whose seed is running out (0 = unknown)
	// ------------------------------------------------------------------ 0.15.3: catch the drip in an empty vial (fresh, but only a little)

	// ------------------------------------------------------------------ 0.15.5: hiding things on / in the body; chapter 3 "門の見張り"
	void QuestStage(RE::TESQuest* q, std::int32_t a_stage, std::initializer_list<std::int32_t> a_objectives, std::int32_t a_done)
	{
		if (!q) {
			return;
		}
		if (!q->IsRunning()) {
			CallMethod(q, "Quest", "Start", nullptr);
		}
		const auto prev = static_cast<std::int32_t>(q->GetCurrentStageID());
		for (auto o : a_objectives) {
			if (o == prev && a_stage > prev) {
				CallMethod(q, "Quest", "SetObjectiveCompleted", nullptr, o, true);
			}
		}
		if (a_stage < prev) {  // 0.18.5: sent back (vial taken, lost...) -> the later objectives disappear again
			for (auto obj : q->objectives) {
				if (obj && obj->index > static_cast<std::uint16_t>(a_stage)) {
					obj->state = RE::QUEST_OBJECTIVE_STATE::kDormant;
				}
			}
		}
		CallMethod(q, "Quest", "SetCurrentStageID", nullptr, a_stage);
		for (auto o : a_objectives) {
			if (o == a_stage) {
				CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, o, true, true);
			}
		}
		if (a_stage == a_done) {
			CallMethod(q, "Quest", "CompleteQuest", nullptr);
		}
	}
	RE::TESQuest* Cel3Quest() { return RE::TESForm::LookupByID<RE::TESQuest>(Own(PoolData::kCel3Quest)); }
	void Cel3Stage(std::int32_t a_stage) { QuestStage(Cel3Quest(), a_stage, { 10, 20, 25 }, 30); Log("celestine 3: stage {}", a_stage); }
	void HideInsideAnim(RE::FormID a_item);
	struct CarryState
	{
		int  where = 0;  // 0 bag, 1 secret pocket, 2 inside (front), 3 inside (back)
		bool asked = false;
		bool inspected = false;
		float sprint = 0.0f;
	};
	CarryState g_carry;
	bool g_hideKeep = false;  // the vial goes inside but stays hers (a quest still needs it in her pack)
	void CarryInside(bool a_on)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kLeakFaction));  // the closed-legs walk
		if (!fac) {
			return;
		}
		if (a_on) {
			pc->AddToFaction(fac, 0);
		} else if (!g_leak.on) {
			CallMethod(static_cast<RE::Actor*>(pc), "Actor", "RemoveFromFaction", nullptr, fac);
		}
	}
	void CarryReset()
	{
		if (g_carry.where >= 2) {
			CarryInside(false);
		}
		g_carry = CarryState{};
	}
	void GateAsk()
	{
		auto msg = RE::TESForm::LookupByID(Own(PoolData::kHideMsg));
		if (!msg) {
			return;
		}
		CallMethod(msg, "Message", "Show",
			[](const RE::BSScript::Variable& v) {
				const int b = v.IsInt() ? v.GetSInt() : 0;
				auto pc = RE::PlayerCharacter::GetSingleton();
				auto pocket = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kPocketFaction));
				if (b == 1 && !(pocket && pc->IsInFaction(pocket))) {
					Notify("隠しポケットはまだない。荷物の中に入れたままにする");
					g_carry.where = 0;
					return;
				}
				g_carry.where = b;
				if (b >= 2) {
					Blush(25.0f);
					CarryInside(true);
					HideInsideAnim(Own(PoolData::kWhisperGem));
					Notify(b == 2 ? "……物陰で、そっと中に収める。冷たい石が、奥で存在を主張する" : "……後ろに、ゆっくりと押し込む。歩くたびに、意識してしまう");
				} else if (b == 1) {
					Notify("ローブの裏の隠しポケットに滑り込ませた");
				}
			},
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	void CheckCelestine3()
	{
		auto q = Cel3Quest();
		const auto st = q ? static_cast<std::int32_t>(q->GetCurrentStageID()) : 0;
		if (st != 20) {
			if (g_carry.asked || g_carry.where) {
				CarryReset();
			}
			return;
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto gem = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kWhisperGem));
		auto fara = FindLoaded(0x0001C197);  // Faralda at the bridge
		if (!gem || CountOf(pc, gem) == 0 || !fara || fara->IsDead()) {
			return;
		}
		const float d = pc->GetPosition().GetDistance(fara->GetPosition());
		if (d > 4000.0f && (g_carry.asked || g_carry.inspected)) {  // walked away: ask again next time
			const int keep = g_carry.where;
			g_carry.asked = g_carry.inspected = false;
			g_carry.where = keep;
			return;
		}
		if (!g_carry.asked && d < 1800.0f) {
			g_carry.asked = true;
			GateAsk();
			return;
		}
		if (g_carry.where >= 2 && pc->AsActorState()->IsSprinting()) {  // running with something inside
			g_carry.sprint += 1.0f;
			if (static_cast<int>(g_carry.sprint) % 6 == 3) {
				Blush(10.0f);
				Notify(g_carry.where == 2 ? "……走ると、奥で擦れる。息が上がる" : "……走るたびに、後ろが疼く");
			}
		}
		if (g_carry.asked && !g_carry.inspected && d < 320.0f) {
			g_carry.inspected = true;
			static std::mt19937 s_rng{ std::random_device{}() };
			const bool found = g_carry.where == 0 || (g_carry.where == 1 && std::uniform_real_distribution<float>(0, 1)(s_rng) < 0.5f);
			if (found) {
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(gem), static_cast<std::int32_t>(1), true,
					static_cast<RE::TESObjectREFR*>(fara));
				Notify(g_carry.where == 1 ? "ファラルダ「……裏地が膨らんでいるわね。出しなさい」" : "ファラルダ「この魂石は何？　大学への持ち込みは認められないわ。預かっておく」");
				Cel3Stage(25);
			} else {
				Notify(g_carry.where >= 2 ? "ファラルダ「……顔が赤いわね。熱でもあるの？　……まあいいわ、通りなさい」" : "ファラルダ「……通っていいわ」");
				Blush(15.0f);
			}
		}
	}
	void Cel3Back()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F)) {
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(gold), static_cast<std::int32_t>(200), false,
				static_cast<RE::TESObjectREFR*>(nullptr));
		}
		auto gem = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kWhisperGem));
		auto fara = FindLoaded(0x0001C197);
		if (gem && fara && CountOf(fara, gem) > 0) {
			CallMethod(static_cast<RE::TESObjectREFR*>(fara), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(gem), static_cast<std::int32_t>(1), true,
				static_cast<RE::TESObjectREFR*>(pc));
		} else if (gem) {
			pc->AddObjectToContainer(gem, nullptr, 1, nullptr);
		}
		g_carry = CarryState{};
		Cel3Stage(20);
	}
	void Cel3Give()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (auto gem = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kWhisperGem))) {
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(gem), static_cast<std::int32_t>(1), false,
				static_cast<RE::TESObjectREFR*>(nullptr));
		}
		if (auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F)) {
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "AddItem", nullptr, static_cast<RE::TESForm*>(gold), static_cast<std::int32_t>(500), false);
		}
		if (g_carry.where >= 2) {
			Fade(2.0f);
			Notify("……ようやく、取り出せた");
		}
		CarryReset();
		Cel3Stage(30);
	}


	// ------------------------------------------------------------------ 0.15.6: chapters 4 and 5
	void GiveItem(std::uint32_t a_local, std::int32_t a_n)
	{
		if (auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(a_local))) {
			CallMethod(static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton()), "ObjectReference", "AddItem", nullptr, static_cast<RE::TESForm*>(it), a_n, false);
		}
	}
	void TakeForm(RE::FormID a_id, std::int32_t a_n)
	{
		if (auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(a_id)) {
			CallMethod(static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton()), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(it), a_n, false,
				static_cast<RE::TESObjectREFR*>(nullptr));
		}
	}
	void Gold(std::int32_t a_n)
	{
		if (auto g = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F)) {
			CallMethod(static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton()), "ObjectReference", "AddItem", nullptr, static_cast<RE::TESForm*>(g), a_n, false);
		}
	}
	RE::TESQuest* QuestOf(std::uint32_t a_local) { return RE::TESForm::LookupByID<RE::TESQuest>(Own(a_local)); }
	void Cel45(int a_what)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto has = [pc](std::uint32_t l) { auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(l)); return CountOf(pc, it) > 0; };
		auto q4 = QuestOf(PoolData::kCel4Quest);
		auto q5 = QuestOf(PoolData::kCel5Quest);
		switch (a_what) {
		case 40:
			QuestStage(q4, 10, { 10, 20 }, 30);
			break;
		case 41:  // a mead for a lock of hair
			TakeForm(0x00034C5D, 1);
			GiveItem(PoolData::kRanmirHair, 1);
			[[fallthrough]];
		case 42:
			if (a_what == 42) {
				GiveItem(PoolData::kSweatShirt, 1);
			}
			Later(0.5f, [has, q4] {
				if (has(PoolData::kRanmirHair) && has(PoolData::kSweatShirt)) {
					QuestStage(q4, 20, { 10, 20 }, 30);
				}
			});
			break;
		case 43:
			TakeForm(Own(PoolData::kRanmirHair), 1);
			TakeForm(Own(PoolData::kSweatShirt), 1);
			Gold(300);
			QuestStage(q4, 30, { 10, 20 }, 30);
			break;
		case 50:
			QuestStage(q5, 10, { 10, 20 }, 30);
			break;
		case 51:  // he agreed (won the arm wrestle / patched him up): an empty vial is needed
			if (auto vial = FindEmptyVial()) {
				TakeForm(vial->GetFormID(), 1);
				GiveItem(PoolData::kNordBlood, 1);
				Blush(5.0f);
				QuestStage(q5, 20, { 10, 20 }, 30);
			} else {
				Notify("……空の小瓶がない。血を受けるものを用意してから、もう一度頼もう");
			}
			break;
		case 60:
			QuestStage(QuestOf(PoolData::kCel6Quest), 10, { 10 }, 30);
			break;
		case 61:
			TakeForm(Own(PoolData::kUsedCondom), 1);
			Gold(300);
			QuestStage(QuestOf(PoolData::kCel6Quest), 30, { 10 }, 30);
			break;
		case 70:
			QuestStage(QuestOf(PoolData::kCel7Quest), 10, { 10 }, 30);
			break;
		case 71: {  // any filled sample from a Nord man
			const Dna* pick = nullptr;
			for (auto& d : g_dna) {
				auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(d.item);
				if (d.race == 0x00013746 && d.tier > 0 && it && CountOf(pc, it) > 0) {
					pick = &d;
					break;
				}
			}
			if (!pick) {
				Notify("セレスティーヌ「……これはノルドの種じゃないわ。棚の札を、よく見て」");
				break;
			}
			TakeForm(pick->item, 1);
			Gold(600);
			Notify("セレスティーヌ「（小瓶を灯りに透かして）……ふふ、白く濁って、まだ生きてる。" + pick->name + "……いい名前ね」");
			QuestStage(QuestOf(PoolData::kCel7Quest), 30, { 10 }, 30);
			break;
		}
		case 53:
			TakeForm(Own(PoolData::kNordBlood), 1);
			Gold(400);
			QuestStage(q5, 30, { 10, 20 }, 30);
			break;
		}
	}


	// ------------------------------------------------------------------ 0.16.1: chapters 8-10
	// 8: two brothers' vials, kept apart (front / back); 9: a Redguard's, kept warm (inside, front best);
	// 10: Thongvor's, out through the Markarth gate (inside only)
	struct Carry2
	{
		bool       asked = false, inspected = false;
		int        whereA = -1, whereB = -1;
		RE::FormID itemA = 0, itemB = 0;
	};
	Carry2     g_c8, g_c9, g_c10, g_c11;
	RE::FormID g_lastWs = 0;

	const Dna* HeldDna(RE::FormID a_owner, RE::FormID a_race)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		for (auto& d : g_dna) {
			auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(d.item);
			if (d.tier > 0 && it && CountOf(pc, it) > 0 && (a_owner ? d.owner == a_owner : d.race == a_race)) {
				return &d;
			}
		}
		return nullptr;
	}
	std::int32_t StageOf(std::uint32_t a_quest)
	{
		auto q = QuestOf(a_quest);
		return q ? static_cast<std::int32_t>(q->GetCurrentStageID()) : 0;
	}
	// where to hide one vial; the answer comes back through a_done (0 bag, 1 pocket, 2 front, 3 back)
	void AskWhere(const std::string& a_intro, RE::FormID a_item, std::function<void(int)> a_done)
	{
		auto msg = RE::TESForm::LookupByID(Own(PoolData::kHideMsg));
		if (!msg) {
			a_done(0);
			return;
		}
		Notify(a_intro);
		CallMethod(msg, "Message", "Show",
			[a_item, a_done](const RE::BSScript::Variable& v) {
				int  b = v.IsInt() ? v.GetSInt() : 0;
				auto pc = RE::PlayerCharacter::GetSingleton();
				auto pocket = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kPocketFaction));
				if (b == 1 && !(pocket && pc->IsInFaction(pocket))) {
					Notify("隠しポケットはまだない。荷物の中に入れたままにする");
					b = 0;
				}
				if (b >= 2) {
					Blush(20.0f);
					CarryInside(true);
					g_hideKeep = true;
					HideInsideAnim(a_item);
					Notify(b == 2 ? "……物陰で、そっと前に収める。小瓶の冷たさが、奥で体温に馴染んでいく" : "……後ろに、ゆっくり押し込む。歩くたびに、そこにあると思い知らされる");
				} else if (b == 1) {
					Notify("ローブの裏の隠しポケットに滑り込ませた");
				}
				a_done(b);
			},
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	void TakeFromHer(RE::FormID a_item, RE::Actor* a_to)
	{
		auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(a_item);
		if (it) {
			CallMethod(static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton()), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(it),
				static_cast<std::int32_t>(1), true, static_cast<RE::TESObjectREFR*>(a_to));
		}
	}
	void SprintFlavor(int a_where)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		static float s_t = 0.0f;
		if (a_where >= 2 && pc->AsActorState()->IsSprinting()) {
			s_t += 1.0f;
			if (static_cast<int>(s_t) % 6 == 3) {
				Blush(10.0f);
				Notify(a_where == 2 ? "……走ると、奥で小瓶が擦れる。息が上がる" : "……走るたびに、後ろが疼く");
			}
		}
	}
	void CheckCelestine810()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		static std::mt19937 s_rng{ std::random_device{}() };
		auto roll = [](float p) { return std::uniform_real_distribution<float>(0, 1)(s_rng) < p; };
		// ---- 8: the brothers
		if (const auto st = StageOf(PoolData::kCel8Quest); st == 10 || st == 20) {
			auto a = HeldDna(0x00013BBD, 0);  // Balgruuf
			auto b = HeldDna(0x00013BBC, 0);  // Hrongar
			if (st == 10 && a && b) {
				g_c8 = Carry2{};
				g_c8.itemA = a->item;
				g_c8.itemB = b->item;
				QuestStage(QuestOf(PoolData::kCel8Quest), 20, { 10, 20, 25 }, 30);
			} else if (st == 20) {
				if (a && b) {  // 0.18.5: the carry state is not in the save - after a load, take the vials she holds again
					g_c8.itemA = a->item;
					g_c8.itemB = b->item;
				}
				if (!a || !b) {
					QuestStage(QuestOf(PoolData::kCel8Quest), 10, { 10, 20, 25 }, 30);
					CarryReset();
					return;
				}
				auto fara = FindLoaded(0x0001C197);
				const float d = fara ? pc->GetPosition().GetDistance(fara->GetPosition()) : 1e9f;
				if (!g_c8.asked && d < 1800.0f) {
					g_c8.asked = true;
					AskWhere("……兄の瓶は、どこに？", g_c8.itemA, [](int w) {
						g_c8.whereA = w;
						Later(1.5f, [] {
							AskWhere("……弟の瓶は、どこに？", g_c8.itemB, [](int w2) { g_c8.whereB = w2; });
						});
					});
				}
				SprintFlavor(std::max(g_c8.whereA, g_c8.whereB));
				if (g_c8.whereB >= 0 && !g_c8.inspected && d < 320.0f) {
					g_c8.inspected = true;
					bool lost = false;
					for (auto [w, item] : { std::pair{ g_c8.whereA, g_c8.itemA }, std::pair{ g_c8.whereB, g_c8.itemB } }) {
						if (w == 0 || (w == 1 && roll(0.5f))) {
							TakeFromHer(item, fara);
							lost = true;
						}
					}
					if (lost) {
						Notify("ファラルダ「……その小瓶は何？　怪しげな薬は持ち込ませないわ」――見つかった瓶は取り上げられた。もう一度、兄弟から貰い直さなければ");
						QuestStage(QuestOf(PoolData::kCel8Quest), 10, { 10, 20, 25 }, 30);
						CarryReset();
					} else {
						Blush(15.0f);
						Notify(g_c8.whereA >= 2 && g_c8.whereB >= 2 ? "ファラルダ「……歩き方が変ね。足でも痛めたの？　……通りなさい」" : "ファラルダ「……通っていいわ」");
						QuestStage(QuestOf(PoolData::kCel8Quest), 25, { 10, 20, 25 }, 30);
					}
				}
			}
		}
		// ---- 9: the desert blood, kept warm
		if (const auto st = StageOf(PoolData::kCel9Quest); st == 10 || st == 20) {
			auto r = HeldDna(0, 0x00013748);  // Redguard
			if (st == 10 && r) {
				g_c9 = Carry2{};
				g_c9.itemA = r->item;
				if (r->owner == 0x00021601) {
					Notify("ケマツの種だ。……砂漠の剣士の頭。セレスティーヌは喜ぶだろう");
				}
				QuestStage(QuestOf(PoolData::kCel9Quest), 20, { 10, 20, 25 }, 30);
			} else if (st == 20) {
				if (r) {
					g_c9.itemA = r->item;
				}
				if (!r) {
					QuestStage(QuestOf(PoolData::kCel9Quest), 10, { 10, 20, 25 }, 30);
					CarryReset();
					return;
				}
				auto fara = FindLoaded(0x0001C197);
				const float d = fara ? pc->GetPosition().GetDistance(fara->GetPosition()) : 1e9f;
				if (!g_c9.asked && d < 2500.0f) {
					g_c9.asked = true;
					AskWhere("……雪原の風が冷たい。砂漠の瓶は、どこで温める？", g_c9.itemA, [](int w) { g_c9.whereA = w; });
				}
				SprintFlavor(g_c9.whereA);
				if (g_c9.whereA >= 0 && !g_c9.inspected && d < 320.0f) {
					g_c9.inspected = true;
					if (g_c9.whereA <= 1) {
						Notify("……取り出した小瓶は、すっかり冷え切っていた。中のものは、もう動いていない");
						TakeForm(g_c9.itemA, 1);
						QuestStage(QuestOf(PoolData::kCel9Quest), 10, { 10, 20, 25 }, 30);
						CarryReset();
					} else {
						Blush(12.0f);
						Notify("……体の奥で、小瓶はまだ温かい");
						QuestStage(QuestOf(PoolData::kCel9Quest), 25, { 10, 20, 25 }, 30);
					}
				}
			}
		}
		// ---- 10: out through the Markarth gate
		auto ws = pc->GetWorldspace();
		const RE::FormID wsId = ws ? ws->GetFormID() : 0;
		if (const auto st = StageOf(PoolData::kCel10Quest); st == 10 || st == 20) {
			auto t = HeldDna(0x000133BB, 0);  // Thongvor
			if (st == 10 && t) {
				g_c10 = Carry2{};
				g_c10.itemA = t->item;
				QuestStage(QuestOf(PoolData::kCel10Quest), 20, { 10, 20, 25 }, 30);
			} else if (st == 20) {
				if (t) {
					g_c10.itemA = t->item;
				}
				if (!t) {
					QuestStage(QuestOf(PoolData::kCel10Quest), 10, { 10, 20, 25 }, 30);
					CarryReset();
				} else {
					if (!g_c10.asked && wsId == 0x00016D71) {  // in Markarth's streets
						g_c10.asked = true;
						AskWhere("……門の番は、荷物も服の裏も調べる。トングヴォルの瓶は、どこに？", g_c10.itemA, [](int w) { g_c10.whereA = w; });
					}
					SprintFlavor(g_c10.whereA);
					if (g_lastWs == 0x00016D71 && wsId && wsId != 0x00016D71) {  // just went out through the gate (0.18.5: or fast-travelled to any other worldspace)
						if (g_c10.whereA <= 1) {
							TakeForm(g_c10.itemA, 1);
							Notify("門の番「待て。……この小瓶は何だ。シルバーブラッドの館の印？　預かる」――瓶は取り上げられた");
							QuestStage(QuestOf(PoolData::kCel10Quest), 10, { 10, 20, 25 }, 30);
							CarryReset();
						} else {
							Blush(18.0f);
							Notify("門の番は荷物をひっくり返し、外套の裏まで探った。……何も出てこない。「行け」");
							QuestStage(QuestOf(PoolData::kCel10Quest), 25, { 10, 20, 25 }, 30);
						}
					}
				}
			}
		}
		// ---- 11: out of Castle Dour
		static RE::FormID s_lastCell = 0;
		auto cell = pc->GetParentCell();
		const RE::FormID cellId = cell ? cell->GetFormID() : 0;
		if (const auto st = StageOf(PoolData::kCel11Quest); st == 10 || st == 20) {
			auto t = HeldDna(0x0001327E, 0);  // General Tullius
			if (st == 10 && t) {
				g_c11 = Carry2{};
				g_c11.itemA = t->item;
				QuestStage(QuestOf(PoolData::kCel11Quest), 20, { 10, 20, 25 }, 30);
			} else if (st == 20) {
				if (t) {
					g_c11.itemA = t->item;
				}
				if (!t) {
					QuestStage(QuestOf(PoolData::kCel11Quest), 10, { 10, 20, 25 }, 30);
					CarryReset();
				} else {
					if (!g_c11.asked && cellId == 0x000213A0) {  // inside Castle Dour
						g_c11.asked = true;
						AskWhere("……城の兵は、出ていく者を必ず調べる。将軍の瓶は、どこに？", g_c11.itemA, [](int w) { g_c11.whereA = w; });
					}
					SprintFlavor(g_c11.whereA);
					if (s_lastCell == 0x000213A0 && cellId != 0x000213A0 && cellId) {
						if (g_c11.whereA <= 1) {
							TakeForm(g_c11.itemA, 1);
							Notify("帝国兵「止まれ。持ち物を見せろ。……将軍の部屋の香の匂いがするな、この小瓶。没収だ」");
							QuestStage(QuestOf(PoolData::kCel11Quest), 10, { 10, 20, 25 }, 30);
							CarryReset();
						} else {
							Blush(18.0f);
							Notify("帝国兵は荷物と外套を手早く調べ、顎で門を示した。「よし、行け」");
							QuestStage(QuestOf(PoolData::kCel11Quest), 25, { 10, 20, 25 }, 30);
						}
					}
				}
			}
		}
		if (cellId) {
			s_lastCell = cellId;
		}
		// ---- 0.18.5: reached the Midden still at "carry it back" (nobody stopped her: Faralda dead or elsewhere, another route) -> through
		if (cellId == 0x0002BCD7 || cellId == Own(PoolData::kHideoutCell)) {  // 0.18.14: or her hideout
			struct G
			{
				std::uint32_t quest;
				Carry2*       c;
				bool          warm;
			};
			const G gs[] = { { PoolData::kCel8Quest, &g_c8, false }, { PoolData::kCel9Quest, &g_c9, true }, { PoolData::kCel10Quest, &g_c10, false }, { PoolData::kCel11Quest, &g_c11, false } };
			for (auto& g : gs) {
				if (StageOf(g.quest) != 20 || !g.c->itemA || CountOf(pc, RE::TESForm::LookupByID<RE::TESBoundObject>(g.c->itemA)) <= 0) {
					continue;
				}
				if (g.warm && g.c->whereA >= 0 && g.c->whereA <= 1) {
					Notify("……取り出した小瓶は、すっかり冷え切っていた。中のものは、もう動いていない");
					TakeForm(g.c->itemA, 1);
					QuestStage(QuestOf(g.quest), 10, { 10, 20, 25 }, 30);
					CarryReset();
					continue;
				}
				Notify("……誰にも呼び止められずに、ミッデンまで戻ってこられた");
				QuestStage(QuestOf(g.quest), 25, { 10, 20, 25 }, 30);
			}
		}
		// ---- 12: Urag's
		if (StageOf(PoolData::kCel12Quest) == 10 && HeldDna(0x0001C193, 0)) {
			QuestStage(QuestOf(PoolData::kCel12Quest), 20, { 10, 20 }, 30);
		}
		if (wsId) {
			g_lastWs = wsId;
		}
	}
	void Cel810Give(int a_ch)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto take = [](RE::FormID a_item) {
			if (a_item) {
				TakeForm(a_item, 1);
			}
		};
		bool inside = false;
		if (a_ch == 8) {
			if (g_c8.whereA == g_c8.whereB && g_c8.whereA >= 2) {
				take(g_c8.itemA);
				take(g_c8.itemB);
				Notify("セレスティーヌ「……二本とも同じ所に入れたの？　蓋が緩んで、混ざってる。これじゃ比べられないわ。……もう一度」");
				QuestStage(QuestOf(PoolData::kCel8Quest), 10, { 10, 20, 25 }, 30);
				CarryReset();
				return;
			}
			inside = g_c8.whereA >= 2 || g_c8.whereB >= 2;
			take(g_c8.itemA);
			take(g_c8.itemB);
			Gold(700);
			QuestStage(QuestOf(PoolData::kCel8Quest), 30, { 10, 20, 25 }, 30);
		} else if (a_ch == 9) {
			inside = true;
			const bool kematu = [] {
				for (auto& d : g_dna) {
					if (d.item == g_c9.itemA) {
						return d.owner == 0x00021601;
					}
				}
				return false;
			}();
			take(g_c9.itemA);
			Gold(g_c9.whereA == 2 ? 800 : 600);
			if (kematu) {
				Gold(200);
				Notify("セレスティーヌ「……ケマツ？　アリクル戦士の頭の？　ふふ、大物ね」");
			}
			QuestStage(QuestOf(PoolData::kCel9Quest), 30, { 10, 20, 25 }, 30);
		} else if (a_ch == 10) {
			inside = true;
			take(g_c10.itemA);
			Gold(900);
			QuestStage(QuestOf(PoolData::kCel10Quest), 30, { 10, 20, 25 }, 30);
		} else if (a_ch == 11) {
			inside = true;
			take(g_c11.itemA);
			Gold(1000);
			QuestStage(QuestOf(PoolData::kCel11Quest), 30, { 10, 20, 25 }, 30);
		} else if (a_ch == 12) {
			auto u = HeldDna(0x0001C193, 0);
			if (!u) {
				Notify("セレスティーヌ「……ウラッグの瓶が見当たらないわよ？」");
				return;
			}
			take(u->item);
			Gold(800);
			QuestStage(QuestOf(PoolData::kCel12Quest), 30, { 10, 20 }, 30);
		}
		if (inside) {
			Fade(2.0f);
			Notify("……セレスティーヌの工房の奥で、ようやく取り出せた");
		}
		CarryReset();
		(void)pc;
	}

	// ---- Dibella arc, chapter 1: Lysia appears by the shrine in the Temple of Dibella
	void Dib1Stage(std::int32_t a_stage) { QuestStage(QuestOf(PoolData::kDib1Quest), a_stage, { 5, 10, 20 }, 30); }
	void CheckDibella()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto cell = pc ? pc->GetParentCell() : nullptr;
		if (!cell || cell->GetFormID() != 0x00016DF3 || pc->IsInCombat()) {  // MarkarthTempleofDibella
			return;
		}
		auto q = QuestOf(PoolData::kDib1Quest);
		if (!q) {
			return;
		}
		const auto st = static_cast<std::int32_t>(q->GetCurrentStageID());
		if (st >= 10) {
			return;
		}
		auto shrine = RE::TESForm::LookupByID<RE::TESObjectREFR>(0x00107D8F);  // ShrineofDibella
		static int s_waits = 0;
		RE::TESObjectREFR* at = shrine && shrine->Is3DLoaded() ? shrine : nullptr;
		if (!at && ++s_waits > 8) {  // 0.18.5: the shrine isn't loaded (moved/disabled by another mod) -> she comes to the player
			at = pc;
		}
		if (!at) {
			return;
		}
		s_waits = 0;
		if (PlaceOwn(PoolData::kLysia, at, at == pc ? 150.0f : -90.0f, 60.0f)) {
			Dib1Stage(10);
		}
	}

	// ---- side quest "空いた棚の札": 3 samples each from four human races
	struct ShelfRace
	{
		RE::FormID  race;
		std::uint32_t glob;
		const char* name;
		const char* line;
	};
	const ShelfRace kShelf[4] = {
		{ 0x00013746, PoolData::kShelfNord, "ノルド", "……北の血。荒っぽいけれど、強い" },
		{ 0x00013744, PoolData::kShelfImperial, "インペリアル", "……帝都の血。どこにでも馴染む、器用な血ね" },
		{ 0x00013741, PoolData::kShelfBreton, "ブレトン", "……ブレトン。人とエルフのあいだ。魔力の匂いがする" },
		{ 0x00013748, PoolData::kShelfRedguard, "レッドガード", "……砂漠の血。熱いわ、瓶越しでも" },
	};
	void ShelfGive()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto q = QuestOf(PoolData::kShelfQuest);
		if (!q) {
			return;
		}
		int given = 0, done = 0;
		std::string said;
		for (int i = 0; i < 4; ++i) {
			auto g = RE::TESForm::LookupByID<RE::TESGlobal>(Own(kShelf[i].glob));
			if (!g) {
				continue;
			}
			int have = static_cast<int>(g->value);
			for (auto& d : g_dna) {
				if (have >= 3) {
					break;
				}
				auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(d.item);
				if (d.race != kShelf[i].race || d.tier <= 0 || !it) {
					continue;
				}
				while (have < 3 && CountOf(pc, it) > 0) {
					TakeForm(d.item, 1);
					++have;
					++given;
					if (said.empty()) {
						said = kShelf[i].line;
					}
				}
			}
			g->value = static_cast<float>(have);
			CallMethod(q, "Quest", "UpdateCurrentInstanceGlobal", nullptr, g);
			if (have >= 3) {
				++done;
				CallMethod(q, "Quest", "SetObjectiveCompleted", nullptr, 10 + i, true);
			}
		}
		if (given == 0) {
			Notify("セレスティーヌ「……空いている札の瓶は、まだ持っていないみたいね。ノルド、インペリアル、ブレトン、レッドガード。男の種よ」");
			return;
		}
		Gold(150 * given);
		Notify("セレスティーヌ「（小瓶を札の前に並べながら）" + said + "」");
		if (done == 4) {
			LaterSave(2.0f, [q] {
				Gold(1000);
				GiveItem(PoolData::kCelReward, 3);
				CallMethod(q, "Quest", "SetCurrentStageID", nullptr, 100);
				CallMethod(q, "Quest", "CompleteQuest", nullptr);
				Notify("セレスティーヌ「……きれい。四つの札が全部埋まった。あなたがいなければ、何年かかったかしら」");
			});
		}
	}
	void ShelfStart()
	{
		auto q = QuestOf(PoolData::kShelfQuest);
		if (!q) {
			return;
		}
		QuestStage(q, 10, {}, 100);
		for (int i = 0; i < 4; ++i) {
			if (auto g = RE::TESForm::LookupByID<RE::TESGlobal>(Own(kShelf[i].glob))) {
				CallMethod(q, "Quest", "UpdateCurrentInstanceGlobal", nullptr, g);
			}
			CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, 10 + i, true, true);
		}
	}

	void CatchDrip()
	{
		if (!g_leak.on || !FindEmptyVial()) {
			return;
		}
		auto msg = RE::TESForm::LookupByID(Own(PoolData::kCatchMsg));
		if (!msg) {
			return;
		}
		CallMethod(msg, "Message", "Show",
			[](const RE::BSScript::Variable& v) {
				if ((v.IsInt() ? v.GetSInt() : 1) != 0) {
					return;
				}
				auto pc = RE::PlayerCharacter::GetSingleton();
				auto vial = FindEmptyVial();
				if (!vial) {
					return;
				}
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(vial), static_cast<std::int32_t>(1), true,
					static_cast<RE::TESObjectREFR*>(nullptr));
				const bool honey = GameDays() < g_aphUntil;
				if (g_leakOwner) {
					GiveDna(g_leakOwner);  // his record stays on it
					Notify(honey ? "小瓶の口を当てて受ける。……白い糸が、透明な蜜に絡んで落ちてくる" : "小瓶の口を当てて受ける。……まだ、温かい");
				} else if (honey) {
					Notify("小瓶の口を当てて受ける。……透明な蜜が、とろりと溜まっていく");
				}
				if (honey || !g_leakOwner) {
					if (auto h = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kHoneyVial))) {
						pc->AddObjectToContainer(h, nullptr, 1, nullptr);
					}
				}
				Blush(15.0f);
			},
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
	}


	// wet trails down the inner thighs: our own skinned meshes whose texture keeps flowing down; a longer one swapped in as it goes on
	RE::FormID g_trail = 0;
	int        g_trailVar = 0;  // 0.18.17: 0 the usual two streams, 1 several thin ones, 2 one leg only, 3 clear honey, 4 the first time
	std::int32_t CountOf(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_obj);
	void TrailOff()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) {
			return;
		}
		for (auto id : PoolData::kLeakTrail4) {
			if (auto arm = RE::TESForm::LookupByID<RE::TESObjectARMO>(Own(id))) {
				CallMethod(static_cast<RE::Actor*>(pc), "Actor", "UnequipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(arm), static_cast<std::int32_t>(99), true,
					static_cast<RE::TESObjectREFR*>(nullptr));
			}
		}
		for (auto id : PoolData::kLeakTrail6) {
			if (auto arm = RE::TESForm::LookupByID<RE::TESObjectARMO>(Own(id)); arm && CountOf(pc, arm) > 0) {
				CallMethod(static_cast<RE::Actor*>(pc), "Actor", "UnequipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(arm), static_cast<std::int32_t>(99), true,
					static_cast<RE::TESObjectREFR*>(nullptr));
			}
		}
		for (auto id : PoolData::kLeakTrail5) {
			if (auto arm = RE::TESForm::LookupByID<RE::TESObjectARMO>(Own(id)); arm && CountOf(pc, arm) > 0) {
				CallMethod(static_cast<RE::Actor*>(pc), "Actor", "UnequipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(arm), static_cast<std::int32_t>(99), true,
					static_cast<RE::TESObjectREFR*>(nullptr));
			}
		}
		for (auto id : PoolData::kLeakTrail) {
			if (auto arm = RE::TESForm::LookupByID<RE::TESObjectARMO>(Own(id))) {
				CallMethod(static_cast<RE::Actor*>(pc), "Actor", "UnequipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(arm), static_cast<std::int32_t>(99), true,
					static_cast<RE::TESObjectREFR*>(nullptr));
			}
		}
		g_trail = 0;
	}
	void TrailWear(int a_kind, int a_stage)  // a_kind 1 front / 2 back, a_stage 1..3
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc || !g_settings.leakTrail) {
			return;
		}
		bool orc = false;
		if (auto owner = g_leakOwner ? RE::TESForm::LookupByID<RE::Actor>(g_leakOwner) : nullptr) {
			if (auto r = owner->GetRace(); r && r->GetFormID() == 0x00013747) {  // OrcRace
				orc = true;
			}
		}
		const int  st = (a_kind == 2 ? 4 : 0) + std::clamp(a_stage, 1, 4) - 1;
		const bool alt = g_trailVar == 3 || (!orc && g_trailVar >= 1 && g_trailVar <= 2);
		auto       arm = RE::TESForm::LookupByID<RE::TESObjectARMO>(Own(g_trailVar == 4 ? PoolData::kLeakTrail6[std::clamp(a_stage, 1, 4) - 1] :
		                                                               alt               ? PoolData::kLeakTrail5[(g_trailVar - 1) * 8 + st] :
		                                                                                   PoolData::kLeakTrail4[(orc ? 8 : 0) + st]));
		if (!arm) {
			return;
		}
		const auto prev = g_trail;
		pc->AddObjectToContainer(arm, nullptr, 1, nullptr);
		CallMethod(static_cast<RE::Actor*>(pc), "Actor", "EquipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
		g_trail = arm->GetFormID();
		if (prev && prev != g_trail) {
			if (auto old = RE::TESForm::LookupByID<RE::TESObjectARMO>(prev)) {
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(old), static_cast<std::int32_t>(1), true,
					static_cast<RE::TESObjectREFR*>(nullptr));
			}
		}
	}

	void LeakStop()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) {
			return;
		}
		if (auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kLeakFaction))) {
			CallMethod(static_cast<RE::Actor*>(pc), "Actor", "RemoveFromFaction", nullptr, fac);
		}
		if (g_leak.armour) {
			if (auto arm = RE::TESForm::LookupByID<RE::TESObjectARMO>(g_leak.armour)) {
				CallMethod(static_cast<RE::Actor*>(pc), "Actor", "UnequipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(arm), static_cast<std::int32_t>(1), true,
					static_cast<RE::TESObjectREFR*>(nullptr));
			}
		}
		if (g_leak.displaced) {
			if (auto prev = RE::TESForm::LookupByID<RE::TESObjectARMO>(g_leak.displaced)) {
				CallMethod(static_cast<RE::Actor*>(pc), "Actor", "EquipItem", nullptr, static_cast<RE::TESForm*>(prev), false, true);
			}
		}
		TrailOff();
		if (g_leak.on) {
			Face(-1, 0);
		}
		g_leak = LeakState{ false, 0, 0, 0, g_leak.serial };
	}

	// a_kind 1 = front, 2 = back; lasts a_seconds, then she is herself again

	// the moment a leak starts: slow motion, the camera drawn in low, and her reaction
	struct LeakCam { bool saved = false; bool wasFirst = false; float zoom = 0.0f; RE::NiPoint3 off{}; };
	LeakCam g_leakCam;

	RE::ThirdPersonState* ThirdPerson()
	{
		auto cam = RE::PlayerCamera::GetSingleton();
		if (!cam || !cam->currentState || cam->currentState->id != RE::CameraStates::kThirdPerson) {
			return nullptr;
		}
		return static_cast<RE::ThirdPersonState*>(cam->currentState.get());
	}

	void LeakCamRestore()
	{
		if (!g_leakCam.saved) {
			return;
		}
		g_leakCam.saved = false;
		if (auto tp = ThirdPerson()) {
			tp->targetZoomOffset = g_leakCam.zoom;
			tp->posOffsetExpected = g_leakCam.off;
		}
		if (g_leakCam.wasFirst) {
			if (auto cam = RE::PlayerCamera::GetSingleton()) {
				cam->ForceFirstPerson();
			}
		}
	}

	void LeakMoment()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc || pc->IsInCombat() || pc->IsOnMount() || Cutin::g.active) {
			return;
		}
		// slow motion: half a real second
		if (g_settings.leakSlowmo > 0.05f && g_settings.leakSlowmo < 0.99f) {
			if (auto t = RE::BSTimer::GetSingleton()) {
				t->SetGlobalTimeMultiplier(g_settings.leakSlowmo, true);
				Later(0.5f, [] {
					if (auto t2 = RE::BSTimer::GetSingleton()) {
						t2->SetGlobalTimeMultiplier(1.0f, true);
					}
				});
			}
		}
		// camera: third person, eased in and down to the hips, a small jolt, then back after ~2.5 s
		if (g_settings.leakCamera && !g_leakCam.saved) {
			auto cam = RE::PlayerCamera::GetSingleton();
			if (cam) {
				g_leakCam.wasFirst = cam->IsInFirstPerson();
				if (g_leakCam.wasFirst) {
					cam->ForceThirdPerson();
				}
				Later(0.15f, [] {
					if (auto tp = ThirdPerson()) {
						g_leakCam.zoom = tp->targetZoomOffset;
						g_leakCam.off = tp->posOffsetExpected;
						g_leakCam.saved = true;
						tp->targetZoomOffset = 0.0f;            // pulled in close
						tp->posOffsetExpected.z -= 28.0f;        // looking at the hips
						tp->posOffsetExpected.x += 12.0f;        // a little off to the side
					}
					CallStatic("Game", "ShakeCamera", nullptr, static_cast<RE::TESObjectREFR*>(nullptr), 0.18f, 0.35f);
					CallStatic("Game", "ShakeController", nullptr, 0.2f, 0.35f, 0.3f);
				});
				Later(2.8f, [] { LeakCamRestore(); });
			}
		}
		// her reaction: stop short and flinch, a small gasp, then glance around
		if (g_settings.leakReaction) {
			HoldPlayer(true);
			if (!Anim(pc, "IdleNervous")) {
				Anim(pc, "IdleWipeBrow");
			}
			Voice(pc, Heat::kMild);
			Face(9, 55, 40);  // startled
			Later(1.4f, [] {
				Face(13, 70, 25);  // flustered, eyes down
			});
			Later(2.2f, [] {
				auto p = RE::PlayerCharacter::GetSingleton();
				Anim(p, "IdleStop");
				HoldPlayer(false);
			});
		}
	}

	void LeakStart(int a_kind, float a_seconds)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc || g_leak.on) {
			return;
		}
		auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kLeakFaction));
		if (fac) {
			pc->AddToFaction(fac, 0);
		}
		g_leak.on = true;
		g_leak.kind = a_kind;
		const std::uint32_t ser = ++g_leak.serial;
		// Fill Her Up's drip piece when it is installed
		auto dh = RE::TESDataHandler::GetSingleton();
		if (auto arm = dh->LookupForm<RE::TESObjectARMO>(a_kind == 2 ? 0x3319 : 0x3318, "sr_FillHerUp.esp")) {
			const auto slot = arm->GetSlotMask().get();
			if (auto worn = pc->GetWornArmor(slot); worn && worn != arm) {
				g_leak.displaced = worn->GetFormID();
			}
			pc->AddObjectToContainer(arm, nullptr, 1, nullptr);
			CallMethod(static_cast<RE::Actor*>(pc), "Actor", "EquipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
			g_leak.armour = arm->GetFormID();
		}
		// 0.18.9: Fill Her Up - what runs out leaves her belly: a share of its pool is absorbed (quietly) over the leak
		if (g_settings.fhuLeak && dh->LookupModByName("sr_FillHerUp.esp")) {
			const std::string key = a_kind == 2 ? "sr.inflater.cum.anal" : "sr.inflater.cum.vaginal";
			const int         pool = a_kind == 2 ? 2 : 1;
			const int         secs = std::max(2, static_cast<int>(a_seconds));
			CallStatic("StorageUtil", "GetFloatValue",
				[pool, secs](const RE::BSScript::Variable& v) {
					const float have = v.IsFloat() ? v.GetFloat() : 0.0f;
					if (have > 0.05f) {
						auto me = RE::PlayerCharacter::GetSingleton();
						RunModEvent("SR_AbsorbEvent", { PushForm(me), PushInt(pool), PushFloat(have * 0.35f), PushInt(secs), PushString("") });
						Log("Fill Her Up: leaking out, {:.2f} of {:.2f} leaves the {}", have * 0.35f, have, pool == 2 ? "anal pool" : "vaginal pool");
					}
				},
				static_cast<RE::TESForm*>(pc), key, 0.0f);
		}
		Face(13, 60, 20);  // flustered
		Blush(20.0f);
		LeakMoment();
		Later(3.0f, [] { CatchDrip(); });
		// the trail starts short and creeps down toward the knees; 0.18.17: each time it runs a little differently
		{
			static std::mt19937 s_rng{ std::random_device{}() };
			g_trailVar = static_cast<int>(s_rng() % 3);  // the usual / several thin streams / one leg only
		}
		TrailWear(a_kind, 1);
		Later(std::max(4.0f, a_seconds * 0.25f), [ser, a_kind] {
			if (g_leak.on && g_leak.serial == ser) {
				TrailWear(a_kind, 2);
			}
		});
		Later(std::max(8.0f, a_seconds * 0.55f), [ser, a_kind] {
			if (g_leak.on && g_leak.serial == ser) {
				TrailWear(a_kind, 3);
			}
		});
		Later(std::max(12.0f, a_seconds * 0.8f), [ser, a_kind] {  // down to the ankles
			if (g_leak.on && g_leak.serial == ser) {
				TrailWear(a_kind, 4);
			}
		});
		Notify(a_kind == 2 ? "……後ろから、じわりと漏れてくる" : "……脚のあいだを、じわりと伝っていく");
		Log("leak start kind {} for {:.0f}s", a_kind, a_seconds);
		Later(a_seconds, [ser] {
			if (g_leak.on && g_leak.serial == ser) {
				LeakStop();
			}
		});
	}

	bool g_hideOnly = false;  // the Night Pact: the bottle goes in to be hidden, not used
	void StartInsert(RE::FormID a_item);
	void HideInsideAnim(RE::FormID a_item)
	{
		g_hideOnly = true;
		StartInsert(a_item);
	}
	void HiddenVialIn(RE::FormID a_item);
	void StartInsert(RE::FormID a_item)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		g_dnaBusy = true;
		LoadSettings(false);  // MCM changes take effect at once
		// insertion: animation (when registered), voice, camera, then it is in after insertSeconds
		static std::mt19937 s_rng{ std::random_device{}() };
		// SGO4's two insertions, plus SexLab Body Search's "Extra Pocket" when it is installed (its coin bag shows our item)
		auto*       dh = RE::TESDataHandler::GetSingleton();
		auto        pocket = dh->LookupForm<RE::TESObjectANIO>(0xBFB55, "BodySearch.esp");
		const int   pick = static_cast<int>(s_rng() % (pocket ? 3u : 2u));
		const char* insertAnim = pick == 2 ? "ExtraPocketPullin" : (pick == 1 ? "dse-sgo-insert02-01" : "dse-sgo-insert01-01");
		const bool  egg = a_item == Own(PoolData::kLiveEgg);
		const char* held = egg ? "BFHeredity\\AobjChaurusEgg.nif" : (a_item == Own(PoolData::kWhisperGem) ? "Clutter\\SoulGem\\SoulGemBlack01.nif" : "BFHeredity\\AobjSemenBottle.nif");
		if (auto anio = dh->LookupForm<RE::TESObjectANIO>(0x8E5, kPlugin)) {
			anio->SetModel(held);
		}
		if (pocket) {
			pocket->SetModel(pick == 2 ? held : "AnimObjects\\BodySearch\\AOBakaCoinbag.nif");
		}
		Log("insert: {}", insertAnim);
		const bool          anim = Anim(pc, insertAnim);
		HoldPlayer(true);
		g_inserting = true;
		if (g_settings.insertFace) {
			Face(13, 55, 15);  // nervous while she gets ready
		}
		Blush(10.0f);
		VoiceLoop(pc->GetFormID(), 0.0f, g_settings.insertSeconds, [] { return g_inserting.load(); });
		// behind -> slowly round to the front (whole body) -> face; the player is held until the shot is over
		const float camLen = g_settings.camera ? std::max(g_settings.insertSeconds + 1.0f, g_settings.insertCameraSeconds) : g_settings.insertSeconds + 1.0f;
		Camera(pc, camLen, true);
		Later(g_settings.insertSeconds, [a_item, anim, camLen] {
			g_inserting = false;
			InsertMoment();
			Voice(RE::PlayerCharacter::GetSingleton(), Heat::kHot);
			if (g_hideOnly) {
				g_hideOnly = false;
				HiddenVialIn(a_item);
			} else if (a_item == Own(PoolData::kLiveEgg)) {
				CarryEggs();
			} else if (auto d = DnaByItem(a_item)) {
				InjectDna(*d);
				g_leakOwner = d->owner;
				if (g_settings.leakAfterInsert && std::uniform_real_distribution<float>(0, 1)(s_rng) < g_settings.leakChance) {
					const float wait = std::uniform_real_distribution<float>(25.0f, 70.0f)(s_rng);
					LaterSave(wait, [] { LeakStart(1, g_settings.leakSeconds); });
				}
				// OCum's look of it on her (its mesh / overlay, by OCum's own settings)
				if (auto om = g_settings.useOCum ? RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xF38, "OCum.esp") : nullptr) {
					const std::int32_t intensity = d->tier >= 100 ? 4 : (d->tier >= 50 ? 2 : 1);
					CallMethod(om, "OCumMaleScript", "ApplyCumVaginal", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), intensity, static_cast<std::int32_t>(0));
				}
			}
			Later(std::max(1.0f, camLen - g_settings.insertSeconds), [anim] {
				if (anim) {
					Anim(RE::PlayerCharacter::GetSingleton(), "IdleForceDefaultState");
				}
				Face(-1, 0);
				if (auto pocket = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectANIO>(0xBFB55, "BodySearch.esp")) {
					pocket->SetModel("AnimObjects\\BodySearch\\AOBakaCoinbag.nif");  // Body Search's own pocket animation keeps its bag
				}
				ReleasePlayerAfterCamera();
				g_dnaBusy = false;
			});
		});
	}

	// ------------------------------------------------------------------ 0.14.6: TRX condoms (any armour from a plugin named "...Condom...")
	bool IsCondom(RE::TESForm* a_form)
	{
		auto arm = a_form ? a_form->As<RE::TESObjectARMO>() : nullptr;
		auto file = arm ? arm->GetFile(0) : nullptr;
		if (!file) {
			return false;
		}
		std::string fn(file->GetFilename());
		std::transform(fn.begin(), fn.end(), fn.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return fn.find("condom") != std::string::npos;
	}
	bool WearsCondom(RE::Actor* a)
	{
		if (!a) {
			return false;
		}
		auto inv = a->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
		for (auto& [obj, data] : inv) {
			if (data.second && data.second->IsWorn() && IsCondom(obj)) {
				return true;
			}
		}
		return false;
	}
	// 0.18.52: TRX condoms by their material: how likely they are to break (they all feel the same). Stalhrim never breaks;
	// the light (LT) ones are thinner and break half as often again.
	int CondomGrade(RE::TESForm* a_c)
	{
		const std::string n = a_c && a_c->GetName() ? a_c->GetName() : "";
		if (n.find("Stalhrim") != std::string::npos) return 4;
		if (n.find("Ebony") != std::string::npos || n.find("Daedric") != std::string::npos) return 3;
		if (n.find("Elven") != std::string::npos || n.find("Glass") != std::string::npos) return 2;
		if (n.find("Quicksilver") != std::string::npos) return 1;
		return 0;
	}
	bool CondomThin(RE::TESForm* a_c) { return a_c && a_c->GetName() && std::string(a_c->GetName()).find("(LT)") != std::string::npos; }
	const char* CondomWord(RE::TESForm* a_c)
	{
		static const char* k[] = { "革の避妊具", "水銀の避妊具", "上等な避妊具", "黒檀の避妊具", "スタルリムの避妊具" };
		return k[std::clamp(CondomGrade(a_c), 0, 4)];
	}
	RE::TESObjectARMO* WornCondom(RE::Actor* a)
	{
		if (!a) return nullptr;
		auto inv = a->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
		for (auto& [obj, data] : inv) {
			if (data.second && data.second->IsWorn() && IsCondom(obj)) return obj->As<RE::TESObjectARMO>();
		}
		return nullptr;
	}
	RE::TESBoundObject* BestCondom()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		RE::TESBoundObject* best = nullptr;
		int score = -1;
		auto inv = pc->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
		for (auto& [obj, data] : inv) {
			if (data.first <= 0 || !IsCondom(obj) || (data.second && data.second->IsWorn())) continue;
			const int sc = CondomGrade(obj) * 2 + (CondomThin(obj) ? 0 : 1);
			if (sc > score) score = sc, best = obj;
		}
		return best;
	}
	float BreakChance(RE::Actor* a_him)
	{
		auto c = WornCondom(a_him);
		if (!c || g_settings.condomBreak <= 0.0f) return 0.0f;
		static constexpr float kBase[] = { 0.06f, 0.04f, 0.02f, 0.01f, 0.0f };
		float p = kBase[std::clamp(CondomGrade(c), 0, 4)];
		if (CondomThin(c)) p *= 1.5f;
		if (auto r = a_him->GetRace(); r && r->GetFormID() == 0x13747) p *= 1.5f;  // an orc: too tight a fit
		if (Stud::Of(a_him).tier >= 2) p *= 1.2f;
		return std::min(0.5f, p * g_settings.condomBreak / 0.03f);
	}
	// she hands him one of her condoms: he wears it, they do it, and afterwards he gives her what is in it
	void BodyCountCondom();
	// 0.18.18: the scene's undressing must not take it off: while he holds it, it stays on (checked every 2 s for a while)
	void KeepCondomOn(RE::FormID a_who, RE::FormID a_cid, int a_left)
	{
		Later(2.0f, [a_who, a_cid, a_left] {
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
			auto c = RE::TESForm::LookupByID<RE::TESObjectARMO>(a_cid);
			if (!a || !c || a_left <= 0 || g_assistCondom != a_cid) {
				return;
			}
			if (CountOf(a, c) > 0 && a->GetWornArmor(c->GetSlotMask().get()) != c) {
				CallMethod(a, "Actor", "EquipItem", nullptr, static_cast<RE::TESForm*>(c), true, true);
				Log("condom: put back on {:08X} (the scene had taken it off)", a_who);
			}
			KeepCondomOn(a_who, a_cid, a_left - 1);
		});
	}
	void AskWithCondom(RE::FormID a_who)
	{
		auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!a || !pc) {
			return;
		}
		RE::TESBoundObject* condom = nullptr;
		auto inv = pc->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
		for (auto& [obj, data] : inv) {
			if (data.first > 0 && IsCondom(obj) && !(data.second && data.second->IsWorn())) {
				condom = obj;
				break;
			}
		}
		if (!condom) {
			Notify("……避妊具を持っていなかった");
			return;
		}
		if (g_dnaBusy.load()) {
			return;
		}
		DonorCount(a);
		CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(condom), static_cast<std::int32_t>(1), true,
			static_cast<RE::TESObjectREFR*>(a));
		const RE::FormID cid = condom->GetFormID();
		Blush(10.0f);
		Notify("避妊具を手渡すと、彼は少し照れながら着けた");
		BodyCountCondom();
		Later(1.0f, [a_who, cid] {
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
			auto c = RE::TESForm::LookupByID(cid);
			if (!a || !c) {
				return;
			}
			CallMethod(a, "Actor", "EquipItem", nullptr, c, true, true);
			g_amountMul = 1.3f;  // the real thing, kept whole in the rubber
			g_assistCondom = cid;
			g_sceneVaginal = true;
			SceneCollect(a, false);
			KeepCondomOn(a_who, cid, 90);
		});
	}

	// 0.18: 素股 — never inside; over panties, bare thighs, or with a condom on him
	void AskSumata(RE::FormID a_who)
	{
		auto msg = RE::TESForm::LookupByID(Own(PoolData::kSumataMsg));
		if (!msg || g_dnaBusy.load()) {
			return;
		}
		CallMethod(msg, "Message", "Show",
			[a_who](const RE::BSScript::Variable& v) {
				const int pick = v.IsInt() ? v.GetSInt() : 3;
				SKSE::GetTaskInterface()->AddTask([a_who, pick] {
					auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
					auto pc = RE::PlayerCharacter::GetSingleton();
					if (!a || !pc || pick > 2) {
						return;
					}
					const bool panties = WearsPanties();
					if (pick == 0 && !panties) {
						Notify("……今は何も履いていない。布越しにはできない");
						return;
					}
					if (pick > 0 && panties) {
						Notify("……下着を脱がないと、直には挟めない");
						return;
					}
					if (pick == 2) {
						RE::TESBoundObject* condom = nullptr;
						auto inv = pc->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
						for (auto& [obj, data] : inv) {
							if (data.first > 0 && IsCondom(obj) && !(data.second && data.second->IsWorn())) {
								condom = obj;
								break;
							}
						}
						if (!condom) {
							Notify("……避妊具を持っていなかった");
							return;
						}
						CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(condom), static_cast<std::int32_t>(1), true, static_cast<RE::TESObjectREFR*>(a));
						const RE::FormID cid = condom->GetFormID();
						BodyCountCondom();
						Notify("避妊具を着けてもらって、太ももを閉じる。薄い膜越しに、熱が行き来する");
						Later(1.0f, [a_who, cid] {
							auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
							auto c = RE::TESForm::LookupByID(cid);
							if (!a || !c) return;
							CallMethod(a, "Actor", "EquipItem", nullptr, c, true, true);
							g_amountMul = 1.3f;
							g_assistCondom = cid;
							g_sceneAction = "thighjob";
							SceneCollect(a, false);
						});
						return;
					}
					DonorCount(a);
					Blush(pick == 0 ? 20.0f : 30.0f);
					Notify(pick == 0 ? "下着一枚を隔てて、擦りつけられる。布越しの熱に、思わず声が漏れた" : "太ももを閉じて、彼を挟む。入れないまま、ゆっくりと擦れ合う");
					Later(1.0f, [a_who, pick] {
						auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
						if (!a) return;
						g_amountMul = pick == 0 ? 1.2f : 1.3f;
						g_sceneAction = pick == 0 ? "grindingpenis" : "thighjob";
						SceneCollect(a, false);
					});
				});
			},
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	struct UsedCondom
	{
		float amount = 0.0f;
		bool  given = false;
	};
	std::unordered_map<RE::FormID, UsedCondom> g_usedCondoms;  // men whose condom has her... no: has his seed in it, until it is taken off

	struct DroppedCondom
	{
		RE::FormID ref = 0;
		RE::FormID owner = 0;
		float      amount = 0.0f;
	};
	std::vector<DroppedCondom> g_droppedCondoms;
	bool HasUsedCondom(RE::FormID a_him) { return g_usedCondoms.count(a_him) > 0; }
	struct HeldCondom
	{
		RE::FormID owner = 0;
		float      amount = 0.0f;
		float      day = 0.0f;
	};
	std::vector<HeldCondom> g_heldCondoms;  // used condoms she keeps (no vial at hand): emptied into one when she has it

	// without a vial she keeps the whole thing, and empties it when she gets one (if it has not dried by then)
	void KeepCondom(RE::FormID a_owner, float a_amount, bool a_addItem)
	{
		if (a_addItem) {
			if (auto misc = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kUsedCondom))) {
				RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(misc, nullptr, 1, nullptr);
			}
		}
		g_heldCondoms.push_back({ a_owner, a_amount, static_cast<float>(GameDays()) });
		Notify("空の小瓶がない……使用済みの避妊具ごと、そっとしまっておいた");
	}

	void GiveUsedCondom(RE::FormID a_him, bool a_found)
	{
		auto it = g_usedCondoms.find(a_him);
		if (it == g_usedCondoms.end() || it->second.given) {
			return;
		}
		it->second.given = true;
		const float amount = std::clamp(it->second.amount, 0.05f, 1.0f);
		g_usedCondoms.erase(it);
		if (!g_settings.condomCollect || !g_settings.dna) {
			return;
		}
		auto him = RE::TESForm::LookupByID<RE::Actor>(a_him);
		if (!him || him->IsDead()) {
			return;
		}
		const std::string who = him->GetDisplayFullName() ? him->GetDisplayFullName() : "?";
		if (a_found) {
			// he never took it off in front of her: he throws it away where he stands, and she can pick it up
			if (auto misc = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kUsedCondom))) {
				if (auto ref = him->PlaceObjectAtMe(misc, false)) {
					const float  h = him->GetAngleZ();
					RE::NiPoint3 at = him->GetPosition() + RE::NiPoint3{ std::sin(h + 1.2f) * 35.0f, std::cos(h + 1.2f) * 35.0f, 4.0f };
					ref->SetPosition(at);
					g_droppedCondoms.push_back({ ref->GetFormID(), a_him, amount });
					if (g_droppedCondoms.size() > 16) {
						g_droppedCondoms.erase(g_droppedCondoms.begin());
					}
					Notify(who + "が、使用済みの避妊具を足元に捨てていった");
					return;
				}
			}
		}
		if (NeedVialMissing()) {
			KeepCondom(a_him, amount, true);
			return;
		}
		Notify("……外された避妊具の中身を、こっそり小瓶に移した");
		g_virOverride = amount;
		g_dnaToPlayer = true;
		GiveDnaBF(a_him);
	}

	// she picks up a thrown-away used condom: what is in it goes into his DNA bottle, the rubber is thrown away
	void PickUsedCondom(RE::FormID a_ref)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto misc = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kUsedCondom));
		auto drop = [pc, misc] {
			if (misc) {
				pc->RemoveItem(misc, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			}
		};
		if (g_droppedCondoms.empty()) {
			drop();
			Notify("……中身はもう乾いていた");
			return;
		}
		auto it = std::find_if(g_droppedCondoms.begin(), g_droppedCondoms.end(), [a_ref](const DroppedCondom& d) { return a_ref && d.ref == a_ref; });
		if (it == g_droppedCondoms.end()) {
			it = std::prev(g_droppedCondoms.end());
		}
		const DroppedCondom d = *it;
		g_droppedCondoms.erase(it);
		if (!g_settings.condomCollect || !g_settings.dna) {
			drop();
			return;
		}
		if (NeedVialMissing()) {
			KeepCondom(d.owner, d.amount, false);  // it is already in her bag
			return;
		}
		drop();
		Notify("拾った使用済みの避妊具の中身を、小瓶に移した");
		g_virOverride = d.amount;
		g_dnaToPlayer = true;
		GiveDnaBF(d.owner);
	}

	// called when a new Beeing Female sperm entry (index a_idx, from a_him) appears in her: true = it was caught by his condom
	bool CondomCatch(RE::Actor* a_him, int a_idx)
	{
		if (!g_settings.condomGuard || !a_him || !WearsCondom(a_him)) {
			return false;
		}
		static std::mt19937 s_rng{ std::random_device{}() };
		const std::string who = a_him->GetDisplayFullName() ? a_him->GetDisplayFullName() : "?";
		if (std::uniform_real_distribution<float>(0, 1)(s_rng) < BreakChance(a_him)) {
			Stud::Flag(a_him->GetFormID(), 2);
			Chron::How(a_him->GetFormID(), 2);
			Notify(std::string("……") + CondomWord(WornCondom(a_him)) + "が、破れていた");
			Face(9, 70, 30);
			Blush(25.0f);
			Log("condom: {} broke", who);
			return false;
		}
		auto       pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
		const auto him = a_him->GetFormID();
		// keep how much was in it, then take the entry back out of her
		CallStatic(
			"StorageUtil", "FloatListGet",
			[pc, him, a_idx, who](const RE::BSScript::Variable& v) {
				const float amount = v.IsFloat() ? v.GetFloat() : 0.6f;
				CallStatic("StorageUtil", "FormListRemoveAt", nullptr, pc, std::string("FW.SpermName"), static_cast<std::int32_t>(a_idx));
				CallStatic("StorageUtil", "FloatListRemoveAt", nullptr, pc, std::string("FW.SpermTime"), static_cast<std::int32_t>(a_idx));
				CallStatic("StorageUtil", "FloatListRemoveAt", nullptr, pc, std::string("FW.SpermAmount"), static_cast<std::int32_t>(a_idx));
				auto& u = g_usedCondoms[him];
				u.amount = std::max(u.amount, amount);
				u.given = false;
				Log("condom: {} caught it ({:.2f})", who, amount);
				Notify(who + "は、避妊具の中で果てた");
				// if he never takes it off (scene ends with it on, he walks away), it is found later
				LaterSave(90.0f, [him] { GiveUsedCondom(him, true); });
			},
			pc, std::string("FW.SpermAmount"), static_cast<std::int32_t>(a_idx));
		return true;
	}

	class EquipSink : public RE::BSTEventSink<RE::TESEquipEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* a_event, RE::BSTEventSource<RE::TESEquipEvent>*) override
		{
			// he takes off a used condom: what is in it goes to her bottle
			if (a_event && !a_event->equipped && a_event->actor && !a_event->actor->IsPlayerRef()) {
				const RE::FormID him = a_event->actor->GetFormID();
				const RE::FormID item = a_event->baseObject;
				SKSE::GetTaskInterface()->AddTask([him, item] {
					if (g_usedCondoms.count(him) && IsCondom(RE::TESForm::LookupByID(item))) {
						GiveUsedCondom(him, false);
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			}
			if (a_event && a_event->actor && a_event->actor->IsPlayerRef()) {
				g_sweatHoldMs = SweatNowMs() + 4000;
				const RE::FormID it = a_event->baseObject;
				const bool on = a_event->equipped;
				SKSE::GetTaskInterface()->AddTask([it, on] { Rear::OnEquip(it, on); });  // 0.18.53: the plug
			}
			if (!a_event || !a_event->equipped || !a_event->actor || !a_event->actor->IsPlayerRef()) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const RE::FormID item = a_event->baseObject;
			if (item == Own(0xF36)) {  // 0.18.56: the book as an item to use (reading a BOOK crashes with SkyrimNet): unequip, open once the inventory is closed
				SKSE::GetTaskInterface()->AddTask([item] {
					if (auto f = RE::TESForm::LookupByID(item)) CallMethod(static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), "Actor", "UnequipItem", nullptr, f, false, true);
					static std::function<void(int)> s_wait;
					s_wait = [](int a_n) {
						auto ui = RE::UI::GetSingleton();
						if (a_n < 100 && ui && (ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME) || ui->IsMenuOpen(RE::FavoritesMenu::MENU_NAME))) {
							Later(0.3f, [a_n] { s_wait(a_n + 1); });
							return;
						}
						BookToggle();
					};
					s_wait(0);
				});
				return RE::BSEventNotifyControl::kContinue;
			}
			SKSE::GetTaskInterface()->AddTask([item] {
				if (UsePregnancyItem(item)) {
					return;
				}
				if (auto alch = RE::TESForm::LookupByID<RE::AlchemyItem>(item); alch && !alch->IsFood() && !DnaByItem(item) && g_settings.potionVial > 0.0f) {
					static std::mt19937 s_rng{ std::random_device{}() };
					if (std::uniform_real_distribution<float>(0, 1)(s_rng) < g_settings.potionVial) {
						if (auto vial = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kEmptyVial))) {
							RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(vial, nullptr, 1, nullptr);
						}
					}
				}
				if (DnaByItem(item) || item == Own(PoolData::kLiveEgg)) {
					g_pendingDna.push_back(item);  // played once the inventory is closed
				}
			});
			return RE::BSEventNotifyControl::kContinue;
		}
	};
	EquipSink g_equip;

	// ------------------------------------------------------------------ births
	void FinishParents(int a_idx, RE::FormID a_dad)  // main thread
	{
		auto& s = g_slots[a_idx];
		s.father = a_dad;
		s.querying = false;
		s.state = State::kApplied;
		Log("child {:08X} (base {:08X}): mother {:08X} father {:08X} seed {:08X}", s.actor, s.base, s.mother, s.father, s.seed);
		if (g_settings.inherit) {
			const char* step = "looks";
			try {
				auto npc = RE::TESForm::LookupByID<RE::TESNPC>(s.base);
				s.looks = ComputeLooks(s, npc ? npc->race : nullptr);
				step = "write";
				WriteLooks(npc, s.looks);
				step = "mouth";
				HalfMouth(s, npc);
				step = "clothes";
				if (auto kid = RE::TESForm::LookupByID<RE::Actor>(s.actor)) KidWear::Dress(kid, s.seed);
				step = "3d";
				Refresh3D(s.actor);
				Log("child {:08X}: the parents' looks are on it", s.actor);
			} catch (const std::exception& e) {
				Log("ERROR: child {:08X}: inheriting failed at {} ({})", s.actor, step, e.what());
			} catch (...) {
				Log("ERROR: child {:08X}: inheriting failed at {}", s.actor, step);
			}
		}
		{
			auto kid = RE::TESForm::LookupByID<RE::Actor>(s.actor);
			auto npc = RE::TESForm::LookupByID<RE::TESNPC>(s.base);
			const int sex = npc ? (npc->GetSex() == RE::SEX::kFemale ? 1 : 0) : -1;
			const RE::FormID kidId = s.actor, dad = s.father;
			const bool hatched = s.hatched;
			if (hatched) s.named = true;  // it keeps the name it was given as a baby
			// 0.18.65: SkyrimNet remembers whose child it is (once per child)
			CallStatic("StorageUtil", "GetIntValue",
				[kidId, dad, sex, hatched](const RE::BSScript::Variable& v) {
					if (v.IsInt() && v.GetSInt() != 0) return;
					SKSE::GetTaskInterface()->AddTask([kidId, dad, sex, hatched] {
						auto kid = RE::TESForm::LookupByID<RE::Actor>(kidId);
						if (!kid) return;
						const std::string name = ChildNames::FirstOf(kid->GetDisplayFullName() ? kid->GetDisplayFullName() : "", dad);
						if (hatched) {
							Tell::Grew(dad, name);
							Notify(name + "は、もう抱っこ紐におさまらないほど大きくなった");
						} else {
							Tell::Birth(dad, name, sex);
						}
						CallStatic("StorageUtil", "SetIntValue", nullptr, static_cast<RE::TESForm*>(kid), std::string("BFH.Told"), static_cast<std::int32_t>(1));
					});
				},
				static_cast<RE::TESForm*>(kid), std::string("BFH.Told"), static_cast<std::int32_t>(0));
		}
		if (g_settings.nameOnBirth && !s.named) {
			g_namingQueue.push_back(s.actor);
		}
		KidReveal::Shown(s.actor);
		if (BirthPrep::Armed()) BirthPrep::Apply();
		else RefreshRaceLists();
	}

	void ReadParents(int a_idx)
	{
		auto& s = g_slots[a_idx];
		auto  a = RE::TESForm::LookupByID<RE::Actor>(s.actor);
		if (!a || s.querying) {
			return;
		}
		s.querying = true;
		// 0.18.65: the answers come back on a Papyrus thread; everything that touches the slots or the game's forms is
		// done on the main thread (the looks were written from the Papyrus thread before, and never got applied)
		CallStatic("StorageUtil", "GetFormValue",
			[a_idx](const RE::BSScript::Variable& v) {
				const RE::FormID momId = AsForm(v) ? AsForm(v)->GetFormID() : 0;
				SKSE::GetTaskInterface()->AddTask([a_idx, momId] {
					auto& s = g_slots[a_idx];
					if (!momId) {
						s.querying = false;  // not set yet, ask again next tick
						if (++s.asks == 30) Log("child {:08X}: Beeing Female has not given it a mother yet", s.actor);
						return;
					}
					s.mother = momId;
					CallStatic("StorageUtil", "GetFormValue",
						[a_idx](const RE::BSScript::Variable& v2) {
							const RE::FormID dadId = AsForm(v2) ? AsForm(v2)->GetFormID() : 0;
							SKSE::GetTaskInterface()->AddTask([a_idx, dadId] { FinishParents(a_idx, dadId); });
						},
						RE::TESForm::LookupByID<RE::Actor>(s.actor), std::string("FW.Child.Father"), static_cast<RE::TESForm*>(nullptr));
				});
			},
			a, std::string("FW.Child.Mother"), static_cast<RE::TESForm*>(nullptr));
	}

	// Beeing Female's cycle: StorageUtil "FW.CurrentState" on the woman (0 follicular, 1 ovulation, 2 luteal, 3 menstruation, ...)
	std::atomic<int> g_lastCycle{ -1 };
	// pregnant: a growing belly has no six-pack. The abs morphs are taken back under our own key in step with the stage.
	std::atomic<float> g_absStage{ -1.0f };
	std::mutex         g_absLock;
	std::map<std::string, float> g_absSet;

	void ApplySoftAbs(int a_state)
	{
		LoadSettings(false);
		float t = 0.0f;
		if (g_settings.softAbs) {
			switch (a_state) {
			case 4: t = 0.4f; break;
			case 5: t = 0.75f; break;
			case 6:
			case 7: t = 1.0f; break;
			case 8: t = 0.5f; break;  // recovering
			default: break;
			}
		}
		t *= g_settings.softAbsStrength;
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) {
			return;
		}
		auto ref = static_cast<RE::TESObjectREFR*>(pc);
		for (const char* name : { "MuscleAbs", "MuscleMoreAbs_v2" }) {
			const std::string morph(name);
			CallStatic(
				"NiOverride", "GetBodyMorph",
				[morph, t](const RE::BSScript::Variable& v) {
					const float sbm = v.IsFloat() ? v.GetFloat() : 0.0f;
					const float want = t > 0.0f ? -(sbm + g_settings.bakedAbs) * t : 0.0f;
					{
						std::scoped_lock l(g_absLock);
						auto it = g_absSet.find(morph);
						const float had = it == g_absSet.end() ? 0.0f : it->second;
						if (std::abs(had - want) < 0.01f && it != g_absSet.end()) {
							return;
						}
						g_absSet[morph] = want;
					}
					auto pc = RE::PlayerCharacter::GetSingleton();
					auto ref = static_cast<RE::TESObjectREFR*>(pc);
					if (want == 0.0f) {
						CallStatic("NiOverride", "ClearBodyMorph", nullptr, ref, morph, std::string("BFHeredity"));
					} else {
						CallStatic("NiOverride", "SetBodyMorph", nullptr, ref, morph, std::string("BFHeredity"), want);
					}
					CallStatic("NiOverride", "UpdateModelWeight", nullptr, ref);
					Log("soft abs: {} = {:.2f}", morph, want);
				},
				ref, morph, std::string("Skill Based Muscle.esp"));
		}
	}


	// ------------------------------------------------------------------ 0.11: the womb HUD
	float g_stateSince = 0.0f;  // our own clock for the state, when Beeing Female's is not readable
	int   g_lastSperm = -1;
	std::string FormName(RE::TESForm* f)
	{
		auto a = f ? f->As<RE::Actor>() : nullptr;
		const char* n = a ? a->GetDisplayFullName() : (f ? f->GetName() : nullptr);
		return n && *n ? n : "";
	}
	void FatherName(std::function<void(std::string)> a_cb)
	{
		CallStatic(
			"StorageUtil", "FormListGet", [a_cb](const RE::BSScript::Variable& v) { a_cb(FormName(AsForm(v))); },
			static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("FW.ChildFather"), static_cast<std::int32_t>(0));
	}
	void WombState(int a_last, int a_st)
	{
		BirthPrep::g_state = a_st;  // 0.18.64
		Womb::g_show = g_settings.wombHud;
		Womb::g_scale = std::clamp(g_settings.hudScale, 0.4f, 3.0f);
		Womb::g_corner = g_settings.hudCorner & 3;
		{
			std::scoped_lock l(Womb::g_lock);
			Womb::g_data.state = a_st;
		}
		if (a_last == a_st) {
			return;
		}
		g_stateSince = GameDays();
		if (a_last < 0) {
			return;
		}
		const auto pink = Womb::Col(255, 170, 210, 1.0f), gold = Womb::Col(255, 220, 140, 1.0f), red = Womb::Col(230, 90, 110, 1.0f);
		if (a_st == 1) {
			Womb::Push("排卵しました", "卵が、ゆっくりと降りてくる……", gold);
			Womb::Pop("卵", "＋", gold);
			Blush(8.0f);
		} else if (a_st == 4 && a_last <= 3) {
			Womb::g_flashReq = true;
			Womb::Pop("孕", "！！", pink);
			FatherName([pink](std::string n) { Womb::Push("孕　ん　だ", n.empty() ? "― 胎の奥で、ひとつに結ばれた ―" : "― " + n + "の種が、胎の奥で実を結んだ ―", pink); });  // 0.18.68
		} else if (a_st == 3) {
			Womb::Push("月のものが来た", "今回は、授からなかった", red);
		} else if (a_st == 5) {
			Womb::Push("お腹が膨らみ始めた", "小さな命が、確かにここにいる", pink);
			Womb::Pop("胎", "＋＋", pink);
		} else if (a_st == 6) {
			Womb::Push("妊娠後期", "もうすぐ会える", pink);
		} else if (a_st == 8 && a_last == 7) {
			Birth::Born();  // 0.18.53: the child comes out, joined by the cord
			Womb::Push("生まれた", "胎が、ゆっくりと元に戻っていく", gold);
		}
	}
	int RaceLook(RE::Actor* a)
	{
		if (!a) {
			return Womb::kHuman;
		}
		auto        race = a->GetRace();
		const auto  id = race ? race->GetFormID() : 0;
		const char* rn = race ? race->GetFullName() : "";
		auto        kw = [a](RE::FormID f) {
            auto k = RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSKeyword>(f, "Skyrim.esm");
            return k && a->HasKeyword(k);
		};
		if (kw(0x013797)) {  // ActorTypeDaedra
			return Womb::kDaedra;
		}
		if (kw(0x0A82BB)) {  // Vampire
			return Womb::kVampire;
		}
		if (id == 0x013747 || id == 0x0A82B9 || std::strstr(rn, "Orc") || std::strstr(rn, "オーク")) {
			return Womb::kOrc;
		}
		if (id == 0x013745 || id == 0x088845 || std::strstr(rn, "Khajiit") || std::strstr(rn, "カジート")) {
			return Womb::kKhajiit;
		}
		if (id == 0x013740 || id == 0x08883A || std::strstr(rn, "Argonian") || std::strstr(rn, "アルゴニアン")) {
			return Womb::kArgonian;
		}
		if (id == 0x013743 || id == 0x013749 || id == 0x013742 || id == 0x088840 || id == 0x088884 || id == 0x08883D || std::strstr(rn, "Elf") ||
			std::strstr(rn, "エルフ") || std::strstr(rn, "アルトマー") || std::strstr(rn, "ボズマー") || std::strstr(rn, "ダンマー")) {
			return Womb::kElf;
		}
		if (kw(0x013795) || kw(0x013798) || id == 0x0CDD84) {  // creatures, animals, werewolves
			return Womb::kBeast;
		}
		return Womb::kHuman;
	}
	// 0.18.68: how a man's seed looks in the womb HUD - by his race, then by himself (stronger men swim harder)
	Womb::Data::Seed SeedLook(RE::Actor* a)
	{
		Womb::Data::Seed sd;
		if (!a) return sd;
		const auto& lk = Womb::LookOf(RaceLook(a));
		sd.r = lk.r, sd.g = lk.g, sd.b = lk.b, sd.wiggle = lk.wiggle, sd.tail = lk.tail, sd.head = lk.head, sd.glow = lk.glow;
		const RE::FormID rid = a->GetRace() ? (a->GetRace()->GetFormID() & 0xFFFFFF) : 0;
		auto set = [&](int r, int g, int b, float speed, float head, float wig, float glow) { sd.r = r, sd.g = g, sd.b = b, sd.speed = speed, sd.head = head, sd.wiggle = wig, sd.glow = glow; };
		switch (rid) {
		case 0x013746: case 0x088794: set(165, 205, 255, 1.0f, 2.6f, 8.5f, 0.10f); break;   // ノルド: pale blue, many, long-lived
		case 0x013748: case 0x088846: set(240, 175, 80, 1.4f, 2.3f, 10.0f, 0.15f); break;   // レッドガード: amber, fast and straight
		case 0x013744: case 0x088844: set(240, 238, 230, 1.05f, 2.4f, 9.0f, 0.05f); break;  // インペリアル
		case 0x013741: case 0x08883C: set(205, 185, 255, 1.0f, 2.3f, 9.0f, 0.35f); break;   // ブレトン: a faint magic
		case 0x013743: case 0x088840: set(255, 225, 150, 1.1f, 2.2f, 8.0f, 0.40f); break;   // アルトマー: gold, few but strong
		case 0x013749: case 0x088884: set(185, 225, 130, 1.25f, 2.1f, 11.0f, 0.15f); break; // ボズマー
		case 0x013742: case 0x08883D: set(230, 115, 100, 1.05f, 2.5f, 9.0f, 0.25f); break;  // ダンマー: ash red, stubborn
		case 0x013747: case 0x0A82B9: set(110, 225, 140, 0.8f, 3.6f, 12.0f, 0.20f); break;  // オーク: big, pushes through
		case 0x013745: case 0x088845: set(255, 180, 90, 1.15f, 2.4f, 13.0f, 0.15f); break;  // カジート: a lashing tail
		case 0x013740: case 0x08883A: set(90, 225, 205, 1.0f, 2.2f, 7.0f, 0.20f); break;    // アルゴニアン
		default: break;
		}
		if (auto av = a->AsActorValueOwner()) {  // the man himself: his strength in his seed
			const float lvl = static_cast<float>(a->GetLevel());
			sd.speed *= std::clamp(0.9f + lvl / 200.0f, 0.9f, 1.25f);
			if (av->GetActorValue(RE::ActorValue::kMagicka) > av->GetActorValue(RE::ActorValue::kStamina) * 1.3f) sd.glow = std::min(0.6f, sd.glow + 0.2f);
			else if (av->GetActorValue(RE::ActorValue::kStamina) > av->GetActorValue(RE::ActorValue::kMagicka) * 1.3f) sd.head *= 1.1f;
		}
		sd.name = a->GetDisplayFullName() ? a->GetDisplayFullName() : "";
		return sd;
	}
	// 0.18.68: whose seed is in her and how much of it (Beeing Female's FW.SpermName / FW.SpermAmount), for the HUD
	void ReadSeeds(int a_n)
	{
		auto pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
		const int n = std::min(a_n, 10);
		if (n <= 0) {
			std::scoped_lock l(Womb::g_lock);
			Womb::g_data.seedN = 0;
			return;
		}
		auto got = std::make_shared<std::vector<std::pair<RE::FormID, float>>>(n);
		auto left = std::make_shared<int>(n * 2);
		auto done = [got] {
			std::vector<std::pair<RE::FormID, float>> sum;
			float total = 0.0f;
			for (auto& [id, amt] : *got) {
				if (!id) continue;
				const float v = std::max(0.05f, amt);
				total += v;
				auto it = std::find_if(sum.begin(), sum.end(), [&](auto& x) { return x.first == id; });
				if (it == sum.end()) sum.push_back({ id, v });
				else it->second += v;
			}
			std::sort(sum.begin(), sum.end(), [](auto& x, auto& y) { return x.second > y.second; });
			Womb::Data::Seed seeds[4];
			int k = 0;
			for (; k < static_cast<int>(sum.size()) && k < 4; ++k) {
				seeds[k] = SeedLook(RE::TESForm::LookupByID<RE::Actor>(sum[k].first));
				seeds[k].share = total > 0.0f ? sum[k].second / total : 0.0f;
			}
			std::scoped_lock l(Womb::g_lock);
			for (int i = 0; i < 4; ++i) Womb::g_data.seeds[i] = seeds[i];
			Womb::g_data.seedN = k;
		};
		for (int i = 0; i < n; ++i) {
			CallStatic("StorageUtil", "FormListGet", [got, left, done, i](const RE::BSScript::Variable& f) {
				(*got)[i].first = AsForm(f) ? AsForm(f)->GetFormID() : 0;
				if (--*left == 0) done();
			}, pc, std::string("FW.SpermName"), static_cast<std::int32_t>(i));
			CallStatic("StorageUtil", "FloatListGet", [got, left, done, i](const RE::BSScript::Variable& v) {
				(*got)[i].second = v.IsFloat() ? v.GetFloat() : 1.0f;
				if (--*left == 0) done();
			}, pc, std::string("FW.SpermAmount"), static_cast<std::int32_t>(i));
		}
	}
	void UpdateWomb()
	{
		auto pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
		CallStatic(
			"StorageUtil", "GetFloatValue",
			[](const RE::BSScript::Variable& v) {
				const float enter = v.IsFloat() ? v.GetFloat() : 0.0f;
				const float since = enter > 0.0f ? enter : g_stateSince;
				std::scoped_lock l(Womb::g_lock);
				Womb::g_data.daysIn = std::max(0.0f, GameDays() - since);
			},
			pc, std::string("FW.StateEnterTime"), 0.0f);
		CallStatic(
			"StorageUtil", "FormListCount",
			[pc](const RE::BSScript::Variable& v) {
				const int n = v.IsInt() ? v.GetSInt() : 0;
				{
					std::scoped_lock l(Womb::g_lock);
					Womb::g_data.sperm = n;
				}
				const int was = std::exchange(g_lastSperm, n);
				ReadSeeds(n);  // 0.18.68
				if (n <= 0) {
					return;
				}
				{
					std::scoped_lock l(Womb::g_lock);
					Womb::g_data.donorN = std::min(n, 6);
				}
				for (int i = 0; i < std::min(n, 6); ++i) {
					CallStatic(
						"StorageUtil", "FormListGet",
						[i](const RE::BSScript::Variable& f) {
							const int look = RaceLook(AsForm(f) ? AsForm(f)->As<RE::Actor>() : nullptr);
							std::scoped_lock l(Womb::g_lock);
							Womb::g_data.donors[i] = look;
						},
						pc, std::string("FW.SpermName"), static_cast<std::int32_t>(n - 1 - i));
				}
				CallStatic(
					"StorageUtil", "FormListGet",
					[n, was](const RE::BSScript::Variable& f) {
						// his condom caught it: take it back out before Beeing Female can use it
						if (was >= 0 && n > was) {
							auto him = AsForm(f) ? AsForm(f)->As<RE::Actor>() : nullptr;
							if (CondomCatch(him, n - 1)) {
								g_lastSperm = n - 1;
								return;
							}
						}
						const std::string who = FormName(AsForm(f));
						{
							std::scoped_lock l(Womb::g_lock);
							Womb::g_data.donor = who.empty() ? "" : "いちばん新しいのは " + who;
						}
						if (was >= 0 && n > was && g_lastCycle.load() >= 0 && g_lastCycle.load() <= 3) {
							Womb::Push("胎内に注がれた", who.empty() ? "奥へ、奥へと熱が満ちていく" : who + "の熱が、奥へと満ちていく", Womb::Col(255, 200, 225, 1.0f));
						}
					},
					pc, std::string("FW.SpermName"), static_cast<std::int32_t>(n - 1));
			},
			pc, std::string("FW.SpermName"));
		CallStatic(
			"StorageUtil", "FormListGet",
			[](const RE::BSScript::Variable& v) {
				auto        dad = AsForm(v) ? AsForm(v)->As<RE::Actor>() : nullptr;
				const int   look = dad ? RaceLook(dad) : -1;
				std::scoped_lock l(Womb::g_lock);
				Womb::g_data.father = FormName(AsForm(v));
				Womb::g_data.fatherLook = look;
				Womb::g_data.fatherId = dad ? dad->GetFormID() : 0;
				Womb::g_data.fatherRace = dad && dad->GetRace() ? dad->GetRace()->GetFormID() : 0;
			},
			pc, std::string("FW.ChildFather"), static_cast<std::int32_t>(0));
		CallStatic(
			"StorageUtil", "GetIntValue",
			[](const RE::BSScript::Variable& v) {
				std::scoped_lock l(Womb::g_lock);
				Womb::g_data.unborn = v.IsInt() ? v.GetSInt() : 0;
			},
			pc, std::string("FW.NumChilds"), static_cast<std::int32_t>(0));
		CallStatic(
			"OSLAroused_ModInterface", "GetArousal",
			[](const RE::BSScript::Variable& v) {
				std::scoped_lock l(Womb::g_lock);
				Womb::g_data.arousal = v.IsFloat() ? v.GetFloat() : (v.IsInt() ? static_cast<float>(v.GetSInt()) : Womb::g_data.arousal);
			},
			static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()));
	}

	// ------------------------------------------------------------------ 0.11: flushed when aroused, shy when seen naked
	void Face(std::int32_t a_mood, std::int32_t a_strength, std::int32_t a_eyes);
	void CheckMood()
	{
		static float s_next = 0.0f;  // real seconds
		static float s_clock = 0.0f;
		s_clock += 1.0f;
		if (s_clock < s_next || g_inserting || Cutin::g.active || Cutin::g_pending) {
			return;
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto ui = RE::UI::GetSingleton();
		if (!pc || pc->IsInCombat() || (ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME)))) {
			return;
		}
		float arousal;
		{
			std::scoped_lock l(Womb::g_lock);
			arousal = Womb::g_data.arousal;
		}
		if (g_settings.shameFace && !pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody)) {
			static auto npcKw = RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSKeyword>(0x013794, "Skyrim.esm");
			bool        seen = false;
			if (auto pl = RE::ProcessLists::GetSingleton()) {
				for (auto& h : pl->highActorHandles) {
					auto a = h.get();
					if (a && a.get() != pc && !a->IsDead() && !a->IsHostileToActor(pc) && (!npcKw || a->HasKeyword(npcKw)) &&
						a->GetPosition().GetDistance(pc->GetPosition()) < 900.0f) {
						seen = true;
						break;
					}
				}
			}
			if (seen) {
				Face(13, 60, 40);  // flustered
				Blush(12.0f);
				Notify("……見られてる");
				Later(6.0f, [] { Face(-1, 0, -1); });
				s_next = s_clock + 60.0f;
				return;
			}
		}
		if (g_settings.moodFace && arousal >= 70.0f) {
			Face(10, static_cast<std::int32_t>(25 + (arousal - 70.0f)), 35);  // flushed, heavy-lidded
			Blush(4.0f);
			Later(8.0f, [] { Face(-1, 0, -1); });
			s_next = s_clock + 45.0f;
		}
	}

	bool IsOrc(RE::Actor* a)
	{
		auto        race = a ? a->GetRace() : nullptr;
		const char* rn = race ? race->GetFullName() : "";
		return race && (race->GetFormID() == 0x013747 || race->GetFormID() == 0x0A82B9 || std::strstr(rn, "Orc") || std::strstr(rn, "オーク"));
	}

	// ------------------------------------------------------------------ 0.14.1: Night Pact (honey trap, a Blood Pact side quest)
	RE::TESQuest* NightQuest() { return RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(PoolData::kNightQuest, kPlugin); }
	void NightStage(std::int32_t a_stage)
	{
		static constexpr std::int32_t kObj[] = { 10, 20, 25, 30, 35 };
		const auto has = [](std::int32_t st) { return std::find(std::begin(kObj), std::end(kObj), st) != std::end(kObj); };
		auto q = NightQuest();
		if (q && has(g_night.stage)) {
			CallMethod(q, "Quest", "SetObjectiveCompleted", nullptr, g_night.stage, true);
		}
		g_night.stage = a_stage;
		if (q) {
			if (a_stage == 10 && !q->IsRunning()) {
				CallMethod(q, "Quest", "Start", nullptr);
			}
			CallMethod(q, "Quest", "SetCurrentStageID", nullptr, a_stage);
			if (has(a_stage)) {
				CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, a_stage, true, true);
			}
			if (a_stage == 100) {
				CallMethod(q, "Quest", "CompleteQuest", nullptr);
			}
		}
		Log("night: stage {}", a_stage);
	}
	RE::Actor* NightBorak()
	{
		if (g_pact.borak) {
			if (auto b = RE::TESForm::LookupByID<RE::Actor>(g_pact.borak)) {
				return b;
			}
		}
		if (auto r = PlaceOwn(PoolData::kPactBorak, GorekOrKeep(), 200.0f, 0.0f)) {
			g_pact.borak = r->GetFormID();
			return r->As<RE::Actor>();
		}
		return nullptr;
	}
	// the first DNA bottle she carries
	RE::TESBoundObject* NightFindVial()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto counts = pc->GetInventoryCounts();
		for (auto id : PoolData::kDna) {
			auto item = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(id));
			if (auto it = item ? counts.find(item) : counts.end(); it != counts.end() && it->second > 0) {
				return item;
			}
		}
		return nullptr;
	}
	void HiddenVialIn(RE::FormID a_item)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (a_item == Own(PoolData::kWhisperGem)) {
			Notify("……魂石は、もうどこにも見えない");
			return;
		}
		if (std::exchange(g_hideKeep, false)) {
			Notify("……小瓶は、もう外からは見えない");
			return;
		}
		if (auto item = RE::TESForm::LookupByID<RE::TESBoundObject>(a_item)) {
			pc->RemoveItem(item, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			g_night.vial = a_item;
		}
		Notify("小瓶はもう、どこにも見えない");
	}
	// a love scene with him (OStim, else SexLab); then Beeing Female gets his seed
	void NightLoveScene(RE::Actor* a)
	{
		const RE::FormID id = a->GetFormID();
		auto done = [id] {
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto him = RE::TESForm::LookupByID<RE::Actor>(id);
			auto ctrl = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x182A, "BeeingFemale.esm");
			if (him && ctrl) {
				CallMethod(ctrl, "FWController", "AddSperm", nullptr, static_cast<RE::Actor*>(pc), him, 1.0f);
			}
			g_night.method = 1;
			g_night.t0 = static_cast<float>(GameDays());
			Blush(30.0f);
			Notify("彼の温もりと匂いが、まだ体に残っている。……急いで要塞を出なければ");
			NightStage(30);
		};
		if (RE::TESDataHandler::GetSingleton()->LookupModByName("OStim.esp")) {
			std::vector<RE::Actor*> actors{ a, RE::PlayerCharacter::GetSingleton() };
			CallStatic(
				"OLibrary", "GetRandomSceneWithAction",
				[id, done](const RE::BSScript::Variable& v) {
					const std::string scene = v.IsString() ? std::string(v.GetString()) : std::string();
					auto npc = RE::TESForm::LookupByID<RE::Actor>(id);
					if (!npc) {
						return;
					}
					std::vector<RE::Actor*> act{ npc, RE::PlayerCharacter::GetSingleton() };
					CallStatic(
						"OThread", "QuickStart",
						[done](const RE::BSScript::Variable& t) {
							const int tid = t.IsInt() ? t.GetSInt() : -1;
							if (tid < 0) {
								Notify("OStim のシーンを始められませんでした");
								return;
							}
							WaitWhile([tid](std::function<void(bool)> a_answer) {
								CallStatic("OThread", "IsRunning", [a_answer](const RE::BSScript::Variable& r) { a_answer(r.IsBool() && r.GetBool()); }, static_cast<std::int32_t>(tid));
							},
								done);
						},
						act, scene, static_cast<RE::TESObjectREFR*>(nullptr));
				},
				actors, std::string("vaginalsex"));
			return;
		}
		auto sl = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xD62, "SexLab.esm");
		if (!sl) {
			Fade(3.0f);
			Later(2.0f, done);
			return;
		}
		RE::Actor* none = nullptr;
		CallMethod(sl, "SexLabFramework", "QuickStart",
			[id, done](const RE::BSScript::Variable&) {
				Later(4.0f, [id, done] {
					WaitWhile([id](std::function<void(bool)> a_answer) {
						auto sl2 = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xD62, "SexLab.esm");
						CallMethod(sl2, "SexLabFramework", "IsActorActive", [a_answer](const RE::BSScript::Variable& r) { a_answer(r.IsBool() && r.GetBool()); },
							RE::TESForm::LookupByID<RE::Actor>(id));
					},
						done);
				});
			},
			static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), a, none, none, none, none, std::string("BFHNight"), std::string("Vaginal"));
	}
	void NightChooseHide()
	{
		auto msg = RE::TESForm::LookupByID(Own(PoolData::kNightHideMsg));
		if (!msg) {
			return;
		}
		CallMethod(msg, "Message", "Show",
			[](const RE::BSScript::Variable& v) {
				const int b = v.IsInt() ? v.GetSInt() : 0;
				g_night.place = static_cast<std::uint8_t>(b + 1);
				auto vial = NightFindVial();
				if (!vial) {
					return;
				}
				if (g_night.place == 4) {
					g_hideOnly = true;
					StartInsert(vial->GetFormID());
				} else if (g_night.place == 5) {
					RE::PlayerCharacter::GetSingleton()->RemoveItem(vial, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
					g_night.vial = vial->GetFormID();
					Notify("小瓶を布に包み、門の外の茂みの根元に埋めた。あとで掘り出せばいい");
				} else {
					static const char* where[] = { "", "ブーツの中敷きの下に滑り込ませた", "コルセットの縫い目に押し込んだ", "結い上げた髪の奥に挿した" };
					Notify(std::string("小瓶を") + where[g_night.place]);
				}
			},
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	void NightCaught(RE::Actor* a_guard)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		std::string who = a_guard ? a_guard->GetDisplayFullName() : "見張り";
		if (g_night.method == 2) {
			if (auto vial = NightFindVial()) {
				pc->RemoveItem(vial, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			}
			Notify(who + "「待て。……なんだ、この小瓶は。ボラクの匂いがするぞ」");
		} else {
			Notify(who + "「待て。……その匂い、ボラクの寝所から来たな。娼婦の真似事か」");
		}
		Fade(3.0f);
		Later(1.5f, [] {
			if (auto keep = GorekOrKeep()) {
				CallMethod(RE::PlayerCharacter::GetSingleton(), "ObjectReference", "MoveTo", nullptr, keep, 2600.0f, 0.0f, 0.0f, true);
			}
			Notify("要塞から叩き出された。ボラクも族長に叱責されたらしい。……数日は近づけない");
		});
		g_night.vial = 0;
		g_night.method = 0;
		g_night.place = 0;
		g_night.retryAt = static_cast<float>(GameDays()) + 2.0f;
		NightStage(35);
	}
	void NightEscaped()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		// hidden inside her, the seal may have given way on the run: then it is in her, not in the bottle
		static std::mt19937 s_rng{ std::random_device{}() };
		if (g_night.vial && g_night.place == 4 && std::uniform_real_distribution<float>(0, 1)(s_rng) < 0.35f) {
			auto d = DnaByItem(g_night.vial);
			auto owner = d ? RE::TESForm::LookupByID<RE::Actor>(d->owner) : nullptr;
			auto ctrl = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x182A, "BeeingFemale.esm");
			if (owner && ctrl) {
				const float amount = d->tier >= 100 ? 1.0f : (d->tier >= 50 ? 0.6f : 0.35f);
				CallMethod(ctrl, "FWController", "AddSperm", nullptr, static_cast<RE::Actor*>(pc), owner, amount);
			}
			g_leakOwner = d ? d->owner : 0;
			g_night.vial = 0;
			Blush(30.0f);
			Notify("……走っている間に、小瓶の封が緩んでいた。中身はもう瓶の中にはない");
			LeakStart(1, g_settings.leakSeconds);
		}
		if (g_night.vial) {
			if (auto item = RE::TESForm::LookupByID<RE::TESBoundObject>(g_night.vial)) {
				pc->AddObjectToContainer(item, nullptr, 1, nullptr);
			}
			Notify(g_night.place == 5 ? "茂みの根元から小瓶を掘り出した" : "隠していた小瓶を取り出した");
			g_night.vial = 0;
		}
		if (auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x00000F)) {
			pc->AddObjectToContainer(gold, nullptr, 500, nullptr);
		}
		Blush(15.0f);
		NightStage(100);
	}
	void CheckNight()
	{
		if (!HasLordbound()) {
			return;
		}
		auto        pc = RE::PlayerCharacter::GetSingleton();
		const float now = static_cast<float>(GameDays());
		// the offer: Imperial / Stormcloak envoy, while the chief's deal stands and no child is on the way
		if (g_night.stage == 0 && !g_night.offered && (g_pact.route == 1 || g_pact.route == 2) && g_pact.stage >= 30 && g_pact.stage < 45 && !g_pact.escaped) {
			if (g_night.offerAt <= 0.0f) {
				g_night.offerAt = now + 0.5f;
			} else if (now >= g_night.offerAt && !pc->IsInCombat()) {
				g_night.offered = 1;
				if (auto msg = RE::TESForm::LookupByID(Own(PoolData::kNightStartMsg))) {
					CallMethod(msg, "Message", "Show",
						[](const RE::BSScript::Variable& v) {
							if ((v.IsInt() ? v.GetSInt() : 1) == 0) {
								NightBorak();
								NightStage(10);
							}
						},
						0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
				}
			}
		}
		if (g_night.stage == 35 && now >= g_night.retryAt) {
			NightBorak();
			NightStage(10);
		}
		// a bottle: wait until she holds it, then hide it
		if (g_night.stage == 25 && NightFindVial()) {
			g_night.method = 2;
			g_night.t0 = now;
			NightStage(30);
			Later(1.0f, [] { NightChooseHide(); });
		}
		if (g_night.stage != 30) {
			return;
		}
		// out of the stronghold: done
		auto keep = GorekOrKeep();
		if (keep && pc->GetParentCell() && !pc->GetParentCell()->IsInteriorCell() && pc->GetPosition().GetDistance(keep->GetPosition()) > 4200.0f) {
			NightEscaped();
			return;
		}
		// the watch: an orc who sees her may stop her (scent grows for two hours; sneaking halves the reach)
		if (now - g_night.lastCheck < 6.0f / 86400.0f * 10.0f) {  // about every 6 real seconds
			return;
		}
		g_night.lastCheck = now;
		const float scent = std::clamp((now - g_night.t0) * 12.0f, 0.0f, 1.0f);
		float       reach = g_night.method == 1 ? 350.0f + 900.0f * scent : 550.0f;
		if (pc->IsSneaking()) {
			reach *= 0.5f;
		}
		static constexpr float kFind[] = { 0.0f, 0.35f, 0.25f, 0.3f, 0.0f, 0.0f };  // by hiding place
		const float find = g_night.method == 1 ? 0.25f + 0.5f * scent : kFind[std::min<int>(g_night.place, 5)];
		auto pl = RE::ProcessLists::GetSingleton();
		static std::mt19937 rng{ std::random_device{}() };
		for (auto& h : pl->highActorHandles) {
			auto ap = h.get();
			auto a = ap.get();
			if (!a || a->IsDead() || a->GetFormID() == g_pact.borak || !IsOrc(a) || a->IsPlayerTeammate()) {
				continue;
			}
			if (a->GetPosition().GetDistance(pc->GetPosition()) > reach) {
				continue;
			}
			bool los = false;
			if (!a->HasLineOfSight(pc, los) || !los) {
				continue;
			}
			if (std::uniform_real_distribution<float>(0, 1)(rng) < find) {
				NightCaught(a);
			} else {
				Notify(std::string(a->GetDisplayFullName()) + "がこちらをじろりと見た。……何も言わずに行かせてくれた");
			}
			return;
		}
	}

	// the camera sinks toward her lower belly, then the film takes over: as if looking inside
	// 0.18.2 (the decided camera_work_sample): behind -> round to the front and down to the belly (slow at the end) -> the belly
	// glows -> white -> the inside film over the whole screen -> white -> back to her face with a line under her breath
	void WombCinematicEnd(std::wstring a_kind, int a_tries)
	{
		if (Video::Playing() && a_tries < 120) {
			Later(0.25f, [a_kind, a_tries] { WombCinematicEnd(a_kind, a_tries + 1); });
			return;
		}
		Video::Veil(1.0f, 0.25f);
		Later(0.35f, [a_kind] {
			Video::Veil(0.0f, 0.7f);
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (pc && g_settings.camera) {
				Camera(pc, 2.6f, false, 0.0f, 1u << (30 - 30));  // her face
			}
			static const char* kOvu[] = { "……っ、また……", "……奥が、ふわっとした……", "……今、何か……出た……" };
			static const char* kCon[] = { "……っ……今の、なに……", "……あったかい……奥が……", "……宿った、かもしれない……" };
			static const char* kImp[] = { "……とくん、って……", "……根を、下ろしたみたい……" };
			static const char* kPul[] = { "……っ、疼く……", "……奥が、脈打ってる……" };
			const char* line = a_kind == L"inside_ovulation" ? kOvu[std::rand() % 3] : a_kind == L"inside_conception" ? kCon[std::rand() % 3] : a_kind == L"inside_implant" ? kImp[std::rand() % 2] : kPul[std::rand() % 2];
			Later(0.9f, [line] { Womb::Push(line, "", Womb::Col(255, 220, 235, 1.0f)); });
		});
	}

	void WombCinematic(std::wstring a_name, std::wstring a_fallback)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		// 0.18.29: a film of the father's own kind if there is one (inside_conception_redguard ...), else the usual one
		const std::wstring inside = a_name.starts_with(L"conception") ? (Video::Exists(L"inside_" + a_name) ? (L"inside_" + a_name) : std::wstring(L"inside_conception")) : (L"inside_" + a_fallback);
		Log("womb film: {} (inside film {}, camera {}, combat {})", std::filesystem::path(a_name).string(), Video::Exists(inside) ? "found" : "missing", g_settings.camera, pc && pc->IsInCombat());
		auto play = [a_name, a_fallback] {
			if (!Video::Play(a_name) && a_name != a_fallback) {
				Video::Play(a_fallback);
			}
		};
		if (!g_settings.camera || !pc || pc->IsInCombat() || !Video::Exists(inside)) {
			if (!g_settings.camera || !pc || pc->IsInCombat()) {
				play();
				return;
			}
			Camera(pc, 3.2f, false, 0.0f, 1u << (49 - 30));  // waist: settles on the lower belly
			Later(0.9f, [] { BellyPulse(0.06f); });
			Later(1.7f, play);
			return;
		}
		Camera(pc, 3.4f, true, 0.0f, 1u << (49 - 30));  // from behind, round to the front, down to the belly
		Later(2.2f, [] { BellyPulse(0.06f); });
		Later(2.5f, [] { Video::Veil(1.0f, 0.6f); });
		Later(3.15f, [inside] {
			if (Video::Play(inside, true)) {
				Video::Veil(0.0f, 0.5f);
				Later(0.5f, [inside] { WombCinematicEnd(inside, 0); });
			} else {
				Video::Veil(0.0f, 0.4f);
			}
		});
	}


	// ------------------------------------------------------------------ 0.13: the child inside her (a 3D model on the belly bone)
	struct FetusSlot
	{
		RE::NiPointer<RE::NiNode> node;
		RE::NiNode*               parent = nullptr;
		std::string               path;
	};
	FetusSlot g_fetus;
	std::atomic_bool g_fetusQuiet{ false };  // 0.18.58: set while a scene runs - no model is read then
	std::atomic<float> g_fetusGrow{ 1.0f };  // 0.18.53: how far along she is (0 at the second trimester's start, 1 at term)

	void FetusDetach()
	{
		if (g_fetus.node && g_fetus.node->parent) {
			RE::NiPointer<RE::NiAVObject> out;
			g_fetus.node->parent->DetachChild(g_fetus.node.get(), out);
		}
		g_fetus = FetusSlot{};
	}

	RE::NiNode* BellyNode(RE::PlayerCharacter* pc)
	{
		auto root = pc ? pc->Get3D(false) : nullptr;
		if (!root) {
			return nullptr;
		}
		for (const char* n : { "NPC Belly", "NPC Pelvis [Pelv]", "NPC Spine [Spn0]" }) {
			if (auto o = root->GetObjectByName(n); o && o->AsNode()) {
				return o->AsNode();
			}
		}
		return nullptr;
	}

	// which fetus model: the father's race, mixed with the mother's, plus a per-father stable pick
	bool IsRace(std::uint32_t id, std::initializer_list<std::uint32_t> ids) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }
	std::string FetusVariant(int look, std::uint32_t dadId, std::uint32_t dadRace, RE::PlayerCharacter* pc)
	{
		const std::uint32_t momRace = pc && pc->GetRace() ? pc->GetRace()->GetFormID() : 0;
		const std::uint32_t h = (dadId * 2654435761u) ^ 0x9E3779B9u;
		const bool dadRedguard = IsRace(dadRace, { 0x013748, 0x088846 });
		const bool dadNord = IsRace(dadRace, { 0x013746, 0x088794 });
		const bool momRedguard = IsRace(momRace, { 0x013748, 0x088846 });
		const bool momNord = IsRace(momRace, { 0x013746, 0x088794 });
		switch (look) {
		case Womb::kOrc:
			return (h >> 7) & 1 ? "orc2" : "orc";
		case Womb::kElf:
			return "elf";
		case Womb::kKhajiit:
			return "khajiit";
		case Womb::kArgonian:
			return "argonian";
		default:
			break;
		}
		if ((dadRedguard && momNord) || (dadNord && momRedguard)) {
			return "rgnord";  // Redguard x Nord: dark skin, golden curls
		}
		if (dadRedguard || momRedguard) {
			return "human2";  // Redguard half
		}
		return "human";
	}

	// main thread: which model should be in her now, attach / swap / remove it
	// ------------------------------------------------------------------ 0.18.53: the birth, as it is
	// The waters break first (a gush down her legs, strings of fluid, a spreading pool), then the child comes out onto
	// the floor between her legs, wet, still joined to her by the cord; the cord hangs and sways by our own rope
	// physics, both of its ends held. The afterbirth follows with blood, the cord is cut, and the scene clears.
	namespace Labor { void Tick(float dt); }
	namespace Birth
	{
		using P3 = RE::NiPoint3;
		struct Piece { RE::NiPointer<RE::NiAVObject> node; P3 pos, vel; float life = 0, size = 1, max = 3; int kind = 0; bool floor = false; };
		struct Pool { RE::NiPointer<RE::NiAVObject> node; P3 pos; float r = 1, target = 1; int kind = 0; float yaw = 0; };
		struct Rope { std::vector<P3> p, q; std::vector<RE::NiPointer<RE::NiAVObject>> seg; float rest = 2.2f; bool pinA = true, pinB = true; int kind = 0; float grow = 0; };
		struct State
		{
			int    phase = 0;  // 0 nothing, 1 waters broken, 2 born, 3 afterbirth out, 4 cut, 5 fading
			float  t = 0, total = 0;
			std::string kind = "human";
			RE::NiPointer<RE::NiNode>     box;   // our own node: its world is the identity, so a child's local is its world
			RE::NiPointer<RE::NiAVObject> baby, placenta;
			P3     babyPos, placentaPos, floorUp{ 0, 0, 1 };
			RE::NiMatrix3 babyRot;
			float  floorZ = 0, drip = 0, fade = 1;
			bool   takenUp = false;  // 0.18.65
			Rope   cord;
			std::vector<Rope> strands;
			std::vector<Piece> drops;
			std::vector<Pool> pools;
			bool   broke = false;  // the waters broke this pregnancy
		};
		State g;
		std::map<std::string, RE::NiPointer<RE::NiNode>> g_tpl;  // loaded models, cloned for each use
		std::mt19937 g_rng{ std::random_device{}() };
		float Rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_rng); }
		const char* kFiles[] = { "drop_amnio", "drop_mix", "drop_blood", "pool_amnio", "pool_mix", "pool_blood", "sseg_amnio", "sseg_mix", "sseg_blood", "cord_seg", "placenta" };
		// what the baby's navel is, in its own model (game units), per model kind
		P3 Navel(const std::string& k)
		{
			static const std::map<std::string, P3> m = { { "human", { -0.882f, 3.281f, 5.387f } }, { "human2", { -0.854f, 3.227f, 5.42f } }, { "nordhalf", { -1.179f, 2.472f, 5.796f } },
				{ "orc", { -0.313f, 3.075f, 4.339f } }, { "orc2", { -4.79f, -3.788f, 1.753f } }, { "elf", { -2.458f, 1.345f, -1.84f } }, { "rgnord", { 2.288f, 3.89f, 11.339f } },
				{ "argonian", { -0.784f, 3.922f, -3.181f } }, { "khajiit", { -0.784f, 3.922f, -3.181f } } };
			auto it = m.find(k);
			return it == m.end() ? P3{ 0, 3, 4 } : it->second;
		}
		// 0.18.62: models are read on the game's own (main) thread, never on a thread of ours (that is where the game froze).
		// In the last weeks one file is read at a quiet moment now and then; whatever is still missing at the birth is read
		// right then (a short hitch at that moment is better than a hang).
		std::set<std::string> g_failedTpl;
		bool ReadNow(const std::string& a_name)
		{
			if (auto it = g_tpl.find(a_name); it != g_tpl.end() && it->second) return true;
			if (g_failedTpl.count(a_name)) return false;
			const std::string path = "BFHeredity\\Birth\\" + a_name + ".nif";
			RE::NiPointer<RE::NiNode>        model;
			RE::BSModelDB::DBTraits::ArgsType args{};
			const bool ok = RE::BSModelDB::Demand(path.c_str(), model, args) == RE::BSResource::ErrorCode::kNone && model;
			if (ok) {
				g_tpl[a_name] = model;
			} else {
				g_failedTpl.insert(a_name);
				Log("birth: cannot load {}", path);
			}
			return ok;
		}
		void Load(const std::string& a_name)  // main thread only
		{
			ReadNow(a_name);
		}
		void Preload(const std::string& a_kind)  // one file per call, at a quiet moment
		{
			if (g_fetusQuiet.load() || !g_ready) return;
			if (auto ui = RE::UI::GetSingleton(); ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME))) return;
			if (auto pc = RE::PlayerCharacter::GetSingleton(); !pc || pc->IsInCombat()) return;
			static float s_next = 0.0f;
			const float  now = static_cast<float>(RealSeconds());
			if (now < s_next) return;
			s_next = now + 3.0f;
			std::vector<std::string> all(std::begin(kFiles), std::end(kFiles));
			all.push_back("newborn_" + a_kind);
			for (const auto& f : all) {
				if (auto it = g_tpl.find(f); (it == g_tpl.end() || !it->second) && !g_failedTpl.count(f)) {
					ReadNow(f);
					return;
				}
			}
		}
		RE::NiPointer<RE::NiAVObject> Make(const std::string& a_name)
		{
			if (!g.box) return nullptr;
			ReadNow(a_name);  // read now if the quiet moments did not reach it
			auto it = g_tpl.find(a_name);
			if (it == g_tpl.end() || !it->second) return nullptr;
			auto c = it->second->Clone();
			auto o = c ? netimmerse_cast<RE::NiAVObject*>(c) : nullptr;
			if (!o) return nullptr;
			RE::NiPointer<RE::NiAVObject> p(o);
			g.box->AttachChild(o, true);
			return p;
		}
		void Drop(RE::NiPointer<RE::NiAVObject>& a_o)
		{
			if (a_o && a_o->parent) a_o->parent->DetachChild2(a_o.get());
			a_o.reset();
		}
		RE::NiMatrix3 Look(const P3& a_z, const P3& a_up = { 0, 0, 1 })  // a rotation whose local +Z points along a_z
		{
			P3 z = a_z;
			const float l = z.Length();
			z = l > 1e-5f ? z / l : P3{ 0, 0, 1 };
			P3 x = a_up.Cross(z);
			if (x.Length() < 1e-3f) x = P3{ 1, 0, 0 }.Cross(z);
			x = x / x.Length();
			const P3      y = z.Cross(x);
			RE::NiMatrix3 m;
			m.entry[0][0] = x.x, m.entry[1][0] = x.y, m.entry[2][0] = x.z;
			m.entry[0][1] = y.x, m.entry[1][1] = y.y, m.entry[2][1] = y.z;
			m.entry[0][2] = z.x, m.entry[1][2] = z.y, m.entry[2][2] = z.z;
			return m;
		}
		void Place(RE::NiAVObject* a_o, const P3& a_pos, const RE::NiMatrix3& a_rot, float a_scale)
		{
			if (!a_o) return;
			a_o->local.translate = a_pos;
			a_o->local.rotate = a_rot;
			a_o->local.scale = a_scale;
		}
		// her birth canal: the 3BA vagina bone when there is one, else below the pelvis
		bool Canal(RE::Actor* a_pc, P3& a_pos, P3& a_out)
		{
			auto root = a_pc ? a_pc->Get3D(false) : nullptr;
			if (!root) return false;
			const auto& rw = root->world;
			const P3     fwd = rw.rotate * P3{ 0, 1, 0 };
			for (const char* n : { "VaginaB1", "Clitoral1", "NPC Pelvis [Pelv]" }) {
				if (auto o = root->GetObjectByName(n)) {
					a_pos = o->world.translate;
					if (std::string_view(n) == "NPC Pelvis [Pelv]") a_pos += rw.rotate * P3{ 0, 2.0f, -7.0f };
					else if (std::string_view(n) == "Clitoral1") a_pos += rw.rotate * P3{ 0, -1.5f, -2.0f };
					// the way out: down and forward along her pelvis
					a_out = (o->world.rotate * P3{ 0, 0, -1 }) * 0.7f + fwd * 0.5f;
					a_out = a_out / std::max(0.01f, a_out.Length());
					return true;
				}
			}
			return false;
		}
		void Spill(int a_kind, int a_n, float a_speed)  // a burst of drops from her
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			P3   at, out;
			if (!Canal(pc, at, out)) return;
			static const char* kDrop[] = { "drop_amnio", "drop_mix", "drop_blood" };
			for (int i = 0; i < a_n && g.drops.size() < 220; ++i) {
				Piece d;
				d.node = Make(kDrop[a_kind]);
				if (!d.node) return;
				d.kind = a_kind;
				d.pos = at + P3{ Rnd(-0.6f, 0.6f), Rnd(-0.6f, 0.6f), Rnd(-0.4f, 0.4f) };
				d.vel = out * (a_speed * Rnd(0.4f, 1.1f)) + P3{ Rnd(-12, 12), Rnd(-12, 12), Rnd(-8, 4) };
				d.size = Rnd(0.18f, a_kind == 2 ? 0.45f : 0.38f);
				d.max = Rnd(1.5f, 3.5f);
				g.drops.push_back(d);
			}
		}
		void Strand(int a_kind)  // a string of fluid that hangs from her, stretches and lets a bead go
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			P3   at, out;
			if (!Canal(pc, at, out) || g.strands.size() >= 6) return;
			static const char* kSeg[] = { "sseg_amnio", "sseg_mix", "sseg_blood" };
			Rope r;
			r.kind = a_kind;
			r.rest = 0.4f;
			r.pinB = false;
			for (int i = 0; i <= 6; ++i) r.p.push_back(at + P3{ 0, 0, -0.05f * i }), r.q.push_back(r.p.back());
			for (int i = 0; i < 6; ++i) {
				auto s = Make(kSeg[a_kind]);
				if (!s) return;
				r.seg.push_back(s);
			}
			g.strands.push_back(std::move(r));
		}
		Pool* PoolAt(int a_kind, const P3& a_at)
		{
			for (auto& p : g.pools)
				if (p.kind == a_kind && (P3{ p.pos.x - a_at.x, p.pos.y - a_at.y, 0 }).Length() < p.r + 6.0f) return &p;
			static const char* kPool[] = { "pool_amnio", "pool_mix", "pool_blood" };
			Pool p;
			p.node = Make(kPool[a_kind]);
			if (!p.node) return nullptr;
			p.kind = a_kind;
			p.pos = { a_at.x, a_at.y, g.floorZ + 0.08f + 0.03f * a_kind + 0.01f * g.pools.size() };
			p.r = 1.0f;
			p.target = 2.0f;
			p.yaw = Rnd(0, 6.283f);
			g.pools.push_back(p);
			return &g.pools.back();
		}
		void Ropes(Rope& r, float dt, const P3* a_a, const P3* a_b)
		{
			const std::size_t n = r.p.size();
			if (n < 2) return;
			const P3 grav{ 0, 0, -686.0f };
			for (std::size_t i = 0; i < n; ++i) {
				const P3 cur = r.p[i];
				r.p[i] = r.p[i] + (r.p[i] - r.q[i]) * 0.985f + grav * (dt * dt) * (r.kind == 9 ? 1.0f : 0.35f);
				r.q[i] = cur;
			}
			for (int it = 0; it < 14; ++it) {
				if (a_a) r.p[0] = *a_a;
				if (a_b && r.pinB) r.p[n - 1] = *a_b;
				for (std::size_t i = 0; i + 1 < n; ++i) {
					P3          d = r.p[i + 1] - r.p[i];
					const float l = d.Length();
					if (l < 1e-5f) continue;
					const float  k = (l - r.rest) / l;
					const bool   fa = i == 0 && a_a, fb = i + 1 == n - 1 && a_b && r.pinB;
					const float  wa = fa ? 0.0f : (fb ? 1.0f : 0.5f), wb = fb ? 0.0f : (fa ? 1.0f : 0.5f);
					r.p[i] += d * (k * wa);
					r.p[i + 1] -= d * (k * wb);
				}
				for (auto& p : r.p) if (p.z < g.floorZ + 0.55f) p.z = g.floorZ + 0.55f;  // it lies on the floor
			}
			if (a_a) r.p[0] = *a_a;
			if (a_b && r.pinB) r.p[n - 1] = *a_b;
			for (std::size_t i = 0; i < r.seg.size() && i + 1 < n; ++i) {
				const P3    d = r.p[i + 1] - r.p[i];
				const float l = d.Length();
				const float sc = r.kind == 9 ? std::clamp(l / 2.2f, 0.75f, 1.6f) : std::clamp(l, 0.05f, 3.0f);
				Place(r.seg[i].get(), r.p[i], Look(d), sc);
			}
		}
		// what stays: the cord and the afterbirth become things on the floor that can be picked up
		void Leave()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return;
			auto put = [&](std::uint32_t a_local, const P3& a_at) {
				auto obj = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(a_local));
				if (!obj) return;
				if (auto ref = pc->PlaceObjectAtMe(obj, false)) {
					ref->SetPosition(P3{ a_at.x, a_at.y, g.floorZ + 4.0f });
					CallMethod(ref.get(), "ObjectReference", "SetActorOwner", nullptr, static_cast<RE::TESForm*>(pc->GetActorBase()));  // 0.18.66: hers, wherever she gave birth
				}
			};
			if (!g.cord.p.empty()) {
				put(0xF2A, g.cord.p[g.cord.p.size() / 2]);
				for (auto& s : g.cord.seg) Drop(s);
				g.cord = Rope{};
			}
			for (auto& r : g.strands) if (r.kind == 9) for (auto& s : r.seg) Drop(s);
			std::erase_if(g.strands, [](const Rope& r) { return r.kind == 9; });
			if (g.placenta) {
				put(0xF2B, g.placentaPos);
				Drop(g.placenta);
			}
		}
		void Clear()
		{
			for (auto& d : g.drops) Drop(d.node);
			for (auto& p : g.pools) Drop(p.node);
			for (auto& r : g.strands) for (auto& s : r.seg) Drop(s);
			for (auto& s : g.cord.seg) Drop(s);
			Drop(g.baby);
			Drop(g.placenta);
			if (g.box && g.box->parent) g.box->parent->DetachChild2(g.box.get());
			const bool broke = g.broke;
			g = State{};
			g.broke = broke;
		}
		bool Box()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto root = pc ? pc->Get3D(false) : nullptr;
			auto rn = root ? root->AsNode() : nullptr;
			if (!rn) return false;
			if (!g.box) {
				g.box = RE::NiPointer<RE::NiNode>(RE::NiNode::Create(0));
				g.box->name = "BFHBirth";
			}
			if (g.box->parent != rn) {
				if (g.box->parent) g.box->parent->DetachChild2(g.box.get());
				rn->AttachChild(g.box.get(), true);
			}
			// make the box's world the identity, whatever her root is
			const auto& pw = rn->world;
			const auto  inv = pw.rotate.Transpose();
			const float s = pw.scale > 0 ? pw.scale : 1.0f;
			g.box->local.rotate = inv;
			g.box->local.scale = 1.0f / s;
			g.box->local.translate = (inv * (P3{ 0, 0, 0 } - pw.translate)) / s;
			return true;
		}
		void WaterBreak()
		{
			if (g.broke || g.phase) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !Box()) return;
			g.broke = true;
			g.phase = 1;
			g.t = 0;
			g.floorZ = pc->GetPosition().z;
			Womb::Push("破水", "温かいものが、脚のあいだから一気にあふれ出した", Womb::Col(200, 230, 255, 1.0f));
			Face(9, 70, 50);
			Voice(pc, Heat::kMild);
			Blush(25.0f);
			Log("birth: the waters broke");
		}
		void Born()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !Box()) return;
			if (g.phase == 0 || std::abs(pc->GetPosition().z - g.floorZ) > 25.0f) {
				if (g.phase != 0) Log("birth: her floor moved ({:.0f} -> {:.0f}), the child goes at her feet", g.floorZ, pc->GetPosition().z);
				g.floorZ = pc->GetPosition().z;  // 0.18.64: she may be somewhere else than where the waters broke
			}
			g.phase = 2;
			g.t = 0;
			P3 at, out;
			if (!Canal(pc, at, out)) at = pc->GetPosition() + P3{ 0, 0, 40 };
			const auto& rw = pc->Get3D(false)->world;
			P3          fwd = rw.rotate * P3{ 0, 1, 0 };
			fwd.z = 0;
			fwd = fwd / std::max(0.01f, fwd.Length());
			// on the floor just in front of her opening, lying on its back, the head away from her
			g.babyPos = P3{ at.x, at.y, g.floorZ } + fwd * 16.0f + P3{ 0, 0, 5.5f };
			const P3 up{ 0, 0, 1 };
			const P3 side = fwd.Cross(up);
			RE::NiMatrix3 m;  // model x -> side, y -> up (belly up), z -> -fwd (head points away)
			m.entry[0][0] = side.x, m.entry[1][0] = side.y, m.entry[2][0] = side.z;
			m.entry[0][1] = up.x, m.entry[1][1] = up.y, m.entry[2][1] = up.z;
			m.entry[0][2] = -fwd.x, m.entry[1][2] = -fwd.y, m.entry[2][2] = -fwd.z;
			g.babyRot = m;
			g.baby = Make("newborn_" + g.kind);
			if (!g.baby) g.baby = Make("newborn_human");
			Place(g.baby.get(), g.babyPos, g.babyRot, 1.0f);
			{
				const P3 hp = pc->GetPosition();
				Log("birth: newborn model {} ({}), at {:.0f},{:.0f},{:.0f}, her feet {:.0f},{:.0f},{:.0f} ({:.0f} away)", g.baby ? "made" : "NOT made", "newborn_" + g.kind,
					g.babyPos.x, g.babyPos.y, g.babyPos.z, hp.x, hp.y, hp.z, (g.babyPos - hp).Length());
			}
			// the cord: from inside her to the child's navel, about 50 cm
			const P3 nav = g.babyPos + g.babyRot * Navel(g.kind);
			g.cord = Rope{};
			g.cord.kind = 9;
			g.cord.rest = 2.2f;
			const int n = 16;
			for (int i = 0; i <= n; ++i) {
				const float t = static_cast<float>(i) / n;
				P3          p = at + (nav - at) * t;
				p.z -= std::sin(t * 3.1416f) * 6.0f;
				g.cord.p.push_back(p);
				g.cord.q.push_back(p);
			}
			for (int i = 0; i < n; ++i)
				if (auto s = Make("cord_seg")) g.cord.seg.push_back(s);
			Spill(1, 70, 90.0f);
			Spill(2, 18, 60.0f);
			Womb::Push("♥ 生まれた ♥", "濡れた小さな体が、へその緒でまだあなたとつながっている", Womb::Col(255, 200, 225, 1.0f));
			Face(13, 80, 30);
			Log("birth: the child ({}) is out, the cord {} pieces", g.kind, g.cord.seg.size());
			g.takenUp = false;
			Later(1.5f, [] { Tired::AfterBirth(); });  // 0.18.65: she does not just get up after that
		}
		void Afterbirth()
		{
			if (g.phase != 2) return;
			g.phase = 3;
			g.t = 0;
			auto pc = RE::PlayerCharacter::GetSingleton();
			P3   at, out;
			if (!Canal(pc, at, out)) return;
			g.placenta = Make("placenta");
			g.placentaPos = at;
			Spill(2, 45, 70.0f);
			Spill(1, 20, 50.0f);
			Womb::Push("後産", "胎盤が、ずるりと押し出された", Womb::Col(230, 120, 140, 1.0f));
		}
		bool Active() { return g.phase >= 1 && g.phase <= 4; }
		void Cut()
		{
			if (g.phase != 3 && g.phase != 2) return;
			g.phase = 4;
			g.t = 0;
			// the cord is cut a hand's width from the child: the piece on its side stays, the rest goes slack
			const std::size_t n = g.cord.p.size();
			if (n > 4) {
				Rope stub;
				stub.kind = 9;
				stub.rest = g.cord.rest;
				stub.pinB = true;
				for (std::size_t i = n - 3; i < n; ++i) stub.p.push_back(g.cord.p[i]), stub.q.push_back(g.cord.q[i]);
				for (std::size_t i = n - 3; i + 1 < n; ++i) stub.seg.push_back(g.cord.seg[i]);
				g.cord.seg.resize(n - 3);
				g.cord.p.resize(n - 2);
				g.cord.q.resize(n - 2);
				g.cord.pinB = false;
				g.strands.push_back(std::move(stub));  // kept as a rope pinned to the navel only
				g.strands.back().pinA = false;
			}
			Womb::Push("へその緒を切った", "小さな体が、はじめてひとりになった", Womb::Col(255, 220, 160, 1.0f));
			Spill(2, 8, 20.0f);
		}
		void Tick()
		{
			static float s_last = 0.0f;
			const float  now = RealSeconds();
			float        dt = s_last > 0.0f ? now - s_last : 0.05f;
			s_last = now;
			Labor::Tick(std::clamp(dt, 0.001f, 0.1f));
			if (!g.phase) return;
			if (auto ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) return;
			dt = std::clamp(dt, 0.001f, 0.05f);
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !Box()) { Clear(); return; }
			g.t += dt;
			g.total += dt;
			P3 at, out;
			const bool canal = Canal(pc, at, out);
			// the flow over time
			if (g.phase == 1) {
				if (g.t < 2.5f) Spill(0, 6, 140.0f), (static_cast<int>(g.t * 10) % 5 == 0 ? Strand(0) : void());
				else if ((g.drip -= dt) <= 0) g.drip = Rnd(0.3f, 1.2f), Spill(0, 1, 15.0f), (Rnd(0, 1) < 0.25f ? Strand(0) : void());
				if (g.t > 90.0f) g.phase = 5, g.t = 0;  // a long wait: the waters stop
			} else if (g.phase == 2) {
				if ((g.drip -= dt) <= 0) g.drip = Rnd(0.2f, 0.7f), Spill(Rnd(0, 1) < 0.6f ? 1 : 2, 1, 12.0f), (Rnd(0, 1) < 0.2f ? Strand(1) : void());
				if (g.t > 25.0f) Afterbirth();
			} else if (g.phase == 3) {
				// the afterbirth slides out and down onto the floor
				const float k = std::clamp(g.t / 2.5f, 0.0f, 1.0f);
				P3          dest = at + out * 10.0f;
				dest.z = g.floorZ + 1.3f;
				const P3 pos = (canal ? at : g.placentaPos) * (1 - k) + dest * k;
				g.placentaPos = pos;
				Place(g.placenta.get(), pos, Look(P3{ 0, 0, 1 }), 0.25f + 0.75f * k);
				if ((g.drip -= dt) <= 0) g.drip = Rnd(0.3f, 0.9f), Spill(2, 1, 10.0f);
				if (g.t > 14.0f) Cut();
			} else if (g.phase == 4) {
				if (g.t > 30.0f) g.phase = 5, g.t = 0, Leave();
			} else if (g.phase == 5) {
				g.fade = 1.0f - std::clamp((g.t - 60.0f) / 20.0f, 0.0f, 1.0f);  // the pools stay a minute, then dry
				if (g.fade <= 0.0f) { Clear(); return; }
			}
			// the cord
			if (!g.cord.p.empty()) {
				const P3  nav = g.babyPos + g.babyRot * Navel(g.kind);
				const P3* a = g.phase == 3 || g.phase == 4 ? &g.placentaPos : (canal ? &at : nullptr);
				Ropes(g.cord, dt, a, g.cord.pinB ? &nav : nullptr);
			}
			// strings of fluid: they stretch under their bead and let it go
			for (auto& r : g.strands) {
				if (r.kind == 9) {  // the cord's stub on the child
					const P3 nav = g.babyPos + g.babyRot * Navel(g.kind);
					std::reverse(r.p.begin(), r.p.end()), std::reverse(r.q.begin(), r.q.end());
					Ropes(r, dt, &nav, nullptr);
					std::reverse(r.p.begin(), r.p.end()), std::reverse(r.q.begin(), r.q.end());
					continue;
				}
				r.rest = std::min(2.2f, r.rest + dt * 0.9f);
				Ropes(r, dt, canal ? &at : nullptr, nullptr);
				r.grow += dt;
			}
			for (auto it = g.strands.begin(); it != g.strands.end();) {
				if (it->kind != 9 && (it->grow > Rnd(1.5f, 3.5f) || it->p.back().z <= g.floorZ + 0.6f)) {
					Piece d;  // the bead falls
					static const char* kDrop[] = { "drop_amnio", "drop_mix", "drop_blood" };
					d.node = Make(kDrop[it->kind]);
					d.pos = it->p.back();
					d.vel = (it->p.back() - it->q.back()) * 30.0f;
					d.size = 0.5f;
					d.kind = it->kind;
					if (d.node) g.drops.push_back(d);
					for (auto& s : it->seg) Drop(s);
					it = g.strands.erase(it);
				} else ++it;
			}
			// drops fall, splash and feed the pools
			for (auto it = g.drops.begin(); it != g.drops.end();) {
				auto& d = *it;
				d.vel.z -= 686.0f * dt;
				d.vel = d.vel * (1.0f - 0.6f * dt);
				d.pos += d.vel * dt;
				d.life += dt;
				if (d.pos.z <= g.floorZ + 0.15f || d.life > d.max) {
					if (auto p = PoolAt(d.kind, d.pos)) {
						p->target = std::min(d.kind == 0 ? 34.0f : d.kind == 1 ? 26.0f : 18.0f, p->target + d.size * (d.kind == 2 ? 0.5f : 0.7f));
						// the pool creeps toward where it is fed
						p->pos.x += (d.pos.x - p->pos.x) * 0.02f, p->pos.y += (d.pos.y - p->pos.y) * 0.02f;
					}
					Drop(d.node);
					it = g.drops.erase(it);
					continue;
				}
				Place(d.node.get(), d.pos, Look(P3{ 0, 0, 0 } - d.vel), d.size * std::clamp(1.0f + d.vel.Length() / 400.0f, 1.0f, 1.8f) * g.fade);
				++it;
			}
			for (auto& p : g.pools) {
				p.r += (p.target - p.r) * std::min(1.0f, dt * 0.8f);
				RE::NiMatrix3 m;
				m.entry[0][0] = std::cos(p.yaw), m.entry[0][1] = -std::sin(p.yaw), m.entry[1][0] = std::sin(p.yaw), m.entry[1][1] = std::cos(p.yaw), m.entry[2][2] = 1;
				Place(p.node.get(), p.pos, m, p.r * (g.phase == 5 ? g.fade : 1.0f));
			}
			if (g.phase == 4 && g.t > 6.0f && g.baby && !g.takenUp) {
				// 0.18.65: she takes the newborn up: under a short fade the model goes and Beeing Female's child (the same child,
				// with the parents' looks) is where it lay
				g.takenUp = true;
				const RE::NiPoint3 at = g.babyPos;
				KidReveal::TakeUp(at);
				Later(1.0f, [] {
					Drop(g.baby);
					for (auto it = g.strands.begin(); it != g.strands.end();) {
						if (it->kind == 9) {
							for (auto& sg : it->seg) Drop(sg);
							it = g.strands.erase(it);
						} else {
							++it;
						}
					}
				});
				Womb::Push("わが子を抱き上げた", "腕の中の重みが、確かにあたたかい", Womb::Col(255, 220, 160, 1.0f));
			}
			if (g.baby) {
				if (g.phase == 5 && g.t > 4.0f) Drop(g.baby);  // the child is taken up (Beeing Female's own child from here)
				else Place(g.baby.get(), g.babyPos, g.babyRot, 1.0f);
			}
			if (g.phase == 5) {
				for (auto& s : g.cord.seg) if (s) s->local.scale *= g.fade;
				if (g.placenta) g.placenta->local.scale *= g.fade;
			}
			RE::NiUpdateData ud;
			g.box->Update(ud);
		}
		// from the womb's state: the waters break in the last hours, the child comes when the state turns
		void OnWomb(int a_st, float a_daysIn, const std::string& a_kind)
		{
			if (a_st == 7) {
				g.kind = a_kind.empty() ? g.kind : a_kind;
				Preload(g.kind);
				if (!g.broke && a_daysIn > Womb::Length(7) - 0.08f) WaterBreak();  // about two hours before
			} else if (a_st < 5) {
				g.broke = false;
			}
		}
	}


	// ------------------------------------------------------------------ 0.18.53: labour, pushing with the waves
	// Before Beeing Female lets the child come, she labours: the pains come in waves; push (Space or a click) while a
	// wave is high and the child moves down; push between waves and she only tires. Beeing Female's birth is held back
	// (the DHLP suspend it honours) until the child crowns, then let go. Voices from Data\Sound\fx\BFHeredity\Labor.
	namespace Labor
	{
		std::atomic<bool>* g_win = nullptr;
		bool  g_on = false, g_done = false, g_started = false;
		float g_t = 0, g_prog = 0, g_stamina = 1, g_lastPush = -10, g_msgAt = -10, g_crowned = -1;
		int   g_good = 0, g_bad = 0;
		std::string g_msg;
		void Say(const char* a_kind)  // a random voice line of that kind
		{
			static std::mt19937 rng{ std::random_device{}() };
			static const std::map<std::string, int> kCount = { { "mild", 15 }, { "medium", 15 }, { "hot", 15 }, { "scream", 3 }, { "cry", 4 } };
			auto it = kCount.find(a_kind);
			if (it == kCount.end()) return;
			const int  n = 1 + static_cast<int>(rng() % it->second);
			const auto path = std::filesystem::current_path() / L"Data" / L"Sound" / L"fx" / L"BFHeredity" / L"Labor" / std::format(L"{}{}.wav", std::wstring(it->first.begin(), it->first.end()), n);
			Video::Wav(path.wstring());
		}
		float Wave() { const float c = std::fmod(g_t, 10.0f); return c < 6.0f ? std::sin(c / 6.0f * 3.1416f) : 0.0f; }  // a pain every 10 s, 6 s long
		void Start()
		{
			if (g_started) return;
			g_started = true;
			g_on = true;
			g_t = 0, g_prog = 0, g_stamina = 1, g_good = 0, g_bad = 0, g_crowned = -1;
			RunModEvent("dhlp-Suspend", {});  // Beeing Female waits for us before the child comes
			auto pc = RE::PlayerCharacter::GetSingleton();
			HoldPlayer(true);
			CallStatic("Debug", "SendAnimationEvent", nullptr, static_cast<RE::TESObjectREFR*>(pc), std::string("Birth_S1"));
			Womb::Push("陣痛", "波が来たら、力んで。波のあいだは息を整えて", Womb::Col(255, 160, 190, 1.0f));
			if (g_win) g_win->store(true);
			Log("labour: started");
		}
		void Finish(bool a_crowned)
		{
			if (!g_on) return;
			g_on = false;
			g_done = true;
			if (g_win) g_win->store(false);
			RunModEvent("dhlp-Resume", {});
			HoldPlayer(false);
			if (a_crowned) {
				Say("scream");
				Womb::Push("♥ 頭が出た ♥", g_bad > g_good ? "長い長い陣痛の末に……" : "最後のひと押しで、するりと", Womb::Col(255, 200, 225, 1.0f));
			}
			Log("labour: done ({} good pushes, {} wasted, {:.0f}s)", g_good, g_bad, g_t);
		}
		void Push()
		{
			if (!g_on || g_t - g_lastPush < 0.35f) return;
			g_lastPush = g_t;
			const float w = Wave();
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (w > 0.55f && g_stamina > 0.05f) {  // with the wave: the child moves down
				const float k = (0.05f + 0.07f * w) * (0.5f + 0.5f * g_stamina);
				g_prog = std::min(1.0f, g_prog + k);
				g_stamina = std::max(0.0f, g_stamina - 0.07f);
				++g_good;
				Say(g_prog > 0.7f ? "hot" : "medium");
				Face(9, 85, 90);
				CallStatic("Game", "ShakeCamera", nullptr, static_cast<RE::TESObjectREFR*>(nullptr), 0.12f + 0.15f * w, 0.4f);
				g_msg = g_prog > 0.85f ? "もう少し……！" : g_prog > 0.5f ? "降りてきてる……" : "んっ……！";
			} else {  // against nothing: only tired
				g_stamina = std::max(0.0f, g_stamina - 0.12f);
				++g_bad;
				Say("mild");
				g_msg = "まだ……波を待って";
			}
			g_msgAt = g_t;
			(void)pc;
		}
		void Tick(float dt)
		{
			if (!g_on) return;
			g_t += dt;
			g_stamina = std::min(1.0f, g_stamina + dt * (Wave() < 0.1f ? 0.09f : 0.02f));  // breath between the pains
			static float s_cry = 0;
			if ((s_cry -= dt) <= 0 && Wave() > 0.8f) s_cry = 10.0f, Say(g_stamina < 0.3f ? "cry" : "mild");
			if (g_prog >= 1.0f && g_crowned < 0) g_crowned = g_t;
			if (g_crowned >= 0 && g_t - g_crowned > 1.0f) Finish(true);
			if (g_t > 150.0f) Finish(true);  // she gets there in the end
		}
		void __stdcall Render()
		{
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0 || !g_on) return;
			const float s = vp.y / 1080.0f, w = 560 * s, h = 150 * s;
			const KKMenu::ImVec2 pos{ vp.x * 0.5f - w * 0.5f, vp.y * 0.74f };
			KKMenu::SetNextWindowPos(pos);
			KKMenu::SetNextWindowSize(KKMenu::ImVec2{ w, h });
			if (!KKMenu::BeginFlags("##BFH_Labor", 431)) { KKMenu::End(); return; }
			auto dl = KKMenu::WindowDrawList();
			auto V = [&](float x, float y) { return KKMenu::ImVec2{ pos.x + x * s, pos.y + y * s }; };
			KKMenu::AddRectFilled(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(28, 6, 18, 0.82f));
			KKMenu::AddRect(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(255, 140, 190, 0.9f), 2 * s);
			KKMenu::AddText(dl, 20 * s, V(16, 8), Womb::Col(255, 205, 225, 1), "陣痛　― 波が高いときに［Space］かクリックで力む ―");
			// the wave
			const float wv = Wave();
			for (int i = 0; i < 100; ++i) {
				const float t0 = g_t - 5.0f + i * 0.1f, c = std::fmod(std::max(0.0f, t0), 10.0f);
				const float hv = t0 < 0 ? 0 : (c < 6.0f ? std::sin(c / 6.0f * 3.1416f) : 0.0f);
				KKMenu::AddRectFilled(dl, V(16 + i * 5.2f, 92 - hv * 44), V(16 + i * 5.2f + 4.2f, 92), hv > 0.55f ? Womb::Col(255, 90, 150, 0.95f) : Womb::Col(200, 140, 170, 0.6f));
			}
			KKMenu::AddLine(dl, V(16 + 50 * 5.2f, 40), V(16 + 50 * 5.2f, 96), Womb::Col(255, 255, 255, 0.9f), 2 * s);
			KKMenu::AddLine(dl, V(16, 92 - 0.55f * 44), V(536, 92 - 0.55f * 44), Womb::Col(255, 220, 140, 0.35f), 1 * s);
			// the child coming down, and her breath
			KKMenu::AddRectFilled(dl, V(16, 104), V(536, 116), Womb::Col(70, 30, 50, 1));
			KKMenu::AddRectFilled(dl, V(16, 104), V(16 + 520 * g_prog, 116), Womb::Col(255, 150, 200, 1));
			KKMenu::AddText(dl, 15 * s, V(18, 118), Womb::Col(255, 220, 235, 1), std::format("赤ちゃん {}%", static_cast<int>(g_prog * 100)).c_str());
			KKMenu::AddRectFilled(dl, V(330, 122), V(536, 132), Womb::Col(40, 40, 60, 1));
			KKMenu::AddRectFilled(dl, V(330, 122), V(330 + 206 * g_stamina, 132), g_stamina > 0.3f ? Womb::Col(150, 200, 255, 1) : Womb::Col(255, 120, 120, 1));
			KKMenu::AddText(dl, 14 * s, V(270, 119), Womb::Col(200, 220, 255, 1), "息");
			if (g_t - g_msgAt < 1.6f) KKMenu::AddText(dl, 22 * s, V(380, 40), Womb::Col(255, 240, 200, 1), g_msg.c_str());
			else if (wv < 0.1f) KKMenu::AddText(dl, 18 * s, V(370, 44), Womb::Col(200, 220, 255, 0.9f), "ひっ、ひっ、ふー……");
			const bool push = KKMenu::KeyPressed(524) || KKMenu::MouseClicked();
			KKMenu::End();
			if (push) SKSE::GetTaskInterface()->AddTask([] { Push(); });
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
		// from the womb: the labour starts in her last half hour; a new pregnancy resets it
		void OnWomb(int a_st, float a_daysIn)
		{
			if (a_st == 7 && !g_started && a_daysIn > Womb::Length(7) - 0.02f) SKSE::GetTaskInterface()->AddTask([] { Start(); });
			if (a_st < 5) g_started = false, g_done = false;
			if (a_st == 8 && g_on) SKSE::GetTaskInterface()->AddTask([] { Finish(false); });
		}
	}

	void UpdateFetus()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		int  st, look;
		float daysIn;
		std::uint32_t dadId, dadRace;
		{
			std::scoped_lock l(Womb::g_lock);
			st = Womb::g_data.state;
			look = Womb::g_data.fatherLook;
			daysIn = Womb::g_data.daysIn;
			dadId = Womb::g_data.fatherId;
			dadRace = Womb::g_data.fatherRace;
		}
		std::string want;
		// 0.18.65: Beeing Female forgets the father as the child comes out; the child keeps the kind it had in her
		static std::string s_kind;
		if (st < 4) s_kind.clear();
		std::string kindNow;
		if (st >= 5 && st <= 7) {
			if (dadId || s_kind.empty()) {
				kindNow = FetusVariant(look, dadId, dadRace, pc);
				if (dadId) s_kind = kindNow;
			} else {
				kindNow = s_kind;
			}
		}
		Birth::OnWomb(st, daysIn, kindNow);
		Labor::OnWomb(st, daysIn);
		if (g_settings.fetusModel && st >= 5 && st <= 7) {
			const int step = st == 5 ? (daysIn < Womb::Length(5) * 0.5f ? 1 : 2) : 3;
			{
				const float len = std::max(0.1f, Womb::Length(st));
				g_fetusGrow = std::clamp(((st - 5) + std::clamp(daysIn / len, 0.0f, 1.0f)) / 3.0f, 0.0f, 1.0f);
			}
			const std::string kind = kindNow.empty() ? FetusVariant(look, dadId, dadRace, pc) : kindNow;
			// 0.18.58: the three step files of a kind are the same model (its size comes from the belly), so one file per
			// kind is read, once: growing never reads a new model (reading one was where the game crashed)
			(void)step;
			want = std::string("BFHeredity\\Fetus\\fetus_") + kind + "_3.nif";
		}
		auto belly = BellyNode(pc);
		if (want.empty() || !belly) {
			if (g_fetus.node) {
				FetusDetach();
			}
			return;
		}
		if (want == g_fetus.path && g_fetus.node && g_fetus.node->parent == belly) {
			return;
		}
		// 0.18.61: the model is read on the game's own (main) thread, never on a thread of ours: reading it on a worker
		// thread is where the game froze (12-12) and crashed (12-08). It is read once per kind, at a quiet moment only.
		static std::string s_failed;
		if (want == s_failed) {
			return;
		}
		static std::unordered_map<std::string, RE::NiPointer<RE::NiNode>> s_cache;  // read once per kind, kept
		if (auto it = s_cache.find(want); it != s_cache.end() && it->second) {
			FetusDetach();
			if (it->second->parent) {
				RE::NiPointer<RE::NiAVObject> out;
				it->second->parent->DetachChild(it->second.get(), out);
			}
			belly->AttachChild(it->second.get(), true);
			g_fetus.path = want;
			g_fetus.node = it->second;
			g_fetus.parent = belly;
			return;
		}
		// never read a model in the middle of a scene, in a menu or while the game is loading: wait for a quiet moment
		if (g_fetusQuiet.load() || !g_ready) return;
		if (auto ui = RE::UI::GetSingleton(); ui && (ui->GameIsPaused() || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME))) return;
		if (pc->IsInCombat()) return;
		static double s_lastTry = -1.0;  // one read at a time, and not again right away
		const double now = GameDays();
		if (s_lastTry >= 0.0 && now - s_lastTry < 0.0007 && now >= s_lastTry) return;  // ~1 game minute
		s_lastTry = now;
		FetusDetach();
		g_fetus.path = want;
		Log("fetus: loading {}", want);
		SKSE::GetTaskInterface()->AddTask([want] {
			if (g_fetusQuiet.load()) return;  // a scene began meanwhile: read it later
			if (auto ui = RE::UI::GetSingleton(); ui && ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)) return;
			RE::NiPointer<RE::NiNode>        model;
			RE::BSModelDB::DBTraits::ArgsType args{};
			const bool ok = RE::BSModelDB::Demand(want.c_str(), model, args) == RE::BSResource::ErrorCode::kNone && model;
			if (!ok) {
				s_failed = want;  // not retried every second
				Log("fetus: cannot load {}", want);
				return;
			}
			s_cache[want] = model;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto belly = pc ? BellyNode(pc) : nullptr;
			if (!belly || g_fetus.path != want || g_fetus.node) {
				Log("fetus: {} read (kept for later)", want);
				return;
			}
			belly->AttachChild(model.get(), true);
			g_fetus.node = model;
			g_fetus.parent = belly;
			Log("fetus: {} on {}", want, belly->name.c_str());
		});
	}


	// 0.18.53: keep the child inside her. Her skinned body around the belly is read (bind pose x the bones' current
	// pose, the way the GPU draws it), the widest sphere that fits inside it near the belly is found, and the child is
	// moved to its centre and made no bigger than it (with a margin), so it never shows through her skin.
	namespace FetusFit
	{
		struct Fit { RE::NiPoint3 c; RE::NiPoint3 cl; float r = 0.0f; double at = -100.0; bool ok = false; };  // 0.18.63: cl = the room's middle in the belly bone's own space
		Fit g_fit;
		float Half(std::uint16_t h)
		{
			const std::uint32_t sgn = (h & 0x8000u) << 16, e = (h >> 10) & 0x1F, m = h & 0x3FF;
			std::uint32_t f;
			if (e == 0) f = m ? 0 : sgn;  // tiny numbers do not matter here
			else if (e == 31) f = sgn | 0x7F800000u | (m << 13);
			else f = sgn | ((e + 112) << 23) | (m << 13);
			if (e == 0) return 0.0f;
			float o;
			std::memcpy(&o, &f, 4);
			return o;
		}
		void Collect(RE::Actor* a_actor, const RE::NiPoint3& a_near, float a_rad, std::vector<RE::NiPoint3>& a_out)
		{
			auto root = a_actor ? a_actor->Get3D(false) : nullptr;
			if (!root) return;
			const float r2 = a_rad * a_rad;
			RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* a_geo) -> RE::BSVisit::BSVisitControl {
				auto& rd = a_geo->GetGeometryRuntimeData();
				auto  si = rd.skinInstance.get();
				if (!si || !si->skinData || !si->skinPartition || !si->bones || a_geo->GetAppCulled()) return RE::BSVisit::BSVisitControl::kContinue;
				auto sp = si->skinPartition.get();
				if (sp->vertexCount < 2000 || sp->numPartitions == 0) return RE::BSVisit::BSVisitControl::kContinue;
				auto& part = sp->partitions[0];
				if (!part.buffData || !part.buffData->rawVertexData) return RE::BSVisit::BSVisitControl::kContinue;
				const std::uint32_t nb = si->skinData->GetBoneCount();
				bool belly = false;
				for (std::uint32_t i = 0; i < nb && !belly; ++i) belly = si->bones[i] && si->bones[i]->name == "NPC Belly";
				if (!belly) return RE::BSVisit::BSVisitControl::kContinue;  // only the body that carries the belly
				auto desc = part.vertexDesc;
				if (!desc.HasFlag(RE::BSGraphics::Vertex::VF_SKINNED)) return RE::BSVisit::BSVisitControl::kContinue;
				std::uint64_t rawDesc = 0;
				std::memcpy(&rawDesc, &desc, sizeof(rawDesc));
				const std::uint32_t stride = static_cast<std::uint32_t>(rawDesc & 0xF) * 4;
				const bool          full = desc.HasFlag(RE::BSGraphics::Vertex::VF_FULLPREC);
				const std::uint32_t skinOff = desc.GetAttributeOffset(RE::BSGraphics::Vertex::VA_SKINNING);
				if (stride < 16 || nb > 256) return RE::BSVisit::BSVisitControl::kContinue;
				std::vector<RE::NiTransform> T(nb);
				for (std::uint32_t i = 0; i < nb; ++i) T[i] = si->bones[i] ? si->bones[i]->world * si->skinData->GetBoneDataSkinToBone(i) : RE::NiTransform{};
				const std::uint8_t* raw = part.buffData->rawVertexData;
				for (std::uint32_t v = 0; v < sp->vertexCount; ++v) {
					const std::uint8_t* p = raw + static_cast<std::size_t>(v) * stride;
					RE::NiPoint3 b;
					if (full) std::memcpy(&b, p, 12);
					else {
						std::uint16_t h[3];
						std::memcpy(h, p, 6);
						b = { Half(h[0]), Half(h[1]), Half(h[2]) };
					}
					std::uint16_t w[4];
					std::memcpy(w, p + skinOff, 8);
					const std::uint8_t* idx = p + skinOff + 8;
					RE::NiPoint3 o{ 0, 0, 0 };
					float        ws = 0.0f;
					for (int k = 0; k < 4; ++k) {
						const float wk = Half(w[k]);
						if (wk <= 0.0f || idx[k] >= nb) continue;
						o += (T[idx[k]] * b) * wk;
						ws += wk;
					}
					if (ws < 0.5f) continue;
					o = o / ws;
					const RE::NiPoint3 d = o - a_near;
					if (d.x * d.x + d.y * d.y + d.z * d.z < r2) a_out.push_back(o);
				}
				return RE::BSVisit::BSVisitControl::kContinue;
			});
		}
		// the widest sphere inside the points around a_c0, its centre kept within a_drift of a_c0
		bool Inscribe(const std::vector<RE::NiPoint3>& a_pts, const RE::NiPoint3& a_c0, float a_drift, RE::NiPoint3& a_c, float& a_r)
		{
			if (a_pts.size() < 200) return false;
			auto nearest = [&](const RE::NiPoint3& c, RE::NiPoint3& q) {
				float best = 1e30f;
				for (auto& p : a_pts) {
					const float d = (p - c).SqrLength();
					if (d < best) best = d, q = p;
				}
				return std::sqrt(best);
			};
			RE::NiPoint3 c = a_c0, q;
			float        d = nearest(c, q), step = d * 0.5f + 1.0f;
			RE::NiPoint3 bestC = c;
			float        bestD = d;
			for (int it = 0; it < 40 && step > 0.05f; ++it) {
				RE::NiPoint3 dir = c - q;
				const float  len = dir.Length();
				if (len < 1e-4f) break;
				dir = dir / len;
				RE::NiPoint3 n = c + dir * step;
				const RE::NiPoint3 off = n - a_c0;
				if (off.Length() > a_drift) n = a_c0 + off * (a_drift / off.Length());
				RE::NiPoint3 nq;
				const float  nd = nearest(n, nq);
				if (nd > bestD) {
					bestD = nd, bestC = n, c = n, q = nq, d = nd;
				} else {
					step *= 0.5f;
				}
			}
			a_c = bestC;
			a_r = bestD;
			return true;
		}
	}

	// often: keep it upright in her own frame, at the offset from the belly bone
	void FetusPose()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto n = g_fetus.node.get();
		auto root = pc ? pc->Get3D(false) : nullptr;
		if (!n || !n->parent || !root) {
			return;
		}
		const auto& pw = n->parent->world;
		const auto& rw = root->world;
		const RE::NiPoint3 off{ g_settings.fetusX, g_settings.fetusY, g_settings.fetusZ };
		const RE::NiPoint3 worldOff = rw.rotate * off;
		const auto         inv = pw.rotate.Transpose();
		const float        ps = pw.scale > 0.0f ? pw.scale : 1.0f;
		// 0.18.53: the child lies inside the belly she carries: everything grows with the belly bone's own scale
		// (the belly BF swells), so a bigger belly holds a bigger child at the same place within it
		// 0.18.63: BF can swell the belly by the bone (node scale) or by the PregnancyBelly body morph: follow whichever is bigger
		static std::atomic<float> s_morph{ 0.0f };
		static double             s_morphAt = -10.0;
		if (const double now = RealSeconds(); now - s_morphAt > 2.0) {
			s_morphAt = now;
			CallStatic("NiOverride", "GetBodyMorph", [](const RE::BSScript::Variable& v) { if (v.IsFloat()) s_morph = v.GetFloat(); },
				static_cast<RE::TESObjectREFR*>(pc), std::string("PregnancyBelly"), std::string("BeeingFemale"));
		}
		const float bl = std::clamp(std::max(n->parent->local.scale, 1.0f + std::max(0.0f, s_morph.load())), 0.2f, 6.0f);
		n->local.translate = (inv * worldOff) * (bl / ps);
		const float   px = g_settings.fetusPitch * 0.0174533f, yz = g_settings.fetusYaw * 0.0174533f;
		RE::NiMatrix3 rx, rz;
		rx.entry[0][0] = 1.0f; rx.entry[0][1] = 0.0f; rx.entry[0][2] = 0.0f;
		rx.entry[1][0] = 0.0f; rx.entry[1][1] = std::cos(px); rx.entry[1][2] = -std::sin(px);
		rx.entry[2][0] = 0.0f; rx.entry[2][1] = std::sin(px); rx.entry[2][2] = std::cos(px);
		rz.entry[0][0] = std::cos(yz); rz.entry[0][1] = -std::sin(yz); rz.entry[0][2] = 0.0f;
		rz.entry[1][0] = std::sin(yz); rz.entry[1][1] = std::cos(yz); rz.entry[1][2] = 0.0f;
		rz.entry[2][0] = 0.0f; rz.entry[2][1] = 0.0f; rz.entry[2][2] = 1.0f;
		const RE::NiMatrix3 turn = rz * rx;
		n->local.rotate = inv * rw.rotate * turn;
		n->local.scale = std::clamp(g_settings.fetusScale, 0.05f, 5.0f) * (bl / ps);  // the nif of each step is already its size (0.45 / 0.7 / 1.0)
		RE::NiUpdateData ud;
		n->Update(ud);
		// 0.18.53: never out of her: fit it inside the body around the belly (measured again every second)
		{
			auto&        f = FetusFit::g_fit;
			const double now = RealSeconds();
			if (now - f.at > 1.0) {
				f.at = now;
				std::vector<RE::NiPoint3> pts;
				pts.reserve(8000);
				const RE::NiPoint3 c0 = n->worldBound.center;
				const float        R = std::max(12.0f, n->worldBound.radius * 3.0f);
				FetusFit::Collect(pc, c0, R, pts);
				RE::NiPoint3 c;
				float        r = 0.0f;
				f.ok = FetusFit::Inscribe(pts, c0, std::max(3.0f, n->worldBound.radius), c, r);
				if (f.ok) f.c = c, f.r = r, f.cl = (inv * (c - pw.translate)) / ps;  // 0.18.63: kept relative to her, so it moves with her
			}
			if (f.ok && f.r > 0.5f) {
				const float room = f.r * 0.9f;  // a margin of flesh between the child and her skin
				const float have = n->worldBound.radius * 0.82f;  // the curled child fills its bounding sphere only partly
				if (have > room && have > 0.01f) n->local.scale *= room / have;
				n->Update(ud);
				const RE::NiPoint3 roomAt = pw.translate + (pw.rotate * (f.cl * ps));  // 0.18.63: where the room is now, as she moves
				const RE::NiPoint3 shift = roomAt - n->worldBound.center;  // and its middle where the room is
				n->local.translate += (inv * shift) / ps;
				n->Update(ud);
			}
		}
		// 0.18.62: in labour the child goes down with every good push: head first, toward her opening. When it crowns it is
		// hidden here, and the newborn outside takes its place.
		if (Labor::g_on) {
			const bool crowned = Labor::g_crowned >= 0.0f;
			n->SetAppCulled(crowned);
			if (!crowned) {
				RE::NiPoint3 at, out;
				if (Birth::Canal(pc, at, out)) {
					const float k = std::clamp(Labor::g_prog, 0.0f, 1.0f);
					const float e = k * k * (3.0f - 2.0f * k);  // smooth
					const RE::NiPoint3 from = n->worldBound.center;
					const RE::NiPoint3 to = at + (rw.rotate * RE::NiPoint3{ 0, 1.5f, 4.0f });  // just inside her
					n->local.translate += (inv * ((to - from) * (e * 0.85f))) / ps;
					// turn head down little by little (up to about half a turn about her side axis)
					const float a = e * 2.4f;
					RE::NiMatrix3 tilt;
					tilt.entry[0][0] = 1.0f; tilt.entry[0][1] = 0.0f; tilt.entry[0][2] = 0.0f;
					tilt.entry[1][0] = 0.0f; tilt.entry[1][1] = std::cos(a); tilt.entry[1][2] = -std::sin(a);
					tilt.entry[2][0] = 0.0f; tilt.entry[2][1] = std::sin(a); tilt.entry[2][2] = std::cos(a);
					n->local.rotate = inv * rw.rotate * tilt * turn;
					n->local.scale *= 1.0f - 0.25f * e;  // squeezed as it goes down
					n->Update(ud);
				}
			}
		} else if (n->GetAppCulled()) {
			n->SetAppCulled(false);
		}
	}

	void CheckOvulation()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		if (!pc) {
			return;
		}
		CallStatic(
			"StorageUtil", "GetIntValue",
			[](const RE::BSScript::Variable& a_v) {
				const int st = a_v.IsInt() ? a_v.GetSInt() : -1;
				if (st < 0) {
					return;
				}
				const int last = g_lastCycle.exchange(st);
				ApplySoftAbs(st);  // cheap when nothing changed
				WombState(last, st);
				if (last >= 0 && last <= 3 && st >= 4 && st <= 7) {
					Log("cycle: conceived");
					LoadSettings(false);
					if (g_settings.conceptionVideo) {
						// an orc father gets his own film (green, fierce); others the usual one
						CallStatic(
							"StorageUtil", "FormListGet",
							[](const RE::BSScript::Variable& v) {
								auto dad = AsForm(v) ? AsForm(v)->As<RE::Actor>() : nullptr;
								const auto rid = dad && dad->GetRace() ? dad->GetRace()->GetFormID() : 0;
								const bool redguard = rid == 0x00013748 || rid == 0x00088846;  // RedguardRace, RedguardRaceVampire
								WombCinematic(IsOrc(dad) ? L"conception_orc" : redguard ? L"conception_redguard" : L"conception", L"conception");
							},
							static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("FW.ChildFather"), static_cast<std::int32_t>(0));
					}
				}
				if (last != -1 && last != 1 && st == 1) {
					Log("cycle: ovulation started");
					LoadSettings(false);
					if (g_settings.ovulationVideo) {
						WombCinematic(L"ovulation", L"ovulation");
					}
				}
			},
			static_cast<RE::TESForm*>(pc), std::string("FW.CurrentState"), static_cast<std::int32_t>(-1));
	}

	void CheckHeldCondoms()
	{
		if (g_heldCondoms.empty()) {
			return;
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto misc = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kUsedCondom));
		const HeldCondom h = g_heldCondoms.front();
		const bool dried = GameDays() - h.day > g_settings.condomFreshDays;
		if (!dried && NeedVialMissing()) {
			return;
		}
		g_heldCondoms.erase(g_heldCondoms.begin());
		if (misc) {
			pc->RemoveItem(misc, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
		}
		if (dried) {
			Notify("……しまっておいた避妊具の中身は、もう乾いてしまっていた");
			return;
		}
		Notify("しまっておいた避妊具の中身を、空の小瓶に移した");
		g_virOverride = std::clamp(h.amount, 0.05f, 1.0f);
		g_dnaToPlayer = true;
		GiveDnaBF(h.owner);
	}

	// ------------------------------------------------------------------ 0.17: her own hair down there grows back slowly (Cubic Hairs Renewal)
	namespace Hair
	{
		// [colour][shape]  shapes: 0 NeatTrim 1 Normal 2 Bushy 3 VeryBushy 4 Heart 5 Stripe 6 LandingStripe 7 Triangle 8 SmallStripe
		constexpr std::uint32_t kCubic[8][9] = {
			{ 0x80A, 0x809, 0xD62, 0x807, 0x80C, 0x80D, 0x80B, 0x84C, 0x808 },  // black
			{ 0x83C, 0x83B, 0x835, 0x838, 0x836, 0x839, 0x837, 0x848, 0x83A },  // dark brown
			{ 0x828, 0x827, 0x82B, 0x82C, 0x82A, 0x845, 0x829, 0x849, 0x826 },  // brown
			{ 0x83D, 0x83E, 0x844, 0x841, 0x843, 0x840, 0x842, 0x847, 0x83F },  // light brown
			{ 0x812, 0x813, 0x80F, 0x80E, 0x810, 0x815, 0x811, 0x84B, 0x814 },  // blonde
			{ 0x822, 0x821, 0x825, 0x81E, 0x824, 0x81F, 0x823, 0x846, 0x820 },  // platinum
			{ 0x81A, 0x819, 0x81D, 0x816, 0x81C, 0x817, 0x81B, 0x84A, 0x818 },  // ginger
			{ 0x830, 0x831, 0x82D, 0x834, 0x82E, 0x833, 0x82F, 0x84D, 0x832 },  // custom
		};
		constexpr const char* kPlugin = "CubicHairRenewal.esp";
		static const char*    kStage[] = { "つるつる", "チクチク（生えかけ前）", "生えかけ", "整っている", "濃い", "茂り放題" };
		static const char*    kShape[] = { "", "", "", "", "ハート", "細いライン", "ランディングストリップ", "逆三角", "" };

		struct State
		{
			double       cutDay = -1.0;    // growth counts from here (scaled by the speed setting)
			double       styleDay = -1.0;  // a shape cut with the razor holds for a while
			std::int32_t style = -1;       // 4..7 while a shape holds
			std::int32_t lastStage = -1;
			double       itchNext = 0.0;
			std::int32_t given = 0;  // 茂みの所望: bit per requester
		};
		State g;

		float Speed() { return std::clamp(g_settings.hairSpeed, 0.1f, 5.0f); }
		float Grown()
		{
			if (g.cutDay < 0.0) {
				g.cutDay = GameDays() - 20.0 / Speed();  // start "整っている"
			}
			return static_cast<float>((GameDays() - g.cutDay) * Speed());
		}
		int StageOf(float a_g) { return a_g < 2 ? 0 : a_g < 6 ? 1 : a_g < 14 ? 2 : a_g < 30 ? 3 : a_g < 45 ? 4 : 5; }
		int Stage() { return StageOf(Grown()); }
		bool Styled() { return g.style >= 4 && g.styleDay >= 0.0 && (GameDays() - g.styleDay) * Speed() < 14.0; }

		int Colour(RE::Actor* a)
		{
			auto base = a ? a->GetActorBase() : nullptr;
			auto hc = base && base->headRelatedData ? base->headRelatedData->hairColor : nullptr;
			if (!hc) {
				return 2;
			}
			const float r = hc->color.red, gr = hc->color.green, b = hc->color.blue;
			const float lum = 0.3f * r + 0.59f * gr + 0.11f * b;
			if (r > gr * 1.3f && r > b * 1.5f && lum > 55.0f) {
				return 6;
			}
			return lum < 35 ? 0 : lum < 70 ? 1 : lum < 110 ? 2 : lum < 150 ? 3 : lum < 205 ? 4 : 5;
		}

		RE::TESObjectARMO* Want(RE::Actor* a)
		{
			int shape = -1;
			if (Styled()) {
				shape = g.style;
			} else {
				switch (Stage()) {
				case 2: shape = 0; break;
				case 3: shape = 1; break;
				case 4: shape = 2; break;
				case 5: shape = 3; break;
				default: break;
				}
			}
			if (shape < 0) {
				return nullptr;
			}
			return RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectARMO>(kCubic[Colour(a)][shape], kPlugin);
		}

		bool IsCubic(RE::TESForm* f)
		{
			if (!f) {
				return false;
			}
			auto file = f->GetFile(0);
			return file && _stricmp(file->GetFilename().data(), kPlugin) == 0;
		}

		void Apply()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !RE::TESDataHandler::GetSingleton()->LookupModByName(kPlugin)) {
				return;
			}
			auto want = pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody) ? nullptr : Want(pc);  // hidden under clothes, like skin
			auto worn = pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kDecapitate);
			if (worn == want) {
				return;
			}
			auto em = RE::ActorEquipManager::GetSingleton();
			if (worn && IsCubic(worn)) {
				em->UnequipObject(pc, worn, nullptr, 1, nullptr, true, false, false, true);
				pc->RemoveItem(worn, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			}
			if (want) {
				if (CountOf(pc, want) <= 0) {
					pc->AddObjectToContainer(want, nullptr, 1, nullptr);
				}
				em->EquipObject(pc, want, nullptr, 1, nullptr, true, false, false, true);
			}
		}

		void Tick()
		{
			if (!g_settings.hairGrowth) {
				return;
			}
			const int st = Stage();
			if (g.lastStage >= 0 && st != g.lastStage && !Styled()) {
				static const char* kGrow[] = { "", "……肌がむずむずしてきた。剃ったところが、少しずつ伸び始めている", "指でなぞると、柔らかい毛が生え始めているのがわかる",
					"下の毛が、すっかり生え揃った", "茂みが濃くなってきた。下着の中が、少し蒸れる", "茂り放題になっている。……自分の匂いが、前より濃い気がする" };
				if (st > g.lastStage && st < 6) {
					Notify(kGrow[st]);
				}
			}
			g.lastStage = st;
			// stubble itches: now and then, a small flush while she moves about
			if (st == 1 && GameDays() >= g.itchNext) {
				g.itchNext = GameDays() + (2.0 + std::rand() % 4) / 24.0;
				auto pc = RE::PlayerCharacter::GetSingleton();
				static RE::NiPoint3 s_last{};
				const auto here = pc ? pc->GetPosition() : RE::NiPoint3{};
				const bool moved = pc && here.GetDistance(s_last) > 30.0f;
				s_last = here;
				if (moved) {
					Blush(4.0f);
					static const char* kItch[] = { "歩くたびに、生えかけの毛先が下着に擦れて……くすぐったい", "チクチクする。……つい、太腿をすり合わせてしまう", "布越しにこすれる感触が、妙に気になる" };
					Notify(kItch[std::rand() % 3]);
				}
			}
			Apply();
		}

		// the razor: shave it all, cut a shape, or just tidy
		void UseRazor()
		{
			auto msg = RE::TESForm::LookupByID(Own(PoolData::kRazorMsg));
			if (auto razor = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kRazor))) {  // the razor is kept
				RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(razor, nullptr, 1, nullptr);
			}
			if (!msg) {
				return;
			}
			CallMethod(msg, "Message", "Show",
				[](const RE::BSScript::Variable& v) {
					const int pick = v.IsInt() ? v.GetSInt() : 6;
					SKSE::GetTaskInterface()->AddTask([pick] {
						const float now = GameDays();
						const float grown = Grown();
						switch (pick) {
						case 0:
							g.cutDay = now;
							g.style = -1;
							Blush(15.0f);
							Notify(grown >= 30 ? "濃い茂みに刃を当てる。……少しずつ肌が見えてきて、最後はつるつるになった" : "刃を滑らせて、すっかり剃り落とした。空気が触れて、すうすうする");
							break;
						case 1:
						case 2:
						case 3:
						case 4:
							if (grown < 6.0f) {
								Notify("まだ短すぎて、形にならない。……もう少し伸びるのを待とう");
								return;
							}
							g.style = 3 + pick;  // 4 heart, 5 stripe, 6 landing strip, 7 triangle
							g.styleDay = now;
							g.cutDay = now - 8.0 / Speed();
							Blush(10.0f);
							Notify(std::format("鏡の前で、慎重に刃を動かす。……{}の形に整った", kShape[g.style]));
							break;
						case 5:
							if (grown > 16.0f) {
								g.cutDay = now - 16.0 / Speed();
							}
							g.style = -1;
							Notify("毛先だけを揃えた。こざっぱりした");
							break;
						default:
							return;
						}
						g.lastStage = Stage();
						Apply();
					});
				},
				0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
		}

		std::string Line()
		{
			if (!g_settings.hairGrowth) {
				return "下の毛：管理しない（MCM でオフ）";
			}
			if (!RE::TESDataHandler::GetSingleton()->LookupModByName(kPlugin)) {
				return "下の毛：Cubic Hairs Renewal が入っていない";
			}
			const float gr = Grown();
			const int   st = StageOf(gr);
			static const float kNext[] = { 2, 6, 14, 30, 45, 0 };
			std::string s = Styled() ? std::format("下の毛：{}の形（あと{:.0f}日ほどで崩れる）", kShape[g.style], (14.0 - (GameDays() - g.styleDay) * Speed()) / Speed())
			                         : std::format("下の毛：{}", kStage[st]);
			if (st < 5 && !Styled()) {
				s += std::format("　次の段階まで あと{:.0f}日", std::max(0.0f, (kNext[st] - gr) / Speed()));
			}
			return s;
		}

		// ------------------------------------------------------------------ 0.17: 茂みの所望 — three people want her thicket; once given, wait for it to grow back
		int Requester(RE::Actor* a)
		{
			auto base = a ? a->GetActorBase() : nullptr;
			const auto id = base ? base->GetFormID() : 0;
			return id == Own(PoolData::kBard) ? 0 : id == Own(PoolData::kLysia) ? 1 : id == Own(PoolData::kCelestine) ? 2 : -1;
		}

		void ThicketAsk(RE::FormID a_who)
		{
			const int r = Requester(RE::TESForm::LookupByID<RE::Actor>(a_who));
			auto      q = QuestOf(PoolData::kThicketQuest);
			if (r < 0 || !q) {
				return;
			}
			if (q->GetCurrentStageID() < 10) {  // 0.18.5: asking again after it is done must not reopen it
				QuestStage(q, 10, {}, 20);
			}
			if (!(g.given & (1 << r))) {
				CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, 11 + r, true, true);
			}
		}

		void ThicketGive(RE::FormID a_who)
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
			const int r = Requester(a);
			if (r < 0) {
				return;
			}
			const int st = Styled() ? 2 : Stage();
			if (!g_settings.hairGrowth || !RE::TESDataHandler::GetSingleton()->LookupModByName(kPlugin)) {
				Notify("（MCM の「下の毛が伸びる」と Cubic Hairs Renewal が必要）");
				return;
			}
			if (st < 3) {
				static const char* kShort[] = { "……まだ短いね。もう少し伸びるまで、待ってるよ",
					"女神に捧げるには、まだ若すぎるわ。生え揃ってからいらっしゃい",
					"これじゃ足りないわ。……触媒は、濃いほどいいの。伸ばしてきて" };
				Notify(kShort[r]);
				return;
			}
			auto msg = RE::TESForm::LookupByID(Own(PoolData::kThicketMsg));
			if (!msg) {
				return;
			}
			CallMethod(msg, "Message", "Show",
				[a_who, r, st](const RE::BSScript::Variable& v) {
					const int pick = v.IsInt() ? v.GetSInt() : 3;
					if (pick < 0 || pick > 2) {
						return;
					}
					SKSE::GetTaskInterface()->AddTask([a_who, r, st, pick] {
						// [requester][how]
						static const char* kLine[3][3] = {
							{ "自分で刃を当てて、切り取った一房を彼の掌にのせる。セリアンは指でそっと撫でて、頬を赤くした",
								"セリアンが跪いて、震える手で刃を当てる。「……動かないで」　吐息が肌にかかるたび、腰が逃げそうになる",
								"剃り終えた彼の指が、つるつるになった肌から離れない。「……もう少しだけ、触れていいかい」　頷くと、彼はそっと唇を寄せた" },
							{ "女神像の前で自ら剃り、銀の皿に茂みを捧げる。リュシアが祈りの言葉を囁いた",
								"リュシアが香油を指に取り、肌に塗り広げてから刃を滑らせる。「女神は、恥じらいもお喜びになるの」　香りと指先に、膝が震えた",
								"剃り終えたリュシアの指が、香油に濡れた肌をゆっくりとなぞる。「……これも、奉納のうちよ」" },
							{ "自分で剃った茂みを、セレスティーヌの小瓶に詰める。彼女は瓶を光にかざして、満足そうに目を細めた",
								"セレスティーヌが冷たい刃を当てる。「じっとして。……一本も、無駄にしたくないの」　剃られていく感触に、息が浅くなる",
								"剃り終えたセレスティーヌが、つるりとした肌に頬を寄せる。「……生えてくるまで、ここはわたしが温めておくわ」" },
						};
						Notify(kLine[r][pick]);
						Blush(pick == 0 ? 15.0f : pick == 1 ? 45.0f : 70.0f);
						const int k = st - 2;  // 1 整っている, 2 濃い, 3 茂り放題
						switch (r) {
						case 0: Gold(120 * k); break;
						case 1: Gold(80 * k); GiveItem(PoolData::kAphOil, 1); break;
						default: Gold(200 * k); GiveItem(PoolData::kHoneyTool, 1); break;
						}
						if (k >= 2) {
							Notify(k >= 3 ? "「……こんなに豊かなのは初めて」　相手の声が上ずっていた" : "「濃いね……いい匂いがする」");
						}
						g.cutDay = GameDays();
						g.style = -1;
						g.lastStage = 0;
						Apply();
						auto q = QuestOf(PoolData::kThicketQuest);
						if (q && !(g.given & (1 << r))) {
							g.given |= 1 << r;
							CallMethod(q, "Quest", "SetObjectiveCompleted", nullptr, 11 + r, true);
							if (g.given == 7) {
								QuestStage(q, 20, {}, 20);
							}
						}
						if (pick == 2) {
							Later(2.0f, [a_who] {
								if (auto a = RE::TESForm::LookupByID<RE::Actor>(a_who)) {
									StartSceneOStim(a, false);
								}
							});
						}
					});
				},
				0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
		}
	}

	// ------------------------------------------------------------------ 0.18: 体の記録 — その身に刻まれしもの
	namespace Spank { enum : int { kButt, kGrope, kSuck, kWet, kMilk, kBite, kOil, kMark, kKinds }; void OilMask(int a_mask); void MarkSet(int a_stage); extern std::atomic_bool g_active; void Hit(float a_amount); void Tick(); void Load(); void Reset(); float Level(int a_k); void SetActive(int a_k, bool a_on); }
	namespace Body
	{
		struct Rec
		{
			std::int32_t lipsGave = 0, lipsRecv = 0, front = 0, rear = 0, condom = 0, climax = 0, conceive = 0, sumata = 0, rearRecv = 0, frontRecv = 0;
			double       lastRear = -100.0;
			std::int32_t lastState = -1;
			RE::FormID   firstWho = 0;     // 0.18.18: the first time (kept in the co-save; older saves read it as 0)
			double       firstDay = -1.0;
			std::int32_t pastDone = 0;     // she had lovers before this mod knew her (F1)
			std::int32_t spanked = 0, groped = 0, sucked = 0;  // 0.18.21 (appended: older saves read them as 0)
			float        sensBreast = 0.0f, sensHip = 0.0f;
			double       sensDay = -1.0;
			std::int32_t milked = 0;  // 0.18.24
			std::int32_t bitten = 0;  // 0.18.25
			std::uint32_t buffId[8]{};  // 0.18.26: men who drank her milk (乳の滋養) and until when
			double        buffUntil[8]{};
			std::int32_t  place[6]{};   // 0.18.50: where her scenes were: 0 village, 1 city, 2 inn, 3 her home, 4 the wild, 5 other (appended)
		};
		Rec g_rec;
		std::atomic<std::uint32_t> g_sceneNo{ 0 };  // 0.18.54: counts her scenes (one raw entry per scene)
		std::atomic<RE::FormID> g_rawWho{ 0 };  // 0.18.18: the man she let in bare (asked for it in the talk)
		std::atomic_bool        g_rawDone{ false };
		bool Virgin() { return g_rec.front == 0 && g_rec.firstWho == 0 && !g_rec.pastDone; }
		// 0.18.50: the kind of place she is in, by the keywords of her location and the ones above it
		int PlaceKind()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto loc = pc ? pc->GetCurrentLocation() : nullptr;
			if (!loc) return 4;
			bool inn = false, city = false, town = false, home = false, dwell = false;
			for (auto l = loc; l; l = l->parentLoc) {
				inn |= l->HasKeywordString("LocTypeInn");
				city |= l->HasKeywordString("LocTypeCity");
				town |= l->HasKeywordString("LocTypeTown") || l->HasKeywordString("LocTypeSettlement") || l->HasKeywordString("LocTypeFarm");
				home |= l->HasKeywordString("LocTypePlayerHouse");
				dwell |= l->HasKeywordString("LocTypeDungeon") || l->HasKeywordString("LocTypeCave") || l->HasKeywordString("LocTypeBanditCamp");
			}
			if (home) return 3;
			if (inn) return 2;
			if (city) return 1;
			if (town) return 0;
			if (dwell) return 4;
			return 5;
		}
		void NotePlace() { ++g_rec.place[std::clamp(PlaceKind(), 0, 5)]; }
		std::string FirstLine()
		{
			if (g_rec.firstWho && g_rec.firstWho != 0x14) {
				if (auto a = RE::TESForm::LookupByID<RE::Actor>(g_rec.firstWho); a && a->GetDisplayFullName()) {
					return std::string("初めて：") + a->GetDisplayFullName();
				}
			}
			return "純潔 なし";
		}
		std::atomic_bool g_firstTrail{ false };
		void FirstTime();
		std::atomic<std::uint32_t> g_sceneFlags{ 0 };   // current scene of the player's thread
		std::atomic_int g_insideKind{ 0 };  // 0.18.4: 1 front / 2 back, finished inside this scene
		std::atomic<std::uint32_t> g_threadFlags{ 0 };  // everything seen in this thread
		enum : std::uint32_t { kOral = 1, kVag = 2, kAnal = 4, kThigh = 8, kSpankF = 16, kGropeF = 32, kSuckF = 64 };
		// 0.18.21: what her body has learned grows a little each time and slowly settles back (about 1 point a day)
		void Grow(float& a_v, float a_by) { a_v = std::clamp(a_v + a_by * (1.0f - a_v / 120.0f), 0.0f, 100.0f); }
		const char* SensWord(float a_v) { return a_v < 10 ? "まだ鈍い" : a_v < 30 ? "感じやすく" : a_v < 55 ? "敏感" : a_v < 80 ? "とても敏感" : "触れるだけで"; }
		void Sensed(int a_k);

		std::atomic<bool>* g_win = nullptr;
		bool               g_inner = false;
		int                g_sel = -1;
		bool               g_picking = false;

		enum Part { kWomb, kLips, kBreasts, kFlower, kBud, kThicket, kParts };
		const char*  kKey[kParts] = { "womb", "lips", "breasts", "flower", "bud", "thicket" };
		const char*  kLabel[kParts] = { "奥の宮", "紅の唇", "双丘", "秘め花", "秘め蕾", "茂み" };
		struct Pic
		{
			std::wstring file;  // in the user folder, empty = default
			float        x = 0.0f, y = 0.0f, zoom = 1.0f;
		};
		Pic  g_pic[kParts];
		bool g_picLoaded = false, g_picDirty = false;
		std::atomic_bool g_reloadSnaps{ false };  // 0.18.44
		void ShootParts();
		void ShootOne(int a_part);
		void Toggle();

		std::string U8(const std::wstring& w)
		{
			auto u = std::filesystem::path(w).u8string();
			return std::string(u.begin(), u.end());
		}
		std::wstring W(const std::string& s) { return std::filesystem::path(std::u8string(s.begin(), s.end())).wstring(); }

		void LoadPics()
		{
			g_picLoaded = true;
			std::ifstream f(std::filesystem::path(BodyTex::UserDir()) / L"body.ini");
			std::string   line;
			while (std::getline(f, line)) {
				auto eq = line.find('=');
				if (eq == std::string::npos) continue;
				const auto key = line.substr(0, eq);
				std::stringstream rest(line.substr(eq + 1));
				std::string       file, x, y, z;
				std::getline(rest, file, '|');
				std::getline(rest, x, '|');
				std::getline(rest, y, '|');
				std::getline(rest, z, '|');
				for (int i = 0; i < kParts; ++i) {
					if (key == kKey[i]) {
						g_pic[i].file = W(file);
						g_pic[i].x = static_cast<float>(std::atof(x.c_str()));
						g_pic[i].y = static_cast<float>(std::atof(y.c_str()));
						g_pic[i].zoom = z.empty() ? 1.0f : std::clamp(static_cast<float>(std::atof(z.c_str())), 0.5f, 4.0f);
					}
				}
			}
		}
		void SavePics()
		{
			g_picDirty = false;
			std::ofstream f(std::filesystem::path(BodyTex::UserDir()) / L"body.ini", std::ios::trunc);
			for (int i = 0; i < kParts; ++i) {
				f << kKey[i] << '=' << U8(g_pic[i].file) << '|' << g_pic[i].x << '|' << g_pic[i].y << '|' << g_pic[i].zoom << '\n';
			}
		}
		std::wstring PathOf(int a_part)
		{
			const auto dir = std::filesystem::path(BodyTex::UserDir());
			if (a_part == kBreasts && Lact::On()) {  // 0.18.28: while her milk flows, the milk picture (breasts_milk.png in BFH_体の画像, else the bundled one)
				const auto mine = (dir / L"breasts_milk.png").wstring();
				if (BodyTex::Exists(mine)) {
					return mine;
				}
				const auto bundled = (std::filesystem::current_path() / L"Data" / L"SKSE" / L"Plugins" / L"BFHeredity" / L"body" / L"default_breasts_milk.png").wstring();
				if (BodyTex::Exists(bundled)) {
					return bundled;
				}
			}
			if (!g_pic[a_part].file.empty() && BodyTex::Exists((dir / g_pic[a_part].file).wstring())) {
				return (dir / g_pic[a_part].file).wstring();
			}
			const auto named = (dir / (std::wstring(W(kKey[a_part])) + L".png")).wstring();
			if (BodyTex::Exists(named)) {
				return named;
			}
			if (const auto snap = (dir / (L"auto_" + W(kKey[a_part]) + L".png")).wstring(); a_part != kWomb && BodyTex::Exists(snap)) {  // 0.18.44: her own body, snapped
				return snap;
			}
			if (a_part == kWomb) {  // 0.18.1: the rendered womb for the current state (ovulating, conceived, carrying...)
				int st = -1;
				{
					std::scoped_lock l(Womb::g_lock);
					st = Womb::g_data.state;
				}
				static const wchar_t* kSt[] = { L"follicular", L"ovulation", L"luteal", L"menstruation", L"fertilized", L"early", L"mid", L"late", L"luteal" };
				if (st >= 0 && st <= 8) {
					const auto p = (std::filesystem::current_path() / L"Data" / L"SKSE" / L"Plugins" / L"BFHeredity" / L"body" / (std::wstring(L"default_womb_") + kSt[st] + L".png")).wstring();
					if (BodyTex::Exists(p)) {
						return p;
					}
				}
			}
			return (std::filesystem::current_path() / L"Data" / L"SKSE" / L"Plugins" / L"BFHeredity" / L"body" / (L"default_" + W(kKey[a_part]) + L".png")).wstring();
		}

		// ---- what OStim tells us about the player's own thread (0)
		void SceneChanged(const std::string& a_scene)
		{
			CallStatic(
				"OMetadata", "GetActionTypes",
				[a_scene](const RE::BSScript::Variable& v) {
					std::uint32_t fl = 0, ma = 0;
					bool spank = false, grope = false, suck = false;  // 0.18.19/21
					if (v.IsArray()) {
						if (auto arr = v.GetArray()) {
							for (std::uint32_t i = 0; i < arr->size(); ++i) {
								const auto t = std::string((*arr)[i].GetString());
								if (t == "blowjob" || t == "deepthroat" || t == "lickingpenis" || t == "suckingpenis") fl |= kOral;
								else if (t == "vaginalsex") fl |= kVag;
								else if (t == "analsex") fl |= kAnal;
								else if (t == "thighjob") fl |= kThigh;
								if (t == "handjob" || t == "malemasturbation") ma |= Stud::kHand;
								else if (t == "blowjob" || t == "deepthroat" || t == "lickingpenis" || t == "suckingpenis") ma |= Stud::kMouth;
								else if (t == "boobjob") ma |= Stud::kBreast;
								else if (t == "thighjob") ma |= Stud::kThigh;
								else if (t == "vaginalsex") ma |= Stud::kVag;
								else if (t == "analsex") ma |= Stud::kAnal;
								if (t == "spanking") spank = true;
								if (t == "gropingbreast" || t == "breastslapping") grope = true;
								if (t == "suckingnipple" || t == "lickingnipple") suck = true;
							}
						}
					}
					g_sceneFlags = fl;
					Stud::g_act = ma;
					g_threadFlags |= fl;
					Spank::SetActive(Spank::kButt, spank);
					Spank::SetActive(Spank::kGrope, grope);
					Spank::SetActive(Spank::kSuck, suck);
					Spank::SetActive(Spank::kWet, suck);
					g_threadFlags |= (spank ? kSpankF : 0u) | (grope ? kGropeF : 0u) | (suck ? kSuckF : 0u);
					SpankFlow::OnScene(a_scene, spank);  // 0.18.60
					if ((fl & kVag) && Virgin()) {  // 0.18.18
						SKSE::GetTaskInterface()->AddTask([] { FirstTime(); });
					}
				},
				a_scene);
		}
		// 0.18.18: the first time - who, when, her face, his words; a thin trail after the scene
		void FirstTime()
		{
			if (!Virgin()) {
				return;
			}
			g_rec.firstWho = 0x14;  // set at once (no second call); the partner is filled in below
			g_rec.firstDay = GameDays();
			g_firstTrail = true;
			Blush(45.0f);
			Face(11, 80, 60);  // pain, eyes half shut
			Later(2.5f, [] { Face(10, 45, 25); });
			Notify("……っ、い……た……");
			Womb::Pop("初", "！", Womb::Col(255, 110, 130, 1.0f));
			auto ask = [](int i, auto&& self) -> void {
				CallStatic("OThread", "GetActor", [i, self](const RE::BSScript::Variable& v) {
					auto a = AsForm(v) ? AsForm(v)->As<RE::Actor>() : nullptr;
					if (a && !a->IsPlayerRef()) {
						const RE::FormID id = a->GetFormID();
						std::string name = a->GetDisplayFullName() ? a->GetDisplayFullName() : "";
						SKSE::GetTaskInterface()->AddTask([id, name] {
							g_rec.firstWho = id;
							static const char* kHim[] = { "「……初めて、だったのか。……ゆっくりする」", "「……痛いか？　……止まってる。息をしろ」", "「……っ、きつ……。大丈夫か、本当に」" };
							Later(2.0f, [name] { Notify(name + kHim[std::rand() % 3]); });
							Log("first time: with {:08X} {}", id, name);
						});
						return;
					}
					if (i < 2) {
						self(i + 1, self);
					}
				}, static_cast<std::int32_t>(0), static_cast<std::int32_t>(i));
			};
			ask(0, ask);
		}
		void ThreadEnd()
		{
			if (g_spankRawWho.load() && g_sceneNo.load() == g_spankScene && !g_spankSeeded) g_spankRawWho = 0;  // he never finished inside that night
			++g_sceneNo;
			if (g_firstTrail.exchange(false) && g_settings.leakTrail) {  // 0.18.18: the first time leaves a thin trail
				Later(3.0f, [] {
					g_trailVar = 4;
					TrailWear(1, 1);
					Notify("……脚のあいだに、かすかな痛みと、温かいものが残っている");
				});
				Later(15.0f, [] { if (g_trailVar == 4 && !g_leak.on) TrailWear(1, 2); });
				Later(70.0f, [] { if (g_trailVar == 4 && !g_leak.on) { TrailOff(); g_trailVar = 0; } });
			}
			const auto f = g_threadFlags.exchange(0);
			g_sceneFlags = 0;
			for (int k = 0; k < Spank::kKinds; ++k) Spank::SetActive(k, false);
			if (f & kSpankF) ++g_rec.spanked, Grow(g_rec.sensHip, 7.0f);
			if (f & kGropeF) ++g_rec.groped, Grow(g_rec.sensBreast, 5.0f);
			if (f & kSuckF) ++g_rec.sucked, Grow(g_rec.sensBreast, 6.0f);
			if (f & kOral) ++g_rec.lipsGave;
			if (f & kVag) ++g_rec.front;
			if (f & kAnal) ++g_rec.rear, g_rec.lastRear = GameDays();
			if (f & kThigh) ++g_rec.sumata;
			// 0.18.4: finished inside -> a while after the scene it starts running back out (closed-legs walk, drip, wet trails)
			if (const int kind = g_insideKind.exchange(0); kind && g_settings.leakAfterInsert) {
				static std::mt19937 rng{ std::random_device{}() };
				const float wait = std::uniform_real_distribution<float>(12.0f, 40.0f)(rng);
				LaterSave(wait, [kind] { if (kind == 2 && Rear::Hold()) return; LeakStart(kind, g_settings.leakSeconds); });
			}
		}
		void PartnerClimax(RE::FormID a_who)
		{
			const auto f = g_sceneFlags.load();
			if (f & kOral) ++g_rec.lipsRecv;
			else if (f & kAnal) ++g_rec.rearRecv;
			else if (f & kVag) ++g_rec.frontRecv;
			if (!(f & (kVag | kAnal)) || (f & kOral)) {
				return;
			}
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
			if (!a) {
				return;
			}
			// 0.18.7: only a man finishing in a woman leaves something inside (not a woman partner, not a male player)
			auto pcBase = RE::PlayerCharacter::GetSingleton()->GetActorBase();
			auto hisBase = a->GetActorBase();
			if (!pcBase || !hisBase || pcBase->GetSex() != RE::SEX::kFemale || hisBase->GetSex() != RE::SEX::kMale) {
				return;
			}
			bool sheathed = false;  // he wore a condom: nothing stays inside
			auto inv = a->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
			for (auto& [obj, data] : inv) {
				if (data.second && data.second->IsWorn() && IsCondom(obj)) {
					sheathed = true;
					break;
				}
			}
			if (sheathed) {
				return;
			}
			const bool anal = (f & kAnal) && !(f & kVag);
			g_insideKind = anal ? 2 : 1;
			Bare::Finish(a_who, anal);  // 0.18.54
			Kept::OnInside(a_who, anal);
			if (!anal && g_spankRawWho.load()) {  // 0.18.54: the title counts only his seed from that very scene
				if (g_sceneNo.load() == g_spankScene && a_who == g_spankRawWho.load()) g_spankSeeded = true;
				else g_spankRawWho = 0, g_spankSeeded = false;  // a later seed: no longer that night's child
			}
			if (anal) Rear::Fill(a_who);  // 0.18.53
			if (a_who == g_rawWho.load()) {
				g_rawDone = true;
			}
			Stud::Flag(a_who, static_cast<std::uint16_t>(1u << 14));  // 0.18.53: he finished inside her
			Chron::Inside(a_who);
			if (!anal) Chron::How(a_who, a_who == g_rawWho.load() ? 5 : 1);  // 0.18.53: how she came to conceive
			if (!anal && DaysNow() < g_sureUntil) SureConceive(a_who, "inside her");  // 0.18.54

			Womb::Pop("精", Womb::Pluses(1 + static_cast<int>(std::rand() % 3)), Womb::Col(255, 245, 250, 1.0f));  // 0.18.18
			g_leakOwner = a_who;
			// the look of it on her right away (OCum's overlay, if installed)
			if (auto om = g_settings.useOCum ? RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xF38, "OCum.esp") : nullptr) {
				CallMethod(om, "OCumMaleScript", anal ? "ApplyCumAnal" : "ApplyCumVaginal", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()),
					static_cast<std::int32_t>(2), static_cast<std::int32_t>(0));
			}
		}
		void CountCondom()
		{
			++g_rec.condom;
			Womb::Pop("膜", "＋", Womb::Col(200, 220, 255, 1.0f));
		}
		void Tick()
		{
			Womb::Data d;
			{
				std::scoped_lock l(Womb::g_lock);
				d = Womb::g_data;
			}
			if (d.state >= 4 && d.state <= 7 && (g_rec.lastState < 4 || g_rec.lastState > 7) && g_rec.lastState >= 0) {
				++g_rec.conceive;
				Chron::Conceived();
			}
			if (d.state >= 0) g_rec.lastState = d.state;
			// 0.18.21: what she has learned settles back slowly
			const double now = GameDays();
			if (g_rec.sensDay < 0.0 || now < g_rec.sensDay) {
				g_rec.sensDay = now;
			} else if (now - g_rec.sensDay >= 0.25) {
				const float by = static_cast<float>(now - g_rec.sensDay);
				g_rec.sensBreast = std::max(0.0f, g_rec.sensBreast - by);
				g_rec.sensHip = std::max(0.0f, g_rec.sensHip - by);
				g_rec.sensDay = now;
			}
		}
		// 0.18.21: while he plays with her (every few seconds): the more her body has learned, the more it stirs her
		void Sensed(int a_k)
		{
			const float sens = a_k == Spank::kButt ? g_rec.sensHip : g_rec.sensBreast;
			const float add = 2.0f + sens / 15.0f;
			if (RE::TESDataHandler::GetSingleton()->LookupModByName("OSLAroused.esp")) {
				CallStatic("OSLAroused_ModInterface", "ModifyArousal", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), add,
					std::string("BF Heredity: touched"));
			}
			static int s_n = 0;
			if (++s_n % 4 == 0) {
				static const char* kGlyph[] = { "尻", "胸", "吸" };
				Womb::Pop(kGlyph[std::clamp(a_k, 0, 2)], sens >= 55 ? "＋＋＋" : sens >= 25 ? "＋＋" : "＋", Womb::Col(255, 130, 170, 1.0f));
				if (sens >= 55) Blush(10.0f);
			}
		}

		// ---- drawing
		using V2 = KKMenu::ImVec2;
		inline std::uint32_t Cl(int r, int g, int b, float a) { return Womb::Col(r, g, b, a); }
		const char* Times(int n)
		{
			static const char* k[] = { "まだ", "一度", "二度", "三度", "四度", "五度", "六度", "七度", "八度", "九度" };
			return n < 10 ? k[std::max(n, 0)] : "幾度も";
		}

		void Panel(void* dl, V2 a, V2 b) { KKMenu::AddRectFilled(dl, a, b, Cl(10, 6, 10, 0.62f)), KKMenu::AddRect(dl, a, b, Cl(240, 190, 205, 0.25f), 1.0f); }

		struct Row
		{
			std::string k, v, sub;
			float       gauge = -1.0f;
		};
		void Stats(void* dl, float s, float x, float y, float w, const char* title, const char* plain, const std::vector<Row>& rows)
		{
			Panel(dl, V2{ x - 14 * s, y - 12 * s }, V2{ x + w * s, y + (44 + rows.size() * 34) * s });
			KKMenu::AddText(dl, 24 * s, V2{ x, y - 8 * s }, Cl(245, 190, 205, 1.0f), title);
			KKMenu::AddText(dl, 13 * s, V2{ x + 86 * s, y + 4 * s }, Cl(200, 170, 180, 0.85f), plain);
			for (std::size_t i = 0; i < rows.size(); ++i) {
				const float yy = y + (34 + i * 34) * s;
				KKMenu::AddText(dl, 16 * s, V2{ x, yy }, Cl(225, 212, 212, 1.0f), rows[i].k.c_str());
				KKMenu::AddText(dl, 16 * s, V2{ x + 142 * s, yy }, Cl(255, 250, 248, 1.0f), rows[i].v.c_str());
				if (!rows[i].sub.empty()) {
					KKMenu::AddText(dl, 11 * s, V2{ x + 142 * s, yy + 18 * s }, Cl(160, 150, 150, 0.9f), rows[i].sub.c_str());
				}
				if (rows[i].gauge >= 0.0f) {
					const float g0 = x + 142 * s;
					KKMenu::AddRectFilled(dl, V2{ g0, yy + 24 * s }, V2{ g0 + 110 * s, yy + 29 * s }, Cl(70, 40, 50, 1.0f));
					KKMenu::AddRectFilled(dl, V2{ g0, yy + 24 * s }, V2{ g0 + 110 * s * std::clamp(rows[i].gauge, 0.0f, 1.0f), yy + 29 * s }, Cl(240, 120, 150, 1.0f));
				}
			}
		}


		// 0.18.1: the same living picture as the womb HUD (AI-painted / rendered loops in Data/BFHeredity/Orb): the egg, the
		// travelling zygote, implantation, and the child of the father's race growing in three steps
		bool WombOrb(void* dl, KKMenu::ImVec2 c, float D, const Womb::Data& d, float s, float t)
		{
			if (d.state < 0) return false;
			const float prog = std::clamp(d.daysIn / Womb::Length(d.state), 0.0f, 1.0f);
			const bool  preg = d.state >= 4 && d.state <= 7;
			bool        ok = false;
			if (d.state >= 5 && d.state <= 7) {
				static const char* kRaceKey[] = { "human", "orc", "elf", "khajiit", "argonian", "human", "human", "human" };
				const int   step = d.state == 5 ? (prog < 0.5f ? 1 : 2) : 3;
				char        nm[48];
				std::snprintf(nm, sizeof(nm), "fetus_%s_%d", kRaceKey[std::clamp(d.fatherLook, 0, 7)], step);
				const bool own = d.fatherLook >= Womb::kOrc && d.fatherLook <= Womb::kArgonian;
				ok = Orb::Draw(dl, nm, c.x, c.y, D, t, 1.0f, true, own ? 0xFFFFFFu : Womb::Tint(d.fatherLook));
				if (!ok) {
					std::snprintf(nm, sizeof(nm), "fetus_human_%d", step);
					ok = Orb::Draw(dl, nm, c.x, c.y, D, t, 1.0f, true, Womb::Tint(d.fatherLook));
				}
			}
			if (!ok) {
				const char* nm = d.state == 3 ? "menses" : (d.state >= 5 && d.state <= 7) ? "preg" : d.state == 4 ? (d.daysIn < 3.0f ? "morula" : "implant") : "egg";
				ok = Orb::Draw(dl, nm, c.x, c.y, D, t, d.state == 8 || d.state == 2 ? 0.75f : 1.0f, true, preg ? Womb::Tint(d.fatherLook) : 0xFFFFFFu);
			}
			if (ok) {
				if (preg) Womb::DrawZygoteAccent(dl, d.fatherLook, c, D, s, t);
				if (d.sperm > 0 && d.state < 4) Womb::DrawSperm(dl, d, c, D * 0.47f, D * 0.12f, s, t);
			}
			return ok;
		}
		bool WombCustom() { return !g_pic[kWomb].file.empty() || BodyTex::Exists((std::filesystem::path(BodyTex::UserDir()) / L"womb.png").wstring()); }
		float Now() { return static_cast<float>(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
		bool Circle(void* dl, float s, int part, float cx, float cy, float r, V2 mouse, bool click)
		{
			const V2 c{ cx * s, cy * s };
			const float R = r * s;
			KKMenu::AddCircleFilled(dl, c, R + 10 * s, Cl(240, 150, 180, 0.18f), 48);
			const auto& p = g_pic[part];
			const auto path = PathOf(part);
			Womb::Data wd;
			if (part == kWomb) {
				std::scoped_lock l(Womb::g_lock);
				wd = Womb::g_data;
			}
			if (part == kWomb && !WombCustom() && (KKMenu::AddCircleFilled(dl, c, R, Cl(30, 8, 22, 0.95f), 48), WombOrb(dl, c, R * 2.0f, wd, s, Now()))) {
			} else if (auto tex = BodyTex::Get(path)) {
				// keep the picture's shape: the circle shows a square cut from it (the short side), then zoomed
				int iw = 1, ih = 1;
				BodyTex::Size(path, iw, ih);
				const float side = static_cast<float>(std::min(iw, ih));
				const float hu = 0.5f * side / static_cast<float>(iw) / std::max(p.zoom, 0.1f);
				const float hv = 0.5f * side / static_cast<float>(ih) / std::max(p.zoom, 0.1f);
				KKMenu::AddImageRounded(dl, tex, V2{ c.x - R, c.y - R }, V2{ c.x + R, c.y + R }, V2{ 0.5f + p.x - hu, 0.5f + p.y - hv }, V2{ 0.5f + p.x + hu, 0.5f + p.y + hv }, 0xFFFFFFFF, R);
			} else {
				KKMenu::AddCircleFilled(dl, c, R, Cl(28, 20, 26, 0.9f), 48);
			}
			const bool hover = (mouse.x - c.x) * (mouse.x - c.x) + (mouse.y - c.y) * (mouse.y - c.y) < R * R;
			KKMenu::AddCircle(dl, c, R, g_sel == part ? Cl(255, 235, 150, 1.0f) : (hover ? Cl(255, 225, 235, 1.0f) : Cl(250, 215, 225, 0.9f)), g_sel == part ? 4.0f : 3.0f, 48);
			const float lw = 70 * s;
			KKMenu::AddRectFilled(dl, V2{ c.x - lw / 2, c.y + R - 14 * s }, V2{ c.x + lw / 2, c.y + R + 14 * s }, Cl(20, 10, 16, 0.9f));
			KKMenu::AddText(dl, 15 * s, V2{ c.x - lw / 2 + 8 * s, c.y + R - 10 * s }, Cl(255, 230, 235, 1.0f), kLabel[part]);
			if (hover && click) {
				g_sel = g_sel == part ? -1 : part;
				g_picking = false;
				return true;
			}
			return false;
		}

		// 0.18.3: a smooth figure picture (user's silhouette.png in BFH_体の画像, else the bundled one); boxes only as a fallback
		bool SilhouetteImage(void* dl, float s, float cx)
		{
			auto path = (std::filesystem::path(BodyTex::UserDir()) / L"silhouette.png").wstring();
			if (!BodyTex::Exists(path)) {
				path = (std::filesystem::current_path() / L"Data" / L"SKSE" / L"Plugins" / L"BFHeredity" / L"body" / L"default_silhouette.png").wstring();
			}
			auto tex = BodyTex::Get(path);
			if (!tex) {
				return false;
			}
			int iw = 1, ih = 1;
			BodyTex::Size(path, iw, ih);
			const float top = 104.0f, bottom = 704.0f;
			const float h = (bottom - top) * s;
			const float w = h * static_cast<float>(iw) / static_cast<float>(std::max(ih, 1));
			KKMenu::AddImage(dl, tex, V2{ cx * s - w * 0.5f, top * s }, V2{ cx * s + w * 0.5f, top * s + h }, 0xFFFFFFFF);
			return true;
		}
		void Silhouette(void* dl, float s, float cx)
		{
			if (SilhouetteImage(dl, s, cx)) {
				return;
			}
			const auto col = Cl(46, 38, 62, 0.92f);
			KKMenu::AddCircleFilled(dl, V2{ cx * s, 143 * s }, 32 * s, col, 32);
			auto quad = [&](float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) {
				const V2 p[4] = { { x0 * s, y0 * s }, { x1 * s, y1 * s }, { x2 * s, y2 * s }, { x3 * s, y3 * s } };
				KKMenu::AddConvexPolyFilled(dl, p, 4, col);
			};
			quad(cx - 12, 170, cx + 12, 170, cx + 15, 200, cx - 15, 200);
			quad(cx - 58, 205, cx + 58, 205, cx + 40, 330, cx - 40, 330);
			quad(cx - 40, 330, cx + 40, 330, cx + 62, 440, cx - 62, 440);
			quad(cx - 62, 440, cx - 4, 440, cx - 10, 700, cx - 38, 700);
			quad(cx + 4, 440, cx + 62, 440, cx + 38, 700, cx + 10, 700);
			for (int sg : { -1, 1 }) {
				KKMenu::AddLine(dl, V2{ (cx + sg * 56) * s, 214 * s }, V2{ (cx + sg * 82) * s, 300 * s }, col, 20 * s);
				KKMenu::AddLine(dl, V2{ (cx + sg * 82) * s, 300 * s }, V2{ (cx + sg * 96) * s, 400 * s }, col, 18 * s);
			}
		}

		void Inner(void* dl, float s, const Womb::Data& d)
		{
			const V2 c{ 640 * s, 380 * s };
			const float R = 250 * s;
			KKMenu::AddCircleFilled(dl, c, R + 16 * s, Cl(240, 150, 180, 0.15f), 64);
			bool orbDrawn = false;
			if (!WombCustom()) {
				KKMenu::AddCircleFilled(dl, c, R, Cl(30, 8, 22, 0.95f), 64);
				orbDrawn = WombOrb(dl, c, R * 2.0f, d, s, Now());
			}
			if (orbDrawn) {
			} else if (const auto path = PathOf(kWomb); auto tex = BodyTex::Get(path)) {
				int iw = 1, ih = 1;
				BodyTex::Size(path, iw, ih);
				const float side = static_cast<float>(std::min(iw, ih));
				const float hu = 0.5f * side / static_cast<float>(iw), hv = 0.5f * side / static_cast<float>(ih);
				KKMenu::AddImageRounded(dl, tex, V2{ c.x - R, c.y - R }, V2{ c.x + R, c.y + R }, V2{ 0.5f - hu, 0.5f - hv }, V2{ 0.5f + hu, 0.5f + hv }, 0xFFFFFFFF, R);
			}
			KKMenu::AddCircle(dl, c, R, Cl(250, 215, 225, 0.95f), 3.0f, 64);
			const float t = static_cast<float>(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());
			// the egg: in the ovary, in the tube (ovulation), or settled inside (conceived)
			V2 egg{ c.x + R * 0.68f, c.y - R * 0.02f };
			if (d.state == 1) egg = V2{ c.x + R * (0.55f - 0.25f * std::fmod(d.daysIn, 1.0f)), c.y - R * 0.34f };
			if (d.state >= 4 && d.state <= 7) egg = V2{ c.x, c.y + R * 0.05f };
			const bool rendered = orbDrawn || PathOf(kWomb).find(L"default_womb_") != std::wstring::npos;
			if (d.state != 3 && !rendered) {
				const float er = (d.state >= 5 ? 14.0f + 10.0f * (d.state - 5) : 9.0f) * s;
				KKMenu::AddCircleFilled(dl, egg, er * 1.8f, Cl(255, 240, 220, 0.25f + 0.1f * std::sin(t * 2)), 32);
				KKMenu::AddCircleFilled(dl, egg, er, Cl(255, 245, 230, 0.95f), 32);
			}
			// the seed still alive inside: one swarm per donor, in its race colour, drifting up towards the tubes
			for (int k = 0; k < (orbDrawn ? 0 : std::min(d.donorN, 6)); ++k) {
				const auto& lk = Womb::LookOf(d.donors[k]);
				for (int i = 0; i < 9; ++i) {
					const float ph = std::fmod(t * 0.12f + i * 0.11f + k * 0.37f, 1.0f);
					const float side = (i % 2 ? 1.0f : -1.0f);
					const V2 p{ c.x + side * R * 0.42f * ph + std::sin(t * 6 + i) * 4 * s, c.y + R * (0.45f - 0.8f * ph) };
					KKMenu::AddCircleFilled(dl, p, 2.6f * s, Cl(lk.r, lk.g, lk.b, 0.9f * (1.0f - ph * 0.5f)), 10);
				}
			}
			Panel(dl, V2{ 940 * s, 140 * s }, V2{ 1250 * s, 430 * s });
			KKMenu::AddText(dl, 24 * s, V2{ 956 * s, 150 * s }, Cl(245, 190, 205, 1.0f), "奥の宮の内");
			KKMenu::AddText(dl, 16 * s, V2{ 956 * s, 196 * s }, Cl(255, 245, 245, 1.0f), std::format("巡り：{}（{:.1f}日目）", Womb::Name(d.state), d.daysIn).c_str());
			KKMenu::AddText(dl, 16 * s, V2{ 956 * s, 228 * s }, Cl(255, 245, 245, 1.0f), std::format("体内の種：{}人分", d.sperm).c_str());
			KKMenu::AddText(dl, 16 * s, V2{ 956 * s, 260 * s }, Cl(255, 245, 245, 1.0f), std::format("最近の相手：{}", d.donor.empty() ? "―" : d.donor).c_str());
			KKMenu::AddText(dl, 16 * s, V2{ 956 * s, 292 * s }, Cl(255, 245, 245, 1.0f), std::format("宿り：{}", d.father.empty() ? "なし" : d.father + "の子").c_str());
			for (int k = 0; k < std::min(d.donorN, 6); ++k) {
				const auto& lk = Womb::LookOf(d.donors[k]);
				KKMenu::AddCircleFilled(dl, V2{ (962 + k * 44) * s, 340 * s }, 6 * s, Cl(lk.r, lk.g, lk.b, 1.0f), 12);
				KKMenu::AddText(dl, 12 * s, V2{ (952 + k * 44) * s, 352 * s }, Cl(220, 210, 210, 0.9f), lk.name);
			}
		}

		// 0.18.18: her real self in the middle of 体の記録: the third-person camera swings round to her front
		struct LiveCam
		{
			bool     on = false, wasFirst = false, wasFree = false;
			RE::NiPoint2 rot{};
			float    zoom = 0.0f;
		};
		LiveCam g_live;
		RE::ThirdPersonState* Tps()
		{
			auto cam = RE::PlayerCamera::GetSingleton();
			if (!cam || !cam->currentState || cam->currentState->id != RE::CameraStates::kThirdPerson) {
				return nullptr;
			}
			return static_cast<RE::ThirdPersonState*>(cam->currentState.get());
		}
		void LiveOn()
		{
			if (!g_settings.recordLive || g_live.on) {
				return;
			}
			auto cam = RE::PlayerCamera::GetSingleton();
			if (!cam) {
				return;
			}
			g_live = LiveCam{};
			g_live.wasFirst = cam->IsInFirstPerson();
			if (g_live.wasFirst) {
				cam->ForceThirdPerson();
			}
			SKSE::GetTaskInterface()->AddTask([] {
				if (auto t = Tps()) {
					g_live.on = true;
					g_live.wasFree = t->freeRotationEnabled;
					g_live.rot = t->freeRotation;
					g_live.zoom = t->targetZoomOffset;
					t->freeRotationEnabled = true;
					t->freeRotation.x = 3.14159f;  // face her
					t->freeRotation.y = 0.05f;
					t->targetZoomOffset = 0.25f;  // the whole body in view
				}
			});
		}
		void LiveOff()
		{
			if (!g_live.on) {
				return;
			}
			SKSE::GetTaskInterface()->AddTask([] {
				if (auto t = Tps()) {
					t->freeRotation = g_live.rot;
					t->freeRotationEnabled = g_live.wasFree;
					t->targetZoomOffset = g_live.zoom;
				}
				if (g_live.wasFirst) {
					if (auto cam = RE::PlayerCamera::GetSingleton()) {
						cam->ForceFirstPerson();
					}
				}
				g_live = LiveCam{};
			});
		}
		void __stdcall Render()
		{
			if (!g_picLoaded) LoadPics();
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			KKMenu::SetNextWindowPos(V2{ 0, 0 });
			KKMenu::SetNextWindowSize(vp);
			if (!KKMenu::BeginFlags("##BFH_BodyRecord", 431)) {
				KKMenu::End();
				return;
			}
			auto        dl = KKMenu::WindowDrawList();
			const float s = std::min(vp.x / 1280.0f, vp.y / 720.0f);
			const V2    mouse = KKMenu::MousePos();
			const bool  click = KKMenu::MouseClicked();
			Womb::Data  d;
			{
				std::scoped_lock l(Womb::g_lock);
				d = Womb::g_data;
			}
			const bool live = g_live.on && !g_inner;
			if (live) {  // the middle stays open: she is there, in the world
				const float l = 440.0f * s, r = vp.x - 440.0f * s;
				KKMenu::AddRectFilled(dl, V2{ 0, 0 }, V2{ l, vp.y }, Cl(6, 4, 8, 0.72f));
				KKMenu::AddRectFilled(dl, V2{ r, 0 }, vp, Cl(6, 4, 8, 0.72f));
				KKMenu::AddRectGradient(dl, V2{ l, 0 }, V2{ l + 80.0f * s, vp.y }, Cl(6, 4, 8, 0.72f), Cl(6, 4, 8, 0.0f), Cl(6, 4, 8, 0.0f), Cl(6, 4, 8, 0.72f));
				KKMenu::AddRectGradient(dl, V2{ r - 80.0f * s, 0 }, V2{ r, vp.y }, Cl(6, 4, 8, 0.0f), Cl(6, 4, 8, 0.72f), Cl(6, 4, 8, 0.72f), Cl(6, 4, 8, 0.0f));
			} else {
				KKMenu::AddRectFilled(dl, V2{ 0, 0 }, vp, Cl(6, 4, 8, 0.72f));
			}
			KKMenu::AddRectFilled(dl, V2{ 0, 0 }, V2{ vp.x, 70 * s }, Cl(0, 0, 0, 0.45f));
			auto pc = RE::PlayerCharacter::GetSingleton();
			const std::string raceJa = pc && pc->GetRace() ? RaceName(pc->GetRace()) : std::string();  // 0.18.11
			const char* race = raceJa.c_str();
			KKMenu::AddText(dl, 34 * s, V2{ 34 * s, 14 * s }, Cl(250, 232, 228, 1.0f), "その身に刻まれしもの");
			KKMenu::AddText(dl, 17 * s, V2{ 392 * s, 30 * s }, Cl(225, 205, 205, 0.9f), std::format("― {}（{}）", pc ? pc->GetName() : "", race).c_str());
			if (g_reloadSnaps.exchange(false)) {
				for (int i = 0; i < kParts; ++i) BodyTex::Forget((std::filesystem::path(BodyTex::UserDir()) / (L"auto_" + W(kKey[i]) + L".png")).wstring());
			}
			{  // 0.18.44: snap her body as it is now
				const V2   a{ vp.x - 250 * s, 18 * s }, b{ vp.x - 24 * s, 52 * s };
				const bool hov = mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y;
				KKMenu::AddRectFilled(dl, a, b, hov ? Cl(226, 84, 146, 0.95f) : Cl(120, 30, 70, 0.85f));
				KKMenu::AddText(dl, 16 * s, V2{ a.x + 22 * s, a.y + 8 * s }, Cl(255, 240, 245, 1.0f), "今の体を撮る（各部位）");
				if (hov && click) SKSE::GetTaskInterface()->AddTask([] { ShootParts(); });
			}
			{  // 0.18.48: the other books, from here too
				const char*        kLab[] = { "血統の書", "種の標本棚・乳の棚" };
				for (int k = 0; k < 2; ++k) {
					const float x1 = vp.x - (260 + k * 230) * s, x0 = x1 - 220 * s;
					const V2    a{ x0, 18 * s }, b{ x1, 52 * s };
					const bool  hov = mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y;
					KKMenu::AddRectFilled(dl, a, b, hov ? Cl(226, 84, 146, 0.95f) : Cl(90, 24, 56, 0.85f));
					KKMenu::AddText(dl, 16 * s, V2{ a.x + 18 * s, a.y + 8 * s }, Cl(255, 240, 245, 1.0f), (std::string("▶ ") + kLab[k]).c_str());
					if (hov && click) {
						if (g_win) g_win->store(false);
						LiveOff();
						if (k == 0) SKSE::GetTaskInterface()->AddTask([] { BookToggle(); });
						else SKSE::GetTaskInterface()->AddTask([] { ShelfToggle(); });
					}
				}
			}
			if (KKMenu::KeyPressed(571)) g_inner = !g_inner;  // Z
			if (KKMenu::KeyPressed(526)) {                     // Esc
				if (g_win) g_win->store(false);
				if (g_picDirty) SavePics();
				LiveOff();
			}
			if (g_inner) {
				Inner(dl, s, d);
			} else {
				if (!live) {
					Silhouette(dl, s, 640);
				}
				Circle(dl, s, kWomb, 150, 205, 110, mouse, click);
				Stats(dl, s, 278 * s, 112 * s, 330, "奥の宮", "子宮",
					{ { "巡り", std::format("{}", Womb::Name(d.state)), std::format("{:.1f}日目", d.daysIn), d.state >= 0 ? std::clamp(d.daysIn / 7.0f, 0.0f, 1.0f) : -1.0f },
						{ "実を結んだ", Times(g_rec.conceive), std::format("受精 {}回", g_rec.conceive) },
						{ "産み落とした", Times(static_cast<int>(std::count_if(g_slots.begin(), g_slots.end(), [](const auto& x) { return x.state != State::kFree; }))), "出産" },
						{ "宿り", d.state >= 4 && d.state <= 7 ? (d.father.empty() ? "誰かの子" : d.father + "の子") : "なし", "妊娠" } });
				Circle(dl, s, kLips, 890, 195, 88, mouse, click);
				Stats(dl, s, 1000 * s, 104 * s, 250, "紅の唇", "口", { { "唇で愛した", Times(g_rec.lipsGave), std::format("{}回", g_rec.lipsGave) }, { "唇に受けた", Times(g_rec.lipsRecv), std::format("{}回", g_rec.lipsRecv) } });
				Circle(dl, s, kBreasts, 1150, 395, 72, mouse, click);
				const bool milk = d.state == 7 || d.state == 8;
				{
					const float gl = Spank::Level(Spank::kGrope), sl = Spank::Level(Spank::kSuck);
					const std::string mark = sl > 0.02f ? (sl > 0.5f ? "吸い跡が濃く" : "吸い跡が薄く") : (gl > 0.02f ? (gl > 0.5f ? "指の跡が赤く" : "ほんのり赤く") : "なし");
					Stats(dl, s, 820 * s, 244 * s, 240, "双丘", "胸",
						{ { "張り", d.arousal > 70 || d.state >= 6 ? "張りつめて" : (d.arousal > 35 ? "ほのかに" : "穏やか"), "", std::clamp(std::max(d.arousal / 100.0f, d.state >= 4 && d.state <= 7 ? 0.5f + 0.15f * (d.state - 4) : 0.0f), 0.0f, 1.0f) },
							{ "乳", Lact::On() ? (Lact::Full() > 0.75f ? "あふれそう" : Lact::Full() > 0.4f ? "張って" : "にじむ") : (milk ? "満ちて" : "まだ"),
								Lact::On() ? (Lact::Pregnant() ? std::string("母乳 出ている（身ごもり）") : std::format("促進剤 残り{:.0f}時間", Lact::HoursLeft())) : std::string(milk ? "母乳 あり" : "母乳 なし"),
								Lact::On() ? std::clamp(Lact::Full(), 0.0f, 1.0f) : -1.0f },
							{ "飲まれた", Times(g_rec.milked), std::format("{}回", g_rec.milked) },
							{ "噛まれた", Times(g_rec.bitten), std::format("{}回", g_rec.bitten) },
							{ "揉まれた", Times(g_rec.groped), std::format("{}回", g_rec.groped) },
							{ "吸われた", Times(g_rec.sucked), std::format("{}回", g_rec.sucked) },
							{ "感度", SensWord(g_rec.sensBreast), std::format("{:.0f}", g_rec.sensBreast), std::clamp(g_rec.sensBreast / 100.0f, 0.0f, 1.0f) },
							{ "跡", mark, "肌に残るもの" } });
				}
				Circle(dl, s, kFlower, 440, 610, 78, mouse, click);
				Stats(dl, s, 30 * s, 340 * s, 285, "秘め花", "前",
					{ { "白百合", Virgin() ? "手折られず" : "手折られて", Virgin() ? "純潔 あり" : FirstLine() },
						{ "契り", Times(g_rec.front), std::format("交わり {}回", g_rec.front) },
						{ "胎の種", d.sperm > 0 ? std::format("{}人分", d.sperm) : "なし", "体内の種" },
						{ "薄衣ごし", Times(g_rec.condom), std::format("避妊具 {}回", g_rec.condom) },
						{ "果て", Times(g_rec.climax), std::format("絶頂 {}回", g_rec.climax) },
						{ "茂み", Hair::g.cutDay < 0 ? "―" : Hair::kStage[Hair::Stage()], "下の毛" },
						{ "満ちたもの", d.fhuVag < 0.0f ? "―" : Womb::FhuWord(d.fhuVag, d.fhuMax), d.fhuVag < 0.0f ? "Fill Her Up なし" : std::format("{:.1f} / {:.0f}", d.fhuVag, d.fhuMax),
							d.fhuVag < 0.0f ? -1.0f : std::clamp(d.fhuVag / std::max(d.fhuMax, 0.1f), 0.0f, 1.0f) } });
				// 胎の熱: aphrodisiac, the ache, how ripe, the brand, and how many of the times were behind
				{
					const double left = (g_aphUntil - GameDays()) * 24.0 * 60.0;  // game minutes
					int ripe = d.state == 1 ? 5 : (d.state == 0 ? std::clamp(1 + static_cast<int>(d.daysIn / 3.0f), 1, 4) : (d.state == 2 ? 2 : 1));
					if (left > 0) ripe = std::min(5, ripe + 1);
					static const char* kRipe[] = { "遠い", "まだ先", "近づいて", "もうすぐ", "今まさに" };
					std::string stars = kRipe[std::clamp(ripe, 1, 5) - 1];
					const char* brand = g_bal.start <= 0.0 ? "なし" : (g_bal.dormant ? "眠っている" : "刻まれて");
					Stats(dl, s, 340 * s, 312 * s, 255, "胎の熱", "その他",
						{ { "媚薬", left > 0 ? "奥まで" : "なし", left > 0 ? std::format("残り {:.0f}分", left) : "" },
							{ "疼き", std::format("{:.0f}%", d.arousal), "", std::clamp(d.arousal / 100.0f, 0.0f, 1.0f) },
							{ "排卵しやすさ", stars, "" },
							{ "烙印", brand, "" },
							{ "うち後ろ", Times(g_rec.rear), std::format("交わりのうち {}回", g_rec.rear) } });
				}
				Circle(dl, s, kBud, 905, 585, 95, mouse, click);
				Stats(dl, s, 1022 * s, 506 * s, 240, "秘め蕾", "後ろ",
					{ { "蕾での契り", Times(g_rec.rear), std::format("{}回", g_rec.rear) },
						{ "蕾", GameDays() - g_rec.lastRear < 1.0 ? "ほころんで" : "慎ましく", "状態" },
						{ "秘めた小瓶", g_carry.where == 3 ? "一本" : "なし", "隠した物" },
						{ "叩かれた", Times(g_rec.spanked), std::format("{}回", g_rec.spanked) },
						{ "叩かれ癖", SensWord(g_rec.sensHip), std::format("{:.0f}", g_rec.sensHip), std::clamp(g_rec.sensHip / 100.0f, 0.0f, 1.0f) },
						{ "尻の跡", [] { const float l = Spank::Level(Spank::kButt); return std::string(l > 0.7f ? "真っ赤に腫れて" : l > 0.35f ? "赤く" : l > 0.02f ? "ほんのり" : "なし"); }(), "" },
						{ "満ちたもの", d.fhuAn < 0.0f ? "―" : Womb::FhuWord(d.fhuAn, d.fhuMax), d.fhuAn < 0.0f ? "Fill Her Up なし" : std::format("{:.1f} / {:.0f}", d.fhuAn, d.fhuMax),
							d.fhuAn < 0.0f ? -1.0f : std::clamp(d.fhuAn / std::max(d.fhuMax, 0.1f), 0.0f, 1.0f) } });
				Circle(dl, s, kThicket, 600, 645, 50, mouse, click);
			}
			// footer and the picture editor of the chosen circle
			KKMenu::AddRectFilled(dl, V2{ 30 * s, 672 * s }, V2{ 520 * s, 706 * s }, Cl(10, 6, 10, 0.7f));
			KKMenu::AddText(dl, 15 * s, V2{ 44 * s, 680 * s }, Cl(225, 215, 215, 1.0f), g_inner ? "Z：外へ戻る　　Esc：閉じる" : "Z：内観にて覗く　丸を押す：絵を替える　Esc：閉じる");
			if (g_sel >= 0 && !g_inner) {
				const float ex = vp.x - 420 * s, ey = 80 * s;
				Panel(dl, V2{ ex - 10 * s, ey - 8 * s }, V2{ vp.x - 20 * s, ey + (g_picking ? 420 : 230) * s });
				KKMenu::SetCursorScreenPos(V2{ ex, ey });
				KKMenu::Text(std::format("{} の絵：{}", kLabel[g_sel], g_pic[g_sel].file.empty() ? std::string("最初の絵") : U8(g_pic[g_sel].file)).c_str());
				if (KKMenu::Button("フォルダの絵から選ぶ")) g_picking = !g_picking;
				KKMenu::SameLine();
				if (KKMenu::Button("最初の絵に戻す")) {
					g_pic[g_sel] = Pic{};
					g_picDirty = true;
				}
				if (g_sel != kWomb) {  // 0.18.46: her own body, retaken - by the camera, or at any angle she likes
					const int part = g_sel;
					if (part != kBud) {
						if (KKMenu::Button("今の体を撮り直す（自動）")) SKSE::GetTaskInterface()->AddTask([part] { ShootOne(part); });
						KKMenu::SameLine();
					}
					if (KKMenu::Button("自由な角度で撮る")) SKSE::GetTaskInterface()->AddTask([part] { PhotoStart(2 + part); });
					const auto snap = (std::filesystem::path(BodyTex::UserDir()) / (L"auto_" + W(kKey[part]) + L".png")).wstring();
					if (BodyTex::Exists(snap)) {
						KKMenu::SameLine();
						if (KKMenu::Button("撮った絵を消す")) {
							BodyTex::Forget(snap);
							std::error_code ec;
							std::filesystem::remove(snap, ec);
						}
					}
				}
				KKMenu::PushItemWidth(260 * s);
				g_picDirty |= KKMenu::SliderFloat("左右", &g_pic[g_sel].x, -0.5f, 0.5f);
				g_picDirty |= KKMenu::SliderFloat("上下", &g_pic[g_sel].y, -0.5f, 0.5f);
				g_picDirty |= KKMenu::SliderFloat("拡大", &g_pic[g_sel].zoom, 0.5f, 4.0f);
				KKMenu::PopItemWidth();
				KKMenu::Text("絵の置き場所：ダウンロード\\BFH_体の画像");
				if (g_picking) {
					static std::vector<std::wstring> s_files;
					static int                       s_frame = 0;
					if ((s_frame++ % 120) == 0) s_files = BodyTex::List();
					if (s_files.empty()) KKMenu::Text("（フォルダに絵がありません）");
					for (auto& f : s_files) {
						if (KKMenu::Selectable(U8(f).c_str(), f == g_pic[g_sel].file)) {
							BodyTex::Forget((std::filesystem::path(BodyTex::UserDir()) / f).wstring());
							g_pic[g_sel] = Pic{ f };
							g_picDirty = true;
							g_picking = false;
						}
					}
				}
				if (g_picDirty && click) SavePics();
			}
			KKMenu::End();
		}

		// 0.18.44: each part of her as she is now - the camera goes to her face, her chest, her hips, and each is snapped (lips,
		// breasts, flower, thicket); a picture she chose herself still wins. The womb keeps its drawing (it is inside her).
		void ShootOne(int a_part)  // one part, the camera framing it
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !pc->Is3DLoaded() || a_part == kWomb || a_part == kBud) return;
			const bool wasOpen = g_win && g_win->load();
			if (wasOpen) Toggle();
			if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(false);
			const std::uint32_t mask = a_part == kLips ? 1u << (30 - 30) : a_part == kBreasts ? 1u << (32 - 30) : 1u << (49 - 30);
			Camera(pc, 3.2f, false, 0.0f, mask);
			const float cy = a_part == kLips ? 0.58f : a_part == kBreasts ? 0.5f : a_part == kThicket ? 0.42f : 0.56f;
			const float h = a_part == kLips ? 0.34f : a_part == kBreasts ? 0.62f : 0.40f;
			const auto  path = (std::filesystem::path(BodyTex::UserDir()) / (L"auto_" + W(kKey[a_part]) + L".png")).wstring();
			Later(2.0f, [path, cy, h] {
				const auto  vp = KKMenu::MainViewportSize();
				const float w = vp.x > 0 ? h * vp.y / vp.x : h * 0.5625f;
				QueueSnap(path, 0.5f - w * 0.5f, cy - h * 0.5f, 0.5f + w * 0.5f, cy + h * 0.5f);
			});
			Later(3.8f, [wasOpen] {
				if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(true);
				g_reloadSnaps = true;
				if (wasOpen && g_win && !g_win->load()) Toggle();
			});
		}
		void ShootParts()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !pc->Is3DLoaded()) return;
			const bool wasOpen = g_win && g_win->load();
			if (wasOpen) Toggle();
			if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(false);
			Notify("……今の体を、記録に写す");
			const auto dir = std::filesystem::path(BodyTex::UserDir());
			auto       sq = [](float cx, float cy, float h) {  // a square of height h (part of the screen) around cx, cy
                const auto  vp = KKMenu::MainViewportSize();
                const float w = vp.x > 0 ? h * vp.y / vp.x : h * 0.5625f;
                return std::array<float, 4>{ cx - w * 0.5f, cy - h * 0.5f, cx + w * 0.5f, cy + h * 0.5f };
			};
			Camera(pc, 3.0f, false, 0.0f, 1u << (30 - 30));  // face
			Later(1.9f, [dir, sq] { auto r = sq(0.5f, 0.58f, 0.34f); QueueSnap((dir / L"auto_lips.png").wstring(), r[0], r[1], r[2], r[3]); });
			Later(3.4f, [] { Camera(RE::PlayerCharacter::GetSingleton(), 3.0f, false, 0.0f, 1u << (32 - 30)); });  // chest
			Later(5.3f, [dir, sq] { auto r = sq(0.5f, 0.5f, 0.62f); QueueSnap((dir / L"auto_breasts.png").wstring(), r[0], r[1], r[2], r[3]); });
			Later(6.8f, [] { Camera(RE::PlayerCharacter::GetSingleton(), 3.4f, false, 0.0f, 1u << (49 - 30)); });  // hips
			Later(8.7f, [dir, sq] {
				auto r = sq(0.5f, 0.56f, 0.40f);
				QueueSnap((dir / L"auto_flower.png").wstring(), r[0], r[1], r[2], r[3]);
				auto t = sq(0.5f, 0.42f, 0.36f);
				QueueSnap((dir / L"auto_thicket.png").wstring(), t[0], t[1], t[2], t[3]);
			});
			Later(10.6f, [wasOpen] {
				if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(true);
				g_reloadSnaps = true;
				if (wasOpen && g_win && !g_win->load()) Toggle();
			});
		}
		void Toggle()
		{
			if (!g_win) return;
			const bool open = !g_win->load();
			open ? LiveOn() : LiveOff();
			if (open) {
				g_inner = false;
				g_sel = -1;
				g_picking = false;
			} else if (g_picDirty) {
				SavePics();
			}
			g_win->store(open);
		}

		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
	}

	// 0.18.53: her chronicle with each man, for the book's tabs (route, timeline, recollections, affinity): the firsts and
	// the big moments with the game day they happened, and running counts per man. Co-save 'CHRN' and 'MCNT'.
	namespace Chron
	{
		enum T : std::uint8_t { kMeet = 1, kFront, kAnal, kOral, kBreast, kInside, kConceive, kBirth, kMilk, kRaw, kPlug, kBelt, kBroke, kWarm, kPour, kHand, kThigh };
		struct Ev
		{
			RE::FormID    man = 0;
			float         day = 0.0f;
			std::uint8_t  type = 0;
			std::uint8_t  pad = 0;
			std::uint16_t n = 0;
		};
		struct Cnt
		{
			RE::FormID    id = 0;
			std::uint16_t scenes = 0, front = 0, anal = 0, oral = 0, inside = 0, milk = 0, breast = 0, pad = 0;
		};
		std::vector<Ev>          g_ev;
		std::array<Cnt, 96>      g_cnt{};
		RE::FormID               g_lastSeed = 0;  // whose seed went into her last (for the conception entry)
		std::uint8_t             g_lastHow = 0;   // and how: 1 the real thing, 2 a condom broke, 3 a bottle, 4 carried behind and moved, 5 bare because she asked
		std::vector<std::pair<RE::FormID, float>> g_lastIn;  // who came inside her, and when (for 純血の誇り)
		std::vector<std::pair<RE::FormID, std::uint8_t>> g_trait;  // child -> what he got from his father (1 剛力 2 俊敏 3 魔力 4 鍛冶の才 5 病に強い)
		void How(RE::FormID a_who, std::uint8_t a_how) { if (a_who) g_lastSeed = a_who, g_lastHow = a_how; }
		bool Has(RE::FormID a_man, std::uint8_t a_t)
		{
			for (auto& e : g_ev) if (e.man == a_man && e.type == a_t) return true;
			return false;
		}
		int Count(RE::FormID a_man, std::uint8_t a_t)
		{
			int n = 0;
			for (auto& e : g_ev) n += e.man == a_man && e.type == a_t;
			return n;
		}
		void Add(RE::FormID a_man, std::uint8_t a_t, std::uint16_t a_n = 0)
		{
			if (!a_man || a_man == 0x14) return;
			if (g_ev.size() >= 900) g_ev.erase(g_ev.begin());
			g_ev.push_back({ a_man, GameDays(), a_t, 0, a_n });
			Log("chron: {:08X} event {}", a_man, a_t);
		}
		void First(RE::FormID a_man, std::uint8_t a_t) { if (a_man && !Has(a_man, a_t)) Add(a_man, a_t); }
		Cnt* C(RE::FormID a_id, bool a_make = true)
		{
			if (!a_id) return nullptr;
			for (auto& c : g_cnt) if (c.id == a_id) return &c;
			if (!a_make) return nullptr;
			for (auto& c : g_cnt) if (!c.id) { c.id = a_id; return &c; }
			return nullptr;
		}
		void Inside(RE::FormID a_who)
		{
			g_lastSeed = a_who;
			First(a_who, kInside);
			Night::Inside(a_who);
			if (auto c = C(a_who)) ++c->inside;
			g_lastIn.push_back({ a_who, GameDays() });
			if (g_lastIn.size() > 64) g_lastIn.erase(g_lastIn.begin());
		}
		void Conceived()
		{
			if (g_lastSeed && g_lastSeed == g_spankRawWho.load() && g_spankSeeded && DaysNow() - g_spankRawAt < 3.0) {  // 0.18.54: spanked, made to come, taken bare - and it took
				g_spankRawWho = 0;
				SpankBredTitle();
			}
			if (g_lastSeed) {
				Add(g_lastSeed, kConceive);
				g_ev.back().pad = g_lastHow;
				Kin::OnConceive(g_lastSeed);
				Night::Conceived(g_lastSeed);
			}
		}
		void Seed(RE::FormID a_who) { g_lastSeed = a_who; g_lastHow = 3; First(a_who, kPour); g_spankRawWho = 0; g_spankSeeded = false; }
		const char* Title(std::uint8_t t)
		{
			switch (t) {
			case kMeet: return "はじめての逢瀬";
			case kFront: return "初めての夜";
			case kAnal: return "お尻の初めて";
			case kOral: return "唇で";
			case kBreast: return "胸で";
			case kInside: return "中に注がれて";
			case kConceive: return "受精";
			case kBirth: return "出産";
			case kMilk: return "母乳を飲ませる";
			case kRaw: return "生のまま";
			case kPlug: return "栓を抜かれて";
			case kBelt: return "貞操帯のまま";
			case kBroke: return "破れた夜";
			case kWarm: return "温めた種";
			case kPour: return "種の瓶";
			case kHand: return "手で";
			case kThigh: return "太ももで";
			default: return "？";
			}
		}
		const char* Line(std::uint8_t t)
		{
			switch (t) {
			case kMeet: return "はじめて、彼と肌を寄せ合った";
			case kFront: return "ためらいながら、はじめて体を重ねた";
			case kAnal: return "後ろを、はじめて彼に許した";
			case kOral: return "口いっぱいに、彼の熱を受け止めた";
			case kBreast: return "胸に顔を埋められて、甘く吸われた";
			case kInside: return "奥で、熱いものが弾けた";
			case kConceive: return "胎の奥で、ふたつがひとつに";
			case kBirth: return "彼の血を引く子が、生まれた";
			case kMilk: return "溢れる乳を、彼は残さず飲み干した";
			case kRaw: return "薄い膜を外して、そのまま受け入れた";
			case kPlug: return "栓を抜かれ、開いたままの後ろを見られた";
			case kBelt: return "鍵のかかった体のまま、彼に抱かれた";
			case kBroke: return "薄い膜が破れて、彼のものが中に";
			case kWarm: return "お尻で温めた彼の種を、前へ移した";
			case kPour: return "彼の種の瓶を、胎へ注いだ";
			case kHand: return "指で、彼を果てさせた";
			case kThigh: return "太ももで挟んで、彼を果てさせた";
			default: return "";
			}
		}
		// a game day as the book writes it: 第4紀201年 恵雨の月 3日
		std::string DateOf(float a_day)
		{
			static const char* kMonth[] = { "暁星の月", "薄明の月", "蒔種の月", "恵雨の月", "栽培の月", "真央の月", "南中の月", "収穫の月", "薪木の月", "降霜の月", "黄昏の月", "星霜の月" };
			static const int   kLen[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
			auto cal = RE::Calendar::GetSingleton();
			if (!cal) return {};
			int y = static_cast<int>(cal->GetYear()), mo = std::clamp(static_cast<int>(cal->GetMonth()), 0, 11), d = static_cast<int>(cal->GetDay());
			int back = std::max(0, static_cast<int>(GameDays() - a_day));
			while (back > 0) {
				if (back < d) { d -= back; break; }
				back -= d;
				if (--mo < 0) mo = 11, --y;
				d = kLen[mo];
			}
			return std::format("第4紀{}年 {}{}日", y, kMonth[mo], std::max(1, d));
		}
		void Reset() { g_ev.clear(); g_cnt = {}; g_lastSeed = 0; g_lastHow = 0; g_trait.clear(); }
		std::uint8_t TraitOf(RE::FormID a_kid) { for (auto& [k, t] : g_trait) if (k == a_kid) return t; return 0xFF; }
		// at birth: what the child takes from the father, by what the father is good at and his blood (45% of the time)
		std::uint8_t RollTrait(RE::FormID a_kid, RE::FormID a_father)
		{
			if (auto t = TraitOf(a_kid); t != 0xFF) return t;
			auto  f = RE::TESForm::LookupByID<RE::Actor>(a_father);
			auto  av = f ? f->AsActorValueOwner() : nullptr;
			float w[6]{ 0, 1, 1, 1, 0.3f, 0.5f };
			if (av) {
				w[1] += std::max({ av->GetBaseActorValue(RE::ActorValue::kTwoHanded), av->GetBaseActorValue(RE::ActorValue::kOneHanded), av->GetBaseActorValue(RE::ActorValue::kHeavyArmor) }) / 25.0f;
				w[2] += std::max({ av->GetBaseActorValue(RE::ActorValue::kSneak), av->GetBaseActorValue(RE::ActorValue::kArchery), av->GetBaseActorValue(RE::ActorValue::kLightArmor) }) / 25.0f;
				w[3] += std::max({ av->GetBaseActorValue(RE::ActorValue::kDestruction), av->GetBaseActorValue(RE::ActorValue::kConjuration), av->GetBaseActorValue(RE::ActorValue::kAlteration), av->GetBaseActorValue(RE::ActorValue::kRestoration) }) / 25.0f;
				w[4] += av->GetBaseActorValue(RE::ActorValue::kSmithing) / 20.0f;
			}
			const std::string r = f && f->GetRace() ? RaceName(f->GetRace()) : std::string();
			if (r == "オーク" || r == "ノルド") w[1] += 2.0f;
			if (r == "カジート" || r == "ボズマー") w[2] += 2.0f;
			if (r == "アルトマー" || r == "ブレトン" || r == "ダンマー") w[3] += 2.0f;
			if (r == "アルゴニアン" || r == "ノルド") w[5] += 1.5f;
			static std::mt19937 rng{ std::random_device{}() };
			std::uint8_t t = 0;
			if (std::uniform_real_distribution<float>(0, 1)(rng) < 0.45f) {
				float sum = 0;
				for (int i = 1; i < 6; ++i) sum += w[i];
				float x = std::uniform_real_distribution<float>(0, sum)(rng);
				for (int i = 1; i < 6; ++i) { if ((x -= w[i]) <= 0) { t = static_cast<std::uint8_t>(i); break; } }
				if (!t) t = 1;
			}
			g_trait.push_back({ a_kid, t });
			return t;
		}
		const char* TraitName(std::uint8_t t)
		{
			switch (t) { case 1: return "剛力"; case 2: return "俊敏"; case 3: return "魔力"; case 4: return "鍛冶の才"; case 5: return "病に強い"; default: return ""; }
		}
		// how the n-th child (1-based, in birth order) of this father came to be: the n-th conception with him
		std::uint8_t HowOf(RE::FormID a_father, int a_n)
		{
			int k = 0;
			for (auto& e : g_ev) if (e.man == a_father && e.type == kConceive && ++k == a_n) return e.pad;
			return 0;
		}
	}

	// 0.18.53: carried behind. What a man leaves in her from behind stays there; with a plug in (any worn armour named like
	// "Butt Plug" / 栓 / プラグ - e.g. dcc-buttplug) nothing runs out, and the longer it is kept, the warmer it gets. When the
	// plug comes out she chooses: into a vial, moved to the front (warm seed takes better), let out here, or let out in front
	// of him. The plug itself trains nothing. The co-save keeps it ('MREA').
	namespace Rear
	{
		struct Rec
		{
			RE::FormID owner = 0;
			float      ml = 0.0f;
			float      plugSince = -1.0f;  // game days, -1 = not plugged with something inside
			float      maxHours = 0.0f;    // longest she has kept it plugged in
			float      totalMl = 0.0f;     // all she has carried
			std::int32_t times = 0;        // how often she let it out after keeping it
			float      beltScenes = 0.0f;  // scenes she went into with a chastity belt on
			float      pad[3]{};
		};
		Rec  g_r;
		bool g_plugNow = false;
		bool g_scene = false;    // her OStim scene is on (OStim's undressing must not take the plug off)
		bool g_pulling = false;  // RearPull is taking it out
		float g_openUntil = 0.0f;  // real seconds: after the plug came out she stays open; he wants in
		float g_hours = 0.0f;  // of the plug just taken out
		float g_ml = 0.0f;
		RE::FormID g_owner = 0;
		std::atomic<bool>* g_win = nullptr;
		int  g_sel = 0;

		bool IsPlug(RE::TESForm* a_f)
		{
			auto arm = a_f ? a_f->As<RE::TESObjectARMO>() : nullptr;
			const char* n = arm ? arm->GetName() : nullptr;
			if (!n) return false;
			const std::string s = n;
			return s.find("Butt Plug") != std::string::npos || s.find("butt plug") != std::string::npos || s.find("Buttplug") != std::string::npos ||
			       s.find("プラグ") != std::string::npos || s.find("栓") != std::string::npos;
		}
		// 0.18.53: chastity belts (BFH_Belts.esp built from DD's meshes, or any worn armour named like one).
		// 1 = front locked, behind open; 2 = both locked.
		int BeltKind(RE::TESForm* a_f)
		{
			auto arm = a_f ? a_f->As<RE::TESObjectARMO>() : nullptr;
			const char* n = arm ? arm->GetName() : nullptr;
			if (!n) return 0;
			const std::string s = n;
			if (s.find("貞操帯") == std::string::npos && s.find("贞操带") == std::string::npos && s.find("Chastity") == std::string::npos && s.find("chastity") == std::string::npos) return 0;
			return (s.find("後ろ開き") != std::string::npos || s.find("Open") != std::string::npos || s.find("open") != std::string::npos || s.find("开放") != std::string::npos) ? 1 : 2;
		}
		std::atomic<int> g_beltNow{ 0 };
		int Belt()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			int k = 0;
			if (pc) {
				auto inv = pc->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
				for (auto& [obj, data] : inv) {
					if (data.second && data.second->IsWorn()) k = std::max(k, BeltKind(obj));
				}
			}
			g_beltNow = k;
			return k;
		}
		bool Plugged()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return false;
			auto inv = pc->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
			for (auto& [obj, data] : inv) {
				if (data.second && data.second->IsWorn() && IsPlug(obj)) return true;
			}
			return false;
		}
		std::string HisName(RE::FormID a_id)
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_id);
			return a && a->GetDisplayFullName() ? std::string(a->GetDisplayFullName()) : std::string("彼");
		}
		// a man finished in her from behind (bare)
		void Fill(RE::FormID a_who)
		{
			static std::mt19937 rng{ std::random_device{}() };
			const float add = std::uniform_real_distribution<float>(6.0f, 14.0f)(rng) * (Lact::Buffed(a_who) ? 1.3f : 1.0f);
			if (g_r.ml < 0.5f || a_who != g_r.owner) g_r.owner = a_who;  // his seed: the last one is the one it is named after
			g_r.ml = std::min(60.0f, g_r.ml + add);
			g_r.totalMl += add;
			if (g_r.plugSince < 0.0f && Plugged()) g_r.plugSince = GameDays();
			Log("rear: +{:.1f} ml from {:08X} (now {:.1f})", add, a_who, g_r.ml);
		}
		// after the scene: kept in by the plug (no running out)
		bool Hold()
		{
			if (g_r.ml < 0.5f || !Plugged()) return false;
			if (g_r.plugSince < 0.0f) g_r.plugSince = GameDays();
			Blush(15.0f);
			Notify("……栓が、中のものを全部閉じ込めている");
			return true;
		}
		void Open()
		{
			if (!g_win) return;
			g_sel = 0;
			g_win->store(true);
		}
		void Effect(float a_s, bool a_him)
		{
			static std::mt19937 rng{ std::random_device{}() };
			Face(13, 70, 20);
			Blush(20.0f + 25.0f * a_s);
			Womb::Pop("溢", Womb::Pluses(a_s >= 1.0f ? 3 : a_s >= 0.5f ? 2 : 1), Womb::Col(255, 245, 250, 1.0f));
			const std::string hrs = g_hours >= 1.0f ? std::format("{}時間ぶん", static_cast<int>(g_hours)) : std::string("溜めていたぶん");
			if (a_s >= 1.0f) {
				static const char* kT[] = { "♥ ごぽっ……とろぉ ♥", "♥ 溢れて、止まらない ♥", "♥ どろり、と ♥" };
				Womb::Push(kT[rng() % 3], "……" + hrs + "の熱が、栓のあとから一気に溢れ出す", Womb::Col(255, 120, 180, 1.0f));
			} else if (a_s >= 0.5f) {
				static const char* kT[] = { "♥ とろり ♥", "♥ ぬるっ…… ♥" };
				Womb::Push(kT[rng() % 2], "……栓を抜くと、温かいものが脚を伝っていく", Womb::Col(255, 150, 195, 1.0f));
			} else {
				Notify("……とろ、と少しだけ溢れた");
			}
			g_leakOwner = g_owner;
			if (!a_him) LeakStart(2, g_settings.leakSeconds * (0.6f + a_s));
		}
		// 0 into a vial, 1 to the front, 2 let it out here, 3 let it out in front of him
		void Do(int a_kind)
		{
			auto  pc = RE::PlayerCharacter::GetSingleton();
			const bool warm = g_hours >= 3.0f;
			const float s = std::clamp(g_ml / 30.0f + g_hours / 8.0f, 0.2f, 1.6f);
			switch (a_kind) {
			case 0: {
				g_virOverride = g_ml >= 20.0f ? g_settings.virility100 + 0.01f : g_ml >= 10.0f ? g_settings.virility50 + 0.01f : 0.1f;
				g_dnaToPlayer = true;
				Blush(15.0f);
				Notify("……お尻から、小瓶にとろりと移した");
				GiveDnaBF(g_owner);
				break;
			}
			case 1: {
				auto owner = RE::TESForm::LookupByID<RE::Actor>(g_owner);
				auto ctrl = BFController();
				const float bonus = warm ? 1.0f + std::min(0.5f, g_hours / 12.0f) : 1.0f;
				const float amount = std::clamp(g_ml / 20.0f, 0.3f, 1.0f) * bonus;
				if (owner && ctrl) {
					if (g_settings.naturalConception) {
						CallMethod(ctrl, "FWController", "AddSperm", nullptr, static_cast<RE::Actor*>(pc), owner, amount);
					} else if (static_cast<float>(std::random_device{}() % 100u) < 50.0f * amount) {
						CallMethod(ctrl, "FWController", "Impregnate", nullptr, static_cast<RE::Actor*>(pc), owner, static_cast<std::int32_t>(1));
					}
				}
				Blush(25.0f);
				Face(13, 60, 20);
				Womb::Pop("精", Womb::Pluses(amount >= 0.9f ? 3 : amount >= 0.5f ? 2 : 1), Womb::Col(255, 245, 250, 1.0f));
				if (warm) Chron::First(g_owner, Chron::kWarm);
				Chron::How(g_owner, 4);
				if (warm) Womb::Push("♥ 温まった種 ♥", "……" + std::to_string(static_cast<int>(g_hours)) + "時間、体の奥で温めた" + HisName(g_owner) + "の種を、前へ", Womb::Col(255, 130, 175, 1.0f));
				else Notify("……後ろに溜めていた" + HisName(g_owner) + "の種を、前へ移した");
				Log("rear: to the front {:.2f} (warm {})", amount, warm);
				break;
			}
			case 3: {
				static std::mt19937 rng{ std::random_device{}() };
				auto him = RE::TESForm::LookupByID<RE::Actor>(g_owner);
				static const char* kHe[] = { "「……全部、溜めてたのか。見せてみろ」", "「栓をしたまま歩いてたのか……俺のを」", "「出すところ、ちゃんと見ててやる」" };
				static const char* kShe[] = { "「……み、見ないで……っ」", "「あなたのが……出ちゃう……」", "「ずっと……入れてたの……」" };
				Notify(HisName(g_owner) + kHe[rng() % 3]);
				Later(1.5f, [s, him] {
					Notify(kShe[rng() % 3]);
					Effect(std::min(1.6f, s * 1.3f), true);
					Womb::Push("♥ 見られながら ♥", "……" + HisName(g_owner) + "の目の前で、彼の種が溢れていく", Womb::Col(255, 100, 165, 1.0f));
					g_leakOwner = g_owner;
					LeakStart(2, g_settings.leakSeconds * (0.8f + s));
					if (him) Camera(RE::PlayerCharacter::GetSingleton(), 5.0f, true, 0.0f);
				});
				break;
			}
			default: Effect(s, false); break;
			}
		}
		// the plug went in or came out
		void OnEquip(RE::FormID a_item, bool a_on)
		{
			if (BeltKind(RE::TESForm::LookupByID(a_item))) {  // OStim stripped the belt: it stays locked on
				if (!a_on && g_scene) {
					const RE::FormID it = a_item;
					Later(0.6f, [it] {
						if (auto f = RE::TESForm::LookupByID(it)) CallMethod(static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), "Actor", "EquipItem", nullptr, f, false, true);
					});
				}
				Belt();
				return;
			}
			if (!IsPlug(RE::TESForm::LookupByID(a_item))) return;
			if (a_on) {
				if (g_r.ml >= 0.5f) {
					if (g_leak.on && g_leak.kind == 2) LeakStop();
					if (g_r.plugSince < 0.0f) g_r.plugSince = GameDays();
					Blush(12.0f);
					Notify("栓をした。……中のものが、閉じ込められた");
				}
				return;
			}
			if (g_pulling || Plugged()) return;
			if (g_scene) {  // OStim stripped it: put it back, it comes out only when he (or she) pulls it
				const RE::FormID it = a_item;
				Later(0.6f, [it] {
					if (auto f = RE::TESForm::LookupByID(it)) CallMethod(static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), "Actor", "EquipItem", nullptr, f, false, true);
				});
				return;
			}
			if (g_r.ml < 0.5f) return;
			g_hours = g_r.plugSince >= 0.0f ? std::max(0.0f, (GameDays() - g_r.plugSince) * 24.0f) : 0.0f;
			g_ml = g_r.ml;
			g_owner = g_r.owner;
			g_r.maxHours = std::max(g_r.maxHours, g_hours);
			if (g_hours >= 0.5f) ++g_r.times;
			g_r.ml = 0.0f;
			g_r.plugSince = -1.0f;
			Log("rear: plug out after {:.1f} h, {:.1f} ml", g_hours, g_ml);
			if (g_win) Open(); else Do(2);
		}
		// unplugged, it runs out with the leak; when the leak is over, nothing is left
		void Tick()
		{
			if (g_r.ml < 0.5f) return;
			if (Plugged()) {
				if (g_r.plugSince < 0.0f) g_r.plugSince = GameDays();
				return;
			}
			if (g_leak.on) return;
			static float s_dry = 0.0f;
			const float now = RealSeconds();
			if (s_dry <= 0.0f) s_dry = now + 90.0f;  // the scene's own leak has a while to start
			if (now >= s_dry) {
				g_r.ml = 0.0f;
				g_r.plugSince = -1.0f;
				s_dry = 0.0f;
			}
		}
		void __stdcall Render()
		{
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			const float s = vp.y / 1080.0f;
			struct Row { std::string t; int kind; };
			std::vector<Row> rows;
			if (!g_settings.needVial || FindEmptyVial()) rows.push_back({ "小瓶に移す", 0 });
			rows.push_back({ g_hours >= 3.0f ? "前に移す（温まった種）" : "前に移す", 1 });
			rows.push_back({ "ここで出す", 2 });
			if (auto him = RE::TESForm::LookupByID<RE::Actor>(g_owner); him && !him->IsDead() && him->Is3DLoaded()) {
				if (auto pc = RE::PlayerCharacter::GetSingleton(); pc && pc->GetPosition().GetDistance(him->GetPosition()) < 1200.0f) {
					rows.push_back({ HisName(g_owner) + "に見せながら出す", 3 });
				}
			}
			const float rowH = 38.0f * s, w = 380.0f * s, head = 70.0f * s;
			const float h = head + rowH * static_cast<float>(rows.size()) + 14.0f * s;
			const KKMenu::ImVec2 pos{ vp.x * 0.5f - w * 0.5f, vp.y * 0.62f - h * 0.5f };
			KKMenu::SetNextWindowPos(pos);
			KKMenu::SetNextWindowSize(KKMenu::ImVec2{ w, h });
			if (!KKMenu::BeginFlags("##BFH_Rear", 431)) {
				KKMenu::End();
				return;
			}
			auto       dl = KKMenu::WindowDrawList();
			const auto mouse = KKMenu::MousePos();
			const bool click = KKMenu::MouseClicked();
			KKMenu::AddRectFilled(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(30, 8, 22, 0.9f));
			KKMenu::AddRect(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(255, 140, 190, 0.95f), 2.0f * s);
			KKMenu::AddText(dl, 21.0f * s, KKMenu::ImVec2{ pos.x + 16.0f * s, pos.y + 10.0f * s }, Womb::Col(255, 200, 225, 1.0f), "♥ 栓を抜いた。中のものを……");
			const std::string sub = std::format("{}の種　{}ml　{}", HisName(g_owner), static_cast<int>(g_ml), g_hours >= 1.0f ? std::format("{}時間", static_cast<int>(g_hours)) : std::string("少しのあいだ"));
			KKMenu::AddText(dl, 17.0f * s, KKMenu::ImVec2{ pos.x + 18.0f * s, pos.y + 40.0f * s }, Womb::Col(255, 215, 150, 1.0f), sub.c_str());
			const int n = static_cast<int>(rows.size());
			g_sel = std::clamp(g_sel, 0, n - 1);
			if (KKMenu::KeyPressed(516)) g_sel = (g_sel + 1) % n;
			if (KKMenu::KeyPressed(515)) g_sel = (g_sel + n - 1) % n;
			int chosen = -1;
			for (int r = 0; r < n; ++r) {
				const float y = pos.y + head + rowH * static_cast<float>(r);
				const bool  hov = mouse.x >= pos.x && mouse.x <= pos.x + w && mouse.y >= y && mouse.y < y + rowH;
				if (hov) g_sel = r;
				if (r == g_sel) KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ pos.x + 6.0f * s, y + 2.0f * s }, KKMenu::ImVec2{ pos.x + w - 6.0f * s, y + rowH - 2.0f * s }, Womb::Col(226, 84, 146, 0.85f));
				KKMenu::AddText(dl, 22.0f * s, KKMenu::ImVec2{ pos.x + 20.0f * s, y + 7.0f * s }, Womb::Col(255, 245, 250, 1.0f), rows[r].t.c_str());
				if (hov && click) chosen = r;
			}
			if (KKMenu::KeyPressed(525) || KKMenu::KeyPressed(615)) chosen = g_sel;
			const bool esc = KKMenu::KeyPressed(526);
			KKMenu::End();
			if (esc) chosen = -2;
			if (chosen != -1) {
				const int kind = chosen >= 0 ? rows[chosen].kind : 2;  // Esc: it just runs out here
				g_win->store(false);
				SKSE::GetTaskInterface()->AddTask([kind] { Do(kind); });
			}
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
		void Reset() { g_r = Rec{}; }
	}


	// ------------------------------------------------------------------ 0.18: after an OStim scene the controls sometimes stay off
	namespace Unstick
	{
		float g_endedAt = -1.0f;  // real seconds (poll clock) the player's thread ended
		float g_clock = 0.0f;
		int   g_stuck = 0;
		void  Ended() { g_endedAt = g_clock; g_stuck = 0; }
		void  Tick()
		{
			g_clock += 1.0f;
			if (g_endedAt < 0.0f || g_clock - g_endedAt > 30.0f) return;
			auto cm = RE::ControlMap::GetSingleton();
			auto ui = RE::UI::GetSingleton();
			if (!cm || (ui && ui->GameIsPaused()) || g_inserting || Cutin::g.active || Cutin::g_pending || g_holding) {
				g_stuck = 0;
				g_endedAt += 1.0f;  // 0.18.7: our own after-scene camera / insertion does not use up the watch window
				return;
			}
			// 0.18.7: from 3 s on, every 2 s until it is clean: the graph still synced / animation-driven, or the player left
			// restrained by the scene -> back to the default state (this is what blocks attacking and drawing a weapon)
			const float since = g_clock - g_endedAt;
			if (since >= 3.0f && static_cast<int>(since) % 2 == 1) {
				CallStatic("OActor", "IsInOStim", [](const RE::BSScript::Variable& v) {
					if (!v.IsBool() || v.GetBool()) {
						return;
					}
					SKSE::GetTaskInterface()->AddTask([] {
						auto pc = RE::PlayerCharacter::GetSingleton();
						if (!pc || pc->IsInCombat() || pc->IsOnMount() || pc->AsActorState()->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal) {
							return;  // sitting, lying, using furniture: animation-driven on purpose
						}
						bool synced = false, driven = false;
						pc->GetGraphVariableBool("bIsSynced", synced);
						pc->GetGraphVariableBool("bAnimationDriven", driven);
						if (synced || driven) {
							pc->NotifyAnimationGraph("IdleForceDefaultState");
							Log("unstick: graph still {} after the scene; reset to default state", synced ? "synced" : "animation-driven");
						}
						CallMethod(static_cast<RE::Actor*>(pc), "Actor", "SetRestrained", nullptr, false);
						CallMethod(static_cast<RE::Actor*>(pc), "Actor", "SetDontMove", nullptr, false);
					});
				}, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()));
			}
			if (cm->IsMovementControlsEnabled() && cm->IsFightingControlsEnabled() && cm->IsActivateControlsEnabled()) {
				g_stuck = 0;
				return;
			}
			if (++g_stuck >= 4) {
				CallStatic("OActor", "IsInOStim", [](const RE::BSScript::Variable& v) {
					if (v.IsBool() && !v.GetBool()) {
						CallStatic("Game", "EnablePlayerControls", nullptr, true, true, true, true, true, true, true, true, static_cast<std::int32_t>(0));
						Log("unstick: controls were still off after the scene; turned them back on");
					}
				}, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()));
				g_stuck = 0;
			}
		}
	}

	void BodyToggle() { Body::Toggle(); }
	void BodyCountCondom() { Body::CountCondom(); }

	// ------------------------------------------------------------------ 0.17: outfit guard — an NPC left naked for no reason gets dressed again
	namespace Guard
	{
		std::unordered_map<RE::FormID, float> g_since;  // real seconds naked
		float                                 g_clock = 0.0f;

		void Tick()
		{
			g_clock += 1.0f;
			if (!g_settings.outfitGuard || g_inserting) {
				return;
			}
			if (std::fmod(g_clock, 5.0f) != 0.0f) {
				return;
			}
			auto pl = RE::ProcessLists::GetSingleton();
			if (!pl) {
				return;
			}
			// anyone in a SexLab scene, or anyone near the player while she is in a scene, is never touched
			static RE::TESFaction* s_slAnim = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESFaction>(0x00E50F, "SexLab.esm");
			auto pc = RE::PlayerCharacter::GetSingleton();
			static bool s_pcBusy = false;
			CallStatic("OActor", "IsInOStim", [](const RE::BSScript::Variable& v) { s_pcBusy = v.IsBool() && v.GetBool(); }, static_cast<RE::Actor*>(pc));
			const bool pcBusy = s_pcBusy || g_inserting || (s_slAnim && pc && pc->IsInFaction(s_slAnim));
			std::unordered_map<RE::FormID, float> seen;
			for (auto& h : pl->highActorHandles) {
				auto a = h.get();
				if (!a || a->IsDead() || a->IsPlayerRef() || a->IsPlayerTeammate() || a->IsInCombat() || a->AsActorState()->IsSwimming() || a->GetOccupiedFurniture()) {
					continue;
				}
				if ((s_slAnim && a->IsInFaction(s_slAnim)) || (pcBusy && pc && a->GetPosition().GetDistance(pc->GetPosition()) < 3000.0f)) {
					continue;
				}
				auto base = a->GetActorBase();
				if (!base || !base->defaultOutfit || a->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody)) {
					continue;
				}
				bool dresses = false;  // only outfits that actually have something for the body
				for (auto f : base->defaultOutfit->outfitItems) {
					if (f && (f->GetFormType() == RE::FormType::LeveledItem || (f->As<RE::TESObjectARMO>() && f->As<RE::TESObjectARMO>()->HasPartOf(RE::BGSBipedObjectForm::BipedObjectSlot::kBody)))) {
						dresses = true;
						break;
					}
				}
				if (!dresses) {
					continue;
				}
				const auto id = a->GetFormID();
				const float since = g_since.contains(id) ? g_since[id] : g_clock;
				seen[id] = since;
				if (g_clock - since < 120.0f) {
					continue;
				}
				seen[id] = g_clock;  // try again in a minute if it did not take
				CallStatic(
					"OActor", "IsInOStim",
					[id](const RE::BSScript::Variable& v) {
						if (!v.IsBool() || v.GetBool()) {  // in a scene, or OStim did not answer: leave her be
							return;
						}
						SKSE::GetTaskInterface()->AddTask([id] {
							auto a = RE::TESForm::LookupByID<RE::Actor>(id);
							auto base = a ? a->GetActorBase() : nullptr;
							if (!a || !base || !base->defaultOutfit || a->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody)) {
								return;
							}
							CallMethod(a, "Actor", "SetOutfit", nullptr, base->defaultOutfit, false);
							Log("outfit guard: dressed {:08X} again", id);
						});
					},
					static_cast<RE::Actor*>(a.get()));
			}
			g_since = std::move(seen);
		}
	}

	// ------------------------------------------------------------------ 0.18.12: Celestine's look - outfit preset and a wig, chosen in the F1 menu
	// Her face comes from Eola (template traits), so her own hair can't be swapped without breaking the face: a wig (slot 31
	// armour from an installed wig pack) goes over it instead. Choices live in Data/SKSE/Plugins/BFHeredity/celestine_look.ini.
	namespace CelLook
	{
		struct Piece
		{
			const char* plugin;
			RE::FormID  id;
		};
		struct Preset
		{
			const char*        name;
			const char*        needs;  // plugin that has to be installed
			std::vector<Piece> pieces;
		};
		inline const std::vector<Preset>& Presets()
		{
			static const std::vector<Preset> k = {
				{ "元の法衣", "", {} },
				{ "魔女（帽子とローブ）", "ksws03.esp", { { "ksws03.esp", 0x808 }, { "ksws03.esp", 0x80A }, { "ksws03.esp", 0x80B }, { "ksws03.esp", 0x80D }, { "ksws03.esp", 0x811 } } },
				{ "神秘の魔術師", "[COCO] Mysterious Mage.esp",
					{ { "[COCO] Mysterious Mage.esp", 0x87B }, { "[COCO] Mysterious Mage.esp", 0x885 }, { "[COCO] Mysterious Mage.esp", 0x8A1 }, { "[COCO] Mysterious Mage.esp", 0x88F },
						{ "[COCO] Mysterious Mage.esp", 0x8B2 }, { "[COCO] Mysterious Mage.esp", 0x89F }, { "[COCO] Mysterious Mage.esp", 0x877 }, { "[COCO] Mysterious Mage.esp", 0x8B7 } } },
				{ "妖しい女巫", "[COCO] Witchiness.esp",
					{ { "[COCO] Witchiness.esp", 0x8F3 }, { "[COCO] Witchiness.esp", 0x8CB }, { "[COCO] Witchiness.esp", 0x8D7 }, { "[COCO] Witchiness.esp", 0x8CD },
						{ "[COCO] Witchiness.esp", 0x8D5 }, { "[COCO] Witchiness.esp", 0x8E6 }, { "[COCO] Witchiness.esp", 0x8ED }, { "[COCO] Witchiness.esp", 0x8CF },
						{ "[COCO] Witchiness.esp", 0x8E9 }, { "[COCO] Witchiness.esp", 0x8EB }, { "[COCO] Witchiness.esp", 0x942 } } },
				// 0.18.12: the user's pick - Plegian Dark Mage (bodystocking, undergarment, loincloth, greatcloak, heels, jewellery, crown)
				{ "闇の魔道士", "[Caenarvon] Plegian Dark Mage.esp",
					{ { "[Caenarvon] Plegian Dark Mage.esp", 0x80B }, { "[Caenarvon] Plegian Dark Mage.esp", 0x823 }, { "[Caenarvon] Plegian Dark Mage.esp", 0x828 },
						{ "[Caenarvon] Plegian Dark Mage.esp", 0x826 }, { "[Caenarvon] Plegian Dark Mage.esp", 0x827 }, { "[Caenarvon] Plegian Dark Mage.esp", 0x825 },
						{ "[Caenarvon] Plegian Dark Mage.esp", 0x824 }, { "[Caenarvon] Plegian Dark Mage.esp", 0x829 }, { "[Caenarvon] Plegian Dark Mage.esp", 0x82A } } },
			};
			return k;
		}
		inline const char* kWigPlugins[] = { "[Caenarvon] Plegian Dark Mage.esp", "lilyrim takuya hair.esp", "Tullius WigPack.esp", "[COCO] Mysterious Mage.esp" };

		std::atomic_int g_preset{ 4 };  // 0.18.12: default = 闇の魔道士 (until the menu saves another choice)
		std::atomic_int g_wig{ -1 };   // index into Wigs(), -1 = her own hair
		std::atomic_int g_rev{ 1 };    // bumped on every change from the menu
		int             g_applied = 0; // the revision on her now
		RE::FormID      g_appliedRef = 0;
		std::string     g_wigKey = "[Caenarvon] Plegian Dark Mage.esp|82E";  // "plugin|hex" as saved (default: its own hair)

		struct Wig
		{
			RE::FormID  id;
			std::string name, key;
		};
		inline std::mutex       g_wigLock;
		inline std::vector<Wig> g_wigs;  // filled once on the game thread
		void BuildWigs()
		{
			std::scoped_lock l(g_wigLock);
			if (!g_wigs.empty()) {
				return;
			}
			auto dh = RE::TESDataHandler::GetSingleton();
			for (auto a : dh->GetFormArray<RE::TESObjectARMO>()) {
				auto file = a ? a->GetFile(0) : nullptr;
				if (!file || !a->HasPartOf(RE::BGSBipedObjectForm::BipedObjectSlot::kHair)) {
					continue;
				}
				const std::string fn(file->GetFilename());
				if (std::find_if(std::begin(kWigPlugins), std::end(kWigPlugins), [&](const char* p) { return fn == p; }) == std::end(kWigPlugins)) {
					continue;
				}
				const char* n = a->GetFullName();
				g_wigs.push_back({ a->GetFormID(), n && *n ? n : std::format("{:06X}", a->GetLocalFormID()), std::format("{}|{:X}", fn, a->GetLocalFormID()) });
			}
			Log("celestine look: {} wigs found", g_wigs.size());
		}
		std::filesystem::path File() { return std::filesystem::current_path() / L"Data" / L"SKSE" / L"Plugins" / L"BFHeredity" / L"celestine_look.ini"; }
		void Load()
		{
			std::ifstream f(File());
			std::string   line;
			while (std::getline(f, line)) {
				if (line.rfind("preset=", 0) == 0) g_preset = std::atoi(line.c_str() + 7);
				if (line.rfind("wig=", 0) == 0) g_wigKey = line.substr(4);
			}
			BuildWigs();
			std::scoped_lock l(g_wigLock);
			g_wig = -1;
			for (int i = 0; i < static_cast<int>(g_wigs.size()); ++i) {
				if (g_wigs[i].key == g_wigKey) g_wig = i;
			}
		}
		void Save()
		{
			std::error_code ec;
			std::filesystem::create_directories(File().parent_path(), ec);
			std::ofstream f(File(), std::ios::trunc);
			std::scoped_lock l(g_wigLock);
			const int w = g_wig.load();
			f << "preset=" << g_preset.load() << "\nwig=" << (w >= 0 && w < static_cast<int>(g_wigs.size()) ? g_wigs[w].key : std::string()) << "\n";
		}

		// game thread: dress her as chosen
		void Apply(RE::Actor* a)
		{
			auto base = a ? a->GetActorBase() : nullptr;
			if (!base) {
				return;
			}
			auto  dh = RE::TESDataHandler::GetSingleton();
			auto  em = RE::ActorEquipManager::GetSingleton();
			const auto& ps = Presets();
			const int   pi = std::clamp(g_preset.load(), 0, static_cast<int>(ps.size()) - 1);
			std::vector<RE::TESObjectARMO*> want;
			if (pi > 0 && dh->LookupModByName(ps[pi].needs)) {
				for (auto& pc : ps[pi].pieces) {
					if (auto arm = dh->LookupForm<RE::TESObjectARMO>(pc.id, pc.plugin)) {
						want.push_back(arm);
					}
				}
			}
			RE::TESObjectARMO* wig = nullptr;
			{
				std::scoped_lock l(g_wigLock);
				const int w = g_wig.load();
				if (w >= 0 && w < static_cast<int>(g_wigs.size())) {
					wig = RE::TESForm::LookupByID<RE::TESObjectARMO>(g_wigs[w].id);
				}
			}
			if (wig) {
				want.push_back(wig);
			}
			// 0.18.14: no runtime outfit form any more (a form made at run time as her default outfit is a likely cause of the
			// freeze seen right after she appeared). Her own outfit stays; what we put on simply replaces it, and Tick() puts it
			// back when the game re-dresses her.
			static RE::BGSOutfit* s_orig = base->defaultOutfit;
			// take off what doesn't belong, put on what does
			auto inv = a->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
			for (auto& [obj, data] : inv) {
				auto arm = obj->As<RE::TESObjectARMO>();
				if (!arm || std::find(want.begin(), want.end(), arm) != want.end()) {
					continue;
				}
				const bool fromOutfit = s_orig && std::find(s_orig->outfitItems.begin(), s_orig->outfitItems.end(), arm) != s_orig->outfitItems.end();
				const bool ours = std::any_of(ps.begin(), ps.end(), [arm](const Preset& p) {
					return std::any_of(p.pieces.begin(), p.pieces.end(), [arm](const Piece& x) {
						auto f = RE::TESDataHandler::GetSingleton()->LookupForm(x.id, x.plugin);
						return f == arm;
					});
				}) || arm->HasPartOf(RE::BGSBipedObjectForm::BipedObjectSlot::kHair);
				if ((pi > 0 && fromOutfit) || ours) {
					if (data.second && data.second->IsWorn()) {
						em->UnequipObject(a, arm, nullptr, 1, nullptr, true, false, false, true);
					}
					a->RemoveItem(arm, data.first, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
				}
			}
			if (pi == 0 && s_orig) {
				for (auto f : s_orig->outfitItems) {
					if (auto arm = f ? f->As<RE::TESObjectARMO>() : nullptr) {
						if (CountOf(a, arm) <= 0) a->AddObjectToContainer(arm, nullptr, 1, nullptr);
						em->EquipObject(a, arm, nullptr, 1, nullptr, true, false, false, false);
					}
				}
			}
			for (auto arm : want) {
				if (CountOf(a, arm) <= 0) {
					a->AddObjectToContainer(arm, nullptr, 1, nullptr);
				}
				em->EquipObject(a, arm, nullptr, 1, nullptr, true, false, false, false);  // queued: one 3D rebuild, not one per piece
			}
			Log("celestine look: preset {} ({} pieces), wig {}", pi, want.size(), wig ? wig->GetFullName() : "none");
		}
		void Tick()
		{
			static bool s_loaded = false;
			if (!s_loaded) {
				s_loaded = true;
				Load();
			}
			auto a = FindLoaded(Own(PoolData::kCelestine));
			if (!a || !a->Is3DLoaded() || a->IsDead()) {
				return;
			}
			const int rev = g_rev.load();
			if (g_applied == rev && g_appliedRef == a->GetFormID()) {
				static float s_next = 0.0f;
				const float  now = static_cast<float>(RE::GetDurationOfApplicationRunTime()) / 1000.0f;
				if (now < s_next || g_preset.load() <= 0) {
					return;
				}
				s_next = now + 10.0f;
				auto body = a->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody);
				const auto& ps = Presets();
				const int   pi = std::clamp(g_preset.load(), 0, static_cast<int>(ps.size()) - 1);
				const bool  ours = body && std::any_of(ps[pi].pieces.begin(), ps[pi].pieces.end(), [body](const Piece& x) {
                    return RE::TESDataHandler::GetSingleton()->LookupForm(x.id, x.plugin) == body;
                });
				if (ours || !body) {
					return;  // still dressed as chosen (or this preset has no body piece)
				}
			}
			g_applied = rev;
			g_appliedRef = a->GetFormID();
			Apply(a);
		}
		void Reset() { g_applied = 0; g_appliedRef = 0; }

		// F1 menu (render thread)
		void __stdcall Menu()
		{
			const auto& ps = Presets();
			KKMenu::SeparatorText("服");
			for (int i = 0; i < static_cast<int>(ps.size()); ++i) {
				const bool have = !*ps[i].needs || RE::TESDataHandler::GetSingleton()->LookupModByName(ps[i].needs);
				const std::string label = std::string(g_preset.load() == i ? "● " : "　") + ps[i].name + (have ? "" : "（mod なし）");
				if (KKMenu::Button(label.c_str()) && have) {
					g_preset = i;
					++g_rev;
					Save();
				}
			}
			KKMenu::SeparatorText("髪（かつら）");
			std::string cur = "自分の髪";
			int         n = 0;
			{
				std::scoped_lock l(g_wigLock);
				n = static_cast<int>(g_wigs.size());
				const int w = g_wig.load();
				if (w >= 0 && w < n) cur = g_wigs[w].name;
			}
			KKMenu::Text(("いま：" + cur).c_str());
			if (KKMenu::Button("◀ 前の髪")) {
				g_wig = g_wig.load() <= -1 ? n - 1 : g_wig.load() - 1;
				++g_rev;
				Save();
			}
			KKMenu::SameLine();
			if (KKMenu::Button("次の髪 ▶")) {
				g_wig = g_wig.load() >= n - 1 ? -1 : g_wig.load() + 1;
				++g_rev;
				Save();
			}
			KKMenu::SameLine();
			if (KKMenu::Button("自分の髪に戻す")) {
				g_wig = -1;
				++g_rev;
				Save();
			}
			KKMenu::TextWrapped("セレスティーヌが近くにいると、すぐに着替えます（隠れ家で F1 を開いたまま選ぶと見比べられます）。");
			KKMenu::SeparatorText("隠れ家の入口");
			if (KKMenu::Button("落とし戸を、いま立っている場所に移す（ミッデン内）")) {
				SKSE::GetTaskInterface()->AddTask([] { Hideout::PlaceHatchHere(); });
			}
		}
	}

	// ------------------------------------------------------------------ 0.18.9: Fill Her Up and condoms
	// Fill Her Up fills her at every climax, condom or not. While she is in a scene (OStim or SexLab) and every man close to her
	// wears a condom, whatever Fill Her Up adds to her vaginal / anal pool is absorbed straight back (quietly, no leaking).
	namespace FhuCondom
	{
		float g_base[2] = { -1.0f, -1.0f };  // last seen vaginal / anal amount
		float g_sceneUntil = -1.0f;          // real seconds: in a scene, or just after one (Fill Her Up inflates at the end too)
		bool  g_asking = false;

		bool InScene(RE::PlayerCharacter* pc)
		{
			if (Body::g_sceneFlags.load() != 0) {
				return true;
			}
			auto f = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESFaction>(0x00E50F, "SexLab.esm");  // SexLabAnimatingFaction
			return f && pc->IsInFaction(f);
		}
		// 1 = every man within reach wears a condom, 0 = someone doesn't (or no man), checked on loaded actors
		bool AllSheathed(RE::PlayerCharacter* pc)
		{
			int men = 0, bare = 0;
			if (auto pl = RE::ProcessLists::GetSingleton()) {
				for (auto& h : pl->highActorHandles) {
					auto a = h.get();
					auto b = a ? a->GetActorBase() : nullptr;
					if (!a || !b || b->GetSex() != RE::SEX::kMale || a->IsDead() || a->GetPosition().GetDistance(pc->GetPosition()) > 160.0f) {
						continue;
					}
					++men;
					bool sheathed = false;
					auto inv = a->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
					for (auto& [obj, data] : inv) {
						if (data.second && data.second->IsWorn() && IsCondom(obj)) {
							sheathed = true;
							break;
						}
					}
					bare += sheathed ? 0 : 1;
				}
			}
			return men > 0 && bare == 0;
		}
		void Tick()
		{
			if (g_asking || !RE::TESDataHandler::GetSingleton()->LookupModByName("sr_FillHerUp.esp")) {
				return;
			}
			auto pc = RE::PlayerCharacter::GetSingleton();
			const float now = RealSeconds();
			if (InScene(pc)) {
				g_sceneUntil = now + 15.0f;
			}
			static int s_n = 0;
			if (now >= g_sceneUntil && (++s_n % 2) != 0) {
				return;  // 0.18.10: outside scenes, every 2 s is enough for the HUD
			}
			const bool watch = g_settings.fhuCondom && now < g_sceneUntil && now - g_fhuOwnAt > 12.0f && AllSheathed(pc);
			g_asking = true;
			CallStatic("StorageUtil", "GetFloatValue", [watch](const RE::BSScript::Variable& v0) {
				const float vag = v0.IsFloat() ? v0.GetFloat() : 0.0f;
				CallStatic("StorageUtil", "GetFloatValue", [watch, vag](const RE::BSScript::Variable& v1) {
					g_asking = false;
					const float an = v1.IsFloat() ? v1.GetFloat() : 0.0f;
					const float now2[2] = { vag, an };
					{  // 0.18.10: the HUD and 体の記録 show how full she is
						std::scoped_lock l(Womb::g_lock);
						Womb::g_data.fhuVag = vag;
						Womb::g_data.fhuAn = an;
					}
					for (int i = 0; i < 2; ++i) {
						const float before = g_base[i];
						g_base[i] = now2[i];
						if (!watch || before < 0.0f || now2[i] - before < 0.02f) {
							continue;
						}
						const float extra = now2[i] - before;
						auto me = RE::PlayerCharacter::GetSingleton();
						RunModEvent("SR_AbsorbEvent", { PushForm(me), PushInt(i == 0 ? 1 : 2), PushFloat(extra), PushInt(1), PushString("") });
						g_base[i] = before;  // it goes back to where it was
						Log("Fill Her Up: he wore a condom - {:.2f} taken back out of the {} pool", extra, i == 0 ? "vaginal" : "anal");
					}
				}, static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("sr.inflater.cum.anal"), 0.0f);
			}, static_cast<RE::TESForm*>(pc), std::string("sr.inflater.cum.vaginal"), 0.0f);
		}
	}

	// ------------------------------------------------------------------ 0.18.6: quest markers
	// Every BFH quest carries fixed "role" aliases (BFHeredity.esp, ALST 0..3); objectives point at them (QSTA).
	// Here the roles are filled with ForceRefIntoAlias: vanilla NPCs found by their base, our own NPCs wherever they were placed.
	namespace Markers
	{
		enum Kind : std::uint8_t { kNone, kBase, kOwn, kRef, kChief, kBorak, kHatch, kNote };
		struct Role
		{
			Kind       kind = kNone;
			RE::FormID id = 0;
			RE::FormID alt = 0;  // vanilla base used while the first is nowhere (e.g. the innkeeper she waits by)
		};
		struct QM
		{
			std::uint32_t quest;
			Role          roles[4];
		};
		constexpr Role Cel{ kOwn, PoolData::kCelestine };
		constexpr Role Lys{ kOwn, PoolData::kLysia };
		constexpr Role Hamal{ kBase, 0x0001E765 };
		constexpr Role Faralda{ kBase, 0x0001C197 };
		constexpr Role Urag{ kBase, 0x0001C193 };
		const QM kQuests[] = {
			{ PoolData::kBalQuest, { Hamal, { kBase, 0x000A733B }, { kBase, 0x0001335B } } },
			{ PoolData::kPactQuest, { { kChief }, { kBorak }, Hamal, { kOwn, PoolData::kPactEira } } },
			{ PoolData::kNightQuest, { { kBorak } } },
			{ PoolData::kCelQuest, { Cel } },
			{ PoolData::kCel2Quest, { Cel, Urag } },
			{ PoolData::kCel3Quest, { Cel, { kBase, 0x0001E7D5 }, Faralda } },
			{ PoolData::kCel4Quest, { Cel, { kBase, 0x0001C186 } } },
			{ PoolData::kCel5Quest, { Cel } },
			{ PoolData::kCel6Quest, { Cel } },
			{ PoolData::kCel7Quest, { Cel } },
			{ PoolData::kDib1Quest, { { kRef, 0x00107D8F }, Lys } },
			{ PoolData::kShelfQuest, { Cel } },
			{ PoolData::kCel8Quest, { Cel, { kBase, 0x00013BBD }, { kBase, 0x00013BBC }, Faralda } },
			{ PoolData::kCel9Quest, { Cel, { kBase, 0x00021601 } } },
			{ PoolData::kCel10Quest, { Cel, { kBase, 0x000133BB } } },
			{ PoolData::kCel11Quest, { Cel, { kBase, 0x0001327E } } },
			{ PoolData::kCel12Quest, { Cel, Urag } },
			{ PoolData::kDib2Quest, { Lys } },
			{ PoolData::kDib3Quest, { Lys, { kOwn, PoolData::kBard, 0x00013266 }, { kOwn, PoolData::kSmith, 0x00013365 }, { kOwn, PoolData::kMerc, 0x00013655 } } },
			{ PoolData::kThicketQuest, { { kOwn, PoolData::kBard }, Lys, Cel } },
			{ PoolData::kCel13Quest, { Cel } },
			{ PoolData::kDib4Quest, { Lys } },
			{ PoolData::kHideoutQuest, { { kRef, 0x000CE735 }, { kHatch }, { kNote } } },  // 0.18.14: the forge, the hatch, the note
		};

		std::unordered_map<RE::FormID, RE::ObjectRefHandle> g_byBase;  // base -> best reference seen
		float                                                g_lastScan = -1000.0f;

		bool Good(RE::Actor* a) { return a && !a->IsDeleted() && !a->IsDead() && !a->IsDisabled(); }
		RE::Actor* Cached(RE::FormID a_base)
		{
			if (auto it = g_byBase.find(a_base); it != g_byBase.end()) {
				auto r = it->second.get();
				auto a = r ? r->As<RE::Actor>() : nullptr;
				if (Good(a) && a->GetActorBase() && a->GetActorBase()->GetFormID() == a_base) {
					return a;
				}
			}
			return nullptr;
		}
		// one walk over every form: persistent NPCs and everything PlaceAtMe made are all there
		void Scan(const std::vector<RE::FormID>& a_want)
		{
			if (a_want.empty()) {
				return;
			}
			auto [map, lock] = RE::TESForm::GetAllForms();
			if (!map) {
				return;
			}
			RE::BSReadLockGuard guard{ lock.get() };
			for (auto& [id, form] : *map) {
				if (!form || form->GetFormType() != RE::FormType::ActorCharacter) {
					continue;
				}
				auto a = static_cast<RE::Actor*>(form);
				auto base = a->GetActorBase();
				if (!base || !Good(a)) {
					continue;
				}
				const auto b = base->GetFormID();
				if (std::find(a_want.begin(), a_want.end(), b) == a_want.end()) {
					continue;
				}
				auto& slot = g_byBase[b];
				auto  cur = slot.get();
				if (!cur || !Good(cur->As<RE::Actor>()) || (a->Is3DLoaded() && !cur->Is3DLoaded())) {
					slot = a->GetHandle();
				}
			}
		}
		RE::TESObjectREFR* Resolve(const Role& r, std::vector<RE::FormID>& a_missing)
		{
			auto byBase = [&](RE::FormID b) -> RE::TESObjectREFR* {
				if (!b) {
					return nullptr;
				}
				if (auto a = FindLoaded(b); Good(a)) {
					g_byBase[b] = a->GetHandle();
					return a;
				}
				if (auto a = Cached(b)) {
					return a;
				}
				a_missing.push_back(b);
				return nullptr;
			};
			switch (r.kind) {
			case kBase:
				return byBase(r.id);
			case kOwn:
				if (auto x = byBase(Own(r.id))) {
					return x;
				}
				return byBase(r.alt);
			case kRef:
				return RE::TESForm::LookupByID<RE::TESObjectREFR>(r.id);
			case kChief:
				return GorekOrKeep();
			case kHatch:
				return Hideout::Hatch();
			case kNote:
				return Hideout::NoteRef();
			case kBorak:
				if (auto b = g_pact.borak ? RE::TESForm::LookupByID<RE::Actor>(g_pact.borak) : nullptr; Good(b)) {
					return b;
				}
				return byBase(Own(PoolData::kPactBorak));
			default:
				return nullptr;
			}
		}
		void Tick()
		{
			static float s_next = 0.0f;
			const float  real = static_cast<float>(RE::GetDurationOfApplicationRunTime()) / 1000.0f;
			if (real < s_next) {
				return;
			}
			s_next = real + 3.0f;
			std::vector<RE::FormID> missing;
			for (auto& qm : kQuests) {
				auto q = QuestOf(qm.quest);
				if (!q || !q->IsRunning() || q->IsCompleted()) {
					continue;
				}
				for (std::uint32_t i = 0; i < 4; ++i) {
					const auto& role = qm.roles[i];
					if (role.kind == kNone) {
						continue;
					}
					auto want = Resolve(role, missing);
					if (!want) {
						continue;
					}
					auto have = q->GetAliasedRef(i).get();
					if (have.get() != want) {
						q->ForceRefIntoAlias(i, want);
					}
				}
			}
			if (!missing.empty() && real - g_lastScan > 30.0f) {
				g_lastScan = real;
				Scan(missing);
			}
		}
	}

	namespace Stash { void Tick(); void Reset(); void Load(); }
	// 0.18.17: the ways to ask open as she goes: polite first, bolder once she has done it a few times (or Celestine has asked for it)
	void AskTierTick()
	{
		auto t = RE::TESForm::LookupByID<RE::TESGlobal>(Own(PoolData::kAskTier));
		auto c = RE::TESForm::LookupByID<RE::TESGlobal>(Own(PoolData::kCollectCount));
		if (!t) {
			return;
		}
		const int n = c ? static_cast<int>(c->value) : 0;
		int       tier = 0;
		if (!g_settings.askGradual) {
			tier = 4;
		} else {
			if (n >= 1 || StageOf(PoolData::kCelQuest) >= 10) tier = 1;
			if (n >= 2 || StageOf(PoolData::kCel2Quest) >= 10) tier = 2;
			if (n >= 4 || StageOf(PoolData::kCel4Quest) >= 10) tier = 3;
			if (n >= 7 || StageOf(PoolData::kCel6Quest) >= 10) tier = 4;
		}
		if (static_cast<int>(t->value) != tier) {
			static const char* kOpen[] = { "", "", "……少し、大胆な頼み方もできそうな気がする", "……下着や踊りで、男の気を引く頼み方を覚えた", "……もう、どんな頼み方でもできる" };
			if (tier > static_cast<int>(t->value) && tier >= 2 && static_cast<int>(t->value) > 0) {
				Notify(kOpen[tier]);
			}
			Log("ask tier {} -> {} (collected {})", static_cast<int>(t->value), tier, n);
			t->value = static_cast<float>(tier);
		}
	}
	void Poll()
	{
		if (g_ready) {
			CheckHeldCondoms();
			CheckOvulation();
			CheckGentleDrug();
			CheckEggs();
			CheckBal();
			CheckPact();
			CheckNight();
			CheckCelestine();
			CheckCelestine2();
			CheckCelestine3();
			CheckDibella();
			CheckCelestine810();
			CarrierTick();
			CheckDibella3();
			CheckDibella4();
			Hair::Tick();
			Spank::Tick();
			Oil::Tick();
			{
				static int s_n = 0;
				if (++s_n % 10 == 0) SpTitle::Tick();
				if (s_n % 5 == 0) Kept::Tick();
				if (s_n % 3 == 0) Arena::Tick();
			}
			Lact::Tick();
			Bite::Tick();
			Sweat::Life();
			Allure::Tick();
			Sfx::Tick();
			Guard::Tick();
			Body::Tick();
			Rear::Tick();
			Kin::Tick();
			Unstick::Tick();
			Markers::Tick();
			FhuCondom::Tick();
			CelLook::Tick();
			Stash::Tick();
			if (auto vf = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kVirginFaction))) {  // 0.18.18: men's lines know it
				auto pc2 = RE::PlayerCharacter::GetSingleton();
				const bool v = Body::Virgin();
				if (v != pc2->IsInFaction(vf)) {
					CallMethod(pc2, "Actor", v ? "AddToFaction" : "RemoveFromFaction", nullptr, vf);
				}
			}
			if (auto f = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kNoPantiesFaction))) {
				auto pc = RE::PlayerCharacter::GetSingleton();
				const bool bare = !WearsPanties();
				if (bare != pc->IsInFaction(f)) {
					CallMethod(pc, "Actor", bare ? "AddToFaction" : "RemoveFromFaction", nullptr, f);
				}
			}
			UpdateWomb();
			CheckMood();
			UpdateFetus();
		}
		if (!g_ready || g_slots.empty()) {
			return;
		}
		const auto tick = ++g_tick;
		// a copy that is still free but now has an actor in the world = a new child
		bool any = false;
		if (auto pl = RE::ProcessLists::GetSingleton()) {
			for (auto& h : pl->highActorHandles) {
				auto a = h.get();
				if (!a) {
					continue;
				}
				auto base = a->GetActorBase();
				auto it = base ? g_slotByBase.find(base->GetFormID()) : g_slotByBase.end();
				if (it == g_slotByBase.end()) {
					continue;
				}
				if (a->GetFormID() == g_previewRef) {
					continue;
				}
				const auto nm = a->GetDisplayFullName();
				const auto avo = a->AsActorValueOwner();
				if ((nm && std::string_view(nm) == kPreviewName) || (avo && avo->GetBaseActorValue(RE::ActorValue::kVariable10) == kPreviewMark)) {
					CallMethod(static_cast<RE::TESObjectREFR*>(a.get()), "ObjectReference", "Disable", nullptr, false);
					CallMethod(static_cast<RE::TESObjectREFR*>(a.get()), "ObjectReference", "Delete", nullptr);
					continue;  // a try-on child left in a save: remove it, never take it for a birth
				}
				auto& s = g_slots[it->second];
				if (s.state == State::kFree) {
					s.state = State::kBorn;
					s.actor = a->GetFormID();
					s.seed = std::random_device{}() ^ (s.actor * 2654435761u);
					s.bornAt = static_cast<float>(tick);
					any = true;
					Log("new child {:08X} on copy {:08X}", s.actor, s.base);
					if (Birth::Active() && a->IsChild()) KidReveal::Hide(s.actor);  // 0.18.65: it comes out of her first
					else if (Babies::Count() > 0) s.hatched = true;  // a baby she carried has grown into a child
				}
			}
		}
		if (any) {
			if (BirthPrep::Armed()) BirthPrep::Apply();  // 0.18.64: twins: the next child must get the next copy, in every list
			else RefreshRaceLists();  // the next birth must not land on the same copy
		}
		if (tick % 10 == 0) Babies::Refresh();
		for (auto& sl : g_slots) {  // 0.18.65: children whose parents were never read (before this version): once more
			if (sl.state == State::kApplied && !sl.father && sl.actor && !sl.retried && sl.actor != g_previewRef) {
				sl.retried = true;
				sl.state = State::kBorn;
				sl.asks = 0;
				Log("child {:08X}: its parents were never read, asking again", sl.actor);
			}
		}
		BirthPrep::Tick();
		KidReveal::Tick(Birth::Active());
		if (tick % 10 == 7) KidReveal::Rescue();
		if (tick % 5 == 0) ChildNames::Tick();
		if (tick % 5 == 2) KidParty::Tick();
		if (tick % 5 == 3) KidDeath::Tick();
		Intim::Tick();
		for (int i = 0; i < static_cast<int>(g_slots.size()); ++i) {
			if (g_slots[i].state == State::kBorn) {
				ReadParents(i);
			}
		}
		if (!g_pendingDna.empty() && !g_dnaBusy) {
			auto ui = RE::UI::GetSingleton();
			if (ui && !ui->GameIsPaused() && !ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME) && !ui->IsMenuOpen(RE::FavoritesMenu::MENU_NAME)) {
				auto item = g_pendingDna.front();
				g_pendingDna.pop_front();
				bool go = true;
				if (auto f = g_shelfPour.find(item); f != g_shelfPour.end()) {  // from the shelf: the bottle goes now, if she still has it
					g_shelfPour.erase(f);
					auto obj = RE::TESForm::LookupByID<RE::TESBoundObject>(item);
					auto pc = RE::PlayerCharacter::GetSingleton();
					if (obj && pc && CountOf(pc, obj) > 0) {
						pc->RemoveItem(obj, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
					} else {
						go = false;
					}
				}
				if (go) {
					StartInsert(item);
				}
			}
		}
		if (g_prompting && tick - g_promptTick > 300) {
			g_prompting = false;  // the name box never reported back
		}
		if (!g_namingQueue.empty() && CanPrompt() && tick % 3 == 0 && !KidReveal::Hiding()) {
			auto id = g_namingQueue.front();
			g_namingQueue.pop_front();
			Notify("赤ちゃんが生まれました。名前をつけてください");
			PromptName(id);
		}
		if (tick % 120 == 0) {
			RefreshRaceLists();  // Beeing Female may reload its add-on lists
		}
	}

	void Ticker()
	{
		for (;;) {
			std::this_thread::sleep_for(1s);
			if (g_ready) {
				SKSE::GetTaskInterface()->AddTask(Poll);
			}
		}
	}

	// ------------------------------------------------------------------ co-save
	constexpr std::uint32_t kSerUid = 'BFHR';
	constexpr std::uint32_t kSerSlots = 'SLOT';
	constexpr std::uint32_t kSerDna = 'DNAS';
	constexpr std::uint32_t kSerCycle = 'OVUL';
	constexpr std::uint32_t kSerEggs = 'EGGS';
	constexpr std::uint32_t kSerBal = 'BALM';

	void OnSave(SKSE::SerializationInterface* a_ser)
	{
		if (!a_ser->OpenRecord(kSerSlots, 1)) {
			return;
		}
		std::uint32_t n = 0;
		for (auto& s : g_slots) {
			n += s.state != State::kFree ? 1u : 0u;
		}
		a_ser->WriteRecordData(n);
		for (auto& s : g_slots) {
			if (s.state == State::kFree) {
				continue;
			}
			a_ser->WriteRecordData(s.base);
			a_ser->WriteRecordData(s.actor);
			a_ser->WriteRecordData(s.mother);
			a_ser->WriteRecordData(s.father);
			a_ser->WriteRecordData(s.seed);
			std::uint8_t st = static_cast<std::uint8_t>(s.state);
			a_ser->WriteRecordData(st);
			std::uint8_t named = s.named ? 1 : 0;
			a_ser->WriteRecordData(named);
			a_ser->WriteRecordData(s.looks);
		}
		if (a_ser->OpenRecord(kSerCycle, 1)) {
			a_ser->WriteRecordData(g_ovulationDue);
		}
		if (a_ser->OpenRecord(kSerEggs, 1)) {
			a_ser->WriteRecordData(g_eggStart);
			a_ser->WriteRecordData(g_eggDue);
		}
		if (a_ser->OpenRecord(kSerBal, 1)) {
			a_ser->WriteRecordData(g_bal);
		}
		if (a_ser->OpenRecord('BALX', 1)) {
			a_ser->WriteRecordData(g_balx);
		}
		if (a_ser->OpenRecord('PACT', 2)) {
			a_ser->WriteRecordData(g_pact);
		}
		if (a_ser->OpenRecord('NGHT', 1)) {
			a_ser->WriteRecordData(g_night);
		}
		if (a_ser->OpenRecord('HAIR', 1)) {
			a_ser->WriteRecordData(Hair::g);
		}
		if (a_ser->OpenRecord('BREC', 1)) {
			a_ser->WriteRecordData(Body::g_rec);
		}
		if (a_ser->OpenRecord('MKNW', 1)) {
			a_ser->WriteRecordData(Stud::g_know);
		}
		if (a_ser->OpenRecord('MREA', 1)) {
			a_ser->WriteRecordData(Rear::g_r);
		}
		if (a_ser->OpenRecord('MCNT', 1)) {
			a_ser->WriteRecordData(Chron::g_cnt);
		}
		Kin::Write(a_ser);
		Night::Write(a_ser);
		if (a_ser->OpenRecord('KTRT', 1)) {
			const std::uint32_t n = static_cast<std::uint32_t>(Chron::g_trait.size());
			a_ser->WriteRecordData(n);
			for (auto& [k, t] : Chron::g_trait) a_ser->WriteRecordData(k), a_ser->WriteRecordData(t);
		}
		if (a_ser->OpenRecord('CHRN', 1)) {
			const std::uint32_t n = static_cast<std::uint32_t>(Chron::g_ev.size());
			a_ser->WriteRecordData(n);
			if (n) a_ser->WriteRecordData(Chron::g_ev.data(), static_cast<std::uint32_t>(n * sizeof(Chron::Ev)));
		}
		if (!a_ser->OpenRecord(kSerDna, 1)) {
			return;
		}
		std::uint32_t nd = 0;
		for (auto& d : g_dna) {
			nd += d.tier ? 1u : 0u;
		}
		a_ser->WriteRecordData(nd);
		for (auto& d : g_dna) {
			if (!d.tier) {
				continue;
			}
			a_ser->WriteRecordData(d.item);
			a_ser->WriteRecordData(d.owner);
			a_ser->WriteRecordData(d.race);
			a_ser->WriteRecordData(d.tier);
			a_ser->WriteRecordData(d.lastDay);
			const std::uint32_t len = static_cast<std::uint32_t>(d.name.size());
			a_ser->WriteRecordData(len);
			a_ser->WriteRecordData(d.name.data(), len);
		}
	}

	void ResetAll()
	{
		Stud::g_know = {};
		Rear::Reset();
		Chron::Reset();
		Kin::Reset();
		Night::Reset();
		Stash::Reset();
		Spank::Reset();
		Lact::Reset();
		for (auto& s : g_slots) {
			if (s.state == State::kApplied) {
				if (auto npc = RE::TESForm::LookupByID<RE::TESNPC>(s.base)) {
					RestoreSnapshot(npc);
				}
			}
			const auto base = s.base;
			const auto orig = s.orig;
			s = Slot{};
			s.base = base;
			s.orig = orig;
		}
		g_namingQueue.clear();
		g_prompting = false;
		++g_saveGen;
		g_carry = CarryState{};                    // 0.18.7: chapter 3's gate state belongs to the save
		g_c8 = g_c9 = g_c10 = g_c11 = Carry2{};
		g_hideKeep = false;
		g_dnaBusy = false;                         // a load during an insertion / collection must not block them for good
		g_collecting = false;
		g_inserting = false;
		Body::g_insideKind = 0;
		FhuCondom::g_base[0] = FhuCondom::g_base[1] = -1.0f;
		FhuCondom::g_sceneUntil = -1.0f;
		CelLook::Reset();
		g_ovulationDue = 0.0;
		g_eggStart = g_eggDue = 0.0;
		g_eggMorph = -1.0f;
		g_bal = BalState{};
		g_balx = BalExtra{};
		g_pact = PactState{};
		g_night = NightState{};
		Hair::g = Hair::State{};
		Body::g_rec = Body::Rec{};
		g_balShown = -1;
		for (auto& d : g_dna) {
			if (d.tier) {
				if (auto f = RE::TESForm::LookupByID<RE::AlchemyItem>(d.item)) {
					f->SetFullName("DNA");
				}
			}
			const auto item = d.item;
			d = Dna{};
			d.item = item;
		}
	}

	void OnRevert(SKSE::SerializationInterface*)
	{
		ResetAll();
	}

	void OnLoad(SKSE::SerializationInterface* a_ser)
	{
		ResetAll();
		std::uint32_t type, version, length;
		int           restored = 0;
		while (a_ser->GetNextRecordInfo(type, version, length)) {
			if (type == kSerCycle) {
				a_ser->ReadRecordData(g_ovulationDue);
				continue;
			}
			if (type == kSerBal) {
				a_ser->ReadRecordData(g_bal);
				continue;
			}
			if (type == 'KREQ') {
				Kin::Read(a_ser, length);
				continue;
			}
			if (type == 'KNIT') {
				Night::Read(a_ser, length);
				continue;
			}
			if (type == 'MCNT') {
				Chron::g_cnt = {};
				a_ser->ReadRecordData(&Chron::g_cnt, std::min<std::uint32_t>(length, sizeof(Chron::g_cnt)));
				continue;
			}
			if (type == 'KTRT') {
				std::uint32_t n = 0;
				a_ser->ReadRecordData(n);
				Chron::g_trait.clear();
				for (std::uint32_t i = 0; i < n && i < 4096; ++i) {
					RE::FormID k = 0;
					std::uint8_t t = 0;
					a_ser->ReadRecordData(k);
					a_ser->ReadRecordData(t);
					RE::FormID nk = 0;
					if (a_ser->ResolveFormID(k, nk)) Chron::g_trait.push_back({ nk, t });
				}
				continue;
			}
			if (type == 'CHRN') {
				std::uint32_t n = 0;
				a_ser->ReadRecordData(n);
				n = std::min<std::uint32_t>(n, 2000);
				Chron::g_ev.assign(n, Chron::Ev{});
				if (n) a_ser->ReadRecordData(Chron::g_ev.data(), static_cast<std::uint32_t>(n * sizeof(Chron::Ev)));
				continue;
			}
			if (type == 'MREA') {
				Rear::g_r = Rear::Rec{};
				a_ser->ReadRecordData(&Rear::g_r, std::min<std::uint32_t>(length, sizeof(Rear::Rec)));
				continue;
			}
			if (type == 'MKNW') {
				Stud::g_know = {};
				a_ser->ReadRecordData(&Stud::g_know, std::min<std::uint32_t>(length, sizeof(Stud::g_know)));
				continue;
			}
			if (type == 'BREC') {
				Body::g_rec = Body::Rec{};
				a_ser->ReadRecordData(&Body::g_rec, std::min<std::uint32_t>(length, sizeof(Body::Rec)));
				continue;
			}
			if (type == 'HAIR') {
				Hair::g = Hair::State{};
				a_ser->ReadRecordData(&Hair::g, std::min<std::uint32_t>(length, sizeof(Hair::State)));
				continue;
			}
			if (type == 'NGHT') {
				g_night = NightState{};
				a_ser->ReadRecordData(&g_night, std::min<std::uint32_t>(length, sizeof(NightState)));
				continue;
			}
			if (type == 'PACT') {
				g_pact = PactState{};
				a_ser->ReadRecordData(&g_pact, std::min<std::uint32_t>(length, version >= 2 ? sizeof(PactState) : kPactV1Size));
				for (RE::FormID* id : { &g_pact.captives[0], &g_pact.captives[1], &g_pact.captives[2], &g_pact.borak, &g_pact.rival, &g_pact.spy, &g_pact.boss }) {
					RE::FormID n = 0;
					*id = (*id && a_ser->ResolveFormID(*id, n)) ? n : 0;
				}
				continue;
			}
			if (type == 'BALX') {
				a_ser->ReadRecordData(g_balx);
				for (RE::FormID* id : { &g_balx.lastSpawn, &g_balx.champRef }) {
					RE::FormID n = 0;
					*id = (*id && a_ser->ResolveFormID(*id, n)) ? n : 0;
				}
				continue;
			}
			if (type == kSerEggs) {
				a_ser->ReadRecordData(g_eggStart);
				a_ser->ReadRecordData(g_eggDue);
				continue;
			}
			if (type == kSerDna) {
				std::uint32_t n = 0;
				a_ser->ReadRecordData(n);
				for (std::uint32_t i = 0; i < n; ++i) {
					Dna           x;
					std::uint32_t len = 0;
					a_ser->ReadRecordData(x.item);
					a_ser->ReadRecordData(x.owner);
					a_ser->ReadRecordData(x.race);
					a_ser->ReadRecordData(x.tier);
					a_ser->ReadRecordData(x.lastDay);
					a_ser->ReadRecordData(len);
					x.name.resize(len);
					if (len) {
						a_ser->ReadRecordData(x.name.data(), len);
					}
					RE::FormID it = 0, ow = 0, rc = 0;
					if (!a_ser->ResolveFormID(x.item, it)) {
						continue;
					}
					a_ser->ResolveFormID(x.owner, ow);
					a_ser->ResolveFormID(x.race, rc);
					for (auto& d : g_dna) {
						if (d.item == it) {
							d = x;
							d.item = it;
							d.owner = ow;
							d.race = rc;
							NameDnaItem(d);
						}
					}
				}
				continue;
			}
			if (type != kSerSlots) {
				continue;
			}
			std::uint32_t n = 0;
			a_ser->ReadRecordData(n);
			for (std::uint32_t i = 0; i < n; ++i) {
				RE::FormID    base = 0, actor = 0, mother = 0, father = 0;
				std::uint32_t seed = 0;
				std::uint8_t  st = 0, named = 0;
				a_ser->ReadRecordData(base);
				a_ser->ReadRecordData(actor);
				a_ser->ReadRecordData(mother);
				a_ser->ReadRecordData(father);
				a_ser->ReadRecordData(seed);
				a_ser->ReadRecordData(st);
				a_ser->ReadRecordData(named);
				Looks looks;
				a_ser->ReadRecordData(looks);
				for (auto* id : { &looks.hairColor, &looks.hair, &looks.eyes, &looks.brows }) {
					RE::FormID r = 0;
					*id = (*id && a_ser->ResolveFormID(*id, r)) ? r : 0;
				}
				RE::FormID b = 0, ac = 0, mo = 0, fa = 0;
				if (!a_ser->ResolveFormID(base, b)) {
					continue;
				}
				auto it = g_slotByBase.find(b);
				if (it == g_slotByBase.end()) {
					continue;
				}
				a_ser->ResolveFormID(actor, ac);
				if (mother) {
					a_ser->ResolveFormID(mother, mo);
				}
				if (father) {
					a_ser->ResolveFormID(father, fa);
				}
				auto& s = g_slots[it->second];
				s.actor = ac;
				s.mother = mo;
				s.father = fa;
				s.seed = seed;
				s.state = static_cast<State>(st);
				s.named = named != 0;
				s.looks = looks;
				if (s.state == State::kApplied && g_settings.inherit) {
					WriteLooks(RE::TESForm::LookupByID<RE::TESNPC>(s.base), s.looks);
					HalfMouth(s, RE::TESForm::LookupByID<RE::TESNPC>(s.base));
				}
				++restored;
			}
		}
		Log("co-save: {} child(ren) restored", restored);
	}

	// ------------------------------------------------------------------ 0.16.0: 締めるミニゲーム「受け入れて、締める」
	// While the player is in an OStim scene that has penetration with her as the receiver, the beat comes from the two pelvises:
	// when he draws back (they move apart) she holds Shift to tighten, when he comes in she lets go. Graded once per stroke.
	namespace Shime
	{
		struct Pop
		{
			std::string   text;
			std::uint32_t col;
			float         size;
			float         born;
			float         dx;
			float         y;
		};
		struct View
		{
			bool  on = false;
			float heat = 0.0f, uzu = 0.0f, sync = 0.2f;
			bool  pull = false;
			float closeT = 0.0f;  // the bud clenches (0..1)
			float climaxT = -100.0f;
			int   ok = 0, kara = 0, miss = 0;
			std::string partner;
			float flashT = -100.0f;      // 0.18.6: a soft flash over the whole screen
			std::uint32_t flashCol = 0;  // its colour (alpha = strength)
			float herT = -100.0f;        // she came
			float squeezeT = -100.0f;    // the key went down at the right moment
			bool  brink = false;         // 0.18.8: at his limit
			float holdT = 0.0f;          // 0..1 how far the "let him" hold has come
			int   edges = 0, edgeMax = 0;
		};
		inline std::mutex       g_vlock;
		inline View             g_view;
		inline std::deque<Pop>  g_pops;
		inline std::atomic<float> g_clock{ 0.0f };
		inline std::atomic<bool>  g_shift{ false };
		inline std::atomic<bool>  g_pressed{ false };  // 0.18.6: went down since the last tick

		// 0.18.6: SkyUI / MCM key codes - keyboard scan code, mouse 256 + button, gamepad 266 + button
		inline std::uint32_t KeyCode(RE::ButtonEvent* b)
		{
			const auto id = b->GetIDCode();
			switch (b->GetDevice()) {
			case RE::INPUT_DEVICE::kKeyboard:
				return id;
			case RE::INPUT_DEVICE::kMouse:
				return 256 + id;
			case RE::INPUT_DEVICE::kGamepad:
				{
					static const std::pair<std::uint32_t, std::uint32_t> kPad[] = { { 0x0001, 266 }, { 0x0002, 267 }, { 0x0004, 268 }, { 0x0008, 269 }, { 0x0010, 270 },
						{ 0x0020, 271 }, { 0x0040, 272 }, { 0x0080, 273 }, { 0x0100, 274 }, { 0x0200, 275 }, { 0x1000, 276 }, { 0x2000, 277 }, { 0x4000, 278 },
						{ 0x8000, 279 }, { 0x0009, 280 }, { 0x000A, 281 } };
					for (auto& [mask, code] : kPad) {
						if (id == mask) {
							return code;
						}
					}
					return 0;
				}
			default:
				return 0;
			}
		}
		inline std::string KeyName(std::uint32_t c)
		{
			static const std::pair<std::uint32_t, const char*> kNames[] = { { 0x2A, "Shift" }, { 0x36, "右Shift" }, { 0x1D, "Ctrl" }, { 0x9D, "右Ctrl" },
				{ 0x38, "Alt" }, { 0xB8, "右Alt" }, { 0x39, "Space" }, { 0x0F, "Tab" }, { 0x3A, "CapsLock" }, { 0x1C, "Enter" }, { 0x0E, "BackSpace" },
				{ 0x10, "Q" }, { 0x11, "W" }, { 0x12, "E" }, { 0x13, "R" }, { 0x14, "T" }, { 0x15, "Y" }, { 0x16, "U" }, { 0x17, "I" }, { 0x18, "O" }, { 0x19, "P" },
				{ 0x1E, "A" }, { 0x1F, "S" }, { 0x20, "D" }, { 0x21, "F" }, { 0x22, "G" }, { 0x23, "H" }, { 0x24, "J" }, { 0x25, "K" }, { 0x26, "L" },
				{ 0x2C, "Z" }, { 0x2D, "X" }, { 0x2E, "C" }, { 0x2F, "V" }, { 0x30, "B" }, { 0x31, "N" }, { 0x32, "M" },
				{ 256, "左クリック" }, { 257, "右クリック" }, { 258, "ホイール押し" }, { 259, "マウス4" }, { 260, "マウス5" },
				{ 274, "LB" }, { 275, "RB" }, { 276, "A" }, { 277, "B" }, { 278, "X" }, { 279, "Y" }, { 280, "LT" }, { 281, "RT" }, { 272, "L3" }, { 273, "R3" } };
			for (auto& [k, n] : kNames) {
				if (k == c) {
					return n;
				}
			}
			if (c >= 0x02 && c <= 0x0B) {
				return std::to_string(c == 0x0B ? 0 : c - 1);
			}
			if (c >= 0x3B && c <= 0x44) {
				return "F" + std::to_string(c - 0x3A);
			}
			return std::format("キー{}", c);
		}

		// game-thread state
		inline bool       s_active = false;
		inline int        s_tid = -1;
		inline RE::FormID s_partner = 0;
		inline float      s_checkIn = 0.0f;
		inline bool       s_asking = false;
		inline bool       s_paused = false;  // the scene moved to something without penetration: wait
		inline float      s_d = -1.0f, s_dPrev = -1.0f;
		inline int        s_dir = 0;  // +1 apart (he draws back), -1 together
		inline float      s_pullT = 0, s_pullHeld = 0, s_pushT = 0, s_pushHeld = 0;
		inline float      s_lo = 1e9f, s_hi = -1e9f, s_flatT = 0.0f, s_synth = 0.0f;
		inline float      s_heat = 0.0f, s_uzu = 0.0f, s_heatPrev = 0.0f;
		inline int        s_ok = 0, s_kara = 0, s_miss = 0, s_streak = 0;
		inline int        s_herFirst = 0;     // 0.18.38: her climaxes before his
		inline bool       s_hisDone = false;
		inline float      s_sync = 0.2f;
		// 0.18.8: climax control
		inline bool       s_brink = false;    // he is at his limit right now
		inline bool       s_allow = false;    // she let him go
		inline int        s_edges = 0;        // times he was held back
		inline float      s_edgeAt = -100.0f; // clock of the last hold-back
		inline float      s_holdT = 0.0f;     // how long the key has been held at the brink
		inline float      g_mul = 1.0f;  // the last scene's amount multiplier (for the sample / what she keeps)

		class InputSink : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_ev, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				for (auto e = a_ev ? *a_ev : nullptr; e; e = e->next) {
					auto b = e->AsButtonEvent();
					if (!b) {
						continue;
					}
					const auto code = KeyCode(b);
					const auto want = g_settings.shimeKey ? g_settings.shimeKey : 0x2Au;
					if (code == want || (want == 0x2A && code == 0x36)) {  // the default Left Shift also takes Right Shift
						if (b->IsDown()) {
							g_pressed = true;
						}
						g_shift = b->IsPressed();
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		inline InputSink g_input;

		inline void Pop1(const char* a_text, std::uint32_t a_col, float a_size, float a_dx, float a_y)
		{
			std::scoped_lock l(g_vlock);
			g_pops.push_back({ a_text, a_col, a_size, g_clock.load(), a_dx, a_y });
			while (g_pops.size() > 8) {
				g_pops.pop_front();
			}
		}

		inline RE::NiPoint3 Pelvis(RE::Actor* a)
		{
			auto root = a ? a->Get3D() : nullptr;
			auto node = root ? root->GetObjectByName("NPC Pelvis [Pelv]") : nullptr;
			return node ? node->world.translate : (a ? a->GetPosition() : RE::NiPoint3{});
		}

		inline void Publish()
		{
			std::scoped_lock l(g_vlock);
			g_view.on = s_active;
			g_view.heat = s_heat;
			g_view.uzu = s_uzu;
			g_view.sync = s_sync;
			g_view.pull = s_dir > 0;
			g_view.ok = s_ok;
			g_view.kara = s_kara;
			g_view.miss = s_miss;
			g_view.brink = s_brink && !s_allow;
			g_view.holdT = std::clamp(s_holdT / 0.8f, 0.0f, 1.0f);
			g_view.edges = s_edges;
			g_view.edgeMax = g_settings.shimeEdgeMax;
		}

		inline void Finish()
		{
			if (!s_active) {
				return;
			}
			s_active = false;
			g_mul = std::clamp(0.8f + 0.06f * s_ok + 0.12f * s_kara - 0.03f * s_miss + 0.08f * static_cast<float>(s_edges), 0.8f, 2.0f);  // 0.18.8: each hold-back adds
			Notify(s_edges ? std::format("締め：ぴったり{}・絡みつき{}・外し{}・寸止め{}（量 ×{:.2f}）", s_ok, s_kara, s_miss, s_edges, g_mul)
			               : std::format("締め：ぴったり{}・絡みつき{}・外し{}（量 ×{:.2f}）", s_ok, s_kara, s_miss, g_mul));
			Log("shime: done ok {} kara {} miss {} -> x{:.2f}", s_ok, s_kara, s_miss, g_mul);
			// 0.18.38: the squeeze game's result - how well she led him (and herself) to the end
			{
				const float score = 1.0f * s_ok + 2.0f * s_kara - 0.5f * s_miss + 1.5f * s_edges + 3.0f * s_herFirst + (s_hisDone ? 3.0f : 0.0f);
				const char* rank = score >= 20.0f ? "S" : score >= 13.0f ? "A" : score >= 7.0f ? "B" : "C";
				const char* title = score >= 20.0f ? "搾り尽くす名器" : score >= 13.0f ? "締め上手" : score >= 7.0f ? "なかなかの締まり" : s_hisDone ? "まだまだ" : "逃げられた";
				Pop1(rank, 0xFFF0C8FF, 120.0f, 0.0f, 0.36f);
				Pop1(title, 0xFFF0E8FF, 50.0f, 0.0f, 0.52f);
				Notify(std::format("締めの評価 {}「{}」　先にイった{}回{}", rank, title, s_herFirst, s_hisDone ? "・彼を果てさせた" : "・彼は果てなかった"));
				Log("shime: rank {} score {:.1f} herFirst {} hisDone {}", rank, score, s_herFirst, s_hisDone);
			}
			Publish();
			Womb::g_hideForGame = false;
		}

		inline void Start(int a_tid, RE::Actor* a_him)
		{
			LoadSettings(false);  // 0.18.6: MCM key / effect changes take effect at the next scene
			s_active = true;
			s_paused = false;
			s_tid = a_tid;
			s_partner = a_him->GetFormID();
			s_d = s_dPrev = -1.0f;
			s_dir = 0;
			s_pullT = s_pullHeld = s_pushT = s_pushHeld = 0;
			s_lo = 1e9f;
			s_hi = -1e9f;
			s_flatT = s_synth = 0;
			s_ok = s_kara = s_miss = s_streak = 0;
			s_herFirst = 0;
			s_hisDone = false;
			s_sync = 0.2f;
			s_heat = s_uzu = s_heatPrev = 0;
			g_pressed = false;
			s_brink = s_allow = false;
			s_edges = 0;
			s_edgeAt = -100.0f;
			s_holdT = 0.0f;
			{
				std::scoped_lock l(g_vlock);
				g_view = View{};
				g_view.partner = a_him->GetDisplayFullName() ? a_him->GetDisplayFullName() : "";
				g_pops.clear();
			}
			Womb::g_hideForGame = true;
			Log("shime: start thread {} with {:08X}", a_tid, s_partner);
			Publish();
		}

		inline void Excite(RE::Actor* a, float a_v)
		{
			if (a) {
				// 0.18.52: her squeeze works best in front; from behind it is the next best thing (and nothing can come of it)
				const auto fl = Body::g_sceneFlags.load();
				if (!a->IsPlayerRef() && (fl & Body::kAnal) && !(fl & Body::kVag)) a_v *= 0.75f;
				CallStatic("OActor", "ModifyExcitement", nullptr, a, a_v, false);
			}
		}

		// 0.18.6: sensual effects (MCM: 締めの演出 / 強さ)
		inline float Fx() { return g_settings.shimeFx ? std::clamp(g_settings.shimeFxStrength, 0.0f, 2.0f) : 0.0f; }
		inline void  Flash(std::uint32_t a_rgb, float a_alpha)
		{
			std::scoped_lock l(g_vlock);
			g_view.flashT = g_clock.load();
			g_view.flashCol = (a_rgb & 0x00FFFFFFu) | (static_cast<std::uint32_t>(std::clamp(a_alpha, 0.0f, 1.0f) * 255.0f) << 24);
		}
		inline void Rumble(float a_l, float a_r, float a_t)
		{
			if (const float k = Fx(); k > 0.0f) {
				CallStatic("Game", "ShakeController", nullptr, std::min(1.0f, a_l * k), std::min(1.0f, a_r * k), a_t);
			}
		}
		inline void Shake(float a_amount, float a_t)
		{
			if (const float k = Fx(); k > 0.0f) {
				CallStatic("Game", "ShakeCamera", nullptr, static_cast<RE::TESObjectREFR*>(nullptr), std::min(1.0f, a_amount * k), a_t);
			}
		}
		inline float s_voiceAt = -100.0f;
		inline void  Sigh(Heat a_heat)
		{
			if (Fx() <= 0.0f || g_clock.load() - s_voiceAt < 3.0f) {
				return;
			}
			s_voiceAt = g_clock.load();
			Voice(RE::PlayerCharacter::GetSingleton(), a_heat);
		}
		inline void SlowMo(float a_speed, float a_real)
		{
			if (Fx() <= 0.0f) {
				return;
			}
			if (auto t = RE::BSTimer::GetSingleton()) {
				t->SetGlobalTimeMultiplier(a_speed, true);
				Later(a_real * a_speed, [] {
					if (auto t2 = RE::BSTimer::GetSingleton()) {
						t2->SetGlobalTimeMultiplier(1.0f, true);
					}
				});
			}
		}

		// one stroke is over (he came back in): grade how she held it
		inline void Grade()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto him = RE::TESForm::LookupByID<RE::Actor>(s_partner);
			const float pf = s_pullT > 0.05f ? s_pullHeld / s_pullT : 0.0f;
			const float nf = s_pushT > 0.05f ? s_pushHeld / s_pushT : 0.0f;
			s_pullT = s_pullHeld = s_pushT = s_pushHeld = 0;
			if (pf < 0.15f && nf < 0.15f) {
				return;  // she did nothing this stroke
			}
			if (pf >= 0.85f && nf < 0.35f) {
				++s_kara;
				++s_streak;
				Excite(him, 12.0f);
				Excite(pc, 6.0f);
				s_sync = std::min(1.0f, s_sync + 0.12f);
				Pop1("絡みつく", 0xFFEBD7FF, 46.0f, 0.0f, 0.30f);
				Pop1("熱 ＋＋", 0xFFB996FF, 40.0f, -0.18f, 0.18f);
				Blush(6.0f);
				Shake(0.10f, 0.25f);
				Rumble(0.35f, 0.5f, 0.25f);
				Flash(0xA06EFF, 0.16f * Fx());
				Sigh(s_sync > 0.6f ? Heat::kHot : Heat::kMedium);
				std::scoped_lock l(g_vlock);
				g_view.closeT = 1.0f;
			} else if (pf >= 0.45f && nf < 0.35f) {
				++s_ok;
				++s_streak;
				Excite(him, 6.0f);
				Excite(pc, 3.0f);
				s_sync = std::min(1.0f, s_sync + 0.07f);
				Pop1(s_streak >= 3 ? "熱 ＋（連続）" : "熱 ＋", 0xFFC3A5FF, 38.0f, -0.18f, 0.18f);
				Rumble(0.15f, 0.22f, 0.15f);
				if (s_streak >= 3) {
					Sigh(Heat::kMild);
				}
				std::scoped_lock l(g_vlock);
				g_view.closeT = 0.7f;
			} else {
				++s_miss;
				s_streak = 0;
				Excite(pc, 5.0f);
				s_sync = std::max(0.0f, s_sync - 0.1f);
				Pop1("疼き ＋", 0xFFFFAFE1, 38.0f, 0.18f, 0.18f);
			}
		}

		// every 50 ms on the game thread
		inline void Tick(float a_dt)
		{
			g_clock = g_clock.load() + a_dt;
			if (!g_settings.shimeGame) {
				if (s_active) {
					Finish();
				}
				return;
			}
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) {
				return;
			}
			// once a second: is she in an OStim scene with penetration, and who is with her
			s_checkIn -= a_dt;
			if (s_checkIn <= 0.0f && !s_asking) {
				s_checkIn = 1.0f;
				s_asking = true;
				CallStatic("OActor", "GetThreadID", [](const RE::BSScript::Variable& v) {
					const int tid = v.IsInt() ? v.GetSInt() : -1;
					if (tid < 0) {
						s_asking = false;
						Finish();
						return;
					}
					CallStatic("OThread", "GetScene", [tid](const RE::BSScript::Variable& s) {
						const std::string scene = s.IsString() ? std::string(s.GetString()) : std::string();
						if (scene.empty()) {
							s_asking = false;
							return;
						}
						CallStatic("OMetadata", "FindAnyActionCSV", [tid](const RE::BSScript::Variable& r) {
							const bool pen = r.IsInt() && r.GetSInt() >= 0;
							if (!pen) {
								s_asking = false;
								s_paused = s_active;
								return;
							}
							if (s_active && s_tid == tid) {
								s_asking = false;
								s_paused = false;
								return;
							}
							auto base = RE::PlayerCharacter::GetSingleton()->GetActorBase();
							if (!base || base->GetSex() != RE::SEX::kFemale) {
								s_asking = false;
								return;
							}
							// find him: the first actor in the thread who is not her
							CallStatic("OThread", "GetActor", [tid](const RE::BSScript::Variable& a0) {
								auto first = AsForm(a0) ? AsForm(a0)->As<RE::Actor>() : nullptr;
								CallStatic("OThread", "GetActor", [tid, first](const RE::BSScript::Variable& a1) {
									s_asking = false;
									auto second = AsForm(a1) ? AsForm(a1)->As<RE::Actor>() : nullptr;
									auto him = first && !first->IsPlayerRef() ? first : (second && !second->IsPlayerRef() ? second : nullptr);
									if (him && !s_active) {
										Start(tid, him);
									}
								}, tid, static_cast<std::int32_t>(1));
							}, tid, static_cast<std::int32_t>(0));
						}, scene, std::string("vaginalsex,analsex"));
					}, tid);
				}, static_cast<RE::Actor*>(pc));
			}
			if (!s_active) {
				return;
			}
			if (s_paused) {
				s_pullT = s_pullHeld = s_pushT = s_pushHeld = 0;
				return;
			}
			auto him = RE::TESForm::LookupByID<RE::Actor>(s_partner);
			if (!him) {
				Finish();
				return;
			}
			// heat gauges from OStim (async, a little late is fine)
			CallStatic("OActor", "GetExcitement", [](const RE::BSScript::Variable& v) {
				const float x = (v.IsFloat() ? v.GetFloat() : 0.0f) / 100.0f;
				if (s_heatPrev > 0.85f && x < 0.3f) {  // he climaxed
					s_hisDone = true;
					Pop1("果て", 0xFFAA78FF, 84.0f, 0.0f, 0.34f);
					Pop1(s_kara >= 2 || s_ok >= 6 ? "精 ＋＋＋" : s_ok >= 3 ? "精 ＋＋" : "精 ＋", 0xFFF0E8FF, 60.0f, 0.0f, 0.48f);
					{
						std::scoped_lock l(g_vlock);
						g_view.climaxT = g_clock.load();
					}
					s_allow = s_brink = false;  // 0.18.8: if the scene goes on, the next round starts fresh
					s_holdT = 0.0f;
					// 0.18.6: the moment - time slows, a warm white flash, the pad throbs, she gasps
					Flash(0xE6F0FF, 0.42f * Fx());
					SlowMo(0.45f, 0.8f);
					Shake(0.25f, 0.6f);
					Rumble(0.6f, 0.8f, 0.7f);
					Blush(20.0f * std::max(0.5f, Fx()));
					s_voiceAt = -100.0f;
					Sigh(Heat::kHot);
					Later(0.5f, [] { Pop1("ドクン", 0xFFC8B4FF, 52.0f, 0.16f, 0.60f); Rumble(0.4f, 0.5f, 0.2f); });
					Later(1.0f, [] { Pop1("ドクン", 0xFFC8B4FF, 44.0f, -0.16f, 0.64f); Rumble(0.3f, 0.4f, 0.2f); });
				}
				s_heatPrev = x;
				s_heat = std::clamp(x, 0.0f, 1.0f);
				// 0.18.8: climax control - at his limit she keeps him there (holding back) until she lets him go
				if (g_settings.shimeEdge && s_active && !s_paused && !s_allow) {
					const bool spent = g_settings.shimeEdgeMax > 0 && s_edges >= g_settings.shimeEdgeMax;
					if (x >= 0.90f && spent) {
						s_allow = true;
						Pop1("もう、我慢できない", 0xFFAA78FF, 48.0f, 0.0f, 0.30f);
						Rumble(0.4f, 0.5f, 0.3f);
					} else if (x >= 0.90f) {
						if (!s_brink) {
							s_brink = true;
							s_holdT = 0.0f;
							Pop1("限界", 0xFFAA78FF, 56.0f, 0.0f, 0.30f);
							Rumble(0.3f, 0.4f, 0.2f);
						}
						if (x >= 0.94f) {  // hold him back: just under the edge
							if (auto him = RE::TESForm::LookupByID<RE::Actor>(s_partner)) {
								Excite(him, -(x * 100.0f - 86.0f));
							}
							if (g_clock.load() - s_edgeAt > 2.5f) {
								s_edgeAt = g_clock.load();
								++s_edges;
								Pop1(std::format("寸止め {}", s_edges).c_str(), 0xFFE6C8FF, 44.0f, 0.18f, 0.22f);
								Excite(RE::PlayerCharacter::GetSingleton(), 4.0f);
								s_sync = std::min(1.0f, s_sync + 0.05f);
								Shake(0.06f, 0.2f);
								Rumble(0.25f, 0.15f, 0.2f);
								Blush(5.0f);
							}
						}
					} else if (x < 0.85f) {
						s_brink = false;
						s_holdT = 0.0f;
					}
				}
			}, him);
			CallStatic("OActor", "GetExcitement", [](const RE::BSScript::Variable& v) {
				const float u = std::clamp((v.IsFloat() ? v.GetFloat() : 0.0f) / 100.0f, 0.0f, 1.0f);
				if (s_uzu > 0.85f && u < 0.3f) {  // 0.18.6: she came
					if (!s_hisDone) {
						++s_herFirst;
					}
					Pop1("震え", 0xFFDCAAFF, 64.0f, 0.0f, 0.40f);
					Flash(0xC896FF, 0.32f * Fx());
					Shake(0.18f, 0.5f);
					Rumble(0.5f, 0.6f, 0.6f);
					Blush(25.0f * std::max(0.5f, Fx()));
					s_voiceAt = -100.0f;
					Sigh(Heat::kHot);
					std::scoped_lock l(g_vlock);
					g_view.herT = g_clock.load();
				}
				s_uzu = u;
			},
				static_cast<RE::Actor*>(pc));
			// 0.18.8: at the brink, holding the key lets him go
			if (s_brink && !s_allow) {
				s_holdT = g_shift.load() ? s_holdT + a_dt : std::max(0.0f, s_holdT - a_dt * 2.0f);
				if (s_holdT >= 0.8f) {
					s_allow = true;
					s_brink = false;
					Pop1("受け止める", 0xFFF0E8FF, 56.0f, 0.0f, 0.30f);
					Excite(him, 20.0f);
					Excite(pc, 10.0f);
					Rumble(0.4f, 0.6f, 0.4f);
					s_voiceAt = -100.0f;
					Sigh(Heat::kHot);
				}
			}
			// 0.18.6: the key went down while he drew back - a small answer in the pad
			if (g_pressed.exchange(false) && s_dir > 0) {
				Rumble(0.12f, 0.18f, 0.1f);
				std::scoped_lock l(g_vlock);
				g_view.squeezeT = g_clock.load();
			}
			// 0.18.6: when they are in step, the pad beats with her heart
			{
				static float s_beat = 0.0f;
				const float  bpm = 60.0f + 90.0f * std::max(s_heat, s_uzu);
				s_beat += a_dt * bpm / 60.0f;
				if (s_beat >= 1.0f) {
					s_beat -= std::floor(s_beat);
					if (s_sync > 0.7f && std::max(s_heat, s_uzu) > 0.5f) {
						Rumble(0.10f, 0.0f, 0.08f);
					}
				}
			}

			// the beat: distance of the two pelvises
			const float d = Pelvis(pc).GetDistance(Pelvis(him));
			s_d = s_d < 0.0f ? d : s_d * 0.4f + d * 0.6f;
			s_lo = std::min(s_lo, s_d);
			s_hi = std::max(s_hi, s_d);
			int dir = s_dir;
			if (s_dPrev >= 0.0f) {
				const float dd = s_d - s_dPrev;
				if (dd > 0.12f) {
					dir = +1;
				} else if (dd < -0.12f) {
					dir = -1;
				}
			}
			s_dPrev = s_d;
			// a scene with hardly any movement: fall back to a steady beat of about one stroke a second
			if (s_hi - s_lo < 1.0f) {
				s_flatT += a_dt;
			} else {
				s_flatT = 0.0f;
			}
			if (s_flatT > 3.0f) {
				s_synth += a_dt;
				dir = std::sin(s_synth * 6.2832f) > 0.0f ? +1 : -1;
			}
			if (dir != s_dir) {
				if (s_dir == -1 && dir == +1) {
					Grade();  // he was in, now draws back: the previous stroke is complete
					s_lo = 1e9f;
					s_hi = -1e9f;
				}
				s_dir = dir;
			}
			const bool held = g_shift.load();
			if (s_dir > 0) {
				s_pullT += a_dt;
				s_pullHeld += held ? a_dt : 0.0f;
			} else if (s_dir < 0) {
				s_pushT += a_dt;
				s_pushHeld += held ? a_dt : 0.0f;
			}
			Publish();
		}

		// render thread
		inline std::uint32_t C(int r, int g, int b, float a) { return Womb::Col(r, g, b, a); }
		inline void __stdcall Hud()
		{
			auto       dl = KKMenu::ForegroundDrawList();
			const auto vp = KKMenu::MainViewportSize();
			if (!dl || vp.x <= 0.0f) {
				return;
			}
			View              v;
			std::vector<Pop>  pops;
			{
				std::scoped_lock l(g_vlock);
				v = g_view;
				pops.assign(g_pops.begin(), g_pops.end());
				g_view.closeT = std::max(0.0f, g_view.closeT - 0.04f);
			}
			const float t = g_clock.load();
			if (!v.on && t - v.climaxT > 3.0f) {
				return;
			}
			const float s = vp.y / 1080.0f * std::clamp(g_settings.hudScale, 0.5f, 2.0f);
			auto        V = [](float x, float y) { return KKMenu::ImVec2{ x, y }; };
			// 0.18.6: the heartbeat - "lub-dub", faster as they heat up; the screen edges glow with it
			const float fx = g_settings.shimeFx ? std::clamp(g_settings.shimeFxStrength, 0.0f, 2.0f) : 0.0f;
			const float hot = std::max(v.heat, v.uzu);
			const float bpm = 60.0f + 90.0f * hot;
			const float ph = std::fmod(t * bpm / 60.0f, 1.0f);
			const float beat = std::exp(-(ph * ph) / 0.003f) + 0.6f * std::exp(-((ph - 0.2f) * (ph - 0.2f)) / 0.003f);
			const float pulse = fx > 0.0f ? beat : 0.5f + 0.5f * std::sin(t * 6.0f);
			const float ea = (0.10f + 0.22f * v.heat * pulse) * (fx > 0.0f ? 0.6f + 0.4f * fx : 1.0f);
			const float eh = 70 * s * (1.0f + 0.6f * hot * (fx > 0.0f ? 1.0f : 0.0f));
			KKMenu::AddRectGradient(dl, V(0, 0), V(vp.x, eh), C(255, 110, 160, ea), C(255, 110, 160, ea), C(255, 110, 160, 0), C(255, 110, 160, 0));
			KKMenu::AddRectGradient(dl, V(0, vp.y - eh), V(vp.x, vp.y), C(255, 110, 160, 0), C(255, 110, 160, 0), C(255, 110, 160, ea), C(255, 110, 160, ea));
			if (fx > 0.0f) {
				const float sa = ea * 0.8f, sw = eh * 1.4f;
				KKMenu::AddRectGradient(dl, V(0, 0), V(sw, vp.y), C(230, 90, 150, sa), C(230, 90, 150, 0), C(230, 90, 150, 0), C(230, 90, 150, sa));
				KKMenu::AddRectGradient(dl, V(vp.x - sw, 0), V(vp.x, vp.y), C(230, 90, 150, 0), C(230, 90, 150, sa), C(230, 90, 150, sa), C(230, 90, 150, 0));
			}
			// 0.18.6: a soft flash over everything (his climax, hers, a perfect squeeze)
			if (const float fa = t - v.flashT; fa >= 0.0f && fa < 1.4f && (v.flashCol >> 24)) {
				const float a0 = static_cast<float>(v.flashCol >> 24) / 255.0f * (1.0f - fa / 1.4f) * (1.0f - fa / 1.4f);
				KKMenu::AddRectFilled(dl, V(0, 0), vp, (v.flashCol & 0x00FFFFFFu) | (static_cast<std::uint32_t>(a0 * 255.0f) << 24));
			}
			// panel bottom-left
			const float x0 = 28 * s, y0 = vp.y - 190 * s;
			KKMenu::AddRectFilled(dl, V(x0, y0), V(x0 + 380 * s, y0 + 150 * s), C(10, 0, 8, 0.6f));
			KKMenu::AddText(dl, 26 * s, V(x0 + 18 * s, y0 + 12 * s), C(255, 225, 235, 1), "受け入れて、締める");
			const char*   names[3] = { "相手の熱", "自分の疼き", "鼓動の重なり" };
			const float   vals[3] = { v.heat, v.uzu, v.sync };
			const std::uint32_t cols[3] = { C(255, 110, 150, 1), C(205, 130, 240, 1), C(255, 200, 120, 1) };
			for (int i = 0; i < 3; ++i) {
				const float yy = y0 + 56 * s + i * 30 * s;
				KKMenu::AddText(dl, 19 * s, V(x0 + 18 * s, yy - 4 * s), C(235, 210, 220, 0.9f), names[i]);
				KKMenu::AddRectFilled(dl, V(x0 + 150 * s, yy + 3 * s), V(x0 + 360 * s, yy + 13 * s), C(60, 30, 45, 0.8f));
				KKMenu::AddRectFilled(dl, V(x0 + 150 * s, yy + 3 * s), V(x0 + (150 + 210 * vals[i]) * s, yy + 13 * s), cols[i]);
			}
			// the bud bottom-right: clenches on a good squeeze, warms with his heat
			const float cx = vp.x - 150 * s, cy = vp.y - 175 * s, R = 92 * s;
			KKMenu::AddCircleFilled(dl, V(cx, cy), R, C(45, 8, 28, 0.9f), 48);
			KKMenu::AddCircle(dl, V(cx, cy), R, C(255, 210, 225, 0.85f), 2.0f * s, 48);
			const float op = 0.85f - 0.45f * v.closeT - 0.1f * (v.pull ? 1.0f : 0.0f);
			const int   rings[3] = { 7, 6, 5 };
			const float rads[3] = { 64, 44, 27 };
			const std::uint32_t pc_[3] = { C(205, 65, 100, 0.92f), C(228, 90, 125, 0.92f), C(248, 125, 155, 0.92f) };
			for (int r = 0; r < 3; ++r) {
				for (int k = 0; k < rings[r]; ++k) {
					const float ang = k * 6.2832f / rings[r] + r * 0.4f + t * 0.15f;
					const float rr = rads[r] * s * op;
					KKMenu::AddCircleFilled(dl, V(cx + std::cos(ang) * rr * 0.6f, cy + std::sin(ang) * rr * 0.6f), rads[r] * s * 0.22f, pc_[r], 20);
				}
			}
			KKMenu::AddCircleFilled(dl, V(cx, cy), 10 * s, C(255, 210, 150, 0.6f + 0.4f * v.heat), 20);
			if (const float sq = t - v.squeezeT; sq >= 0.0f && sq < 0.6f) {  // 0.18.6: a ripple where she tightened
				KKMenu::AddCircle(dl, V(cx, cy), R * (0.7f + 0.6f * sq / 0.6f), C(255, 190, 215, 0.8f * (1.0f - sq / 0.6f)), 3.0f * s, 48);
			}
			// the key: lights while he draws back
			const float kx = cx - 55 * s, ky = cy + R + 14 * s;
			KKMenu::AddRectFilled(dl, V(kx, ky), V(kx + 110 * s, ky + 30 * s), v.pull ? C(255, 120, 165, 0.92f) : C(20, 0, 12, 0.8f));
			KKMenu::AddRect(dl, V(kx, ky), V(kx + 110 * s, ky + 30 * s), C(255, 220, 230, 0.9f), 1.5f * s);
			const std::string keyLabel = KeyName(g_settings.shimeKey ? g_settings.shimeKey : 0x2Au) + " 締める";
			KKMenu::AddText(dl, 18 * s, V(kx + 12 * s, ky + 5 * s), C(255, 255, 255, 1), keyLabel.c_str());
			// 0.18.8: climax control - the banner at his limit, and how far the "let him" hold has come
			if (v.brink) {
				const float bw = 560 * s, bh = 78 * s, bx = vp.x * 0.5f - bw * 0.5f, by = vp.y * 0.16f;
				const float glow = 0.55f + 0.45f * std::sin(t * 7.0f);
				KKMenu::AddRectFilled(dl, V(bx, by), V(bx + bw, by + bh), C(30, 0, 18, 0.72f));
				KKMenu::AddRect(dl, V(bx, by), V(bx + bw, by + bh), C(255, 150, 190, 0.5f + 0.5f * glow), 2.0f * s);
				KKMenu::AddText(dl, 28 * s, V(bx + 20 * s, by + 8 * s), C(255, 200, 220, 1), "限界 ― 彼はもう、すぐそこ");
				const std::string how = KeyName(g_settings.shimeKey ? g_settings.shimeKey : 0x2Au) + " 長押しで受け止める／離して焦らす";
				KKMenu::AddText(dl, 18 * s, V(bx + 20 * s, by + 44 * s), C(240, 220, 230, 0.95f), how.c_str());
				KKMenu::AddRectFilled(dl, V(bx, by + bh - 6 * s), V(bx + bw * v.holdT, by + bh), C(255, 230, 240, 0.95f));
			}
			if (v.edges > 0) {
				const std::string e = v.edgeMax > 0 ? std::format("寸止め {} / {}", v.edges, v.edgeMax) : std::format("寸止め {}", v.edges);
				KKMenu::AddText(dl, 18 * s, V(x0 + 230 * s, y0 + 16 * s), C(255, 220, 200, 0.95f), e.c_str());
			}
			// two hearts at the top, closing in as they fall in step
			const float hx = 34 * s * (1.0f - v.sync), hy = 42 * s;
			const float hr = 9 * s * (1.0f + (fx > 0.0f ? 0.35f * beat : 0.0f));  // 0.18.6: they beat
			KKMenu::AddCircleFilled(dl, V(vp.x * 0.5f - hx - 10 * s, hy), hr, C(255, 120, 160, 0.9f), 16);
			KKMenu::AddCircleFilled(dl, V(vp.x * 0.5f + hx + 10 * s, hy), hr, C(200, 150, 255, 0.9f), 16);
			if (v.sync > 0.95f && fx > 0.0f) {  // in perfect step: one glow round both
				KKMenu::AddCircle(dl, V(vp.x * 0.5f, hy), (30 + 8 * beat) * s, C(255, 200, 220, 0.5f * beat), 2.0f * s, 32);
			}
			// floating words
			for (auto& p : pops) {
				const float age = t - p.born;
				const float life = p.size > 55.0f ? 1.8f : 1.3f;
				if (age < 0.0f || age > life) {
					continue;
				}
				const float a = std::min({ 1.0f, age / 0.15f, (life - age) / 0.5f });
				const float sz = p.size * s;
				const float w = sz * 0.95f * static_cast<float>(p.text.size()) / 3.0f;
				const float x = vp.x * (0.76f + p.dx * 0.6f) - w * 0.5f, y = vp.y * (0.22f + p.y * 0.6f) - 26.0f * s * age;  // 0.18.42: to the right, off the bodies
				KKMenu::AddText(dl, sz, V(x + 2 * s, y + 3 * s), C(30, 0, 15, 0.6f * a), p.text.c_str());
				KKMenu::AddText(dl, sz, V(x, y), (p.col & 0x00FFFFFFu) | (static_cast<std::uint32_t>(a * 255.0f) << 24), p.text.c_str());
			}
		}

		// the F1 menu: a plain list of what the mod knows (until the 体の記録 screen exists)
		inline void __stdcall Record()
		{
			Womb::Data d;
			{
				std::scoped_lock l(Womb::g_lock);
				d = Womb::g_data;
			}
			static const char* kState[] = { "卵胞期", "排卵", "黄体期", "月経", "受精・着床", "妊娠（初期）", "妊娠（中期）", "妊娠（後期）", "回復期" };
			if (KKMenu::Button("体の記録の画面を開く")) {
				BodyToggle();
			}
			KKMenu::SameLine();
			if (KKMenu::Button("血統の書を開く")) {
				BookToggle();
			}
			KKMenu::SeparatorText("体の記録（簡易）");
			KKMenu::Text(std::format("周期：{}（{:.1f}日目）", d.state >= 0 && d.state <= 8 ? kState[d.state] : "?", d.daysIn).c_str());
			int bottles = 0;
			for (auto& x : g_dna) {
				if (auto it = x.tier ? RE::TESForm::LookupByID<RE::TESBoundObject>(x.item) : nullptr) {
					bottles += CountOf(RE::PlayerCharacter::GetSingleton(), it);
				}
			}
			KKMenu::Text(std::format("体内に残っている種：{}人分　最近の相手：{}", d.sperm, d.donor.empty() ? "―" : d.donor).c_str());
			if (!d.father.empty()) {
				KKMenu::Text(std::format("お腹の子の父親：{}", d.father).c_str());
			}
			KKMenu::Text(std::format("持っている精液の瓶：{}本", bottles).c_str());
			KKMenu::Text(std::format("使用済みの避妊具（瓶に移す前）：{}個", g_heldCondoms.size()).c_str());
			KKMenu::Text(RE::Calendar::GetSingleton()->GetDaysPassed() < g_aphUntil ? "媚薬：効いている" : "媚薬：なし");
			KKMenu::Text(Hair::Line().c_str());
			KKMenu::Text((std::string("純潔：") + (Body::Virgin() ? "あり" : Body::FirstLine())).c_str());
			if (Body::Virgin()) {
				if (KKMenu::Button("このキャラクターは、以前に経験がある（純潔なしにする）")) {
					Body::g_rec.pastDone = 1;
				}
			} else if (Body::g_rec.pastDone && !Body::g_rec.firstWho && Body::g_rec.front == 0) {
				if (KKMenu::Button("やっぱり純潔に戻す")) {
					Body::g_rec.pastDone = 0;
				}
			}
			KKMenu::SeparatorText("締め（最後の場面）");
			View v;
			{
				std::scoped_lock l(g_vlock);
				v = g_view;
			}
			KKMenu::Text(std::format("ぴったり {}／絡みつき {}／外し {}　量 ×{:.2f}", v.ok, v.kara, v.miss, g_mul).c_str());
			KKMenu::Text(g_settings.shimeGame ? "締めるミニゲーム：オン（MCM で切り替え）" : "締めるミニゲーム：オフ");
		}
	}

	// ------------------------------------------------------------------ 0.16.3
	// ---- he proposes something himself when asked for a plain vial
	void Propose(RE::FormID a_who)
	{
		auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
		if (!a) {
			return;
		}
		struct P
		{
			std::uint32_t msg;
			int           kind;  // 0 dance 1 panties 2 bare 3 mouth 4 hand
		};
		std::vector<P> c{ { PoolData::kPropDance, 0 }, { PoolData::kPropMouth, 3 }, { PoolData::kPropHand, 4 } };
		c.push_back(WearsPanties() ? P{ PoolData::kPropPants, 1 } : P{ PoolData::kPropBare, 2 });
		static std::mt19937 s_rng{ std::random_device{}() };
		const P pick = c[std::uniform_int_distribution<std::size_t>(0, c.size() - 1)(s_rng)];
		auto msg = RE::TESForm::LookupByID(Own(pick.msg));
		if (!msg) {
			CollectFrom(a);
			return;
		}
		CallMethod(msg, "Message", "Show",
			[a_who, pick](const RE::BSScript::Variable& v) {
				const int b = v.IsInt() ? v.GetSInt() : 1;
				auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
				if (!a) {
					return;
				}
				if (b != 0) {
					Notify("……「瓶だけでいいの」と首を振ると、彼は少し残念そうに笑った");
					g_amountMul = 0.8f;
					if (g_settings.soloScene && !a->IsChild()) {
						SceneCollect(a, true);
					} else {
						CollectFrom(a);
					}
					return;
				}
				switch (pick.kind) {
				case 0:
					AskWithShow(a_who, 1);
					break;
				case 1:
					AskWithShow(a_who, 0);
					break;
				case 2:
					AskWithShow(a_who, 2);
					break;
				case 3:
					g_amountMul = 1.4f;
					g_sceneOral = true;
					SceneCollect(a, false);
					break;
				default:
					g_amountMul = 1.2f;
					SceneCollect(a, false);
					break;
				}
			},
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
	}

	// ---- favours: a man asks something of her first, sensual ones (kept in the Favor faction rank)
	struct Favor
	{
		int         kind;  // 0 her worn panties, 1 come back with nothing underneath, 2 come back with the honey oil on,
		                   // 3 a vial of her own honey, 4 sit on his lap for a drink, 5 dance for him here
		const char* what;
		const char* line;
	};
	const Favor kFavors[] = {
		{ 0, "今履いている下着を、そのまま渡す", "「……その、今履いてるやつ。脱いで、そのままくれないか。温かいうちに」" },
		{ 1, "下に何も履かずに、また会いに来る", "「次に来る時は……下に何も履かずに来てくれ。それだけでいい」" },
		{ 2, "蜜の香油を（奥まで）塗ってから会いに来る", "「あの魔女の甘い香油、あるだろ。あれを塗って、匂わせて来てくれ」" },
		{ 3, "自分の蜜を小瓶に一本、持ってくる", "「……あんた自身の蜜が欲しい。小瓶に一本。交換だ」" },
		{ 4, "彼の膝に座って、一杯付き合う", "「俺の膝に座って、一杯付き合ってくれ。……それだけで、出そうな気がする」" },
		{ 5, "ここで一曲、踊って見せる", "「瓶もいいが、まずは目の前で踊ってくれ。ゆっくりな」" },
		{ 6, "彼の前で、服を一枚ずつ脱いで見せる", "「……服を、一枚ずつ。俺の目の前で脱いでいってくれ。急がなくていい」" },
		{ 7, "首筋に口づけをする", "「首筋に、口づけを一つ。……それで十分だ」" },
		{ 8, "宿の湯で、彼の背中を流す", "「宿の湯で、背中を流してくれないか。……手が届かなくてな」" },
		{ 9, "ほかの男の種の小瓶を、一本見せる", "「……聞いたぞ。他の男のも集めてるんだろ。見せてくれ。負けるわけにはいかない」" },
		{ 10, "避妊具を一つ持ってくる（それを着けて、する）", "「瓶じゃなく……避妊具を持ってきてくれ。それを着けて、あんたと。中身は好きにしていい」" },
		{ 11, "目の前で、香油を胸に塗って見せる", "「あの甘い香油を持ってきて、目の前で胸に塗ってみせてくれ」" },
		{ 12, "手を握って、目を見て、名前を呼ぶ", "「……笑うなよ。手を握って、俺の名前を呼んでくれ。それだけでいい」" },
		{ 13, "汗だくになるまで走ってから、会いに来る", "「次は、走ってきてくれ。息が上がって、汗の匂いがするくらい」" },
		{ 14, "夜更けに、もう一度会いに来る", "「昼間は人目がある。夜更けに、もう一度来てくれ」" },
		{ 15, "胸で挟んであげる", "「……その胸で、挟んでくれないか。最後は瓶に出す。約束だ」" },
		{ 16, "太ももで挟んであげる（入れない）", "「入れはしない。……太ももで、挟ませてくれ」" },
		{ 17, "後ろから、お尻で擦らせてあげる", "「後ろを向いてくれ。……尻に、擦りつけさせてほしい」" },
		{ 18, "下着越しに擦りつけさせてあげる", "「その下着の上から……擦らせてくれ。布一枚だけ、残したままで」" },
		{ 19, "脚を開いて見せる（彼は自分で、最後はそこへ）", "「脚を開いて、見せてくれ。触らない。俺は自分でする。……最後は、そこに出させてくれ」" },
		{ 20, "口で受け止めて、それを瓶に移す", "「口で、全部受け止めてくれ。……それを瓶に移すところまで、見せてほしい」" },
		{ 21, "人に見られるかもしれない場所で、口でする", "「ここじゃつまらない。……誰か通るかもしれない所で、してくれ」" },
		{ 22, "胸にかけさせてあげる（瓶にはそこから掬う）", "「その胸に、かけさせてくれ。瓶には……そこから掬えばいい」" },
	};
	void FavorAsk(RE::FormID a_who)
	{
		auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
		auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kFavorFaction));
		if (!a || !fac) {
			return;
		}
		static std::mt19937 s_rng{ std::random_device{}() };
		int i = std::uniform_int_distribution<int>(0, static_cast<int>(std::size(kFavors)) - 1)(s_rng);
		if ((i == 0 || i == 1) && !WearsPanties()) {  // nothing to take off / already bare: ask something else
			i = 4;
		}
		if (i == 18 && !WearsPanties()) {
			i = 16;
		}
		CallMethod(a, "Actor", "AddToFaction", nullptr, fac);
		CallMethod(a, "Actor", "SetFactionRank", nullptr, fac, static_cast<std::int32_t>(i + 1));
		Blush(8.0f);
		Notify(std::string(a->GetDisplayFullName() ? a->GetDisplayFullName() : "彼") + kFavors[i].line);
		Notify(std::string("頼まれごと：") + kFavors[i].what);
	}
	void FavorDone(RE::FormID a_who)
	{
		auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
		auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kFavorFaction));
		if (!a || !fac || !a->IsInFaction(fac)) {
			return;
		}
		const int i = a->GetFactionRank(fac, false) - 1;
		if (i < 0 || i >= static_cast<int>(std::size(kFavors))) {
			CallMethod(a, "Actor", "RemoveFromFaction", nullptr, fac);
			return;
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto collect = [a_who](float a_mul) {
			Later(1.5f, [a_who, a_mul] {
				if (auto a = RE::TESForm::LookupByID<RE::Actor>(a_who)) {
					g_amountMul = a_mul;
					if (g_settings.soloScene && !a->IsChild()) {
						SceneCollect(a, true);
					} else {
						CollectFrom(a);
					}
				}
			});
		};
		switch (kFavors[i].kind) {
		case 0:
			if (!WearsPanties()) {
				Notify("……今は、下着を履いていなかった");
				return;
			}
			if (auto worn = pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kModPelvisSecondary)) {
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(worn), static_cast<std::int32_t>(1), true,
					static_cast<RE::TESObjectREFR*>(a));
			}
			Blush(15.0f);
			Notify("物陰で脱いで、まだ温かい下着を彼の手に。……彼はそれを、大事そうに懐にしまった");
			collect(1.1f);
			break;
		case 1:
			if (WearsPanties()) {
				Notify("……まだ下着を履いている。約束は「何も履かずに」だった");
				return;
			}
			Blush(18.0f);
			Notify("彼の視線が、裾の奥を探るように落ちる。「……本当に、何も」");
			collect(1.15f);
			break;
		case 2:
			if (RE::Calendar::GetSingleton()->GetDaysPassed() >= g_aphUntil) {
				Notify("……香油の香りは、もうしない。蜜の香油を「奥まで」塗ってから来ないと");
				return;
			}
			Blush(15.0f);
			Notify("近づいただけで、彼の喉が鳴った。「……甘い。頭がおかしくなりそうだ」");
			collect(1.25f);
			break;
		case 3: {
			float mul = 1.0f;
			std::string name;
			if (!GiveBestHoney(a, &mul, &name)) {
				Notify("……蜜の小瓶を持っていなかった（『蜜取りの小瓶』で採れる）");
				return;
			}
			Blush(12.0f);
			Notify("「" + name + "」の小瓶を渡すと、彼は栓を抜いて、そっと香りを確かめた。「……交換だ」");
			collect(mul);
			break;
		}
		case 4:
			Fade(2.5f);
			Later(1.5f, [] {
				Blush(20.0f);
				Notify("彼の膝の上で、杯を傾ける。太ももに触れる手が、だんだん熱を帯びていく……");
			});
			collect(1.2f);
			break;
		case 5:
			CallMethod(a, "Actor", "RemoveFromFaction", nullptr, fac);
			Later(1.0f, [a_who] { AskWithShow(a_who, 1); });
			return;
		case 6:
			CallMethod(pc, "Actor", "UnequipItemSlot", nullptr, static_cast<std::int32_t>(32));
			Blush(18.0f);
			Notify("ゆっくりと、一枚ずつ。床に落ちる布の音に、彼の息が荒くなっていく");
			collect(1.2f);
			break;
		case 7:
			Blush(12.0f);
			Notify("彼の首筋に、そっと唇を寄せる。……脈が、跳ねたのがわかった");
			collect(1.1f);
			break;
		case 8:
			Fade(3.0f);
			Later(2.0f, [] {
				Blush(18.0f);
				Notify("湯気の中、泡立てた布で広い背中を流す。……振り向いた彼の目が、熱を帯びていた");
			});
			collect(1.15f);
			break;
		case 9: {
			const Dna* other = nullptr;
			for (auto& d : g_dna) {
				auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(d.item);
				if (d.tier > 0 && d.owner != a_who && it && CountOf(pc, it) > 0) {
					other = &d;
					break;
				}
			}
			if (!other) {
				Notify("……ほかの男の小瓶を持っていなかった");
				return;
			}
			Notify("小瓶を見せると、彼は灯りに透かして眉をひそめた。「……" + other->name + "か。……見てろ、俺の方が上だ」");
			collect(1.3f);
			break;
		}
		case 10: {
			bool has = false;
			auto inv = pc->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
			for (auto& [obj, data] : inv) {
				if (data.first > 0 && IsCondom(obj)) {
					has = true;
				}
			}
			if (!has) {
				Notify("……避妊具を持っていなかった");
				return;
			}
			CallMethod(a, "Actor", "RemoveFromFaction", nullptr, fac);
			Later(1.0f, [a_who] { AskWithCondom(a_who); });
			return;
		}
		case 11: {
			auto oil = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kAphOil));
			if (!oil || CountOf(pc, oil) < 1) {
				Notify("……蜜の香油を持っていなかった");
				return;
			}
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(oil), static_cast<std::int32_t>(1), true,
				static_cast<RE::TESObjectREFR*>(nullptr));
			Blush(20.0f);
			Notify("香油を手のひらで温めて、胸元に塗り広げていく。甘い匂いが立ちのぼり、彼は瞬きも忘れていた");
			collect(1.25f);
			break;
		}
		case 12:
			Blush(10.0f);
			Notify(std::string("彼の手を握って、目を見て、名前を呼ぶ。「……") + (a->GetDisplayFullName() ? a->GetDisplayFullName() : "") + "」……彼は照れたように笑った");
			collect(1.05f);
			break;
		case 13: {
			auto av = pc->AsActorValueOwner();
			const float base = std::max(1.0f, av->GetBaseActorValue(RE::ActorValue::kStamina));
			if (av->GetActorValue(RE::ActorValue::kStamina) / base > 0.5f) {
				Notify("……まだ息が上がっていない。走ってから来ないと（スタミナが半分以下）");
				return;
			}
			Blush(15.0f);
			Notify("息を切らして駆け寄ると、彼は首筋の汗の匂いを深く吸い込んだ");
			collect(1.15f);
			break;
		}
		case 14: {
			auto cal = RE::Calendar::GetSingleton();
			const float hour = cal ? cal->GetHour() : 12.0f;
			if (hour > 4.0f && hour < 20.0f) {
				Notify("……まだ明るい。夜更け（20時〜4時）に来ないと");
				return;
			}
			Blush(15.0f);
			Notify("夜更けの静けさの中、彼は扉を細く開けて、黙って手招きした");
			collect(1.2f);
			break;
		}
		case 15:
		case 16:
		case 17:
		case 18:
		case 19:
		case 20:
		case 21:
		case 22: {
			const int k = kFavors[i].kind;
			if (k == 18 && !WearsPanties()) {
				Notify("……下着を履いていない。「布一枚だけ」の約束だった");
				return;
			}
			if (k == 21) {  // someone must be around: another person within sight, outdoors or in a busy room
				bool someone = false;
				for (auto& h : RE::ProcessLists::GetSingleton()->highActorHandles) {
					auto o = h.get();
					if (o && o.get() != a && !o->IsPlayerRef() && !o->IsDead() && o->GetPosition().GetDistance(pc->GetPosition()) < 1500.0f) {
						someone = true;
						break;
					}
				}
				if (!someone) {
					Notify("……誰もいない。人の気配がある場所でないと、と彼は首を振った");
					return;
				}
			}
			static const char* acts[] = { "boobjob", "thighjob", "buttjob", "grindingpenis", "malemasturbation", "blowjob", "blowjob", "malemasturbation" };
			static const float muls[] = { 1.35f, 1.3f, 1.3f, 1.25f, 1.2f, 1.45f, 1.4f, 1.2f };
			static const char* lines[] = {
				"胸元をはだけて、彼を迎え入れる。……熱い脈動が、胸の谷間で跳ねた",
				"太ももを閉じて、彼を挟む。入れないまま、ゆっくりと擦れ合う",
				"後ろを向いて、腰を少し突き出す。……肌の上を、熱が何度も往復する",
				"下着一枚を隔てて、擦りつけられる。布越しの熱に、思わず声が漏れた",
				"脚を開いて、彼の視線を受け止める。触れられないのに、体の奥が疼いた",
				"彼の前に膝をつく。……最後の一滴まで、口で受け止めて",
				"物陰の向こうで、誰かの足音がする。……見つかるかもしれない、その緊張が熱を煽る",
				"胸元をはだけて、彼の前に。……肌の上に落ちた熱を、指でそっと小瓶へ",
			};
			const int j = k - 15;
			CallMethod(a, "Actor", "RemoveFromFaction", nullptr, fac);
			DonorCount(a);
			Blush(25.0f);
			Notify(lines[j]);
			Later(1.0f, [a_who, j] {
				auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
				if (!a) {
					return;
				}
				g_amountMul = muls[j];
				g_sceneAction = acts[j];
				SceneCollect(a, false);
			});
			return;
		}
		default:
			CallMethod(a, "Actor", "RemoveFromFaction", nullptr, fac);
			return;
		}
		CallMethod(a, "Actor", "RemoveFromFaction", nullptr, fac);
		DonorCount(a);
	}

	// ---- what other couples leave behind: OStim scenes without her
	struct Carrier
	{
		RE::FormID owner;
		double     day;
	};
	std::unordered_map<RE::FormID, Carrier> g_carriers;  // a woman who just took a man's seed (an NPC scene) -> whose, when
	bool WornCondom(RE::Actor* a, RE::TESForm** a_out)
	{
		auto inv = a->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
		for (auto& [obj, data] : inv) {
			if (data.second && data.second->IsWorn() && IsCondom(obj)) {
				if (a_out) {
					*a_out = obj;
				}
				return true;
			}
		}
		return false;
	}
	void OnNpcOrgasm(RE::FormID a_him, int a_tid)
	{
		auto him = RE::TESForm::LookupByID<RE::Actor>(a_him);
		if (!him || him->IsPlayerRef() || him->IsChild()) {
			return;
		}
		auto base = him->GetActorBase();
		if (!base || base->GetSex() != RE::SEX::kMale) {
			return;
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		const float dist = pc->GetPosition().GetDistance(him->GetPosition());
		const std::string name = him->GetDisplayFullName() ? him->GetDisplayFullName() : "?";
		if (WornCondom(him, nullptr)) {
			// a little later, he throws the used one away where he stands
			Later(5.0f, [a_him, name, dist] {
				auto him = RE::TESForm::LookupByID<RE::Actor>(a_him);
				auto misc = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kUsedCondom));
				if (!him || !misc) {
					return;
				}
				if (auto ref = him->PlaceObjectAtMe(misc, false)) {
					const float h = him->GetAngleZ();
					ref->SetPosition(him->GetPosition() + RE::NiPoint3{ std::sin(h + 1.2f) * 35.0f, std::cos(h + 1.2f) * 35.0f, 4.0f });
					g_droppedCondoms.push_back({ ref->GetFormID(), a_him, 0.8f });
					if (g_droppedCondoms.size() > 16) {
						g_droppedCondoms.erase(g_droppedCondoms.begin());
					}
					if (dist < 2500.0f) {
						Notify(name + "が、使い終わった避妊具を足元に捨てていった");
					}
				}
			});
			return;
		}
		// no condom: the woman with him carries it for a while
		CallStatic("OThread", "GetActor", [a_him, a_tid, name, dist](const RE::BSScript::Variable& v0) {
			auto first = AsForm(v0) ? AsForm(v0)->As<RE::Actor>() : nullptr;
			CallStatic("OThread", "GetActor", [a_him, first, name, dist](const RE::BSScript::Variable& v1) {
				auto second = AsForm(v1) ? AsForm(v1)->As<RE::Actor>() : nullptr;
				RE::Actor* her = nullptr;
				for (auto c : { first, second }) {
					if (c && c->GetFormID() != a_him && !c->IsPlayerRef() && c->GetActorBase() && c->GetActorBase()->GetSex() == RE::SEX::kFemale) {
						her = c;
					}
				}
				auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kCarrierFaction));
				if (!her || !fac) {
					return;
				}
				g_carriers[her->GetFormID()] = { a_him, GameDays() };
				CallMethod(her, "Actor", "AddToFaction", nullptr, fac);
				if (dist < 2500.0f) {
					Notify(std::string(her->GetDisplayFullName() ? her->GetDisplayFullName() : "彼女") + "の中に、" + name + "の種が残っている……");
				}
			}, a_tid, static_cast<std::int32_t>(1));
		}, a_tid, static_cast<std::int32_t>(0));
	}
	void ShareFrom(RE::FormID a_her)
	{
		auto her = RE::TESForm::LookupByID<RE::Actor>(a_her);
		auto it = g_carriers.find(a_her);
		auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kCarrierFaction));
		if (her && fac) {
			CallMethod(her, "Actor", "RemoveFromFaction", nullptr, fac);
		}
		if (it == g_carriers.end()) {
			Notify("……もう、ほとんど残っていなかった");
			return;
		}
		const RE::FormID owner = it->second.owner;
		g_carriers.erase(it);
		if (NeedVialMissing()) {
			return;
		}
		Fade(2.0f);
		Later(1.5f, [owner] {
			Blush(15.0f);
			Notify("物陰で、彼女の中に残っていたものを、小瓶にそっと受けた");
			g_amountMul = 0.6f;
			g_dnaToPlayer = true;
			GiveDna(owner);
		});
	}
	void CarrierTick()
	{
		auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kCarrierFaction));
		const double now = GameDays();
		for (auto it = g_carriers.begin(); it != g_carriers.end();) {
			if (now - it->second.day > 0.15) {  // a few hours: it is gone
				if (auto her = RE::TESForm::LookupByID<RE::Actor>(it->first); her && fac) {
					CallMethod(her, "Actor", "RemoveFromFaction", nullptr, fac);
				}
				it = g_carriers.erase(it);
			} else {
				++it;
			}
		}
	}
	class OrgasmSink : public RE::BSTEventSink<SKSE::ModCallbackEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* a_ev, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
		{
			if (!a_ev) {
				return RE::BSEventNotifyControl::kContinue;
			}
			// 0.18.64: Beeing Female commits a birth ("dhlp-Suspend") before it places the child, and ends it with "dhlp-Resume"
			if (a_ev->eventName == "dhlp-Suspend") {
				SKSE::GetTaskInterface()->AddTask([] { BirthPrep::Arm("Beeing Female birth start"); });
				return RE::BSEventNotifyControl::kContinue;
			}
			if (a_ev->eventName == "dhlp-Resume") {
				SKSE::GetTaskInterface()->AddTask([] { Later(30.0f, [] { if (BirthPrep::g_state.load() != 7) BirthPrep::Disarm("Beeing Female birth end"); }); });
				return RE::BSEventNotifyControl::kContinue;
			}
			// 0.18: the player's own thread (0) feeds 体の記録, and its end arms the control check
			if (static_cast<int>(a_ev->numArg) == 0) {
				if (a_ev->eventName == "ostim_thread_scenechanged") {
					const std::string sc(a_ev->strArg.c_str());
					SKSE::GetTaskInterface()->AddTask([sc] { Body::SceneChanged(sc); });
					return RE::BSEventNotifyControl::kContinue;
				}
				if (a_ev->eventName == "ostim_thread_start") {
					Body::g_threadFlags = 0;
					g_fetusQuiet = true;
					SKSE::GetTaskInterface()->AddTask([] { SpankFlow::ThreadStart(); });
					SKSE::GetTaskInterface()->AddTask([] { Night::Start(); Tired::Start(); Sweat::Start(); Ladies::Start(); Body::NotePlace(); });
					SKSE::GetTaskInterface()->AddTask([] { UndiesOff(); });
					SKSE::GetTaskInterface()->AddTask([] {
						CallStatic("OThread", "GetScene", [](const RE::BSScript::Variable& v) {
							if (v.IsString()) {
								const std::string sc(v.GetString());
								SKSE::GetTaskInterface()->AddTask([sc] { Body::SceneChanged(sc); });
							}
						}, static_cast<std::int32_t>(0));
					});
					return RE::BSEventNotifyControl::kContinue;
				}
				if (a_ev->eventName == "ostim_thread_end") {
					Later(5.0f, [] { g_fetusQuiet = false; });
					SKSE::GetTaskInterface()->AddTask([] { SpankFlow::ThreadEnd(); });
					SKSE::GetTaskInterface()->AddTask([] { Body::ThreadEnd(); Unstick::Ended(); UndiesOn(); Tired::End(); Sweat::End(); Ladies::End(); Night::End(); });
					return RE::BSEventNotifyControl::kContinue;
				}
			}
			if (a_ev->eventName != "ostim_actor_orgasm" || !a_ev->sender) {
				return RE::BSEventNotifyControl::kContinue;
			}
			auto a = a_ev->sender->As<RE::Actor>();
			const int tid = static_cast<int>(a_ev->numArg);
			if (a && tid == 0) {  // thread 0 is always the player's
				if (a->IsPlayerRef()) {
					SKSE::GetTaskInterface()->AddTask([] {
						++Body::g_rec.climax;
						Womb::Pop("快", "＋＋＋", Womb::Col(255, 120, 190, 1.0f));
						Lact::Climax();
						Tired::Climax();
						Sweat::Climax(RE::PlayerCharacter::GetSingleton());
						Ladies::Climax();
						Night::Climax();
						Sfx::Climax();
					});
				} else {
					SKSE::GetTaskInterface()->AddTask([id = a->GetFormID()] { Body::PartnerClimax(id); Sweat::Climax(RE::TESForm::LookupByID<RE::Actor>(id)); });
				}
			}
			if (!a || a->IsPlayerRef() || tid == 0) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const RE::FormID id = a->GetFormID();
			SKSE::GetTaskInterface()->AddTask([id, tid] { OnNpcOrgasm(id, tid); });
			return RE::BSEventNotifyControl::kContinue;
		}
	};
	OrgasmSink g_orgasmSink;

	// ---- Dibella arc, chapter 2: the handmaid's trials
	int g_dib2Score = 0;
	void Dib2Stage(std::int32_t a_stage) { QuestStage(QuestOf(PoolData::kDib2Quest), a_stage, { 10, 20, 30, 40 }, 50); }
	void Dib2(int a_what)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		switch (a_what) {
		case 0:
			g_dib2Score = 0;
			Dib2Stage(10);
			break;
		case 1:
			if (auto msg = RE::TESForm::LookupByID(Own(PoolData::kOil2Msg))) {
				CallMethod(msg, "Message", "Show",
					[](const RE::BSScript::Variable& v) {
						const int b = v.IsInt() ? v.GetSInt() : 2;
						Blush(10.0f);
						if (b == 0) {
							g_dib2Score += 2;
							Notify("リュシア「……ん。いい手ね。女神も、きっとそう言うわ」");
						} else if (b == 1) {
							g_dib2Score += 1;
							Notify("リュシア「っ……少し強いけれど、悪くないわ」");
						} else {
							Notify("リュシア「……女神は、焦る手を好まないわ。でも、合格にしてあげる」");
						}
						Dib2Stage(20);
					},
					0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
			}
			break;
		case 2: {  // the prayer dance: five bells, press Shift on each
			Anim(pc, "lda016");
			Notify("……リュシアの手拍子に合わせて、ゆっくりと舞い始める。鈴が鳴ったら、" + Shime::KeyName(g_settings.shimeKey ? g_settings.shimeKey : 0x2Au) + " を");
			auto hits = std::make_shared<int>(0);
			for (int k = 0; k < 5; ++k) {
				LaterSave(2.5f + 2.5f * k, [hits, k] {
					Notify("♪ 鈴");
					const bool already = Shime::g_shift.load();
					auto got = std::make_shared<bool>(false);
					for (int j = 1; j <= 7; ++j) {
						Later(0.1f * j, [hits, got, already] {
							if (!*got && Shime::g_shift.load() && !already) {
								*got = true;
								++*hits;
							}
						});
					}
					if (k == 4) {
						LaterSave(1.5f, [hits] {
							Anim(RE::PlayerCharacter::GetSingleton(), "IdleForceDefaultState");
							g_dib2Score += *hits >= 4 ? 2 : (*hits >= 2 ? 1 : 0);
							Notify(*hits >= 4 ? "リュシア「……見事。鈴の音が、あなたの体から鳴っているみたいだった」" :
							       *hits >= 2 ? "リュシア「悪くないわ。奉納の夜までに、もう少し」" :
							                    "リュシア「……ふふ、鈴よりあなたの方が先に鳴っていたわね」");
							Notify(std::format("鈴：{}／5", *hits));
							Dib2Stage(30);
						});
					}
				});
			}
			break;
		}
		case 3:
			if (auto msg = RE::TESForm::LookupByID(Own(PoolData::kSkin2Msg))) {
				CallMethod(msg, "Message", "Show",
					[](const RE::BSScript::Variable& v) {
						if ((v.IsInt() ? v.GetSInt() : 1) != 0) {
							Notify("リュシア「いいのよ。心が決まったら、また」");
							return;
						}
						Fade(3.0f);
						Later(1.5f, [] { Notify("リュシア「息は、吐きながら受け入れるの。……そう、吸う時に、きゅっと」"); });
						Later(5.0f, [] { Notify("リュシア「声は抑えなくていいわ。女神には、届かせるものだから」"); });
						LaterSave(8.5f, [] {
							Blush(20.0f);
							g_dib2Score += 1;
							Notify("リュシア「……今の声、女神にも届いたかしら」");
							Dib2Stage(40);
						});
					},
					0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
			}
			break;
		case 4:
			Fade(2.5f);
			LaterSave(2.0f, [] {
				Blush(15.0f);
				Notify("「この身を女神の侍女として捧げ、宿る命の道を照らします」――下腹部に、淡い金色の花の紋がふわりと浮かんだ");
				GiveItem(PoolData::kBell, 1);
				Gold(500);
				Notify(std::format("侍女の試し：{}点（奉納の夜の鈴が{}）", g_dib2Score, g_dib2Score >= 4 ? "やさしくなる" : "ふつう"));
				Dib2Stage(50);
			});
			break;
		}
	}

	// ---- Dibella arc, chapter 3: three candidates, placed by the innkeepers of Solitude, Riften and Falkreath
	void Dib3Stage(std::int32_t a_stage) { QuestStage(QuestOf(PoolData::kDib3Quest), a_stage, { 10, 20 }, 30); }
	int  Dib3Mask()
	{
		auto g = RE::TESForm::LookupByID<RE::TESGlobal>(Own(PoolData::kDib3Mask));
		return g ? static_cast<int>(g->value) : 0;
	}
	void Dib3Consent(int a_bit, const char* a_line)
	{
		auto g = RE::TESForm::LookupByID<RE::TESGlobal>(Own(PoolData::kDib3Mask));
		auto q = QuestOf(PoolData::kDib3Quest);
		if (!g || !q) {
			return;
		}
		const int m = static_cast<int>(g->value) | (1 << a_bit);
		g->value = static_cast<float>(m);
		Notify(a_line);
		CallMethod(q, "Quest", "SetObjectiveCompleted", nullptr, 10 + a_bit, true);
		if (m == 7) {
			LaterSave(2.0f, [] { Dib3Stage(20); });
		}
	}
	void Dib3Start()
	{
		Dib3Stage(10);
		if (auto q = QuestOf(PoolData::kDib3Quest)) {
			CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, 11, true, false);
			CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, 12, true, false);
		}
	}
	void CheckDibella3()
	{
		if (StageOf(PoolData::kDib3Quest) != 10) {
			return;
		}
		struct Spot
		{
			RE::FormID    keeper;
			std::uint32_t npc;
			int           bit;
		};
		static const Spot kSpots[] = { { 0x00013266, PoolData::kBard, 0 }, { 0x00013365, PoolData::kSmith, 1 }, { 0x00013655, PoolData::kMerc, 2 } };
		const int mask = Dib3Mask();
		for (auto& s : kSpots) {
			if (mask & (1 << s.bit)) {
				continue;
			}
			auto keeper = FindLoaded(s.keeper);
			if (keeper && !keeper->IsDead() && !FindLoaded(Own(s.npc))) {
				PlaceOwn(s.npc, keeper, 140.0f, 90.0f);
			}
		}
	}
	void Dib3(int a_what, RE::FormID a_who)
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		switch (a_what) {
		case 0:  // Celian sings
			if (auto msg = RE::TESForm::LookupByID(Own(PoolData::kCelianMsg))) {
				CallMethod(msg, "Message", "Show",
					[](const RE::BSScript::Variable& v) {
						if ((v.IsInt() ? v.GetSInt() : 0) == 0) {
							Dib3Consent(0, "セリアン「……ありがとう。君にそう言われると、本当にいい歌だった気がする。いいよ、女神の夜に行こう」");
						} else {
							Dib3Consent(0, "セリアン「……甘すぎる、か。ははっ、正直な人だ。そういう人の頼みなら、断れないな」");
						}
					},
					0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
			}
			break;
		case 1:  // Halvar grieves
			if (auto msg = RE::TESForm::LookupByID(Own(PoolData::kHalvarMsg))) {
				CallMethod(msg, "Message", "Show",
					[](const RE::BSScript::Variable& v) {
						if ((v.IsInt() ? v.GetSInt() : 0) == 0) {
							Fade(2.0f);
							Dib3Consent(1, "……長い沈黙のあと、ハルヴァルがぽつりと言った。「……ありがとう。女神の夜か。あいつも、笑って許すだろう」");
						} else {
							Dib3Consent(1, "ハルヴァル「……そうだな。あいつは、俺が腐っていくのを一番嫌がった。……行こう」");
						}
					},
					0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
			}
			break;
		case 2: {  // Zaid: arm wrestling
			auto av = pc->AsActorValueOwner();
			const float skill = std::max(av->GetActorValue(RE::ActorValue::kOneHanded), av->GetActorValue(RE::ActorValue::kTwoHanded));
			Fade(1.5f);
			if (skill >= 40.0f) {
				Later(1.5f, [] { Dib3Consent(2, "……卓が軋み、ザイードの拳が倒れた。「……っ、やるな。いいだろう、女神の夜とやらに付き合ってやる」"); });
			} else {
				Later(1.5f, [] { Notify("……ザイードの腕はびくともしなかった。「出直してこい。……それとも、酒でもおごるか？」（片手か両手の武器が40あれば勝てそうだ）"); });
			}
			break;
		}
		case 3: {  // Zaid: a drink instead
			auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0x0000000F);
			if (!gold || CountOf(pc, gold) < 200) {
				Notify("……200G 持っていなかった");
				break;
			}
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(gold), static_cast<std::int32_t>(200), false,
				static_cast<RE::TESObjectREFR*>(RE::TESForm::LookupByID<RE::Actor>(a_who)));
			Fade(2.0f);
			Later(1.5f, [] { Dib3Consent(2, "ザイード「……ふう、いい酒だった。わかった、女神の夜に行く。ただし、俺を選ばなかったら、もう一杯だ」"); });
			break;
		}
		}
	}

	// ------------------------------------------------------------------ 0.16.7: honey quality
	struct HoneyKind
	{
		std::uint32_t item;
		const char*   name;
		int           price;  // what Celestine pays
		float         mul;    // how much more a man gives for it (favours, exchange)
	};
	const HoneyKind kHoney[] = {
		{ PoolData::kHoneyThin, "薄い蜜", 20, 1.0f },
		{ PoolData::kHoneyVial, "蜜", 40, 1.1f },
		{ PoolData::kHoneyThick, "濃い蜜", 80, 1.2f },
		{ PoolData::kHoneyDrip, "滴るほどの蜜", 150, 1.3f },
		{ PoolData::kHoneyMix, "混ざりの小瓶", 250, 1.35f },
		{ PoolData::kHoneyPreg, "宿りの蜜", 300, 1.35f },
		{ PoolData::kHoneyBless, "祝福の蜜", 350, 1.4f },
		{ PoolData::kHoneyOvul, "排卵の蜜", 400, 1.45f },
	};
	// the best honey she carries (for a favour or an exchange); -1 = none
	int BestHoney()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		for (int i = static_cast<int>(std::size(kHoney)) - 1; i >= 0; --i) {
			auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(kHoney[i].item));
			if (it && CountOf(pc, it) > 0) {
				return i;
			}
		}
		return -1;
	}
	bool GiveBestHoney(RE::Actor* a_to, float* a_mul, std::string* a_name)
	{
		const int i = BestHoney();
		if (i < 0) {
			return false;
		}
		auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(kHoney[i].item));
		CallMethod(static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton()), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(it),
			static_cast<std::int32_t>(1), true, static_cast<RE::TESObjectREFR*>(a_to));
		*a_mul = kHoney[i].mul;
		*a_name = kHoney[i].name;
		return true;
	}
	// 0.18.16: the honey is taken in an existing solo animation (OStim / SexLab), like the other collections; the vial fills when it ends
	void TakeHoneyResult(float a_bonus);
	std::atomic_bool g_honeyBusy{ false };
	// the installed mods draw it: OSL Aroused's arousal makes Dripping When Aroused drip, Blush When Aroused blush and Wet Function glisten;
	// Squirt FX and OCum follow the scene's climax on their own
	void HoneyHeat()
	{
		Blush(25.0f);
		if (RE::TESDataHandler::GetSingleton()->LookupModByName("OSLAroused.esp")) {
			CallStatic("OSLAroused_ModInterface", "ModifyArousal", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), 40.0f, std::string("BF Heredity: honey"));
		}
	}
	void TakeHoney()
	{
		if (g_honeyBusy.exchange(true)) {
			GiveItem(PoolData::kHoneyTool, 1);
			return;
		}
		auto       pc = RE::PlayerCharacter::GetSingleton();
		auto       done = [](float a_bonus) { g_honeyBusy = false; TakeHoneyResult(a_bonus); };
		const bool ostim = RE::TESDataHandler::GetSingleton()->LookupModByName("OStim.esp") != nullptr;
		LoadSettings(false);
		const bool useOStim = ostim && g_settings.assistFramework != 1;
		if (useOStim) {
			std::vector<RE::Actor*> actors{ pc };
			CallStatic(
				"OLibrary", "GetRandomSceneWithAction",
				[done](const RE::BSScript::Variable& v) {
					const std::string scene = v.IsString() ? std::string(v.GetString()) : std::string();
					Log("honey: OStim solo scene '{}'", scene);
					if (scene.empty()) {
						done(0.0f);
						return;
					}
					std::vector<RE::Actor*> act{ RE::PlayerCharacter::GetSingleton() };
					CallStatic(
						"OThread", "QuickStart",
						[done](const RE::BSScript::Variable& t) {
							const int tid = t.IsInt() ? t.GetSInt() : -1;
							if (tid < 0) {
								done(0.0f);
								return;
							}
							Notify("……小瓶を傍らに置いて、そっと指を這わせる");
							HoneyHeat();
							WaitWhile([tid](std::function<void(bool)> a_answer) {
								CallStatic("OThread", "IsRunning", [a_answer](const RE::BSScript::Variable& r) { a_answer(r.IsBool() && r.GetBool()); }, static_cast<std::int32_t>(tid));
							},
								[done] { Later(1.5f, [done] { done(30.0f); }); });
						},
						act, scene, static_cast<RE::TESObjectREFR*>(nullptr));
				},
				actors, std::string("femalemasturbation"));
			return;
		}
		auto sl = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xD62, "SexLab.esm");
		if (sl) {
			RE::Actor* none = nullptr;
			const bool ok = CallMethod(sl, "SexLabFramework", "QuickStart",
				[done](const RE::BSScript::Variable&) {
					Notify("……小瓶を傍らに置いて、そっと指を這わせる");
					HoneyHeat();
					Later(4.0f, [done] {
						WaitWhile([](std::function<void(bool)> a_answer) {
							auto sl2 = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xD62, "SexLab.esm");
							CallMethod(sl2, "SexLabFramework", "IsActorActive", [a_answer](const RE::BSScript::Variable& r) { a_answer(r.IsBool() && r.GetBool()); },
								static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()));
						},
							[done] { Later(1.5f, [done] { done(30.0f); }); });
					});
				},
				static_cast<RE::Actor*>(pc), none, none, none, none, none, std::string("BFHHoney"), std::string("Masturbation"));
			if (ok) {
				return;
			}
		}
		done(0.0f);
	}
	void TakeHoneyResult(float a_bonus)
	{
		Womb::Data d;
		{
			std::scoped_lock l(Womb::g_lock);
			d = Womb::g_data;
		}
		const bool aph = RE::Calendar::GetSingleton()->GetDaysPassed() < g_aphUntil;
		float score = d.arousal + (aph ? 25.0f : 0.0f) + Shime::s_uzu * 20.0f + a_bonus;
		if (score < 10.0f) {
			Notify("……まだ、ほとんど濡れていない。もう少し昂ってから");
			GiveItem(PoolData::kHoneyTool, 1);
			return;
		}
		static std::mt19937 s_rng{ std::random_device{}() };
		std::uint32_t item = score < 25.0f ? PoolData::kHoneyThin : score < 55.0f ? PoolData::kHoneyVial : score < 80.0f ? PoolData::kHoneyThick : PoolData::kHoneyDrip;
		std::string line = score < 25.0f ? "……指先が少し湿る程度。小瓶の底に、薄く溜まった" :
		                   score < 55.0f ? "……とろりとした蜜が、小瓶の半分ほどを満たした" :
		                   score < 80.0f ? "……濃く、糸を引く蜜。小瓶を傾けても、なかなか落ちない" :
		                                   "……溢れるほどに。小瓶の口から、蜜が滴り落ちた";
		if (score >= 55.0f) {  // special kinds, only when she is far enough gone
			if (g_leak.on && g_leakOwner) {
				item = PoolData::kHoneyMix;
				auto owner = RE::TESForm::LookupByID<RE::Actor>(g_leakOwner);
				line = std::string("……自分の蜜と、") + (owner && owner->GetDisplayFullName() ? owner->GetDisplayFullName() : "彼") + "の残したものが、小瓶の中で混ざり合う";
			} else if (d.state == 1) {
				item = PoolData::kHoneyOvul;
				line = "……透き通って、長く糸を引く蜜。体が、今がその時だと告げている";
			} else if (d.state >= 4 && d.state <= 7) {
				item = PoolData::kHoneyPreg;
				line = "……甘く、とろりと重い蜜。お腹の奥の命が、香りを変えている";
			} else if (StageOf(PoolData::kDib2Quest) == 50 && std::uniform_real_distribution<float>(0, 1)(s_rng) < 0.35f) {
				item = PoolData::kHoneyBless;
				line = "……灯りに透かすと、淡い金色を帯びている。下腹部の花の紋が、ふっと温かくなった";
			}
		}
		const bool scene = a_bonus > 0.0f;
		if (scene && !g_leak.on && g_settings.leakTrail) {  // 0.18.17: clear honey runs down her thighs for a while
			g_trailVar = 3;
			TrailWear(1, 2);
			Later(6.0f, [] { if (!g_leak.on && g_trailVar == 3) TrailWear(1, 3); });
			Later(15.0f, [] { if (!g_leak.on && g_trailVar == 3) TrailWear(1, 4); });
			Later(45.0f, [] { if (!g_leak.on && g_trailVar == 3) { TrailOff(); g_trailVar = 0; } });
		}
		if (!scene) {
			Fade(2.0f);
		}
		Later(scene ? 0.1f : 1.5f, [item, line, score, aph, scene] {
			auto pc = RE::PlayerCharacter::GetSingleton();
			Blush(20.0f);
			Notify(line + (aph ? "（香油の甘い香りがする）" : ""));
			GiveItem(item, 1);
			Womb::Pop("蜜", Womb::Pluses(score >= 80.0f ? 3 : score >= 55.0f ? 2 : 1), Womb::Col(255, 215, 120, 1.0f));
			if (score >= 80.0f && !scene) {  // in a scene Squirt FX already follows her climax
				CallMethod(static_cast<RE::TESForm*>(pc), "Form", "SendModEvent", nullptr, std::string("SquirtFX_Squirt"), std::string(""), 1.0f);
			}
		});
	}
	void CelBuyHoney()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		int total = 0, n = 0;
		std::string best;
		for (auto& h : kHoney) {
			auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(h.item));
			const int c = it ? CountOf(pc, it) : 0;
			if (c <= 0) {
				continue;
			}
			CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(it), static_cast<std::int32_t>(c), true,
				static_cast<RE::TESObjectREFR*>(nullptr));
			total += c * h.price;
			n += c;
			best = h.name;
		}
		if (n == 0) {
			Notify("セレスティーヌ「……蜜の小瓶を、持っていないみたいね。はい、『蜜取りの小瓶』を二つ。昂っている時に使って。空の小瓶と蜂蜜でも作れるわ」");
			GiveItem(PoolData::kHoneyTool, 2);
			return;
		}
		Gold(total);
		Notify(std::format("セレスティーヌ「{}本……いちばんいいのは{}ね。（指先に取って、香りを確かめる）……ふふ、正直な体」　{}G", n, best, total));
	}

	// ------------------------------------------------------------------ 0.18.17: hide a vial inside, any time (F1 > BF Heredity > 小瓶を隠す)
	// the vial stays hers (so the quests and the seed's record still find it); while it is in, she walks with her legs closed and feels it
	namespace Stash
	{
		std::atomic<RE::FormID> g_slot[2]{ 0, 0 };  // 0 front, 1 back
		std::atomic_bool        g_busy{ false };
		const char*             kKey[2] = { "BFH.StashFront", "BFH.StashBack" };
		float                   g_since[2] = { 0, 0 };
		float                   Now() { return static_cast<float>(RE::GetDurationOfApplicationRunTime()) / 1000.0f; }

		void Store(int a_i)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			CallStatic("StorageUtil", "SetFormValue", nullptr, static_cast<RE::TESForm*>(pc), std::string(kKey[a_i]),
				RE::TESForm::LookupByID(g_slot[a_i].load()));
		}
		void Reset()
		{
			g_slot[0] = g_slot[1] = 0;
			g_busy = false;
		}
		void Load()
		{
			for (int i = 0; i < 2; ++i) {
				CallStatic(
					"StorageUtil", "GetFormValue",
					[i](const RE::BSScript::Variable& v) {
						auto f = AsForm(v);
						g_slot[i] = f ? f->GetFormID() : 0;
						if (f) {
							SKSE::GetTaskInterface()->AddTask([] { CarryInside(true); });
						}
					},
					static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string(kKey[i]), static_cast<RE::TESForm*>(nullptr));
			}
		}
		bool Any() { return g_slot[0] || g_slot[1]; }
		std::string NameOf(RE::FormID a_id)
		{
			auto f = RE::TESForm::LookupByID(a_id);
			const char* n = f ? f->GetName() : nullptr;
			return n && *n ? n : "小瓶";
		}
		void Hide(RE::FormID a_item, int a_i)
		{
			if (g_slot[a_i] || g_busy.exchange(true)) {
				return;
			}
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (pc->IsInCombat() || g_dnaBusy) {
				g_busy = false;
				Notify("……今は、それどころではない");
				return;
			}
			g_slot[a_i] = a_item;
			g_since[a_i] = static_cast<float>(GameDays());
			Store(a_i);
			Blush(20.0f);
			CarryInside(true);
			g_hideKeep = true;
			HideInsideAnim(a_item);
			Notify(a_i == 0 ? "……物陰で、そっと前に収める。小瓶の冷たさが、奥で体温に馴染んでいく" : "……後ろに、ゆっくり押し込む。歩くたびに、そこにあると思い知らされる");
			Later(4.0f, [] { g_busy = false; });
		}
		void TakeOut(int a_i, bool a_quiet = false)
		{
			const RE::FormID id = g_slot[a_i].exchange(0);
			if (!id) {
				return;
			}
			Store(a_i);
			if (!Any()) {
				CarryInside(false);
			}
			if (!a_quiet) {
				Blush(15.0f);
				Notify(a_i == 0 ? "……物陰で、そっと引き抜く。小瓶は、すっかり体温と同じ温かさになっていた" : "……ゆっくりと、後ろから取り出す。抜ける瞬間、思わず息が漏れた");
			}
		}
		void Tick()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			for (int i = 0; i < 2; ++i) {
				const RE::FormID id = g_slot[i].load();
				if (!id) {
					continue;
				}
				auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(id);
				if (!it || CountOf(pc, it) <= 0) {  // used, given, sold: it is not in her any more
					TakeOut(i, true);
					continue;
				}
				SprintFlavor(i + 2);
			}
			static float s_next = 0.0f;
			if (Any() && Now() > s_next) {  // now and then she feels it
				s_next = Now() + 240.0f + static_cast<float>(std::rand() % 240);
				static const char* kLines[] = { "……座ろうとして、動きが止まる。中のものが、角度を変えた", "……階段を上るたび、奥で小さく擦れる", "……誰にも気づかれていない。そう思うほど、意識してしまう" };
				Blush(8.0f);
				Notify(kLines[std::rand() % 3]);
			}
		}
		bool IsVial(RE::FormID a_id)
		{
			for (auto& d : g_dna) {
				if (d.item == a_id && d.tier > 0) {
					return true;
				}
			}
			for (auto& h : kHoney) {
				if (Own(h.item) == a_id) {
					return true;
				}
			}
			return false;
		}
		void __stdcall Menu()
		{
			KKMenu::SeparatorText("いま中にあるもの");
			for (int i = 0; i < 2; ++i) {
				const RE::FormID id = g_slot[i].load();
				std::string line = std::string(i == 0 ? "前：" : "後ろ：") + (id ? NameOf(id) : "（なし）");
				KKMenu::Text(line.c_str());
				if (id) {
					KKMenu::SameLine();
					if (KKMenu::Button(i == 0 ? "前から取り出す" : "後ろから取り出す")) {
						SKSE::GetTaskInterface()->AddTask([i] { TakeOut(i); });
					}
				}
			}
			KKMenu::SeparatorText("持っている小瓶");
			auto pc = RE::PlayerCharacter::GetSingleton();
			int  shown = 0;
			auto inv = pc->GetInventory([](RE::TESBoundObject& o) { return IsVial(o.GetFormID()); });
			for (auto& [obj, entry] : inv) {
				if (entry.first <= 0) {
					continue;
				}
				const RE::FormID id = obj->GetFormID();
				if (id == g_slot[0].load() || id == g_slot[1].load()) {
					continue;
				}
				++shown;
				KKMenu::Text(NameOf(id).c_str());
				if (!g_slot[0].load()) {
					KKMenu::SameLine();
					if (KKMenu::Button(("前に隠す##" + std::to_string(id)).c_str())) {
						SKSE::GetTaskInterface()->AddTask([id] { Hide(id, 0); });
					}
				}
				if (!g_slot[1].load()) {
					KKMenu::SameLine();
					if (KKMenu::Button(("後ろに隠す##" + std::to_string(id)).c_str())) {
						SKSE::GetTaskInterface()->AddTask([id] { Hide(id, 1); });
					}
				}
			}
			if (!shown) {
				KKMenu::Text("（隠せる小瓶を持っていない）");
			}
			KKMenu::TextWrapped("前と後ろに一本ずつ。中にある間は脚を閉じた歩き方になり、走ると反応が出ます。使ったり渡したりすると、自然に外れます。");
		}
	}

	// ------------------------------------------------------------------ 0.18.18: Celestine 13 "砂と鉄の札" - 3 Redguard and 3 Orc samples
	const ShelfRace kShelf13[2] = {
		{ 0x00013748, PoolData::kC13Redguard, "レッドガード", "……砂の札。瓶越しでも、熱いわ" },
		{ 0x00013747, PoolData::kC13Orc, "オーク", "……鉄の札。重い。手のひらに沈んでくるみたい" },
	};
	void Cel13Start()
	{
		auto q = QuestOf(PoolData::kCel13Quest);
		if (!q) {
			return;
		}
		QuestStage(q, 10, {}, 100);
		for (int i = 0; i < 2; ++i) {
			if (auto g = RE::TESForm::LookupByID<RE::TESGlobal>(Own(kShelf13[i].glob))) {
				CallMethod(q, "Quest", "UpdateCurrentInstanceGlobal", nullptr, g);
			}
			QuestObjectiveNative(q, 10 + i, false);
		}
	}
	void Cel13Give()
	{
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto q = QuestOf(PoolData::kCel13Quest);
		if (!q) {
			return;
		}
		int given = 0, done = 0;
		std::string said;
		for (int i = 0; i < 2; ++i) {
			auto g = RE::TESForm::LookupByID<RE::TESGlobal>(Own(kShelf13[i].glob));
			if (!g) {
				continue;
			}
			int have = static_cast<int>(g->value);
			for (auto& d : g_dna) {
				if (have >= 3) {
					break;
				}
				auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(d.item);
				if (d.race != kShelf13[i].race || d.tier <= 0 || !it) {
					continue;
				}
				while (have < 3 && CountOf(pc, it) > 0) {
					TakeForm(d.item, 1);
					++have;
					++given;
					if (said.empty()) {
						said = kShelf13[i].line;
					}
				}
			}
			g->value = static_cast<float>(have);
			CallMethod(q, "Quest", "UpdateCurrentInstanceGlobal", nullptr, g);
			if (have >= 3) {
				++done;
				QuestObjectiveNative(q, 10 + i, true);
			}
		}
		if (given == 0) {
			Notify("セレスティーヌ「……砂と鉄の札の瓶は、まだ持っていないみたいね。レッドガードと、オークの男の種よ」");
			return;
		}
		Gold(200 * given);
		Notify("セレスティーヌ「（小瓶を札の前に並べながら）" + said + "」");
		if (done == 2) {
			LaterSave(2.0f, [] {
				Gold(1500);
				GiveItem(PoolData::kCelReward, 3);
				QuestStage(QuestOf(PoolData::kCel13Quest), 100, {}, 100);
				Notify("セレスティーヌ「……熱い血と、重い血。この二つを混ぜたら、どんな子が生まれるのかしら」");
			});
		}
	}

	// ------------------------------------------------------------------ 0.18.18: Dibella chapter 4 "奉納の夜"
	void Dib4Stage(std::int32_t a_stage) { QuestStage(QuestOf(PoolData::kDib4Quest), a_stage, { 10, 20, 25, 30, 40 }, 50); }
	RE::TESGlobal* Dib4G(std::uint32_t a_id) { return RE::TESForm::LookupByID<RE::TESGlobal>(Own(a_id)); }
	bool Dib4Night()
	{
		auto cal = RE::Calendar::GetSingleton();
		const float h = cal ? cal->GetHour() : 12.0f;
		return h >= 20.0f || h < 4.0f;
	}
	// stage 10: at night by Lysia, the three are there
	void CheckDibella4()
	{
		if (StageOf(PoolData::kDib4Quest) != 10 || !Dib4Night()) {
			return;
		}
		auto pc = RE::PlayerCharacter::GetSingleton();
		auto lys = FindLoaded(Own(PoolData::kLysia));
		if (!lys || pc->GetPosition().GetDistance(lys->GetPosition()) > 1200.0f) {
			return;
		}
		const std::uint32_t who[3] = { PoolData::kBard, PoolData::kSmith, PoolData::kMerc };
		for (int i = 0; i < 3; ++i) {
			if (!FindLoaded(Own(who[i]))) {
				PlaceOwn(who[i], lys, -140.0f + 140.0f * i, 220.0f);
			}
		}
		Notify("香の煙の向こうで、三人の男が静かに待っていた");
		Dib4Stage(20);
	}
	void Dib4Advise()
	{
		auto msg = RE::TESForm::LookupByID(Own(PoolData::kDib4Msg));
		if (!msg) {
			return;
		}
		CallMethod(msg, "Message", "Show",
			[](const RE::BSScript::Variable& v) {
				int pick = v.IsInt() ? v.GetSInt() : 3;
				SKSE::GetTaskInterface()->AddTask([pick]() mutable {
					static const char* kWhy[] = { "「……美の徳。あの人の歌なら、子も歌うように笑うわね」", "「……情の徳。火を失った人に、もう一度火を。……女神もきっと喜ぶ」", "「……強の徳。この子が、何にも負けないように」" };
					if (pick < 0 || pick > 2) {
						pick = static_cast<int>(std::rand() % 3);
						Notify("リュシア「……わたしが選ぶのね。目を閉じて、鈴の音に聞くわ」");
					} else {
						Notify("リュシアはしばらく黙って、それから頷いた");
					}
					if (auto g = Dib4G(PoolData::kDib4Pick)) {
						g->value = static_cast<float>(pick);
					}
					static const char* kName[] = { "セリアン", "ハルヴァル", "ザイード" };
					Notify(std::string("リュシアは") + kName[pick] + "の手を取った。" + kWhy[pick]);
					Dib4Stage(25);
				});
			},
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	void Dib4Ritual()
	{
		Fade(4.0f);
		Blush(20.0f);
		Notify("鈴を鳴らし、温めた香油を二人の肩に垂らす。……聖堂の灯りが、ひとつずつ落とされていく");
		Later(3.0f, [] {
			Notify("鈴の音と、押し殺した吐息と、女神への祈り。……夜明け前、儀式は終わった");
			if (auto g = Dib4G(PoolData::kDib4Day)) {
				g->value = static_cast<float>(GameDays());
			}
			auto pick = Dib4G(PoolData::kDib4Pick);
			const std::uint32_t who[3] = { PoolData::kBard, PoolData::kSmith, PoolData::kMerc };
			const int           p = pick ? std::clamp(static_cast<int>(pick->value), 0, 2) : 0;
			for (int i = 0; i < 3; ++i) {  // the two who were not chosen go back to their inns
				if (i == p) {
					continue;
				}
				if (auto a = FindLoaded(Own(who[i]))) {
					CallMethod(static_cast<RE::TESObjectREFR*>(a), "ObjectReference", "Disable", nullptr, true);
				}
			}
			Dib4Stage(30);
		});
	}
	void Dib4Check()
	{
		const auto st = StageOf(PoolData::kDib4Quest);
		auto       day = Dib4G(PoolData::kDib4Day);
		const float since = day ? static_cast<float>(GameDays()) - day->value : 0.0f;
		if (st == 30) {
			if (since < 3.0f) {
				Notify("リュシア「……まだ分からないわ。女神は、急かされるのがお嫌いなの。三日は待って」");
				return;
			}
			Notify("リュシアはそっと下腹部に手を当てた。「……宿ったわ。女神の子よ」");
			if (day) {
				day->value = static_cast<float>(GameDays());
			}
			Dib4Stage(40);
		} else if (st == 40) {
			if (since < 7.0f) {
				Notify(std::format("リュシア「女神の子は、人よりずっと早く育つの。……あと{}日くらいかしら」", std::max(1, static_cast<int>(7.0f - since + 0.99f))));
				return;
			}
			Fade(3.0f);
			Later(2.0f, [] {
				Notify("リュシアの腕の中で、小さな命が泣いている。……女神の子が、生まれた");
				Notify("リュシア「この子の最初の祝福は、あなたに」――産毛を一房、お守りに編んでくれた");
				GiveItem(PoolData::kGoddessCharm, 1);
				Gold(2000);
				Dib4Stage(50);
			});
		}
	}

	// ------------------------------------------------------------------ 0.18.18: every man has his own wish (what he asks in return for his seed)
	// 0 money, 1 curious, 2 wants to watch, 3 her underwear, 4 her mouth, 5 bare (she may offer a condom), 6 shy, 7 a favour in return,
	// 8 a tuft of her hair, 9 her honey, 10 her breasts, 11 to spank her, 12 to touch her all over, 13 on her bottom, 14 on her chest, 15 to suck her breasts
	namespace Desire
	{
		int Pick(RE::Actor* a)
		{
			const RE::FormID base = a->GetActorBase() ? a->GetActorBase()->GetFormID() : a->GetFormID();
			std::uint32_t    h = base * 2654435761u;
			h ^= h >> 15;
			const auto race = a->GetRace() ? a->GetRace()->GetFormID() : 0;
			if (race == 0x00013747) {  // Orcs: bold
				static const int kOrc[] = { 5, 2, 4, 0, 5, 7, 8, 11, 12, 13, 15 };
				return kOrc[h % 11];
			}
			if (race == 0x00013748) {  // Redguards
				static const int kRg[] = { 0, 5, 2, 7, 4, 1, 9, 10, 11, 14, 15 };
				return kRg[h % 11];
			}
			static const int kAny[] = { 0, 1, 2, 3, 4, 5, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };  // bare is asked most often
			return kAny[h % 17];
		}
		void Assign(RE::Actor* a)
		{
			auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kDesireFaction));
			if (!fac || !a || a->IsPlayerRef() || a->IsChild()) {
				return;
			}
			auto base = a->GetActorBase();
			if (!base || base->IsFemale() || a->IsInFaction(fac)) {
				return;
			}
			const int r = Pick(a);
			a->AddToFaction(fac, static_cast<std::int8_t>(r));
			Log("desire: {:08X} wishes {}", a->GetFormID(), r);
		}
		// 0.18.24: some men are drawn to milk: while she lactates, that is what they ask for
		void MilkWish(RE::Actor* a)
		{
			auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(PoolData::kDesireFaction));
			if (!fac || !a || a->IsPlayerRef() || !a->IsInFaction(fac) || !Lact::Fan(a)) {
				return;
			}
			const int want = Lact::On() && Lact::Full() > 0.15f ? 16 : Pick(a);
			if (a->GetFactionRank(fac, false) == want) {
				return;
			}
			CallMethod(a, "Actor", "SetFactionRank", nullptr, static_cast<RE::TESFaction*>(fac), static_cast<std::int32_t>(want));
		}
		struct Sink : RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (!a_event || !a_event->opening || a_event->menuName != RE::DialogueMenu::MENU_NAME) {
					return RE::BSEventNotifyControl::kContinue;
				}
				SKSE::GetTaskInterface()->AddTask([] {
					auto mtm = RE::MenuTopicManager::GetSingleton();
					auto ref = mtm ? mtm->speaker.get() : RE::NiPointer<RE::TESObjectREFR>{};
					if (auto a = ref ? ref->As<RE::Actor>() : nullptr) {
						g_lastTalk = a->GetFormID();
						Assign(a);
						MilkWish(a);
						Brew::Stock(a);
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		Sink g_sink;
	}

	// 0.18.19-21: marks of our own on her skin (RaceMenu body overlays): the spanked bottom, fingers on her breasts, suck marks.
	// Each kind deepens while its action plays in the player's OStim scene and fades over game hours; one free overlay slot each.
	namespace Spank
	{
		struct Kind
		{
			const char* key;    // StorageUtil prefix
			const char* tex;    // textures\actors\character\BFHeredity\<tex><n>.dds
			int         vars;   // patterns
			float       fadeH;  // full -> gone, game hours
			float       rate;   // per second while the action plays
			float       level = 0.0f, shown = -1.0f;
			int         slot = -1, var = 1;
			bool        finding = false;
			double      last = 0.0;
		};
		Kind g_k[kKinds] = {
			{ "Spank", "spank", 5, 8.0f, 0.035f },
			{ "Grope", "grope", 3, 5.0f, 0.025f },
			{ "Suck", "hickey", 6, 60.0f, 0.02f },
			{ "Wet", "saliva", 1, 0.75f, 0.08f },  // 0.18.23: the wet sheen he leaves on her (glossy overlay), gone within the hour
			{ "Milk", "milkleak", 2, 1.5f, 0.01f },  // 0.18.24: milk beading and running from her nipples
			{ "Bite", "bite", 3, 36.0f, 0.0f },      // 0.18.25: tooth marks from a gentle bite, a day and a half
			{ "Oil", "oil", 31, 1000.0f, 0.0f },     // 0.18.54: where she rubbed the honey oil in (pattern = which places, set by Oil)
			{ "Mark", "arenamark", 3, 1.0e9f, 0.0f },  // 0.18.56: the arena mark on her lower belly (stage 1-3, set by Arena)
		};
		std::atomic_bool g_act[kKinds]{ false, false, false, false, false, false, false, false };
		float            g_shape = 0.0f, g_shapeShown = 0.0f;  // 0.18.23: the nipples drawn out a little after being sucked (body morphs)
		std::atomic_bool g_active{ false };  // kept for the old callers: spanking
		bool             g_loaded = false;
		float            g_level = 0.0f;     // mirror of the bottom's level (SpankAfter reads it)
		constexpr const char* kDefTex = "textures\\actors\\character\\overlays\\default.dds";

		float Level(int a_k) { return a_k >= 0 && a_k < kKinds ? g_k[a_k].level : 0.0f; }
		void  SetActive(int a_k, bool a_on)
		{
			if (a_k >= 0 && a_k < kKinds) g_act[a_k] = a_on;
			if (a_k == kButt) g_active = a_on;
		}
		RE::Actor* Pc() { return RE::PlayerCharacter::GetSingleton(); }
		bool       Female()
		{
			auto b = Pc()->GetActorBase();
			return b && b->GetSex() == RE::SEX::kFemale;
		}
		std::string Node(int a_i) { return "Body [Ovl" + std::to_string(a_i) + "]"; }
		std::string Tex(const Kind& k) { return std::format("textures\\actors\\character\\BFHeredity\\{}{}.dds", k.tex, std::clamp(k.var, 1, k.vars)); }
		void Save(int a_k)
		{
			auto&       k = g_k[a_k];
			auto        pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
			const std::string p = std::string("BFH.") + k.key;
			CallStatic("StorageUtil", "SetFloatValue", nullptr, pc, p + "Level", k.level);
			CallStatic("StorageUtil", "SetIntValue", nullptr, pc, p + "Slot", static_cast<std::int32_t>(k.slot));
			CallStatic("StorageUtil", "SetIntValue", nullptr, pc, p + "Var", static_cast<std::int32_t>(k.var));
		}
		bool NodeExists(int a_i);
		void Find(int a_k, int a_i);
		void Push(int a_k, float a_alpha, bool a_clear = false)
		{
			auto& k = g_k[a_k];
			if (k.slot < 0) {
				return;
			}
			if (!NodeExists(k.slot)) {  // 0.18.54: a slot saved by an older version that this RaceMenu does not have
				Log("marks: body overlay {} does not exist; looking again for {}", k.slot, k.key);
				k.slot = -1;
				if (!a_clear && !k.finding) {
					k.finding = true;
					Find(a_k, 11);
				}
				return;
			}
			auto              ref = static_cast<RE::TESObjectREFR*>(Pc());
			const std::string node = Node(k.slot);
			CallStatic("NiOverride", "AddOverlays", nullptr, ref);
			CallStatic("NiOverride", "AddNodeOverrideString", nullptr, ref, true, node, static_cast<std::int32_t>(9), static_cast<std::int32_t>(0),
				a_clear ? std::string(kDefTex) : Tex(k), true);
			CallStatic("NiOverride", "AddNodeOverrideInt", nullptr, ref, true, node, static_cast<std::int32_t>(7), static_cast<std::int32_t>(-1),
				static_cast<std::int32_t>(0xFFFFFF), true);
			CallStatic("NiOverride", "AddNodeOverrideFloat", nullptr, ref, true, node, static_cast<std::int32_t>(8), static_cast<std::int32_t>(-1),
				a_clear ? 0.0f : a_alpha, true);
			if (a_k == kWet || a_k == kMilk || a_k == kOil) {  // shine: glossiness (2) and specular strength (3) on this overlay only
				CallStatic("NiOverride", "AddNodeOverrideFloat", nullptr, ref, true, node, static_cast<std::int32_t>(2), static_cast<std::int32_t>(-1),
					a_clear ? 0.0f : 90.0f, true);
				CallStatic("NiOverride", "AddNodeOverrideFloat", nullptr, ref, true, node, static_cast<std::int32_t>(3), static_cast<std::int32_t>(-1),
					a_clear ? 0.0f : 2.5f, true);
			}
			CallStatic("NiOverride", "ApplyNodeOverrides", nullptr, ref);
			k.shown = a_clear ? 0.0f : a_alpha;
		}
		bool Taken(int a_slot, int a_self)
		{
			for (int j = 0; j < kKinds; ++j) {
				if (j != a_self && (g_k[j].slot == a_slot)) return true;
			}
			return false;
		}
		// a free body overlay, from the top down (SlaveTats and others fill from slot 0 up; 0/1 are Dynamic Spanking's)
		bool NodeExists(int a_i)  // 0.18.54: RaceMenu makes only as many body overlays as skee64.ini asks (6 by default)
		{
			auto root = Pc()->Get3D(false);
			if (!root) return true;  // not loaded: let NiOverride decide
			return root->GetObjectByName(Node(a_i)) != nullptr;
		}
		void Find(int a_k, int a_i)
		{
			while (a_i >= 2 && (Taken(a_i, a_k) || !NodeExists(a_i))) --a_i;
			if (a_i < 2) {
				g_k[a_k].finding = false;
				Log("marks: no free body overlay slot for {}", g_k[a_k].key);
				return;
			}
			CallStatic(
				"NiOverride", "GetNodeOverrideString",
				[a_k, a_i](const RE::BSScript::Variable& v) {
					std::string t = v.IsString() ? std::string(v.GetString()) : std::string();
					std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
					const bool free = t.empty() || t.find("default.dds") != std::string::npos || t.find("bfheredity") != std::string::npos;
					SKSE::GetTaskInterface()->AddTask([a_k, a_i, free] {
						if (!free || Taken(a_i, a_k)) {
							Find(a_k, a_i - 1);
							return;
						}
						auto& k = g_k[a_k];
						k.slot = a_i;
						k.finding = false;
						Log("marks: {} uses body overlay {}", k.key, a_i);
						Save(a_k);
						Push(a_k, std::clamp(k.level, 0.0f, 1.0f));
					});
				},
				static_cast<RE::TESObjectREFR*>(Pc()), true, Node(a_i), static_cast<std::int32_t>(9), static_cast<std::int32_t>(0));
		}
		void Hit(int a_k, float a_amount)
		{
			if (!Female()) {
				return;
			}
			auto& k = g_k[a_k];
			if (k.level < 0.05f) {  // a fresh round: a new pattern
				static std::mt19937 s_rng{ std::random_device{}() };
				k.var = std::uniform_int_distribution<int>(1, k.vars)(s_rng);
				k.shown = -1.0f;
			}
			k.level = std::clamp(k.level + a_amount, 0.0f, 1.0f);
			k.last = GameDays();
			if (a_k == kButt) g_level = k.level;
			if (k.slot < 0) {
				if (!k.finding) {
					k.finding = true;
					Find(a_k, 11);
				}
				return;
			}
			Push(a_k, k.level);
		}
		void Hit(float a_amount) { Hit(kButt, a_amount); }
		// 0.18.54: the oil's sheen: one pattern per set of places (bits: front, behind, breasts, bottom, thighs)
		void OilMask(int a_mask)
		{
			if (!Female()) return;
			auto& k = g_k[kOil];
			if (a_mask <= 0) {
				if (k.level > 0.0f || k.shown > 0.0f) {
					k.level = 0.0f;
					Push(kOil, 0.0f, true);
					Save(kOil);
				}
				return;
			}
			k.var = std::clamp(a_mask, 1, 31);
			k.level = 1.0f;
			k.last = GameDays();
			k.shown = -1.0f;
			if (k.slot < 0) {
				if (!k.finding) {
					k.finding = true;
					Find(kOil, 11);
				}
				return;
			}
			Push(kOil, 0.9f);
			Save(kOil);
		}
		// 0.18.56: the arena mark (0 gone, 1 faint, 2 seeded, 3 with child)
		void MarkSet(int a_stage)
		{
			if (!Female()) return;
			auto& k = g_k[kMark];
			if (a_stage <= 0) {
				if (k.level > 0.0f || k.shown > 0.0f) {
					k.level = 0.0f;
					Push(kMark, 0.0f, true);
					Save(kMark);
				}
				return;
			}
			k.var = std::clamp(a_stage, 1, 3);
			k.level = 1.0f;
			k.last = GameDays();
			k.shown = -1.0f;
			if (k.slot < 0) {
				if (!k.finding) {
					k.finding = true;
					Find(kMark, 11);
				}
				return;
			}
			Push(kMark, a_stage == 1 ? 0.7f : 0.95f);
			Save(kMark);
		}
		// 3BA sliders (the body must be built with morphs); names that don't exist are simply ignored
		void Shape(float a_v)
		{
			static const std::pair<const char*, float> kMorph[] = { { "NippleLength", 0.40f }, { "NipplePuffy_v2", 0.45f }, { "AreolaPull_v2", 0.30f }, { "NippleTip", 0.20f } };
			auto ref = static_cast<RE::TESObjectREFR*>(Pc());
			for (auto& [name, w] : kMorph) {
				if (a_v <= 0.0f) {
					CallStatic("NiOverride", "ClearBodyMorph", nullptr, ref, std::string(name), std::string("BFHeredity.Suck"));
				} else {
					CallStatic("NiOverride", "SetBodyMorph", nullptr, ref, std::string(name), std::string("BFHeredity.Suck"), w * a_v);
				}
			}
			CallStatic("NiOverride", "UpdateModelWeight", nullptr, ref);
			g_shapeShown = a_v;
		}
		void Tick()
		{
			if (!g_loaded || !Female()) {
				return;
			}
			const double now = GameDays();
			static int   s_n = 0;
			++s_n;
			for (int i = 0; i < kKinds; ++i) {
				auto& k = g_k[i];
				if (g_act[i].load()) {
					Hit(i, k.rate);
					k.last = now;
					if (s_n % 5 == 0 && i != kWet && i != kMilk) Body::Sensed(i);  // her body learns it: more arousal the more sensitive she has become
				} else if (i == kOil) {
					k.last = now;
					if (k.level > 0.0f && std::abs(0.9f - k.shown) >= 0.02f) Push(i, 0.9f);
					continue;
				} else if (k.level > 0.0f) {
					const double dt = now - k.last;
					if (dt > 0.0) {
						k.level = std::max(0.0f, k.level - static_cast<float>(dt * 24.0 / k.fadeH));
					}
					k.last = now;
					if (k.level <= 0.0f) {
						k.level = 0.0f;
						Push(i, 0.0f, true);
						Save(i);
						continue;
					}
				} else {
					k.last = now;
					continue;
				}
				// hickeys stay dark for the first part, then fade
				const float shownLv = i == kSuck ? std::min(1.0f, k.level * 1.6f) : k.level;
				if (std::abs(shownLv - k.shown) >= 0.02f) {
					Push(i, shownLv);
				}
				if (s_n % 10 == 0) {
					Save(i);
				}
			}
			g_level = g_k[kButt].level;
			{  // 0.18.54: a hard spanking can shake an egg loose (once per red bottom; likelier the more her hips have learned)
				static bool s_rolled = false;
				const float lv = g_k[kButt].level;
				if (lv >= 0.75f && !s_rolled && !SpankFlow::Active()) {
					s_rolled = true;
					const float ch = 0.08f + 0.20f * std::clamp(Body::g_rec.sensHip / 100.0f, 0.0f, 1.0f);
					AphOvulationRoll(ch, "spanking");
					Log("spank: ovulation roll {:.0f}%", ch * 100.0f);
				} else if (lv < 0.2f) {
					s_rolled = false;
				}
			}
			// 0.18.42: her voice - a sharp cry while she is slapped, a sweet one when sucked hard, a soft one under his hands.
			// Short and spaced out, so OStim's own moans still carry the scene.
			if (g_settings.reactVoice) {
				static int          s_next = 0;
				static std::mt19937 s_rng{ std::random_device{}() };
				auto R = [](int a, int b) { return a + static_cast<int>(s_rng() % static_cast<unsigned>(b - a + 1)); };
				if (s_n >= s_next) {
					auto pc = RE::PlayerCharacter::GetSingleton();
					if (g_act[kButt].load()) {
						Voice(pc, Heat::kHot);
						Blush(6.0f);
						s_next = s_n + R(3, 5);
					} else if (g_act[kSuck].load() && g_k[kSuck].level >= 0.35f) {
						Voice(pc, g_k[kSuck].level >= 0.7f ? Heat::kHot : Heat::kMedium);
						Blush(4.0f);
						s_next = s_n + R(5, 8);
					} else if (g_act[kGrope].load()) {
						Voice(pc, Heat::kMild);
						s_next = s_n + R(7, 10);
					}
				}
			}
			// the shape: drawn out while she is being sucked, settling back over about three game hours
			{
				static double s_last = now;
				const float   dt = static_cast<float>(std::max(0.0, now - s_last) * 24.0);
				s_last = now;
				if (g_act[kSuck].load()) {
					g_shape = std::min(1.0f, g_shape + 0.05f);
				} else if (g_shape > 0.0f) {
					g_shape = std::max(0.0f, g_shape - dt / 3.0f);
				}
				if (std::abs(g_shape - g_shapeShown) >= 0.03f || (g_shape == 0.0f && g_shapeShown > 0.0f)) {
					Shape(g_shape);
				}
			}
		}
		void Reset()
		{
			for (auto& k : g_k) {
				k.level = 0.0f;
				k.shown = -1.0f;
				k.slot = -1;
				k.finding = false;
			}
			for (auto& a : g_act) a = false;
			g_active = false;
			g_shape = 0.0f;
			g_shapeShown = 1.0f;  // clears any morph left from before the load on the first tick
			g_loaded = false;
			g_level = 0.0f;
		}
		void Load()
		{
			Reset();
			auto pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
			auto left = std::make_shared<std::atomic_int>(kKinds * 3);
			auto done = [left] {
				if (--(*left) == 0) {
					SKSE::GetTaskInterface()->AddTask([] {
						for (auto& k : g_k) {
							if (k.slot < 2 || k.slot > 11) k.slot = -1;
							k.var = std::clamp(k.var, 1, k.vars);
							k.last = GameDays();
							k.shown = -1.0f;  // re-push once (the 3D was rebuilt on load)
						}
						g_level = g_k[kButt].level;
						g_loaded = true;
					});
				}
			};
			for (int i = 0; i < kKinds; ++i) {
				const std::string p = std::string("BFH.") + g_k[i].key;
				CallStatic("StorageUtil", "GetFloatValue", [i, done](const RE::BSScript::Variable& v) { g_k[i].level = v.IsFloat() ? v.GetFloat() : 0.0f; done(); }, pc, p + "Level", 0.0f);
				CallStatic("StorageUtil", "GetIntValue", [i, done](const RE::BSScript::Variable& v) { g_k[i].slot = v.IsInt() ? v.GetSInt() : -1; done(); }, pc, p + "Slot", static_cast<std::int32_t>(-1));
				CallStatic("StorageUtil", "GetIntValue", [i, done](const RE::BSScript::Variable& v) { g_k[i].var = v.IsInt() ? v.GetSInt() : 1; done(); }, pc, p + "Var", static_cast<std::int32_t>(1));
			}
		}
	}


	// ------------------------------------------------------------------ 0.18.54: her special titles (gold), apart from her everyday one
	// From what was done to her and how her body is now: spanked, groped, sucked - how often, how sensitive, how it looks today.
	namespace SpTitle
	{
		struct T { std::string name; int prio; int bit; };  // bit: announced once (StorageUtil BFH.SpTitles)
		inline std::atomic<int> g_seen{ -1 };
		inline std::vector<T> All()
		{
			std::vector<T> v;
			if (const int sb = g_spankBred.load(); sb > 0) {
				static const char* k[] = { "紅桃の小娘", "打たれ咲きの孕み娘", "孕み尻の姫君" };
				v.push_back({ k[sb >= 5 ? 2 : sb >= 3 ? 1 : 0], 100, sb >= 5 ? 2 : sb >= 3 ? 1 : 0 });
			}
			if (auto kt = Kept::Title(); !kt.empty()) v.push_back({ kt, 90, -1 });
			const auto& r = Body::g_rec;
			auto tier = [&](int n, int a, int b, int c) { return n >= c ? 2 : n >= b ? 1 : n >= a ? 0 : -1; };
			if (int t = tier(r.spanked, 20, 100, 300); t >= 0) {
				static const char* k[] = { "お仕置き好きの娘", "叩かれ慣れた桃尻娘", "百叩きの姫君" };
				v.push_back({ k[t], 40 + t * 10, 3 + t });
			}
			if (int t = tier(r.groped, 20, 100, 300); t >= 0) {
				static const char* k[] = { "揉まれ育ちの娘", "揉みしだかれ乳の娘", "揉まれ尽くした豊乳姫" };
				v.push_back({ k[t], 40 + t * 10, 6 + t });
			}
			if (int t = tier(r.sucked, 20, 100, 300); t >= 0) {
				static const char* k[] = { "吸われ癖の娘", "吸われ乳首の娘", "乳吸われ姫" };
				v.push_back({ k[t], 40 + t * 10, 9 + t });
			}
			if (r.sensHip >= 70.0f) v.push_back({ "叩けば鳴く尻の娘", 55, 12 });
			if (r.sensBreast >= 70.0f) v.push_back({ "触れれば果てる胸の娘", 55, 13 });
			// how she looks today (no announcement)
			if (Spank::Level(Spank::kButt) >= 0.7f) v.push_back({ "今日は真っ赤なお尻", 70, -1 });
			if (Spank::Level(Spank::kSuck) >= 0.6f) v.push_back({ "吸い痕だらけの胸", 68, -1 });
			if (Spank::Level(Spank::kGrope) >= 0.6f) v.push_back({ "揉み痕の残る胸", 62, -1 });
			std::stable_sort(v.begin(), v.end(), [](const T& a, const T& b) { return a.prio > b.prio; });
			return v;
		}
		// now and then: a title newly earned is announced once
		void Tick()
		{
			if (g_seen.load() < 0) return;
			int seen = g_seen.load();
			for (auto& t : All()) {
				if (t.bit < 0 || (seen >> t.bit) & 1) continue;
				seen |= 1 << t.bit;
				Womb::Push(std::format("♥ 特殊称号「{}」 ♥", t.name).c_str(), "体に刻まれたものが、ひとつの名になった", Womb::Col(255, 200, 120, 1.0f));
				Blush(20.0f);
				break;  // one at a time
			}
			if (seen != g_seen.load()) {
				g_seen = seen;
				CallStatic("StorageUtil", "SetIntValue", nullptr, static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("BFH.SpTitles"), static_cast<std::int32_t>(seen));
			}
		}
		void Load()
		{
			g_seen = -1;
			CallStatic("StorageUtil", "GetIntValue", [](const RE::BSScript::Variable& v) { g_seen = v.IsInt() ? v.GetSInt() : 0; }, static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("BFH.SpTitles"), static_cast<std::int32_t>(0));
		}
	}

	void HipGrow(float a_by) { Body::Grow(Body::g_rec.sensHip, a_by); }
	// 0.18.24: milk. The injection (母乳分泌促進剤) makes her breasts fill and leak for a while; while she is with child (BF state 7/8)
	// it simply flows. Sucked, she is drunk from; at her climax her nipples spurt (Lactis, if installed) and run with milk.
	namespace Lact
	{
		double g_until = 0.0;   // game days: the injection wears off
		float  g_full = 0.0f;   // 0..1 how full her breasts are
		double g_last = 0.0;
		bool   g_loaded = false;
		float  g_shown = 0.0f;  // breast swell last pushed
		int    g_drinkTick = 0;
		bool   g_drankThisScene = false;
		bool Pregnant()
		{
			std::scoped_lock l(Womb::g_lock);
			return Womb::g_data.state == 7 || Womb::g_data.state == 8;
		}
		bool  On() { return GameDays() < g_until || Pregnant(); }
		float Full() { return g_full; }
		float HoursLeft() { return static_cast<float>(std::max(0.0, (g_until - GameDays()) * 24.0)); }
		bool  Fan(RE::Actor* a)
		{
			const RE::FormID base = a->GetActorBase() ? a->GetActorBase()->GetFormID() : a->GetFormID();
			std::uint32_t    h = (base ^ 0x5bd1e995u) * 2246822519u;
			h ^= h >> 13;
			return h % 5 == 0;  // about one man in five
		}
		RE::TESQuest* Lactis() { return RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xD61, "OninusLactis.esp"); }
		// 0.18.27: MilkFX (our OStrands fork) - real fluid from her nipples that lands on him and runs down skin
		bool MilkFX()
		{
			static int s_has = -1;
			if (s_has < 0) {
				std::error_code ec;
				s_has = std::filesystem::exists("Data/SKSE/Plugins/MilkFX.dll", ec) ? 1 : 0;
				Log("milk: MilkFX {}", s_has ? "found" : "not installed (Lactis particles only)");
			}
			return s_has == 1;
		}
		void Squirt(float a_sec, int a_level)
		{
			if (MilkFX()) {
				static const float kStrength[] = { 0.35f, 0.9f, 1.6f };
				SKSE::ModCallbackEvent ev{ "MilkFX_Lactate", "", kStrength[std::clamp(a_level, 0, 2)], RE::PlayerCharacter::GetSingleton() };
				SKSE::GetModCallbackEventSource()->SendEvent(&ev);
				if (a_level == 0) return;  // a small leak: the fluid alone
			}
			if (auto q = Lactis()) {
				CallMethod(q, "OninusLactis", "PlayNippleSquirt", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), a_sec,
					static_cast<std::int32_t>(std::clamp(a_level, 0, 2)));
			}
		}
		void Save()
		{
			auto pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
			CallStatic("StorageUtil", "SetFloatValue", nullptr, pc, std::string("BFH.LactUntil"), static_cast<float>(g_until));
			CallStatic("StorageUtil", "SetFloatValue", nullptr, pc, std::string("BFH.LactFull"), g_full);
		}
		void Swell(float a_v)  // fuller breasts, puffier nipples
		{
			auto ref = static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton());
			static const std::pair<const char*, float> kMorph[] = { { "Breasts", 0.14f }, { "NipplePuffy_v2", 0.25f }, { "AreolaSize", 0.12f } };
			for (auto& [name, w] : kMorph) {
				if (a_v <= 0.0f) {
					CallStatic("NiOverride", "ClearBodyMorph", nullptr, ref, std::string(name), std::string("BFHeredity.Milk"));
				} else {
					CallStatic("NiOverride", "SetBodyMorph", nullptr, ref, std::string(name), std::string("BFHeredity.Milk"), w * a_v);
				}
			}
			CallStatic("NiOverride", "UpdateModelWeight", nullptr, ref);
			g_shown = a_v;
		}
		// 0.18.28: when her milk comes in (the injection, or late in carrying): the camera comes round to her breasts, they swell,
		// white, then the film of the milk glands filling (inside_lactation.mp4), white, and back to her face
		void FilmEnd(int a_tries)
		{
			if (Video::Playing() && a_tries < 120) {
				Later(0.25f, [a_tries] { FilmEnd(a_tries + 1); });
				return;
			}
			Video::Veil(1.0f, 0.25f);
			Later(0.35f, [] {
				Video::Veil(0.0f, 0.7f);
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (pc && g_settings.camera) {
					Camera(pc, 2.6f, false, 0.0f, 1u << (30 - 30));  // her face
				}
				static const char* kLine[] = { "……胸が、熱く張って……", "……奥から、何か満ちてくる……", "……先が、じんとする……" };
				const char* line = kLine[std::rand() % 3];
				Later(0.9f, [line] { Womb::Push(line, "", Womb::Col(255, 236, 240, 1.0f)); });
			});
		}
		void Film()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!g_settings.camera || !pc || pc->IsInCombat() || !Video::Exists(L"inside_lactation")) {
				return;
			}
			Log("milk: the milk film");
			Camera(pc, 3.4f, true, 0.0f, 1u << (32 - 30));  // from behind, round to the front, onto her breasts
			Later(1.6f, [] { Swell(std::min(1.0f, g_full + 0.45f)); });  // they swell as it comes in
			Later(2.4f, [] { Video::Veil(1.0f, 0.6f); });
			Later(3.05f, [] {
				if (Video::Play(L"inside_lactation", true)) {
					Video::Veil(0.0f, 0.5f);
					Later(0.5f, [] { FilmEnd(0); });
				} else {
					Video::Veil(0.0f, 0.4f);
				}
			});
		}
		void Inject()
		{
			const double now = GameDays();
			const bool wasOn = On();
			g_until = std::max(g_until, now) + std::max(1.0f, g_settings.lactHours) / 24.0;
			g_full = std::max(g_full, 0.25f);
			g_last = now;
			Notify("……細い針が、胸の付け根に沈む。胸の奥が、じんと熱く張っていく");
			if (!wasOn) Later(1.2f, [] { Film(); });  // the first time it comes in, not on a top-up
			Womb::Pop("乳", "＋＋", Womb::Col(255, 236, 240, 1.0f));
			Blush(20.0f);
			Save();
		}
		bool Sucked() { return Spank::Level(Spank::kSuck) >= 0.0f && Spank::g_act[Spank::kSuck].load(); }
		// 0.18.26: 乳の滋養 - a man who drinks her milk is strengthened for a day: health and stamina up, and his seed is richer
		constexpr float kBuffAmt = 60.0f;
		bool Buffed(RE::FormID a_him)
		{
			const double now = GameDays();
			for (int i = 0; i < 8; ++i) {
				if (Body::g_rec.buffId[i] == a_him && Body::g_rec.buffUntil[i] > now) return true;
			}
			return false;
		}
		void Unbuff(int i)
		{
			if (auto a = RE::TESForm::LookupByID<RE::Actor>(Body::g_rec.buffId[i])) {
				auto av = a->AsActorValueOwner();
				av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kHealth, -kBuffAmt);
				av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kStamina, -kBuffAmt);
			}
			Log("milk: nourishment wore off {:08X}", Body::g_rec.buffId[i]);
			Body::g_rec.buffId[i] = 0;
			Body::g_rec.buffUntil[i] = 0.0;
		}
		void Buff(RE::FormID a_him)
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_him);
			if (!a) return;
			const double now = GameDays();
			for (int i = 0; i < 8; ++i) {
				if (Body::g_rec.buffId[i] == a_him) {  // already fed: it lasts longer
					Body::g_rec.buffUntil[i] = now + 1.0;
					return;
				}
			}
			int slot = -1;
			for (int i = 0; i < 8 && slot < 0; ++i) {
				if (Body::g_rec.buffId[i] == 0) slot = i;
			}
			if (slot < 0) {  // full: the one closest to wearing off makes room
				slot = 0;
				for (int i = 1; i < 8; ++i) {
					if (Body::g_rec.buffUntil[i] < Body::g_rec.buffUntil[slot]) slot = i;
				}
				Unbuff(slot);
			}
			auto av = a->AsActorValueOwner();
			av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kHealth, kBuffAmt);
			av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kStamina, kBuffAmt);
			Body::g_rec.buffId[slot] = a_him;
			Body::g_rec.buffUntil[slot] = now + 1.0;
			std::string name = a->GetDisplayFullName() ? a->GetDisplayFullName() : "彼";
			Later(3.0f, [name] {
				Notify(name + "の頬に赤みがさし、目に力が戻っていく（乳の滋養：体力・スタミナ＋60、種が濃くなる／1日）");
			});
			Log("milk: nourished {:08X} until {:.2f}", a_him, now + 1.0);
		}
		// 0.18.24: milk left around his mouth (a face overlay on him; OCum's mouth texture tinted milk-white), wiped off after a while
		std::map<RE::FormID, double> g_mouths;  // him -> game days it dries
		void MouthOn(RE::FormID a_him, float a_amount)
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_him);
			if (!a || a->IsPlayerRef()) return;
			auto ref = static_cast<RE::TESObjectREFR*>(a);
			const bool fem = a->GetActorBase() && a->GetActorBase()->GetSex() == RE::SEX::kFemale;
			const std::string node = "Face [Ovl5]";
			const char* tex = a_amount > 0.6f ? "textures\\CumOverlays\\Mouth3.dds" : "textures\\CumOverlays\\Mouth1.dds";
			CallStatic("NiOverride", "AddOverlays", nullptr, ref);
			CallStatic("NiOverride", "AddNodeOverrideString", nullptr, ref, fem, node, static_cast<std::int32_t>(9), static_cast<std::int32_t>(0), std::string(tex), false);
			CallStatic("NiOverride", "AddNodeOverrideInt", nullptr, ref, fem, node, static_cast<std::int32_t>(7), static_cast<std::int32_t>(-1), static_cast<std::int32_t>(0xF6F2E8), false);
			CallStatic("NiOverride", "AddNodeOverrideFloat", nullptr, ref, fem, node, static_cast<std::int32_t>(8), static_cast<std::int32_t>(-1), std::clamp(0.55f + a_amount * 0.4f, 0.0f, 0.95f), false);
			CallStatic("NiOverride", "AddNodeOverrideFloat", nullptr, ref, fem, node, static_cast<std::int32_t>(2), static_cast<std::int32_t>(-1), 80.0f, false);
			CallStatic("NiOverride", "AddNodeOverrideFloat", nullptr, ref, fem, node, static_cast<std::int32_t>(3), static_cast<std::int32_t>(-1), 2.0f, false);
			CallStatic("NiOverride", "ApplyNodeOverrides", nullptr, ref);
			g_mouths[a_him] = GameDays() + 2.0 / 24.0;  // two game hours
			Log("milk: on the mouth of {:08X}", a_him);
			Buff(a_him);
		}
		void MouthOff(RE::FormID a_him)
		{
			if (auto a = RE::TESForm::LookupByID<RE::Actor>(a_him)) {
				auto ref = static_cast<RE::TESObjectREFR*>(a);
				const bool fem = a->GetActorBase() && a->GetActorBase()->GetSex() == RE::SEX::kFemale;
				CallStatic("NiOverride", "RemoveNodeOverride", nullptr, ref, fem, std::string("Face [Ovl5]"), static_cast<std::int32_t>(9), static_cast<std::int32_t>(0));
				CallStatic("NiOverride", "AddNodeOverrideFloat", nullptr, ref, fem, std::string("Face [Ovl5]"), static_cast<std::int32_t>(8), static_cast<std::int32_t>(-1), 0.0f, false);
				CallStatic("NiOverride", "ApplyNodeOverrides", nullptr, ref);
			}
		}
		// whoever shares her scene (thread 0) gets it on his lips
		void Mouth(float a_amount)
		{
			auto ask = [a_amount](int i, auto&& self) -> void {
				CallStatic("OThread", "GetActor", [i, self, a_amount](const RE::BSScript::Variable& v) {
					auto a = AsForm(v) ? AsForm(v)->As<RE::Actor>() : nullptr;
					if (a && !a->IsPlayerRef()) {
						const RE::FormID id = a->GetFormID();
						SKSE::GetTaskInterface()->AddTask([id, a_amount] { MouthOn(id, a_amount); });
						return;
					}
					if (i < 2) self(i + 1, self);
				}, static_cast<std::int32_t>(0), static_cast<std::int32_t>(i));
			};
			ask(0, ask);
		}
		void Climax()
		{
			if (!On() || g_full < 0.12f) {
				return;
			}
			const float f = g_full;
			Squirt(2.5f + 4.0f * f, f > 0.6f ? 2 : 1);
			Spank::Hit(Spank::kMilk, 0.7f);
			Womb::Pop("乳", "＋＋＋", Womb::Col(255, 236, 240, 1.0f));
			if (Sucked()) {
				const int before = static_cast<int>(g_full * 100.0f);
				g_full = std::max(0.0f, g_full - 0.45f);
				if (!g_drankThisScene) {
					++Body::g_rec.milked;
					g_drankThisScene = true;
				}
				Notify(std::format("……ごくっ、ごくっ。彼は喉を鳴らして、溢れる乳を飲み干した（母乳 {}% → {}%）", before, static_cast<int>(g_full * 100.0f)).c_str());
				Mouth(0.9f);  // it overflowed his lips
				Later(6.0f, [] { Notify("……彼の口のまわりが、白く濡れている"); });
			} else {
				g_full = std::max(0.0f, g_full - 0.3f);
				Notify("……っ！　胸の先から、乳がほとばしる");
			}
			Save();
		}
		void Tick()
		{
			if (!g_loaded) {
				return;
			}
			const double now = GameDays();
			const float  hrs = static_cast<float>(std::max(0.0, now - g_last) * 24.0);
			g_last = now;
			const bool on = On();
			{
				static int s_wasPreg = -1;  // -1: not known yet (just loaded)
				const bool preg = Pregnant();
				if (s_wasPreg == 0 && preg && GameDays() >= g_until) {
					Notify("……胸の奥が張ってきた。乳が、出るようになったらしい");
					Later(1.0f, [] { Film(); });
				}
				s_wasPreg = preg ? 1 : 0;
			}
			if (on) {
				g_full = std::min(1.0f, g_full + hrs * (Pregnant() ? 0.08f : 0.12f));
			} else if (g_full > 0.0f) {
				g_full = std::max(0.0f, g_full - hrs * 0.5f);  // it dries up within a couple of hours
			}
			// drunk from while she is sucked
			if (on && Sucked() && g_full > 0.05f) {
				if (++g_drinkTick % 5 == 0) {
					g_full = std::max(0.0f, g_full - 0.06f);
					Womb::Pop("乳", "＋", Womb::Col(255, 236, 240, 1.0f));
					if (!g_drankThisScene) {
						++Body::g_rec.milked;
						g_drankThisScene = true;
						Notify("……吸われるたびに、胸の奥から乳がのぼってくる");
						Mouth(0.3f);
					}
					if (g_drinkTick % 10 == 0) Squirt(1.2f, 0);
				}
			} else if (!Sucked()) {
				g_drankThisScene = false;
			}
			for (int i = 0; i < 8; ++i) {
				if (Body::g_rec.buffId[i] != 0 && Body::g_rec.buffUntil[i] <= now) Unbuff(i);
			}
			for (auto it = g_mouths.begin(); it != g_mouths.end();) {
				if (now >= it->second) {
					MouthOff(it->first);
					it = g_mouths.erase(it);
				} else {
					++it;
				}
			}
			// men nearby who love milk learn of it before she speaks to them
			static int s_scan = 0;
			if (++s_scan % 3 == 0) {
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (auto pl = RE::ProcessLists::GetSingleton()) {
					for (auto& h : pl->highActorHandles) {
						auto a = h.get();
						if (a && a.get() != pc && a->GetPosition().GetDistance(pc->GetPosition()) < 900.0f) {
							Desire::MilkWish(a.get());
						}
					}
				}
			}
			// full breasts bead and run on their own
			Spank::SetActive(Spank::kMilk, on && (g_full > 0.7f || Sucked()));
			const float sw = on ? g_full : 0.0f;
			if (std::abs(sw - g_shown) >= 0.05f || (sw == 0.0f && g_shown > 0.0f)) {
				Swell(sw);
			}
			static int s_n = 0;
			if (++s_n % 15 == 0) {
				Save();
			}
		}
		void Reset()
		{
			g_until = 0.0;
			g_full = 0.0f;
			g_loaded = false;
			g_shown = 1.0f;  // clears a leftover swell on the first tick
			g_drankThisScene = false;
		}
		void Load()
		{
			Reset();
			auto pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
			CallStatic(
				"StorageUtil", "GetFloatValue",
				[pc](const RE::BSScript::Variable& v) {
					const double until = v.IsFloat() ? v.GetFloat() : 0.0;
					CallStatic(
						"StorageUtil", "GetFloatValue",
						[until](const RE::BSScript::Variable& w) {
							const float full = w.IsFloat() ? w.GetFloat() : 0.0f;
							SKSE::GetTaskInterface()->AddTask([until, full] {
								g_until = until;
								g_full = full;
								g_last = GameDays();
								g_loaded = true;
							});
						},
						pc, std::string("BFH.LactFull"), 0.0f);
				},
				pc, std::string("BFH.LactUntil"), 0.0f);
		}
	}

	// 0.18.25: some men nip while they suck. A bite leaves an oval of tooth marks; she flinches, gasps, flushes.
	// 0.18.42: 種の標本棚・乳の棚 - a painted cabinet window (F1 menu / MCM key). Seeds: every man whose seed she keeps in a
	// bottle, 「胎に注ぐ」 pours one (the same scene as using the bottle). Milk: she bottles her milk with an empty vial (the
	// flavour follows her body at that moment) and can give a bottle to the man she last spoke with.
	namespace Shelf
	{
		using V2 = KKMenu::ImVec2;
		inline std::uint32_t Cl(int r, int g, int b, float a) { return Womb::Col(r, g, b, a); }
		std::atomic<bool>* g_win = nullptr;
		int                g_tab = 0;  // 0 seeds, 1 milk
		int                g_sel = -1;
		int                g_page = 0;
		int                g_made = 0, g_given = 0, g_first = 0;
		std::unordered_map<RE::FormID, int> g_poured, g_got;
		std::string g_msg;
		struct Item
		{
			RE::FormID  item = 0, owner = 0;
			std::string name, race;
			int         count = 0, tier = 0, kind = 0;
			float       day = 0.0f;
		};
		std::vector<Item> g_items;
		const RE::FormID  kMilk[] = { PoolData::kMilkSweet, PoolData::kMilkRich, PoolData::kMilkMelt, PoolData::kMilkBitter, PoolData::kMilkFirst };
		const char*       kMilkName[] = { "甘い乳", "濃い乳", "とろける乳", "ほろ苦い乳", "初乳" };
		const wchar_t*    kMilkTex[] = { L"milk_sweet.png", L"milk_rich.png", L"milk_melt.png", L"milk_bitter.png", L"milk_first.png" };
		const char*       kMilkTaste[] = { "やさしく、ほんのり甘い", "とろりと濃く、こくがある", "とろけるように甘く、熱い", "少しだけ、ほろ苦い", "黄金色の、はじめての乳" };
		const char*       kMilkWhen[] = { "ふだんの日", "お腹の子が育ってきたころ", "火照っているとき・排卵の日", "気分が乗らない日", "はじめて搾ったとき（身ごもり・産後）" };

		std::string Save()
		{
			std::string out = std::format("1|{}|{}|{}|", g_made, g_given, g_first);
			for (auto& [k, v] : g_poured) out += std::format("{:X}={},", k, v);
			out += "|";
			for (auto& [k, v] : g_got) out += std::format("{:X}={},", k, v);
			CallStatic("StorageUtil", "SetStringValue", nullptr, static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("BFH.Shelf"), out);
			return out;
		}
		void Parse(const std::string& a)
		{
			g_made = g_given = g_first = 0;
			g_poured.clear();
			g_got.clear();
			std::vector<std::string> f;
			std::string              cur;
			for (char c : a) {
				if (c == '|') { f.push_back(cur); cur.clear(); } else cur += c;
			}
			f.push_back(cur);
			if (f.size() < 6 || f[0] != "1") return;
			g_made = std::atoi(f[1].c_str());
			g_given = std::atoi(f[2].c_str());
			g_first = std::atoi(f[3].c_str());
			auto map = [](const std::string& t, std::unordered_map<RE::FormID, int>& m) {
				std::size_t p = 0;
				while (p < t.size()) {
					const auto e = t.find(',', p);
					const auto kv = t.substr(p, e == std::string::npos ? std::string::npos : e - p);
					if (const auto q = kv.find('='); q != std::string::npos) {
						m[static_cast<RE::FormID>(std::strtoul(kv.substr(0, q).c_str(), nullptr, 16))] = std::atoi(kv.substr(q + 1).c_str());
					}
					if (e == std::string::npos) break;
					p = e + 1;
				}
			};
			map(f[4], g_poured);
			map(f[5], g_got);
		}
		void Load()
		{
			CallStatic(
				"StorageUtil", "GetStringValue",
				[](const RE::BSScript::Variable& v) {
					const std::string a = v.IsString() ? std::string(v.GetString()) : std::string();
					SKSE::GetTaskInterface()->AddTask([a] { Parse(a); });
				},
				static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton()), std::string("BFH.Shelf"), std::string());
		}
		std::string ManName(RE::FormID a_id, const std::string& a_fallback = {})
		{
			if (auto a = RE::TESForm::LookupByID<RE::Actor>(a_id)) {
				if (auto n = a->GetDisplayFullName(); n && *n) return n;
			}
			if (auto f = RE::TESForm::LookupByID(a_id); f && f->GetName() && *f->GetName()) return f->GetName();
			const auto p = a_fallback.find("の");
			return p != std::string::npos ? a_fallback.substr(0, p) : a_fallback;
		}
		void Refresh()
		{
			g_items.clear();
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return;
			if (g_tab == 0) {
				for (auto& d : g_dna) {
					auto obj = d.tier ? RE::TESForm::LookupByID<RE::TESBoundObject>(d.item) : nullptr;
					const int n = obj ? CountOf(pc, obj) : 0;
					if (n <= 0) continue;
					Item it;
					it.item = d.item;
					it.owner = d.owner;
					it.count = n;
					it.tier = d.tier;
					it.day = d.lastDay;
					it.name = ManName(d.owner, d.name);
					it.race = RaceName(RE::TESForm::LookupByID<RE::TESRace>(d.race));
					g_items.push_back(it);
				}
			} else {
				for (int k = 0; k < 5; ++k) {
					auto obj = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(kMilk[k]));
					const int n = obj ? CountOf(pc, obj) : 0;
					if (n <= 0) continue;
					Item it;
					it.item = Own(kMilk[k]);
					it.count = n;
					it.kind = k;
					it.name = kMilkName[k];
					g_items.push_back(it);
				}
			}
			if (g_sel >= static_cast<int>(g_items.size())) g_sel = -1;
			if (g_page * 15 >= static_cast<int>(g_items.size())) g_page = 0;
		}
		RE::Actor* Him()  // the man she last spoke with, if he is still close
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(g_lastTalk);
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!a || !pc || a->IsDead() || !a->Is3DLoaded() || !a->GetActorBase() || a->GetActorBase()->GetSex() != RE::SEX::kMale) return nullptr;
			return a->GetPosition().GetDistance(pc->GetPosition()) < 700.0f ? a : nullptr;
		}
		void Close()
		{
			if (g_win) g_win->store(false);
		}
		void Pour(const Item& it)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto obj = RE::TESForm::LookupByID<RE::TESBoundObject>(it.item);
			if (!pc || !obj) return;
			Close();
			g_shelfPour.insert(it.item);
			g_pendingDna.push_back(it.item);
			++g_poured[it.owner];
			Save();
			Log("shelf: pour {:08X} ({})", it.item, it.name);
		}
		int Flavor()
		{
			int st = 0, ar = 0;
			{
				std::scoped_lock l(Womb::g_lock);
				st = Womb::g_data.state;
				ar = static_cast<int>(Womb::g_data.arousal);
			}
			if (!g_first && (Lact::Pregnant() || st == 7 || st == 8)) return 4;
			if (st == 6 || st == 7) return 1;
			if (ar >= 70 || st == 1) return 2;
			if (ar < 15 && !Lact::Pregnant()) return 3;
			return 0;
		}
		void Milk()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto vial = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kEmptyVial));
			if (!pc || !vial) return;
			if (!Lact::On() || Lact::Full() < 0.3f) {
				g_msg = "……まだ、搾れるほど張っていない";
				return;
			}
			if (CountOf(pc, vial) <= 0) {
				g_msg = "空の小瓶がない";
				return;
			}
			const int k = Flavor();
			auto      bottle = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(kMilk[k]));
			if (!bottle) return;
			pc->RemoveItem(vial, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			pc->AddObjectToContainer(bottle, nullptr, 1, nullptr);
			Lact::g_full = std::max(0.0f, Lact::g_full - 0.3f);
			Lact::Save();
			if (k == 4) g_first = 1;
			++g_made;
			Save();
			Lact::Squirt(1.2f, 1);
			Voice(pc, Heat::kMild);
			Blush(8.0f);
			g_msg = std::format("……ぎゅっと搾ると、とろりと瓶に溜まっていく（{}）", kMilkName[k]);
			Womb::Pop("乳", "＋", Womb::Col(255, 236, 240, 1.0f));
			Log("shelf: milk bottled ({})", kMilkName[k]);
			Refresh();
		}
		void Give(const Item& it)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto him = Him();
			auto obj = RE::TESForm::LookupByID<RE::TESBoundObject>(it.item);
			if (!pc || !him || !obj) return;
			pc->RemoveItem(obj, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			++g_given;
			++g_got[him->GetFormID()];
			Save();
			Lact::Buff(him->GetFormID());
			static const char* kLine[] = { "「……お前の、か。ありがたく頂く」", "「まだ温かい……。大事に飲むよ」", "「こんなものを貰っていいのか？　……嬉しいな」" };
			static std::mt19937 s_rng{ std::random_device{}() };
			const std::string who = him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
			g_msg = std::format("{}{}", who, kLine[s_rng() % 3]);
			Notify(g_msg.c_str());
			Blush(10.0f);
			Refresh();
		}
		std::size_t Chars(const char* t)
		{
			std::size_t n = 0;
			for (auto p = reinterpret_cast<const unsigned char*>(t); *p; ++p) n += (*p & 0xC0) != 0x80;
			return n;
		}
		void TextC(void* dl, float size, V2 c, std::uint32_t col, const char* t)  // centred (Japanese is about one em wide)
		{
			const float w = size * 0.98f * static_cast<float>(Chars(t));
			KKMenu::AddText(dl, size, V2{ c.x - w * 0.5f, c.y - size * 0.55f }, col, t);
		}

		void __stdcall Render()
		{
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			KKMenu::SetNextWindowPos(V2{ 0, 0 });
			KKMenu::SetNextWindowSize(vp);
			if (!KKMenu::BeginFlags("##BFH_Shelf", 431)) {
				KKMenu::End();
				return;
			}
			auto        dl = KKMenu::WindowDrawList();
			const float s = std::min(vp.x / 1280.0f, vp.y / 720.0f);
			const float ox = (vp.x - 1280.0f * s) * 0.5f, oy = (vp.y - 720.0f * s) * 0.5f;
			auto        P = [&](float x, float y) { return V2{ ox + x * s, oy + y * s }; };
			const V2    mouse = KKMenu::MousePos();
			const bool  click = KKMenu::MouseClicked();
			auto        In = [&](float x0, float y0, float x1, float y1) {
                const V2 a = P(x0, y0), b = P(x1, y1);
                return mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y;
			};
			auto Btn = [&](float x0, float y0, float x1, float y1, const char* t, bool on) {
				const bool hov = on && In(x0, y0, x1, y1);
				KKMenu::AddRectFilled(dl, P(x0, y0), P(x1, y1), on ? (hov ? Cl(226, 84, 146, 1.0f) : Cl(178, 44, 104, 1.0f)) : Cl(120, 100, 110, 0.55f));
				KKMenu::AddRect(dl, P(x0, y0), P(x1, y1), Cl(255, 215, 150, on ? 0.95f : 0.4f), 2.0f * s);
				TextC(dl, 17 * s, P((x0 + x1) * 0.5f, (y0 + y1) * 0.5f), Cl(255, 245, 240, on ? 1.0f : 0.6f), t);
				return hov && click;
			};
			const auto dir = std::filesystem::current_path() / L"Data" / L"SKSE" / L"Plugins" / L"BFHeredity" / L"shelf";
			auto       Tex = [&](const wchar_t* n) { return BodyTex::Get((dir / n).wstring()); };
			KKMenu::AddRectFilled(dl, V2{ 0, 0 }, vp, Cl(6, 4, 8, 0.9f));
			if (auto t = Tex(g_tab == 0 ? L"shelf_dna.png" : L"shelf_milk.png")) {
				KKMenu::AddImage(dl, t, P(0, 0), P(1280, 720), 0xFFFFFFFF);
			}
			if (KKMenu::KeyPressed(526)) {  // Esc
				Close();
			}
			// tabs
			for (int t = 0; t < 2; ++t) {
				const float x0 = 560.0f + t * 128.0f;
				const bool  on = g_tab == t, hov = In(x0, 146, x0 + 120, 176);
				KKMenu::AddRectFilled(dl, P(x0, 146), P(x0 + 120, 176), on ? Cl(214, 70, 130, 1.0f) : (hov ? Cl(110, 40, 70, 0.95f) : Cl(60, 24, 40, 0.9f)));
				KKMenu::AddRect(dl, P(x0, 146), P(x0 + 120, 176), Cl(230, 190, 120, 0.9f), 2.0f * s);
				TextC(dl, 16 * s, P(x0 + 60, 161), Cl(255, 240, 235, 1.0f), t == 0 ? "種の標本棚" : "乳の棚");
				if (hov && click && !on) {
					g_tab = t;
					g_sel = -1;
					g_page = 0;
					g_msg.clear();
					Refresh();
				}
			}
			// numbers
			{
				std::string lab[4], val[4];
				if (g_tab == 0) {
					int bottles = 0, poured = 0, best = 0;
					RE::FormID who = 0;
					for (auto& it : g_items) bottles += it.count;
					for (auto& [k, v] : g_poured) {
						poured += v;
						if (v > best) { best = v; who = k; }
					}
					lab[0] = "集めた瓶", val[0] = std::format("{} 本", bottles);
					lab[1] = "種の主", val[1] = std::format("{} 人", g_items.size());
					lab[2] = "胎に注いだ", val[2] = std::format("{} 本", poured);
					lab[3] = "いちばん注いだ種", val[3] = who ? ManName(who) : "―";
				} else {
					int have = 0, best = 0;
					RE::FormID who = 0;
					for (auto& it : g_items) have += it.count;
					for (auto& [k, v] : g_got) if (v > best) { best = v; who = k; }
					lab[0] = "搾った瓶", val[0] = std::format("{} 本", g_made);
					lab[1] = "贈った瓶", val[1] = std::format("{} 本", g_given);
					lab[2] = "いま持っている", val[2] = std::format("{} 本", have);
					lab[3] = "いちばんの乳好き", val[3] = who ? ManName(who) : "―";
				}
				for (int i = 0; i < 4; ++i) {
					const float cx = 542.0f + i * 204.0f;
					TextC(dl, 15 * s, P(cx, 44), Cl(255, 215, 232, 1.0f), lab[i].c_str());
					TextC(dl, 26 * s, P(cx, 82), Cl(255, 238, 200, 1.0f), val[i].c_str());
				}
			}
			// the shelves
			const int n = static_cast<int>(g_items.size());
			static const float kBase[] = { 354.0f, 514.0f, 674.0f };
			if (n == 0) {
				TextC(dl, 20 * s, P(422, 440), Cl(255, 220, 232, 0.85f), g_tab == 0 ? "まだ、集めた種の瓶がない" : "まだ、搾った乳の瓶がない");
			}
			for (int i = 0; i < 15; ++i) {
				const int idx = g_page * 15 + i;
				if (idx >= n) break;
				const auto& it = g_items[idx];
				const float cx = 120.0f + 151.0f * (i % 5), base = kBase[i / 5];
				const bool  hov = In(cx - 50, base - 130, cx + 50, base + 14), sel = idx == g_sel;
				if (sel || hov) KKMenu::AddCircleFilled(dl, P(cx, base - 60), (sel ? 70.0f : 58.0f) * s, Cl(255, 150, 200, sel ? 0.32f : 0.16f), 40);
				const wchar_t* tn = g_tab == 0 ? (it.tier >= 100 ? L"dna_100.png" : it.tier >= 50 ? L"dna_50.png" : L"dna_30.png") : kMilkTex[it.kind];
				if (auto t = Tex(tn)) KKMenu::AddImage(dl, t, P(cx - 40, base - 133), P(cx + 40, base), 0xFFFFFFFF);
				if (it.count > 1) {
					KKMenu::AddCircleFilled(dl, P(cx + 34, base - 118), 13 * s, Cl(176, 40, 100, 1.0f), 24);
					TextC(dl, 13 * s, P(cx + 34, base - 118), Cl(255, 255, 255, 1.0f), std::format("{}", it.count).c_str());
				}
				TextC(dl, 13 * s, P(cx, base + 2), Cl(255, 232, 190, 1.0f), it.name.c_str());
				if (hov && click) {
					g_sel = sel ? -1 : idx;
					g_msg.clear();
				}
			}
			const int pages = (n + 14) / 15;
			if (pages > 1) {
				if (g_page > 0 && Btn(48, 420, 78, 460, "◀", true)) { --g_page; g_sel = -1; }
				if (g_page < pages - 1 && Btn(766, 420, 796, 460, "▶", true)) { ++g_page; g_sel = -1; }
				TextC(dl, 13 * s, P(422, 694), Cl(255, 220, 200, 0.9f), std::format("{} / {}", g_page + 1, pages).c_str());
			}
			// the detail panel
			const auto INK = Cl(70, 14, 40, 1.0f), SUB = Cl(150, 100, 60, 1.0f), HOT = Cl(194, 48, 111, 1.0f);
			if (g_sel >= 0 && g_sel < n) {
				const auto& it = g_items[g_sel];
				TextC(dl, 24 * s, P(1048, 168), HOT, (g_tab == 0 ? std::format("～ {}の種 ～", it.name) : std::format("～ {} ～", it.name)).c_str());
				KKMenu::AddCircleFilled(dl, P(1048, 300), 92 * s, Cl(255, 170, 200, 0.28f), 48);
				const wchar_t* tn = g_tab == 0 ? (it.tier >= 100 ? L"dna_100.png" : it.tier >= 50 ? L"dna_50.png" : L"dna_30.png") : kMilkTex[it.kind];
				if (auto t = Tex(tn)) KKMenu::AddImage(dl, t, P(988, 196), P(1108, 396), 0xFFFFFFFF);
				std::vector<std::pair<std::string, std::string>> rows;
				if (g_tab == 0) {
					const char* thick = it.tier >= 100 ? "濃い" : it.tier >= 50 ? "ふつう" : "うすい";
					const float ago = static_cast<float>(GameDays()) - it.day;
					rows = { { "種族", it.race.empty() ? "―" : it.race }, { "濃さ", std::format("{}%（{}）", it.tier, thick) },
						{ "集めたのは", it.day > 0 ? (ago < 1.0f ? std::string("きょう") : std::format("{:.0f}日前", ago)) : std::string("―") },
						{ "持っている", std::format("{} 本", it.count) }, { "胎に注いだ", std::format("{} 本", g_poured.count(it.owner) ? g_poured[it.owner] : 0) } };
				} else {
					rows = { { "味", kMilkTaste[it.kind] }, { "できるとき", kMilkWhen[it.kind] }, { "持っている", std::format("{} 本", it.count) },
						{ "飲むと", "スタミナが少し戻る" }, { "贈ると", "母乳好きの男が喜ぶ" } };
				}
				for (std::size_t r = 0; r < rows.size(); ++r) {
					const float y = 418.0f + r * 30.0f;
					KKMenu::AddText(dl, 15 * s, P(872, y), SUB, rows[r].first.c_str());
					KKMenu::AddText(dl, 17 * s, P(980, y - 1), INK, rows[r].second.c_str());
					KKMenu::AddLine(dl, P(872, y + 24), P(1224, y + 24), Cl(201, 160, 90, 0.35f), 1.0f * s);
				}
				if (g_tab == 0) {
					if (Btn(898, 580, 1198, 620, "♥ 胎に注ぐ ♥", true)) Pour(it);
				} else {
					auto him = Him();
					const std::string lab = him ? std::format("{}に贈る", him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼") : std::string("贈る相手がいない（話しかけてから）");
					if (Btn(898, 580, 1198, 620, lab.c_str(), him != nullptr)) Give(it);
				}
			} else {
				TextC(dl, 18 * s, P(1048, 300), SUB, "瓶を選ぶと、ここに詳しく出る");
				if (g_tab == 1) {
					TextC(dl, 15 * s, P(1048, 340), SUB, "空の小瓶で、乳を搾って瓶にできる");
					TextC(dl, 15 * s, P(1048, 366), SUB, "味は、搾ったときの体の具合で変わる");
				}
			}
			if (g_tab == 1) {
				auto        pc = RE::PlayerCharacter::GetSingleton();
				auto        vial = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kEmptyVial));
				const int   vials = pc && vial ? CountOf(pc, vial) : 0;
				const bool  can = Lact::On() && Lact::Full() >= 0.3f && vials > 0;
				const std::string lab = std::format("乳を搾る（空の小瓶 {}本）", vials);
				if (Btn(898, 532, 1198, 572, lab.c_str(), can)) Milk();
			}
			if (!g_msg.empty()) TextC(dl, 14 * s, P(1048, 640), HOT, g_msg.c_str());
			if (Btn(988, 656, 1108, 688, "閉じる", true)) Close();
			KKMenu::End();
		}
		void Toggle()
		{
			if (!g_win) return;
			const bool open = !g_win->load();
			if (open) {
				g_sel = -1;
				g_page = 0;
				g_msg.clear();
				Refresh();
			}
			g_win->store(open);
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
		void __stdcall Menu()
		{
			if (KKMenu::Button("種の標本棚・乳の棚を開く")) Toggle();
			if (KKMenu::Button("血統の依頼を開く")) SKSE::GetTaskInterface()->AddTask([] { Kin::Open(); });
			KKMenu::TextWrapped("集めた種の瓶を眺めて胎に注いだり、空の小瓶で母乳を搾って瓶にしたりできる。MCM の「標本棚のキー」でも開ける。");
		}
	}
	void ShelfToggle() { Shelf::Toggle(); }

	// 0.18.42: hand-lettered onomatopoeia at the place on her body where the sound happens (bottom, breasts, hips), joined to it
	// by a dotted line, never over the bodies. Positions are worked out on the game thread (every 50 ms) and only drawn by the HUD.
	// 0.18.43: 血統の書 - the painted book of her bloodline. A cover (her, her titles, the men she bound herself to) and one
	// page per man in his race's colours: their portraits, the children, his card, her murmur and the record of their union.
	// 0.18.54: crisp text for the books: drawn by GDI at the exact pixel size (the menu font is baked small and blurs when
	// scaled). Returns the width in screen pixels; falls back to the menu font.
	float SharpText(void* a_dl, KKMenu::ImVec2 a_p, float a_px, std::uint32_t a_col, const std::string& a_t, float a_alignX = 0.0f)
	{
		if (a_t.empty()) return 0.0f;
		const int px = std::max(6, static_cast<int>(std::lround(a_px)));
		BodyTex::Line ln;
		if (!BodyTex::Text(a_t, px, px >= 26, ln)) {
			KKMenu::AddText(a_dl, a_px, a_p, a_col, a_t.c_str());
			return a_px * 0.98f * static_cast<float>(a_t.size()) / 3.0f;
		}
		const float x = std::floor(a_p.x - ln.w * a_alignX), y = std::floor(a_p.y + (px - ln.h) * 0.5f);
		KKMenu::AddImage(a_dl, ln.srv, KKMenu::ImVec2{ x, y }, KKMenu::ImVec2{ x + ln.w, y + ln.h }, a_col);
		return static_cast<float>(ln.w);
	}
	namespace BookVoice
	{
		inline void __stdcall Hud()
		{
			if (!g_open.load() || Key() == 0) return;
			auto       dl = KKMenu::ForegroundDrawList();
			const auto vp = KKMenu::MainViewportSize();
			if (!dl || vp.x <= 0) return;
			const float s = vp.y / 1080.0f;
			const bool  on = g_want.load();
			const std::string k = Shime::KeyName(Key());
			const std::string t = on ? "♥ 本を閉じたら、心の声が出ます（" + k + " で取り消し）" : k + "：この本の心の声を出す";
			const KKMenu::ImVec2 p{ vp.x * 0.5f, vp.y - 54.0f * s };
			KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ p.x - 300.0f * s, p.y - 20.0f * s }, KKMenu::ImVec2{ p.x + 300.0f * s, p.y + 20.0f * s }, Womb::Col(30, 8, 18, 0.72f));
			SharpText(dl, KKMenu::ImVec2{ p.x, p.y - 13.0f * s }, 24.0f * s, on ? Womb::Col(255, 150, 200, 1.0f) : Womb::Col(255, 235, 240, 0.9f), t, 0.5f);
		}
	}


	// 0.18.57: 閨の日誌 - every night she spends with a man, written down: when, where, with whom, what they did and how far it
	// went (no pictures: grabbing the screen mid-scene is too risky). The 受精 cut-in when a night takes. Co-save 'KNIT'.
	// 0.18.68: while she lies with a man, SkyrimNet is given only what HE can know: what he sees and feels of her, what he
	// remembers of himself with her, and what she has told him. Nothing of what is inside her (that is the HUD's alone).
	namespace Intim
	{
		RE::FormID    g_man = 0;
		bool          g_on = false, g_trace = false, g_toldHim = false;
		float         g_next = 0.0f;
		std::string Hex(RE::FormID a_id) { return std::format("{:08X}", a_id); }
		std::string Body()
		{
			Womb::Data d;
			{
				std::scoped_lock l(Womb::g_lock);
				d = Womb::g_data;
			}
			std::vector<std::string> v;
			const float ar = d.arousal + (d.state == 1 ? 15.0f : 0.0f);  // around her fertile days she runs hotter (he only feels the heat)
			v.push_back(ar > 85 ? "全身が火照り、肌が汗ばんで熱い。息が乱れ、声を抑えきれていない" : ar > 60 ? "頬が上気して、息が荒い。肌がしっとりと熱を帯びている" : ar > 30 ? "頬がほんのり赤い" : "まだ落ち着いた様子");
			if (d.state >= 5 && d.state <= 7) v.push_back(d.state == 5 ? "お腹が少しふっくらと膨らんでいる" : d.state == 6 ? "お腹が丸く大きく張っている" : "お腹がはち切れそうに大きい");
			if (Lact::On()) v.push_back(Lact::Full() >= 0.6f ? "胸が張りつめ、乳首から母乳がにじんでいる" : "胸が張っている");
			if (g_trace) v.push_back("脚のあいだに、ほかの男の名残が見える");
			return std::string("彼女の様子：") + [&] { std::string o; for (auto& x : v) o += (o.empty() ? "" : "。") + x; return o; }() + "。";
		}
		std::string Memory(RE::FormID a_man)
		{
			auto c = Chron::C(a_man, false);
			const int scenes = c ? c->scenes : 0, inside = c ? c->inside : 0;
			float last = -1.0f;
			for (auto& e : Chron::g_ev) if (e.man == a_man && e.day > last) last = e.day;
			std::string o = "彼自身の記憶：";
			o += scenes <= 1 ? "彼女を抱くのは、これが初めて" : std::format("これまで彼女を{}度抱いた", scenes - 1);
			if (inside > 0) o += "。前にも彼女の奥に注いだことがある";
			if (last > 0.0f && scenes > 1) {
				const int days = static_cast<int>(GameDays() - last);
				o += days <= 0 ? "。前に抱いたのは今日" : std::format("。前に抱いたのは{}日前", days);
			}
			if (g_toldHim) o += "。今日は孕みやすい日だと、彼女から打ち明けられている";
			return o + "。";
		}
		void Send()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto him = g_man ? RE::TESForm::LookupByID<RE::Actor>(g_man) : nullptr;
			if (!pc || !him) return;
			const std::string text = Body() + Memory(g_man) + "（子どものことは話題にしない）";
			CallStatic("SkyrimNetApi", "RegisterShortLivedEvent", nullptr, std::string("bfh_intim_" + Hex(g_man)), std::string("bfh_intimacy"),
				std::string("彼女と肌を重ねている"), std::string(text), static_cast<std::int32_t>(30000), static_cast<RE::Actor*>(him), static_cast<RE::Actor*>(pc));
		}
		void Start()
		{
			g_on = true, g_man = 0, g_toldHim = false, g_next = 0.0f;
			std::scoped_lock l(Womb::g_lock);
			g_trace = Womb::g_data.fhuVag > 0.3f;  // something of another man is already there to be seen
		}
		void Man(RE::FormID a_id)
		{
			if (!g_on || g_man) return;
			g_man = a_id;
			Send();
			g_next = RealSeconds() + 20.0f;
		}
		void Inside(RE::FormID a_who)
		{
			if (!g_on || !a_who || a_who != g_man) return;
			g_trace = false;  // what is there now is his
			Tell::Event(Tell::Him(a_who) + "は、" + Tell::Her() + "の奥に注いだ。", a_who);
		}
		void End() { g_on = false, g_man = 0; }
		void Tick()
		{
			if (g_on && g_man && RealSeconds() >= g_next) {
				Send();
				g_next = RealSeconds() + 20.0f;
			}
		}
		// she tells him (only on her fertile days)
		void Confess(RE::FormID a_man)
		{
			auto him = RE::TESForm::LookupByID<RE::Actor>(a_man);
			if (!him) return;
			Notify("……今日は、危ない日なの");
			Tell::Event(Tell::Her() + "は" + Tell::Him(a_man) + "に、今日は自分が孕みやすい日だと打ち明けた。", a_man);
			if (g_on && g_man == a_man) g_toldHim = true, Send();
			Log("intim: she told {:08X} it is her fertile day", a_man);
		}
	}

	namespace Night
	{
		enum Fl : std::uint8_t { kRawF = 1, kConcF = 2, kDefeatF = 4, kKeptF = 8, kBeltF = 16, kDangerF = 32 };
		struct Rec
		{
			std::uint32_t uid = 0;
			RE::FormID    man = 0;
			float         day = 0.0f;
			std::uint16_t year = 0, secs = 0;
			std::uint8_t  month = 0, dom = 0, acts = 0, inside = 0, climax = 0, flags = 0, spanks = 0, shots = 0;
			std::uint8_t  pad[4]{};
			char          place[48]{};
		};
		std::vector<Rec> g_n;
		Rec              g_cur;
		bool             g_on = false;
		float            g_t0 = 0.0f;
		int              g_spank0 = 0;
		std::uint32_t    g_uid = 0;
		// the cut-in
		std::atomic<float> g_cutAt{ -100.0f };
		bool               g_cutPending = false;
		std::string        g_cutWho;
		std::mutex         g_cutLock;

		void Start()
		{
			g_cur = Rec{};
			g_cur.uid = ++g_uid;
			g_cur.day = GameDays();
			if (auto cal = RE::Calendar::GetSingleton()) {
				g_cur.year = static_cast<std::uint16_t>(cal->GetYear());
				g_cur.month = static_cast<std::uint8_t>(std::clamp(static_cast<int>(cal->GetMonth()), 0, 11));
				g_cur.dom = static_cast<std::uint8_t>(std::clamp(static_cast<int>(cal->GetDay()), 1, 31));
			}
			std::string where;
			if (auto pc = RE::PlayerCharacter::GetSingleton()) {
				if (auto loc = pc->GetCurrentLocation(); loc && loc->GetFullName() && *loc->GetFullName()) where = loc->GetFullName();
				else if (auto cell = pc->GetParentCell(); cell && cell->GetFullName() && *cell->GetFullName()) where = cell->GetFullName();
			}
			if (where.empty()) where = "旅の空の下";
			std::strncpy(g_cur.place, where.c_str(), sizeof(g_cur.place) - 1);
			{
				std::scoped_lock l(Womb::g_lock);
				if (Womb::g_data.state == 1) g_cur.flags |= kDangerF;
			}
			g_spank0 = Body::g_rec.spanked;
			g_t0 = RealSeconds();
			g_on = true;
			Intim::Start();  // 0.18.68
		}
		void Man(RE::FormID a_id)
		{
			if (!g_on || g_cur.man) return;
			g_cur.man = a_id;
			Intim::Man(a_id);
			if (Arena::IsNightHim(a_id)) g_cur.flags |= kDefeatF;
			if (Kept::IsHim(a_id)) g_cur.flags |= kKeptF;
		}
		void Act(std::uint32_t a_bits)
		{
			if (!g_on) return;
			g_cur.acts |= static_cast<std::uint8_t>(a_bits & 0x3F);
			if (Rear::Belt()) g_cur.flags |= kBeltF;
		}
		void Inside(RE::FormID a_who)
		{
			if (!g_on || (g_cur.man && a_who != g_cur.man)) return;
			Intim::Inside(a_who);
			if (g_cur.inside < 250) ++g_cur.inside;
		}
		void Climax()
		{
			if (!g_on) return;
			if (g_cur.climax < 250) ++g_cur.climax;
		}
		void Raw() { if (g_on) g_cur.flags |= kRawF; }
		void End()
		{
			Intim::End();  // 0.18.68
			if (!g_on) return;
			g_on = false;
			if (std::exchange(g_cutPending, false)) Later(2.5f, [] { g_cutAt = RealSeconds(); });
			if (!g_cur.man) return;
			g_cur.secs = static_cast<std::uint16_t>(std::clamp(RealSeconds() - g_t0, 0.0f, 65000.0f));
			g_cur.spanks = static_cast<std::uint8_t>(std::clamp(Body::g_rec.spanked - g_spank0, 0, 250));
			g_n.push_back(g_cur);
			while (g_n.size() > 300) g_n.erase(g_n.begin());  // the oldest nights fade
			Log("night: {:08X} acts {:02X} in {} climax {} flags {:02X} {}s", g_cur.man, g_cur.acts, g_cur.inside, g_cur.climax, g_cur.flags, g_cur.secs);
		}
		void Conceived(RE::FormID a_man)
		{
			const float now = GameDays();
			for (auto it = g_n.rbegin(); it != g_n.rend(); ++it) {
				if (now - it->day > 4.0f) break;
				if (it->man == a_man) { it->flags |= kConcF; break; }
			}
			{
				std::scoped_lock l(g_cutLock);
				g_cutWho = Shelf::ManName(a_man);
			}
			if (g_on) g_cutPending = true;  // not in the middle of it (the fluid effects peak there): after the scene
			else g_cutAt = RealSeconds();
		}
		void Reset() { g_n.clear(); g_on = false; g_uid = 0; }
		void Write(SKSE::SerializationInterface* a_ser)
		{
			if (!a_ser->OpenRecord('KNIT', 1)) return;
			const std::uint32_t n = static_cast<std::uint32_t>(g_n.size());
			a_ser->WriteRecordData(g_uid);
			a_ser->WriteRecordData(n);
			if (n) a_ser->WriteRecordData(g_n.data(), static_cast<std::uint32_t>(n * sizeof(Rec)));
		}
		void Read(SKSE::SerializationInterface* a_ser, std::uint32_t)
		{
			g_n.clear();
			std::uint32_t n = 0;
			a_ser->ReadRecordData(g_uid);
			a_ser->ReadRecordData(n);
			if (n > 0 && n <= 1000) {
				g_n.resize(n);
				a_ser->ReadRecordData(g_n.data(), static_cast<std::uint32_t>(n * sizeof(Rec)));
			}
		}
		// --- how the night reads in her diary
		std::uint32_t Seed(const Rec& r) { return r.uid * 2654435761u ^ r.man * 40503u; }
		const char* Pick(const Rec& r, int salt, std::initializer_list<const char*> l) { return *(l.begin() + ((Seed(r) ^ (salt * 0x9E3779B9u)) >> 5) % l.size()); }
		int Lewd(const Rec& r)  // 1..5 hearts: how far it went
		{
			int v = 1;
			if (r.acts & 0x30) ++v;
			if ((r.flags & kRawF) && r.inside) ++v;
			if (r.inside >= 2 || (r.acts & 0x20)) ++v;
			if (r.climax >= 3 || r.spanks >= 10) ++v;
			if (r.flags & (kConcF | kDefeatF)) ++v;
			return std::clamp(v, 1, 5);
		}
		std::vector<std::string> Tags(const Rec& r)
		{
			std::vector<std::string> t;
			if (r.flags & kDefeatF) t.push_back("敗北の夜");
			if (r.flags & kRawF) t.push_back("生");
			if (r.inside) t.push_back(r.inside > 1 ? std::format("中に×{}", r.inside) : std::string("中に"));
			if (r.acts & 0x02) t.push_back("口で");
			if (r.acts & 0x04) t.push_back("胸で");
			if (r.acts & 0x20) t.push_back("後ろ");
			if (r.spanks) t.push_back("叩かれた");
			if (r.climax) t.push_back(r.climax > 1 ? std::format("果てた×{}", r.climax) : std::string("果てた"));
			if (r.flags & kDangerF) t.push_back("危険日");
			if (r.flags & kConcF) t.push_back("♥ 受精");
			return t;
		}
		std::string Quote(const Rec& r)
		{
			const int l = Lewd(r);
			if (r.flags & kConcF) return Pick(r, 1, { "「……あの夜、奥で何かが結ばれた気がした」", "「……思い出すたび、お腹があたたかい」" });
			if (l >= 5) return Pick(r, 2, { "「……思い出すだけで、奥が疼く」", "「……あんな声、自分のじゃないみたい」", "「……もう、あの人なしじゃ……」" });
			if (l >= 4) return Pick(r, 3, { "「……まだ、中が熱い」", "「……脚に力が入らない」", "「……また、呼ばれたい」" });
			if (l >= 3) return Pick(r, 4, { "「……悪くなかった、かも」", "「……少しだけ、癖になりそう」" });
			return Pick(r, 5, { "「……今夜は、これくらいで」", "「……次は、もっと」" });
		}
		std::vector<std::string> Story(const Rec& r, const std::string& him)
		{
			std::vector<std::string> s;
			const std::string pl = r.place;
			if (r.flags & kDefeatF) s.push_back(std::format("{}。負けた夜、下着姿のまま{}の寝床へ運ばれた。", pl, him));
			else if (r.flags & kKeptF) s.push_back(std::format("{}。{}に呼ばれて、寝床に上がった。", pl, him));
			else s.push_back(std::vformat(Pick(r, 10, { "{}で、{}と肌を重ねた。", "{}。{}の腕の中で、夜が更けていった。", "{}。{}に抱き寄せられて、灯りが消えた。" }), std::make_format_args(pl, him)));
			std::string pre;
			if (r.acts & 0x02) pre += Pick(r, 11, { "膝をついて、彼のものを口いっぱいに頬張った。", "唇と舌で、彼の熱を確かめた。" });
			if (r.acts & 0x04) pre += Pick(r, 12, { "胸に顔を埋められ、先を甘く吸われた。", "胸を揉みしだかれて、声が漏れた。" });
			if (pre.empty() && (r.acts & 0x01)) pre = "指先で、彼をゆっくり昂らせた。";
			if (pre.empty() && (r.acts & 0x08)) pre = "太ももで挟んで、焦らすように擦った。";
			if (!pre.empty()) s.push_back(pre);
			if ((r.acts & 0x10) && (r.acts & 0x20)) s.push_back("前も後ろも、代わる代わる奥まで貫かれた。");
			else if (r.acts & 0x10) s.push_back((r.flags & kRawF) ? Pick(r, 13, { "薄い膜もなく、生のまま奥まで迎え入れた。", "隔てるものは何もなく、熱いまま奥へ。" }) : Pick(r, 14, { "奥まで、深く貫かれた。", "ゆっくりと、奥まで沈められた。" }));
			else if (r.acts & 0x20) s.push_back("後ろを許して、ゆっくりと押し広げられた。");
			if (r.flags & kBeltF) s.push_back("鍵のかかった体のまま、許された場所だけで抱かれた。");
			if (r.spanks >= 10) s.push_back(std::format("尻を打たれるたび、きゅうっと締めつけてしまった（{}回）。", r.spanks));
			else if (r.spanks) s.push_back("何度か、尻を平手で打たれた。");
			if (r.climax >= 5) s.push_back(std::format("数えきれないほど果てて、{}度目で頭が真っ白になった。", r.climax));
			else if (r.climax >= 2) s.push_back(std::format("{}度、震えながら果てた。", r.climax));
			else if (r.climax == 1) s.push_back("一度だけ、深く果てた。");
			if (r.inside >= 2) s.push_back(std::format("{}度、奥に注がれた。あふれた白濁が太ももを伝った。", r.inside));
			else if (r.inside == 1) s.push_back((r.flags & kRawF) ? "最後は、奥に熱いものを直に注がれた。" : "最後は、奥で熱いものが弾けた。");
			else if (r.acts & 0x10) s.push_back("最後は、外に。");
			if (r.secs >= 900) s.push_back("夜が白むまで、離してもらえなかった。");
			if (r.flags & kConcF) s.push_back(std::format("――その夜、胎は{}の種を選んだ。", him));
			return s;
		}
		// the swim, drawn in the cross-section's own pixels (0..1064 x 0..986) through a_P; a_k scales strokes
		void Swim(void* dl, const std::function<KKMenu::ImVec2(float, float)>& a_P, float a_k, float t, float a, const std::string& who)
		{
			auto C = [](int r, int g, int b, float al) { return Womb::Col(r, g, b, al); };
			for (int i = 0; i < 14; ++i) {
				const bool  win = i == 4;
				const float sx = 434.0f + (i * 53) % 200, sy = 776.0f - (i * 29) % 80;
				const float tx = win ? 790.0f : sx + ((i * 41) % 300) - 150.0f, ty = win ? 258.0f : sy - ((i * 37) % 300) - 220.0f;
				const float k = std::clamp((t - (i % 6) * 0.1f) / (win ? 2.2f : 2.6f), 0.0f, 1.0f);
				const float e = win ? k * k * (3 - 2 * k) : k * k;
				const float x = sx + (tx - sx) * e, y = sy + (ty - sy) * e;
				const float ang = std::atan2(ty - sy, tx - sx);
				const float wig = std::sin(t * 18.0f + i) * 6.0f;
				const std::uint32_t col = win ? C(255, 92, 122, a) : (i % 3 == 0 ? C(255, 196, 106, a * 0.9f) : i % 3 == 1 ? C(255, 92, 122, a * 0.9f) : C(168, 192, 255, a * 0.9f));
				const float cx = std::cos(ang), cy = std::sin(ang);
				KKMenu::AddBezierCubic(dl, a_P(x, y), a_P(x - cx * 18 - cy * wig, y - cy * 18 + cx * wig), a_P(x - cx * 34 + cy * wig, y - cy * 34 - cx * wig), a_P(x - cx * 48, y - cy * 48), col, 4.5f * a_k);
				KKMenu::AddCircleFilled(dl, a_P(x, y), 10.0f * a_k, col, 12);
			}
			if (t > 2.2f) {  // it reached her: the egg glows, the word comes
				const float g = std::min(1.0f, (t - 2.2f) / 0.5f);
				const auto  egg = a_P(818, 248);
				KKMenu::AddCircleFilled(dl, egg, (40.0f + 20.0f * g) * a_k, C(255, 240, 160, 0.35f * a * g), 32);
				KKMenu::AddCircle(dl, egg, (44.0f + 30.0f * g) * a_k, C(255, 242, 160, a * (1.0f - g * 0.5f)), 4.0f * a_k, 40);
				SharpText(dl, a_P(532, 400), 134.0f * a_k, C(255, 242, 210, a * g), "受　精", 0.5f);
				if (!who.empty()) SharpText(dl, a_P(532, 580), 42.0f * a_k, C(255, 215, 232, a * g), "― " + who + "の種 ―", 0.5f);
			}
		}
		// the cut-in: drawn over the game when a night takes
		inline void __stdcall CutHud()
		{
			const float t = RealSeconds() - g_cutAt.load();
			if (t < 0.0f || t > 5.2f) return;
			auto       dl = KKMenu::ForegroundDrawList();
			const auto vp = KKMenu::MainViewportSize();
			if (!dl || vp.x <= 0) return;
			using V2 = KKMenu::ImVec2;
			auto C = [](int r, int g, int b, float a) { return Womb::Col(r, g, b, a); };
			const float a = t < 0.35f ? t / 0.35f : t > 4.6f ? std::max(0.0f, (5.2f - t) / 0.6f) : 1.0f;
			// the panel: the painted cross-section, on the left third of the screen
			const float h = vp.y * 0.62f, w = h * 1064.0f / 986.0f;
			const float x0 = vp.x * 0.05f, y0 = vp.y * 0.16f;
			const float sc = h / 986.0f;
			auto P = [&](float x, float y) { return V2{ x0 + x * sc, y0 + y * sc }; };  // panel pixels (the art's own, 0..1064 x 0..986)
			KKMenu::AddRectFilled(dl, V2{ x0 - 8, y0 - 8 }, V2{ x0 + w + 8, y0 + h + 8 }, C(20, 4, 12, 0.6f * a));
			const auto img = (std::filesystem::current_path() / L"Data" / L"SKSE" / L"Plugins" / L"BFHeredity" / L"book" / L"fert_cut.jpg").wstring();
			if (auto tex = BodyTex::Get(img)) KKMenu::AddImage(dl, tex, P(0, 0), P(1064, 986), C(255, 255, 255, a));
			std::string who;
			{
				std::scoped_lock l(g_cutLock);
				who = g_cutWho;
			}
			Swim(dl, [&](float x, float y) { return P(x, y); }, sc, t, a, who);
		}
	}

	namespace Book
	{
		using V2 = KKMenu::ImVec2;
		inline std::uint32_t Cl(int r, int g, int b, float a) { return Womb::Col(r, g, b, a); }
		std::atomic<bool>* g_win = nullptr;
		int                g_page = 0;
		struct Kid
		{
			std::string name;
			bool        girl = false;
			bool        baby = false;  // 0.18.65: still a baby in her arms (a Beeing Female baby item)
			std::string died;          // 0.18.68: the day it died, if it did
			int         order = 0;
			RE::FormID  actor = 0;
			std::uint8_t trait = 0, how = 0;  // 0.18.53: what he took from his father, and how she came to carry him
		};
		struct Man
		{
			RE::FormID       id = 0;
			std::string      name, race;
			int              theme = 0;  // 0 pink, 1 orc, 2 copper, 3 nord
			std::vector<Kid> kids;
			int              bottles = 0, poured = 0, milk = 0, tier = 0;
			bool             first = false, carrying = false;
		};
		std::vector<Man> g_men;
		int              g_kidsTotal = 0;
		int              g_sp = 0;        // 0.18.57: 0 the book, 1 閨の日誌, 2 子供図鑑, 3 受精の記録, 4 実績
		int              g_tab = 0;       // 0.18.53: 系譜 / ルート / 記録の年表 / 回想 / 相性
		int              g_memo = -1;     // the recollection being told
		float            g_memoAt = 0.0f, g_chapAt = -10.0f;
		std::wstring ManFace(RE::FormID a_id) { return (std::filesystem::path(BodyTex::UserDir()) / L"men" / std::format(L"{:08X}.png", a_id)).wstring(); }
		std::wstring KidFace(RE::FormID a_id) { return (std::filesystem::path(BodyTex::UserDir()) / L"kids" / std::format(L"{:08X}.png", a_id)).wstring(); }
		std::atomic<bool> g_reload{ false };
		std::wstring AutoPath(bool a_face) { return (std::filesystem::path(BodyTex::UserDir()) / (a_face ? L"auto_face.png" : L"auto_standing.png")).wstring(); }
		void Toggle();
		// 0.18.44: her picture in the book is her as she is now: the camera frames her figure, then her face, and each is snapped
		void Shoot(bool a_reopen)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !pc->Is3DLoaded()) return;
			if (g_win) g_win->store(false);
			if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(false);
			Notify("……今の姿を、血統の書に写す");
			Camera(pc, 3.4f, false, 0.0f, 1u << (32 - 30));
			Later(2.0f, [] {
				const auto  vp = KKMenu::MainViewportSize();
				const float w = 0.466f * (vp.x > 0 ? vp.y / vp.x : 0.5625f);
				QueueSnap(AutoPath(false), 0.5f - w * 0.5f, 0.0f, 0.5f + w * 0.5f, 1.0f);
			});
			Later(3.8f, [] { Camera(RE::PlayerCharacter::GetSingleton(), 3.0f, false, 0.0f, 1u << (30 - 30)); });
			Later(5.8f, [] {
				const auto  vp = KKMenu::MainViewportSize();
				const float h = 0.62f, w = 0.862f * h * (vp.x > 0 ? vp.y / vp.x : 0.5625f);
				QueueSnap(AutoPath(true), 0.5f - w * 0.5f, 0.12f, 0.5f + w * 0.5f, 0.12f + h);
			});
			Later(7.6f, [a_reopen] {
				if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(true);
				g_reload = true;
				if (a_reopen && g_win && !g_win->load()) Toggle();
			});
		}
		// 0.18.53: his face (after a scene) and the children's (from the book), framed like hers, for the portraits on his page
		void ShootFace(RE::FormID a_actor, const std::wstring& a_path, bool a_reopen)
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_actor);
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!a || !a->Is3DLoaded() || a->IsDead() || !pc || pc->IsInCombat()) return;
			std::error_code ec;
			std::filesystem::create_directories(std::filesystem::path(a_path).parent_path(), ec);
			if (g_win) g_win->store(false);
			if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(false);
			Camera(a, 3.0f, false, 0.0f, 1u << (30 - 30));
			const std::wstring path = a_path;
			Later(2.0f, [path] {
				const auto  vp = KKMenu::MainViewportSize();
				const float h = 0.62f, w = 0.862f * h * (vp.x > 0 ? vp.y / vp.x : 0.5625f);
				QueueSnap(path, 0.5f - w * 0.5f, 0.12f, 0.5f + w * 0.5f, 0.12f + h);
			});
			Later(3.2f, [a_reopen] {
				if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(true);
				if (a_reopen && g_win && !g_win->load()) Toggle();
			});
		}
		struct Snap
		{
			std::wstring path;
			float        x0, y0, x1, y1;
		};
		std::mutex        g_snapLock;
		std::vector<Snap> g_snaps;
		inline void __stdcall Hud()  // render thread: the pictures asked for since the last frame
		{
			std::vector<Snap> v;
			{
				std::scoped_lock l(g_snapLock);
				v.swap(g_snaps);
			}
			for (auto& x : v) {
				const bool ok = BodyTex::Capture(x.path, x.x0, x.y0, x.x1, x.y1);
				Log("snapshot {}: {}", std::filesystem::path(x.path).filename().string(), ok ? "taken" : "failed");
				if (ok) BodyTex::Forget(x.path);
			}
			// 0.18.48: the big painted pages of the book and the shelf leave the video memory when they are closed
			static bool bookWas = false, shelfWas = false;
			const bool  bookNow = g_win && g_win->load();
			const bool  shelfNow = Shelf::g_win && Shelf::g_win->load();
			if (bookWas && !bookNow) BodyTex::ForgetUnder(L"BFHeredity\\book\\");
			if (shelfWas && !shelfNow) BodyTex::ForgetUnder(L"BFHeredity\\shelf\\");
			bookWas = bookNow;
			shelfWas = shelfNow;
		}

		int Theme(const std::string& r)
		{
			if (r == "オーク") return 1;
			if (r == "レッドガード" || r == "インペリアル" || r == "カジート" || r == "アルゴニアン" || r == "ボズマー") return 2;
			if (r == "ノルド" || r == "ブレトン" || r == "アルトマー" || r == "ダンマー") return 3;
			return 0;
		}
		void Refresh()
		{
			g_men.clear();
			g_kidsTotal = 0;
			std::unordered_map<RE::FormID, std::size_t> at;
			auto get = [&](RE::FormID id) -> Man& {
				if (auto it = at.find(id); it != at.end()) return g_men[it->second];
				at[id] = g_men.size();
				Man m;
				m.id = id;
				m.name = Shelf::ManName(id);
				if (auto a = RE::TESForm::LookupByID<RE::Actor>(id); a && a->GetRace()) m.race = RaceName(a->GetRace());
				g_men.push_back(m);
				return g_men.back();
			};
			std::string carrier;
			{
				std::scoped_lock l(Womb::g_lock);
				if (Womb::g_data.state >= 4 && Womb::g_data.state <= 7) carrier = Womb::g_data.father;
			}
			int order = 0;
			for (auto& sl : g_slots) {
				if (sl.state == State::kFree || !sl.father || sl.actor == g_previewRef) continue;
				++order;
				++g_kidsTotal;
				Kid k;
				k.order = order;
				k.actor = sl.actor;
				auto a = RE::TESForm::LookupByID<RE::Actor>(sl.actor);
				k.name = a && a->GetDisplayFullName() && *a->GetDisplayFullName() ? a->GetDisplayFullName() : "名無しの子";
				if (auto npc = RE::TESForm::LookupByID<RE::TESNPC>(sl.base)) k.girl = npc->GetSex() == RE::SEX::kFemale;
				if (const float dd = KidDeath::DayOf(sl.actor); dd > 0.0f) k.died = Chron::DateOf(dd);
				else if (a && a->IsDead()) k.died = "―";
				{
					auto& fm = get(sl.father);
					k.how = Chron::HowOf(sl.father, static_cast<int>(fm.kids.size()) + 1);
					k.trait = Chron::RollTrait(sl.actor, sl.father);
					fm.kids.push_back(k);
				}
			}
			for (auto& b : Babies::g_list) {  // 0.18.65: the babies she carries
				if (!b.father) continue;
				++order;
				++g_kidsTotal;
				Kid k;
				k.order = order;
				k.baby = true;
				k.name = b.name.empty() ? "名無しの赤子" : b.name;
				k.girl = b.sex == 1;
				auto& fm = get(b.father);
				k.how = Chron::HowOf(b.father, static_cast<int>(fm.kids.size()) + 1);
				fm.kids.push_back(k);
			}
			auto pc = RE::PlayerCharacter::GetSingleton();
			for (auto& d : g_dna) {
				if (!d.tier || !d.owner) continue;
				auto& m = get(d.owner);
				auto  obj = RE::TESForm::LookupByID<RE::TESBoundObject>(d.item);
				m.bottles += obj && pc ? CountOf(pc, obj) : 0;
				m.tier = std::max<int>(m.tier, d.tier);
				if (m.race.empty()) m.race = RaceName(RE::TESForm::LookupByID<RE::TESRace>(d.race));
				if (m.name.empty()) m.name = Shelf::ManName(d.owner, d.name);
			}
			for (auto& [k, v] : Shelf::g_poured) get(k).poured = v;
			for (auto& [k, v] : Shelf::g_got) get(k).milk = v;
			if (Body::g_rec.firstWho && Body::g_rec.firstWho != 0x14) get(Body::g_rec.firstWho).first = true;
			for (auto& m : g_men) {  // 0.18.53: the chronicle catches up with what the book already knows
				for (int b = Chron::Count(m.id, Chron::kBirth); b < static_cast<int>(m.kids.size()); ++b) Chron::Add(m.id, Chron::kBirth, static_cast<std::uint16_t>(b + 1));
				if (m.milk) Chron::First(m.id, Chron::kMilk);
				if (!m.kids.empty()) Chron::First(m.id, Chron::kConceive);
				if (auto k = Stud::Find(m.id, false)) {
					if (k->pad & 1) Chron::First(m.id, Chron::kRaw);
					if (k->pad & 2) Chron::First(m.id, Chron::kBroke);
				}
			}
			for (auto& m : g_men) {
				if (m.race == "?") m.race.clear();
				m.theme = Theme(m.race);
				m.carrying = !carrier.empty() && carrier == m.name;
			}
			std::stable_sort(g_men.begin(), g_men.end(), [](const Man& a, const Man& b) {
				const int sa = static_cast<int>(a.kids.size()) * 10 + a.poured * 2 + a.milk + (a.first ? 5 : 0) + (a.carrying ? 8 : 0);
				const int sb = static_cast<int>(b.kids.size()) * 10 + b.poured * 2 + b.milk + (b.first ? 5 : 0) + (b.carrying ? 8 : 0);
				return sa > sb;
			});
			if (g_page > static_cast<int>(g_men.size())) g_page = 0;
		}
		std::size_t Chars(const char* t)
		{
			std::size_t n = 0;
			for (auto p = reinterpret_cast<const unsigned char*>(t); *p; ++p) n += (*p & 0xC0) != 0x80;
			return n;
		}
		std::vector<std::string> Glyphs(const std::string& t)
		{
			std::vector<std::string> out;
			for (std::size_t i = 0; i < t.size();) {
				const unsigned char c = static_cast<unsigned char>(t[i]);
				const std::size_t   n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
				out.push_back(t.substr(i, n));
				i += n;
			}
			return out;
		}
		std::string DateText()
		{
			static const char* kMonth[] = { "暁星の月", "薄明の月", "蒔種の月", "恵雨の月", "栽培の月", "真央の月", "南中の月", "収穫の月", "薪木の月", "降霜の月", "黄昏の月", "星霜の月" };
			auto cal = RE::Calendar::GetSingleton();
			if (!cal) return {};
			const int m = std::clamp(static_cast<int>(cal->GetMonth()), 0, 11);
			return std::format("第4紀{}年 {}{}日", static_cast<int>(cal->GetYear()), kMonth[m], static_cast<int>(cal->GetDay()));
		}

		void __stdcall Render()
		{
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			KKMenu::SetNextWindowPos(V2{ 0, 0 });
			KKMenu::SetNextWindowSize(vp);
			if (!KKMenu::BeginFlags("##BFH_Book", 431)) {
				KKMenu::End();
				return;
			}
			auto        dl = KKMenu::WindowDrawList();
			const float s = std::min(vp.x / 1800.0f, vp.y / 1300.0f);
			const float ox = (vp.x - 1800.0f * s) * 0.5f, oy = (vp.y - 1300.0f * s) * 0.5f;
			auto        P = [&](float x, float y) { return V2{ ox + x * s, oy + y * s }; };
			const V2    mouse = KKMenu::MousePos();
			const bool  click = KKMenu::MouseClicked();
			auto        In = [&](float x0, float y0, float x1, float y1) {
                const V2 a = P(x0, y0), b = P(x1, y1);
                return mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y;
			};
			auto T = [&](float x, float y, float size, std::uint32_t col, const std::string& t) { SharpText(dl, P(x, y), size * s, col, t); };
			auto TC = [&](float x, float y, float size, std::uint32_t col, const std::string& t) { SharpText(dl, P(x, y - size * 0.55f), size * s, col, t, 0.5f); };
			auto Pill = [&](float x, float y, const std::string& t, std::uint32_t col) {
				const float w = 17.0f * Chars(t.c_str()) + 30.0f, h = 32.0f;
				KKMenu::AddRectFilled(dl, P(x + h * 0.5f, y), P(x + w - h * 0.5f, y + h), col);
				KKMenu::AddCircleFilled(dl, P(x + h * 0.5f, y + h * 0.5f), h * 0.5f * s, col, 20);
				KKMenu::AddCircleFilled(dl, P(x + w - h * 0.5f, y + h * 0.5f), h * 0.5f * s, col, 20);
				TC(x + w * 0.5f, y + 16, 17, Cl(255, 255, 255, 1.0f), t);
				return w;
			};
			// 0.18.53: the prototype's tag: a raised pill in the page's colour, a dark rim, a light top fading down
			auto PillG = [&](float x, float y, const std::string& t, int r, int g, int b) {
				const float w = 17.0f * Chars(t.c_str()) + 32.0f, h = 32.0f, R = h * 0.5f;
				auto C = [&](float f, float a) { return Cl(std::clamp(static_cast<int>(r * f), 0, 255), std::clamp(static_cast<int>(g * f), 0, 255), std::clamp(static_cast<int>(b * f), 0, 255), a); };
				auto Lt = [&](float k) { return Cl(r + static_cast<int>((255 - r) * k), g + static_cast<int>((255 - g) * k), b + static_cast<int>((255 - b) * k), 1.0f); };
				KKMenu::AddCircleFilled(dl, P(x + R, y + R + 2), (R + 1.5f) * s, C(0.25f, 0.35f), 24);  // shadow
				KKMenu::AddCircleFilled(dl, P(x + w - R, y + R + 2), (R + 1.5f) * s, C(0.25f, 0.35f), 24);
				KKMenu::AddRectFilled(dl, P(x + R, y + 2 - 1.5f), P(x + w - R, y + h + 2 + 1.5f), C(0.25f, 0.35f));
				KKMenu::AddCircleFilled(dl, P(x + R, y + R), (R + 1.5f) * s, C(0.5f, 1.0f), 24);  // rim
				KKMenu::AddCircleFilled(dl, P(x + w - R, y + R), (R + 1.5f) * s, C(0.5f, 1.0f), 24);
				KKMenu::AddRectFilled(dl, P(x + R, y - 1.5f), P(x + w - R, y + h + 1.5f), C(0.5f, 1.0f));
				KKMenu::AddCircleFilled(dl, P(x + R, y + R), (R - 0.5f) * s, C(0.92f, 1.0f), 24);  // body
				KKMenu::AddCircleFilled(dl, P(x + w - R, y + R), (R - 0.5f) * s, C(0.92f, 1.0f), 24);
				KKMenu::AddRectGradient(dl, P(x + R, y + 0.5f), P(x + w - R, y + h - 0.5f), Lt(0.28f), Lt(0.28f), C(0.85f, 1.0f), C(0.85f, 1.0f));
				KKMenu::AddRectGradient(dl, P(x + R * 0.7f, y + 3), P(x + w - R * 0.7f, y + h * 0.45f), Cl(255, 255, 255, 0.30f), Cl(255, 255, 255, 0.30f), Cl(255, 255, 255, 0.0f), Cl(255, 255, 255, 0.0f));  // shine
				TC(x + w * 0.5f + 1, y + 17, 17, C(0.35f, 0.9f), t);
				TC(x + w * 0.5f, y + 16, 17, Cl(255, 255, 255, 1.0f), t);
				return w;
			};
			auto Tags = [&](float x0, float y, const std::vector<std::string>& tags, std::uint32_t col) {
				static const int kTagCol[][3] = { { 214, 70, 130 }, { 52, 128, 72 }, { 184, 92, 44 }, { 64, 106, 168 } };  // pink, orc, desert, nord
				int th = 0;
				if (g_page > 0 && g_page <= static_cast<int>(g_men.size())) th = std::clamp(g_men[g_page - 1].theme, 0, 3);
				(void)col;
				for (std::size_t i = 0; i < tags.size() && i < 6; ++i) PillG(x0 + (i % 2) * 170.0f, y + (i / 2) * 40.0f, tags[i], kTagCol[th][0], kTagCol[th][1], kTagCol[th][2]);
			};
			auto Img = [&](const std::wstring& path, float x0, float y0, float x1, float y1) {
				if (auto t = BodyTex::Get(path)) {
					KKMenu::AddImage(dl, t, P(x0, y0), P(x1, y1), 0xFFFFFFFF);
					return true;
				}
				return false;
			};
			const auto dir = std::filesystem::current_path() / L"Data" / L"SKSE" / L"Plugins" / L"BFHeredity" / L"book";
			if (g_reload.exchange(false)) {
				BodyTex::Forget(AutoPath(false));
				BodyTex::Forget(AutoPath(true));
			}
			auto Her = [&](bool face, float x0, float y0, float x1, float y1) {  // her own look: the snapshot, else a picture she put there
				if (!Img(AutoPath(face), x0, y0, x1, y1)) Img((std::filesystem::path(BodyTex::UserDir()) / (face ? L"face.png" : L"standing.png")).wstring(), x0, y0, x1, y1);
			};
			const auto INK = Cl(59, 12, 34, 1.0f), SUB = Cl(154, 107, 60, 1.0f), HOT = Cl(194, 48, 111, 1.0f), RIB = Cl(122, 31, 69, 1.0f);
			KKMenu::AddRectFilled(dl, V2{ 0, 0 }, vp, Cl(6, 4, 8, 0.92f));
			const int pages = 1 + static_cast<int>(g_men.size());
			g_page = std::clamp(g_page, 0, pages - 1);
			auto pc = RE::PlayerCharacter::GetSingleton();
			const std::string me = pc && pc->GetName() ? pc->GetName() : "あなた";
			// 0.18.50: her title, grown by what she has lived (shown after her race on both kinds of page)
			// 0.18.50: her title. It grows slowly with what she has lived (experience, lovers, children) and takes its colour from
			// what her body knows best, so two women seldom carry the same one. She stays a 小娘 for a long while.
			// 0.18.50: her title. It grows slowly with what she has lived; each word has a few variants, picked by her name and
			// the season (a new pick every 10 days), so the same woman keeps her title for a while and two women seldom match.
			const std::string herTitle = [&]() -> std::string {
				const auto& r = Body::g_rec;
				const int kids = g_kidsTotal;
				const int men = std::max(Stud::Lovers(), Body::Virgin() ? 0 : 1);
				const int xp = r.front * 3 + r.rear * 3 + r.lipsGave * 2 + r.sumata + r.climax + r.milked + r.spanked / 3;
				std::uint32_t seed = 2166136261u;
				for (const char* c = me.c_str(); *c; ++c) seed = (seed ^ static_cast<std::uint8_t>(*c)) * 16777619u;
				if (auto cal = RE::Calendar::GetSingleton()) seed ^= static_cast<std::uint32_t>(cal->GetDaysPassed() / 10.0f) * 2654435761u;
				auto V = [&](std::initializer_list<const char*> l, std::uint32_t salt) -> std::string {
					const std::uint32_t h = (seed ^ (salt * 0x9E3779B9u)) * 2246822519u;
					return *(l.begin() + (h >> 7) % l.size());
				};
				// what her body knows best (only once she has some experience)
				std::string pre;
				if (xp >= 140) {
					int best = 0;
					auto pick = [&](int v, int need, std::string w) { if (v >= need && v > best) { best = v; pre = std::move(w); } };
					pick(r.lipsGave, 15, V({ "唇自慢の", "舌の巧い", "口づけ上手の" }, 1));
					pick(r.rear, 15, V({ "裏口好きの", "後ろの好きな", "尻で誘う" }, 2));
					pick(r.milked, 12, V({ "乳搾られの", "乳を捧げる", "乳の張った" }, 3));
					pick(r.spanked, 30, V({ "叩かれたがりの", "お仕置き好きの", "赤い尻の" }, 4));
					pick(r.sumata, 15, V({ "太もも上手の", "腿で挟む", "焦らし上手の" }, 5));
					pick(static_cast<int>(r.sensBreast), 85, V({ "胸の弱い", "胸で鳴く", "先の敏い" }, 6));
					pick(static_cast<int>(r.sensHip), 85, V({ "腰の弱い", "腰砕けの", "抱かれ上手の" }, 7));
					pick(r.climax, 120, V({ "果てやすい", "すぐ蕩ける", "感じやすい" }, 8));
				}
				// her body (a grown woman's): what she carries now first, then what her figure and her life have made of it
				std::string ripe;
				{
					float weight = 50.0f, height = 1.0f;
					if (auto bs = pc ? pc->GetActorBase() : nullptr) weight = bs->weight, height = bs->height;
					float arousal = 0.0f;
					{
						std::scoped_lock l(Womb::g_lock);
						arousal = Womb::g_data.arousal;
					}
					auto av = pc ? pc->AsActorValueOwner() : nullptr;
					const float fit = av ? std::max({ av->GetBaseActorValue(RE::ActorValue::kHeavyArmor), av->GetBaseActorValue(RE::ActorValue::kTwoHanded), av->GetBaseActorValue(RE::ActorValue::kOneHanded) }) : 0.0f;
					const bool  milk = Lact::On() && Lact::Full() >= 0.6f;
					if (Lact::Pregnant()) ripe = V({ "身重の", "腹の膨らんだ", "お腹の大きな" }, 11);
					else if (arousal >= 85.0f) ripe = V({ "火照った", "上気した", "とろけた" }, 12);
					else if (milk && weight >= 60.0f) ripe = V({ "乳の重い", "胸の張った", "乳を湛えた" }, 13);
					else if (kids >= 6) ripe = V({ "産み熟れた", "腰の据わった", "母の匂いの" }, 14);
					else if (kids >= 3) ripe = V({ "熟れた", "脂ののった", "色づいた" }, 15);
					else if (weight >= 88.0f) ripe = V({ "肉感的な", "むっちりした", "肉置きの豊かな" }, 16);
					else if (weight >= 72.0f) ripe = V({ "豊満な", "たわわな", "ふくよかな" }, 17);
					else if (weight >= 55.0f && fit >= 60.0f) ripe = V({ "肉付きのいい", "張りのある", "健やかな" }, 18);
					else if (fit >= 60.0f) ripe = V({ "引き締まった", "鍛えられた", "しなやかな" }, 19);
					else if (height >= 1.04f) ripe = V({ "すらりとした", "脚の長い", "背の高い" }, 20);
					else if (weight <= 15.0f) ripe = V({ "華奢な", "細身の", "ほっそりした" }, 21);
					else if (milk) ripe = V({ "乳の重い", "胸の張った", "乳を湛えた" }, 13);
				}
				// where she has spent her nights most: village, city, inn, her own house, the road
				int where = 4;
				{
					int best = 0;
					for (int i = 0; i < 6; ++i) {
						if (r.place[i] > best) best = r.place[i], where = i;
					}
				}
				std::string place;
				switch (where) {
				case 0: place = V({ "村娘", "田舎娘", "粉ひき娘", "羊飼い娘", "田舎のお嬢", "農家の娘", "牧場の娘", "村の小町娘", "村の乙女", "野の花娘", "田舎女", "畑の娘", "水汲み娘", "洗濯女", "村一番の器量よし娘", "山里の女", "麦畑の乙女", "牧場のお嬢" }, 31); break;
				case 1: place = V({ "町娘", "都の娘", "看板娘", "下町娘", "花売り嬢", "町のお嬢", "町の小町娘", "下町の姐さん", "都会の女", "売り子嬢", "市場の娘", "パン屋の娘", "仕立て屋の娘", "路地裏の女", "城下の娘", "噴水広場の乙女", "石畳の女", "商店街の看板嬢" }, 32); break;
				case 2: place = V({ "酒場娘", "給仕娘", "宿屋の娘", "酌婦", "酒場嬢", "看板嬢", "給仕嬢", "酒場の姐さん", "酒場の小町娘", "歌姫", "踊り娘", "酒蔵の娘", "酌取り女", "宿の看板娘", "宿のお嬢", "蜜酒の女", "炉端の娘", "宿の女給" }, 33); break;
				case 3: place = V({ "箱入り娘", "お屋敷の娘", "深窓の令嬢", "お嬢様", "箱入り令嬢", "屋敷の姫", "令嬢", "籠の中の令嬢", "お屋敷のお嬢", "奥の間の姫", "家付き娘", "館の女" }, 34); break;
				default: place = V({ "旅の娘", "流れ者の女", "渡り鳥の娘", "根なし草の女", "旅の女", "流れの姐さん", "さすらいの乙女", "風来の女", "野良猫娘", "旅芸人の娘", "街道の女", "野宿の娘", "風まかせのお嬢" }, 35); break;
				}
				// now and then, her people's own word for a girl like her (one pick in four)
				if (pc && pc->GetRace() && ((seed >> 3) & 3) == 0) {
					const std::string rn = RaceName(pc->GetRace());
					if (rn == "ノルド") place = V({ "雪国の娘", "北の娘", "雪国の女" }, 36);
					else if (rn == "インペリアル") place = V({ "都の娘", "帝都の娘", "帝都のお嬢" }, 36);
					else if (rn == "ブレトン") place = V({ "ハイロックの娘", "ブレトンの令嬢" }, 36);
					else if (rn == "レッドガード") place = V({ "砂漠の娘", "ハンマーフェルの娘", "砂の女" }, 36);
					else if (rn == "ダンマー") place = V({ "灰の娘", "モロウィンドの娘", "灰色の肌の女" }, 36);
					else if (rn == "アルトマー") place = V({ "島国の娘", "サマーセットの令嬢" }, 36);
					else if (rn == "ボズマー") place = V({ "森の娘", "森の乙女" }, 36);
					else if (rn == "オーク") place = V({ "山の娘", "要塞の娘", "鉄の女" }, 36);
					else if (rn == "カジート") place = V({ "砂の国の娘", "しなやかな猫娘" }, 36);
					else if (rn == "アルゴニアン") place = V({ "沼地の娘", "沼の乙女" }, 36);
				}
				// what she is by trade, once she has grown into it (her best skill, 40 and above)
				std::string trade;
				if (pc) {
					auto av = pc->AsActorValueOwner();
					struct T { RE::ActorValue v; int g; };
					static const T kSk[] = { { RE::ActorValue::kOneHanded, 0 }, { RE::ActorValue::kTwoHanded, 0 }, { RE::ActorValue::kHeavyArmor, 0 }, { RE::ActorValue::kBlock, 0 },
						{ RE::ActorValue::kDestruction, 1 }, { RE::ActorValue::kConjuration, 1 }, { RE::ActorValue::kAlteration, 1 }, { RE::ActorValue::kIllusion, 1 }, { RE::ActorValue::kRestoration, 1 },
						{ RE::ActorValue::kSneak, 2 }, { RE::ActorValue::kLockpicking, 2 }, { RE::ActorValue::kPickpocket, 2 }, { RE::ActorValue::kLightArmor, 2 },
						{ RE::ActorValue::kArchery, 3 }, { RE::ActorValue::kSpeech, 4 }, { RE::ActorValue::kSmithing, 5 }, { RE::ActorValue::kAlchemy, 6 }, { RE::ActorValue::kEnchanting, 1 } };
					float top = 0.0f;
					int   g = -1;
					for (auto& k : kSk) {
						const float v = av ? av->GetBaseActorValue(k.v) : 0.0f;
						if (v >= 40.0f && v > top) top = v, g = k.g;
					}
					switch (g) {
					case 0: trade = V({ "女傭兵", "女剣士", "女戦士", "女騎士", "剣の令嬢" }, 41); break;
					case 1: trade = V({ "魔女", "女魔術師", "見習い魔女", "呪い師", "魔術師の令嬢" }, 42); break;
					case 2: trade = V({ "女盗賊", "女スリ", "盗賊娘", "闇の女" }, 43); break;
					case 3: trade = V({ "女狩人", "弓使い", "森の女" }, 44); break;
					case 4: trade = V({ "女商人", "口達者な娘", "商家の娘", "商家の令嬢" }, 45); break;
					case 5: trade = V({ "鍛冶屋の娘", "鉄打ち娘" }, 46); break;
					case 6: trade = V({ "薬師の娘", "薬草娘", "錬金娘" }, 47); break;
					default: break;
					}
				}
				// her stage by experience and lovers, slowly: the noun of her title
				const std::string noun = Body::Virgin() || xp < 60 ? std::string("小娘")
				                       : xp < 260 ? place
				                       : (xp < 420 || men < 4) ? (trade.empty() ? place : trade)
				                       : (xp < 650 || men < 7) ? V({ "蝶", "夜の花", "遊び女", "浮かれ女", "夜のお嬢" }, 51)
				                       : (xp < 1000 || men < 12) ? V({ "女狐", "女郎蜘蛛", "毒婦", "泥棒猫" }, 52)
				                       : (xp < 1400 || men < 15) ? V({ "娼婦", "高級娼婦", "情婦", "傾城", "娼館の嬢", "夜の令嬢" }, 53)
				                                                 : V({ "妖婦", "魔性の女", "女王蜂", "淫婦" }, 54);
				const std::string body = noun == "小娘" ? std::string() : ripe;
				auto with = [&](const std::string& fallback) { return (pre.empty() ? fallback : pre) + body + noun; };
				// children colour the same noun: 孕まされた小娘, 産み落とした村娘, 孕み癖のついた娼婦...
				if (kids >= 10 && men >= 5) return V({ "一族を孕んだ", "血脈の", "氏族を産んだ" }, 61) + body + noun;
				if (kids >= 6 && men >= 4) return V({ "種を選ぶ", "血を集める", "子種に目の肥えた" }, 62) + body + noun;
				if (kids >= 3) return V({ "孕み癖のついた", "よく孕む", "子だくさんの" }, 63) + body + noun;
				if (kids >= 1) return V({ "産み落とした", "子持ちの", "一児をもうけた" }, 64) + body + noun;
				if (Rear::g_r.maxHours >= 6.0f && V({ "a", "b" }, 66) == "a") return V({ "尻に種を溜めた", "尻穴に注がれた", "後ろに白濁を抱えた", "尻で種を運ぶ", "白濁を溜めこんだ", "尻穴を種で満たした", "後ろの種壺の" }, 67) + body + noun;  // 0.18.53
				if (r.conceive >= 1) return V({ "孕まされた", "種を宿した", "仕込まれた", "腹に子を抱えた" }, 65) + body + noun;
				if (Body::Virgin()) return xp >= 20 ? V({ "唇だけ知った", "口づけを覚えた" }, 71) + "小娘" : V({ "生意気な", "お堅い", "身持ちの固い", "気位の高い", "うぶな", "男を知らない" }, 72) + "小娘";
				if (xp < 60) return V({ "背伸びした", "味を覚えたての", "知ったかぶりの", "浮ついた" }, 73) + "小娘";
				if (xp < 140) return with(V({ "火遊びを覚えた", "味をしめた", "夜更かしの" }, 74));
				if (xp < 260) return with(V({ "夜を知った", "噂の", "男好きのする", "目の離せない" }, 75));
				if (xp < 420 || men < 4) return with(V({ "色を覚えた", "色香の漂う", "艶っぽい", "男泣かせの" }, 76));
				if (xp < 650 || men < 7) return with(V({ "宵の", "夜咲きの", "月下の", "夜を舞う" }, 77));
				if (xp < 1000 || men < 12) return with(V({ "種あさりの", "男喰いの", "底なしの", "手練れの" }, 78));
				if (xp < 1400 || men < 15) return with(V({ "名うての", "評判の", "高嶺の", "指名の絶えない" }, 79));
				return with(V({ "傾国の", "魔性の", "伝説の", "国を傾ける" }, 80));
			}();
			const std::string myRace = (pc && pc->GetRace() ? RaceName(pc->GetRace()) : std::string()) + "　『" + herTitle + "』";
			// her card (both kinds of page)
			std::vector<std::string> herLines, herTags;
			{
				const int kids = g_kidsTotal;
				if (kids >= 3) herLines.push_back(std::format("{}人の子を産んだ、熟れた母体。", kids));
				else if (kids > 0) herLines.push_back(std::format("{}人の子の母。", kids));
				else herLines.push_back("まだ、子を産んだことのない体。");
				if (Lact::On()) herLines.push_back("乳はいまも甘く張っている。");
				if (Body::g_rec.sensBreast > 60.0f) herLines.push_back("胸を吸われると、すぐに蕩ける。");
				else if (Body::g_rec.sensHip > 60.0f) herLines.push_back("腰を抱かれると、すぐに力が抜ける。");
				if (Body::Virgin()) herTags.push_back("純潔");
				if (kids > 0) herTags.push_back("経産婦"), herTags.push_back(std::format("{}児の母", kids));
				if (Lact::On() || Body::g_rec.milked > 0) herTags.push_back("母乳体質");
				if (Body::g_rec.sensBreast > 60.0f) herTags.push_back("胸が敏感");
				if (g_men.size() >= 5) herTags.push_back("子種の蒐集家");
				if (Shelf::g_made >= 10) herTags.push_back("乳を捧げし者");
				if (Body::g_rec.conceive >= 3) herTags.push_back("孕み上手");
				if (Rear::g_r.beltScenes >= 3.0f) herTags.push_back("貞操帯の女");
				if (Rear::g_r.maxHours >= 6.0f) herTags.push_back(Rear::g_r.totalMl >= 100.0f ? "尻の種壺" : "尻に種を溜める女");
			}
			if (g_sp) {  // 0.18.57: the book's own extra pages - the night diary, the children, the conceptions, the trophies
				static const char* kMonthN[] = { "暁星の月", "薄明の月", "蒔種の月", "恵雨の月", "栽培の月", "真央の月", "南中の月", "収穫の月", "薪木の月", "降霜の月", "黄昏の月", "星霜の月" };
				static const int   kLen[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
				const auto GOLDT = Cl(255, 236, 190, 1.0f), WHITE = Cl(255, 255, 255, 1.0f);
				auto Wrap = [&](const std::string& t, std::size_t n) {
					std::vector<std::string> out;
					auto g = Glyphs(t);
					std::string cur;
					std::size_t c = 0;
					for (auto& x : g) {
						cur += x;
						if (++c >= n) out.push_back(cur), cur.clear(), c = 0;
					}
					if (!cur.empty()) out.push_back(cur);
					return out;
				};
				auto HeartAt = [&](float cx, float cy, float r, std::uint32_t col) {
					KKMenu::AddCircleFilled(dl, P(cx - r * 0.5f, cy - r * 0.3f), r * 0.55f * s, col, 16);
					KKMenu::AddCircleFilled(dl, P(cx + r * 0.5f, cy - r * 0.3f), r * 0.55f * s, col, 16);
					KKMenu::AddTriangleFilled(dl, P(cx - r * 1.02f, cy - r * 0.1f), P(cx + r * 1.02f, cy - r * 0.1f), P(cx, cy + r * 1.05f), col);
				};
				auto Orb = [&](float cx, float cy, float r) {
					KKMenu::AddCircleFilled(dl, P(cx, cy), (r + 4) * s, Cl(232, 189, 106, 1.0f), 32);
					KKMenu::AddCircleFilled(dl, P(cx, cy), r * s, Cl(208, 51, 111, 1.0f), 32);
					KKMenu::AddCircleFilled(dl, P(cx, cy), r * 0.62f * s, Cl(255, 183, 208, 1.0f), 32);
					KKMenu::AddCircleFilled(dl, P(cx, cy), r * 0.28f * s, Cl(255, 240, 246, 1.0f), 24);
				};
				auto Seal = [&](float cx, float cy, const char* big, const char* sub2) {
					KKMenu::AddCircle(dl, P(cx, cy), 64 * s, Cl(200, 30, 70, 0.85f), 6 * s, 48);
					KKMenu::AddCircle(dl, P(cx, cy), 52 * s, Cl(200, 30, 70, 0.85f), 2 * s, 48);
					TC(cx, cy - 10, 38, Cl(200, 30, 70, 0.9f), big);
					TC(cx, cy + 32, 18, Cl(200, 30, 70, 0.9f), sub2);
				};
				static int   s_lastSp = 0;
				static float s_spAt = 0.0f;
				if (s_lastSp != g_sp) s_lastSp = g_sp, s_spAt = RealSeconds();
				auto Btn = [&](float x0, float y0, float x1, float y1, const std::string& t, bool on = true) {
					const bool h = on && In(x0, y0, x1, y1);
					TC((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 20, Cl(255, 215, 232, !on ? 0.3f : h ? 1.0f : 0.75f), t);
					return h && click;
				};
				if (g_sp == 1) {  // 閨の日誌
					Img((dir / L"diary.jpg").wstring(), 0, 0, 1800, 1300);
					auto& N = Night::g_n;
					static int s_ym = -1, s_sel = -1;
					if (s_sel >= static_cast<int>(N.size())) s_sel = -1;
					if (s_ym < 0) {
						if (!N.empty()) s_ym = N.back().year * 12 + N.back().month, s_sel = static_cast<int>(N.size()) - 1;
						else if (auto cal = RE::Calendar::GetSingleton()) s_ym = static_cast<int>(cal->GetYear()) * 12 + std::clamp(static_cast<int>(cal->GetMonth()), 0, 11);
						else s_ym = 201 * 12;
					}
					const int yy = s_ym / 12, mo = s_ym % 12;
					TC(518, 312, 30, HOT, std::format("第4紀{}年 {}", yy, kMonthN[mo]));
					if (Btn(120, 292, 220, 334, "◀ 前の月")) s_ym = std::max(0, s_ym - 1), s_sel = -1;
					if (Btn(816, 292, 916, 334, "次の月 ▶")) ++s_ym, s_sel = -1;
					std::vector<std::vector<int>> byDay(32);
					int nights = 0, ins = 0, conc = 0;
					std::unordered_map<RE::FormID, int> often;
					for (int i = 0; i < static_cast<int>(N.size()); ++i) {
						if (N[i].year * 12 + N[i].month != s_ym) continue;
						byDay[std::clamp<int>(N[i].dom, 1, 31)].push_back(i);
						++nights, ins += N[i].inside, conc += (N[i].flags & Night::kConcF) ? 1 : 0;
						++often[N[i].man];
					}
					RE::FormID top = 0;
					int topN = 0;
					for (auto& [k, v] : often) if (v > topN) top = k, topN = v;
					T(690, 128, 40, GOLDT, std::format("{} 夜", nights));
					T(950, 128, 40, GOLDT, std::format("{} 回", ins));
					T(1210, 128, 40, GOLDT, std::format("{} 回", conc));
					T(1470, 132, 32, GOLDT, top ? Shelf::ManName(top) : std::string("―"));
					for (int n = 1; n <= kLen[mo]; ++n) {
						const float x = 80.0f + 124.0f * ((n - 1) % 7), y = 380.0f + 150.0f * ((n - 1) / 7);
						auto& v = byDay[n];
						const bool sel = s_sel >= 0 && std::find(v.begin(), v.end(), s_sel) != v.end();
						if (!v.empty()) {
							KKMenu::AddRectFilled(dl, P(x + 6, y + 6), P(x + 114, y + 138), Cl(255, 190, 215, 0.45f));
							const auto& r = N[v.back()];
							auto g = Glyphs(Shelf::ManName(r.man));
							std::string nm;
							for (std::size_t q = 0; q < g.size() && q < 5; ++q) nm += g[q];
							T(x + 16, y + 46, 15, RIB, nm);
							bool cc = false;
							for (int i : v) cc = cc || (N[i].flags & Night::kConcF);
							if (cc) Orb(x + 58, y + 100, 15);
							else HeartAt(x + 58, y + 98, 13, Cl(224, 68, 127, 1.0f));
							if (v.size() > 1) T(x + 84, y + 110, 15, SUB, std::format("×{}", v.size()));
							if (In(x + 4, y + 4, x + 116, y + 140) && click) {
								auto it = std::find(v.begin(), v.end(), s_sel);
								s_sel = (it == v.end() || it + 1 == v.end()) ? v.front() : *(it + 1);  // a second click shows the next night of that day
							}
						}
						if (sel) KKMenu::AddRect(dl, P(x + 2, y + 2), P(x + 118, y + 142), Cl(232, 189, 106, 1.0f), 5.0f * s);
					}
					if (s_sel >= 0 && s_sel < static_cast<int>(N.size())) {
						const auto&       r = N[s_sel];
						const std::string him = Shelf::ManName(r.man);
						if (!Img(ManFace(r.man), 1040, 290, 1270, 560)) TC(1155, 425, 18, Cl(255, 215, 232, 0.6f), "相手の顔");
						KKMenu::AddRectFilled(dl, P(1060, 532), P(1250, 578), Cl(176, 34, 90, 1.0f));
						KKMenu::AddRect(dl, P(1060, 532), P(1250, 578), Cl(232, 189, 106, 1.0f), 2.0f * s);
						TC(1155, 556, 24, WHITE, him);
						TC(1540, 320, 46, HOT, std::format("第 {} 夜", s_sel + 1));
						TC(1540, 372, 18, SUB, std::format("第4紀{}年 {}{}日", r.year, kMonthN[r.month % 12], r.dom));
						TC(1540, 402, 20, INK, r.place);
						const int lw = Night::Lewd(r);
						T(1340, 424, 18, SUB, "淫らさ");
						for (int i = 0; i < 5; ++i) HeartAt(1420.0f + i * 32.0f, 434, 11, i < lw ? Cl(224, 68, 127, 1.0f) : Cl(227, 207, 194, 1.0f));
						T(1340, 458, 19, RIB, Night::Quote(r));
						{
							float tx = 1336.0f, ty = 500.0f;
							for (auto& tg : Night::Tags(r)) {
								const float w = 17.0f * Chars(tg.c_str()) + 32.0f;
								if (tx + w > 1754.0f) tx = 1336.0f, ty += 38.0f;
								if (ty > 540.0f) break;
								tx += PillG(tx, ty, tg, tg.find("受精") != std::string::npos ? 194 : 214, tg.find("受精") != std::string::npos ? 48 : 70, tg.find("受精") != std::string::npos ? 111 : 130) + 8.0f;
							}
						}
						{  // what they did
							static const char* kAct[] = { "手", "口", "胸", "太もも", "前", "後ろ" };
							for (int b = 0; b < 6; ++b) {
								const float x = 1070.0f + b * 114.0f;
								const bool  on = (r.acts >> b) & 1;
								KKMenu::AddRectFilled(dl, P(x, 676), P(x + 100, 776), on ? Cl(214, 70, 130, 0.95f) : Cl(60, 20, 40, 0.8f));
								KKMenu::AddRect(dl, P(x, 676), P(x + 100, 776), on ? Cl(255, 226, 160, 1.0f) : Cl(140, 100, 70, 0.6f), 2.0f * s);
								TC(x + 50, 726, b == 3 ? 22 : 30, on ? WHITE : Cl(200, 160, 180, 0.5f), kAct[b]);
							}
						}
						T(1360, 874, 18, SUB, std::format("{}　{}分", r.place, std::max(1, r.secs / 60)));
						std::vector<std::string> lines;
						for (auto& l : Night::Story(r, him)) for (auto& w : Wrap(l, 30)) lines.push_back(w);
						for (std::size_t i = 0; i < lines.size() && i < 8; ++i) T(1088, 924 + i * 42.0f, 21, INK, lines[i]);
						if (r.flags & Night::kConcF) Seal(1660, 1150, "受精", "確 認");
					} else {
						TC(1405, 700, 22, Cl(255, 215, 232, 0.8f), N.empty() ? "まだ、誰とも夜を過ごしていない" : "日付を選ぶと、その夜の頁が開く");
					}
				} else if (g_sp == 2) {  // 子供図鑑
					Img((dir / L"kids.jpg").wstring(), 0, 0, 1800, 1300);
					struct KR { const Man* m; const Kid* k; int nth; };
					std::vector<KR> all;
					for (auto& m : g_men)
						for (std::size_t i = 0; i < m.kids.size(); ++i) all.push_back({ &m, &m.kids[i], static_cast<int>(i) + 1 });
					std::sort(all.begin(), all.end(), [](const KR& a, const KR& b) { return a.k->order < b.k->order; });
					static int s_kp = 0, s_kid = 0;
					if (s_kid >= static_cast<int>(all.size())) s_kid = 0;
					int boys = 0, girls = 0, fathers = 0, traits = 0;
					for (auto& m : g_men) fathers += !m.kids.empty();
					for (auto& kr : all) (kr.k->girl ? girls : boys)++, traits += kr.k->trait != 0;
					T(690, 128, 40, GOLDT, std::format("{} 人", all.size()));
					T(898, 128, 40, GOLDT, std::format("{} 人", boys));
					T(1106, 128, 40, GOLDT, std::format("{} 人", girls));
					T(1314, 128, 40, GOLDT, std::format("{} 人", fathers));
					T(1522, 128, 40, GOLDT, std::format("{} 人", traits));
					auto Origin = [&](const KR& kr) -> std::string {
						switch (kr.k->how) {
						case 2: return "破れた膜の子";
						case 3: return "瓶の種の子";
						case 4: return "運ばれた種の子";
						case 5: return "望まれた生の子";
						default: return kr.m->race.empty() ? std::string("契りの夜の子") : kr.m->race + "の血を引く子";
						}
					};
					static const float kPx[] = { 190, 486, 190, 486 }, kPy[] = { 350, 350, 790, 790 };
					const int pages = std::max(1, (static_cast<int>(all.size()) + 3) / 4);
					s_kp = std::clamp(s_kp, 0, pages - 1);
					for (int q = 0; q < 4; ++q) {
						const int i = s_kp * 4 + q;
						if (i >= static_cast<int>(all.size())) break;
						const auto& kr = all[i];
						const float x = kPx[q], y = kPy[q];
						if (i == s_kid) KKMenu::AddRect(dl, P(x - 118, y - 18), P(x + 118, y + 258), Cl(255, 110, 170, 1.0f), 6.0f * s);
						if (!Img(KidFace(kr.k->actor), x - 100, y, x + 100, y + 240)) TC(x, y + 120, 16, Cl(255, 255, 255, 0.6f), "子の顔");
						KKMenu::AddRectFilled(dl, P(x - 90, y + 222), P(x + 90, y + 262), Cl(176, 34, 90, 1.0f));
						KKMenu::AddRect(dl, P(x - 90, y + 222), P(x + 90, y + 262), Cl(232, 189, 106, 1.0f), 2.0f * s);
						TC(x, y + 242, 22, WHITE, kr.k->name);
						TC(x, y + 300, 19, RIB, Origin(kr));
						TC(x, y + 328, 16, SUB, "父　" + kr.m->name);
						if (In(x - 110, y - 10, x + 110, y + 340) && click) s_kid = i;
					}
					if (pages > 1) {
						if (Btn(80, 1196, 300, 1236, "◀ 前の4人", s_kp > 0)) --s_kp;
						if (Btn(376, 1196, 596, 1236, "次の4人 ▶", s_kp < pages - 1)) ++s_kp;
					}
					if (all.empty()) {
						TC(338, 700, 22, SUB, "まだ、子を産んでいない");
					} else {
						const auto& kr = all[s_kid];
						if (!Img(KidFace(kr.k->actor), 690, 300, 950, 640)) TC(820, 470, 18, Cl(255, 255, 255, 0.6f), "子の顔");
						KKMenu::AddRectFilled(dl, P(720, 620), P(920, 664), Cl(176, 34, 90, 1.0f));
						KKMenu::AddRect(dl, P(720, 620), P(920, 664), Cl(232, 189, 106, 1.0f), 2.0f * s);
						TC(820, 642, 24, WHITE, kr.k->name);
						T(1040, 346, 44, HOT, Origin(kr));
						std::string born = "―";
						for (auto& e : Chron::g_ev) if (e.man == kr.m->id && e.type == Chron::kBirth && e.n == kr.nth) born = Chron::DateOf(e.day);
						const std::string myR = pc && pc->GetRace() ? RaceName(pc->GetRace()) : std::string();
						const std::string vals[] = { kr.m->name + (kr.m->race.empty() ? std::string() : "（" + kr.m->race + "）"), me + (myR.empty() ? std::string() : "（" + myR + "）"), born,
							kr.k->trait ? std::string(Chron::TraitName(kr.k->trait)) : std::string("なし") };
						for (int i = 0; i < 4; ++i) T(1210, 452 + i * 56.0f, 24, i == 3 && kr.k->trait ? HOT : INK, vals[i]);
						std::vector<std::string> about;
						about.push_back(std::format("第{}子・{}", kr.k->order, kr.k->girl ? "女の子" : "男の子"));
						about.push_back(std::format("{}の{}人目の子。", kr.m->name, kr.nth));
						static const char* kTr[] = { "", "父ゆずりの、強い腕を持つ。", "父ゆずりの、すばしこい脚を持つ。", "指先に、父の魔力が宿っている。", "槌の音を聞くと、目を輝かせる。", "めったに熱を出さない、丈夫な子。" };
						about.push_back(kr.k->trait && kr.k->trait <= 5 ? kTr[kr.k->trait] : "まだ、どんな才があるかは分からない。");
						{
							auto a = RE::TESForm::LookupByID<RE::Actor>(kr.k->actor);
							const bool nearHer = a && pc && a->Is3DLoaded() && !a->IsDead() && a->GetPosition().GetDistance(pc->GetPosition()) < 3000.0f;
							about.push_back(kr.k->baby ? "いまは、あなたの腕の中で眠っている。" : !kr.k->died.empty() && kr.k->died != "―" ? "……" + kr.k->died + "、この世を去った。" : a && a->IsDead() ? "……もう、この世にはいない。" : nearHer ? "いまは、すぐそばにいる。" : "いまは、離れて暮らしている。");
						}
						float ay = 836.0f;
						for (auto& l : about) for (auto& w : Wrap(l, 19)) { T(716, ay, 21, INK, w); ay += 44.0f; }
						std::vector<std::string> rec;
						static const char* kHow[] = { "", "契りの夜に宿った子。", "薄い膜が破れて、宿った子。", "瓶に詰めた種から、宿った子。", "後ろで運ばれた種から、宿った子。", "生のままを望んだ夜に、宿った子。" };
						rec.push_back(kr.k->how >= 1 && kr.k->how <= 5 ? kHow[kr.k->how] : kHow[1]);
						rec.push_back(std::format("父は{}。", kr.m->name));
						rec.push_back(born == "―" ? std::string("生まれた日は、記されていない。") : born + "に生まれた。");
						rec.push_back(kr.k->girl ? "母に似た、よく笑う娘。" : "父に似た、よく泣く息子。");
						float ry = 840.0f;
						for (auto& l : rec) for (auto& w : Wrap(l, 22)) { T(1228, ry, 21, INK, w); ry += 56.0f; }
						Seal(1660, 1150, "誕生", "記 録");
					}
				} else if (g_sp == 3) {  // 受精の瞬間
					Img((dir / L"fert.jpg").wstring(), 0, 0, 1800, 1300);
					if (Btn(1200, 1150, 1710, 1222, "")) s_spAt = RealSeconds();
					const float s_at = s_spAt;
					std::vector<const Chron::Ev*> ev;
					for (auto& e : Chron::g_ev) if (e.type == Chron::kConceive) ev.push_back(&e);
					std::reverse(ev.begin(), ev.end());
					const std::string who = ev.empty() ? std::string() : Shelf::ManName(ev.front()->man);
					Night::Swim(dl, [&](float x, float y) { return P(x + 36.0f, y + 264.0f); }, s, std::fmod(RealSeconds() - s_at, 6.0f), 1.0f, who);
					static const char* kHowS[] = { "契りの夜", "契りの夜", "膜が破れて", "瓶の種", "運ばれた種", "望んだ生" };
					for (std::size_t i = 0; i < ev.size() && i < 4; ++i) {
						const float y = 390.0f + i * 170.0f;
						Orb(1215, y + 50, 30);
						const std::string nm = Shelf::ManName(ev[i]->man);
						T(1272, y + 10, 28, INK, nm);
						T(1272, y + 52, 18, SUB, Chron::DateOf(ev[i]->day) + "　" + kHowS[std::min<int>(ev[i]->pad, 5)]);
						PillG(1272, y + 88, "勝った種：" + nm, 214, 70, 130);
					}
					if (ev.empty()) TC(1455, 600, 20, SUB, "まだ、胎は誰の種も選んでいない");
					else if (ev.size() > 4) TC(1455, 1100, 16, SUB, std::format("全{}回のうち、新しい4回", ev.size()));
				} else if (g_sp == 4) {  // 実績
					Img((dir / L"tro.jpg").wstring(), 0, 0, 1800, 1300);
					int raw = 0, bottle = 0, inside = 0;
					for (auto& e : Chron::g_ev) raw += e.type == Chron::kRaw, bottle += e.type == Chron::kConceive && e.pad == 3;
					for (auto& c : Chron::g_cnt) inside += c.inside;
					int maxClimax = 0, defeatConc = 0, longest = 0;
					for (auto& n : Night::g_n) {
						maxClimax = std::max<int>(maxClimax, n.climax);
						defeatConc += (n.flags & Night::kDefeatF) && (n.flags & Night::kConcF);
						longest = std::max<int>(longest, n.secs);
					}
					int fathers = 0;
					for (auto& m : g_men) fathers += !m.kids.empty();
					struct A { const char* n; int tier; const char* d; int cur, need; };
					const A ach[] = {
						{ "初めての生", 0, "初めて、生で受け入れる", raw, 1 }, { "白濁の五十夜", 1, "中に五十回、注がれる", inside, 50 }, { "一夜五度", 1, "ひと晩に五度、果てる", maxClimax, 5 },
						{ "敗者の胎", 0, "闘技場で負けた夜に、宿す", defeatConc, 1 }, { "瓶の授かり", 2, "瓶の種で、宿す", bottle, 1 }, { "四つの血", 0, "四人の男の子を産む", fathers, 4 },
						{ "五児の母", 0, "五人の子を産む", g_kidsTotal, 5 }, { "真紅の尻", 2, "尻を三十回、叩かれる", Body::g_rec.spanked, 30 }, { "十人の男", 1, "十人の男を受け入れる", Stud::Lovers(), 10 },
						{ "乳を捧げし者", 1, "乳を十本、搾る", Shelf::g_made, 10 }, { "白むまで", 2, "ひと晩、十五分を超えて抱かれる", longest / 60, 15 }, { "百夜の記録", 0, "日誌に百の夜を綴る", static_cast<int>(Night::g_n.size()), 100 },
					};
					static const int kMed[3][3] = { { 232, 189, 106 }, { 200, 200, 214 }, { 212, 119, 62 } };
					static const char* kTierN[] = { "金", "銀", "銅" };
					int done = 0, byTier[3]{};
					for (int i = 0; i < 12; ++i) {
						const auto& a = ach[i];
						const bool  ok = a.cur >= a.need;
						done += ok, byTier[a.tier] += ok;
						const float x = 80.0f + (i % 3) * 570.0f, y = 400.0f + (i / 3) * 205.0f;
						if (ok) KKMenu::AddRectFilled(dl, P(x + 2, y + 2), P(x + 528, y + 178), Cl(255, 214, 230, 0.55f));
						const float cx = x + 80, cy = y + 90;
						if (ok) {
							KKMenu::AddCircleFilled(dl, P(cx, cy), 48 * s, Cl(kMed[a.tier][0] / 2, kMed[a.tier][1] / 2, kMed[a.tier][2] / 2, 1.0f), 40);
							KKMenu::AddCircleFilled(dl, P(cx, cy), 44 * s, Cl(kMed[a.tier][0], kMed[a.tier][1], kMed[a.tier][2], 1.0f), 40);
							KKMenu::AddCircleFilled(dl, P(cx, cy), 32 * s, Cl(std::min(255, kMed[a.tier][0] + 30), std::min(255, kMed[a.tier][1] + 30), std::min(255, kMed[a.tier][2] + 30), 1.0f), 40);
							HeartAt(cx, cy - 4, 14, a.tier == 0 ? Cl(194, 48, 111, 1.0f) : WHITE);
						} else {
							KKMenu::AddCircleFilled(dl, P(cx, cy), 46 * s, Cl(216, 198, 184, 1.0f), 40);
							TC(cx, cy, 30, Cl(154, 133, 118, 1.0f), "？");
						}
						T(x + 150, y + 26, 30, ok ? INK : Cl(168, 150, 138, 1.0f), a.n);
						T(x + 150, y + 76, 19, ok ? SUB : Cl(179, 161, 150, 1.0f), ok ? std::string(a.d) : std::string("条件：") + a.d);
						const float f = std::clamp(static_cast<float>(a.cur) / a.need, 0.0f, 1.0f);
						KKMenu::AddRectFilled(dl, P(x + 150, y + 130), P(x + 430, y + 144), Cl(234, 214, 204, 1.0f));
						KKMenu::AddRectFilled(dl, P(x + 150, y + 130), P(x + 150 + std::max(8.0f, 280.0f * f), y + 144), ok ? Cl(224, 68, 127, 1.0f) : Cl(200, 160, 168, 1.0f));
						T(x + 444, y + 126, 17, SUB, std::format("{}/{}", std::min(a.cur, a.need * 99), a.need));
						PillG(x + 440, y + 18, kTierN[a.tier], kMed[a.tier][0], kMed[a.tier][1], kMed[a.tier][2]);
					}
					T(690, 128, 40, GOLDT, std::format("{} / 12", done));
					T(898, 128, 40, GOLDT, std::to_string(byTier[0]));
					T(1106, 128, 40, GOLDT, std::to_string(byTier[1]));
					T(1314, 128, 40, GOLDT, std::to_string(byTier[2]));
					T(1522, 128, 40, GOLDT, std::format("{}%", done * 100 / 12));
				}
			} else if (g_page == 0) {

				Img((dir / L"cover.jpg").wstring(), 0, 0, 1800, 1300);
				Her(false, 60, 290, 496, 1226);
				T(582, 270, 28, INK, me);
				T(582 + 28.0f * Chars(me.c_str()) + 14, 280, 17, SUB, myRace);
				{  // 0.18.54: her special titles, in gold (up to three)
					float gx = 582.0f;
					const auto sp = SpTitle::All();
					for (std::size_t i = 0; i < sp.size() && i < 3; ++i) gx += PillG(gx, 222, std::string("★ ") + sp[i].name, 214, 160, 48) + 10.0f;
				}
				for (std::size_t i = 0; i < herLines.size(); ++i) T(582, 336 + i * 29.0f, 19, INK, herLines[i]);
				Tags(578, 346 + herLines.size() * 29.0f + 10, herTags, Cl(214, 70, 130, 1.0f));
				{
					const float y = 346 + herLines.size() * 29.0f + 10 + ((herTags.size() + 1) / 2) * 40.0f + 30;
					// 0.18.51: her profile, as an eroge heroine's sheet: age, height, measurements, what she has lived, her body now
					std::vector<std::string> prof;
					{
						auto        base = pc ? pc->GetActorBase() : nullptr;
						const float weight = base ? base->weight : 50.0f;
						float       hgt = base ? base->height : 1.0f;
						if (auto rc = pc ? pc->GetRace() : nullptr) hgt *= rc->data.height[1];
						int st = -1;
						float days = 0.0f;
						{
							std::scoped_lock l(Womb::g_lock);
							st = Womb::g_data.state;
							days = Womb::g_data.daysIn;
						}
						const int   years = RE::Calendar::GetSingleton() ? static_cast<int>(RE::Calendar::GetSingleton()->GetDaysPassed() / 365.0f) : 0;
						const int   age = std::max(18, g_settings.herAge) + years;
						const float belly = st == 4 ? 3.0f : st == 5 ? 12.0f : st == 6 || st == 7 ? 24.0f : 0.0f;
						const int   B = static_cast<int>(78.0f + weight * 0.18f + (Lact::On() ? 4.0f : 0.0f) + (st >= 4 && st <= 7 ? 3.0f : 0.0f));
						const int   Wst = static_cast<int>(56.0f + weight * 0.10f + belly);
						const int   H = static_cast<int>(82.0f + weight * 0.16f + (g_kidsTotal > 0 ? 2.0f : 0.0f));
						const int   under = static_cast<int>(64.0f + weight * 0.08f);
						const int   cupI = std::clamp(static_cast<int>((B - under - 7) / 2.5f), 0, 9);
						static const char* kCup[] = { "A", "B", "C", "D", "E", "F", "G", "H", "I", "J" };
						prof.push_back(std::format("{}歳　身長 {}cm", age, static_cast<int>(165.0f * hgt)));
						prof.push_back(std::format("B{}({})　W{}　H{}", B, kCup[cupI], Wst, H));
						prof.push_back(std::format("経験人数 {}人　{}", std::max(Stud::Lovers(), Body::Virgin() ? 0 : 1), Body::FirstLine()));
						prof.push_back(std::format("交わり {}回　絶頂 {}回", Body::g_rec.frontRecv + Body::g_rec.front + Body::g_rec.rear, Body::g_rec.climax));
						prof.push_back(std::format("受精 {}回　出産 {}人", Body::g_rec.conceive, g_kidsTotal));
						std::string now = Womb::Name(st);
						if (st >= 4 && st <= 7) now += std::format("（{}日目）", static_cast<int>(days) + 1);
						if (st == 1) now += "・危険日";
						if (Lact::On()) now += "・母乳";
						if (!now.empty()) prof.push_back("いま：" + now);
						prof.push_back(std::format("搾った乳 {}本", Shelf::g_made));
						if (Rear::g_r.beltScenes >= 1.0f) prof.push_back(std::format("貞操帯をしたまま抱かれた {}回", static_cast<int>(Rear::g_r.beltScenes)));
						if (Rear::g_r.maxHours >= 0.5f) prof.push_back(std::format("栓をしたまま 最長{}時間（運んだ種 {}ml）", static_cast<int>(Rear::g_r.maxHours), static_cast<int>(Rear::g_r.totalMl)));
					}
					for (std::size_t i = 0; i < prof.size(); ++i) T(582, y + i * 30.0f, 19, SUB, prof[i]);
				}
				for (std::size_t i = 0; i < g_men.size() && i < 8; ++i) {
					const auto& m = g_men[i];
					const float y = 176 + i * 136.0f;
					const bool  hov = In(966, y, 1734, y + 120);
					if (hov) KKMenu::AddRectFilled(dl, P(970, y + 4), P(1730, y + 116), Cl(255, 170, 200, 0.25f));
					static const std::uint32_t kTheme[] = { Cl(224, 68, 127, 1.0f), Cl(63, 143, 85, 1.0f), Cl(192, 97, 44, 1.0f), Cl(79, 127, 196, 1.0f) };
					KKMenu::AddCircleFilled(dl, P(1020, y + 60), 40 * s, kTheme[m.theme], 32);
					TC(1020, y + 60, 30, Cl(255, 255, 255, 1.0f), Glyphs(m.name.empty() ? "？" : m.name)[0]);
					T(1080, y + 18, 28, INK, m.name);
					T(1080 + 28.0f * Chars(m.name.c_str()) + 14, y + 28, 17, SUB, m.race);
					std::string facts;
					if (!m.kids.empty()) facts += std::format("子 {}人　", m.kids.size());
					if (m.carrying) facts += "いま身ごもっている　";
					if (m.poured) facts += std::format("注いだ種 {}本　", m.poured);
					if (m.bottles) facts += std::format("瓶 {}本　", m.bottles);
					if (m.milk) facts += std::format("乳を飲んだ {}本　", m.milk);
					if (m.first) facts += "はじめての人";
					T(1080, y + 70, 19, HOT, facts.empty() ? std::string("まだ何も実っていない") : facts);
					if (hov && click) g_page = static_cast<int>(i) + 1;
				}
				if (g_men.empty()) TC(1350, 600, 22, SUB, "まだ、誰とも契りを結んでいない");
				{
					const bool hov = In(150, 1180, 410, 1216);
					KKMenu::AddRectFilled(dl, P(150, 1180), P(410, 1216), hov ? Cl(226, 84, 146, 0.95f) : Cl(120, 30, 70, 0.85f));
					TC(280, 1198, 18, Cl(255, 240, 245, 1.0f), "今の姿を撮り直す");
					if (hov && click) SKSE::GetTaskInterface()->AddTask([] { Shoot(true); });
					{  // 0.18.53: the request book
						const bool hk = In(430, 1180, 690, 1216);
						KKMenu::AddRectFilled(dl, P(430, 1180), P(690, 1216), hk ? Cl(226, 84, 146, 0.95f) : Cl(150, 90, 30, 0.9f));
						TC(560, 1198, 18, Cl(255, 240, 245, 1.0f), "♥ 血統の依頼 ♥");
						if (hk && click) SKSE::GetTaskInterface()->AddTask([] { Kin::Open(); });
					}
					{  // 0.18.57: the book's extra pages
						static const char* kSp[] = { "閨の日誌", "子供図鑑", "受精の記録", "実　績" };
						for (int k = 0; k < 4; ++k) {
							const float x0 = 560.0f + k * 190.0f;
							const bool  h3 = In(x0, 1226, x0 + 180, 1262);
							KKMenu::AddRectFilled(dl, P(x0, 1226), P(x0 + 180, 1262), h3 ? Cl(226, 84, 146, 0.95f) : Cl(120, 30, 70, 0.9f));
							KKMenu::AddRect(dl, P(x0, 1226), P(x0 + 180, 1262), Cl(232, 189, 106, 0.9f), 1.5f * s);
							TC(x0 + 90, 1244, 18, Cl(255, 240, 245, 1.0f), kSp[k]);
							if (h3 && click) g_sp = k + 1;
						}
					}
					for (int k = 0; k < 2; ++k) {  // 0.18.46: or pose and frame it yourself
						const float x0 = 80.0f + k * 200.0f;
						const bool  h2 = In(x0, 1130, x0 + 190, 1166);
						KKMenu::AddRectFilled(dl, P(x0, 1130), P(x0 + 190, 1166), h2 ? Cl(226, 84, 146, 0.95f) : Cl(90, 24, 56, 0.85f));
						TC(x0 + 95, 1148, 16, Cl(255, 240, 245, 1.0f), k == 0 ? "立ち絵を自由に撮る" : "顔を自由に撮る");
						if (h2 && click) SKSE::GetTaskInterface()->AddTask([k] { PhotoStart(k); });
					}
				}
			} else {
				const auto& m = g_men[g_page - 1];
				static const wchar_t* kTheme[] = { L"pink", L"orc", L"cu", L"nord" };
				// 0.18.63: the children are on their own tab (血の系譜), not on this record of what they did
				Img((dir / std::format(L"page_{}_0.jpg", kTheme[m.theme])).wstring(), 0, 0, 1800, 1300);
				Her(false, 60, 290, 496, 1226);
				Her(true, 960, 90, 1210, 380);
				Img(ManFace(m.id), 1498, 88, 1752, 356);  // 0.18.53: his face, once photographed
				TC(317, 100, 34, RIB, std::format("{}と{}との", me, m.name));
				TC(317, 208, 16, SUB, std::format("— Breeding Record  No.{:02} —", g_page));
				// 0.18.53: the tabs of his page, drawn from the same painted art as the 血統の書 prototype (ft/mkgame.py):
				// a full page per tab and the pieces that change (route steps, photos, titles...) swapped by what they have lived.
				const wchar_t* th = kTheme[m.theme];
				auto Sp = [&](const std::wstring& name, float x, float y, float w, float h) { return Img((dir / std::format(L"{}_{}.png", name, th)).wstring(), x, y, x + w, y + h); };
				auto Num = [&](const wchar_t* pre, float x, float y, const std::string& v, float adv, float w, float h) {
					for (char c : v) {
						const std::wstring k = c == '/' ? L"sl" : c == '%' ? L"pc" : std::wstring(1, static_cast<wchar_t>(c));
						Sp(std::wstring(pre) + k, x, y, w, h);
						x += adv;
					}
				};
				const auto* cnt = Chron::C(m.id, false);
				const int   kidsN = static_cast<int>(m.kids.size());
				const int   scenes = cnt ? cnt->scenes : 0;
				const int   milkN = m.milk + (cnt ? cnt->milk : 0);
				const int   concN = std::max(Chron::Count(m.id, Chron::kConceive), kidsN + (m.carrying ? 1 : 0));
				const int   score = scenes + (cnt ? cnt->inside : 0) + concN * 3 + kidsN * 3 + std::min(milkN, 10);
				static const int kLvAt[] = { 0, 3, 8, 15, 25 };
				int lv = 1;
				for (int i = 4; i >= 0; --i) if (score >= kLvAt[i]) { lv = i + 1; break; }
				const float lvFrac = lv >= 5 ? 1.0f : static_cast<float>(score - kLvAt[lv - 1]) / static_cast<float>(kLvAt[lv] - kLvAt[lv - 1]);
				const auto  INKC = Cl(59, 12, 34, 1.0f), SUBC = Cl(154, 107, 60, 1.0f), RIBC = Cl(122, 31, 69, 1.0f), ACCC = Cl(194, 48, 111, 1.0f), CREAM = Cl(255, 236, 190, 1.0f);
				std::vector<const Chron::Ev*> evs;
				for (auto& e : Chron::g_ev) if (e.man == m.id) evs.push_back(&e);
				std::stable_sort(evs.begin(), evs.end(), [](const Chron::Ev* a, const Chron::Ev* b) { return a->day < b->day; });
				auto has = [&](std::uint8_t t) { return Chron::Has(m.id, t); };
				static const std::uint8_t kMem[] = { Chron::kMeet, Chron::kFront, Chron::kOral, Chron::kBreast, Chron::kAnal, Chron::kInside, Chron::kConceive, Chron::kBirth, Chron::kMilk, Chron::kRaw, Chron::kPlug, Chron::kBelt };
				bool memOn[12];
				int  memOpen = 0;
				for (int i = 0; i < 12; ++i) memOpen += memOn[i] = has(kMem[i]) || (kMem[i] == Chron::kBirth && kidsN) || (kMem[i] == Chron::kMilk && milkN) || (kMem[i] == Chron::kConceive && concN);
				const bool ttl[] = { concN > 0, milkN > 0, has(Chron::kAnal), kidsN >= 1, scenes >= 10, kidsN >= 2, kidsN >= 3 };
				int ttlN = 0;
				for (bool b : ttl) ttlN += b;
				auto Memo = [&](const std::string& head, const std::string& line, const std::string& date) {  // an ADV text box, typed out
					const auto        gl = Glyphs(line);
					const std::size_t shown = std::min<std::size_t>(gl.size(), static_cast<std::size_t>((RealSeconds() - g_memoAt) * 18.0f));
					std::string       txt;
					for (std::size_t i = 0; i < shown; ++i) txt += gl[i];
					KKMenu::AddRectFilled(dl, P(60, 1060), P(1740, 1236), Cl(40, 8, 26, 0.96f));
					KKMenu::AddRect(dl, P(60, 1060), P(1740, 1236), Cl(232, 189, 106, 1.0f), 3.0f * s);
					KKMenu::AddRect(dl, P(68, 1068), P(1732, 1228), Cl(255, 242, 200, 0.6f), 1.0f * s);
					KKMenu::AddRectFilled(dl, P(90, 1036), P(110 + 26.0f * Chars(head.c_str()) + 30, 1080), Cl(214, 62, 128, 1.0f));
					KKMenu::AddRect(dl, P(90, 1036), P(110 + 26.0f * Chars(head.c_str()) + 30, 1080), Cl(255, 242, 200, 1.0f), 1.5f * s);
					T(110, 1044, 24, Cl(255, 255, 255, 1.0f), head);
					if (!date.empty()) T(1400, 1046, 16, Cl(232, 189, 106, 1.0f), date);
					T(110, 1110, 30, Cl(255, 255, 255, 1.0f), txt);
					if (shown >= gl.size()) TC(1700, 1206, 18, Cl(255, 242, 200, 0.5f + 0.5f * std::sin(RealSeconds() * 5.0f)), "▼");
					if (In(60, 1060, 1740, 1236) && click && shown >= gl.size()) g_memo = -1;
				};
				auto DateFor = [&](std::uint8_t t) { for (auto* e : evs) if (e->type == t) return Chron::DateOf(e->day); return std::string(); };
				if (g_tab == 1) {  // ルート ・ 契りの道筋
					Img((dir / std::format(L"route_{}.jpg", th)).wstring(), 0, 0, 1800, 1300);
					TC(328, 92, 30, RIBC, m.name + " ルート");
					Sp(std::format(L"lv{}", lv), 700, 112, 190, 100);
					Sp(std::format(L"lvt{}", lv), 870, 118, 520, 60);
					if (lvFrac > 0.0f) KKMenu::AddRectGradient(dl, P(883, 181), P(883 + 814.0f * lvFrac, 197), Cl(255, 176, 206, 1.0f), Cl(224, 68, 127, 1.0f), Cl(224, 68, 127, 1.0f), Cl(255, 176, 206, 1.0f));
					for (int i = 1; i < 5; ++i) Sp(std::format(L"hb_{}", lvFrac * 5.0f >= i || lv >= 5 ? 1 : 0), 880 + 820.0f * i / 5.0f - 26, 163, 52, 52);
					if (lv < 5) {
						const int left = std::max(1, kLvAt[lv] - score);
						KKMenu::AddText(dl, 16 * s, P(1700 - 16.0f * 15, 146), Cl(255, 215, 232, 1.0f), std::format("次のレベルまで あと {}回の契り", left).c_str());
					} else TC(1600, 154, 16, Cl(255, 215, 232, 1.0f), "これ以上ない、ふたりの仲");
					const bool st[] = { true, has(Chron::kFront) || has(Chron::kAnal), has(Chron::kInside) || has(Chron::kPour), concN > 0, kidsN >= 1, milkN > 0 || has(Chron::kMilk),
						concN >= 2, scenes >= 10, kidsN + (m.carrying ? 1 : 0) >= 3, lv >= 5 };
					int next = -1;
					for (int i = 0; i < 10; ++i) if (!st[i]) { next = i; break; }
					static const float nx[] = { 150, 400, 650, 900, 400, 650, 900, 400, 650, 900 }, ny[] = { 420, 420, 420, 420, 640, 640, 640, 860, 860, 860 };
					static const int   ea[] = { 0, 1, 2, 3, 2, 4, 5, 4, 6, 6, 7, 8 }, eb[] = { 1, 2, 3, 4, 5, 5, 6, 6, 7, 8, 9, 9 };
					for (int e = 0; e < 12; ++e) {
						const bool ok = st[eb[e]];
						KKMenu::AddLine(dl, P(nx[ea[e]], ny[ea[e]]), P(nx[eb[e]], ny[eb[e]]), ok ? Cl(201, 160, 90, 1.0f) : Cl(217, 198, 182, 1.0f), (ok ? 6.0f : 3.0f) * s);
					}
					for (int k = 0; k < 10; ++k) Sp(std::format(L"rn{}_{}", k, st[k] ? 1 : k == next ? 2 : 0), nx[k] - 130, ny[k] - 120, 260, 200);
					const bool ends[] = { lv >= 5, milkN >= 100, kidsN >= 5 };
					for (int i = 0; i < 3; ++i) Sp(std::format(L"re{}_{}", i, ends[i] ? 1 : 0), 70.0f + i * 370.0f, 990, 372, 232);
					static const char* kVoice[] = { "「……いい匂いがするな。お前は？」", "「力を抜け。俺に任せろ」", "「……全部、受け止めろ」", "「俺の子を、孕め」", "「甘い……もっと飲ませろ」", "「……よく頑張ったな」" };
					static const char* kVoiceT[] = { "出会い", "初めての夜", "中に注がれて", "受精", "母乳", "出産" };
					const bool vo[] = { st[0], st[1], st[2], st[3], st[5], st[4] };
					for (int i = 0; i < 6; ++i) {
						const float y = 356.0f + i * 72.0f;
						Sp(std::format(L"rv{}_{}", i, vo[i] ? 1 : 0), 1290, y, 450, 60);
						if (vo[i] && In(1290, y, 1740, y + 60) && click) g_memo = 100 + i, g_memoAt = RealSeconds();
					}
					bool face = std::filesystem::exists(ManFace(m.id));
					const bool ex[] = { memOpen >= 4, face, lv >= 5, ends[0] || ends[1] || ends[2] };
					for (int i = 0; i < 4; ++i) Sp(std::format(L"rx{}_{}", i, ex[i] ? 1 : 0), 1286, 926.0f + i * 76.0f, 442, 70);
					if (g_memo >= 100 && g_memo < 106) Memo(m.name + "　" + kVoiceT[g_memo - 100], kVoice[g_memo - 100], {});
				} else if (g_tab == 2) {  // 記録の年表
					Img((dir / std::format(L"tl_{}.jpg", th)).wstring(), 0, 0, 1800, 1300);
					TC(328, 92, 30, RIBC, m.name + "との日々");
					T(700, 116, 40, CREAM, std::format("{} 件", evs.size()));
					if (!evs.empty()) {
						T(1030, 124, 22, CREAM, Chron::DateOf(evs.front()->day));
						T(1360, 124, 22, CREAM, Chron::Title(evs.back()->type));
					}
					const std::size_t from = evs.size() > 7 ? evs.size() - 7 : 0;
					for (int i = 0; i < 7; ++i) {
						const float y = 282.0f + i * 132.0f;
						const std::size_t k = from + i;
						if (k >= evs.size()) {  // an empty line of the book: paper over it
							const float t0 = (y - 256.0f) / 990.0f, t1 = (y + 120.0f - 256.0f) / 990.0f;
							auto pc0 = Cl(255 - static_cast<int>(12 * t0), 250 - static_cast<int>(30 * t0), 243 - static_cast<int>(45 * t0), 1.0f);
							auto pc1 = Cl(255 - static_cast<int>(12 * t1), 250 - static_cast<int>(30 * t1), 243 - static_cast<int>(45 * t1), 1.0f);
							KKMenu::AddRectGradient(dl, P(96, y - 6), P(1712, y + 122), pc0, pc0, pc1, pc1);
							if (i == 0 || k == evs.size()) KKMenu::AddLine(dl, P(120, y - 6), P(120, y + 122), Cl(232, 189, 106, 1.0f), 4.0f * s);
							if (k == evs.size() && i == static_cast<int>(evs.size() - from)) TC(906, y + 56, 20, SUBC, evs.empty() ? "まだ、ふたりの記録はない" : "― ここから先は、まだ白紙 ―");
							continue;
						}
						const auto& e = *evs[k];
						std::string title = Chron::Title(e.type);
						if (e.type == Chron::kBirth && e.n >= 1 && e.n <= kidsN) title += "　" + m.kids[e.n - 1].name;
						T(340, y + 14, 16, SUBC, Chron::DateOf(e.day));
						T(340, y + 38, 28, INKC, title);
						if (e.type == Chron::kRaw) {  // 0.18.54: his way
							int nth = 0;
							for (std::size_t q = 0; q <= k; ++q) nth += evs[q]->type == Chron::kRaw;
							T(340, y + 80, 18, ACCC, Persona::RawEvent(Persona::Of(m.id), nth));
						} else T(340, y + 80, 18, ACCC, Chron::Line(e.type));
					}
					if (from) TC(906, 1232, 16, Cl(255, 215, 232, 1.0f), std::format("全{}件のうち、新しい7件", evs.size()));
				} else if (g_tab == 3) {  // 回想 ・ 思い出のアルバム (two pages of six photos)
					Img((dir / std::format(L"gal_{}.jpg", th)).wstring(), 0, 0, 1800, 1300);
					TC(370, 98, 34, RIBC, m.name + "との");
					Num(L"dg_", 800, 126, std::format("{}/12", memOpen), 32, 60, 70);
					Num(L"dg_", 1030, 126, std::to_string(memOpen), 32, 60, 70);
					Num(L"dg_", 1260, 126, std::format("{}/7", ttlN), 32, 60, 70);
					const int pct = (memOpen + ttlN) * 100 / 19;
					Num(L"dg_", 1500, 124, std::format("{}%", pct), 32, 60, 70);
					for (int i = 0; i < 5; ++i) Sp(std::format(L"hb_{}", pct >= (i + 1) * 20 ? 1 : 0), 1500.0f + i * 26.0f, 188, 26, 26);
					static int s_gal = 0;
					s_gal = std::clamp(s_gal, 0, 1);
					for (int sl = 0; sl < 6; ++sl) {
						const int   i = s_gal * 6 + sl;
						const float gx = 60.0f + (sl % 3) * 378.0f, gy = 300.0f + (sl / 3) * 386.0f;
						Sp(std::format(L"gc{}_{}", i, memOn[i] ? 1 : 0), gx - 20, gy - 30, 430, 396);
						if (memOn[i] && In(gx, gy, gx + 370, gy + 326) && click) g_memo = i, g_memoAt = RealSeconds();
					}
					{  // the album's own page turn
						const bool hl = In(70, 1232, 230, 1268), hr = In(980, 1232, 1170, 1268);
						if (s_gal > 0) { TC(150, 1250, 18, Cl(255, 215, 232, hl ? 1.0f : 0.7f), "◀ 前の写真"); if (hl && click) s_gal = 0, g_memo = -1; }
						if (s_gal < 1) { TC(1075, 1250, 18, Cl(255, 215, 232, hr ? 1.0f : 0.7f), "次の写真 ▶"); if (hr && click) s_gal = 1, g_memo = -1; }
					}
					for (int i = 0; i < 7; ++i) Sp(std::format(L"ga{}_{}", i, ttl[i] ? 1 : 0), 1240, 420.0f + i * 114.0f, 490, 110);
					if (g_memo >= 0 && g_memo < 12) Memo(Chron::Title(kMem[g_memo]), std::string("「") + Chron::Line(kMem[g_memo]) + "」", DateFor(kMem[g_memo]));
				} else if (g_tab == 4) {  // 相性
					Img((dir / std::format(L"aff_{}.jpg", th)).wstring(), 0, 0, 1800, 1300);
					TC(328, 92, 30, RIBC, m.name + "と");
					Sp(std::format(L"lv{}", lv), 700, 112, 190, 100);
					Sp(std::format(L"lvt{}", lv), 1220, 112, 520, 60);
					const float val[] = { std::min(1.0f, cnt ? (cnt->front + cnt->anal + cnt->oral) / 15.0f : 0.0f), std::min(1.0f, concN / 3.0f), std::min(1.0f, milkN / 5.0f),
						std::min(1.0f, scenes / 10.0f), m.tier ? m.tier / 100.0f : (cnt && cnt->inside ? std::min(1.0f, 0.3f + cnt->inside / 10.0f) : 0.0f) };
					const float cx = 468, cy = 740, R = 300;
					auto pt = [&](int i, float r) { const float a = i / 5.0f * 6.2831853f; return V2{ cx + std::sin(a) * r, cy - std::cos(a) * r }; };
					for (int i = 0; i < 5; ++i) {
						const V2 a = pt(i, R * std::max(0.04f, val[i])), b = pt((i + 1) % 5, R * std::max(0.04f, val[(i + 1) % 5]));
						KKMenu::AddTriangleFilled(dl, P(cx, cy), P(a.x, a.y), P(b.x, b.y), Cl(224, 68, 127, 0.62f));
						KKMenu::AddLine(dl, P(a.x, a.y), P(b.x, b.y), Cl(255, 242, 200, 1.0f), 2.5f * s);
					}
					for (int i = 0; i < 5; ++i) {
						const float y = 400.0f + i * 130.0f;
						const int   v = static_cast<int>(val[i] * 100.0f + 0.5f);
						const std::string vs = std::to_string(v);
						Num(L"dr_", 1700.0f - 30.0f * vs.size(), y - 14, vs, 30, 48, 62);
						if (val[i] > 0.0f) {
							KKMenu::AddRectGradient(dl, P(1000, y + 48), P(1000 + 700.0f * val[i], y + 70), Cl(255, 156, 196, 1.0f), Cl(224, 68, 127, 1.0f), Cl(155, 31, 82, 1.0f), Cl(224, 68, 127, 1.0f));
						}
					}
					int hearts = static_cast<int>((val[0] + val[1] + val[2] + val[3] + val[4]) + 0.5f);
					hearts = std::clamp(hearts, concN ? 2 : 1, 5);
					for (int h = 0; h < 5; ++h) Sp(std::format(L"hr_{}", h < hearts ? 1 : 0), 1180.0f + h * 66.0f, 1090, 60, 62);
				} else if (g_tab == 5) {  // 0.18.63: 血の系譜 - the two of them and the children they had (no record of their nights here)
					const int nk3 = std::min<int>(3, kidsN);
					Img((dir / std::format(L"family_{}_{}.jpg", th, nk3)).wstring(), 0, 0, 1800, 1300);
					TC(317, 110, 22, SUB, std::format("{}と{}の", me, m.name));
					TC(317, 162, 60, RIB, "血 の 系 譜");
					TC(317, 210, 15, SUB, std::format("— Bloodline  No.{:02} —", g_page));
					TC(1355, 348, 26, HOT, "♥ ふたりの子 ♥");
					Her(true, 960, 90, 1210, 380);
					Img(ManFace(m.id), 1498, 88, 1752, 356);
					TC(1085, 112, 16, Cl(255, 243, 250, 1.0f), "母");
					TC(1085, 386, 28, Cl(255, 255, 255, 1.0f), me);
					TC(1625, 112, 16, Cl(255, 243, 250, 1.0f), "父");
					TC(1625, 386, 28, Cl(255, 255, 255, 1.0f), m.name);
					int allKids = 0, fathers = 0;
					for (auto& o : g_men) allKids += static_cast<int>(o.kids.size()), fathers += o.kids.empty() ? 0 : 1;
					static const char* kNum[] = { "第一子", "第二子", "第三子", "第四子", "第五子", "第六子", "第七子", "第八子", "第九子", "第十子" };
					auto KidNo = [&](const auto& kid) { return std::string(kid.order >= 1 && kid.order <= 10 ? kNum[kid.order - 1] : "子"); };
					// the children, from the middle of the two of them
					{
						static const float c1[] = { 1355.0f }, c2[] = { 1215.0f, 1495.0f }, c3[] = { 1075.0f, 1355.0f, 1635.0f };
						const float* xs = nk3 == 1 ? c1 : nk3 == 2 ? c2 : c3;
						for (int k = 0; k < nk3; ++k) {
							const auto& kid = m.kids[m.kids.size() - nk3 + k];
							Img(KidFace(kid.actor), xs[k] - 85, 478, xs[k] + 85, 662);
							if (!kid.died.empty()) {  // 0.18.68: a faded photograph, a black mourning band across its corner
								KKMenu::AddRectFilled(dl, P(xs[k] - 85, 478), P(xs[k] + 85, 662), Cl(206, 196, 178, 0.55f));
								KKMenu::AddLine(dl, P(xs[k] + 25, 478), P(xs[k] + 85, 538), Cl(16, 12, 14, 0.95f), 16.0f * s);
								KKMenu::AddCircleFilled(dl, P(xs[k] + 55, 508), 9.0f * s, Cl(16, 12, 14, 0.95f), 12);
							}
							TC(xs[k], 502, 15, Cl(255, 243, 250, 1.0f), std::format("{} ・ {}", KidNo(kid), kid.girl ? "女の子" : "男の子"));
							TC(xs[k], 686, 22, Cl(255, 255, 255, 1.0f), kid.name);
							if (!kid.died.empty()) TC(xs[k], 730, 17, Cl(210, 205, 200, 1.0f), kid.died == "―" ? std::string("この世を去った") : kid.died + " 没");
							else TC(xs[k], 730, 17, Cl(255, 215, 232, 1.0f), kid.trait ? std::string("父譲りの") + Chron::TraitName(kid.trait) : std::string(kid.girl ? "母に似た面差し" : "父に似た眼差し"));
						}
						if (kidsN > 3) TC(1355, 770, 17, Cl(255, 215, 232, 1.0f), std::format("ほかに {}人の子", kidsN - 3));
						if (!kidsN) TC(1355, 560, 22, Cl(255, 215, 232, 0.9f), m.carrying ? "いま、ふたりの子が育っている" : "まだ、ふたりの子はいない");
					}
					// the big frame: her face and her line
					Her(true, 120, 340, 436, 700);
					TC(278, 760, 22, Cl(255, 236, 190, 1.0f), "あなたの血筋");
					TC(278, 830, 20, Cl(255, 255, 255, 1.0f), std::format("産んだ子　{}人", allKids));
					TC(278, 880, 20, Cl(255, 255, 255, 1.0f), std::format("この人との子　{}人", kidsN));
					TC(278, 930, 20, Cl(255, 255, 255, 1.0f), std::format("子の父　{}人", fathers));
					// her card (joined to the big frame) and his
					T(582, 270, 28, INK, me);
					T(582 + 28.0f * Chars(me.c_str()) + 14, 280, 17, SUB, myRace);
					static const char* kKan[] = { "一", "二", "三", "四", "五", "六", "七", "八", "九", "十" };
					if (allKids) T(582, 336, 19, INK, std::format("{}児の母", allKids <= 10 ? kKan[allKids - 1] : "多く"));
					if (kidsN) T(582, 392, 18, SUB, "この人の子を"), T(582, 426, 20, INK, std::format("{}人産んだ", kidsN));
					if (m.carrying) T(582, 482, 18, HOT, "いま、この人の子を身ごもっている");
					T(582, 620, 28, INK, m.name);
					T(582 + 28.0f * Chars(m.name.c_str()) + 14, 630, 17, SUB, m.race);
					if (const auto d0 = DateFor(Chron::kMeet); !d0.empty()) T(582, 690, 17, SUB, "はじめて契ったのは"), T(582, 722, 19, INK, d0);
					{
						const bool hb = In(600, 815, 850, 860);
						KKMenu::AddRectFilled(dl, P(600, 815), P(850, 860), hb ? Cl(226, 84, 146, 0.95f) : Cl(120, 30, 70, 0.95f));
						KKMenu::AddRect(dl, P(600, 815), P(850, 860), Cl(232, 189, 106, 1.0f), 2.0f * s);
						TC(725, 838, 18, Cl(255, 244, 250, 1.0f), "♥ 閨の日誌へ ♥");
						if (hb && click) g_sp = 1;
					}
					// the births
					TC(1350, 850, 24, INK, "誕生の記録");
					{
						int row = 0;
						for (int i = 0; i < kidsN && row < 6; ++i, ++row) {
							const auto& kid = m.kids[i];
							std::string when;
							for (auto* e : evs) if (e->type == Chron::kBirth && e->n == i + 1) { when = Chron::DateOf(e->day); break; }
							T(975, 912 + row * 46.0f, 19, INK, std::format("{} {}（{}）", KidNo(kid), kid.name, kid.girl ? "女の子" : "男の子"));
							if (!kid.died.empty()) T(1330, 912 + row * 46.0f, 16, SUB, (when.empty() ? std::string() : when + " 生 ・ ") + (kid.died == "―" ? std::string("没") : kid.died + " 没"));  // 0.18.68
							else if (!when.empty()) T(1330, 912 + row * 46.0f, 18, SUB, when + " 生まれ");
						}
						if (!kidsN) T(975, 912, 19, SUB, m.carrying ? "はじめての子を、身ごもっている。" : "まだ、記録はない。");
					}
				}
				for (int t = 0; t < 6; ++t) {  // the tabs, over the lace (0.18.63: six - 血の系譜 added)
					const float x0 = 630.0f + t * 195.0f;
					Sp(std::format(L"tab{}_{}", t, g_tab == t ? 1 : 0), x0, 0, 190, 56);
					if (In(x0, 0, x0 + 190, 56) && click && g_tab != t) g_tab = t, g_memo = -1;
				}
				if (g_tab == 0) {
				TC(1085, 112, 16, Cl(255, 243, 250, 1.0f), std::format("母 ・ {}", myRace));
				TC(1085, 386, 28, Cl(255, 255, 255, 1.0f), me);
				TC(1625, 112, 16, Cl(255, 243, 250, 1.0f), std::format("父 ・ {}", m.race.empty() ? "？" : m.race));
				TC(1625, 386, 28, Cl(255, 255, 255, 1.0f), m.name);
				// her card and his
				T(582, 270, 28, INK, me);
				T(582 + 28.0f * 3 + 14, 280, 17, SUB, myRace);
				{  // 0.18.54: her special titles, in gold (up to three)
					float gx = 582.0f;
					const auto sp = SpTitle::All();
					for (std::size_t i = 0; i < sp.size() && i < 3; ++i) gx += PillG(gx, 222, std::string("★ ") + sp[i].name, 214, 160, 48) + 10.0f;
				}
				for (std::size_t i = 0; i < herLines.size() && i < 3; ++i) T(582, 336 + i * 29.0f, 19, INK, herLines[i]);
				Tags(578, 346 + std::min<std::size_t>(3, herLines.size()) * 29.0f + 10, std::vector<std::string>(herTags.begin(), herTags.begin() + std::min<std::size_t>(4, herTags.size())), Cl(214, 70, 130, 1.0f));
				{
					static const std::pair<const char*, const char*> kRaceLine[] = { { "ノルド", "雪国の逞しい男。" }, { "オーク", "鉄の腕をもつ、オークの戦士。" }, { "レッドガード", "褐色の肌の、腕の立つ男。" },
						{ "インペリアル", "都会育ちの、抜け目ない男。" }, { "ブレトン", "魔力を帯びた、品のある男。" }, { "ダンマー", "灰の地から来た、影のある男。" }, { "アルトマー", "背の高い、誇り高きエルフ。" },
						{ "ボズマー", "森の匂いのする、身軽な男。" }, { "カジート", "しなやかな、砂漠の男。" }, { "アルゴニアン", "鱗に覆われた、沼地の男。" } };
					std::vector<std::string> lines, tags;
					std::string rl = "名もなき旅の男。";
					for (auto& [r, l] : kRaceLine) if (m.race == r) rl = l;
					lines.push_back(rl);
					if (m.first) lines.push_back(me + "の、はじめての人。");
					if (m.milk) lines.push_back(me + "の乳の味を覚えてしまった男。");
					else if (m.tier >= 100) lines.push_back("種の濃さを誇る、荒々しい男。");
					else if (!m.kids.empty()) lines.push_back(me + "に子を産ませた男。");
					const int conc = static_cast<int>(m.kids.size()) + (m.carrying ? 1 : 0);
					if (conc) tags.push_back(std::format("受精 {}回", conc));
					if (m.poured) tags.push_back(std::format("注いだ種 {}本", m.poured));
					if (m.bottles) tags.push_back(std::format("種の瓶 {}本", m.bottles));
					if (m.milk) tags.push_back("乳を飲んだ");
					if (m.tier >= 100) tags.push_back("種が濃い");
					{  // 0.18.54: who he is
						const auto ps = Persona::Of(m.id);
						tags.insert(tags.begin(), std::string(Persona::AgeWord(ps.age)) + "男");
						if (ps.size != 1) tags.insert(tags.begin() + 1, Persona::SizeTag(ps.size));
						if (const int raw = Chron::Count(m.id, Chron::kRaw); raw > 0) tags.insert(tags.begin(), std::format("生 {}回", raw));
						if (auto at = Arena::Tag(m.id); !at.empty()) tags.insert(tags.begin(), at);
					}
					if (auto k = Stud::Find(m.id, false)) {  // 0.18.51: what she has found out about him
						if (k->tier != 0xFF) tags.push_back(Stud::TierName(k->tier));
						for (int w = 0; w < 6; ++w)
							if (k->mask & (1u << w)) tags.push_back(std::string("弱点：") + Stud::kActName[w]);
						if (k->pad & 1) tags.push_back("最後は生で");
						if (k->pad & 2) tags.push_back("ゴムが破れた夜");
					}
					const int love = std::clamp(1 + conc + (m.poured > 2 ? 1 : 0) + (m.milk ? 1 : 0) + (m.first ? 1 : 0), 1, 4);
					std::string hearts = "相性 ";
					for (int h = 0; h < 4; ++h) hearts += h < love ? "♥" : "♡";
					tags.push_back(hearts);
					T(582, 620, 28, INK, m.name);
					T(582 + 28.0f * Chars(m.name.c_str()) + 14, 630, 17, SUB, m.race);
					for (std::size_t i = 0; i < lines.size() && i < 3; ++i) T(582, 686 + i * 29.0f, 19, INK, lines[i]);
					Tags(578, 696 + std::min<std::size_t>(3, lines.size()) * 29.0f + 10, std::vector<std::string>(tags.begin(), tags.begin() + std::min<std::size_t>(4, tags.size())), Cl(160, 80, 200, 1.0f));

					// 0.18.53: the marks of what they did together (eroge-style hearts: done ones stamped 済, the rest locked ？？？),
					// and the plate between the two portraits says how far they went
					{
						const auto k = Stud::Find(m.id, false);
						const std::uint16_t bits = k ? k->pad : 0;
						static const int  kBit[] = { 12, 13, 9, 10, 8, 11, 14, 15 };
						static const wchar_t* kFile[] = { L"mark_front.png", L"mark_anal.png", L"mark_mouth.png", L"mark_breast.png", L"mark_hand.png", L"mark_thigh.png", L"mark_inside.png", L"mark_condom.png" };
						const auto& md = dir;
						std::uint8_t nowHow = 0;
						{
							int k2 = 0;
							for (auto& e : Chron::g_ev) if (e.man == m.id && e.type == Chron::kConceive) ++k2, nowHow = e.pad;
							(void)k2;
						}
						const wchar_t* howPlate[] = { L"", L"label_how1.png", L"label_how2.png", L"label_how3.png", L"label_how4.png", L"label_how5.png" };
						const wchar_t* plate = nowHow >= 1 && nowHow <= 5 ? howPlate[nowHow] : (bits >> 12) & 1u ? L"label_front.png" : (bits >> 13) & 1u ? L"label_anal.png" : (bits >> 9) & 1u ? L"label_mouth.png" : (bits & 0x0F00u) ? L"label_skin.png" : (!m.kids.empty() || m.carrying) ? L"label_front.png" : L"label_none.png";
						Img((md / plate).wstring(), 1214, 314, 1496, 386);
						int open = 0;
						for (int i = 0; i < 8; ++i) open += (bits >> kBit[i]) & 1u;
						T(560, 918, 22, HOT, "交わりの印");
						T(700, 924, 16, SUB, std::format("{} / 8", open));
						if (!m.kids.empty() || m.carrying) Img((md / L"mark_conceived.png").wstring(), 760, 896, 820, 956);
						for (int i = 0; i < 8; ++i) {
							const bool  on = (bits >> kBit[i]) & 1u;
							const float x = 552.0f + (i % 4) * 88.0f, y = 958.0f + (i / 4) * 140.0f;
							Img((md / (on ? kFile[i] : L"mark_locked.png")).wstring(), x, y, x + 86.0f, y + 95.0f);
						}
					}
					// her murmur, top to bottom, right to left
					std::vector<std::string> mur;
					if (m.carrying && m.theme == 1) mur = { "こんな……逞しい人の", "子を……孕むなんて", "わたし……もう", "戻れない……" };
					else if (m.carrying && !m.kids.empty()) mur = { "また……あなたの子を", "宿したのね……", "今度は、どちらに", "似るのかしら……" };
					else if (m.carrying) mur = { "あなたの子を……", "宿してしまった……" };
					else if (!m.kids.empty()) mur = { "あなたの血は……", "わたしの中に", "残っている……" };
					else mur = { "いつか……", "あなたの子を……" };
					for (std::size_t c = 0; c < mur.size(); ++c) {
						std::string line = mur[c];
						for (std::size_t p; (p = line.find("……")) != std::string::npos;) line.replace(p, std::string("……").size(), "・・・");
						auto g = Glyphs(line);
						for (std::size_t i = 0; i < g.size(); ++i) {
							const float x = 1735.0f - c * 60.0f, y = 432.0f + i * 34.0f;
							for (int ring = 2; ring >= 1; --ring)
								for (int a = 0; a < 12; ++a) {
									const float an = a * 0.5236f, rr = ring * 1.8f;
									KKMenu::AddText(dl, 34 * s, P(x - 17 + std::cos(an) * rr, y - 19 + std::sin(an) * rr), ring == 2 ? Cl(20, 4, 12, 0.55f) : Cl(36, 8, 22, 1.0f), g[i].c_str());
								}
							KKMenu::AddText(dl, 34 * s, P(x - 17, y - 19), Cl(255, 255, 255, 1.0f), g[i].c_str());
						}
					}
					// the record
					T(978, 820, 34, HOT, std::format("交配記録 No.{}", g_page));
					T(1270, 834, 18, SUB, DateText());
					std::vector<std::string> rec;
					if (conc) {
						rec.push_back(std::format("{}との交わりにて、胎の奥で受精を確認。", m.name));
						static const char* kTimes[] = { "一", "二", "三", "四", "五", "六", "七", "八", "九", "十" };
						rec.push_back(std::format("これが{}度目の受精となる。", conc <= 10 ? kTimes[conc - 1] : "幾"));
						if (!m.kids.empty()) rec.push_back(std::format("この人の子は、すでに{}人。", m.kids.size()));
						if (m.carrying) {
							rec.push_back("次の子にどちらの血が濃く出るかは、生まれるまで分からない。");
							rec.push_back("胎の奥では、今も新しい命が静かに育っている。");
						}
					} else {
						rec.push_back(std::format("{}の種は、まだ実を結んでいない。", m.name));
						if (m.poured) rec.push_back(std::format("瓶の種を、{}度その胎に注いだ。", m.poured));
						if (m.milk) rec.push_back(std::format("{}の乳を、{}本受け取った。", me, m.milk));
						rec.push_back("次に結ばれる夜を、胎は覚えている。");
					}
					{  // 0.18.54: bare - how many times, said his way; and his own diary
						const auto ps = Persona::Of(m.id);
						const int  raw = Chron::Count(m.id, Chron::kRaw);
						std::vector<std::string> top;
						if (raw > 0) {
							float last = 0.0f;
							for (auto& e : Chron::g_ev) if (e.man == m.id && e.type == Chron::kRaw) last = std::max(last, e.day);
							top.push_back(Persona::RawSummary(ps, raw));
							top.push_back(std::format("生のまま受け入れたこと{}回（最後は{}）。", raw, Chron::DateOf(last)));
						}
						for (auto& d : Persona::Diary(ps, raw, !m.kids.empty() || m.carrying, me)) top.push_back(d);
						if (auto cert = Kept::Cert(m.id, me); !cert.empty()) top = cert;  // 0.18.54: the 身請け証文 takes the place
						rec.insert(rec.begin(), top.begin(), top.end());
					}
					for (std::size_t i = 0; i < rec.size() && i < 5; ++i) T(978, 904 + i * 46.0f, 22, INK, rec[i]);
					{  // 0.18.53: photograph him again, or the children who are near
						auto pc2 = RE::PlayerCharacter::GetSingleton();
						auto nearOf = [&](RE::FormID id) {
							auto a = RE::TESForm::LookupByID<RE::Actor>(id);
							return a && pc2 && a->Is3DLoaded() && !a->IsDead() && a->GetPosition().GetDistance(pc2->GetPosition()) < 2500.0f;
						};
						std::vector<RE::FormID> kidsNear;
						for (auto& kd : m.kids) if (kd.actor && nearOf(kd.actor)) kidsNear.push_back(kd.actor);
						float bx = 560.0f;
						if (nearOf(m.id)) {
							const bool h2 = In(bx, 1226, bx + 200, 1262);
							KKMenu::AddRectFilled(dl, P(bx, 1226), P(bx + 200, 1262), h2 ? Cl(226, 84, 146, 0.95f) : Cl(90, 24, 56, 0.85f));
							TC(bx + 100, 1244, 16, Cl(255, 240, 245, 1.0f), "彼の顔を撮る");
							if (h2 && click) { const RE::FormID hid = m.id; SKSE::GetTaskInterface()->AddTask([hid] { ShootFace(hid, ManFace(hid), true); }); }
							bx += 210.0f;
						}
						if (!kidsNear.empty()) {
							const bool h2 = In(bx, 1226, bx + 200, 1262);
							KKMenu::AddRectFilled(dl, P(bx, 1226), P(bx + 200, 1262), h2 ? Cl(226, 84, 146, 0.95f) : Cl(90, 24, 56, 0.85f));
							TC(bx + 100, 1244, 16, Cl(255, 240, 245, 1.0f), "子の顔を撮る");
							if (h2 && click) {
								SKSE::GetTaskInterface()->AddTask([kidsNear] {
									for (std::size_t i = 0; i < kidsNear.size(); ++i) {
										const RE::FormID kid = kidsNear[i];
										const bool last = i + 1 == kidsNear.size();
										Later(0.1f + 3.6f * static_cast<float>(i), [kid, last] { ShootFace(kid, KidFace(kid), last); });
									}
								});
							}
						}
					}
					if (conc) {  // the seal
						KKMenu::AddCircle(dl, P(1660, 1134), 64 * s, Cl(200, 30, 70, 0.85f), 6 * s, 48);
						KKMenu::AddCircle(dl, P(1660, 1134), 52 * s, Cl(200, 30, 70, 0.85f), 2 * s, 48);
						TC(1660, 1124, 38, Cl(200, 30, 70, 0.9f), "受精");
						TC(1660, 1166, 18, Cl(200, 30, 70, 0.9f), "確 認");
					}
				}
				}  // 0.18.53: end of the 系譜 tab
			}
			{  // 0.18.53: opening his page shows the chapter card, like an eroge route
				static int s_last = -1;
				if (g_page != s_last) {
					s_last = g_page;
					g_memo = -1;
					if (g_page > 0) g_chapAt = RealSeconds();
				}
				const float t = RealSeconds() - g_chapAt;
				if (!g_sp && g_page > 0 && g_page <= static_cast<int>(g_men.size()) && t >= 0.0f && t < 2.6f) {
					const float a = t < 1.8f ? 1.0f : std::max(0.0f, 1.0f - (t - 1.8f) / 0.8f);
					const float rise = std::min(1.0f, t / 0.6f);
					const auto& cm = g_men[g_page - 1];
					static const char* kNum[] = { "一", "二", "三", "四", "五", "六", "七", "八", "九", "十" };
					static const std::pair<const char*, const char*> kSub[] = { { "ノルド", "雪原の熱" }, { "オーク", "鉄と牙" }, { "レッドガード", "砂漠の熱" },
						{ "インペリアル", "都の夜" }, { "ブレトン", "魔力の囁き" }, { "ダンマー", "灰の情熱" }, { "アルトマー", "気高き種" }, { "ボズマー", "森の吐息" },
						{ "カジート", "砂の爪" }, { "アルゴニアン", "沼の抱擁" } };
					std::string sub = "名もなき夜";
					for (auto& [r, l] : kSub) if (cm.race == r) sub = l;
					const std::string no = g_page <= 10 ? std::string(kNum[g_page - 1]) : std::to_string(g_page);
					KKMenu::AddRectFilled(dl, P(0, 0), P(1800, 1300), Cl(24, 2, 14, 0.94f * a));
					KKMenu::AddCircleFilled(dl, P(900, 640), 520 * s, Cl(155, 31, 82, 0.25f * a), 64);
					TC(900, 470 + 20 * (1 - rise), 30, Cl(232, 189, 106, a * rise), "第" + no + "章");
					KKMenu::AddLine(dl, P(900 - 300 * rise, 530), P(900 + 300 * rise, 530), Cl(255, 242, 200, a), 2.0f * s);
					TC(900, 640 + 30 * (1 - rise), 96, Cl(255, 226, 160, a * rise), cm.name);
					KKMenu::AddLine(dl, P(900 - 300 * rise, 750), P(900 + 300 * rise, 750), Cl(255, 242, 200, a), 2.0f * s);
					TC(900, 810 + 30 * (1 - rise), 34, Cl(255, 255, 255, a * rise), "― " + sub + " ―");
				}
			}
			// paging and closing
			if (g_sp) {  // 0.18.57: the extra pages go back to the cover
				const bool hb = In(1140, 1226, 1260, 1262);
				TC(1200, 1244, 18, Cl(243, 214, 228, hb ? 1.0f : 0.75f), "表紙へ");
				if ((hb && click) || KKMenu::KeyPressed(513)) g_sp = 0;
				TC(1700, 1244, 18, Cl(243, 214, 228, In(1650, 1226, 1760, 1262) ? 1.0f : 0.75f), "閉じる");
				if ((In(1650, 1226, 1760, 1262) && click) || KKMenu::KeyPressed(526)) {
					if (g_win) g_win->store(false);
				}
			} else {
				const bool l = g_page > 0, r = g_page < pages - 1;
				if (l && (KKMenu::KeyPressed(513) || (In(1380, 1226, 1440, 1262) && click))) --g_page;
				if (r && (KKMenu::KeyPressed(514) || (In(1560, 1226, 1620, 1262) && click))) ++g_page;
				TC(1410, 1244, 20, Cl(243, 214, 228, l ? 1.0f : 0.3f), "◀");
				TC(1500, 1244, 18, Cl(243, 214, 228, 1.0f), std::format("{} / {}", g_page + 1, pages));
				TC(1590, 1244, 20, Cl(243, 214, 228, r ? 1.0f : 0.3f), "▶");
				if (g_page > 0) {
					TC(1200, 1244, 18, Cl(243, 214, 228, In(1140, 1226, 1260, 1262) ? 1.0f : 0.75f), "表紙へ");
					if (In(1140, 1226, 1260, 1262) && click) g_page = 0;
				}
				TC(1700, 1244, 18, Cl(243, 214, 228, In(1650, 1226, 1760, 1262) ? 1.0f : 0.75f), "閉じる");
				if ((In(1650, 1226, 1760, 1262) && click) || KKMenu::KeyPressed(526)) {
					if (g_win) g_win->store(false);
				}
			}
			KKMenu::End();
		}
		void Toggle()
		{
			if (!g_win) return;
			const bool open = !g_win->load();
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (open && !std::filesystem::exists(AutoPath(false)) && pc && !pc->IsInCombat()) {  // the first time: take her picture, then open (0.18.48: not in a fight)
				Shoot(true);
				return;
			}
			if (open) {
				g_page = 0;
				g_sp = 0;
				Refresh();
			}
			g_win->store(open);
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
		void __stdcall Menu()
		{
			if (KKMenu::Button("血統の書を開く")) SKSE::GetTaskInterface()->AddTask([] { Toggle(); });
			KKMenu::SameLine();
			if (KKMenu::Button("今の姿を撮り直す")) SKSE::GetTaskInterface()->AddTask([] { Shoot(true); });
			KKMenu::TextWrapped("契りを結んだ男たちと、生まれた子どもたちの記録。表紙の名前を押すと、その人のページへ。← → でめくれる。");
			KKMenu::TextWrapped("立ち絵と顔は、今のあなたの姿をそのまま撮って使う（初めて開いたときに自動で撮る。髪型や服を変えたら「今の姿を撮り直す」）。");
		}
	}
	void BookToggle() { Book::Toggle(); }
	// 0.18.53: 血統の依頼 - clans, houses and brokers ask for her womb. A request arrives every few days; she takes it or turns
	// it down in the painted request book (same art as the prototype). Child requests: conceive by the right kind of man
	// before the deadline, give birth, then hand the child over (full reward) or only let him acknowledge it (half). Bottle
	// requests: bring seed or milk bottles. Fame raises the house rank. Co-save 'KREQ'.
	namespace Kin
	{
		struct Tpl
		{
			const char* title; const char* who; const char* type; std::uint32_t rgb; int diff;
			const char* letter[5]; const char* sign;
			int kind;  // 0 child, 1 seed bottles, 2 milk bottles
			const char* races; const char* raceText; int sex; int days;
			int special;  // 1 one night, 2 festival nights, 3 by a bottle, 4 pure blood, 5 three bloods, 6 two of his, 7 a smith
			int count, minTier, gold, fame; const char* gift; const char* twist;
			const char* names;  // the father must be one of these (part of his name)
			int trait;          // 0.18.53: the child must take this from his father (Chron trait id)
		};
		const Tpl kTpl[] = {
			{ "氏族の剛き子", "ラルガシュバー砦 族長ヤマーズ", "跡継ぎ・特性", 0x3f8f55, 3, { "「女よ。お前の胎のことは、砦にも聞こえている。", "　我が氏族は戦で多くの若者を失った。", "　剛き血を継ぐ子を、ひとり産んでくれ。", "　父は砦の男であれば誰でもよい。", "　産まれた子は氏族の子として育てよう」" }, "― 族長 ヤマーズ",
				0, "オーク", "オーク", 0, 60, 0, 0, 0, 2000, 250, "氏族の友（砦で歓迎）", "「剛力」が出なければ、もう一人産んでもよい", "", 1 },
			{ "バトルボーン家の跡継ぎ", "ホワイトラン バトルボーン家", "跡継ぎ・競争", 0x4f7fc4, 3, { "「帝国に忠実な、ノルドの男子が要る。", "　グレイ・メーン家より先に、だ。", "　あの家に負けるわけにはいかん。", "　礼は弾む。……他言は無用だ」", "" }, "― バトルボーン家 当主",
				0, "ノルド", "ノルド", 1, 90, 0, 0, 0, 3000, 200, "屋敷の客間", "女の子だったときは、依頼は果たせない", "", 0 },
			{ "双つ星の子", "ウィンドヘルム シャッター・シールド家", "双子", 0x6a8fb0, 4, { "「娘を亡くし、家を継ぐ者がいない。", "　願わくは、ふたり。", "　港と商いを、二人で分けて継がせたい」", "", "" }, "― シャッター・シールド家",
				0, "", "どの種族でも", 0, 120, 6, 0, 0, 4000, 300, "船の持ち分", "同じ男の子を、ふたり産むこと", "", 0 },
			{ "和解の子", "ホワイトラン 両家の長", "和解", 0x8a6abf, 5, { "「長い争いに、終わりを。", "　両家の誰もが認める子が生まれれば、", "　剣を収めることができる」", "", "" }, "― 両家の長",
				0, "", "バトルボーン家かグレイ・メーン家の男", 1, 150, 0, 0, 0, 5000, 300, "称号「和平の母」", "父の名で判定する", "バトルボーン,グレイ・メーン", 0 },
			{ "予言の子", "マルカルス ディベラの巫女", "特別な夜", 0xe06a9a, 4, { "「次の“ディベラの祭り”の三夜に宿った子は、", "　女神の祝福を受けると予言されています。", "　その夜に、愛を交わしてください。", "　父となる方は、あなたが選んでよいのです」", "" }, "― ディベラの巫女",
				0, "", "どの種族でも", 0, 15, 2, 0, 0, 3000, 300, "女神の加護", "その三夜を逃すと、次の祭りまで待つ", "", 0 },
			{ "獣の血", "同胞団 サークルの戦士", "特別な父", 0x7a5a3c, 4, { "「我らの血には獣が棲む。", "　その血を継ぐ子が、いつか同胞団を継ぐ。", "　サークルの男の夜に、来てくれ」", "", "" }, "― サークルの戦士",
				0, "", "サークルの男", 0, 90, 0, 0, 0, 3000, 250, "同胞団の名声", "父の名で判定する（ファルカス・ヴィルカス・スコール・コドラク）", "ファルカス,ヴィルカス,スコール,コドラク", 0 },
			{ "一夜の契り", "吟遊詩人大学 名家の歌い手", "一度きり", 0xc09a3c, 5, { "「旅立つ前に、一夜だけ。", "　その一夜に子が宿るなら、", "　それを運命と呼ぼう」", "", "" }, "― 名家の歌い手",
				0, "", "どの種族でも", 0, 20, 1, 0, 0, 2000, 250, "彼の歌", "その男とは一夜だけ。二度交わると運命ではなくなる", "", 0 },
			{ "初乳を", "ソリチュード 青の宮殿 乳母頭", "乳母", 0xd4a04f, 2, { "「宮殿の赤子が、乳を飲まなくて困っています。", "　あなたの乳は、とても甘いと聞きました。", "　瓶に五本……初乳なら、一本で十分です」", "", "" }, "― 青の宮殿 乳母頭",
				2, "", "", 0, 30, 8, 5, 0, 1500, 150, "宮殿の客人", "初乳なら 1本で達成", "", 0 },
			{ "万血の誓い", "ディベラの大巫女", "長期・収集", 0xd06a8a, 5, { "「女神に誓いを。", "　一年のうちに、三つの違う血の子を。", "　あなたの胎は、多くの民をつなぐでしょう」", "", "" }, "― ディベラの大巫女",
				0, "", "違う三つの種族", 0, 365, 5, 3, 0, 8000, 600, "称号「万血の母」", "受けてから産んだ子だけが数えられる", "", 0 },
			{ "闇の才を継ぐ子", "闇の一党 聖域の主", "特性・秘密", 0x3a2a3a, 5, { "「聖域に、新しい血が要る。", "　一党の男の子を宿し、", "　闇に溶ける身のこなしを継がせなさい」", "", "" }, "― 聖域の主",
				0, "", "闇の一党の男", 0, 120, 0, 0, 0, 5000, 200, "黒檀の短剣", "父の名で判定する（ナジール・アーンビョルン・フェスタス・シセロ・ヴィーザラ）", "ナジール,アーンビョルン,フェスタス,シセロ,ヴィーザラ", 2 },
			{ "純血の誇り", "旅のアルトマー貴族", "種族の純血", 0xd4c06a, 4, { "「我が血に、混じりものは許されぬ。", "　アルトマーの男だけを、その胎に。", "　ほかの男の種が残っていてはならぬ」", "", "" }, "― アルトマーの貴族",
				0, "アルトマー", "アルトマー", 0, 60, 4, 0, 0, 4000, 250, "サマーセットの宝石", "宿す前の三日、ほかの男を中に受け入れないこと", "", 0 },
			{ "鍛冶の血", "ホワイトラン 老鍛冶師", "特性・弟子", 0x8a6a4a, 3, { "「わしには跡継ぎがおらん。", "　腕のいい鍛冶師の子を、ひとり。", "　槌を握る才を、継がせてやりたい」", "", "" }, "― 老鍛冶師",
				0, "", "腕のいい鍛冶師", 0, 90, 7, 0, 0, 2500, 200, "鍛冶の道具一式", "父の鍛冶の腕（40以上）で判定する", "", 4 },
			{ "病床の願い", "モーサル 病の夫を持つ妻", "時間との勝負", 0x6a7a8a, 4, { "「夫はもう長くありません。", "　あの人の種を、瓶に残しました。", "　どうか……あの人の子を」", "", "" }, "― 病の夫を持つ妻",
				0, "", "種の瓶で", 0, 15, 3, 0, 0, 2000, 300, "夫婦の形見の指輪", "種の瓶を胎に注いで、身ごもること", "", 0 },
			{ "人の血を守る子", "ドーンガード 砦の長", "特別な体質", 0x5a6a8a, 4, { "「吸血鬼の病に負けぬ血を。", "　砦の戦士の子に、病に強い体を継がせたい。", "　人の血を、未来へつなぐために」", "", "" }, "― 砦の長",
				0, "", "ドーンガードの戦士", 0, 120, 0, 0, 0, 3500, 250, "クロスボウ", "父の名で判定する（イスラン・ガンマー・アグマエル・ドゥラク）", "イスラン,ガンマー,アグマエル,ドゥラク", 5 },
			{ "魔の血を継ぐ子", "ウィンターホールド大学", "特性・魔力", 0x9a4fc4, 3, { "「魔力の素質は、血に宿るという説がある。", "　エルフかブレトンの父をもつ子を、", "　ひとり、研究させてほしい」", "", "" }, "― 大学 召喚術の教授",
				0, "アルトマー,ダンマー,ボズマー,ブレトン", "エルフかブレトン", 0, 80, 0, 0, 0, 2500, 250, "魔術の書", "子が「魔力」を受け継ぐこと", "", 3 },
			{ "砂漠の戦士の血", "アリクルの商隊", "遠い血", 0xc0612c, 2, { "「我らの隊は、子を残せぬまま砂に消えた男が多い。", "　レッドガードの血を、この地に残したい。", "　生まれた子は、隊で大切に育てる」", "", "" }, "― 商隊の長",
				0, "レッドガード", "レッドガード", 0, 90, 0, 0, 0, 2000, 200, "砂漠の香油", "", "", 0 },
			{ "しなやかな毛並み", "リフテン 毛皮商", "遠い血", 0xb08a3c, 3, { "「カジートの子は、すばしこくて愛らしい。", "　商隊の跡継ぎに、ひとり欲しいんだ。", "　……もちろん、母親には礼をするよ」", "", "" }, "― 毛皮商",
				0, "カジート", "カジート", 0, 90, 0, 0, 0, 2200, 200, "上等な毛皮", "", "", 0 },
			{ "沼の子", "ウィンドヘルム 灰色地区の長老", "遠い血", 0x3c8a8a, 3, { "「我らの民は、この街で数を減らしている。", "　アルゴニアンの子を、ひとり授けてほしい。", "　沼の神々も、きっとお喜びになる」", "", "" }, "― 灰色地区の長老",
				0, "アルゴニアン", "アルゴニアン", 0, 90, 0, 0, 0, 2000, 200, "ヒストの樹液", "", "", 0 },
			{ "種の収集家", "仲買人 ヴェイル", "種の瓶", 0x7a5a8a, 3, { "「血を比べる研究をしている。", "　違う種族の男の種を、三本。", "　濃いものほどありがたい」", "", "" }, "― 仲買人 ヴェイル",
				1, "", "違う種族の", 0, 0, 0, 3, 50, 3000, 200, "仲買人の得意先", "", "", 0 },
			{ "濃い種を求む", "マルカルス 銀血家", "種の瓶", 0x8a8aa8, 4, { "「我が家の娘のために、最も濃い種を。", "　いちばん濃い瓶を、一本だけでいい。", "　金に糸目はつけん」", "", "" }, "― 銀血家の家令",
				1, "", "どの種族でも", 0, 0, 0, 1, 100, 2500, 150, "銀血家の後ろ盾", "", "", 0 },
			{ "乳母の頼み", "ソリチュード 貴族の屋敷", "乳", 0xe0a87a, 2, { "「奥さまの乳が出なくて……。", "　甘い乳を、瓶に八本。", "　お屋敷の皆で、感謝いたします」", "", "" }, "― 屋敷の家政婦",
				2, "", "", 0, 45, 0, 8, 0, 2200, 150, "屋敷の客人", "", "", 0 },
		};
		constexpr int kTplN = static_cast<int>(std::size(kTpl));
		enum St : std::uint8_t { kNone = 0, kOffer, kActive, kConceived, kReady, kDone, kFailed, kDeclined };
		struct Req
		{
			std::uint8_t  tpl = 0xFF, state = kNone, how = 0, pad = 0;  // how: 1 handed over, 2 acknowledged only
			float         offered = 0.0f, accepted = 0.0f, deadline = 0.0f, win = 0.0f;
			RE::FormID    father = 0, kid = 0;
			std::uint16_t kidsBefore = 0, pad2 = 0;
		};
		struct Save { std::int32_t fame = 0; float nextOffer = 0.0f; std::array<Req, 16> req{}; };
		Save               g;
		std::atomic<bool>* g_win = nullptr;
		int                g_sel = -1, g_page = 0;
		static const char* kRank[] = { "名もなき家", "知られた家", "名家", "旧家", "名門", "血統の宗家" };
		static const int   kRankAt[] = { 0, 300, 1000, 2500, 5000, 10000 };
		int Rank() { int r = 0; for (int i = 0; i < 6; ++i) if (g.fame >= kRankAt[i]) r = i; return r; }
		bool NameOk(const Tpl& t, RE::FormID a_man)
		{
			if (!t.names || !*t.names) return true;
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_man);
			const std::string n = a && a->GetName() ? a->GetName() : "";
			if (n.empty()) return false;
			const std::string all = t.names;
			std::size_t p = 0;
			while (p < all.size()) {
				const auto q = std::min(all.find(',', p), all.size());
				if (n.find(all.substr(p, q - p)) != std::string::npos) return true;
				p = q + 1;
			}
			return false;
		}
		bool RaceOk(const Tpl& t, RE::FormID a_man)
		{
			if (!*t.races) return true;
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_man);
			const std::string r = a && a->GetRace() ? RaceName(a->GetRace()) : std::string();
			if (r.empty()) return false;
			const std::string all = t.races;
			std::size_t p = 0;
			while (p <= all.size()) {
				const auto q = all.find(',', p);
				if (all.substr(p, q == std::string::npos ? std::string::npos : q - p) == r) return true;
				if (q == std::string::npos) break;
				p = q + 1;
			}
			return false;
		}
		int KidsOf(RE::FormID a_father)
		{
			int n = 0;
			for (auto& sl : g_slots) n += sl.state != State::kFree && sl.father == a_father && sl.actor != g_previewRef;
			return n;
		}
		RE::FormID NewestKid(RE::FormID a_father)
		{
			RE::FormID k = 0;
			float      at = -1.0f;
			for (auto& sl : g_slots)
				if (sl.state != State::kFree && sl.father == a_father && sl.actor != g_previewRef && sl.bornAt >= at) at = sl.bornAt, k = sl.actor;
			return k;
		}
		int CountItem(RE::FormID a_id)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto o = RE::TESForm::LookupByID<RE::TESBoundObject>(a_id);
			return pc && o ? CountOf(pc, o) : 0;
		}
		int MilkHave() { int n = 0; for (auto id : Shelf::kMilk) n += CountItem(Own(id)); return n; }
		// seed bottles that count for a request: {item, owner race} with at least the grade, one per race when races must differ
		std::vector<std::pair<RE::FormID, std::string>> SeedHave(const Tpl& t)
		{
			std::vector<std::pair<RE::FormID, std::string>> out;
			for (auto& d : g_dna) {
				if (!d.tier || d.tier < t.minTier || CountItem(d.item) <= 0) continue;
				const std::string race = RaceName(RE::TESForm::LookupByID<RE::TESRace>(d.race));
				if (t.count > 1 && std::any_of(out.begin(), out.end(), [&](auto& x) { return x.second == race; })) continue;
				out.push_back({ d.item, race });
			}
			return out;
		}
		bool CanBring(const Tpl& t)
		{
			if (t.kind == 2) return MilkHave() >= t.count || (t.special == 8 && CountItem(Own(PoolData::kMilkFirst)) > 0);
			if (t.kind == 1) return static_cast<int>(SeedHave(t).size()) >= t.count;
			return false;
		}
		Req* Free()
		{
			for (auto& r : g.req) if (r.state == kNone || r.state == kDeclined) return &r;
			Req* old = nullptr;
			for (auto& r : g.req) if ((r.state == kDone || r.state == kFailed) && (!old || r.accepted < old->accepted)) old = &r;
			return old;
		}
		void Offer()
		{
			static std::mt19937 rng{ std::random_device{}() };
			std::vector<int> can;
			for (int i = 0; i < kTplN; ++i) {
				bool busy = false;
				for (auto& r : g.req) busy |= r.tpl == i && (r.state >= kOffer && r.state <= kReady || (r.state == kDone && kTpl[i].kind == 0));
				if (!busy) can.push_back(i);
			}
			if (can.empty()) return;
			auto* r = Free();
			if (!r) return;
			*r = Req{};
			r->tpl = static_cast<std::uint8_t>(can[rng() % can.size()]);
			r->state = kOffer;
			r->offered = GameDays();
			Notify(std::string("血統の依頼が届いた：『") + kTpl[r->tpl].title + "』（" + kTpl[r->tpl].who + "）");
			Womb::Push("♥ 血統の依頼 ♥", std::string("『") + kTpl[r->tpl].title + "』 ― 血統の書から依頼の帳面を開ける", Womb::Col(255, 190, 120, 1.0f));
		}
		void Reward(Req& r, bool a_half)
		{
			const auto& t = kTpl[r.tpl];
			const int   gold = a_half ? t.gold / 2 : t.gold, fame = a_half ? t.fame / 2 : t.fame;
			if (auto gd = RE::TESForm::LookupByID<RE::TESBoundObject>(0x00000F)) RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(gd, nullptr, gold, nullptr);
			const int before = Rank();
			g.fame += fame;
			r.state = kDone;
			Notify(std::format("依頼『{}』を果たした。{}ゴールド、名声 +{}", t.title, gold, fame));
			if (Rank() > before) Womb::Push("♥ 家の格が上がった ♥", std::string(kRank[before]) + " → " + kRank[Rank()], Womb::Col(255, 215, 120, 1.0f));
		}
		void Act(int a_idx, int a_btn)  // the buttons of the detail page
		{
			if (a_idx < 0 || a_idx >= 16) return;
			auto& r = g.req[a_idx];
			if (r.tpl >= kTplN) return;
			const auto& t = kTpl[r.tpl];
			if (r.state == kOffer) {
				if (a_btn == 0) {
					r.state = kActive;
					r.accepted = GameDays();
					r.deadline = t.days ? r.accepted + static_cast<float>(t.days) : 0.0f;
					if (t.special == 2) r.win = r.accepted + 12.0f;  // the three festival nights
					Notify(std::string("依頼『") + t.title + "』を受けた");
				} else {
					r.state = kDeclined;
					Notify(std::string("依頼『") + t.title + "』を断った");
				}
				return;
			}
			if (r.state == kReady && t.kind == 0 && !r.kid) { r.how = 2; Reward(r, false); return; }
			if (r.state == kReady && t.kind == 0) {
				if (a_btn == 0) {
					if (auto kid = RE::TESForm::LookupByID<RE::Actor>(r.kid)) CallMethod(static_cast<RE::TESObjectREFR*>(kid), "ObjectReference", "Disable", nullptr, false);
					r.how = 1;
					Notify(std::string("子を『") + t.who + "』に託した。……大切に育てられるだろう");
					Reward(r, false);
				} else {
					r.how = 2;
					Notify("子は手元に残し、父の家に認知だけしてもらった");
					Reward(r, true);
				}
				return;
			}
			if ((r.state == kActive) && t.kind != 0 && a_btn == 0 && CanBring(t)) {
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (t.kind == 2) {
					int left = t.count;
					if (t.special == 8 && CountItem(Own(PoolData::kMilkFirst)) > 0) {  // one bottle of first milk is enough
						if (auto o = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kMilkFirst))) pc->RemoveItem(o, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
						left = 0;
					}
					for (auto id : Shelf::kMilk) {
						auto o = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(id));
						const int n = std::min(left, CountItem(Own(id)));
						if (o && n > 0) pc->RemoveItem(o, n, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr), left -= n;
					}
				} else {
					auto have = SeedHave(t);
					for (int i = 0; i < t.count && i < static_cast<int>(have.size()); ++i)
						if (auto o = RE::TESForm::LookupByID<RE::TESBoundObject>(have[i].first)) pc->RemoveItem(o, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
				}
				Reward(r, false);
				return;
			}
			if ((r.state == kActive || r.state == kConceived) && a_btn == 1) {
				r.state = kFailed;
				g.fame = std::max(0, g.fame - 30);
				Notify(std::string("依頼『") + t.title + "』を辞退した（名声 -30）");
			}
		}
		void OnConceive(RE::FormID a_father)
		{
			if (!a_father) return;
			const float now = GameDays();
			for (auto& r : g.req) {
				if (r.state != kActive || r.tpl >= kTplN) continue;
				const auto& t = kTpl[r.tpl];
				if (t.kind != 0 || t.special == 5 || !RaceOk(t, a_father) || !NameOk(t, a_father)) continue;
				if (t.special == 2 && (now < r.win || now > r.win + 3.0f)) continue;
				if (t.special == 3 && Chron::g_lastHow != 3) continue;  // it must come from a bottle
				if (t.special == 4 && std::any_of(Chron::g_lastIn.begin(), Chron::g_lastIn.end(), [&](auto& x) { return x.first != a_father && now - x.second < 3.0f; })) continue;
				if (t.special == 7) {
					auto f = RE::TESForm::LookupByID<RE::Actor>(a_father);
					if (!f || f->AsActorValueOwner()->GetBaseActorValue(RE::ActorValue::kSmithing) < 40.0f) continue;
				}
				if (t.special == 6 && r.father && r.father != a_father) continue;  // both from the same man
				if (t.special == 6 && r.father == a_father && r.state == kConceived) continue;
				if (t.special == 1) {
					auto c = Chron::C(a_father, false);
					if (c && c->scenes > 1) continue;
				}
				if (!(t.special == 6 && r.father == a_father)) r.kidsBefore = static_cast<std::uint16_t>(KidsOf(a_father));
				r.state = kConceived;
				r.father = a_father;
				Womb::Push("♥ 依頼の子を宿した ♥", std::string("『") + t.title + "』 ― あとは、産むだけ", Womb::Col(255, 150, 200, 1.0f));
				break;
			}
		}
		void Tick()
		{
			const float now = GameDays();
			if (g.nextOffer <= 0.0f) g.nextOffer = now + 0.3f;
			if (now >= g.nextOffer) {
				int open = 0;
				for (auto& r : g.req) open += r.state >= kOffer && r.state <= kReady;
				if (open < 6) Offer();
				if (open < 2) Offer();  // the first letters come two at a time
				static std::mt19937 rng{ std::random_device{}() };
				g.nextOffer = now + 2.0f + static_cast<float>(rng() % 3);
			}
			for (auto& r : g.req) {
				if (r.tpl >= kTplN) continue;
				const auto& t = kTpl[r.tpl];
				if (r.state == kOffer && now - r.offered > 10.0f) r.state = kNone;  // the letter is gone
				if (r.state == kActive && t.kind == 0 && r.deadline > 0.0f && now > r.deadline) {
					r.state = kFailed;
					g.fame = std::max(0, g.fame - 50);
					Notify(std::string("依頼『") + t.title + "』の期限が過ぎた（名声 -50）");
				}
				if (r.state == kActive && t.special == 5) {  // three different bloods since she took the vow
					std::vector<std::string> races;
					for (auto& e : Chron::g_ev) {
						if (e.type != Chron::kBirth || e.day < r.accepted) continue;
						auto m = RE::TESForm::LookupByID<RE::Actor>(e.man);
						const std::string rn = m && m->GetRace() ? RaceName(m->GetRace()) : std::string();
						if (!rn.empty() && std::find(races.begin(), races.end(), rn) == races.end()) races.push_back(rn);
					}
					if (races.size() >= 3) {
						r.state = kReady, r.kid = 0;
						Womb::Push("♥ 万血の誓い ♥", "三つの血の子を、その胎から", Womb::Col(255, 150, 200, 1.0f));
					}
					continue;
				}
				if (r.state == kConceived && t.special == 6 && KidsOf(r.father) == r.kidsBefore + 1) {
					// the first of the two: she must carry his child once more
					static std::vector<RE::FormID> told;
					if (std::find(told.begin(), told.end(), r.father) == told.end()) told.push_back(r.father), Womb::Push("♥ ひとり目 ♥", "同じ人の子を、もうひとり", Womb::Col(255, 180, 210, 1.0f));
					continue;
				}
				if (r.state == kConceived && KidsOf(r.father) > r.kidsBefore + (t.special == 6 ? 1 : 0)) {
					r.kid = NewestKid(r.father);
					bool ok = true;
					if (t.trait) {
						const auto tr = Chron::RollTrait(r.kid, r.father);
						if (tr != t.trait) {
							r.state = kActive, r.father = 0;  // the request stays open: she may try again
							Notify(std::format("生まれた子は「{}」を継がなかった。依頼『{}』はまだ続いている", Chron::TraitName(t.trait), t.title));
							continue;
						}
					}
					if (t.sex) {
						bool girl = false;
						for (auto& sl : g_slots) if (sl.actor == r.kid) if (auto npc = RE::TESForm::LookupByID<RE::TESNPC>(sl.base)) girl = npc->GetSex() == RE::SEX::kFemale;
						ok = (t.sex == 1) != girl;
					}
					r.state = ok ? kReady : kFailed;
					Notify(ok ? std::string("依頼『") + t.title + "』の子が生まれた。依頼の帳面から届けられる" : std::string("依頼『") + t.title + "』は果たせなかった（望まれた子ではなかった）");
				}
			}
		}
		void Reset() { g = Save{}; g_sel = -1; }
		void Write(SKSE::SerializationInterface* a_ser) { if (a_ser->OpenRecord('KREQ', 1)) a_ser->WriteRecordData(g); }
		void Read(SKSE::SerializationInterface* a_ser, std::uint32_t a_len) { g = Save{}; a_ser->ReadRecordData(&g, std::min<std::uint32_t>(a_len, sizeof(Save))); }
		void Open()
		{
			if (!g_win) return;
			if (Book::g_win) Book::g_win->store(false);
			Book::Refresh();
			g_win->store(true);
		}
		void __stdcall Render()
		{
			using V2 = KKMenu::ImVec2;
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			KKMenu::SetNextWindowPos(V2{ 0, 0 });
			KKMenu::SetNextWindowSize(vp);
			if (!KKMenu::BeginFlags("##BFH_Kin", 431)) { KKMenu::End(); return; }
			auto        dl = KKMenu::WindowDrawList();
			const float s = std::min(vp.x / 1800.0f, vp.y / 1300.0f);
			const float ox = (vp.x - 1800.0f * s) * 0.5f, oy = (vp.y - 1300.0f * s) * 0.5f;
			auto        P = [&](float x, float y) { return V2{ ox + x * s, oy + y * s }; };
			const V2    mouse = KKMenu::MousePos();
			const bool  click = KKMenu::MouseClicked();
			auto In = [&](float x0, float y0, float x1, float y1) { const V2 a = P(x0, y0), b = P(x1, y1); return mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y; };
			auto Cl = [](int r, int g2, int b, float a) { return Womb::Col(r, g2, b, a); };
			auto T = [&](float x, float y, float size, std::uint32_t col, const std::string& t) { SharpText(dl, P(x, y), size * s, col, t); };
			auto W = [&](const std::string& t, float size) { return size * 0.98f * static_cast<float>(Book::Chars(t.c_str())); };
			auto TR = [&](float x, float y, float size, std::uint32_t col, const std::string& t) { SharpText(dl, P(x, y), size * s, col, t, 1.0f); };
			auto TC = [&](float x, float y, float size, std::uint32_t col, const std::string& t) { SharpText(dl, P(x, y - size * 0.55f), size * s, col, t, 0.5f); };
			const auto dir = std::filesystem::current_path() / L"Data" / L"SKSE" / L"Plugins" / L"BFHeredity" / L"book";
			auto Img = [&](const wchar_t* f, float x, float y, float w, float h) { if (auto t = BodyTex::Get((dir / f).wstring())) KKMenu::AddImage(dl, t, P(x, y), P(x + w, y + h), 0xFFFFFFFF); };
			auto TplCol = [&](std::uint32_t c, float a) { return Cl((c >> 16) & 255, (c >> 8) & 255, c & 255, a); };
			const auto INK = Cl(59, 12, 34, 1.0f), SUB = Cl(154, 107, 60, 1.0f), HOT = Cl(194, 48, 111, 1.0f), CREAM = Cl(255, 236, 190, 1.0f), PINKT = Cl(255, 215, 232, 1.0f);
			auto Pill = [&](float x, float y, const std::string& t, std::uint32_t c0, std::uint32_t c1) {
				const float w = W(t, 16) + 30.0f;
				KKMenu::AddRectGradient(dl, P(x + 15, y), P(x + w - 15, y + 30), c0, c0, c1, c1);
				KKMenu::AddCircleFilled(dl, P(x + 15, y + 15), 15 * s, c0, 16);
				KKMenu::AddCircleFilled(dl, P(x + w - 15, y + 15), 15 * s, c1, 16);
				T(x + 15, y + 6, 16, Cl(255, 255, 255, 1.0f), t);
				return w;
			};
			KKMenu::AddRectFilled(dl, V2{ 0, 0 }, vp, Cl(6, 4, 8, 0.92f));
			Img(L"quest_base.jpg", 0, 0, 1800, 1300);
			const float now = GameDays();
			// house rank and counts
			const int rk = Rank();
			T(680, 104, 40, CREAM, std::string(kRank[rk]) + (rk < 5 ? std::string(" → ") + kRank[rk + 1] : std::string()));
			const int nextAt = rk < 5 ? kRankAt[rk + 1] : kRankAt[5];
			const float fr = std::clamp(rk < 5 ? static_cast<float>(g.fame - kRankAt[rk]) / static_cast<float>(nextAt - kRankAt[rk]) : 1.0f, 0.0f, 1.0f);
			if (fr > 0.0f) KKMenu::AddRectGradient(dl, P(741, 173), P(741 + 358.0f * fr, 187), Cl(255, 210, 122, 1.0f), Cl(255, 210, 122, 1.0f), Cl(201, 144, 44, 1.0f), Cl(201, 144, 44, 1.0f));
			T(1110, 166, 18, CREAM, std::format("{} / {}", g.fame, nextAt));
			int active = 0, done = 0;
			std::set<int> trust;
			for (auto& r : g.req) { active += r.state >= kActive && r.state <= kReady; if (r.state == kDone) ++done, trust.insert(r.tpl); }
			T(1250, 110, 36, CREAM, std::format("{} 件", active));
			T(1425, 110, 36, CREAM, std::format("{} 件", done));
			T(1600, 110, 36, CREAM, std::format("{} 家", trust.size()));
			if (rk < 5) T(1250, 176, 17, Cl(231, 169, 198, 1.0f), std::format("次の格まで：あと {} の名声", nextAt - g.fame));
			// the list: open ones first, then the finished ones
			std::vector<int> order;
			for (int pass = 0; pass < 3; ++pass)
				for (int i = 0; i < 16; ++i) {
					const auto st = g.req[i].state;
					if (g.req[i].tpl >= kTplN) continue;
					if ((pass == 0 && st >= kActive && st <= kReady) || (pass == 1 && st == kOffer) || (pass == 2 && (st == kDone || st == kFailed))) order.push_back(i);
				}
			if (order.empty()) T(80, 400, 22, SUB, "まだ、依頼は届いていない。……そのうち、噂を聞いた者が訪ねてくる");
			const int pages = std::max(1, static_cast<int>((order.size() + 4) / 5));
			g_page = std::clamp(g_page, 0, pages - 1);
			if (g_sel < 0 && !order.empty()) g_sel = order.front();
			for (int k = 0; k < 5; ++k) {
				const int oi = g_page * 5 + k;
				if (oi >= static_cast<int>(order.size())) break;
				const int   i = order[oi];
				const auto& r = g.req[i];
				const auto& t = kTpl[r.tpl];
				const float y = 366.0f + k * 172.0f;
				const bool  fin = r.state == kDone || r.state == kFailed;
				Img(fin ? L"q_row_d.png" : (i == g_sel ? L"q_row_s.png" : L"q_row_n.png"), 40, y - 20, 856, 192);
				KKMenu::AddRectFilled(dl, P(68, y + 8), P(76, y + 144), TplCol(t.rgb, 1.0f));
				T(94, y + 16, 28, fin ? Cl(138, 122, 112, 1.0f) : INK, t.title);
				T(94, y + 56, 18, SUB, std::string("依頼主：") + t.who);
				std::string cond = t.kind == 0 ? std::string(t.raceText) + "の" + (t.sex == 1 ? "男の子" : t.sex == 2 ? "女の子" : "子") : t.kind == 2 ? std::format("母乳の瓶 {}本", t.count) : std::format("種の瓶 {}本（濃さ{}%以上）", t.count, t.minTier ? t.minTier : 30);
				T(94, y + 84, 19, INK, "条件：" + cond);
				const float prog = r.state == kOffer ? 0.0f : r.state == kActive ? (t.kind ? std::min(1.0f, static_cast<float>(t.kind == 2 ? MilkHave() : static_cast<int>(SeedHave(t).size())) / t.count) : 0.15f) : r.state == kConceived ? 0.6f : 1.0f;
				KKMenu::AddRectFilled(dl, P(94, y + 122), P(514, y + 136), Cl(233, 211, 187, 1.0f));
				if (prog > 0) KKMenu::AddRectFilled(dl, P(94, y + 122), P(94 + 420.0f * prog, y + 136), TplCol(t.rgb, 1.0f));
				static const char* kStText[] = { "", "新しい依頼", "相手探し", "妊娠中", "届けられる", "報酬受取済", "失敗", "" };
				T(530, y + 114, 18, TplCol(t.rgb, 1.0f), kStText[r.state]);
				std::string lim = fin ? (r.state == kDone ? "達成" : "失敗") : r.state == kOffer ? std::format("返事まで {} 日", std::max(0, static_cast<int>(r.offered + 10.0f - now))) : (r.deadline > 0 && r.state == kActive ? std::format("あと {} 日", std::max(0, static_cast<int>(r.deadline - now))) : std::string());
				TR(846, y + 18, 20, fin ? Cl(138, 122, 112, 1.0f) : HOT, lim);
				if (fin) Img(r.state == kDone ? L"q_stamp_done.png" : L"q_stamp_fail.png", 600, y + 4, 225, 150);
				if (In(60, y, 876, y + 152) && click) g_sel = i;
			}
			if (pages > 1) {
				if (g_page > 0) { TC(380, 1228, 18, INK, "◀"); if (In(360, 1212, 400, 1244) && click) --g_page; }
				TC(460, 1228, 16, SUB, std::format("{} / {}", g_page + 1, pages));
				if (g_page < pages - 1) { TC(540, 1228, 18, INK, "▶"); if (In(520, 1212, 560, 1244) && click) ++g_page; }
			}
			// the detail
			if (g_sel >= 0 && g_sel < 16 && g.req[g_sel].tpl < kTplN) {
				const auto& r = g.req[g_sel];
				const auto& t = kTpl[r.tpl];
				T(970, 288, 34, HOT, std::string("～ ") + t.title + " ～");
				std::string stars;
				for (int i = 0; i < 5; ++i) stars += i < t.diff ? "★" : "☆";
				TR(1730, 300, 16, HOT, "難易度 " + stars);
				KKMenu::AddLine(dl, P(960, 346), P(1740, 346), Cl(232, 189, 106, 1.0f), 2.0f * s);
				Img(L"q_letter.png", 970, 368, 760, 226);
				for (int i = 0; i < 5; ++i) if (*t.letter[i]) T(996, 388.0f + i * 38.0f, 21, Cl(74, 42, 20, 1.0f), t.letter[i]);
				TR(1706, 556, 19, Cl(106, 74, 32, 1.0f), t.sign);
				T(970, 614, 24, INK, "条件");
				struct C { std::string text; bool ok; };
				std::vector<C> cs;
				if (t.kind == 0) {
					std::string man = *t.races ? std::string("父が") + t.raceText + "であること" : std::string("父は、あなたが選んでよい");
					if (t.names && *t.names) man = std::string("父が") + t.raceText + "であること";
					if (t.special == 1) man = "その男とは、一夜だけで身ごもること";
					if (t.special == 3) man = "種の瓶を胎に注いで、身ごもること";
					if (t.special == 4) man = "アルトマーの男の子を。宿す前の三日、ほかの男を中に入れないこと";
					if (t.special == 5) man = "受けてから、違う三つの種族の男の子を産むこと";
					if (t.special == 6) man = "同じ男の子を、ふたり産むこと";
					if (t.special == 7) man = "父が腕のいい鍛冶師（鍛冶 40以上）であること";
					const bool got = t.special == 5 ? (r.state == kReady || r.state == kDone) : (r.state >= kConceived && r.state != kFailed);
					cs.push_back({ man, got });
					if (t.special != 5) cs.push_back({ "身ごもること（受精を確認）", got });
					cs.push_back({ t.sex == 1 ? "男の子を産むこと" : t.sex == 2 ? "女の子を産むこと" : "子を産むこと", r.state == kReady || r.state == kDone });
					if (t.trait) cs.push_back({ std::string("子が父から「") + Chron::TraitName(static_cast<std::uint8_t>(t.trait)) + "」を受け継ぐこと", r.state == kReady || r.state == kDone });
					if (t.special == 2) cs.push_back({ r.state == kOffer ? "祭りの三夜（受けてから12日目〜）に身ごもること" : std::format("祭りの三夜（{}〜）に身ごもること", Chron::DateOf(r.win)), r.state >= kConceived && r.state != kFailed });
					else cs.push_back({ r.state == kActive ? std::format("期限までに身ごもること（あと {} 日）", std::max(0, static_cast<int>(r.deadline - now))) : std::format("期限までに身ごもること（{}日）", t.days), r.state >= kConceived && r.state != kFailed });
				} else if (t.kind == 2) {
					const int have = MilkHave();
					cs.push_back({ std::format("母乳の瓶を {}本（手持ち {}本）", t.count, have), have >= t.count || r.state == kDone });
					cs.push_back({ "味は問わない", true });
					cs.push_back({ "瓶を割らずに届けること", r.state == kDone });
				} else {
					const int have = static_cast<int>(SeedHave(t).size());
					cs.push_back({ std::format("種の瓶を {}本（揃っているのは {}本）", t.count, have), have >= t.count || r.state == kDone });
					cs.push_back({ t.count > 1 ? "それぞれ、違う種族の男の種であること" : std::format("濃さ {}% の瓶であること", t.minTier), have >= t.count || r.state == kDone });
					cs.push_back({ "瓶を割らずに届けること", r.state == kDone });
				}
				for (std::size_t i = 0; i < cs.size(); ++i) {
					const float y = 654.0f + i * 40.0f;
					Img(cs[i].ok ? L"q_chk_1.png" : L"q_chk_0.png", 972, y, 34, 34);
					T(1014, y + 2, 21, cs[i].ok ? INK : Cl(122, 90, 74, 1.0f), cs[i].text);
				}
				// the men (from her book) who fit, or the bottles she holds
				T(970, 828, 24, INK, t.kind == 0 ? "条件に合う男（血統の書より）" : t.kind == 2 ? "手持ちの乳" : "手持ちの種の瓶");
				int row = 0;
				if (t.kind == 0) {
					for (auto& m : Book::g_men) {
						if (row >= 3) break;
						if (!RaceOk(t, m.id) && m.id != r.father) continue;
						const float y = 864.0f + row * 80.0f;
						const bool  isFather = m.id == r.father;
						Img(isFather ? L"q_man_1.png" : L"q_man_0.png", 964, y - 4, 768, 80);
						KKMenu::AddCircleFilled(dl, P(1012, y + 34), 28 * s, TplCol(t.rgb, 1.0f), 24);
						const auto g0 = Book::Glyphs(m.name);
						TC(1012, y + 36, 26, Cl(255, 255, 255, 1.0f), g0.empty() ? "？" : g0[0]);
						T(1056, y + 8, 24, INK, m.name);
						T(1056 + W(m.name, 24) + 12, y + 16, 16, SUB, m.race);
						auto c = Chron::C(m.id, false);
						std::string info = std::format("逢瀬 {}回　子 {}人", c ? c->scenes : 0, m.kids.size());
						T(1056, y + 42, 18, HOT, info);
						if (isFather) Pill(1560, y + 20, "父（受精済）", Cl(239, 111, 160, 1.0f), Cl(179, 36, 95, 1.0f));
						++row;
					}
					if (!row) T(990, 880, 19, SUB, "まだ、条件に合う男と出会っていない");
				} else if (t.kind == 2) {
					T(990, 880, 20, INK, std::format("母乳の瓶　{} 本", MilkHave()));
				} else {
					for (auto& [item, race] : SeedHave(t)) {
						if (row >= 3) break;
						for (auto& d : g_dna) if (d.item == item) T(990, 870.0f + row * 40.0f, 20, INK, "・" + d.name);
						++row;
					}
					if (!row) T(990, 880, 19, SUB, "条件に合う瓶を、まだ持っていない");
				}
				// reward
				T(970, 1110, 24, INK, "報酬");
				float xx = 1040;
				xx += Pill(xx, 1112, std::format("{} ゴールド", t.gold), Cl(224, 168, 74, 1.0f), Cl(168, 116, 44, 1.0f)) + 10;
				xx += Pill(xx, 1112, std::format("名声 +{}", t.fame), Cl(224, 168, 74, 1.0f), Cl(168, 116, 44, 1.0f)) + 10;
				Pill(xx, 1112, t.gift, Cl(224, 168, 74, 1.0f), Cl(168, 116, 44, 1.0f));
				if (*t.twist) T(970, 1150, 15, HOT, std::string("◆ ") + t.twist);
				// buttons
				std::string b0, b1;
				bool        on0 = true;
				if (r.state == kOffer) b0 = "依頼を受ける", b1 = "断る";
				else if (r.state == kReady) b0 = "子を託す", b1 = "認知だけ（報酬半分）";
				else if (r.state == kActive && t.kind) b0 = "届ける", on0 = CanBring(t), b1 = "依頼を辞退する";
				else if (r.state == kActive || r.state == kConceived) b0 = r.state == kConceived ? "産まれたら届けられる" : "身ごもったら進む", on0 = false, b1 = "依頼を辞退する";
				if (!b0.empty()) {
					Img(on0 ? L"q_btn_0.png" : L"q_btn_2.png", 964, 1180, 382, 60);
					TC(1155, 1212, 22, Cl(255, 255, 255, 1.0f), b0);
					if (on0 && In(970, 1186, 1340, 1234) && click) { const int i = g_sel; SKSE::GetTaskInterface()->AddTask([i] { Act(i, 0); }); }
				}
				if (!b1.empty()) {
					Img(L"q_btn_1.png", 1354, 1180, 382, 60);
					TC(1545, 1212, 22, Cl(255, 255, 255, 1.0f), b1);
					if (In(1360, 1186, 1730, 1234) && click) { const int i = g_sel; SKSE::GetTaskInterface()->AddTask([i] { Act(i, 1); }); }
				}
			}
			TC(1700, 1278, 18, Cl(243, 214, 228, In(1640, 1262, 1760, 1294) ? 1.0f : 0.75f), "閉じる");
			if ((In(1640, 1262, 1760, 1294) && click) || KKMenu::KeyPressed(526)) g_win->store(false);
			KKMenu::End();
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
	}

	void QueueSnap(std::wstring a_path, float a_x0, float a_y0, float a_x1, float a_y1)
	{
		std::scoped_lock l(Book::g_snapLock);
		Book::g_snaps.push_back({ std::move(a_path), a_x0, a_y0, a_x1, a_y1 });
	}

	namespace Sfx
	{
		enum Node : int { kButt, kBreast, kPelvis };
		struct Live
		{
			std::wstring tex;
			int          node = kPelvis, style = 0;  // 0 pop, 1 shake, 2 bounce, 3 drip
			float        born = 0.0f, life = 2.4f, side = 1.0f, lift = 0.0f;
			float        ax = -1.0f, ay = -1.0f;    // anchor on screen (0..1), -1 = not on screen
		};
		std::mutex        g_lock;
		std::vector<Live> g_live;
		std::atomic<float> g_clock{ 0.0f };
		std::mt19937      g_rng{ std::random_device{}() };
		float             g_next[6] = { 0, 0, 0, 0, 0, 0 };
		template <class C>
		auto& Cam(C* c)
		{
			if constexpr (requires { c->GetRuntimeData(); }) return c->GetRuntimeData(); else return *c;
		}
		template <class C>
		const RE::NiRect<float>& Port(C* c)
		{
			if constexpr (requires { c->GetRuntimeData2(); }) return c->GetRuntimeData2().port; else return c->port;
		}
		RE::NiAVObject* NodeOf(RE::NiAVObject* root, int a_node, RE::NiPoint3& a_out)
		{
			static const char* kL[] = { "NPC L Butt", "NPC L Breast", "NPC Pelvis [Pelv]" };
			static const char* kR[] = { "NPC R Butt", "NPC R Breast", "NPC Pelvis [Pelv]" };
			auto l = root->GetObjectByName(kL[a_node]);
			auto r = root->GetObjectByName(kR[a_node]);
			if (!l && !r) {
				l = root->GetObjectByName("NPC Pelvis [Pelv]");
				if (!l) return nullptr;
			}
			if (l && r) a_out = (l->world.translate + r->world.translate) * 0.5f;
			else a_out = (l ? l : r)->world.translate;
			return l ? l : r;
		}
		void Spawn(const wchar_t* a_tex, int a_node, int a_style)
		{
			if (!g_settings.sfx) return;
			std::scoped_lock l(g_lock);
			while (g_live.size() >= 3) g_live.erase(g_live.begin());
			for (auto& x : g_live) {
				if (x.tex == a_tex && g_clock.load() - x.born < 1.0f) return;  // the same word at most once a second
			}
			Live x;
			x.tex = a_tex;
			x.node = a_node;
			x.style = a_style;
			x.born = g_clock.load();
			x.side = (g_rng() & 1) ? 1.0f : -1.0f;
			x.lift = std::uniform_real_distribution<float>(-0.4f, 0.6f)(g_rng);
			g_live.push_back(x);
		}
		// 0.18.49: a mark over the try-on child, so it can be found (an arrow at the edge of the screen when it is out of sight)
		std::atomic<float> g_mkX{ -1.0f }, g_mkY{ -1.0f }, g_mkDist{ 0.0f };
		std::atomic<bool>  g_mkOn{ false }, g_mkEdge{ false };
		void MarkUpdate()
		{
			auto a = g_previewRef ? RE::TESForm::LookupByID<RE::Actor>(g_previewRef) : nullptr;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto cam = RE::Main::WorldRootCamera();
			if (!a || !pc || !cam || a->IsDisabled()) {
				g_mkOn = false;
				return;
			}
			RE::NiPoint3 w = a->GetPosition();
			w.z += 75.0f;
			if (auto r = a->Get3D()) {
				if (auto h = r->GetObjectByName("NPC Head [Head]")) w = h->world.translate, w.z += 22.0f;
			}
			g_mkDist = pc->GetPosition().GetDistance(a->GetPosition()) / 70.0f;  // metres
			float sx = 0, sy = 0, sz = 0;
			auto& rd = Cam(cam);
			RE::NiCamera::WorldPtToScreenPt3(rd.worldToCam, Port(cam), w, sx, sy, sz, 1e-5f);
			float x = sx, y = 1.0f - sy;
			bool  edge = false;
			if (sz <= 0.0f) {  // behind the camera: mirror it and push it to the edge
				x = 1.0f - x;
				y = 1.0f - y;
				edge = true;
			}
			if (x < 0.04f || x > 0.96f || y < 0.06f || y > 0.94f) edge = true;
			if (edge) {
				const float dx = x - 0.5f, dy = y - 0.5f, m = std::max(std::abs(dx) / 0.45f, std::abs(dy) / 0.42f);
				if (m > 0.0001f) {
					x = 0.5f + dx / m;
					y = 0.5f + dy / m;
				}
			}
			g_mkX = x;
			g_mkY = y;
			g_mkEdge = edge;
			g_mkOn = true;
		}
		void MarkDraw()
		{
			if (!g_mkOn.load()) return;
			auto       dl = KKMenu::ForegroundDrawList();
			const auto vp = KKMenu::MainViewportSize();
			if (!dl || vp.x <= 0) return;
			const float s = vp.y / 1080.0f;
			const float x = g_mkX.load() * vp.x, y = g_mkY.load() * vp.y;
			const float bob = std::sin(g_clock.load() * 4.0f) * 5.0f * s;
			const auto  pink = Womb::Col(255, 110, 170, 0.95f), white = Womb::Col(255, 255, 255, 0.95f);
			if (g_mkEdge.load()) {  // an arrow at the edge, pointing to it
				const float dx = x - vp.x * 0.5f, dy = y - vp.y * 0.5f, len = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
				const float ux = dx / len, uy = dy / len, r = 22.0f * s;
				KKMenu::AddTriangleFilled(dl, KKMenu::ImVec2{ x + ux * r, y + uy * r }, KKMenu::ImVec2{ x - ux * r * 0.6f - uy * r * 0.8f, y - uy * r * 0.6f + ux * r * 0.8f },
					KKMenu::ImVec2{ x - ux * r * 0.6f + uy * r * 0.8f, y - uy * r * 0.6f - ux * r * 0.8f }, pink);
				const auto t = std::format("お試しの子 {:.0f}m", g_mkDist.load());
				KKMenu::AddText(dl, 20.0f * s, KKMenu::ImVec2{ std::clamp(x - ux * 60.0f * s - 60.0f * s, 8.0f, vp.x - 160.0f * s), std::clamp(y - uy * 50.0f * s - 10.0f * s, 8.0f, vp.y - 30.0f * s) }, white, t.c_str());
			} else {  // a heart pin over its head
				KKMenu::AddTriangleFilled(dl, KKMenu::ImVec2{ x - 13.0f * s, y - 30.0f * s + bob }, KKMenu::ImVec2{ x + 13.0f * s, y - 30.0f * s + bob }, KKMenu::ImVec2{ x, y - 8.0f * s + bob }, pink);
				KKMenu::AddCircleFilled(dl, KKMenu::ImVec2{ x - 7.0f * s, y - 32.0f * s + bob }, 8.0f * s, pink, 16);
				KKMenu::AddCircleFilled(dl, KKMenu::ImVec2{ x + 7.0f * s, y - 32.0f * s + bob }, 8.0f * s, pink, 16);
				const auto t = std::format("お試しの子 {:.0f}m", g_mkDist.load());
				KKMenu::AddText(dl, 20.0f * s, KKMenu::ImVec2{ x - 55.0f * s, y - 70.0f * s + bob }, white, t.c_str());
			}
		}
		void Update(float a_dt)  // game thread, every 50 ms: where the anchors are on screen
		{
			g_clock = g_clock.load() + a_dt;
			Womb::g_popArt = g_settings.popArt;
			MarkUpdate();
			std::scoped_lock l(g_lock);
			if (g_live.empty()) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto root = pc ? pc->Get3D() : nullptr;
			auto cam = RE::Main::WorldRootCamera();
			for (auto& x : g_live) {
				x.ax = x.ay = -1.0f;
				RE::NiPoint3 w;
				if (!root || !cam || !g_settings.sfxAtBody || !NodeOf(root, x.node, w)) continue;
				float sx = 0, sy = 0, sz = 0;
				auto& rd = Cam(cam);
				if (RE::NiCamera::WorldPtToScreenPt3(rd.worldToCam, Port(cam), w, sx, sy, sz, 1e-5f) && sz > 0.0f && sx > 0.03f && sx < 0.97f && sy > 0.05f && sy < 0.95f) {
					x.ax = sx;
					x.ay = 1.0f - sy;
				}
			}
		}
		void Tick()  // once a second: what is happening in her scene
		{
			const auto  fl = Body::g_sceneFlags.load();
			const bool  spank = Spank::g_act[Spank::kButt].load(), grope = Spank::g_act[Spank::kGrope].load(), suck = Spank::g_act[Spank::kSuck].load();
			const bool  milk = Spank::g_act[Spank::kMilk].load();
			const bool  sex = (fl & (Body::kVag | Body::kAnal)) != 0;
			if (!g_settings.sfx || (!fl && !spank && !grope && !suck)) return;
			const float t = g_clock.load();
			auto R = [](float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_rng); };
			auto Due = [&](int i, float a, float b) {
				if (t < g_next[i]) return false;
				g_next[i] = t + R(a, b);
				return true;
			};
			if (spank && Due(0, 3.0f, 5.0f)) Spawn(g_rng() & 1 ? L"pashin.png" : L"pechin.png", kButt, 1);
			if (grope && Due(1, 5.0f, 8.0f)) Spawn(g_rng() & 1 ? L"munyu.png" : L"momi.png", kBreast, 0);
			if (suck && Due(2, 5.0f, 8.0f)) Spawn(g_rng() & 1 ? L"chupa.png" : L"chu.png", kBreast, 0);
			if (sex && Due(3, 4.0f, 7.0f)) {
				const int k = static_cast<int>(g_rng() % 3);
				Spawn(k == 0 ? L"pan.png" : k == 1 ? L"guchu.png" : L"zuchu.png", (fl & Body::kAnal) ? kButt : kPelvis, k == 0 ? 1 : 0);
			}
			if (sex && Due(4, 9.0f, 14.0f)) Spawn(g_rng() & 1 ? L"purun.png" : L"tayun.png", kBreast, 2);
			if (milk && Due(5, 6.0f, 10.0f)) Spawn(g_rng() & 1 ? L"toro.png" : L"pyu.png", kBreast, 3);
		}
		void Climax() { Spawn(L"biku.png", kPelvis, 1); }
		void Test()
		{
			Spawn(L"pashin.png", kButt, 1);
			Later(0.9f, [] { Spawn(L"purun.png", kBreast, 2); });
			Later(1.8f, [] { Spawn(L"toro.png", kBreast, 3); });
		}

		inline void __stdcall Hud()
		{
			std::vector<Live> v;
			{
				std::scoped_lock l(g_lock);
				const float now = g_clock.load();
				std::erase_if(g_live, [now](const Live& x) { return now - x.born > x.life; });
				v = g_live;
			}
			MarkDraw();
			if (v.empty()) return;
			auto       dl = KKMenu::ForegroundDrawList();
			const auto vp = KKMenu::MainViewportSize();
			if (!dl || vp.x <= 0) return;
			const float s = vp.y / 1080.0f * std::clamp(g_settings.hudScale, 0.5f, 2.0f);
			const float now = g_clock.load();
			const auto  dir = Womb::SfxDir();
			int         i = 0;
			for (auto& x : v) {
				const float k = now - x.born;
				void*       tex = BodyTex::Get(dir + x.tex);
				if (!tex) continue;
				int iw = 1, ih = 1;
				BodyTex::Size(dir + x.tex, iw, ih);
				const float in = std::clamp(k / 0.16f, 0.0f, 1.0f);
				float       sc = in < 1.0f ? 0.5f + 0.7f * in : 1.0f + 0.18f * std::exp(-8.0f * (k - 0.16f)) * std::cos(16.0f * (k - 0.16f));
				const float a = std::clamp((x.life - k) / 0.6f, 0.0f, 1.0f) * std::clamp(k / 0.06f, 0.0f, 1.0f);
				float       jx = 0, jy = 0;
				if (x.style == 1 && k < 0.3f) jx = std::sin(k * 90.0f) * 6.0f * s * (1.0f - k / 0.3f);                            // shake
				if (x.style == 2) jy = std::sin(k * 14.0f) * 7.0f * s * std::exp(-1.2f * k), sc *= 1.0f + 0.05f * std::sin(k * 14.0f);  // bounce
				if (x.style == 3) jy = k * 10.0f * s;                                                                              // drip
				const float h = 120.0f * s * sc, w = h * static_cast<float>(iw) / static_cast<float>(std::max(ih, 1));
				float       cx, cy;
				const bool  anchored = x.ax >= 0.0f;
				if (anchored) {  // beside the spot, out to one side, never on it
					const float axp = x.ax * vp.x, ayp = x.ay * vp.y;
					cx = axp + x.side * (170.0f * s + w * 0.35f);
					cy = ayp - (60.0f + 60.0f * x.lift) * s - k * 14.0f * s;
					if (cx - w * 0.5f < 10.0f || cx + w * 0.5f > vp.x - 10.0f) cx = axp - x.side * (170.0f * s + w * 0.35f);
					for (int d = 1; d <= 6; ++d) {
						const float f = d / 7.0f;
						KKMenu::AddCircleFilled(dl, KKMenu::ImVec2{ axp + (cx - axp) * f * 0.8f, ayp + (cy - ayp) * f * 0.8f }, 2.2f * s, Womb::Col(255, 225, 240, 0.75f * a), 8);
					}
					KKMenu::AddCircle(dl, KKMenu::ImVec2{ axp, ayp }, 7.0f * s, Womb::Col(255, 255, 255, 0.8f * a), 2.0f * s, 16);
				} else {  // the right side, like the other pops
					cx = vp.x * 0.78f;
					cy = vp.y * (0.30f + 0.13f * static_cast<float>(i)) - k * 14.0f * s;
				}
				cx += jx;
				cy += jy;
				KKMenu::AddImage(dl, tex, KKMenu::ImVec2{ cx - w * 0.5f, cy - h * 0.5f }, KKMenu::ImVec2{ cx + w * 0.5f, cy + h * 0.5f }, Womb::Col(255, 255, 255, a));
				++i;
			}
		}
	}

	namespace Bite
	{
		std::atomic<RE::FormID> g_him{ 0 };
		bool                    g_biter = false;
		bool                    g_wasSucking = false;
		int                     g_tick = 0;
		bool Biter(RE::FormID a_base)
		{
			std::uint32_t h = (a_base ^ 0x2c1b3c6du) * 0x9E3779B1u;
			h ^= h >> 15;
			return h % 3 == 0;  // about one man in three
		}
		void FindHim()
		{
			auto ask = [](int i, auto&& self) -> void {
				CallStatic("OThread", "GetActor", [i, self](const RE::BSScript::Variable& v) {
					auto a = AsForm(v) ? AsForm(v)->As<RE::Actor>() : nullptr;
					if (a && !a->IsPlayerRef()) {
						const RE::FormID id = a->GetFormID();
						const RE::FormID base = a->GetActorBase() ? a->GetActorBase()->GetFormID() : id;
						SKSE::GetTaskInterface()->AddTask([id, base] {
							g_him = id;
							g_biter = Biter(base);
							Log("bite: partner {:08X} biter={}", id, g_biter);
						});
						return;
					}
					if (i < 2) self(i + 1, self);
				}, static_cast<std::int32_t>(0), static_cast<std::int32_t>(i));
			};
			ask(0, ask);
		}
		void Do()
		{
			static std::mt19937 s_rng{ std::random_device{}() };
			auto r = [](int n) { return std::uniform_int_distribution<int>(0, n - 1)(s_rng); };
			++Body::g_rec.bitten;
			Spank::Hit(Spank::kBite, 0.55f);
			Womb::Pop("噛", "！", Womb::Col(255, 110, 140, 1.0f));
			Blush(25.0f);
			const float sens = Body::g_rec.sensBreast;
			// her reaction: a flinch of pain at first; the more her breasts have learned, the more it turns sweet
			if (sens < 30.0f) {
				Face(11, 75, 55);  // pain
				static const char* kOw[] = { "……っ、痛……！　歯が……", "ひっ……！　か、噛んだ……？", "……っ、だめ、噛まないで……" };
				Notify(kOw[r(3)]);
			} else {
				Face(10, 70, 20);  // pleasure, eyes nearly shut
				static const char* kAh[] = { "……あっ……！　噛まれて、しびれる……", "……ん、んっ……歯が、先を……っ", "……痛いのに……っ、いい……" };
				Notify(kAh[r(3)]);
				if (RE::TESDataHandler::GetSingleton()->LookupModByName("OSLAroused.esp")) {
					CallStatic("OSLAroused_ModInterface", "ModifyArousal", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), 6.0f + sens / 10.0f,
						std::string("BF Heredity: bitten"));
				}
			}
			Later(2.2f, [] { Face(10, 45, 25); });
			// sometimes he says something
			if (r(3) == 0) {
				if (auto him = RE::TESForm::LookupByID<RE::Actor>(g_him.load())) {
					static const char* kHe[] = { "「……いい声だ」", "「……痛かったか？　……もう一度だ」", "「……跡、つけといてやる」" };
					std::string name = him->GetDisplayFullName() ? him->GetDisplayFullName() : "";
					Later(1.5f, [name, i = r(3)] { Notify(name + kHe[i]); });
				}
			}
			// a bite makes milk spurt, if she has any
			if (Lact::On() && Lact::Full() > 0.2f) {
				Lact::Squirt(1.5f, 1);
			}
		}
		void Tick()
		{
			const bool sucking = Spank::g_act[Spank::kSuck].load();
			if (sucking && !g_wasSucking) {
				g_biter = false;
				g_him = 0;
				g_tick = 0;
				FindHim();
			}
			g_wasSucking = sucking;
			if (!sucking || !g_biter) {
				return;
			}
			static std::mt19937 s_rng{ std::random_device{}() };
			if (++g_tick >= 6 && std::uniform_real_distribution<float>(0, 1)(s_rng) < 0.12f) {  // about once every ~10 s, never right at the start
				g_tick = 0;
				Do();
			}
		}
	}

	// 0.18.30: MCM テスト page. The choice is read when the Journal (MCM) closes; a change from what we last saw plays it once.
	// 0.18.32: try-on child. Aim at an NPC and press the key (or use the MCM テスト page): a temporary child of the
	// player and him appears in front of her, made with the same mixing as a real birth. Each press = a new roll
	// (girl / boy alternate; for mixed parents the child's race alternates between his and hers). Gone after 3 minutes.
	namespace Preview
	{
		RE::FormID g_base = 0;
		RE::FormID g_him = 0;
		int        g_n = 0;

		void Clear()
		{
			if (auto r = g_previewRef ? RE::TESForm::LookupByID<RE::TESObjectREFR>(g_previewRef) : nullptr) {
				// 0.18.54: only disabled, not deleted: an NPC following it (a package made at run time) crashed on the deleted ref
				CallMethod(r, "ObjectReference", "Disable", nullptr, false);
			}
			g_previewRef = 0;
			if (auto n = g_base ? RE::TESForm::LookupByID<RE::TESNPC>(g_base) : nullptr) {
				RestoreSnapshot(n);
			}
			g_base = 0;
		}

		int OrigFor(RE::TESRace* a_race, bool a_girl)
		{
			auto dh = RE::TESDataHandler::GetSingleton();
			for (auto& r : PoolData::kRaces) {
				if (a_race && dh->LookupForm<RE::TESRace>(r.id, r.plugin) == a_race) {
					return a_girl ? r.female : r.male;
				}
			}
			return -1;
		}

		void Show(RE::Actor* a_him, int a_sex)  // a_sex: -1 alternate, 0 girl, 1 boy
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !a_him || a_him == pc) {
				return;
			}
			if (!g_ready || g_slots.empty()) {
				Notify("子供の見た目の準備がまだ（BFHeredity.esp を確認）");
				return;
			}
			if (g_him != a_him->GetFormID()) {
				g_him = a_him->GetFormID();
				g_n = 0;
			}
			const int  n = g_n++;
			const bool girl = a_sex < 0 ? (n % 2 == 0) : a_sex == 0;
			auto       dad = a_him->GetActorBase();
			auto       mom = pc->GetActorBase();
			int        oDad = OrigFor(dad ? dad->race : nullptr, girl);
			int        oMom = OrigFor(mom ? mom->race : nullptr, girl);
			int        orig = oDad >= 0 && oMom >= 0 ? (((n / 2) % 2 == 0) ? oDad : oMom) : (oDad >= 0 ? oDad : oMom);
			if (orig < 0) {
				Notify("この組み合わせの種族には、子供の見た目が用意されていない");
				return;
			}
			Clear();
			int idx = -1;
			for (int i = static_cast<int>(g_slots.size()) - 1; i >= 0; --i) {
				if (g_slots[i].orig == orig && g_slots[i].state == State::kFree) {
					idx = i;
					break;
				}
			}
			if (idx < 0) {
				Notify("この種族の子供の枠が使い切られていて、お試しできない");
				return;
			}
			auto npc = RE::TESForm::LookupByID<RE::TESNPC>(g_slots[idx].base);
			if (!npc) {
				return;
			}
			Slot tmp = g_slots[idx];
			tmp.mother = pc->GetFormID();
			tmp.father = a_him->GetFormID();
			tmp.seed = std::random_device{}() ^ (static_cast<std::uint32_t>(n) * 2654435761u);
			const auto L = ComputeLooks(tmp, npc->race);
			WriteLooks(npc, L);
			HalfMouth(tmp, npc);
			g_base = npc->GetFormID();
			auto ref = pc->PlaceObjectAtMe(npc, false);
			if (!ref) {
				RestoreSnapshot(npc);
				g_base = 0;
				return;
			}
			auto a = ref->As<RE::Actor>();
			g_previewRef = ref->GetFormID();
			if (a) {
				a->SetDisplayName(kPreviewName, true);
				if (auto avo = a->AsActorValueOwner()) avo->SetBaseActorValue(RE::ActorValue::kVariable10, kPreviewMark);
			}
			// 0.18.48: in sight - beside her, on the camera's side (it stood in front of her, hidden by her body from a camera
			// behind her), then the camera goes to its face
			float dx = -std::sin(pc->GetAngleZ()), dy = -std::cos(pc->GetAngleZ());  // behind her, if the camera is not found
			if (auto cam = RE::PlayerCamera::GetSingleton(); cam && cam->cameraRoot) {
				const auto c = cam->cameraRoot->world.translate;
				const auto p = pc->GetPosition();
				const float ex = c.x - p.x, ey = c.y - p.y, len = std::sqrt(ex * ex + ey * ey);
				if (len > 30.0f) {
					dx = ex / len;
					dy = ey / len;
				}
			}
			const float ox = dx * 90.0f + dy * 45.0f, oy = dy * 90.0f - dx * 45.0f;  // toward the camera and a little to the side
			CallMethod(ref.get(), "ObjectReference", "MoveTo", nullptr, static_cast<RE::TESObjectREFR*>(pc), ox, oy, 0.0f, true);
			const RE::FormID id = g_previewRef;
			const float      face = std::atan2(-ox, -oy) * 57.29578f;  // turned toward her (Papyrus SetAngle takes degrees)
			Later(0.6f, [id, face] {
				auto r = RE::TESForm::LookupByID<RE::Actor>(id);
				if (r) {
					CallMethod(static_cast<RE::TESObjectREFR*>(r), "ObjectReference", "SetAngle", nullptr, 0.0f, 0.0f, face);
				}
			});
			Later(2.5f, [id] {  // 0.18.54: why can she not see it - what was built
				auto r = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!r) return;
				auto root = r->Get3D(false);
				int geo = 0, hidden = 0;
				std::string names;
				if (root) {
					RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* g) {
						++geo;
						if (g->GetFlags().any(RE::NiAVObject::Flag::kHidden)) ++hidden;
						if (names.size() < 300) names += std::string(g->name.c_str()) + ";";
						return RE::BSVisit::BSVisitControl::kContinue;
					});
				}
				auto race = r->GetRace();
				auto base = r->GetActorBase();
				auto skin = base ? base->skin : nullptr;
				if (!skin && race) skin = race->skin;
				const char* skel = race ? race->skeletonModels[base && base->GetSex() == RE::SEX::kFemale ? 1 : 0].GetModel() : "";
				Log("preview 3D: loaded {} disabled {} scale {:.2f} race {} ({:08X}) skin {:08X} skeleton '{}' root {} geometries {} hidden {} [{}]", r->Is3DLoaded(), r->IsDisabled(), r->GetScale(),
					race && race->GetFormEditorID() ? race->GetFormEditorID() : "?", race ? race->GetFormID() : 0, skin ? skin->GetFormID() : 0, skel ? skel : "", root ? root->name.c_str() : "(none)", geo, hidden, names);
			});
			Later(1.0f, [id, sd = tmp.seed] {
				if (auto r = RE::TESForm::LookupByID<RE::Actor>(id)) KidWear::Dress(r, sd);
			});
			Later(1.2f, [id] {
				auto r = RE::TESForm::LookupByID<RE::Actor>(id);
				if (r && r->Is3DLoaded() && g_settings.camera) {
					Camera(r, 4.0f, true, 0.0f, 1u << 0);  // round to the child's face
				}
			});
			Later(600.0f, [id] {  // 0.18.49: 10 minutes (was 3)
				if (g_previewRef == id) Clear();
			});
			std::string him = a_him->GetDisplayFullName() ? a_him->GetDisplayFullName() : "相手";
			std::string race = npc->race && npc->race->GetFullName() ? npc->race->GetFullName() : "";
			Notify(std::format("{}との子（お試し・{}{}）{}回目。もう一度押すと別の子", him, girl ? "女の子" : "男の子", race.empty() ? std::string() : "・" + race, n + 1));
			Log("preview: father {:08X} orig {} base {:08X} ref {:08X} seed {:08X}", a_him->GetFormID(), orig, g_base, id, tmp.seed);
		}
	}

	RE::Actor* AimedActor()
	{
		auto pick = RE::CrosshairPickData::GetSingleton();
		auto ref = pick ? pick->GetActiveTarget().get() : nullptr;
		auto a = ref ? ref->As<RE::Actor>() : nullptr;
		if (a && a->GetFormID() == g_previewRef) {
			return nullptr;
		}
		return a;
	}

	void PreviewKey()
	{
		if (auto a = AimedActor()) {
			Preview::Show(a, -1);
		} else if (g_previewRef) {
			Preview::Clear();
			Notify("お試しの子を消しました");
		} else {
			Notify("子供を見たい相手に照準を合わせてから押す");
		}
	}

	void PreviewTest(int a_sex)
	{
		RE::Actor* a = AimedActor();
		if (!a && g_lastTalk) {
			a = RE::TESForm::LookupByID<RE::Actor>(g_lastTalk);  // nobody aimed at: the last one she talked to
		}
		if (!a && Preview::g_him) {
			a = RE::TESForm::LookupByID<RE::Actor>(Preview::g_him);  // the last one, if the aim moved while in the menu
		}
		if (a) {
			Preview::Show(a, a_sex);
		} else {
			Notify("相手が分からない：その人に話しかけるか、照準を合わせてから MCM を開く");
		}
	}

	// 0.18.33: after a scene she climaxed in enough times, SL Too Tired To Move's exhausted pose (its own animations and
	// expressions; the sweat / cum marks of Wet Function and OCum stay on as they are). Its own trigger only listens to
	// SexLab, so for OStim BFH calls its global SLTTTMCoreData.runPose on the player.
	// 0.18.41: what she wears and how she stands. Level: 0 ordinary, 1 pretty, 2 alluring (OSL Aroused's EroticArmor /
	// stockings / spandex tags), 3 bikini / half naked, 4 only her underwear, 5 nothing. Men nearby glance and say so,
	// her arousal climbs a little; when she is aroused or dressed to tempt she is put in BFH_Seductive, which the
	// "BFH Seductive Idles" OAR set uses for its idles (hand on hip, hair, fanning herself...). On her fertile days a
	// scene opens with 今日は危険日 and his line.
	namespace Allure
	{
		RE::BGSKeyword* Kw(const char* a_ed) { return RE::TESForm::LookupByEditorID<RE::BGSKeyword>(a_ed); }
		bool Has(RE::TESObjectARMO* a, const char* a_ed)
		{
			auto k = Kw(a_ed);
			return a && k && a->HasKeyword(k);
		}
		bool Bikini(RE::TESObjectARMO* a)
		{
			if (!a) return false;
			const std::string n = a->GetName() ? a->GetName() : "";
			std::string low = n;
			for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			return low.find("bikini") != std::string::npos || n.find("ビキニ") != std::string::npos || n.find("比基尼") != std::string::npos;
		}
		int Level()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return 0;
			auto body = pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody);
			if (!body) {
				return WearsPanties() ? 4 : 5;
			}
			int lv = 0;
			for (auto slot : { RE::BGSBipedObjectForm::BipedObjectSlot::kBody, RE::BGSBipedObjectForm::BipedObjectSlot::kCalves, RE::BGSBipedObjectForm::BipedObjectSlot::kModChestPrimary,
					 RE::BGSBipedObjectForm::BipedObjectSlot::kModPelvisPrimary }) {
				auto a = pc->GetWornArmor(slot);
				if (!a) continue;
				if (Has(a, "SLA_ArmorHalfNaked") || Has(a, "_SLS_BikiniArmor") || Bikini(a)) lv = std::max(lv, 3);
				else if (Has(a, "EroticArmor") || Has(a, "SLA_ArmorSpendex") || Has(a, "SLA_HasStockings")) lv = std::max(lv, 2);
				else if (Has(a, "SLA_ArmorPretty")) lv = std::max(lv, 1);
			}
			return lv;
		}
		float g_lastLook = -100.0f, g_lastTick = 0.0f;
		int   g_in = -1;  // in the faction (-1 unknown)
		void Seduce(bool a_on)
		{
			if (g_in == (a_on ? 1 : 0)) return;
			g_in = a_on ? 1 : 0;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto fac = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESFaction>(PoolData::kSeductiveFaction, "BFHeredity.esp");
			if (!pc || !fac) return;
			if (a_on) {
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "Actor", "SetFactionRank", nullptr, fac, static_cast<std::int32_t>(0));
			} else {
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "Actor", "RemoveFromFaction", nullptr, fac);
			}
			Log("allure: seductive idles {}", a_on ? "on" : "off");
		}
		void Tick()
		{
			static auto t0 = std::chrono::steady_clock::now();
			const float now = std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count();
			if (now - g_lastTick < 3.0f) return;
			g_lastTick = now;
			if (g_photoSeduce.load()) {  // 0.18.46: posing for a photo
				Seduce(true);
				return;
			}
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !pc->Is3DLoaded()) return;
			const int lv = Level();
			float arousal = 0.0f;
			{
				std::scoped_lock l(Womb::g_lock);
				arousal = Womb::g_data.arousal;
			}
			const bool calm = pc->IsInCombat() || pc->IsWeaponDrawn() || pc->IsSneaking();
			Seduce(g_settings.seductiveIdle && !calm && (arousal >= 70.0f || (lv >= 2 && lv <= 4)));
			if (!g_settings.outfitFx || lv < 2 || calm || now - g_lastLook < 35.0f) return;
			// a man close by who can see her
			RE::Actor* him = nullptr;
			float best = 420.0f;
			for (auto& h : RE::ProcessLists::GetSingleton()->highActorHandles) {
				auto ap = h.get();
				auto a = ap.get();
				if (!a || a->IsDead() || a->IsInCombat() || a->IsChild() || !a->GetActorBase() || a->GetActorBase()->IsFemale()) continue;
				const float dd = a->GetPosition().GetDistance(pc->GetPosition());
				bool los = false;
				if (dd < best && a->HasLineOfSight(pc, los) && los) {
					best = dd;
					him = a;
				}
			}
			if (!him) return;
			g_lastLook = now;
			static std::mt19937 rng{ std::random_device{}() };
			static const char* k2[] = { "「……いい格好だな」", "「その服、似合ってるぜ」", "「……目のやり場に困るな」" };
			static const char* k3[] = { "「おいおい、そんな格好で歩いて……誘ってるのか？」", "「……たまらねえな、その姿」", "「旅の女はずいぶん大胆だな」" };
			static const char* k4[] = { "「……下着だけで歩いてるのか？　いい度胸だ」", "「今夜、空いてるか？」", "「……そのまま、俺の部屋に来いよ」" };
			static const char* k5[] = { "「なっ……！？　……眼福だな」", "「お、おい……隠せよ……いや、隠すな」" };
			const char* line = lv == 2 ? k2[rng() % 3] : lv == 3 ? k3[rng() % 3] : lv == 4 ? k4[rng() % 3] : k5[rng() % 2];
			const std::string name = him->GetDisplayFullName() ? him->GetDisplayFullName() : "男";
			Notify(name + line);
			if (lv >= 4) Blush(15.0f);
			CallStatic("OSLAroused_ModInterface", "ModifyArousal", nullptr, static_cast<RE::Actor*>(pc), 3.0f * static_cast<float>(lv - 1), std::string("BF Heredity: looked at"));
			Log("allure: level {} - {:08X} looked", lv, him->GetFormID());
		}
		void SceneHim(RE::Actor* him)
		{
			if (!him) return;
			static std::mt19937 rng{ std::random_device{}() };
			const std::string name = him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
			int st = -1;
			{
				std::scoped_lock l(Womb::g_lock);
				st = Womb::g_data.state;
			}
			if (g_settings.dangerCutin && (st == 1 || g_lastCycle.load() == 1)) {
				static const char* kD[] = { "「……今日は孕ませてやる。逃がさないぞ」", "「危ない日なんだろう？　……だからだ」", "「奥にたっぷり注いでやる。俺の子を孕め」" };
				const char* line = kD[rng() % 3];
				Womb::Pop("危", "！！", Womb::Col(255, 90, 150, 1.0f));
				Womb::Push("♥ 今日は危険日 ♥", name + line, Womb::Col(255, 110, 170, 1.0f));
				Log("allure: danger day cut-in with {:08X}", him->GetFormID());
				return;
			}
			if (!g_settings.outfitFx) return;
			const int lv = Level();
			if (lv < 2) return;
			static const char* kS[] = { "「……その格好のまま、抱かせてもらう」", "「わざわざ俺のために着てきたのか？」", "「脱がせるのがもったいないな」" };
			Notify(name + kS[rng() % 3]);
		}
	}

	// 0.18.38: the man's pace. Every man in her scene gets a lower OStim excitement multiplier (MCM 男の高まりやすさ), so
	// she comes first on her own and the squeeze game (締め) decides how fast he gets there. Optional hard rule: he can't
	// climax at all (OActor.StallClimax) until she has come N times - never longer than 4 minutes.

	// ------------------------------------------------------------------ 0.18.54: bare - what she feels, what he says, in his own way
	namespace Bare
	{
		float g_inSince = -1.0f;  // real seconds she has had him bare inside, this time (-1 not now)
		int   g_stage = 0;
		std::uint32_t Rnd() { static std::mt19937 r{ std::random_device{}() }; return r(); }
		std::string Name(RE::Actor* a) { return a && a->GetDisplayFullName() ? a->GetDisplayFullName() : "彼"; }
		void Enter(RE::Actor* a_him, bool a_first)
		{
			Persona::SeeSize(a_him);
			const auto p = Persona::Of(a_him->GetFormID());
			const auto r = Rnd();
			g_inSince = RealSeconds();
			g_stage = 0;
			Sfx::Spawn(L"nupu.png", 2, 0);
			Blush(30.0f);
			Voice(RE::PlayerCharacter::GetSingleton(), Heat::kMedium);
			Notify(Persona::HerEnter(p, a_first, r));
			const std::string sz = Persona::HerSize(p);
			if (!sz.empty()) Later(2.2f, [sz] { Notify(sz); });
			Later(4.0f, [n = Name(a_him), l = Persona::HisEnter(p, r >> 3)] { Notify(n + l); });
		}
		void During(RE::Actor* a_him)
		{
			if (g_inSince < 0.0f) g_inSince = RealSeconds();
			const float t = RealSeconds() - g_inSince;
			static float s_sfx = 0.0f;
			if (RealSeconds() > s_sfx) {
				s_sfx = RealSeconds() + 5.0f + static_cast<float>(Rnd() % 4);
				static const wchar_t* k[] = { L"zupu.png", L"jupu.png", L"guchu.png", L"zuchu.png" };
				Sfx::Spawn(k[Rnd() % 4], 2, 0);
			}
			const int want = t >= 90.0f ? 3 : t >= 55.0f ? 2 : t >= 25.0f ? 1 : 0;
			if (want > g_stage) {
				g_stage = want;
				bool ovul = false;
				{
					std::scoped_lock l(Womb::g_lock);
					ovul = Womb::g_data.state == 1;
				}
				Notify(Persona::HerDuring(Persona::Of(a_him->GetFormID()), g_stage, ovul, Rnd()));
				Blush(12.0f);
				Voice(RE::PlayerCharacter::GetSingleton(), g_stage >= 2 ? Heat::kHot : Heat::kMedium);
			}
		}
		void Finish(RE::FormID a_who, bool a_anal)
		{
			auto him = RE::TESForm::LookupByID<RE::Actor>(a_who);
			const auto p = Persona::Of(a_who);
			const auto r = Rnd();
			for (int i = 0; i < 3; ++i) Later(0.5f + i * 0.7f, [] { Sfx::Spawn(L"dokun.png", 2, 1); });
			Later(2.6f, [] { Sfx::Spawn(L"byuru.png", 2, 3); });
			Notify(a_anal ? std::string("……後ろの奥に、生のまま、熱いのが……どくどくって……") : Persona::HerFinish(p, r));
			Later(2.0f, [n = Name(him), l = Persona::HisFinish(p, r >> 2)] { Notify(n + l); });
			Blush(50.0f);
			Later(100.0f, [a_anal] {
				Sfx::Spawn(L"doro.png", 2, 3);
				Notify(a_anal ? "……歩くたび、後ろから、まだとろりと彼のが……" : "……歩くたび、まだ奥から、とろりと彼のが……太ももを伝っていく");
			});
		}
	}

	namespace Ladies
	{
		std::vector<RE::FormID> g_men;
		int                     g_her = 0;
		std::uint32_t           g_gen = 0;
		bool                    g_held = false;
		// 0.18.51: his own stamina and weak spots. Every 2 s his OStim excitement multiplier follows what she is doing to him:
		// a weak spot makes it race, his strong one barely moves it, nothing at all lets it sink. Holding him at the edge
		// (excitement 85+ while she gives him nothing) stores up: the longer, the richer his seed when he finally comes.
		std::uint32_t g_lastAct = 0xFFFFFFFFu;
		float         g_edge = 0.0f;
		bool          g_edgeTold = false, g_tierTold = false;
		float         g_watched = 0.0f;
		// 0.18.52: the condom, done like it is in life. When he is about to go inside she stops him; the scene drops to her
		// hands for a few seconds while he puts it on (the camera on them), then goes back to where it was. Taking it off
		// is the same pause the other way. A hard man who can't finish asks for it; she answers with the key (or not).
		RE::FormID    g_autoCid = 0;
		std::atomic<bool> g_sheathedNow{ false }, g_askingNow{ false };  // for the menu (render thread)
		std::atomic<bool> g_condomAtHand{ false };  // 0.18.54: she carries one she could give him (for the menu)
		std::atomic<bool> g_rawAsk{ false };        // 0.18.54: he asks to go in bare (he wears nothing)
		float             g_nextSpank = 0.0f;       // 0.18.54: g_watched of his next slap
		int               g_slaps = 0;
		float             g_actSince = 0.0f;       // 0.18.54: g_watched when the act last changed
		bool              g_actStuckTold = false;  // 0.18.54: told once per act that this way he won't finish
		bool          g_stuckTold = false;
		bool          g_condomTried = false, g_raw = false, g_asked = false, g_busyPause = false;
		float         g_askUntil = -1.0f;
		void Pause(RE::Actor* a_him, float a_secs, std::function<void()> a_mid)
		{
			if (!a_him || g_busyPause) {
				if (a_mid) a_mid();
				return;
			}
			g_busyPause = true;
			const RE::FormID id = a_him->GetFormID();
			CallStatic("OThread", "GetScene", [id, a_secs, a_mid](const RE::BSScript::Variable& v) {
				const std::string back = v.IsString() ? std::string(v.GetString()) : std::string();
				auto him = RE::TESForm::LookupByID<RE::Actor>(id);
				if (!him) {
					g_busyPause = false;
					if (a_mid) a_mid();
					return;
				}
				std::vector<RE::Actor*> actors{ him, RE::PlayerCharacter::GetSingleton() };
				CallStatic("OLibrary", "GetRandomSceneWithAction", [id, back, a_secs, a_mid](const RE::BSScript::Variable& r) {
					const std::string hands = r.IsString() ? std::string(r.GetString()) : std::string();
					if (!hands.empty()) CallStatic("OThread", "WarpTo", nullptr, static_cast<std::int32_t>(0), hands, false);
					if (auto him = RE::TESForm::LookupByID<RE::Actor>(id); him && g_settings.camera) Camera(him, a_secs + 0.5f, false, 0.0f, 1u << (49 - 30));
					Face(13, 45, 12);
					Later(a_secs, [back, a_mid] {
						if (a_mid) a_mid();
						if (!back.empty()) CallStatic("OThread", "WarpTo", nullptr, static_cast<std::int32_t>(0), back, false);
						Face(-1, 0);
						g_busyPause = false;
					});
				}, actors, std::string("handjob"));
			}, static_cast<std::int32_t>(0));
		}
		void PutOn(RE::Actor* a_him)
		{
			auto c = BestCondom();
			if (!a_him || !c) return;
			const RE::FormID id = a_him->GetFormID(), cid = c->GetFormID();
			const std::string name = a_him->GetDisplayFullName() ? a_him->GetDisplayFullName() : "彼";
			const auto p = Stud::Of(a_him);
			static std::mt19937 rng{ std::random_device{}() };
			static const char* kHer[] = { "「……待って。これ、着けて」", "「……そのままは、だめ。ほら」", "「……先に、これを」" };
			Notify(kHer[rng() % 3]);
			Blush(10.0f);
			Later(1.6f, [name, tier = p.tier] {
				static const char* kEasy[] = { "「……ああ、わかった」", "「……用意がいいな」" };
				static const char* kHard[] = { "「……ゴムは好きじゃないんだがな」", "「……仕方ない、着けてやる」" };
				Notify(name + (tier >= 2 ? kHard[rng() % 2] : kEasy[rng() % 2]));
			});
			Pause(a_him, 4.5f, [id, cid, name] {
				auto him = RE::TESForm::LookupByID<RE::Actor>(id);
				auto pc = RE::PlayerCharacter::GetSingleton();
				auto c = RE::TESForm::LookupByID<RE::TESBoundObject>(cid);
				if (!him || !c || CountOf(pc, c) <= 0) return;
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(c), static_cast<std::int32_t>(1), true, static_cast<RE::TESObjectREFR*>(him));
				Later(0.4f, [id, cid, name] {
					auto him = RE::TESForm::LookupByID<RE::Actor>(id);
					auto c = RE::TESForm::LookupByID(cid);
					if (!him || !c) return;
					CallMethod(him, "Actor", "EquipItem", nullptr, c, true, true);
					g_autoCid = cid;
					g_assistCondom = cid;
					KeepCondomOn(id, cid, 120);
					BodyCountCondom();
					Notify(name + "は少しもたつきながら、" + CondomWord(c) + "を着けた");
					Log("condom: {:08X} put on {:08X} before going in", id, cid);
				});
			});
		}
		void TakeOff(RE::Actor* a_him, int a_how)  // 0 he asked and she let him, 1 she tells him to, 2 she takes it off herself
		{
			auto c = WornCondom(a_him);
			if (!a_him || !c || g_raw) return;
			const RE::FormID id = a_him->GetFormID(), cid = c->GetFormID();
			const std::string name = a_him->GetDisplayFullName() ? a_him->GetDisplayFullName() : "彼";
			g_raw = true;
			g_askUntil = -1.0f;
			g_askingNow = false;
			Notify(a_how == 0 ? "「……いいよ。外して」" : a_how == 1 ? "「……外して。そのままで、いいから」" : "「……もう。私が、外してあげる」");
			Blush(a_how == 2 ? 28.0f : 20.0f);
			Pause(a_him, 3.5f, [id, cid, name, how = a_how] {
				auto him = RE::TESForm::LookupByID<RE::Actor>(id);
				auto c = RE::TESForm::LookupByID(cid);
				if (g_assistCondom == cid) g_assistCondom = 0;  // KeepCondomOn lets go of it
				g_autoCid = 0;
				if (!him || !c) return;
				CallMethod(him, "Actor", "UnequipItem", nullptr, c, false, true);
				CallMethod(static_cast<RE::TESObjectREFR*>(him), "ObjectReference", "RemoveItem", nullptr, c, static_cast<std::int32_t>(1), true, static_cast<RE::TESObjectREFR*>(nullptr));
				Stud::Flag(id, 1);
				Notify(how == 2 ? std::string("彼女はそっと手を伸ばし、") + name + "の避妊具を外した。……ここからは、生で" : name + "は避妊具を外した。……ここからは、生で");
				int st = -1;
				{
					std::scoped_lock l(Womb::g_lock);
					st = Womb::g_data.state;
				}
				const bool front = (Body::g_sceneFlags.load() & Body::kVag) != 0;
				if (front && (st == 1 || g_lastCycle.load() == 1)) {
					Womb::Pop("危", "！！", Womb::Col(255, 90, 150, 1.0f));
					Womb::Push("♥ 今日は危険日 ♥", "……今日は、危ない日なのに", Womb::Col(255, 110, 170, 1.0f));
				} else if (!front) {
					Notify("……後ろなら、孕む心配はない");
				}
				Log("condom: {:08X} took it off, raw from here", id);
			});
		}
		void RawKey()
		{
			if (g_men.empty()) return;
			auto him = RE::TESForm::LookupByID<RE::Actor>(g_men.front());
			if (!him || !WornCondom(him)) return;
			TakeOff(him, g_askUntil > 0.0f && g_watched <= g_askUntil ? 0 : 1);
		}
		void Answer(bool a_yes)  // her answer to his asking
		{
			g_askingNow = false;
			if (g_men.empty()) return;
			auto him = RE::TESForm::LookupByID<RE::Actor>(g_men.front());
			if (!him) return;
			if (g_rawAsk.exchange(false)) {  // 0.18.54: he asked to go in bare
				g_askUntil = -1.0f;
				const std::string name = him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
				if (a_yes) {
					g_raw = true;
					Body::g_rawWho = him->GetFormID();
					if (g_her >= std::max(1, g_settings.spankClimaxes)) g_spankRawWho = him->GetFormID(), g_spankRawAt = DaysNow(), g_spankScene = Body::g_sceneNo.load(), g_spankSeeded = false;
					Blush(40.0f);
					Notify("「……うん。……そのまま、奥まで来て」");
					Later(1.5f, [name] { Notify(name + "「……ああ。全部、奥に注いでやる」"); });
					Later(2.5f, [] { QuickPickIdx(7); });
				} else {
					Notify("「……だめ。それだけは」");
					if (BestCondom()) {
						Later(1.2f, [] { Notify("「……せめて、これを着けて」"); });
						Later(2.0f, [id = him->GetFormID()] { if (auto h = RE::TESForm::LookupByID<RE::Actor>(id)) PutOn(h); });
					} else {
						Later(1.5f, [name] { Notify(name + "「……ちっ。わかったよ」"); });
					}
				}
				return;
			}
			if (a_yes) {
				TakeOff(him, 0);
				return;
			}
			g_askUntil = -1.0f;
			Notify(std::string(him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼") + "「……わかった。このままでいい」");
		}
		void SelfOff()
		{
			if (g_men.empty()) return;
			if (auto him = RE::TESForm::LookupByID<RE::Actor>(g_men.front())) TakeOff(him, 2);
		}
		void Watch(std::uint32_t a_gen)
		{
			Later(2.0f, [a_gen] {
				if (a_gen != g_gen) return;
				Watch(a_gen);
				if (!g_men.empty()) {  // 0.18.53: what her belt leaves open is all he gets
					static float s_warpAt = 0.0f;
					const int bk = Rear::Belt();
					const auto a2 = Stud::g_act.load();
					{  // 0.18.53: the chronicle - each kind of touch, first time ever and once per scene
						static std::uint32_t s_gen = 0, s_done = 0;
						if (s_gen != a_gen) s_gen = a_gen, s_done = 0;
						const RE::FormID hid = g_men.front();
						const std::uint32_t fresh = a2 & ~s_done;
						s_done |= a2;
						Night::Act(a2);  // 0.18.57
						static const std::uint8_t kT[] = { Chron::kHand, Chron::kOral, Chron::kBreast, Chron::kThigh, Chron::kFront, Chron::kAnal };
						for (int b = 0; b < 6; ++b) {
							if (!(fresh & (1u << b))) continue;
							Chron::First(hid, kT[b]);
							if (auto c = Chron::C(hid)) {
								if (b == 4) ++c->front;
								else if (b == 5) ++c->anal;
								else if (b == 1) ++c->oral;
								else if (b == 2) ++c->breast;
							}
						}
						if (bk) Chron::First(hid, Chron::kBelt);
					}
					if (bk && (a2 & Stud::kVag) && RealSeconds() > s_warpAt) {
						s_warpAt = RealSeconds() + 8.0f;
						Notify(bk == 1 ? "……前は鍵で閉ざされている。彼の手が、後ろへ回る" : "……前も後ろも、鍵で閉ざされている");
						QuickPickIdx(bk == 1 ? 8 : 6);
					} else if (bk == 2 && (a2 & Stud::kAnal) && RealSeconds() > s_warpAt) {
						s_warpAt = RealSeconds() + 8.0f;
						Notify("……後ろも鍵がかかっている。彼は太ももで我慢するしかない");
						QuickPickIdx(6);
					}
				}
				if (!g_settings.manTraits || g_men.empty()) return;
				auto him = RE::TESForm::LookupByID<RE::Actor>(g_men.front());
				if (!him) return;
				const auto p = Stud::Of(him);
				const std::uint32_t act = Stud::g_act.load();
				bool weak = false, strong = false;
				int  hit = -1;
				for (int k = 0; k < 6; ++k) {
					if (!(act & (1u << k))) continue;
					if (k == p.weak || k == p.weak2) weak = true, hit = k;
					else if (k == p.strong) strong = true;
				}
				const float pace = std::clamp(g_settings.manPace, 0.1f, 1.5f) * p.endure;
				float m = act == 0 ? pace * 0.25f : weak ? pace * 1.9f : strong ? pace * 0.45f : pace;
				const bool sheathed = WearsCondom(him);
				if (sheathed) m *= 0.85f;  // through the rubber he feels a little less
				else if (g_raw) m *= 1.3f;  // and bare, after it, much more
				if ((act & Stud::kAnal) && !(act & Stud::kVag)) m *= 1.15f;  // behind, she is tight
				if ((act & Stud::kAnal) && Rear::g_openUntil > RealSeconds()) m *= 1.25f;  // 0.18.53: opened by the plug, he can't hold back
				CallStatic("OActor", "SetExcitementMultiplier", nullptr, him, m);
				if (act & (Stud::kVag | Stud::kAnal)) Stud::Flag(him->GetFormID(), 4);  // 0.18.52: he has really been inside her
				if ((act & (Stud::kVag | Stud::kAnal)) && !sheathed) {  // 0.18.54: he is in her bare - into her book, once per scene
					static std::uint32_t s_gen = 0;
					static RE::FormID    s_who = 0;
					if (s_gen != a_gen || s_who != him->GetFormID()) {
						s_gen = a_gen, s_who = him->GetFormID();
						const bool first = Chron::Count(him->GetFormID(), Chron::kRaw) == 0;
						Chron::Add(him->GetFormID(), Chron::kRaw);
						Night::Raw();
						Kept::OnRaw(him->GetFormID());
						Bare::Enter(him, first);
					}
					Bare::During(him);
				} else {
					Bare::g_inSince = -1.0f;
				}
				for (int k = 0; k < 6; ++k)  // 0.18.53: what they have done together, for the marks in her book
					if (act & (1u << k)) Stud::Flag(him->GetFormID(), static_cast<std::uint16_t>(1u << (8 + k)));
				if (sheathed && (act & (Stud::kVag | Stud::kAnal))) Stud::Flag(him->GetFormID(), static_cast<std::uint16_t>(1u << 15));
				if (g_settings.autoCondom && !g_condomTried && !sheathed && !g_raw && (act & (Stud::kVag | Stud::kAnal)) && Body::g_rawWho.load() != him->GetFormID() && BestCondom()) {
					g_condomTried = true;
					PutOn(him);
				}
				{  // 0.18.54: the oil he finds on her
					static std::uint32_t s_gen = 0, s_told = 0;
					if (s_gen != a_gen) s_gen = a_gen, s_told = 0;
					Oil::Touch(him, act, s_told, (act & (Stud::kVag | Stud::kAnal)) && !sheathed);
				}
				g_sheathedNow = sheathed;
				g_condomAtHand = !sheathed && BestCondom() != nullptr;
				if (g_askUntil > 0.0f && g_watched > g_askUntil && !g_raw) {
					g_askUntil = -1.0f;
					g_askingNow = false;
					g_rawAsk = false;
					Notify(std::string(him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼") + "「……わかった。このままでいい」");
				}
				g_watched += 2.0f;
				if ((g_settings.autoSpank || Kept::PunishNow()) && SpankFlow::LoopNow() && g_watched >= g_nextSpank) {  // 0.18.54: he spanks her (0.18.60: only while the scene shows it)
					static std::mt19937 srng{ std::random_device{}() };
					g_nextSpank = g_watched + (Kept::PunishNow() ? static_cast<float>(2 + srng() % 3) : static_cast<float>(4 + srng() % 7));
					++g_slaps;
					auto pc = RE::PlayerCharacter::GetSingleton();
					Spank::Hit(Spank::kButt, 0.09f);
					++Body::g_rec.spanked;
					Body::Grow(Body::g_rec.sensHip, 0.8f);
					Sfx::Spawn(srng() & 1 ? L"pashin.png" : L"pechin.png", Sfx::kButt, 1);
					Video::Wav((std::filesystem::current_path() / L"Data" / L"Sound" / L"fx" / L"BFHeredity" / L"Spank" / std::format(L"slap{}.wav", 1 + srng() % 4)).wstring());
					Voice(pc, Heat::kHot);
					Blush(6.0f);
					const float add = 5.0f + 9.0f * std::clamp(Body::g_rec.sensHip / 100.0f, 0.0f, 1.0f) + std::min(6.0f, g_slaps * 0.4f);
					CallStatic("OActor", "ModifyExcitement", nullptr, pc, add, false);
					const std::string nm = him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
					static const char* kHim[] = { "「いい声で鳴くな」", "「叩くたびに、締まるぞ」", "「もう真っ赤だ……まだ欲しいのか？」", "「ほら、もっと鳴け」" };
					static const char* kHer[] = { "「ひぁっ……！」", "「んあっ……！　だめ、そこ……っ」", "「ああっ……！　お尻、熱い……っ」", "「ひんっ……！　もっと……っ」" };
					if (g_slaps % 3 == 1) Notify(kHer[srng() % 4]);
					else if (g_slaps % 5 == 0) Notify(nm + kHim[srng() % 4]);
				}
				const std::string name = him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
				if (act != g_lastAct) {
					g_lastAct = act;
					g_actSince = g_watched;
					g_actStuckTold = false;
					static std::mt19937 rng{ std::random_device{}() };
					if (weak) {
						static const char* kW[] = { "「……っ、そこは……！」", "「くっ……それは、まずい……」", "「待て、そこは……っ」" };
						Notify(name + kW[rng() % 3]);
						const bool fresh = !(Stud::Find(him->GetFormID(), false) && (Stud::Find(him->GetFormID(), false)->mask & (1u << hit)));
						Stud::Learn(him->GetFormID(), hit, -1);
						if (fresh) Notify(std::format("……彼は「{}」が弱いみたい", Stud::kActName[hit]));
						Blush(8.0f);
					} else if (strong) {
						static const char* kS[] = { "……まだ、余裕そうだ", "……彼は涼しい顔をしている", "……これは、効いていない" };
						Notify(kS[rng() % 3]);
					}
				}
				if (!g_tierTold && g_watched >= 30.0f) {
					g_tierTold = true;
					Stud::Learn(him->GetFormID(), -1, p.tier);
					if (p.tier >= 2) Notify(p.tier == 3 ? "……この人、まったく果てる気配がない" : "……この人、なかなか果てない");
					else if (p.tier == 0) Notify("……この人、もう息が荒い");
				}
				// the edge: is he close while she gives him nothing?
				const RE::FormID id = him->GetFormID();
				const bool askable = g_settings.condomAsk && sheathed && !g_asked && !g_raw && p.tier >= 2 && g_watched >= 150.0f;
				const bool outside = act != 0 && !(act & (Stud::kVag | Stud::kAnal)) && !g_actStuckTold && g_watched - g_actSince >= 90.0f;
				CallStatic("OActor", "GetExcitement", [id, act, askable, outside, sheathedNow = sheathed](const RE::BSScript::Variable& v) {
					const float ex = v.IsFloat() ? v.GetFloat() : (v.IsInt() ? static_cast<float>(v.GetSInt()) : 0.0f);
					// 0.18.54: a long while the same way, outside her, and he is nowhere near: she thinks of something else
					if (outside && ex < 50.0f && !g_askingNow.load() && !g_actStuckTold) {
						g_actStuckTold = true;
						static std::mt19937 rng{ std::random_device{}() };
						static const char* kT[] = { "……これじゃ、いけないみたい。別のやり方を……", "……彼、まだ全然。……違うことをしてあげようかな", "……このままじゃ、終わらない。どうしよう……" };
						Notify(kT[rng() % 3]);
						QuickOpen();
					}
					if (askable && ex < 60.0f && !g_asked) {
						g_asked = true;
						g_askUntil = g_watched + 12.0f;
						g_askingNow = true;
						auto him = RE::TESForm::LookupByID<RE::Actor>(id);
						const std::string name = him && him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
						Notify(name + "「……なあ。これ、外してもいいか？」");
						QuickOpen();
					}
					// 0.18.52: he won't come through the rubber however long it goes on: the thought crosses her mind
					if (sheathedNow && !g_raw && !g_stuckTold && !g_askingNow.load() && g_watched >= 200.0f && ex < 55.0f) {
						g_stuckTold = true;
						Notify("……なかなか果てない。いっそ、自分で外してしまえば……");
						QuickOpen();
					}
					if (ex >= 85.0f && act == 0) {
						g_edge += 2.0f;
						if (!g_edgeTold) {
							g_edgeTold = true;
							Notify("……寸前で、手を止めた。彼の息が荒い");
						}
					}
				}, him);
			});
		}
		void Free()
		{
			if (!g_held) {
				return;
			}
			g_held = false;
			for (auto id : g_men) {
				if (auto a = RE::TESForm::LookupByID<RE::Actor>(id)) {
					CallStatic("OActor", "PermitClimax", nullptr, a);
				}
			}
			CallStatic("OActor", "SetExcitementMultiplier", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), 1.0f);
			Log("ladies first: released after {} climax(es)", g_her);
		}
		void Start()
		{
			LoadSettings(false);
			g_men.clear();
			g_her = 0;
			g_held = g_settings.ladiesFirst || g_settings.autoSpank;
			g_nextSpank = 6.0f;
			g_slaps = 0;
			g_rawAsk = false;
			const auto gen = ++g_gen;
			g_lastAct = 0xFFFFFFFFu;
			g_edge = 0.0f;
			g_edgeTold = g_tierTold = false;
			g_watched = 0.0f;
			Watch(gen);
			Stud::g_conquer = 1.0f;
			g_autoCid = 0;
			g_condomTried = g_raw = g_asked = g_busyPause = g_stuckTold = g_actStuckTold = false;
			g_actSince = 0.0f;
			g_condomAtHand = false;
			g_askingNow = false;
			g_sheathedNow = false;
			g_askUntil = -1.0f;
			Rear::g_scene = true;
			if (Rear::Belt()) Rear::g_r.beltScenes += 1.0f;
			Rear::g_openUntil = 0.0f;
			Later(15.0f, [gen] { if (gen == g_gen) RearPull::Notice(); });  // 0.18.53: he finds the plug
			for (int i = 0; i < 4; ++i) {
				Later(0.8f + 0.2f * i, [i, gen] {
					CallStatic("OThread", "GetActor", [gen](const RE::BSScript::Variable& v) {
						auto f = AsForm(v);
						auto a = f ? f->As<RE::Actor>() : nullptr;
						if (!a || a->IsPlayerRef()) {
							return;
						}
						auto base = a->GetActorBase();
						if (!base || base->IsFemale()) {
							return;
						}
						const RE::FormID id = a->GetFormID();
						SKSE::GetTaskInterface()->AddTask([id, gen] {
							auto him = RE::TESForm::LookupByID<RE::Actor>(id);
							if (!him || gen != g_gen || std::find(g_men.begin(), g_men.end(), id) != g_men.end()) {
								return;
							}
							g_men.push_back(id);
							Night::Man(id);  // 0.18.57
							Chron::First(id, Chron::kMeet);  // 0.18.53
							if (auto c = Chron::C(id)) ++c->scenes;
							if (g_men.size() == 1) {
								Allure::SceneHim(him);
							}
							const float pace = std::clamp(g_settings.manPace, 0.1f, 1.5f);
							CallStatic("OActor", "SetExcitementMultiplier", nullptr, him, pace);
							if (g_held) {
								CallStatic("OActor", "StallClimax", nullptr, him);
								CallStatic("OActor", "SetExcitementMultiplier", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), 1.35f);
							}
							Log("man pace {:.2f} on {:08X} (hold {})", pace, id, g_held);
						});
					}, static_cast<std::int32_t>(0), static_cast<std::int32_t>(i));
				});
			}
			Later(240.0f, [gen] {
				if (gen == g_gen) Free();
			});
		}
		void AskRaw()  // 0.18.54: after she has come again and again, he wants her bare
		{
			if (g_men.empty() || g_raw || g_askingNow.load() || Rear::Belt()) return;
			auto him = RE::TESForm::LookupByID<RE::Actor>(g_men.front());
			if (!him) return;
			const std::string name = him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
			if (WearsCondom(him)) {
				g_asked = true;
				g_askUntil = g_watched + 14.0f;
				g_askingNow = true;
				Notify(name + "「……なあ、もう我慢できない。これ、外して……そのままで、いいか？」");
			} else {
				if ((Stud::g_act.load() & Stud::kVag) && Body::g_rawWho.load() == him->GetFormID()) return;  // already bare inside her
				g_rawAsk = true;
				g_askUntil = g_watched + 14.0f;
				g_askingNow = true;
				Notify(name + "「……生で、入れさせてくれ。このまま、奥に」");
			}
			QuickOpen();
		}
		void Climax()
		{
			++g_her;
			const int need = std::max(g_settings.ladiesFirst ? std::max(1, g_settings.ladiesCount) : 0, g_settings.autoSpank ? std::max(1, g_settings.spankClimaxes) : 0);
			if (g_settings.autoSpank && !g_men.empty()) {
				static const char* kHer[] = { "……っ、あ、ああっ……！　また……っ", "……だめ、もう……イったのに……っ", "……とまらない……叩かれるたび、また……っ" };
				if (g_her >= 2 && Body::g_rec.spanked > 0 && g_slaps > 0) Notify(kHer[std::min(g_her - 2, 2)]);
				if (g_her == std::max(1, g_settings.spankClimaxes)) {  // her body gives an egg; and he knows it
					Later(1.5f, [] {
						AphOvulationRoll(1.0f, "spanked to climax again and again");
						Notify("……イきすぎて、奥で何かがほどけた。下腹が、きゅうっと疼く");
						Blush(40.0f);
					});
					Later(4.5f, [] { AskRaw(); });
				}
			}
			if (g_her >= std::max(1, need)) {
				Free();
			}
		}
		void End()
		{
			Rear::g_scene = false;
			if (!g_men.empty()) {  // 0.18.54: 身請け - his nights counted; or his offer
				const RE::FormID hid = g_men.front();
				if (Arena::IsNightHim(hid)) Arena::OnSceneEnd(hid);
				if (Kept::IsHim(hid)) Kept::OnSceneEnd(hid);
				else Later(8.0f, [hid] { Kept::Offer(hid); });
			}
			if (!g_men.empty()) {  // 0.18.53: his portrait for the book, the first time
				const RE::FormID hid = g_men.front();
				if (!std::filesystem::exists(Book::ManFace(hid)))
					Later(8.0f, [hid] { if (!Rear::g_scene) Book::ShootFace(hid, Book::ManFace(hid), false); });
			}
			if (g_settings.manTraits && !g_men.empty()) {  // 0.18.51: how she won him decides how rich his seed is
				if (auto him = RE::TESForm::LookupByID<RE::Actor>(g_men.front())) {
					const auto  p = Stud::Of(him);
					static constexpr float kBonus[] = { 1.0f, 1.1f, 1.3f, 1.6f };
					const float c = kBonus[p.tier] + std::min(0.5f, g_edge / 120.0f);
					Stud::g_conquer = c;
					if (c >= 1.05f) Notify(std::format("……{}を果てさせた（{}{}）。種が濃くなる", him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼", Stud::TierName(p.tier), g_edge >= 4.0f ? std::format("・焦らし {:.0f}秒", g_edge) : std::string()));
					Log("man: {:08X} tier {} edge {:.0f}s -> x{:.2f}", him->GetFormID(), p.tier, g_edge, c);
				}
			}
			if (const RE::FormID cid = std::exchange(g_autoCid, 0); cid && !g_men.empty()) {  // 0.18.52: afterwards he takes it off (what is in it goes to her bottle)
				if (g_assistCondom == cid) g_assistCondom = 0;
				const RE::FormID id = g_men.front();
				Later(4.0f, [id, cid] {
					auto him = RE::TESForm::LookupByID<RE::Actor>(id);
					auto c = RE::TESForm::LookupByID(cid);
					if (him && c && WearsCondom(him)) CallMethod(him, "Actor", "UnequipItem", nullptr, c, false, true);
				});
			}
			g_condomTried = g_raw = g_asked = g_busyPause = g_stuckTold = g_actStuckTold = false;
			g_actSince = 0.0f;
			g_condomAtHand = false;
			g_askingNow = false;
			g_sheathedNow = false;
			g_askUntil = -1.0f;
			g_lastAct = 0xFFFFFFFFu;
			g_edge = 0.0f;
			g_edgeTold = g_tierTold = false;
			g_watched = 0.0f;
			++g_gen;
			Free();
			for (auto id : g_men) {
				if (auto a = RE::TESForm::LookupByID<RE::Actor>(id)) {
					CallStatic("OActor", "SetExcitementMultiplier", nullptr, a, 1.0f);
				}
			}
			g_men.clear();
		}
	}

	// 0.18.52: a quick menu in her OStim scene: one key opens it, a number picks what she does to him next, and the scene
	// jumps there with the same two (no hunting through OStim's menus). Going in front still stops for the condom.
	// 0.18.52: a menu in her OStim scene. One key (mouse button 4 by default) opens a small panel at the right: what she does
	// to him next (the scene jumps there with the same two, no hunting through OStim's menus), and while he wears a condom,
	// having it off. Mouse, or ↑↓ Enter, Esc closes. While it is open it has the input, so nothing reaches the game. It
	// opens by itself when he asks to take the condom off, or when he won't finish through it.
	void QuickPickRear();

	// 0.18.53: the plug she came in with. He notices it a little into the scene; he pulls it out (or she does), and what is
	// left is open - he wants in there, and the scene moves behind on its own.
	namespace RearPull
	{
		RE::TESObjectARMO* WornPlug()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return nullptr;
			auto inv = pc->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
			for (auto& [obj, data] : inv) {
				if (data.second && data.second->IsWorn() && Rear::IsPlug(obj)) return obj->As<RE::TESObjectARMO>();
			}
			return nullptr;
		}
		void Notice()
		{
			static std::mt19937 rng{ std::random_device{}() };
			if (Ladies::g_men.empty()) return;
			const std::string name = Rear::HisName(Ladies::g_men.front());
			if (const int bk = Rear::Belt()) {
				static const char* kO[] = { "「……前は鍵がかかってるのか。なら、こっちだな」", "「貞操帯か。……後ろは開けてあるんだな」", "「誰に鍵を預けた？　……まあいい、後ろを使わせてもらう」" };
				static const char* kC[] = { "「……全部閉じてるのか。じゃあ、口で頼む」", "「前も後ろも鍵付きか……太ももで挟め」", "「焦らしやがって。……その胸で慰めてもらおうか」" };
				Notify(name + (bk == 1 ? kO[rng() % 3] : kC[rng() % 3]));
				Blush(20.0f);
				Face(13, 50, 20);
			}
			if (!WornPlug()) return;
			static const char* kL[] = { "「……ん？　尻に何か入れてるな」", "「栓なんかして……誰のために開けておいたんだ？」", "「こんなものを咥えたまま、俺のところに来たのか」" };
			Notify(name + kL[rng() % 3]);
			if (Rear::g_r.ml >= 0.5f) Notify(name + "「……中に、溜めてるのか。誰のをだ」");
			Blush(20.0f);
			Face(13, 50, 20);
			Notify("（行為メニューで「栓を抜いてもらう」「自分で栓を抜く」）");
		}
		void Pull(bool a_byHim)
		{
			auto arm = WornPlug();
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!arm || !pc) return;
			RE::Actor* him = Ladies::g_men.empty() ? nullptr : RE::TESForm::LookupByID<RE::Actor>(Ladies::g_men.front());
			const std::string name = Ladies::g_men.empty() ? std::string("彼") : Rear::HisName(Ladies::g_men.front());
			static std::mt19937 rng{ std::random_device{}() };
			if (!Ladies::g_men.empty()) Chron::First(Ladies::g_men.front(), Chron::kPlug);
			if (a_byHim) {
				static const char* kH[] = { "「……抜くぞ。力を抜け」", "「ゆっくり抜いてやる。……ほら」", "「自分で入れたんだろう？　なら、俺が抜いてやる」" };
				Notify(name + kH[rng() % 3]);
			} else {
				Notify("「……見てて。自分で、抜くから……っ」");
			}
			Face(13, 70, 20);
			Later(1.4f, [arm, a_byHim, name] {
				auto pc = RE::PlayerCharacter::GetSingleton();
				Rear::g_pulling = true;
				CallMethod(static_cast<RE::Actor*>(pc), "Actor", "UnequipItem", nullptr, static_cast<RE::TESForm*>(arm), false, true);
				Later(0.3f, [name] {
					Rear::g_pulling = false;
					static std::mt19937 rng{ std::random_device{}() };
					const float ml = Rear::g_r.ml;
					const float hrs = Rear::g_r.plugSince >= 0.0f ? std::max(0.0f, (GameDays() - Rear::g_r.plugSince) * 24.0f) : 0.0f;
					Blush(35.0f);
					if (ml >= 0.5f) {  // what she was carrying runs out in front of him
						Rear::g_r.maxHours = std::max(Rear::g_r.maxHours, hrs);
						if (hrs >= 0.5f) ++Rear::g_r.times;
						Rear::g_owner = Rear::g_r.owner;
						Rear::g_hours = hrs;
						Rear::g_ml = ml;
						Rear::g_r.ml = 0.0f;
						Rear::g_r.plugSince = -1.0f;
						Rear::Effect(std::clamp(ml / 30.0f + hrs / 8.0f, 0.3f, 1.6f), true);
					}
					Womb::Pop("開", "♥", Womb::Col(255, 150, 200, 1.0f));
					static const char* kT[] = { "♥ ちゅぽっ ♥", "♥ くぱぁ…… ♥", "♥ ぽっかり ♥" };
					Womb::Push(kT[rng() % 3], "……栓の抜けた跡が、ひくつきながら開いたまま閉じない", Womb::Col(255, 120, 180, 1.0f));
					Later(2.0f, [name] {
						static std::mt19937 rng{ std::random_device{}() };
						static const char* kH[] = { "「……開いたままだ。入れてくれって言ってるようなもんだな」", "「ひくついてるぞ。……もう待てない」", "「こんなに開けて……ここに欲しいんだろう？」" };
						Notify(name + kH[rng() % 3]);
						Rear::g_openUntil = RealSeconds() + 180.0f;
						if (!Ladies::g_men.empty()) {
							if (auto him = RE::TESForm::LookupByID<RE::Actor>(Ladies::g_men.front())) {
								CallStatic("OActor", "ModifyExcitement", nullptr, him, 15.0f, false);
							}
						}
						Later(2.0f, [] { QuickPickRear(); });  // he takes her from behind
					});
				});
			});
			(void)him;
		}
	}

	namespace Quick
	{
		struct Item { const char* label; const char* action; };
		inline const Item kItems[] = { { "胸を触らせる", "gropingbreast" }, { "胸を吸わせる", "suckingnipple" }, { "お尻を叩かせる", "spanking" },
			{ "手で", "handjob" }, { "口で", "blowjob" }, { "胸で挟む", "boobjob" }, { "太ももで（素股）", "thighjob" }, { "本番", "vaginalsex" },
			{ "お尻に", "analsex" } };
		std::atomic<bool>* g_win = nullptr;
		int                g_sel = 0;
		void Pick(int a_i)
		{
			if (a_i < 0 || a_i >= static_cast<int>(std::size(kItems)) || Ladies::g_men.empty()) return;
			auto him = RE::TESForm::LookupByID<RE::Actor>(Ladies::g_men.front());
			if (!him) return;
			const std::string label = kItems[a_i].label;
			if (std::string_view(kItems[a_i].action) == "spanking" && SpankFlow::Begin(him->GetFormID(), false, "vaginalsex", false)) return;  // 0.18.60
			std::vector<RE::Actor*> actors{ him, RE::PlayerCharacter::GetSingleton() };
			CallStatic("OLibrary", "GetRandomSceneWithAction", [label](const RE::BSScript::Variable& r) {
				const std::string sc = r.IsString() ? std::string(r.GetString()) : std::string();
				if (sc.empty()) {
					Notify("……「" + label + "」の体位が見つからない");
					return;
				}
				CallStatic("OThread", "WarpTo", nullptr, static_cast<std::int32_t>(0), sc, false);
				Log("quick: {} -> {}", label, sc);
			}, actors, std::string(kItems[a_i].action));
		}
		void Close() { if (g_win) g_win->store(false); }
		void Open()
		{
			if (g_win && !Ladies::g_men.empty()) {
				g_sel = 0;
				g_win->store(true);
			}
		}
		// input thread: the one key that opens or closes it (keyboard code, or mouse 256+)
		bool Key(std::uint32_t a_code)
		{
			if (g_settings.actKey == 0 || a_code != g_settings.actKey || !g_win) return false;
			if (Arena::Fighting()) return Arena::GiveUp();  // 0.18.56: in a contract bout the key yields
			if (g_win->load()) {
				Close();
				return true;
			}
			if (Ladies::g_men.empty()) return false;
			SKSE::GetTaskInterface()->AddTask([] { Open(); });
			return true;
		}
		void __stdcall Render()
		{
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			const float s = vp.y / 1080.0f;
			const bool  asking = Ladies::g_askingNow.load(), sheathed = Ladies::g_sheathedNow.load();
			struct Row { std::string t; int kind; int i; };  // kind 0 act, 1 she has him take it off, 2 she takes it off, 3 yes, 4 no
			std::vector<Row> rows;
			if (asking) {
				const bool bare = Ladies::g_rawAsk.load();
				rows.push_back({ bare ? "「……いいよ。生で、来て」" : "「外していい」", 3, 0 });
				rows.push_back({ bare ? "「だめ。それだけは」" : "「だめ。このまま」", 4, 0 });
			}
			const int bk = Rear::g_beltNow.load();
			for (int i = 0; i < static_cast<int>(std::size(kItems)); ++i) {
				if (bk && i == 7) continue;        // the belt locks the front
				if (bk == 2 && i == 8) continue;   // and this one behind too
				rows.push_back({ kItems[i].label, 0, i });
			}
			if (!asking && RearPull::WornPlug()) {
				rows.push_back({ "栓を抜いてもらう", 5, 0 });
				rows.push_back({ "自分で栓を抜く", 6, 0 });
			}
			if (!sheathed && !asking && Ladies::g_condomAtHand.load()) rows.push_back({ "避妊具を着けさせる", 7, 0 });  // 0.18.54
			if (sheathed && !asking) {
				rows.push_back({ "避妊具を外させる", 1, 0 });
				rows.push_back({ "自分で避妊具を外す", 2, 0 });
			}
			const float rowH = 38.0f * s, w = 330.0f * s, head = 46.0f * s;
			const float h = head + rowH * static_cast<float>(rows.size()) + 14.0f * s;
			const KKMenu::ImVec2 pos{ vp.x - w - 24.0f * s, std::max(10.0f, vp.y * 0.5f - h * 0.5f) };
			KKMenu::SetNextWindowPos(pos);
			KKMenu::SetNextWindowSize(KKMenu::ImVec2{ w, h });
			if (!KKMenu::BeginFlags("##BFH_Act", 431)) {
				KKMenu::End();
				return;
			}
			auto       dl = KKMenu::WindowDrawList();
			const auto mouse = KKMenu::MousePos();
			const bool click = KKMenu::MouseClicked();
			KKMenu::AddRectFilled(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(30, 8, 22, 0.9f));
			KKMenu::AddRect(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(255, 140, 190, 0.95f), 2.0f * s);
			KKMenu::AddText(dl, 21.0f * s, KKMenu::ImVec2{ pos.x + 16.0f * s, pos.y + 12.0f * s }, Womb::Col(255, 200, 225, 1.0f), asking ? (Ladies::g_rawAsk.load() ? "♥ 生でしたい、と言われた" : "♥ 外していいか、と聞かれた") : "♥ 次は……");
			const int n = static_cast<int>(rows.size());
			g_sel = std::clamp(g_sel, 0, n - 1);
			if (KKMenu::KeyPressed(516)) g_sel = (g_sel + 1) % n;      // ↓
			if (KKMenu::KeyPressed(515)) g_sel = (g_sel + n - 1) % n;  // ↑
			int chosen = -1;
			for (int r = 0; r < n; ++r) {
				const float y = pos.y + head + rowH * static_cast<float>(r);
				const bool  hov = mouse.x >= pos.x && mouse.x <= pos.x + w && mouse.y >= y && mouse.y < y + rowH;
				if (hov) g_sel = r;
				if (r == g_sel) KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ pos.x + 6.0f * s, y + 2.0f * s }, KKMenu::ImVec2{ pos.x + w - 6.0f * s, y + rowH - 2.0f * s }, Womb::Col(226, 84, 146, 0.85f));
				KKMenu::AddText(dl, 22.0f * s, KKMenu::ImVec2{ pos.x + 20.0f * s, y + 7.0f * s }, rows[r].kind != 0 ? Womb::Col(255, 215, 150, 1.0f) : Womb::Col(255, 245, 250, 1.0f), rows[r].t.c_str());
				if (hov && click) chosen = r;
			}
			if (KKMenu::KeyPressed(525) || KKMenu::KeyPressed(615)) chosen = g_sel;  // Enter / keypad Enter
			const bool esc = KKMenu::KeyPressed(526);
			KKMenu::End();
			if (esc) Close();
			if (chosen >= 0) {
				const Row row = rows[chosen];
				Close();
				SKSE::GetTaskInterface()->AddTask([row] {
					switch (row.kind) {
					case 0: Pick(row.i); break;
					case 1: Ladies::RawKey(); break;
					case 2: Ladies::SelfOff(); break;
					case 3: Ladies::Answer(true); break;
					case 4: Ladies::Answer(false); break;
					case 5: RearPull::Pull(true); break;
					case 6: RearPull::Pull(false); break;
					case 7:  // 0.18.54: whenever she likes, she has him put one on (again, after it came off)
						if (!Ladies::g_men.empty()) {
							if (auto him = RE::TESForm::LookupByID<RE::Actor>(Ladies::g_men.front())) {
								Ladies::g_condomTried = true;
								Ladies::g_raw = false;
								Ladies::PutOn(him);
							}
						}
						break;
					default: break;
					}
				});
			}
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
	}


	// ------------------------------------------------------------------ 0.18.54: Toys & Love's arm animations, through GPMA
	// GP Offset Movement Animation plays GPMAOffsetAnimation.hkx over her walk (event OffsetGPMA / OffsetGPMAStop); our OAR folders
	// (BFH_Toys) swap that file for one of Toys & Love's by her rank in BFH_ToysAnimFaction: 1-3 fondle, 4-5 touch herself,
	// 6-8 slap and fondle. She keeps walking while her hands are busy.
	namespace Toys
	{
		std::uint32_t g_gen = 0;
		bool          g_on = false;
		RE::TESFaction* Fac() { return RE::TESForm::LookupByID<RE::TESFaction>(Own(0xF2C)); }
		void Stop()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			++g_gen;
			if (!g_on || !pc) return;
			g_on = false;
			CallStatic("Debug", "SendAnimationEvent", nullptr, static_cast<RE::TESObjectREFR*>(pc), std::string("OffsetGPMAStop"));
			if (auto f = Fac()) CallMethod(pc, "Actor", "SetFactionRank", nullptr, f, static_cast<std::int32_t>(0));
		}
		void Play(int a_rank, float a_seconds)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto f = Fac();
			if (!pc || !f) return;
			const auto gen = ++g_gen;
			if (!pc->IsInFaction(f)) CallMethod(pc, "Actor", "AddToFaction", nullptr, f);
			CallMethod(pc, "Actor", "SetFactionRank", nullptr, f, static_cast<std::int32_t>(a_rank));
			pc->SetGraphVariableInt("iGPMAOffsetType", 0);  // both arms and the upper body
			Later(0.3f, [gen] {
				if (gen != g_gen) return;
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (g_on) CallStatic("Debug", "SendAnimationEvent", nullptr, static_cast<RE::TESObjectREFR*>(pc), std::string("OffsetGPMAStop"));
				Later(0.15f, [gen] {
					if (gen != g_gen) return;
					CallStatic("Debug", "SendAnimationEvent", nullptr, static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton()), std::string("OffsetGPMA"));
					g_on = true;
				});
			});
			if (a_seconds > 0.0f) Later(a_seconds, [gen] { if (gen == g_gen) Stop(); });
			Log("toys: rank {} for {:.0f}s", a_rank, a_seconds);
		}
	}

	// ------------------------------------------------------------------ 0.18.54: the honey oil, rubbed in where she chooses
	// Front, behind, breasts, bottom, thighs. Each place glistens (a body overlay) and burns for some hours: touched there,
	// she feels it far more, men notice the sheen and the scent, and what they say changes.
	namespace Oil
	{
		enum Spot : int { kFront, kBehind, kBreasts, kBottom, kThighs, kSpots };
		inline const char* kName[] = { "前（秘所）", "後ろ（アナル）", "胸・乳首", "お尻", "太もも" };
		double             g_until[kSpots]{};
		std::atomic<int>   g_mask{ 0 };
		std::atomic<bool>* g_win = nullptr;
		int                g_sel = 0, g_shownMask = -1;
		int Mask()
		{
			const double now = DaysNow();
			int m = 0;
			for (int i = 0; i < kSpots; ++i) if (now < g_until[i]) m |= 1 << i;
			return m;
		}
		bool On(int a_i) { return (Mask() >> a_i) & 1; }
		void Save()
		{
			auto pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
			for (int i = 0; i < kSpots; ++i) CallStatic("StorageUtil", "SetFloatValue", nullptr, pc, std::format("BFH.Oil{}", i), static_cast<float>(g_until[i]));
		}
		void Load()
		{
			auto pc = static_cast<RE::TESForm*>(RE::PlayerCharacter::GetSingleton());
			CallStatic("StorageUtil", "GetIntValue", [](const RE::BSScript::Variable& v) { g_spankBred = v.IsInt() ? v.GetSInt() : 0; }, pc, std::string("BFH.SpankBred"), static_cast<std::int32_t>(0));
			for (int i = 0; i < kSpots; ++i) {
				g_until[i] = 0.0;
				CallStatic("StorageUtil", "GetFloatValue", [i](const RE::BSScript::Variable& v) { g_until[i] = v.IsFloat() ? v.GetFloat() : 0.0; }, pc, std::format("BFH.Oil{}", i), 0.0f);
			}
			g_shownMask = -1;
		}
		void Apply(int a_i)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || a_i < 0 || a_i >= kSpots) return;
			static const int kRank[] = { 4, 5, 1, 6, 4 };  // touch herself, touch herself, fondle, slap and fondle, touch herself
			Toys::Play(kRank[a_i], 7.0f);
			static const char* kDo[] = {
				"指にたっぷり取って、秘所に塗り込む。……ぬるり、と熱が染みていく",
				"指先で、後ろの窄まりにゆっくり塗り込む。……じわじわと、疼きが広がる",
				"両手で胸を包むように塗り広げ、乳首を指先で転がす。……先が、つんと硬くなった",
				"お尻に垂らして、手のひらで丸く塗り広げる。……肌がとろりと光っている",
				"太ももの内側に、上へ上へと塗り込んでいく。……脚の付け根まで、熱い",
			};
			Notify(kDo[a_i]);
			Blush(25.0f);
			Voice(pc, Heat::kMild);
			const double now = DaysNow();
			g_until[a_i] = std::max(g_until[a_i], now) + 4.0 / 24.0;
			switch (a_i) {
			case kFront:
				g_aphUntil = std::max(g_aphUntil, now + 6.0 / 24.0);
				AphOvulationRoll(0.20f, "the honey oil (front)");
				break;
			case kBehind: Rear::g_openUntil = std::max(Rear::g_openUntil, RealSeconds() + 900.0f); break;
			case kBreasts: Body::Grow(Body::g_rec.sensBreast, 3.0f); break;
			case kBottom: Body::Grow(Body::g_rec.sensHip, 3.0f); break;
			default: break;
			}
			Save();
			Spank::OilMask(Mask());
			g_shownMask = Mask();
			Log("oil: rubbed into {} (mask {})", a_i, Mask());
		}
		void Close() { if (g_win) g_win->store(false); }
		void Open()
		{
			if (!g_win) {
				Apply(kFront);
				return;
			}
			g_sel = 0;
			g_win->store(true);
		}
		void Cancel()
		{
			if (auto oil = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(PoolData::kAphOil))) RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(oil, nullptr, 1, nullptr);
		}
		void __stdcall Render()
		{
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			const float s = vp.y / 1080.0f, rowH = 40.0f * s, w = 360.0f * s, head = 50.0f * s;
			const int   n = kSpots + 1;
			const float h = head + rowH * n + 14.0f * s;
			const KKMenu::ImVec2 pos{ vp.x * 0.5f - w * 0.5f, vp.y * 0.5f - h * 0.5f };
			KKMenu::SetNextWindowPos(pos);
			KKMenu::SetNextWindowSize(KKMenu::ImVec2{ w, h });
			if (!KKMenu::BeginFlags("##BFH_Oil", 431)) { KKMenu::End(); return; }
			auto dl = KKMenu::WindowDrawList();
			const auto mouse = KKMenu::MousePos();
			const bool click = KKMenu::MouseClicked();
			KKMenu::AddRectFilled(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(30, 8, 22, 0.92f));
			KKMenu::AddRect(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(255, 140, 190, 0.95f), 2.0f * s);
			SharpText(dl, KKMenu::ImVec2{ pos.x + 16.0f * s, pos.y + 12.0f * s }, 22.0f * s, Womb::Col(255, 200, 225, 1.0f), "♥ 蜜の香油を、どこに塗る？");
			g_sel = std::clamp(g_sel, 0, n - 1);
			if (KKMenu::KeyPressed(516)) g_sel = (g_sel + 1) % n;
			if (KKMenu::KeyPressed(515)) g_sel = (g_sel + n - 1) % n;
			int chosen = -1;
			const int m = Mask();
			for (int r = 0; r < n; ++r) {
				const float y = pos.y + head + rowH * r;
				const bool  hov = mouse.x >= pos.x && mouse.x <= pos.x + w && mouse.y >= y && mouse.y < y + rowH;
				if (hov) g_sel = r;
				if (r == g_sel) KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ pos.x + 6.0f * s, y + 2.0f * s }, KKMenu::ImVec2{ pos.x + w - 6.0f * s, y + rowH - 2.0f * s }, Womb::Col(226, 84, 146, 0.85f));
				const std::string t = r < kSpots ? std::string(kName[r]) + ((m >> r) & 1 ? "　（塗ってある）" : "") : std::string("やめる");
				SharpText(dl, KKMenu::ImVec2{ pos.x + 22.0f * s, y + 8.0f * s }, 22.0f * s, r < kSpots ? Womb::Col(255, 245, 250, 1.0f) : Womb::Col(200, 180, 190, 1.0f), t);
				if (hov && click) chosen = r;
			}
			if (KKMenu::KeyPressed(525) || KKMenu::KeyPressed(615)) chosen = g_sel;
			const bool esc = KKMenu::KeyPressed(526);
			KKMenu::End();
			if (esc) chosen = kSpots;
			if (chosen >= 0) {
				Close();
				SKSE::GetTaskInterface()->AddTask([chosen] { if (chosen < kSpots) Apply(chosen); else Cancel(); });
			}
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
		// every few seconds: the sheen follows the places still oiled; and now and then she or a man passing notices it
		void Tick()
		{
			const int m = Mask();
			g_mask = m;
			if (m != g_shownMask) {
				g_shownMask = m;
				Spank::OilMask(m);
			}
			if (!m) return;
			static float s_next = 0.0f;
			const float now = RealSeconds();
			if (now < s_next) return;
			static std::mt19937 rng{ std::random_device{}() };
			s_next = now + 70.0f + static_cast<float>(rng() % 60);
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || pc->IsInCombat() || !Ladies::g_men.empty()) return;
			// a man close by turns his head
			RE::Actor* nearMan = nullptr;
			if (auto pl = RE::ProcessLists::GetSingleton()) {
				for (auto& h : pl->highActorHandles) {
					auto a = h.get();
					if (!a || a.get() == pc || a->IsDead() || a->IsChild() || a->IsHostileToActor(pc)) continue;
					auto b = a->GetActorBase();
					if (!b || b->GetSex() != RE::SEX::kMale) continue;
					if (a->GetPosition().GetDistance(pc->GetPosition()) < 260.0f) { nearMan = a.get(); break; }
				}
			}
			std::vector<std::string> mine, his;
			if (m & (1 << kFront)) mine.push_back("……塗ったところが、じんじん脈打っている。歩くたびに擦れて……"), his.push_back("「……甘い匂いがするな。どこから匂ってるんだ？」");
			if (m & (1 << kBehind)) mine.push_back("……後ろが、ひくひく疼く。何かで塞いでほしいくらい"), his.push_back("「……歩き方が妙に艶っぽいな」");
			if (m & (1 << kBreasts)) mine.push_back("……胸が火照って、服の内側で先が擦れる"), his.push_back("「……胸元、濡れたみたいに光ってるぞ」");
			if (m & (1 << kBottom)) mine.push_back("……お尻がとろりと熱い。座るのも落ち着かない"), his.push_back("「……その尻、てかてか光ってるな」");
			if (m & (1 << kThighs)) mine.push_back("……太ももの内側が、ぬるぬるして擦れ合う"), his.push_back("「……脚の間、なんか光ってないか？」");
			if (nearMan && rng() % 2 == 0) {
				Notify(std::string(nearMan->GetDisplayFullName() ? nearMan->GetDisplayFullName() : "男") + his[rng() % his.size()]);
				Blush(15.0f);
			} else {
				Notify(mine[rng() % mine.size()]);
				Blush(8.0f);
			}
		}
		// in a scene: what he says when his hands find the oil, once per place
		void Touch(RE::Actor* a_him, std::uint32_t a_act, std::uint32_t& a_told, bool a_bare)
		{
			const int m = g_mask.load();
			if (!a_him) return;
			if (!m) {  // 0.18.54: bare, she feels him far more
				CallStatic("OActor", "SetExcitementMultiplier", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), a_bare ? 1.4f : 1.0f);
				return;
			}
			const std::string name = a_him->GetDisplayFullName() ? a_him->GetDisplayFullName() : "彼";
			struct L { int spot; std::uint32_t act; const char* line; };
			static const L kL[] = {
				{ kFront, Stud::kVag, "「……もうぬるぬるじゃないか。自分で塗ってきたのか？」" },
				{ kFront, Stud::kHand, "「指が、吸い込まれる……何を塗ったんだ」" },
				{ kBehind, Stud::kAnal, "「後ろまで、こんなに……最初から誘ってたのか」" },
				{ kBreasts, Stud::kBreast, "「この胸……甘くて、ぬるぬるだ」" },
				{ kThighs, Stud::kThigh, "「太ももが、ぬるっと滑る……たまらないな」" },
			};
			for (auto& l : kL) {
				const std::uint32_t bit = 1u << (l.spot * 6 + std::countr_zero(l.act));
				if ((m >> l.spot & 1) && (a_act & l.act) && !(a_told & bit)) {
					a_told |= bit;
					Notify(name + l.line);
					Blush(12.0f);
					break;
				}
			}
			// where it was rubbed in, she feels his touch far more
			const bool hot = ((m >> kFront & 1) && (a_act & (Stud::kVag | Stud::kHand))) || ((m >> kBehind & 1) && (a_act & Stud::kAnal)) || ((m >> kBreasts & 1) && (a_act & Stud::kBreast)) ||
			                 ((m >> kThighs & 1) && (a_act & Stud::kThigh));
			CallStatic("OActor", "SetExcitementMultiplier", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), (hot ? 1.6f : 1.0f) * (a_bare ? 1.4f : 1.0f));
		}
	}


	// ------------------------------------------------------------------ 0.18.54: her own hands (the scene key, aimed at no man)
	namespace Self
	{
		std::atomic<bool>* g_win = nullptr;
		int                g_sel = 0, g_kind = -1;  // 0 breasts, 1 slap and fondle, 2 touch herself
		std::uint32_t      g_gen = 0;
		float              g_left = 0.0f;
		inline const char* kRows[] = { "自分で胸を揉む", "胸を叩きながら揉む", "自分で慰める", "やめる" };
		void Stop()
		{
			if (g_kind < 0) return;
			g_kind = -1;
			++g_gen;
			Toys::Stop();
			Notify("……手を止めた。まだ、体が火照っている");
		}
		void Loop(std::uint32_t a_gen)
		{
			Later(2.0f, [a_gen] {
				if (a_gen != g_gen || g_kind < 0) return;
				auto pc = RE::PlayerCharacter::GetSingleton();
				g_left -= 2.0f;
				const bool oiled = Oil::Mask() & (g_kind == 2 ? 1 : 4);
				if (g_kind == 2) Body::Grow(Body::g_rec.sensHip, oiled ? 0.5f : 0.25f);
				else Body::Grow(Body::g_rec.sensBreast, (oiled ? 0.6f : 0.3f) * (g_kind == 1 ? 1.3f : 1.0f));
				Blush(oiled ? 6.0f : 3.0f);
				if (g_kind == 1) Spank::Hit(Spank::kGrope, 0.03f);
				static std::mt19937 rng{ std::random_device{}() };
				if (rng() % 3 == 0) Voice(pc, oiled || g_kind == 2 ? Heat::kMedium : Heat::kMild);
				if (Lact::On() && Lact::Full() > 0.7f && g_kind < 2 && rng() % 4 == 0) Notify("……胸の先から、乳がにじんで指を濡らす");
				if (g_left <= 0.0f) {
					Stop();
					return;
				}
				Loop(a_gen);
			});
		}
		void Start(int a_kind)
		{
			static const int kRank[3][3] = { { 1, 2, 3 }, { 6, 7, 8 }, { 4, 5, 4 } };
			static std::mt19937 rng{ std::random_device{}() };
			g_kind = a_kind;
			g_left = 40.0f;
			const auto gen = ++g_gen;
			Toys::Play(kRank[a_kind][rng() % 3], 0.0f);
			static const char* kSay[] = { "……服の上から、自分の胸に手を当てる。ゆっくり、指を沈めて……", "……ぺち、と自分の胸を叩いて、そのまま揉みしだく", "……人目を気にしながら、手を下へ伸ばす……" };
			Notify(kSay[a_kind]);
			Blush(10.0f);
			Loop(gen);
		}
		void Close() { if (g_win) g_win->store(false); }
		void Open()
		{
			if (g_kind >= 0) {  // pressed again: she stops
				Stop();
				return;
			}
			if (!g_win) return;
			g_sel = 0;
			g_win->store(true);
		}
		void __stdcall Render()
		{
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			const int   n = 4;
			const float s = vp.y / 1080.0f, rowH = 38.0f * s, w = 330.0f * s, head = 50.0f * s, h = head + rowH * n + 14.0f * s;
			const KKMenu::ImVec2 pos{ vp.x - w - 24.0f * s, vp.y * 0.5f - h * 0.5f };
			KKMenu::SetNextWindowPos(pos);
			KKMenu::SetNextWindowSize(KKMenu::ImVec2{ w, h });
			if (!KKMenu::BeginFlags("##BFH_Self", 431)) { KKMenu::End(); return; }
			auto dl = KKMenu::WindowDrawList();
			const auto mouse = KKMenu::MousePos();
			const bool click = KKMenu::MouseClicked();
			KKMenu::AddRectFilled(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(30, 8, 22, 0.92f));
			KKMenu::AddRect(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(255, 140, 190, 0.95f), 2.0f * s);
			SharpText(dl, KKMenu::ImVec2{ pos.x + 16.0f * s, pos.y + 12.0f * s }, 22.0f * s, Womb::Col(255, 200, 225, 1.0f), "♥ ひとりで……");
			if (KKMenu::KeyPressed(516)) g_sel = (g_sel + 1) % n;
			if (KKMenu::KeyPressed(515)) g_sel = (g_sel + n - 1) % n;
			int chosen = -1;
			for (int r = 0; r < n; ++r) {
				const float y = pos.y + head + rowH * r;
				const bool  hov = mouse.x >= pos.x && mouse.x <= pos.x + w && mouse.y >= y && mouse.y < y + rowH;
				if (hov) g_sel = r;
				if (r == g_sel) KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ pos.x + 6.0f * s, y + 2.0f * s }, KKMenu::ImVec2{ pos.x + w - 6.0f * s, y + rowH - 2.0f * s }, Womb::Col(226, 84, 146, 0.85f));
				SharpText(dl, KKMenu::ImVec2{ pos.x + 20.0f * s, y + 7.0f * s }, 21.0f * s, Womb::Col(255, 245, 250, 1.0f), kRows[r]);
				if (hov && click) chosen = r;
			}
			if (KKMenu::KeyPressed(525) || KKMenu::KeyPressed(615)) chosen = g_sel;
			const bool esc = KKMenu::KeyPressed(526);
			KKMenu::End();
			if (esc) chosen = 3;
			if (chosen >= 0) {
				Close();
				if (chosen < 3) SKSE::GetTaskInterface()->AddTask([chosen] { Start(chosen); });
			}
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
	}


	// ------------------------------------------------------------------ 0.18.54: she offers her body, a little at a time
	// "Touch my bottom" starts with his hands, then she asks him to slap, then she wants more; "touch my breasts" goes from his
	// hands to his mouth to her breasts around him. At the end the scene menu opens for what comes next.
	// 0.18.60: 叩いてから種付け. Scenes where he really spanks her are rare, so the spanking is its own part of the scene: she is
	// moved to a scene that shows it (kneeling / standing / over the table), each slap that plays leaves its mark, sound and count,
	// a red bottom may bring an egg down (or surely, by the MCM), then he takes her from behind. Slaps are counted only in scenes
	// that show them - a scene that doesn't spank never marks her.
	namespace SpankFlow
	{
		struct Set { const char* idle; const char* hit; };
		inline const Set kSets[] = {
			{ "MLCKneelingSpankIdle", "MLCKneelingSpankLeft" },
			{ "OStim2PStandingSpankIdleMF", "OStim2PStandingSpankMF" },
			{ "OARE_StandingSpankIdle", "OARE_StandingSpank" },
		};
		constexpr const char* kTable = "MLCTableFReverseDoggyPin";
		constexpr const char* kTableHit = "MLCTableGoToFReverseDoggyPinSp";
		std::atomic<std::uint32_t> g_have{ 0 };  // bit i: kSets[i] exists; bit 8: the table pair
		std::atomic_bool           g_thread{ false };
		std::uint32_t              g_gen = 0;
		int                        g_phase = 0;  // 0 none, 1 spanking, 2 after (sex)
		int                        g_set = -1, g_hits = 0;
		RE::FormID                 g_him = 0;
		std::string                g_sex = "vaginalsex", g_scene;
		bool                       g_loop = false;  // the scene playing spanks her all along (it says so, or it is known to)
		std::mt19937               g_rng{ std::random_device{}() };

		std::string Low(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
		// a scene that plays slaps: "spank" in its id but not an idle; the table's spank turn; the embrace with spanks
		bool HitScene(const std::string& a_id)
		{
			const std::string s = Low(a_id);
			if (s == Low(kTableHit) || s == "mlcreverseembracecrescent2") return true;
			return s.find("spank") != std::string::npos && s.find("idle") == std::string::npos;
		}
		bool Active() { return g_phase != 0; }
		bool LoopNow() { return g_loop; }
		void ProbeTry(int a_try)
		{
			g_have = 0;
			auto ask = [](const char* a_id, std::uint32_t a_bit) {
				CallStatic("OMetadata", "GetName", [a_bit](const RE::BSScript::Variable& v) {
					if (v.IsString() && v.GetString().size()) g_have |= a_bit;
				}, std::string(a_id));
			};
			for (std::size_t i = 0; i < std::size(kSets); ++i) {
				ask(kSets[i].idle, 1u << i);
			}
			ask(kTable, 1u << 8);
			Later(5.0f, [a_try] {
				Log("spank flow: scenes available {:03X} (try {})", g_have.load(), a_try + 1);
				if (g_have.load() == 0 && a_try < 8) Later(20.0f, [a_try] { ProbeTry(a_try + 1); });  // 0.18.64: OStim's scene list may not be ready yet
			});
		}
		void Probe() { ProbeTry(0); }
		RE::Actor* Him() { return g_him ? RE::TESForm::LookupByID<RE::Actor>(g_him) : nullptr; }
		void Warp(const std::string& a_scene) { CallStatic("OThread", "WarpTo", nullptr, static_cast<std::int32_t>(0), a_scene, false); }
		// one slap that the scene just showed
		void Slap(float a_amount)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return;
			++g_hits;
			Spank::Hit(Spank::kButt, a_amount);
			++Body::g_rec.spanked;
			Body::Grow(Body::g_rec.sensHip, 0.8f);
			Sfx::Spawn(g_rng() & 1 ? L"pashin.png" : L"pechin.png", Sfx::kButt, 1);
			Video::Wav((std::filesystem::current_path() / L"Data" / L"Sound" / L"fx" / L"BFHeredity" / L"Spank" / std::format(L"slap{}.wav", 1 + g_rng() % 4)).wstring());
			Voice(pc, Heat::kHot);
			Blush(6.0f);
			const float add = 5.0f + 9.0f * std::clamp(Body::g_rec.sensHip / 100.0f, 0.0f, 1.0f) + std::min(6.0f, g_hits * 0.4f);
			CallStatic("OActor", "ModifyExcitement", nullptr, pc, add, false);
			auto him = Him();
			const std::string nm = him && him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
			static const char* kHim[] = { "「いい声で鳴くな」", "「叩くたびに、締まるぞ」", "「もう真っ赤だ……まだ欲しいのか？」", "「ほら、もっと鳴け」", "「尻を上げろ。まだ終わりじゃない」" };
			static const char* kHer[] = { "「ひぁっ……！」", "「んあっ……！　だめ、そこ……っ」", "「ああっ……！　お尻、熱い……っ」", "「ひんっ……！　もっと……っ」", "「……っ、痛いのに……奥が、きゅってする……」" };
			if (g_hits % 3 == 1) Notify(kHer[g_rng() % 5]);
			else if (g_hits % 4 == 0) Notify(nm + kHim[g_rng() % 5]);
		}
		void Sex();
		void TableLoop(std::uint32_t a_gen)
		{
			Later(15.0f + static_cast<float>(g_rng() % 100) / 10.0f, [a_gen] {
				if (a_gen != g_gen || !g_thread.load()) return;
				if (Low(g_scene) == Low(kTable) && g_rng() % 10 < 4) Warp(kTableHit);
				TableLoop(a_gen);
			});
		}
		void Ovulate()
		{
			const float ch = g_settings.spankFlowSure ? 1.0f : 0.08f + 0.20f * std::clamp(Body::g_rec.sensHip / 100.0f, 0.0f, 1.0f);
			CycleState([ch](int st) {
				if (!DrugCanWork(st)) return;  // carrying, bleeding, or already: nothing to bring down
				if (std::uniform_real_distribution<float>(0, 1)(g_rng) < ch) {
					StartOvulation("a red bottom");
					Video::Play(L"ovulation");
					Blush(40.0f);
					Later(1.5f, [] { Notify("……叩かれた熱が奥まで届いて、卵が、ゆっくり降りてきた"); });
					Log("spank flow: ovulation ({:.0f}%)", ch * 100.0f);
				} else {
					Later(1.0f, [] { Notify("……お尻は真っ赤なのに、今日はまだ、降りてこない"); });
					Log("spank flow: no egg ({:.0f}%)", ch * 100.0f);
				}
			});
		}
		void Step(std::uint32_t a_gen)
		{
			Later(3.5f + static_cast<float>(g_rng() % 20) / 10.0f, [a_gen] {
				if (a_gen != g_gen || g_phase != 1 || !g_thread.load()) return;
				const bool red = Spank::Level(Spank::kButt) >= 0.75f || g_hits >= 9;
				if (red) {
					auto him = Him();
					const std::string nm = him && him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
					Notify(nm + "「……真っ赤だな。ほら、こっちに尻を向けろ」");
					Ovulate();
					g_phase = 2;
					Later(4.0f, [a_gen] { if (a_gen == g_gen && g_thread.load()) Sex(); });
					return;
				}
				Warp(kSets[g_set].hit);  // the slap plays, and the scene goes back to its idle by itself
				Step(a_gen);
			});
		}
		// after the spanking: from behind; over the table he may spank her again now and then
		void Sex()
		{
			const std::uint32_t gen = g_gen;
			if (g_sex == "vaginalsex" && (g_have.load() & (1u << 8))) {
				Warp(kTable);
				TableLoop(gen);
				return;
			}
			auto him = Him();
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!him || !pc) return;
			std::vector<RE::Actor*> actors{ him, pc };
			CallStatic("OLibrary", "GetRandomSceneWithAction", [](const RE::BSScript::Variable& r) {
				if (r.IsString() && r.GetString().size()) Warp(std::string(r.GetString()));
			}, actors, g_sex);
		}
		// start the spanking part. a_startThread: no scene yet (his bed, the arena night) - one is started on the spanking scene
		bool Begin(RE::FormID a_him, bool a_startThread, const char* a_sex, bool a_punish)
		{
			if (!g_settings.spankFlow || g_phase != 0) return false;
			auto him = RE::TESForm::LookupByID<RE::Actor>(a_him);
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!him || !pc) return false;
			g_set = -1;
			for (std::size_t i = 0; i < std::size(kSets); ++i) {
				if (g_have.load() & (1u << i)) { g_set = static_cast<int>(i); break; }
			}
			if (g_set < 0) return false;  // no scene that shows it: the scene goes on as it would
			g_him = a_him;
			g_sex = a_sex ? a_sex : "vaginalsex";
			g_hits = 0;
			g_phase = 1;
			const std::uint32_t gen = ++g_gen;
			const std::string nm = him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
			if (a_startThread) {
				std::vector<RE::Actor*> actors{ him, pc };
				CallStatic("OThread", "QuickStart", nullptr, actors, std::string(kSets[g_set].idle), static_cast<RE::TESObjectREFR*>(nullptr));
			} else {
				Warp(kSets[g_set].idle);
			}
			static const char* kOpen[] = { "「……尻を出せ。まずは真っ赤にしてやる」", "「ほら、膝をつけ。……いい子にしてたか、確かめてやる」", "「その前に……この尻、可愛がってやらないとな」" };
			Notify(nm + (a_punish ? "「……逃げるなよ。数えながら叩いてやる」" : kOpen[g_rng() % 3]));
			Later(a_startThread ? 6.0f : 2.5f, [gen] { if (gen == g_gen) Step(gen); });
			Later(20.0f, [gen] { if (gen == g_gen && !g_thread.load()) { g_phase = 0; ++g_gen; Log("spank flow: the scene never started"); } });
			Log("spank flow: begin with {:08X} ({}), then {}", a_him, kSets[g_set].idle, g_sex);
			return true;
		}
		void OnScene(const std::string& a_scene, bool a_metaSpank)
		{
			g_scene = a_scene;
			g_loop = a_metaSpank || Low(a_scene) == "mlcreverseembracecrescent2";
			if (!g_loop && HitScene(a_scene)) Slap(0.12f);
		}
		void ThreadStart()
		{
			if (g_have.load() == 0) ProbeTry(8);  // 0.18.64: once more, now that OStim is surely up
			g_thread = true;
			if (g_phase != 0) return;  // started by Begin itself
			Later(4.0f, [] {
				if (!g_thread.load() || g_phase != 0 || !g_settings.spankFlow) return;
				if (static_cast<int>(g_rng() % 100) >= g_settings.spankFlowChance) return;
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (!pc || pc->GetActorBase()->GetSex() != RE::SEX::kFemale || Ladies::g_men.empty()) return;
				Begin(Ladies::g_men.front(), false, "vaginalsex", false);
			});
		}
		void ThreadEnd()
		{
			g_thread = false;
			g_phase = 0;
			g_loop = false;
			++g_gen;
		}
	}

	namespace Escalate
	{
		std::uint32_t g_gen = 0;
		struct Step { const char* action; float after; const char* her; const char* his; };
		inline const Step kButt[] = {
			{ "gropingbutt", 0.0f, "「……触っても、いいよ。……お尻」", "「……柔らかいな。手に吸い付いてくる」" },
			{ "gropingbutt", 22.0f, "「……ん、もっと……強く、掴んで……」", "「ほう、こういうのが好きなのか」" },
			{ "spanking", 22.0f, "「……ね、叩いて……お尻、叩いても、いいから……」", "「……叩かれたいのか。いい趣味だ」" },
			{ "spanking", 28.0f, "「ひぁっ……！　……もっと……っ、真っ赤に、して……」", "「ほら、もう真っ赤だぞ。……まだ欲しいのか？」" },
		};
		inline const Step kBreast[] = {
			{ "gropingbreast", 0.0f, "「……胸、触っても……いいよ」", "「……いいのか？　……やわらけぇ」" },
			{ "gropingbreast", 22.0f, "「……ん、先っぽ……摘まんで……」", "「硬くなってきたな」" },
			{ "suckingnipple", 22.0f, "「……吸って。……吸っても、いいから……」", "「……甘い匂いがする」" },
			{ "boobjob", 28.0f, "「……挟んで、あげようか……？」", "「……っ、頼む」" },
		};
		void Warp(const std::vector<RE::Actor*>& a_actors, const std::string& a_action, bool a_start, RE::FormID a_him)
		{
			if (a_action == "spanking" && SpankFlow::Begin(a_him, a_start, "vaginalsex", false)) return;  // 0.18.60
			CallStatic("OLibrary", "GetRandomSceneWithAction", [a_actors, a_start, a_action](const RE::BSScript::Variable& r) {
				const std::string sc = r.IsString() ? std::string(r.GetString()) : std::string();
				if (sc.empty()) {
					Notify("……「" + a_action + "」の体位が見つからない");
					return;
				}
				if (a_start) CallStatic("OThread", "QuickStart", nullptr, a_actors, sc, static_cast<RE::TESObjectREFR*>(nullptr));
				else CallStatic("OThread", "WarpTo", nullptr, static_cast<std::int32_t>(0), sc, false);
				Log("escalate: {} -> {}", a_action, sc);
			}, a_actors, a_action);
			(void)a_him;
		}
		void Next(std::uint32_t a_gen, RE::FormID a_him, bool a_breast, int a_i)
		{
			const int n = a_breast ? static_cast<int>(std::size(kBreast)) : static_cast<int>(std::size(kButt));
			if (a_gen != g_gen) return;
			if (a_i >= n) {
				Notify(a_breast ? "……胸が熱い。もっと、欲しくなってきた……" : "……お尻がじんじん熱い。もう、我慢できない……");
				QuickOpen();
				return;
			}
			const Step& st = a_breast ? kBreast[a_i] : kButt[a_i];
			Later(st.after, [a_gen, a_him, a_breast, a_i] {
				if (a_gen != g_gen) return;
				auto him = RE::TESForm::LookupByID<RE::Actor>(a_him);
				auto pc = RE::PlayerCharacter::GetSingleton();
				if (!him || !pc) return;
				if (a_i > 0 && Ladies::g_men.empty()) return;  // the scene ended
				const Step& st = a_breast ? kBreast[a_i] : kButt[a_i];
				const Step* prev = a_i > 0 ? (a_breast ? &kBreast[a_i - 1] : &kButt[a_i - 1]) : nullptr;
				Notify(st.her);
				Blush(10.0f + a_i * 8.0f);
				Voice(pc, a_i >= 2 ? Heat::kHot : Heat::kMild);
				const std::string name = him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
				Later(1.8f, [name, l = std::string(st.his)] { Notify(name + l); });
				if (!prev || std::string_view(prev->action) != st.action) Warp({ him, pc }, st.action, a_i == 0, a_him);
				if (!a_breast && std::string_view(st.action) == "spanking") {
					Body::Grow(Body::g_rec.sensHip, 1.0f);  // 0.18.60: the slaps come from the scene that shows them
				}
				if (a_breast) Body::Grow(Body::g_rec.sensBreast, 1.0f);
				Next(a_gen, a_him, a_breast, a_i + 1);
			});
		}
		void Start(RE::FormID a_him, bool a_breast)
		{
			if (!Ladies::g_men.empty()) return;
			Next(++g_gen, a_him, a_breast, 0);
		}
	}

	// ------------------------------------------------------------------ 0.18.54: she offers first
	// Looking at a man and pressing the scene key (out of a scene): she proposes how she will take his seed into a vial.
	// What he likes (his weak spots) makes him eager and gives more; what leaves him cold, he takes, a little put off.
	namespace Offer
	{
		struct Way { const char* label; const char* action; int act; int condom; int cumOn; float mul; const char* say; };  // condom: 0 no, 1 needs one
		inline const Way kWays[] = {
			{ "手でしてあげる", "handjob", 0, 0, 0, 1.0f, "「……手で、してあげる。瓶に、ちょうだい」" },
			{ "口でしてあげる", "blowjob", 1, 0, 0, 1.4f, "「……口で、受け止めてあげる。全部、瓶に移すから」" },
			{ "胸で挟んであげる", "boobjob", 2, 0, 0, 1.2f, "「……この胸で、挟んであげようか」" },
			{ "太ももで挟んであげる", "thighjob", 3, 0, 0, 1.1f, "「……入れちゃだめ。でも、太ももでなら」" },
			{ "お尻に擦りつけさせる", "cumonbutt", 3, 0, 1, 1.2f, "「……後ろ、向くね。お尻に、擦りつけて」" },
			{ "胸にかけさせる", "cumonchest", 2, 0, 2, 1.2f, "「……胸に、かけて。指で掬って、瓶に入れるから」" },
			{ "避妊具を着けて、前で", "vaginalsex", 4, 1, 0, 1.3f, "「……これを着けてくれるなら。……中で、いいよ」" },
			{ "避妊具を着けて、お尻（アナル）で", "analsex", 5, 1, 0, 1.3f, "「……前はだめ。でも、着けて、後ろでなら……」" },
			{ "お尻（アナル）の中に出させて、瓶に", "analsex", 5, 0, 0, 1.4f, "「……後ろに、出して。あとで……瓶に、移すから」" },
		};
		std::atomic<bool>*  g_win = nullptr;
		std::atomic<RE::FormID> g_him{ 0 };
		std::atomic<bool>   g_hasCondom{ false };
		int                 g_sel = 0;
		RE::TESBoundObject* FreeCondom()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto inv = pc->GetInventory([](RE::TESBoundObject& o) { return o.IsArmor(); });
			for (auto& [obj, data] : inv)
				if (data.first > 0 && IsCondom(obj) && !(data.second && data.second->IsWorn())) return obj;
			return nullptr;
		}
		bool Allowed(int a_i)
		{
			const auto& w = kWays[a_i];
			const int bk = Rear::Belt();
			if (bk && w.act == 4) return false;
			if (bk == 2 && w.act == 5) return false;
			if (w.condom && !g_hasCondom.load()) return false;
			return true;
		}
		void Do(RE::FormID a_who, int a_i)
		{
			auto him = RE::TESForm::LookupByID<RE::Actor>(a_who);
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!him || !pc || g_dnaBusy.load()) return;
			const auto& w = kWays[a_i];
			if (NeedVialMissing()) {
				Notify("空の小瓶を持っていない。これでは受け止められない");
				return;
			}
			Notify(w.say);
			Blush(20.0f);
			const auto p = Stud::Of(him);
			const std::string name = him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
			float mul = w.mul;
			static std::mt19937 rng{ std::random_device{}() };
			if (w.act == p.weak || w.act == p.weak2) {
				static const char* kY[] = { "「……っ、それは……断れるわけがない」", "「本気か……？　ああ、頼む」", "「……それを言われたら、もう我慢できない」" };
				Later(1.4f, [name, l = kY[rng() % 3]] { Notify(name + l); });
				mul *= 1.25f;
			} else if (w.act == p.strong) {
				static const char* kN[] = { "「……まあ、それでもいいが」", "「ふうん……それで俺を満足させられるかな」" };
				Later(1.4f, [name, l = kN[rng() % 2]] { Notify(name + l); });
				mul *= 0.85f;
			} else {
				static const char* kO[] = { "「……ああ。願ってもない」", "「……いいのか？　じゃあ、遠慮なく」" };
				Later(1.4f, [name, l = kO[rng() % 2]] { Notify(name + l); });
			}
			DonorCount(him);
			g_amountMul = mul;
			g_cumOn = w.cumOn;
			if (w.condom) {
				auto c = FreeCondom();
				if (!c) {
					Notify("……避妊具を持っていなかった");
					return;
				}
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(c), static_cast<std::int32_t>(1), true, static_cast<RE::TESObjectREFR*>(him));
				const RE::FormID cid = c->GetFormID();
				BodyCountCondom();
				Later(1.2f, [a_who, cid, act = std::string(w.action)] {
					auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
					auto c = RE::TESForm::LookupByID(cid);
					if (!a || !c) return;
					CallMethod(a, "Actor", "EquipItem", nullptr, c, true, true);
					Notify("避妊具を手渡すと、彼は少し照れながら着けた");
					g_assistCondom = cid;
					g_sceneAction = act;
					SceneCollect(a, false);
					KeepCondomOn(a_who, cid, 90);
				});
				return;
			}
			Later(1.2f, [a_who, act = std::string(w.action)] {
				auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
				if (!a) return;
				g_sceneAction = act;
				SceneCollect(a, false);
			});
		}
		void Close() { if (g_win) g_win->store(false); }
		void OpenFor(RE::FormID a_who)  // from the talk: he has answered her, now she offers
		{
			auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
			if (!a || !g_win || a->IsChild() || !Ladies::g_men.empty()) return;
			g_him = a_who;
			g_hasCondom = FreeCondom() != nullptr;
			g_sel = 0;
			g_win->store(true);
		}
		bool Key(std::uint32_t a_code)
		{
			if (g_settings.actKey == 0 || a_code != g_settings.actKey || !g_win) return false;
			if (Arena::Fighting()) return Arena::GiveUp();  // 0.18.56: in a contract bout the key yields
			if (g_win->load()) {
				Close();
				return true;
			}
			if (!Ladies::g_men.empty() || g_dnaBusy.load()) return false;
			SKSE::GetTaskInterface()->AddTask([] {
				auto a = AimedActor();
				auto pc = RE::PlayerCharacter::GetSingleton();
				auto b = a ? a->GetActorBase() : nullptr;
				if (!a || !b || a->IsDead() || a->IsChild() || b->GetSex() != RE::SEX::kMale || a->IsHostileToActor(pc) || a->IsInCombat()) {
					if (!pc->IsInCombat()) Self::Open();  // no man in front of her: her own hands
					return;
				}
				g_him = a->GetFormID();
				g_hasCondom = FreeCondom() != nullptr;
				g_sel = 0;
				g_win->store(true);
			});
			return true;
		}
		void __stdcall Render()
		{
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			std::vector<int> rows{ 100, 101 };  // 0.18.54: not for the vial - just her body, step by step
			for (int i = 0; i < static_cast<int>(std::size(kWays)); ++i) if (Allowed(i)) rows.push_back(i);
			rows.push_back(-1);
			const float s = vp.y / 1080.0f, rowH = 38.0f * s, w = 420.0f * s, head = 50.0f * s;
			const int   n = static_cast<int>(rows.size());
			const float h = head + rowH * n + 14.0f * s;
			const KKMenu::ImVec2 pos{ vp.x - w - 24.0f * s, std::max(10.0f, vp.y * 0.5f - h * 0.5f) };
			KKMenu::SetNextWindowPos(pos);
			KKMenu::SetNextWindowSize(KKMenu::ImVec2{ w, h });
			if (!KKMenu::BeginFlags("##BFH_Offer", 431)) { KKMenu::End(); return; }
			auto dl = KKMenu::WindowDrawList();
			const auto mouse = KKMenu::MousePos();
			const bool click = KKMenu::MouseClicked();
			KKMenu::AddRectFilled(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(30, 8, 22, 0.92f));
			KKMenu::AddRect(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(255, 140, 190, 0.95f), 2.0f * s);
			SharpText(dl, KKMenu::ImVec2{ pos.x + 16.0f * s, pos.y + 12.0f * s }, 22.0f * s, Womb::Col(255, 200, 225, 1.0f), "♥ 彼に、何をしてあげる？");
			g_sel = std::clamp(g_sel, 0, n - 1);
			if (KKMenu::KeyPressed(516)) g_sel = (g_sel + 1) % n;
			if (KKMenu::KeyPressed(515)) g_sel = (g_sel + n - 1) % n;
			int chosen = -2;
			for (int r = 0; r < n; ++r) {
				const float y = pos.y + head + rowH * r;
				const bool  hov = mouse.x >= pos.x && mouse.x <= pos.x + w && mouse.y >= y && mouse.y < y + rowH;
				if (hov) g_sel = r;
				if (r == g_sel) KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ pos.x + 6.0f * s, y + 2.0f * s }, KKMenu::ImVec2{ pos.x + w - 6.0f * s, y + rowH - 2.0f * s }, Womb::Col(226, 84, 146, 0.85f));
				const char* lbl = rows[r] == 100 ? "お尻を触らせてあげる（叩かれたい）" : rows[r] == 101 ? "胸を触らせてあげる" : rows[r] >= 0 ? kWays[rows[r]].label : "やめておく";
				SharpText(dl, KKMenu::ImVec2{ pos.x + 20.0f * s, y + 7.0f * s }, 21.0f * s, rows[r] >= 100 ? Womb::Col(255, 200, 150, 1.0f) : rows[r] >= 0 ? Womb::Col(255, 245, 250, 1.0f) : Womb::Col(200, 180, 190, 1.0f), lbl);
				if (hov && click) chosen = rows[r];
			}
			if (KKMenu::KeyPressed(525) || KKMenu::KeyPressed(615)) chosen = rows[g_sel];
			const bool esc = KKMenu::KeyPressed(526);
			KKMenu::End();
			if (esc) chosen = -1;
			if (chosen != -2) {
				Close();
				if (chosen >= 100) SKSE::GetTaskInterface()->AddTask([chosen, who = g_him.load()] { Escalate::Start(who, chosen == 101); });
				else if (chosen >= 0) SKSE::GetTaskInterface()->AddTask([chosen, who = g_him.load()] { Do(who, chosen); });
			}
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
	}


	// ------------------------------------------------------------------ 0.18.54: 身請け - a middle-aged or old man buys her for his nights
	// He offers gold after they have been bare together a few times. Then every night she is called to his bed; she goes and is
	// taken there. A night she skips, he takes back: the next time she comes near him, he spanks her while he breeds her - on his
	// own, no asking. Everything is counted for the 身請け証文 in her book. When he dies, the contract is undone.
	namespace Kept
	{
		struct S
		{
			RE::FormID him = 0;
			float      since = 0, ended = -1, price = 0;
			int        nights = 0, raw = 0, front = 0, back = 0, skipped = 0, punished = 0;
			int        callNight = -1, attended = -1, lastPaid = -1, declines = 0;
			float      offeredAt = -100;
			bool       punish = false;
		};
		S                  g;
		std::atomic<bool>* g_win = nullptr;
		std::atomic<RE::FormID> g_offerTo{ 0 };
		std::atomic<int>   g_offerPrice{ 0 };
		bool               g_punishNow = false;  // the scene on now is his punishment
		int                g_sel = 0;
		const char* kKeys[] = { "Him", "Since", "Ended", "Price", "Nights", "Raw", "Front", "Back", "Skipped", "Punished", "CallNight", "Attended", "LastPaid", "Declines", "OfferedAt", "Punish" };
		RE::TESForm* Pc() { return RE::PlayerCharacter::GetSingleton(); }
		void Save()
		{
			const float v[] = { static_cast<float>(g.him), g.since, g.ended, g.price, float(g.nights), float(g.raw), float(g.front), float(g.back), float(g.skipped), float(g.punished),
				float(g.callNight), float(g.attended), float(g.lastPaid), float(g.declines), g.offeredAt, g.punish ? 1.0f : 0.0f };
			for (int i = 0; i < 16; ++i) {
				if (i == 0) CallStatic("StorageUtil", "SetFormValue", nullptr, Pc(), std::string("BFH.Kept.Him"), static_cast<RE::TESForm*>(g.him ? RE::TESForm::LookupByID(g.him) : nullptr));
				else CallStatic("StorageUtil", "SetFloatValue", nullptr, Pc(), std::string("BFH.Kept.") + kKeys[i], v[i]);
			}
		}
		void Load()
		{
			g = S{};
			CallStatic("StorageUtil", "GetFormValue", [](const RE::BSScript::Variable& v) { auto f = AsForm(v); g.him = f ? f->GetFormID() : 0; }, Pc(), std::string("BFH.Kept.Him"), static_cast<RE::TESForm*>(nullptr));
			for (int i = 1; i < 16; ++i) {
				CallStatic("StorageUtil", "GetFloatValue", [i](const RE::BSScript::Variable& v) {
					const float x = v.IsFloat() ? v.GetFloat() : 0.0f;
					switch (i) {
					case 1: g.since = x; break;
					case 2: g.ended = x; break;
					case 3: g.price = x; break;
					case 4: g.nights = int(x); break;
					case 5: g.raw = int(x); break;
					case 6: g.front = int(x); break;
					case 7: g.back = int(x); break;
					case 8: g.skipped = int(x); break;
					case 9: g.punished = int(x); break;
					case 10: g.callNight = int(x); break;
					case 11: g.attended = int(x); break;
					case 12: g.lastPaid = int(x); break;
					case 13: g.declines = int(x); break;
					case 14: g.offeredAt = x; break;
					case 15: g.punish = x > 0.5f; break;
					}
				}, Pc(), std::string("BFH.Kept.") + kKeys[i], i == 2 ? -1.0f : i == 10 || i == 11 || i == 12 ? -1.0f : i == 14 ? -100.0f : 0.0f);
			}
		}
		bool Active() { return g.him && g.ended < 0.0f; }
		bool IsHim(RE::FormID a) { return Active() && a == g.him; }
		int  NightId() { return static_cast<int>(std::floor(DaysNow() - 0.25)); }
		float Hour() { auto c = RE::Calendar::GetSingleton(); return c ? c->GetHour() : 12.0f; }
		bool Night() { const float h = Hour(); return h >= 20.0f || h < 5.0f; }
		std::string Name() { auto a = RE::TESForm::LookupByID<RE::Actor>(g.him); return a && a->GetDisplayFullName() ? a->GetDisplayFullName() : "彼"; }
		void Start(bool a_punish)
		{
			auto him = RE::TESForm::LookupByID<RE::Actor>(g.him);
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!him || !pc || !Ladies::g_men.empty()) return;
			const auto p = Persona::Of(g.him);
			static std::mt19937 rng{ std::random_device{}() };
			const float backCh = 0.2f + std::clamp(Body::g_rec.sensHip / 200.0f, 0.0f, 0.3f) + (a_punish ? 0.25f : 0.0f);
			const bool back = Rear::Belt() == 1 || (Rear::Belt() == 0 && std::uniform_real_distribution<float>(0, 1)(rng) < backCh);
			g_punishNow = a_punish;
			Body::g_rawWho = g.him;  // his bed: no rubber
			const std::string n = Name();
			if (a_punish) {
				Notify(n + "「……昨夜は、どこにいた？　……尻を出せ」");
				Later(2.0f, [n] { Notify(n + "「待たせた分、叩きながらたっぷり注いでやる」"); });
				Blush(40.0f);
			} else if (back) {
				Notify(n + (p.age == 3 ? "「ほっほ……今夜はこっちじゃ。こっちの穴も、すっかりわしに慣れたのう」" : "「今夜はこっちだ。……ほら、力を抜け。毎晩ほぐしてやってるだろう」"));
			} else {
				Notify(n + (p.age == 3 ? "「ほっほ……若い胎は、今夜もよう吸い付く。わしの種を一滴残らず飲め」" : "「ほら、自分で開け。……毎晩これだ、すっかり俺の形になったな」"));
			}
			{  // 0.18.60: a punishment always starts with a spanking; other nights now and then
				static std::mt19937 s_rng{ std::random_device{}() };
				const bool spank = a_punish || static_cast<int>(s_rng() % 100) < g_settings.spankFlowChance;
				if (!(spank && SpankFlow::Begin(g.him, true, back ? "analsex" : "vaginalsex", a_punish))) Escalate::Warp({ him, pc }, back ? "analsex" : "vaginalsex", true, g.him);
			}
			Log("kept: night with {:08X} ({}{})", g.him, back ? "behind" : "front", a_punish ? ", punishment" : "");
		}
		// ---- hooks
		void OnRaw(RE::FormID a) { if (IsHim(a)) ++g.raw, Save(); }
		void OnInside(RE::FormID a, bool a_anal)
		{
			if (!IsHim(a)) return;
			(a_anal ? g.back : g.front)++;
			Later(3.0f, [a_anal] {
				Notify(a_anal ? "……後ろの奥に、どくどくって……熱いのが、お腹の中まで……" : "……どくどく、奥に……今夜も、たっぷり……溢れて、シーツまで……");
			});
			Save();
		}
		void OnSceneEnd(RE::FormID a)
		{
			if (!IsHim(a)) return;
			const int nid = NightId();
			if (g_punishNow) {
				g_punishNow = false;
				g.punish = false;
				++g.punished;
				Later(4.0f, [n = Name()] { Notify(n + "「……次にすっぽかしたら、もっと赤くしてやる」"); });
			}
			if (Night() && g.attended != nid) {
				g.attended = nid;
				++g.nights;
				Later(6.0f, [] { Notify("……もう、この人の寝床の匂いで眠くなる……"); });
			}
			Save();
		}
		bool PunishNow() { return g_punishNow; }
		// ---- the offer (after a scene with a man old enough)
		void Offer(RE::FormID a)
		{
			if (Active() || !g_win) return;
			const auto p = Persona::Of(a);
			if (p.age < 2 || Chron::Count(a, Chron::kRaw) < 3) return;
			if (DaysNow() - g.offeredAt < 3.0f) return;
			auto him = RE::TESForm::LookupByID<RE::Actor>(a);
			if (!him || him->IsDead()) return;
			g.offeredAt = DaysNow();
			const int price = (1500 + static_cast<int>(him->GetLevel()) * 80) * (10 + g.declines * 5) / 10;
			g_offerTo = a;
			g_offerPrice = price;
			Save();
			const std::string n = him->GetDisplayFullName() ? him->GetDisplayFullName() : "彼";
			Notify(n + (p.age == 3 ? "「……わしの蓄えをやろう。その代わり、残りの夜は全部わしにくれ」" : "「……金はいくらでも出す。お前を身請けしたい。今日から、俺のものになれ」"));
			Later(1.5f, [] { if (g_win) g_win->store(true); });
		}
		void Accept()
		{
			const RE::FormID a = g_offerTo.exchange(0);
			if (!a) return;
			const int price = g_offerPrice.load();
			g = S{ .him = a, .since = static_cast<float>(DaysNow()), .ended = -1.0f, .price = static_cast<float>(price) };
			g.offeredAt = static_cast<float>(DaysNow());
			Gold(price);
			Blush(40.0f);
			Notify(std::format("……{}ゴールドで、身請けされた。今日から、夜は全部……{}のもの", price, Name()));
			Womb::Push(std::format("♥ 身請け ― {}の女 ♥", Name()).c_str(), "毎晩、お呼びがかかる。行かなければ、叩かれながら種付けされる", Womb::Col(255, 190, 120, 1.0f));
			Save();
		}
		void Decline()
		{
			g_offerTo = 0;
			++g.declines;
			Notify("「……少し、考えさせて」");
			Save();
		}
		// ---- every few seconds
		void Tick()
		{
			if (!Active()) return;
			auto him = RE::TESForm::LookupByID<RE::Actor>(g.him);
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc) return;
			if (!him || him->IsDead()) {  // his death undoes it
				g.ended = static_cast<float>(DaysNow());
				Save();
				Womb::Push("身請けの契約が解けた", std::format("{}の死をもって。胎の奥には、なお彼の種の名残が熱を持つ", Name()).c_str(), Womb::Col(200, 170, 190, 1.0f));
				Log("kept: ended ({:08X} died)", g.him);
				return;
			}
			const int nid = NightId();
			// morning: was she there last night? her allowance
			if (g.callNight >= 0 && nid > g.callNight && g.attended != g.callNight && !g.punish) {
				g.punish = true;
				++g.skipped;
				Notify("……昨夜、行かなかった。……次に会ったら、きっと……");
				Save();
			}
			if (g.lastPaid != nid && Hour() >= 6.0f && Hour() < 12.0f) {
				g.lastPaid = nid;
				Gold(60 + static_cast<int>(him->GetLevel()) * 2);
				Save();
			}
			// evening: the call
			if (Hour() >= 20.0f && g.callNight != nid) {
				g.callNight = nid;
				Save();
				Notify(std::format("……今夜も、{}からお呼びがかかった。脚の間が、もう勝手に濡れている", Name()));
			}
			// near him: his bed at night, or his punishment at any hour - he starts it himself
			if (!Ladies::g_men.empty() || pc->IsInCombat() || RE::UI::GetSingleton()->GameIsPaused()) return;
			if (him->GetPosition().GetDistance(pc->GetPosition()) > 260.0f) return;
			static float s_next = 0.0f;
			if (RealSeconds() < s_next) return;
			if (g.punish) {
				s_next = RealSeconds() + 60.0f;
				Start(true);
			} else if (Night() && g.callNight == nid && g.attended != nid) {
				s_next = RealSeconds() + 60.0f;
				Start(false);
			}
		}
		// ---- the certificate in her book (his page)
		std::vector<std::string> Cert(RE::FormID a_man, const std::string& a_her)
		{
			std::vector<std::string> r;
			if (g.him != a_man) return r;
			int kids = 0, other = 0;
			for (auto& e : Chron::g_ev) {
				if (e.type != Chron::kConceive || e.day < g.since || (g.ended >= 0 && e.day > g.ended)) continue;
				(e.man == a_man ? kids : other)++;
			}
			const auto p = Persona::Of(a_man);
			r.push_back(std::format("{}、{}ゴールドで身請けされ、{}夜その寝床に脚を開いた。", a_her, static_cast<int>(g.price), g.nights));
			r.push_back(std::format("膜を隔てず受け入れること{}度。{}男の種を、奥へ注がれること{}度。", g.raw, Persona::AgeWord(p.age), g.front));
			if (g.back) r.push_back(std::format("後ろの穴に種を溜め込まれること{}度。", g.back));
			if (g.skipped) r.push_back(std::format("すっぽかした夜{}度。その度、尻を打たれながら種付けされた。", g.skipped));
			if (kids || other) r.push_back(std::format("宿した子{}人{}。", kids, other ? std::format("（ほかに不義の子{}人）", other) : std::string()));
			if (g.ended >= 0) r.push_back(std::format("{}の死をもって、この身請けは解かれる。", Name()));
			return r;
		}
		std::string Title()
		{
			if (!g.him) return {};
			return Active() ? Name() + "の身請け娘" : std::string("身請けされた過去を持つ娘");
		}
		// ---- the offer window
		void __stdcall Render()
		{
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			const float s = vp.y / 1080.0f, w = 520.0f * s, rowH = 40.0f * s, head = 96.0f * s, h = head + rowH * 2 + 16.0f * s;
			const KKMenu::ImVec2 pos{ vp.x * 0.5f - w * 0.5f, vp.y * 0.5f - h * 0.5f };
			KKMenu::SetNextWindowPos(pos);
			KKMenu::SetNextWindowSize(KKMenu::ImVec2{ w, h });
			if (!KKMenu::BeginFlags("##BFH_Kept", 431)) { KKMenu::End(); return; }
			auto dl = KKMenu::WindowDrawList();
			const auto mouse = KKMenu::MousePos();
			const bool click = KKMenu::MouseClicked();
			KKMenu::AddRectFilled(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(30, 8, 22, 0.94f));
			KKMenu::AddRect(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(230, 180, 90, 0.95f), 2.0f * s);
			SharpText(dl, KKMenu::ImVec2{ pos.x + 18.0f * s, pos.y + 14.0f * s }, 24.0f * s, Womb::Col(255, 215, 150, 1.0f), "♥ 身請けの申し出");
			SharpText(dl, KKMenu::ImVec2{ pos.x + 18.0f * s, pos.y + 54.0f * s }, 19.0f * s, Womb::Col(255, 235, 240, 1.0f), std::format("身請け金 {} ゴールド ― 毎晩、彼の寝床へ", g_offerPrice.load()));
			static const char* kRow[] = { "「……はい。今夜から、あなたの女に」", "「……少し、考えさせて」" };
			if (KKMenu::KeyPressed(516) || KKMenu::KeyPressed(515)) g_sel ^= 1;
			int chosen = -1;
			for (int r = 0; r < 2; ++r) {
				const float y = pos.y + head + rowH * r;
				const bool  hov = mouse.x >= pos.x && mouse.x <= pos.x + w && mouse.y >= y && mouse.y < y + rowH;
				if (hov) g_sel = r;
				if (r == g_sel) KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ pos.x + 6.0f * s, y + 2.0f * s }, KKMenu::ImVec2{ pos.x + w - 6.0f * s, y + rowH - 2.0f * s }, Womb::Col(200, 120, 60, 0.85f));
				SharpText(dl, KKMenu::ImVec2{ pos.x + 22.0f * s, y + 8.0f * s }, 21.0f * s, Womb::Col(255, 245, 250, 1.0f), kRow[r]);
				if (hov && click) chosen = r;
			}
			if (KKMenu::KeyPressed(525) || KKMenu::KeyPressed(615)) chosen = g_sel;
			if (KKMenu::KeyPressed(526)) chosen = 1;
			KKMenu::End();
			if (chosen >= 0) {
				if (g_win) g_win->store(false);
				SKSE::GetTaskInterface()->AddTask([chosen] { if (chosen == 0) Accept(); else Decline(); });
			}
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
	}

	void QuickPickRear() { Quick::Pick(8); }
	void QuickPickIdx(int a_i) { Quick::Pick(a_i); }  // 0.18.53: her belt steers him  // 0.18.53: the plug is out, he takes her from behind

	// 0.18.37: sweat as real beads with DripSim (its soak plugin listens for the mod events DripSim_Wet / DripSim_Soak,
	// strength 0..1). During her OStim scene the skin gets wetter step by step, each climax adds a burst of beads, and when
	// the scene ends one more so the drops still run down her during SL Too Tired To Move's pose; DripSim dries them.
	namespace Sweat
	{
		std::uint32_t g_gen = 0;
		int           g_k = 0;
		int           g_climaxes = 0;
		bool Present() { return std::filesystem::exists("Data/SKSE/Plugins/DripSimSoak.dll"); }
		bool g_scene = false;
		void Send(const char* a_ev, float a_strength)
		{
			a_strength *= std::clamp(g_settings.sweatAmount, 0.0f, 3.0f);
			if (a_strength < 0.03f || SweatNowMs() < g_sweatHoldMs.load()) {
				return;
			}
			if (auto pc = RE::PlayerCharacter::GetSingleton(); pc) {  // in the rain DripSim is already busy with her skin
				auto cell = pc->GetParentCell();
				auto sky = RE::Sky::GetSingleton();
				auto w = sky ? sky->currentWeather : nullptr;
				if (cell && !cell->IsInteriorCell() && w && w->data.flags.any(RE::TESWeather::WeatherDataFlag::kRainy)) {
					return;
				}
			}
			SKSE::ModCallbackEvent ev{ a_ev, "", std::clamp(a_strength, 0.0f, 1.0f), RE::PlayerCharacter::GetSingleton() };
			SKSE::GetModCallbackEventSource()->SendEvent(&ev);
			Log("sweat: {} {:.2f}", a_ev, a_strength);
		}
		void Tick(std::uint32_t a_gen)
		{
			if (a_gen != g_gen) {
				return;
			}
			++g_k;
			// 0.18.55: no sudden drench - a faint sheen first, slowly building; after 8 steps no more bursts (DripSim keeps what is on her)
			if (g_k <= 8) Send("DripSim_Wet", std::min(0.25f, 0.03f + 0.03f * static_cast<float>(g_k)));
			Later(60.0f, [a_gen] { Tick(a_gen); });
		}
		void Start()
		{
			LoadSettings(false);
			const auto gen = ++g_gen;
			g_k = 0;
			g_climaxes = 0;
			g_scene = true;
			if (!g_settings.sweatBridge || !Present()) {
				return;
			}
			Later(60.0f, [gen] { Tick(gen); });
		}
		void Climax(RE::Actor* a)
		{
			if (!a || !a->IsPlayerRef() || !g_settings.sweatBridge || !Present()) {
				return;
			}
			++g_climaxes;
			if (g_climaxes == 1 && g_k < 3) {  // 0.18.55: the first one early in the scene only flushes her a little
				Send("DripSim_Wet", 0.08f);
				return;
			}
			Send("DripSim_Soak", std::min(0.3f, 0.06f + 0.03f * static_cast<float>(g_k) + 0.03f * static_cast<float>(g_climaxes)));
		}
		// 0.18.39: everyday sweat. 0.18.48: made natural. The level 0..1 rises slowly with sustained effort (about 4 minutes of
		// hard fighting or sprinting to glisten, 12 or more to be drenched; 0.18.49), with spent stamina, heavy armour and late pregnancy, and
		// falls quickly when she rests (much faster in snow or indoors at rest). Arousal or ovulation only lower the bar a little,
		// they never make her sweat standing still. Below 0.25 nothing shows; then a light sheen of a few small beads, sent less
		// often and weaker than before (each DripSim_Wet adds a burst of drops, so they were piling up); only after a long effort
		// do the beads break out and run when she stops (DripSim_Soak). Not in water, rain or her scenes.
		float g_lvl = 0.0f;
		float g_lastWet = -100.0f, g_lastSoak = -100.0f, g_lastTick = 0.0f, g_effortFor = 0.0f;
		bool  g_wasEffort = false;
		void Life()
		{
			static auto t0 = std::chrono::steady_clock::now();
			const float now = std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count();
			if (now - g_lastTick < 3.0f) {
				return;
			}
			const float dt = std::min(6.0f, now - g_lastTick);
			g_lastTick = now;
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !g_settings.sweatLife || g_scene || !Present() || !pc->Is3DLoaded()) {
				return;
			}
			auto st = pc->AsActorState();
			if (st && st->IsSwimming()) {
				g_lvl = 0.0f;
				g_effortFor = 0.0f;
				return;
			}
			auto cell = pc->GetParentCell();
			const bool inside = cell && cell->IsInteriorCell();
			auto sky = RE::Sky::GetSingleton();
			auto w = sky ? sky->currentWeather : nullptr;
			const bool snow = !inside && w && w->data.flags.any(RE::TESWeather::WeatherDataFlag::kSnow);
			const bool rain = !inside && w && w->data.flags.any(RE::TESWeather::WeatherDataFlag::kRainy);
			auto av = pc->AsActorValueOwner();
			const float stNow = av ? av->GetActorValue(RE::ActorValue::kStamina) : 100.0f;
			const float stMax = av ? std::max(1.0f, av->GetPermanentActorValue(RE::ActorValue::kStamina)) : 100.0f;
			const float spent = std::clamp(1.0f - stNow / stMax, 0.0f, 1.0f);
			const bool sprint = st && st->IsSprinting();
			const bool combat = pc->IsInCombat();
			const bool moving = pc->IsMoving();
			const bool effort = sprint || combat;
			g_effortFor = effort ? g_effortFor + dt : std::max(0.0f, g_effortFor - dt * 2.0f);
			float gain = 0.0f;
			if (sprint) gain += 0.0045f;  // 0.18.49: about a third of 0.18.48 (she sweats only after a long effort)
			if (combat) gain += 0.0035f;
			if (effort) gain += 0.004f * spent;           // only spent stamina while exerting herself, not a walk
			if (gain > 0.0f) {
				if (auto body = pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody); body && body->IsHeavyArmor()) gain *= 1.3f;
				if (Lact::Pregnant()) gain *= 1.3f;
			}
			float arousal = 0.0f;
			{
				std::scoped_lock l(Womb::g_lock);
				arousal = Womb::g_data.arousal;
			}
			float bar = 0.30f;                            // the level at which the skin starts to glisten
			if (arousal > 70.0f) bar -= std::min(0.08f, (arousal - 70.0f) / 30.0f * 0.08f);
			if (g_lastCycle.load() == 1) bar -= 0.03f;
			if (snow) gain *= 0.3f;
			float decay = effort ? 0.002f : (moving ? 0.015f : 0.03f);
			if (snow) decay *= 2.5f;
			else if (inside && !effort) decay *= 1.3f;
			g_lvl = std::clamp(g_lvl + (gain - decay) * (dt / 3.0f), 0.0f, 1.0f);
			if (rain) {  // DripSim's rain is wetting her anyway
				g_wasEffort = effort;
				return;
			}
			if (g_lvl >= bar) {
				const float over = std::clamp((g_lvl - bar) / (1.0f - bar), 0.0f, 1.0f);
				const float every = 24.0f - 10.0f * over;   // a fresh bead now and then, a little more often when drenched
				if (now - g_lastWet >= every) {
					g_lastWet = now;
					Send("DripSim_Wet", 0.06f + 0.24f * over);
				}
			}
			if (g_wasEffort && !effort && g_lvl >= 0.65f && g_effortFor >= 240.0f && now - g_lastSoak >= 90.0f) {  // she stops after a long effort: it breaks out
				g_lastSoak = now;
				Send("DripSim_Soak", 0.1f + (g_lvl - 0.65f) * 0.6f);
			}
			g_wasEffort = effort;
		}
		void End()
		{
			g_scene = false;
			g_lvl = std::max(g_lvl, 0.3f);  // she is still a little warm after the scene
			const bool was = g_k > 0;
			++g_gen;
			if (was && g_settings.sweatBridge && Present()) {
				Later(5.0f, [] { Send("DripSim_Soak", 0.22f); });  // 0.18.48: less, and after she is dressed again
			}
			g_k = 0;
		}
	}

	namespace Tired
	{
		int  g_climax = 0;
		bool g_busy = false;
		bool Present() { return RE::TESDataHandler::GetSingleton()->LookupModByName("SLTooTiredToMove.esp") != nullptr; }
		void Start() { g_climax = 0; }
		void Climax() { ++g_climax; }
		void Play(bool a_test)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || g_busy) {
				return;
			}
			if (!Present()) {
				if (a_test) Notify("SL Too Tired To Move が入っていない");
				return;
			}
			if (pc->IsInCombat() || pc->IsOnMount()) {
				return;
			}
			g_busy = true;
			Log("tired: pose (climax {})", g_climax);
			static const char* kLines[] = { "……足に、力が入らない……", "……まだ、体が震えてる……", "……はぁ……っ、もう、動けない……", "……奥が、まだ熱い……" };
			static std::mt19937 rng{ std::random_device{}() };
			Notify(kLines[rng() % std::size(kLines)]);
			Blush(40.0f);
			CallStatic("SLTTTMCoreData", "runPose", [](const RE::BSScript::Variable&) { g_busy = false; }, static_cast<RE::Actor*>(pc));
			// 0.18.40: outside the OStim scene the camera is ours: once she has sunk down, round to her flushed face, then
			// slowly down her body (the sweat and what was left on her stay as they are). The cut-in camera puts itself back.
			if (g_settings.tiredCam && g_settings.camera) {
				Later(1.8f, [] {
					auto p = RE::PlayerCharacter::GetSingleton();
					if (p && g_busy && !p->IsInCombat()) {
						Camera(p, 4.5f, true, 0.0f, 1u << (30 - 30));  // round to her face
						Blush(15.0f);
					}
				});
				Later(7.5f, [] {
					auto p = RE::PlayerCharacter::GetSingleton();
					if (p && g_busy && !p->IsInCombat()) {
						Camera(p, 3.5f, false, 0.0f, 1u << (32 - 30));  // her body, glistening
					}
				});
			}
			Later(60.0f, [] { g_busy = false; });  // safety: never stay blocked
		}
		// 0.18.65: after giving birth she is spent: down on the floor for a while, out of breath, no stamina left
		void AfterBirth()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || pc->IsInCombat()) return;
			static const char* kLines[] = { "……はぁ……っ、はぁ……産まれ、た……", "……体に、力が、入らない……", "……もう、指一本……動かせない……", "……終わった……の……？" };
			static std::mt19937 rng{ std::random_device{}() };
			Notify(kLines[rng() % std::size(kLines)]);
			Blush(30.0f);
			CallMethod(pc, "Actor", "DamageActorValue", nullptr, std::string("Stamina"), 9999.0f);
			Later(6.0f, [] { Notify("……あの子の、泣き声……"); });
			if (Present() && !g_busy) {
				g_busy = true;
				Log("tired: after the birth (Too Tired To Move)");
				CallStatic("SLTTTMCoreData", "runPose", [](const RE::BSScript::Variable&) { g_busy = false; }, static_cast<RE::Actor*>(pc));
				Later(90.0f, [] { g_busy = false; });
				return;
			}
			Log("tired: after the birth (bleed-out pose)");
			CallStatic("Debug", "SendAnimationEvent", nullptr, static_cast<RE::TESObjectREFR*>(pc), std::string("BleedOutStart"));
			HoldPlayer(true);
			Later(35.0f, [] {
				CallStatic("Debug", "SendAnimationEvent", nullptr, static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton()), std::string("BleedOutStop"));
				HoldPlayer(false);
			});
		}
		void End()
		{
			LoadSettings(false);
			if (!g_settings.tiredAfter || g_climax < std::max(1, g_settings.tiredClimax)) {
				return;
			}
			Later(1.5f, [] { Play(false); });  // after OStim has put her back and Unstick has run
		}
	}


	// 0.18.46: a free-angle photo of her. Her menus go away and a frame shows what will be taken; she moves the camera as she
	// likes (mouse, wheel, walking), can strike a pose, then Enter takes it. Nothing is captured but the game picture.
	namespace Photo
	{
		std::atomic_bool g_on{ false };
		int              g_kind = 0;  // 0 figure, 1 face, 2+ Body part
		float            g_size = 0.7f;
		int              g_pose = 0;
		bool             g_reopen = false;
		const char*      kPose[] = { "そのまま（ポーズMODなどで自由に）", "色っぽい待機", "へたり込み（SL Too Tired To Move）" };
		float Aspect() { return g_kind == 0 ? 0.466f : g_kind == 1 ? 0.862f : 1.0f; }
		std::wstring Path()
		{
			if (g_kind == 0 || g_kind == 1) return Book::AutoPath(g_kind == 1);
			static const wchar_t* kKey[] = { L"womb", L"lips", L"breasts", L"flower", L"bud", L"thicket" };
			return (std::filesystem::path(BodyTex::UserDir()) / (std::wstring(L"auto_") + kKey[std::clamp(g_kind - 2, 0, 5)] + L".png")).wstring();
		}
		std::array<float, 4> Rect()
		{
			const auto  vp = KKMenu::MainViewportSize();
			const float h = std::clamp(g_size, 0.2f, 1.0f), w = std::min(0.98f, h * Aspect() * (vp.x > 0 ? vp.y / vp.x : 0.5625f));
			return { 0.5f - w * 0.5f, 0.5f - h * 0.5f, 0.5f + w * 0.5f, 0.5f + h * 0.5f };
		}
		void Pose(int a_p)
		{
			g_pose = a_p;
			g_photoSeduce = a_p == 1;
			if (a_p == 1) Allure::Seduce(true);
			if (a_p == 2 && Tired::Present()) CallStatic("SLTTTMCoreData", "runPose", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()));
		}
		void End(bool a_taken)
		{
			g_on = false;
			g_photoSeduce = false;
			Allure::Seduce(false);
			if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(true);
			Body::g_reloadSnaps = true;
			Book::g_reload = true;
			Notify(a_taken ? "……撮った" : "撮るのをやめた");
			if (g_reopen) {
				if (g_kind <= 1) Later(0.6f, [] { BookToggle(); });
				else Later(0.6f, [] { BodyToggle(); });
			}
		}
		void Start(int a_kind)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || !pc->Is3DLoaded() || g_on) return;
			g_kind = a_kind;
			g_size = a_kind == 0 ? 0.96f : a_kind == 1 ? 0.6f : 0.5f;
			g_reopen = false;
			if (Book::g_win && Book::g_win->load()) Book::g_win->store(false), g_reopen = true;
			if (Body::g_win && Body::g_win->load()) Body::Toggle(), g_reopen = true;
			if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(false);
			if (auto cam = RE::PlayerCamera::GetSingleton(); cam && cam->IsInFirstPerson()) cam->ForceThirdPerson();
			g_on = true;
			Pose(0);
		}
		bool Key(std::uint32_t a_code)
		{
			if (!g_on || a_code == 0) return false;
			const auto& st = g_settings;
			if (a_code == st.photoShoot || a_code == st.photoShoot2 || (a_code == 156 && st.photoShoot == 28)) {  // take it
				const auto r = Rect();
				QueueSnap(Path(), r[0], r[1], r[2], r[3]);
				SKSE::GetTaskInterface()->AddTask([] { Later(0.4f, [] { End(true); }); });
				return true;
			}
			if (a_code == st.photoCancel) {
				SKSE::GetTaskInterface()->AddTask([] { End(false); });
				return true;
			}
			if (a_code == st.photoSmaller) {
				g_size = std::max(0.2f, g_size - 0.05f);
				return true;
			}
			if (a_code == st.photoBigger) {
				g_size = std::min(1.0f, g_size + 0.05f);
				return true;
			}
			if (a_code == st.photoPose) {
				SKSE::GetTaskInterface()->AddTask([] { Pose((g_pose + 1) % 3); });
				return true;
			}
			return false;
		}
		std::string KeyName(std::uint32_t c)
		{
			switch (c) {
			case 28: return "Enter";
			case 14: return "Backspace";
			case 199: return "Home";
			case 207: return "End";
			case 201: return "PageUp";
			case 209: return "PageDown";
			case 210: return "Insert";
			case 211: return "Delete";
			case 256: return "左クリック";
			case 257: return "右クリック";
			case 258: return "ホイール押し込み";
			case 259: return "マウス4";
			case 260: return "マウス5";
			case 0: return "なし";
			default: return std::format("キー{}", c);
			}
		}
		inline void __stdcall Hud()
		{
			if (!g_on) return;
			auto       dl = KKMenu::ForegroundDrawList();
			const auto vp = KKMenu::MainViewportSize();
			if (!dl || vp.x <= 0) return;
			const auto  r = Rect();
			const float x0 = r[0] * vp.x, y0 = r[1] * vp.y, x1 = r[2] * vp.x, y1 = r[3] * vp.y;
			const auto  dim = Womb::Col(0, 0, 0, 0.45f);
			KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ 0, 0 }, KKMenu::ImVec2{ vp.x, y0 }, dim);
			KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ 0, y1 }, KKMenu::ImVec2{ vp.x, vp.y }, dim);
			KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ 0, y0 }, KKMenu::ImVec2{ x0, y1 }, dim);
			KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ x1, y0 }, KKMenu::ImVec2{ vp.x, y1 }, dim);
			KKMenu::AddRect(dl, KKMenu::ImVec2{ x0, y0 }, KKMenu::ImVec2{ x1, y1 }, Womb::Col(255, 200, 225, 0.95f), 2.0f);
			const float s = vp.y / 1080.0f, c = 28.0f * s;
			for (int i = 0; i < 4; ++i) {
				const float cx = i & 1 ? x1 : x0, cy = i & 2 ? y1 : y0, dx = i & 1 ? -c : c, dy = i & 2 ? -c : c;
				KKMenu::AddLine(dl, KKMenu::ImVec2{ cx, cy }, KKMenu::ImVec2{ cx + dx, cy }, Womb::Col(255, 255, 255, 1.0f), 4.0f * s);
				KKMenu::AddLine(dl, KKMenu::ImVec2{ cx, cy }, KKMenu::ImVec2{ cx, cy + dy }, Womb::Col(255, 255, 255, 1.0f), 4.0f * s);
			}
			static const char* kWhat[] = { "立ち絵", "顔", "奥の宮", "紅の唇", "双丘", "秘め花", "秘め蕾", "茂み" };
			const std::string l1 = std::format("♥ 撮影：{}　　ポーズ：{}", kWhat[std::clamp(g_kind, 0, 7)], kPose[g_pose]);
			const auto&       st = g_settings;
			const std::string l2s = std::format("マウス：向き　ホイール：距離　歩いて位置合わせ　{}／{}：枠の大小　{}：ポーズ　{}・{}：撮る　{}：やめる（キーは MCM で変更できる）",
				KeyName(st.photoBigger), KeyName(st.photoSmaller), KeyName(st.photoPose), KeyName(st.photoShoot), KeyName(st.photoShoot2), KeyName(st.photoCancel));
			const char* l2 = l2s.c_str();
			KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ 0, vp.y - 78 * s }, KKMenu::ImVec2{ vp.x, vp.y }, Womb::Col(20, 6, 14, 0.8f));
			KKMenu::AddText(dl, 20 * s, KKMenu::ImVec2{ 30 * s, vp.y - 70 * s }, Womb::Col(255, 210, 230, 1.0f), l1.c_str());
			KKMenu::AddText(dl, 16 * s, KKMenu::ImVec2{ 30 * s, vp.y - 38 * s }, Womb::Col(255, 240, 245, 0.9f), l2);
		}
	}
	void PhotoStart(int a_kind) { Photo::Start(a_kind); }
	bool PhotoKey(std::uint32_t a_code) { return Photo::Key(a_code); }
	bool QuickKey(std::uint32_t a_code) { return Quick::Key(a_code) || Offer::Key(a_code); }
	void QuickOpen() { Quick::Open(); }
	bool RawKeyHit()
	{
		if (Ladies::g_men.empty()) return false;
		SKSE::GetTaskInterface()->AddTask([] { Ladies::RawKey(); });
		return true;
	}

	namespace Test
	{
		int g_seen = -1;
		void Run(int a_which)
		{
			Log("test: scene {}", a_which);
			const auto pink = Womb::Col(255, 120, 190, 1.0f);
			const auto gold = Womb::Col(255, 215, 120, 1.0f);
			switch (a_which) {
			case 1:
				Womb::Push("排卵しました", "卵が、ゆっくりと降りてくる……（テスト）", gold);
				Womb::Pop("卵", "＋", gold);
				WombCinematic(L"ovulation", L"ovulation");
				break;
			case 2:
			case 3:
			case 4:
				Womb::Pop("孕", "！！", pink);
				Womb::Push("受精しました", "胎の奥で、ふたつがひとつになった（テスト）", pink);
				WombCinematic(a_which == 3 ? L"conception_orc" : a_which == 4 ? L"conception_redguard" : L"conception", L"conception");
				break;
			case 5:
				Lact::Film();
				break;
			case 6: {
				SKSE::ModCallbackEvent ev{ "MilkFX_Lactate", "", 1.6f, RE::PlayerCharacter::GetSingleton() };
				SKSE::GetModCallbackEventSource()->SendEvent(&ev);
				if (!Lact::MilkFX()) Notify("MilkFX が入っていないため、液体は出ない");
				break;
			}
			case 7:
				if (auto q = Lact::Lactis()) {
					CallMethod(q, "OninusLactis", "PlayNippleSquirt", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), 4.0f, static_cast<std::int32_t>(2));
				} else {
					Notify("Lactis が見つからない");
				}
				break;
			case 8:
				Lact::Inject();
				break;
			case 9:
				PreviewTest(0);
				break;
			case 10:
				PreviewTest(1);
				break;
			case 11:
				Preview::Clear();
				break;
			case 12:
				Tired::Play(true);
				break;
			case 13:
				Womb::Pop("危", "！！", Womb::Col(255, 90, 150, 1.0f));
				Womb::Push("♥ 今日は危険日 ♥", "「……今日は孕ませてやる。逃がさないぞ」（テスト）", Womb::Col(255, 110, 170, 1.0f));
				break;
			case 14:
				Notify(std::format("今の格好の段階：{}（0ふつう 1可愛い 2色っぽい 3ビキニ・半裸 4下着だけ 5裸）", Allure::Level()));
				break;
			case 16:
				Sfx::Test();
				Womb::Pop("孕", "！！", Womb::Col(255, 110, 170, 1.0f));
				break;
			case 15: {  // 0.18.42: the marks, at once, with her voice
				auto pc = RE::PlayerCharacter::GetSingleton();
				Spank::Hit(Spank::kButt, 0.7f);
				Voice(pc, Heat::kHot);
				Womb::Pop("尻", "＋＋", Womb::Col(255, 120, 130, 1.0f));
				Later(1.6f, [] { Spank::Hit(Spank::kGrope, 0.5f); Voice(RE::PlayerCharacter::GetSingleton(), Heat::kMild); });
				Later(3.2f, [] {
					Spank::Hit(Spank::kSuck, 0.6f);
					Voice(RE::PlayerCharacter::GetSingleton(), Heat::kMedium);
					Blush(12.0f);
					Notify("（テスト）お尻の叩き跡・胸の指の跡・吸い跡を付けた。数時間〜数日で消える");
				});
				break;
			}
			default:
				break;
			}
		}
		struct Sink : RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (!a_event || a_event->opening || a_event->menuName != RE::JournalMenu::MENU_NAME) {
					return RE::BSEventNotifyControl::kContinue;
				}
				SKSE::GetTaskInterface()->AddTask([] {
					LoadSettings(false);
					const int v = g_settings.testFilm;
					if (g_seen < 0) {
						g_seen = v;
					}
					if (v != g_seen) {
						g_seen = v;
						if (v > 0) {
							Later(1.0f, [v] { Run(v); });
							// put the MCM back to なし, so the same item can be chosen again right away
							CallStatic("MCM", "SetModSettingInt", nullptr, std::string("BFHeredity"), std::string("iTestFilm:Test"), static_cast<std::int32_t>(0));
							g_seen = 0;
						}
					}
				});
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		Sink g_sink;
	}

	void SpankAfter()
	{
		static std::mt19937 s_rng{ std::random_device{}() };
		Blush(35.0f);
		Face(13, 65, 25);
		Womb::Pop("尻", "＋＋", Womb::Col(255, 120, 130, 1.0f));
		Notify("……叩かれたお尻が、じんじんと熱い。座るたびに思い出しそう");
		if (Spank::g_level < 0.6f) {
			Spank::Hit(0.6f - Spank::g_level);
		}
		if (RE::TESDataHandler::GetSingleton()->LookupModByName("OSLAroused.esp")) {
			CallStatic("OSLAroused_ModInterface", "ModifyArousal", nullptr, static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), 30.0f, std::string("BF Heredity: spanked"));
		}
		Womb::Data d;
		{
			std::scoped_lock l(Womb::g_lock);
			d = Womb::g_data;
		}
		const float chance = std::clamp(0.35f + d.arousal / 150.0f, 0.35f, 0.9f);
		if (std::uniform_real_distribution<float>(0, 1)(s_rng) > chance || g_leak.on) {
			return;
		}
		Later(3.0f, [] {
			Notify("……え。脚のあいだが、いつの間にか……濡れている");
			Womb::Pop("蜜", "＋", Womb::Col(255, 215, 120, 1.0f));
			if (g_settings.leakTrail) {
				g_trailVar = 3;
				TrailWear(1, 2);
				Later(10.0f, [] { if (!g_leak.on && g_trailVar == 3) TrailWear(1, 3); });
				Later(45.0f, [] { if (!g_leak.on && g_trailVar == 3) { TrailOff(); g_trailVar = 0; } });
			}
			if (!FindEmptyVial()) {
				return;
			}
			if (auto msg = RE::TESForm::LookupByID(Own(PoolData::kCatchMsg))) {
				CallMethod(msg, "Message", "Show",
					[](const RE::BSScript::Variable& v) {
						if ((v.IsInt() ? v.GetSInt() : 1) != 0) {
							return;
						}
						SKSE::GetTaskInterface()->AddTask([] {
							auto pc = RE::PlayerCharacter::GetSingleton();
							if (auto vial = FindEmptyVial()) {
								CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "RemoveItem", nullptr, static_cast<RE::TESForm*>(vial), static_cast<std::int32_t>(1), true,
									static_cast<RE::TESObjectREFR*>(nullptr));
								GiveItem(PoolData::kHoneyThick, 1);
								Blush(20.0f);
								Notify("小瓶の口を当てて受ける。……叩かれて溢れた蜜が、とろりと溜まっていく");
							}
						});
					},
					0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
			}
		});
	}
	// 0.18.18: what a man with an odd wish gets in return for his seed
	void CollectAfterGift(RE::FormID a_who, float a_mul)
	{
		Later(1.5f, [a_who, a_mul] {
			if (auto a = RE::TESForm::LookupByID<RE::Actor>(a_who)) {
				g_amountMul = a_mul;
				if (g_settings.soloScene && !a->IsChild()) {
					SceneCollect(a, true);
				} else {
					CollectFrom(a);
				}
			}
		});
	}
	void GiftTuft(RE::FormID a_who)
	{
		auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
		if (!a) {
			return;
		}
		const int st = Hair::Styled() ? 2 : Hair::Stage();
		if (g_settings.hairGrowth && st < 2) {
			Notify(std::string(a->GetDisplayFullName() ? a->GetDisplayFullName() : "彼") + "「……まだ、切れるほど生えてないじゃないか。……伸びたら、また来てくれ」");
			return;
		}
		Blush(40.0f);
		Notify("物陰で裾をたくし上げ、刃をそっと当てる。……切り取った一房を、彼の掌にのせた");
		Notify("彼は一房を鼻先に寄せて、目を閉じた。「……あんたの匂いだ」");
		if (g_settings.hairGrowth) {  // a tuft, not all of it: one step shorter
			Hair::g.cutDay = std::max(Hair::g.cutDay, GameDays() - 12.0 / Hair::Speed());
			Hair::g.style = -1;
			Hair::g.lastStage = 0;
			Hair::Apply();
		}
		Womb::Pop("毛", "＋", Womb::Col(255, 200, 220, 1.0f));
		CollectAfterGift(a_who, st >= 4 ? 1.4f : st >= 3 ? 1.3f : 1.2f);
	}
	void GiftHoney(RE::FormID a_who)
	{
		auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
		if (!a) {
			return;
		}
		float       mul = 1.0f;
		std::string name;
		if (!GiveBestHoney(a, &mul, &name)) {
			Notify(std::string(a->GetDisplayFullName() ? a->GetDisplayFullName() : "彼") + "「……なんだ、持ってないのか。……採れたら、持ってきてくれ」（『蜜取りの小瓶』で採れる）");
			return;
		}
		Blush(25.0f);
		Notify("「" + name + "」の小瓶を渡すと、彼は栓を抜いて、指先にとってそっと舐めた。「……甘い」");
		Womb::Pop("蜜", "↓", Womb::Col(255, 215, 120, 1.0f));
		CollectAfterGift(a_who, mul + 0.1f);
	}

	// 0.18.18: she lets him in bare (OStim, else SexLab); what he leaves goes to Beeing Female as his


	// ------------------------------------------------------------------ 0.18.56: 敗者の胎 - the contract fighters of the Solitude arena
	// (Double Sized Solitude). Habia, the gladiator master, offers it: a woman who loses to a male gladiator goes up to his bed that
	// night - until she is with child. She fights in Habia's outfit, a bikini, an alluring outfit or her underwear only; the less she
	// wears, the more the purse. A lost bout ends before she dies (BFH stops it at 12% health, or when she yields with the
	// action key), the screen goes dark, and she wakes at night in the training hall by his bed. The arena mark on her lower belly
	// darkens on the nights she is seeded and is complete once she carries a gladiator's child.
	namespace Arena
	{
		constexpr const char* kDss = "DoubleSizedSolitude.esp";
		constexpr const char* kAsh = "Diablo II Asheara Outfit.esp";
		struct Man
		{
			const char*   name;
			const char*   epithet;
			std::uint32_t combat, resident, ref;
			int           floor;  // 0 basement, 1 first, 2 second
			const char*   lose;   // when she is down
			const char*   night;  // in his bed
			const char*   after;  // the morning
		};
		inline const Man kMen[] = {
			{ "ティスンフ・ゴールドストライダー", "金の脚", 0x34020D, 0x2A2543, 0x2A2547, 0,
				"「勝負ありだ。……契約は覚えてるな？　今夜、俺の寝床に上がれ」",
				"「闘技場じゃ逃げ足自慢だが――寝床じゃ逃がさないぜ。脚、開け」",
				"「腹に俺の種を抱えたまま、次も戦うんだろ？　……楽しみにしてる」" },
			{ "鉄槌のロリグ", "鉄槌", 0x2B6A7D, 0x2A2544, 0x2A2548, 0,
				"「はっ、軽い軽い。……今夜は槌じゃなく、別のもんで打ち込んでやる」",
				"「ほら、尻を上げろ。……鉄槌のロリグの種だ、ありがたく受けろ」",
				"「昨夜はよく鳴いたな。……腹が膨らむまで、何度でも負けに来い」" },
			{ "森の狩人ボルラロス", "森の狩人", 0x2B6A7F, 0x2A2545, 0x2A2549, 0,
				"「仕留めた獲物は、狩人のものだ。……今夜、俺の寝床で待っている」",
				"「狩人は獲物を急がない。……奥まで、ゆっくりと、何度でも注ぐ」",
				"「よく眠れたか。……お前の腹で、俺の子が根を張るといい」" },
			{ "猛獣使いセリニス・マノン", "猛獣使い", 0x2B6A81, 0x2A769B, 0x2A76A0, 1,
				"「いい子だ、もう暴れるな。……今夜は俺が、お前を手懐けてやる」",
				"「首輪はいらないな。……ほら、自分から腰を振れ。いい子だ」",
				"「よく躾いた。……次に負けたら、もっと深くまで仕込んでやる」" },
			{ "狂乱のウルフィンヒルド", "狂乱", 0x2B6A83, 0x2A769D, 0x2A76A2, 2,
				"「ハハハッ！　倒れたな！　――今夜は戦斧より激しく、てめえを抉ってやる！」",
				"「泣いても止まらねえぞ！　孕むまで、朝まで、注ぎ込んでやる！」",
				"「……まだ脚が震えてるじゃねえか。次も負けろよ、女」" },
		};
		constexpr int kN = static_cast<int>(std::size(kMen));
		constexpr std::uint32_t kHabia = 0x16BCF9;
		constexpr std::uint32_t kPlayerMark = 0x07B2B1, kSpawnMark = 0x2B1946;
		constexpr std::uint32_t kFloorMark[] = { 0x1C29C2, 0x1C29C3, 0x1C29C4 };
		constexpr std::uint32_t kFaction = 0xF31, kInfo = 0xF34, kQuest = 0xF35;

		struct S
		{
			bool  contract = false;
			int   wins = 0, losses = 0, nights = 0, pend = -1, mark = 0, done = 0;
			float seedDay = -100.0f;
			int   lost[kN]{};
		};
		S                  g;
		std::atomic<bool>* g_win = nullptr;
		std::atomic<RE::FormID> g_habia{ 0 };
		int                g_page = 0;   // 0 menu, 1 the rules, 2 pick a man
		int                g_sel = 0;
		std::atomic<bool>  g_fight{ false };
		RE::FormID         g_opp = 0, g_back = 0;
		int                g_oppIdx = -1;
		float              g_mult = 1.0f;
		std::uint32_t      g_gen = 0;
		bool               g_wasEssential = false;
		RE::FormID         g_nightHim = 0;

		RE::TESForm* Pc() { return RE::PlayerCharacter::GetSingleton(); }
		bool Present() { return RE::TESDataHandler::GetSingleton()->LookupModByName(kDss) != nullptr; }
		template <class T> T* Dss(std::uint32_t a_local) { return RE::TESDataHandler::GetSingleton()->LookupForm<T>(a_local, kDss); }
		void Save()
		{
			auto put = [](const char* k, float v) { CallStatic("StorageUtil", "SetFloatValue", nullptr, Pc(), std::string("BFH.Arena.") + k, v); };
			put("Contract", g.contract ? 1.0f : 0.0f);
			put("Wins", float(g.wins));
			put("Losses", float(g.losses));
			put("Nights", float(g.nights));
			put("Pend", float(g.pend));
			put("Mark", float(g.mark));
			put("Done", float(g.done));
			put("SeedDay", g.seedDay);
			for (int i = 0; i < kN; ++i) put(std::format("Lost{}", i).c_str(), float(g.lost[i]));
		}
		void Load()
		{
			g = S{};
			auto get = [](const char* k, float d, std::function<void(float)> f) {
				CallStatic("StorageUtil", "GetFloatValue", [f](const RE::BSScript::Variable& v) { f(v.IsFloat() ? v.GetFloat() : 0.0f); }, Pc(), std::string("BFH.Arena.") + k, d);
			};
			get("Contract", 0.0f, [](float x) { g.contract = x > 0.5f; });
			get("Wins", 0.0f, [](float x) { g.wins = int(x); });
			get("Losses", 0.0f, [](float x) { g.losses = int(x); });
			get("Nights", 0.0f, [](float x) { g.nights = int(x); });
			get("Pend", -1.0f, [](float x) { g.pend = int(x); });
			get("Mark", 0.0f, [](float x) { g.mark = int(x); });
			get("Done", 0.0f, [](float x) { g.done = int(x); });
			get("SeedDay", -100.0f, [](float x) { g.seedDay = x; });
			for (int i = 0; i < kN; ++i) get(std::format("Lost{}", i).c_str(), 0.0f, [i](float x) { g.lost[i] = int(x); });
			g_fight = false;
			Later(3.0f, [] { if (g.mark > 0) Spank::MarkSet(g.mark); });
		}
		void Objective(int a_i, bool a_done)
		{
			auto q = QuestOf(kQuest);
			if (!q) return;
			if (!q->IsRunning()) CallMethod(q, "Quest", "Start", nullptr);
			if (a_done) CallMethod(q, "Quest", "SetObjectiveCompleted", nullptr, static_cast<std::int32_t>(a_i), true);
			else CallMethod(q, "Quest", "SetObjectiveDisplayed", nullptr, static_cast<std::int32_t>(a_i), true, false);
		}
		// who is a gladiator (for her book)
		int IndexOf(RE::FormID a)
		{
			auto act = RE::TESForm::LookupByID<RE::Actor>(a);
			auto base = act && act->GetActorBase() ? act->GetActorBase()->GetFormID() : a;
			for (int i = 0; i < kN; ++i) {
				auto r = Dss<RE::TESNPC>(kMen[i].resident), c = Dss<RE::TESNPC>(kMen[i].combat);
				if ((r && r->GetFormID() == base) || (c && c->GetFormID() == base)) return i;
			}
			return -1;
		}
		std::string Tag(RE::FormID a)
		{
			const int i = IndexOf(a);
			if (i < 0) return {};
			static const char* kF[] = { "地下1階", "1階", "2階" };
			return std::format("剣闘士・{}", kF[kMen[i].floor]);
		}
		// what she wears: 0 not allowed, else the purse multiplier x10
		int Attire()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto body = pc->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody);
			auto upper = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectARMO>(0x80A, kAsh);
			auto upper2 = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectARMO>(0x80B, kAsh);
			const int lv = Allure::Level();
			if (lv >= 4) return 20;  // underwear only (or nothing)
			if (lv == 3) return 15;  // bikini / half naked
			if (lv == 2) return 13;  // alluring
			if (body && (body == upper || body == upper2)) return 10;
			return 0;
		}
		void GiveOutfit()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			int got = 0;
			for (std::uint32_t id : { 0x80Au, 0x809u, 0x807u, 0x808u }) {
				if (auto a = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectARMO>(id, kAsh)) {
					CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "AddItem", nullptr, static_cast<RE::TESForm*>(a), static_cast<std::int32_t>(1), true);
					++got;
				}
			}
			Notify(got ? "ハビアから、契約闘士の装束を受け取った" : "（装束のMOD「Diablo II Asheara Outfit」が見つからない）");
		}
		void Accept()
		{
			g.contract = true;
			g.mark = std::max(g.mark, 1);
			Save();
			GiveOutfit();
			Spank::MarkSet(1);
			Blush(30.0f);
			Notify("ハビア「よし。……下腹に、闘技場の印を入れておいたよ。これで客にも一目で分かる」");
			Womb::Push("♥ 契約闘士 ♥", "男の剣闘士に負ければ、その夜は勝者の寝床へ。孕むまで――", Womb::Col(230, 120, 150, 1.0f));
			Objective(0, false);
			Log("arena: contract signed");
		}
		// ---- the bout
		void EndFight(bool a_won, bool a_yield);
		void Watch(std::uint32_t a_gen)
		{
			if (a_gen != g_gen || !g_fight) return;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto opp = RE::TESForm::LookupByID<RE::Actor>(g_opp);
			if (!pc) return;
			auto hp = [](RE::Actor* a) {
				auto av = a->AsActorValueOwner();
				const float mx = std::max(1.0f, av->GetPermanentActorValue(RE::ActorValue::kHealth));
				return av->GetActorValue(RE::ActorValue::kHealth) / mx;
			};
			if (hp(pc) <= 0.12f || pc->IsBleedingOut()) {
				EndFight(false, false);
				return;
			}
			if (!opp || opp->IsDead() || hp(opp) <= 0.12f) {
				EndFight(true, false);
				return;
			}
			Later(0.25f, [a_gen] { Watch(a_gen); });
		}
		void Start(int a_i)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || g_fight) return;
			const int at = Attire();
			if (!at) {
				Notify("ハビア「契約違反だよ。鎧は脱ぎな。渡した装束か、ビキニか、色っぽいのか――下着だけでもいい」");
				return;
			}
			auto npc = Dss<RE::TESNPC>(kMen[a_i].combat);
			auto pm = Dss<RE::TESObjectREFR>(kPlayerMark);
			if (!npc || !pm) {
				Notify("（円形劇場が見つからない。Double Sized Solitude は入っている？）");
				return;
			}
			g_mult = at / 10.0f;
			g_oppIdx = a_i;
			if (auto back = pc->PlaceObjectAtMe(RE::TESForm::LookupByID<RE::TESBoundObject>(0x3B), false)) g_back = back->GetFormID();
			Notify(std::format("ハビア「今日の相手は{}。勝てば{}ゴールド。負ければ――分かってるね」", kMen[a_i].name, static_cast<int>((300 + kMen[a_i].floor * 250) * g_mult)));
			Fade(2.0f);
			const auto gen = ++g_gen;
			Later(1.3f, [a_i, gen] {
				auto pc = RE::PlayerCharacter::GetSingleton();
				auto pm = Dss<RE::TESObjectREFR>(kPlayerMark);
				if (!pc || !pm || gen != g_gen) return;
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "MoveTo", nullptr, pm, 0.0f, 0.0f, 0.0f, true);
				Later(3.0f, [a_i, gen] {
					auto pc = RE::PlayerCharacter::GetSingleton();
					auto sm = Dss<RE::TESObjectREFR>(kSpawnMark);
					auto npc = Dss<RE::TESNPC>(kMen[a_i].combat);
					if (!pc || !npc || gen != g_gen) return;
					RE::NiPointer<RE::TESObjectREFR> r = sm ? sm->PlaceObjectAtMe(npc, false) : pc->PlaceObjectAtMe(npc, false);
					auto opp = r ? r->As<RE::Actor>() : nullptr;
					if (!opp) return;
					if (!sm) CallMethod(r.get(), "ObjectReference", "MoveTo", nullptr, static_cast<RE::TESObjectREFR*>(pc), 0.0f, 900.0f, 0.0f, true);
					g_opp = opp->GetFormID();
					if (auto b = pc->GetActorBase()) {
						g_wasEssential = b->IsEssential();
						CallMethod(b, "ActorBase", "SetEssential", nullptr, true);
					}
					Notify("――観衆が沸く。「契約闘士だ！」「負けろ、負けちまえ！」");
					Objective(1, false);
					Later(3.0f, [gen] {
						auto opp = RE::TESForm::LookupByID<RE::Actor>(g_opp);
						auto pc = RE::PlayerCharacter::GetSingleton();
						if (!opp || !pc || gen != g_gen) return;
						Notify("ハビア「――始め！」");
						CallMethod(opp, "Actor", "StartCombat", nullptr, static_cast<RE::Actor*>(pc));
						g_fight = true;
						Watch(gen);
					});
				});
			});
			Log("arena: bout with {} (purse x{:.1f})", kMen[a_i].name, g_mult);
		}
		void Cleanup()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (auto b = pc ? pc->GetActorBase() : nullptr) CallMethod(b, "ActorBase", "SetEssential", nullptr, g_wasEssential);
			if (auto opp = RE::TESForm::LookupByID<RE::Actor>(g_opp)) {
				CallMethod(opp, "ObjectReference", "Disable", nullptr, false);
				CallMethod(opp, "ObjectReference", "Delete", nullptr);
			}
			g_opp = 0;
		}
		void GoBack()
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (auto back = RE::TESForm::LookupByID<RE::TESObjectREFR>(g_back); back && pc) {
				CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "MoveTo", nullptr, back, 0.0f, 0.0f, 0.0f, true);
				CallMethod(back, "ObjectReference", "Delete", nullptr);
			}
			g_back = 0;
		}
		void Night(int a_i);
		void EndFight(bool a_won, bool a_yield)
		{
			if (!g_fight.exchange(false)) return;
			++g_gen;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto opp = RE::TESForm::LookupByID<RE::Actor>(g_opp);
			if (opp) {
				CallMethod(opp, "Actor", "StopCombat", nullptr);
				CallMethod(opp, "Actor", "SetActorValue", nullptr, std::string("Aggression"), 0.0f);
			}
			if (pc) {
				CallMethod(static_cast<RE::Actor*>(pc), "Actor", "StopCombat", nullptr);
				CallMethod(static_cast<RE::Actor*>(pc), "Actor", "RestoreActorValue", nullptr, std::string("Health"), 9999.0f);
			}
			const int i = g_oppIdx;
			if (i < 0) return;
			const Man& m = kMen[i];
			if (a_won) {
				const int purse = static_cast<int>((300 + m.floor * 250) * g_mult);
				++g.wins;
				Save();
				Notify(std::format("――{}が膝をついた。勝者、契約闘士！　観衆がどよめく", m.name));
				Later(2.0f, [purse] { Gold(purse); Notify(std::format("賞金 {}ゴールド", purse)); });
				Later(5.0f, [] { Fade(2.0f); Later(1.3f, [] { Cleanup(); GoBack(); }); });
				Log("arena: won against {}", m.name);
				return;
			}
			++g.losses;
			++g.lost[i];
			g.pend = i;
			Save();
			Blush(50.0f);
			Notify(a_yield ? "……剣を落とした。「……降参、します」　観衆が沸き立つ" : "……脚が、もう立たない。――勝負あり。観衆の歓声が降ってくる");
			Later(2.5f, [i] { Notify(std::string(kMen[i].name) + kMen[i].lose); });
			Later(5.5f, [i] { Notify("ハビア「契約どおりだ。……今夜、" + std::string(kMen[i].name) + "の寝床へ上がりな」"); Objective(1, true); Objective(2, false); });
			Later(9.0f, [i] {
				Fade(4.0f);
				Later(1.4f, [i] { Cleanup(); GoBack(); Night(i); });
			});
			Log("arena: lost to {}{}", m.name, a_yield ? " (yielded)" : "");
		}
		bool GiveUp()
		{
			if (!g_fight) return false;
			SKSE::GetTaskInterface()->AddTask([] { EndFight(false, true); });
			return true;
		}
		bool Fighting() { return g_fight; }
		// ---- the night in his bed
		void Night(int a_i)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto mk = Dss<RE::TESObjectREFR>(kFloorMark[kMen[a_i].floor]);
			if (!pc) return;
			if (auto cal = RE::Calendar::GetSingleton(); cal && cal->gameHour && cal->gameHour->value < 21.0f && cal->gameHour->value > 5.0f) cal->gameHour->value = 21.0f;
			if (mk) CallMethod(static_cast<RE::TESObjectREFR*>(pc), "ObjectReference", "MoveTo", nullptr, mk, 0.0f, 0.0f, 0.0f, true);
			Later(3.0f, [a_i] {
				auto pc = RE::PlayerCharacter::GetSingleton();
				RE::Actor* him = Dss<RE::Actor>(kMen[a_i].ref);
				if (!him) {  // not his placed ref: anyone of his base nearby
					auto base = Dss<RE::TESNPC>(kMen[a_i].resident);
					if (auto pl = RE::ProcessLists::GetSingleton()) {
						for (auto& h : pl->highActorHandles) {
							auto a = h.get();
							if (a && base && a->GetActorBase() == base) { him = a.get(); break; }
						}
					}
				}
				if (!him || !pc) {
					Notify("（" + std::string(kMen[a_i].name) + "が見つからない。訓練所で彼に話しかけて）");
					return;
				}
				CallMethod(static_cast<RE::TESObjectREFR*>(him), "ObjectReference", "MoveTo", nullptr, static_cast<RE::TESObjectREFR*>(pc), 60.0f, 0.0f, 0.0f, true);
				g_nightHim = him->GetFormID();
				Notify("……夜の訓練所。" + std::string(kMen[a_i].name) + "の寝床で、彼が待っていた");
				Later(2.5f, [a_i] { Notify(std::string(kMen[a_i].name) + kMen[a_i].night); });
				Later(3.5f, [a_i] {
					auto pc = RE::PlayerCharacter::GetSingleton();
					auto him = RE::TESForm::LookupByID<RE::Actor>(g_nightHim);
					if (!pc || !him) return;
					Body::g_rawWho = g_nightHim;
					Blush(45.0f);
					if (!SpankFlow::Begin(g_nightHim, true, "vaginalsex", true)) Escalate::Warp({ him, pc }, "vaginalsex", true, g_nightHim);  // 0.18.60: the loser is spanked first
					Log("arena: the night with {}", kMen[a_i].name);
				});
			});
		}
		void OnSceneEnd(RE::FormID a)
		{
			if (!g_nightHim || a != g_nightHim || g.pend < 0) return;
			const int i = g.pend;
			g_nightHim = 0;
			g.pend = -1;
			++g.nights;
			g.seedDay = static_cast<float>(DaysNow());
			if (g.mark < 2) g.mark = 2;
			Spank::MarkSet(Lact::Pregnant() ? 3 : 2);
			Save();
			Objective(2, true);
			Objective(3, false);
			Later(4.0f, [] { Notify("……下腹の印が、熱い。……さっきより、色が濃くなっている"); });
			Later(9.0f, [i] { Notify(std::string(kMen[i].name) + kMen[i].after); });
		}
		bool IsNightHim(RE::FormID a) { return g_nightHim && a == g_nightHim; }
		// ---- every few seconds
		void Tick()
		{
			if (!Present()) return;
			// Habia gets the faction that shows the topic
			static int s_n = 0;
			if (++s_n % 3 == 0) {
				auto fac = RE::TESForm::LookupByID<RE::TESFaction>(Own(kFaction));
				auto base = Dss<RE::TESNPC>(kHabia);
				if (fac && base) {
					if (auto pl = RE::ProcessLists::GetSingleton()) {
						for (auto& h : pl->highActorHandles) {
							auto a = h.get();
							if (a && a->GetActorBase() == base && !a->IsInFaction(fac)) {
								CallMethod(a.get(), "Actor", "SetFactionRank", nullptr, fac, static_cast<std::int32_t>(0));
								g_habia = a->GetFormID();
								Log("arena: Habia found ({:08X})", a->GetFormID());
							}
						}
					}
				}
			}
			if (!g.contract) return;
			// the mark: dark the day after a night, back to faint; complete once she carries
			const bool preg = Lact::Pregnant();
			const int want = preg && g.nights > 0 ? 3 : (DaysNow() - g.seedDay < 1.0 ? 2 : 1);
			if (want != g.mark) {
				g.mark = want;
				Spank::MarkSet(want);
				if (want == 3 && !g.done) {
					g.done = 1;
					Objective(3, true);
					Womb::Push("♥ 剣闘士の子を孕んだ ♥", "下腹の印が咲き切った。闘技場の歓声が、まだ耳の奥に残っている", Womb::Col(255, 120, 170, 1.0f));
				}
				Save();
			}
		}
		// ---- Habia's talk
		void Close() { if (g_win) g_win->store(false); }
		void Open(RE::FormID a_who)
		{
			if (!g_win || g_fight) return;
			g_habia = a_who;
			g_page = 0;
			g_sel = 0;
			g_win->store(true);
		}
		inline const char* kRules[] = {
			"ハビア「ここの男どもには古い慣わしがあってね。負かした女闘士は、その晩、勝者の寝床に上がる。――孕むまで、だよ」",
			"「呑むなら賞金は上乗せ。呑まないなら普通の剣闘士として戦えばいい。どっちを選んでも、あたしは止めない」",
			"「強い男の種は高く売れる。剣闘士の子は戦士の家が欲しがるし、勝った男は箔が付く。契約試合の日は、客の入りが三倍さ」",
			"「契約闘士は鎧を着けない。決まりだよ。渡す装束か、ビキニか、色っぽいのか――下着だけでも構わない。脱ぐほど賞金は増える」",
			"「一つ、賭けを公平にするため。鉄で固めた女に誰も賭けない。肌を晒して斬り結ぶから、客は金を出す」",
			"「二つ、印が見えるように。契約した女の下腹には闘技場の印を入れる。孕めば印の色が変わる――それも客の楽しみさ」",
			"「三つ、負けを誤魔化せないように。斬られた跡も、汗も、震える脚も、全部見られる。降参するなら、その体で降参しな」",
			"（試合中、行動キーで「降参」できる。体力が尽きる前に、試合は止められる）",
		};
		void __stdcall Render()
		{
			const auto vp = KKMenu::MainViewportSize();
			if (vp.x <= 0) return;
			std::vector<std::pair<int, std::string>> rows;
			std::string head = "ハビア「何だい。契約の話かい？」";
			if (g_page == 1) {
				head = "ハビア ― 契約の決まり";
				rows.push_back({ 10, g.contract ? "分かった" : "契約を受ける" });
				if (!g.contract) rows.push_back({ -1, "……やめておく" });
			} else if (g_page == 2) {
				head = "ハビア「相手を選びな。負けたら――分かってるね」";
				for (int i = 0; i < kN; ++i) {
					static const char* kF[] = { "地下1階", "1階", "2階" };
					rows.push_back({ 20 + i, std::format("{}（{}）{}", kMen[i].name, kF[kMen[i].floor], g.lost[i] ? std::format("　負け {}回", g.lost[i]) : std::string()) });
				}
				rows.push_back({ -1, "やめておく" });
			} else {
				rows.push_back({ 1, g.contract ? "契約の決まりを、もう一度" : "契約について聞く" });
				if (g.contract) rows.push_back({ 2, "契約試合を組んで" });
				rows.push_back({ -1, "やめておく" });
			}
			const float s = vp.y / 1080.0f, rowH = 38.0f * s, w = 760.0f * s;
			const float textH = g_page == 1 ? 30.0f * s * static_cast<float>(std::size(kRules)) + 10.0f * s : 0.0f;
			const float headH = 50.0f * s;
			const int   n = static_cast<int>(rows.size());
			const float h = headH + textH + rowH * n + 14.0f * s;
			const KKMenu::ImVec2 pos{ vp.x * 0.5f - w * 0.5f, std::max(10.0f, vp.y * 0.62f - h * 0.5f) };
			KKMenu::SetNextWindowPos(pos);
			KKMenu::SetNextWindowSize(KKMenu::ImVec2{ w, h });
			if (!KKMenu::BeginFlags("##BFH_Arena", 431)) { KKMenu::End(); return; }
			auto dl = KKMenu::WindowDrawList();
			const auto mouse = KKMenu::MousePos();
			const bool click = KKMenu::MouseClicked();
			KKMenu::AddRectFilled(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(26, 10, 12, 0.93f));
			KKMenu::AddRect(dl, pos, KKMenu::ImVec2{ pos.x + w, pos.y + h }, Womb::Col(230, 150, 90, 0.95f), 2.0f * s);
			SharpText(dl, KKMenu::ImVec2{ pos.x + 16.0f * s, pos.y + 12.0f * s }, 22.0f * s, Womb::Col(255, 215, 170, 1.0f), head);
			if (g_page == 1) {
				for (int i = 0; i < static_cast<int>(std::size(kRules)); ++i)
					SharpText(dl, KKMenu::ImVec2{ pos.x + 18.0f * s, pos.y + headH + 30.0f * s * i }, 17.0f * s, i == 7 ? Womb::Col(200, 190, 180, 1.0f) : Womb::Col(250, 238, 228, 1.0f), kRules[i]);
			}
			g_sel = std::clamp(g_sel, 0, n - 1);
			if (KKMenu::KeyPressed(516)) g_sel = (g_sel + 1) % n;
			if (KKMenu::KeyPressed(515)) g_sel = (g_sel + n - 1) % n;
			int chosen = -2;
			for (int r = 0; r < n; ++r) {
				const float y = pos.y + headH + textH + rowH * r;
				const bool  hov = mouse.x >= pos.x && mouse.x <= pos.x + w && mouse.y >= y && mouse.y < y + rowH;
				if (hov) g_sel = r;
				if (r == g_sel) KKMenu::AddRectFilled(dl, KKMenu::ImVec2{ pos.x + 6.0f * s, y + 2.0f * s }, KKMenu::ImVec2{ pos.x + w - 6.0f * s, y + rowH - 2.0f * s }, Womb::Col(170, 80, 50, 0.85f));
				SharpText(dl, KKMenu::ImVec2{ pos.x + 20.0f * s, y + 7.0f * s }, 21.0f * s, rows[r].first >= 0 ? Womb::Col(255, 245, 235, 1.0f) : Womb::Col(200, 185, 175, 1.0f), rows[r].second);
				if (hov && click) chosen = rows[r].first;
			}
			if (KKMenu::KeyPressed(525) || KKMenu::KeyPressed(615)) chosen = rows[g_sel].first;
			const bool esc = KKMenu::KeyPressed(526);
			KKMenu::End();
			if (esc) chosen = -1;
			if (chosen == -2) return;
			if (chosen == -1) { Close(); return; }
			if (chosen == 1 || chosen == 2) { g_page = chosen; g_sel = 0; return; }
			if (chosen == 10) {
				Close();
				if (!g.contract) SKSE::GetTaskInterface()->AddTask([] { Accept(); });
				return;
			}
			if (chosen >= 20) {
				Close();
				SKSE::GetTaskInterface()->AddTask([i = chosen - 20] { Start(i); });
			}
		}
		void Init()
		{
			if (KKMenu::Installed()) {
				g_win = KKMenu::AddWindow(Render);
				if (g_win) g_win->store(false);
			}
		}
	}

	void RawScene(RE::FormID a_who)
	{
		auto a = RE::TESForm::LookupByID<RE::Actor>(a_who);
		if (!a) {
			return;
		}
		Body::g_rawWho = a_who;
		Body::g_rawDone = false;
		Blush(25.0f);
		auto done = [a_who] {
			Later(2.0f, [a_who] {
				Body::g_rawWho = 0;
				if (!Body::g_rawDone.exchange(false)) {
					return;
				}
				auto pc = RE::PlayerCharacter::GetSingleton();
				auto him = RE::TESForm::LookupByID<RE::Actor>(a_who);
				auto ctrl = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0x182A, "BeeingFemale.esm");
				if (him && ctrl) {
					CallMethod(ctrl, "FWController", "AddSperm", nullptr, static_cast<RE::Actor*>(pc), him, 1.0f);
					Log("raw: {:08X} finished inside -> Beeing Female", a_who);
				}
				DonorCount(him);
			});
		};
		if (RE::TESDataHandler::GetSingleton()->LookupModByName("OStim.esp")) {
			std::vector<RE::Actor*> actors{ a, RE::PlayerCharacter::GetSingleton() };
			CallStatic(
				"OLibrary", "GetRandomSceneWithAction",
				[a_who, done](const RE::BSScript::Variable& v) {
					const std::string scene = v.IsString() ? std::string(v.GetString()) : std::string();
					auto npc = RE::TESForm::LookupByID<RE::Actor>(a_who);
					if (scene.empty() || !npc) {
						Notify("OStim に合うアニメーションが見つかりません");
						return;
					}
					std::vector<RE::Actor*> act{ npc, RE::PlayerCharacter::GetSingleton() };
					CallStatic(
						"OThread", "QuickStart",
						[done](const RE::BSScript::Variable& t) {
							const int tid = t.IsInt() ? t.GetSInt() : -1;
							if (tid < 0) {
								return;
							}
							WaitWhile([tid](std::function<void(bool)> a_answer) {
								CallStatic("OThread", "IsRunning", [a_answer](const RE::BSScript::Variable& r) { a_answer(r.IsBool() && r.GetBool()); }, static_cast<std::int32_t>(tid));
							},
								done);
						},
						act, scene, static_cast<RE::TESObjectREFR*>(nullptr));
				},
				actors, std::string("vaginalsex"));
			return;
		}
		auto sl = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xD62, "SexLab.esm");
		if (!sl) {
			return;
		}
		RE::Actor* none = nullptr;
		Body::g_rawDone = true;  // SexLab gives no per-actor climax to us: count it as inside
		CallMethod(sl, "SexLabFramework", "QuickStart",
			[a_who, done](const RE::BSScript::Variable&) {
				Later(4.0f, [a_who, done] {
					WaitWhile([a_who](std::function<void(bool)> a_answer) {
						auto sl2 = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESQuest>(0xD62, "SexLab.esm");
						CallMethod(sl2, "SexLabFramework", "IsActorActive", [a_answer](const RE::BSScript::Variable& r) { a_answer(r.IsBool() && r.GetBool()); },
							RE::TESForm::LookupByID<RE::Actor>(a_who));
					},
						done);
				});
			},
			static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton()), a, none, none, none, none, std::string("BFHRaw"), std::string("Vaginal"));
	}

	// ------------------------------------------------------------------ startup
	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			Video::g_log = [](const char* a_s) { Log("{}", a_s); };
			LoadSettings();
			Cutin::InstallHooks();
			if (KKMenu::Installed()) {
				KKMenu::RegisterHudElement(Cutin::DrawLetterbox);
				KKMenu::RegisterHudElement(Video::Draw);
				KKMenu::RegisterHudElement(Womb::Hud);
				KKMenu::RegisterHudElement(Shime::Hud);
				KKMenu::RegisterHudElement(Sfx::Hud);
				KKMenu::RegisterHudElement(Book::Hud);
				KKMenu::RegisterHudElement(Night::CutHud);
				KKMenu::RegisterHudElement(BookVoice::Hud);
				KKMenu::RegisterHudElement(Photo::Hud);
				KKMenu::AddSectionItem("BF Heredity/体の記録", Shime::Record);
				KKMenu::AddSectionItem("BF Heredity/セレスティーヌの装い", CelLook::Menu);
				KKMenu::AddSectionItem("BF Heredity/小瓶を隠す", Stash::Menu);
				KKMenu::AddSectionItem("BF Heredity/種の標本棚・乳の棚", Shelf::Menu);
				KKMenu::AddSectionItem("BF Heredity/血統の書", Book::Menu);
				Body::Init();
				Shelf::Init();
				Quick::Init();
				Rear::Init();
				Oil::Init();
				Offer::Init();
				Kept::Init();
				Arena::Init();
				Self::Init();
				Kin::Init();
				Labor::Init();
				Book::Init();
			}
			std::thread([] {
				for (;;) {
					std::this_thread::sleep_for(50ms);
					SKSE::GetTaskInterface()->AddTask([] { Cutin::Poll(); FetusPose(); Birth::Tick(); Shime::Tick(0.05f); Sfx::Update(0.05f); });
				}
			}).detach();
			BuildSlots();
			BuildDna();
			if (auto src = SKSE::GetModCallbackEventSource()) {
				src->AddEventSink(&g_orgasmSink);
			}
			if (auto input = RE::BSInputDeviceManager::GetSingleton()) {
				input->AddEventSink(&Shime::g_input);
			}
			if (auto holder = RE::ScriptEventSourceHolder::GetSingleton()) {
				holder->AddEventSink<RE::TESEquipEvent>(&g_equip);
				holder->AddEventSink<RE::TESTopicInfoEvent>(&g_topic);
				holder->AddEventSink<RE::TESContainerChangedEvent>(&g_eggSources);
				holder->AddEventSink<RE::TESDeathEvent>(&g_eggSources);
				holder->AddEventSink<RE::TESSleepStopEvent>(&g_balSleep);
				holder->AddEventSink<RE::TESActivateEvent>(&Hideout::g_activate);
				if (auto ui = RE::UI::GetSingleton()) {
					ui->AddEventSink<RE::MenuOpenCloseEvent>(&Hideout::g_book);
					ui->AddEventSink<RE::MenuOpenCloseEvent>(&Desire::g_sink);
					ui->AddEventSink<RE::MenuOpenCloseEvent>(&Test::g_sink);
				}
			}
			if (auto idm = RE::BSInputDeviceManager::GetSingleton()) {
				idm->AddEventSink(&g_input);
			}
			if (!GetModuleHandleW(L"BeeingFemale")) {
				Log("WARNING: BeeingFemale.dll is not loaded");
			}
			std::thread(Ticker).detach();
			Log("ready");
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
			g_ready = false;
			g_lastCycle = -1;  // the state of the loaded game is learnt first, not taken for a change
			{
				std::scoped_lock l(g_absLock);
				g_absSet.clear();  // morphs live in the save; learn them again
			}
			Video::Stop();
			SKSE::GetTaskInterface()->AddTask([] { Cutin::Stop("game load"); });
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			SKSE::GetTaskInterface()->AddTask([] {
				if (auto t = RE::BSTimer::GetSingleton()) { t->SetGlobalTimeMultiplier(1.0f, true); }
				LeakStop();  // the faction lives in the save; never come back stuck in the leaking walk
				if (Photo::g_on.exchange(false)) {  // 0.18.48: a load in the middle of a photo gives the menus back
					g_photoSeduce = false;
					Allure::Seduce(false);
				}
				if (auto ui = RE::UI::GetSingleton()) ui->ShowMenus(true);
				Stash::Load();
				Spank::Load();
				Oil::Load();
				SpTitle::Load();
				Kept::Load();
				Arena::Load();
				Later(8.0f, [] { SpankFlow::Probe(); });  // 0.18.60
				Later(5.0f, [] {  // 0.18.56: the book as an item
					auto pc = RE::PlayerCharacter::GetSingleton();
					auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(0xF36));
					if (pc && it && CountOf(pc, it) == 0) {
						CallStatic("StorageUtil", "GetIntValue", [](const RE::BSScript::Variable& v) {
							if (v.IsInt() && v.GetSInt() > 0) return;
							auto pc = RE::PlayerCharacter::GetSingleton();
							auto it = RE::TESForm::LookupByID<RE::TESBoundObject>(Own(0xF36));
							if (!pc || !it) return;
							pc->AddObjectToContainer(it, nullptr, 1, nullptr);
							CallStatic("StorageUtil", "SetIntValue", nullptr, static_cast<RE::TESForm*>(pc), std::string("BFH.BookGiven"), static_cast<std::int32_t>(1));
							Notify("「血統の書」を手に入れた（装備から使うと開く）");
						}, static_cast<RE::TESForm*>(pc), std::string("BFH.BookGiven"), static_cast<std::int32_t>(0));
					}
				});
				Shelf::Load();
				Lact::Load();
				LoadSettings(false);
				g_previewRef = 0;  // a try-on child in that save is removed by the pool scan (by its name)
				Preview::Clear();
				Test::g_seen = g_settings.testFilm;  // a choice already sitting in the MCM does not play on load
				g_ready = true;
				for (auto& s : g_slots) {
					if (s.state == State::kApplied) {
						Refresh3D(s.actor);
						if (auto kid = RE::TESForm::LookupByID<RE::Actor>(s.actor)) KidWear::Dress(kid, s.seed);
					}
				}
				RefreshRaceLists();
			});
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse, false);
	OpenLog();
	Log("BF Heredity {} runtime={}", BFH_VERSION_STRING, REL::Module::get().version().string());
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	if (auto ser = SKSE::GetSerializationInterface()) {
		ser->SetUniqueID(kSerUid);
		ser->SetSaveCallback(OnSave);
		ser->SetLoadCallback(OnLoad);
		ser->SetRevertCallback(OnRevert);
	}
	return true;
}

#pragma once
// The womb HUD: a smallSz, living picture of what Beeing Female is doing inside her.
// Data comes from the main thread (Womb::Update); drawing happens in the menu framework's HUD callback.

namespace Womb
{
	struct Data
	{
		int         state = -1;  // Beeing Female: 0 follicular, 1 ovulation, 2 luteal, 3 menstruation, 4-7 pregnant, 8 recovery
		float       daysIn = 0.0f;  // days in this state
		int         sperm = 0;      // donors still alive inside
		int         unborn = 0;
		float       arousal = 0.0f;  // 0-100
		std::string father;          // whose child
		std::string donor;           // the latest donor
		int         donors[6]{};     // race look of the donors still inside (Womb::Race)
		int         donorN = 0;
		int         fatherLook = -1;  // race look of the child's father (Womb::Race), -1 unknown
		std::uint32_t fatherId = 0;     // father's form id (picks a stable model variant)
		std::uint32_t fatherRace = 0;   // father's race form id
		float       fhuVag = -1.0f;   // 0.18.10: Fill Her Up - how much is in her (front / back), -1 = no Fill Her Up
		float       fhuAn = -1.0f;
		float       fhuMax = 6.0f;
		// 0.18.68: whose seed is in her, by how much, and how each man's looks (up to four men)
		struct Seed
		{
			std::string name;
			int         r = 255, g = 255, b = 255;
			float       wiggle = 9.0f, tail = 10.0f, head = 2.4f, glow = 0.0f, speed = 1.0f, share = 0.0f;
		};
		Seed seeds[4];
		int  seedN = 0;
	};
	// 0.18.10: Fill Her Up amount in words
	inline const char* FhuWord(float a_amount, float a_max)
	{
		const float f = a_max > 0.0f ? a_amount / a_max : 0.0f;
		return a_amount < 0.05f ? "空っぽ" : f < 0.2f ? "少し" : f < 0.45f ? "たっぷり" : f < 0.75f ? "溢れそう" : "はち切れそう";
	}
	// how their seed looks in the HUD
	enum Race
	{
		kHuman, kOrc, kElf, kKhajiit, kArgonian, kVampire, kDaedra, kBeast
	};
	struct Look
	{
		int   r, g, b;
		float head, tail, wiggle, glow;
		const char* name;
	};
	inline const Look& LookOf(int a_race)
	{
		static const Look k[] = {
			{ 255, 255, 255, 2.2f, 9.0f, 9.0f, 0.0f, "人" },
			{ 110, 225, 140, 3.0f, 8.0f, 12.0f, 0.25f, "オーク" },
			{ 255, 236, 170, 1.8f, 12.0f, 7.0f, 0.35f, "エルフ" },
			{ 255, 180, 90, 2.4f, 10.0f, 10.0f, 0.15f, "カジート" },
			{ 90, 225, 205, 2.2f, 11.0f, 5.0f, 0.2f, "アルゴニアン" },
			{ 225, 40, 70, 2.2f, 9.0f, 8.0f, 0.4f, "吸血鬼" },
			{ 190, 95, 255, 2.6f, 9.0f, 11.0f, 0.5f, "デイドラ" },
			{ 205, 175, 140, 3.2f, 10.0f, 13.0f, 0.1f, "獣" },
		};
		return k[std::clamp(a_race, 0, 7)];
	}
	inline std::atomic<bool> g_flashReq{ false };
	// a soft tint of the orb toward the father's colours (ImGui ABGR, alpha ignored)
	inline std::uint32_t Tint(int a_race)
	{
		switch (a_race) {
		case kOrc:
			return 0xD2FFC8;  // r200 g255 b210
		case kElf:
			return 0xC8F5FF;
		case kKhajiit:
			return 0xB4DCFF;
		case kArgonian:
			return 0xF0FFC8;
		case kVampire:
			return 0xC8BEFF;
		case kDaedra:
			return 0xFFC8E6;
		case kBeast:
			return 0xC8DCF0;
		default:
			return 0xFFFFFF;
		}
	}

	inline std::mutex g_lock;
	inline Data       g_data;
	inline bool       g_show = true;
	inline std::atomic<bool> g_hideForGame{ false };  // the 締め minigame panel takes the corner while it runs
	inline float      g_scale = 1.0f;
	inline int        g_corner = 0;  // 0 bottom left, 1 bottom right, 2 top left, 3 top right

	// floating lines: "排卵しました", "受精しました" ...
	struct Toast
	{
		std::string   text;
		std::string   sub;
		std::uint32_t col;
		float         age = 0.0f;
	};
	inline std::deque<Toast> g_toasts;

	inline void Push(std::string a_text, std::string a_sub, std::uint32_t a_col)
	{
		std::scoped_lock l(g_lock);
		g_toasts.push_back({ std::move(a_text), std::move(a_sub), a_col, 0.0f });
		while (g_toasts.size() > 3) {
			g_toasts.pop_front();
		}
	}

	// 0.18.18: game-style pop-ups beside her: a big character and its pluses ("精＋＋", "快＋＋＋", "孕！")
	struct PopUp
	{
		std::string   glyph;
		std::string   plus;
		std::uint32_t col;
		float         age = 0.0f;
		float         dx = 0.0f;
	};
	inline std::deque<PopUp> g_pops;
	inline void Pop(std::string a_glyph, std::string a_plus, std::uint32_t a_col)
	{
		std::scoped_lock l(g_lock);
		const float dx = static_cast<float>(static_cast<int>(g_pops.size() % 3) - 1) * 70.0f;
		g_pops.push_back({ std::move(a_glyph), std::move(a_plus), a_col, 0.0f, dx });
		while (g_pops.size() > 5) {
			g_pops.pop_front();
		}
	}
	inline std::string Pluses(int a_n) { return a_n >= 3 ? "＋＋＋" : a_n == 2 ? "＋＋" : "＋"; }
	inline std::uint32_t Col(int r, int g, int b, float a)
	{
		return (static_cast<std::uint32_t>(std::clamp(a, 0.0f, 1.0f) * 255.0f) << 24) | (static_cast<std::uint32_t>(b) << 16) |
		       (static_cast<std::uint32_t>(g) << 8) | static_cast<std::uint32_t>(r);
	}
	inline KKMenu::ImVec2 V(float x, float y) { return { x, y }; }
	inline KKMenu::ImVec2 Bez(KKMenu::ImVec2 a, KKMenu::ImVec2 b, KKMenu::ImVec2 c, KKMenu::ImVec2 d, float t)
	{
		const float u = 1 - t;
		return { u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x,
			u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y };
	}

	// typical lengths (days) of each state, for the ring and the progress of things inside
	inline float Length(int st)
	{
		static constexpr float k[] = { 8.0f, 2.0f, 9.0f, 4.0f, 10.0f, 10.0f, 10.0f, 1.0f, 5.0f };
		return st >= 0 && st < 9 ? k[st] : 1.0f;
	}
	inline const char* Name(int st)
	{
		switch (st) {
		case 0:
			return "卵胞期";
		case 1:
			return "排卵期";
		case 2:
			return "黄体期";
		case 3:
			return "月経期";
		case 4:
			return "妊娠初期";
		case 5:
			return "妊娠中期";
		case 6:
			return "妊娠後期";
		case 7:
			return "陣痛";
		case 8:
			return "産後の回復期";
		default:
			return "";
		}
	}
	inline const char* Mood(int st, float arousal, int sperm)
	{
		switch (st) {
		case 0:
			return sperm ? "注がれた熱が、奥へ奥へと這い上がっていく……" : "胎の奥で、小さな卵が育っている";
		case 1:
			return sperm ? "熟れた卵に、男たちの精が群がっていく……" : (arousal > 60 ? "下腹部が熱を帯びて、疼いている" : "卵が降りてきた。いちばん孕みやすい時");
		case 2:
			return sperm ? "まだ誰かの熱い精が、奥で卵を探している" : "胎は静かに、次の時を待っている";
		case 3:
			return "胎がそっと、内側を清めている";
		case 4:
			return "小さな命が、胎にしがみついた";
		case 5:
			return "お腹の中で、ときどき小さく蹴られる";
		case 6:
			return "重たくて、愛おしい。もうすぐ会える";
		case 7:
			return "その時が来た……";
		case 8:
			return "胎がゆっくりと、元に戻っていく";
		default:
			return "";
		}
	}



	// the fertilised egg carries the father's blood: an aura in his race's colours
	inline void DrawZygoteAccent(void* dl, int a_race, KKMenu::ImVec2 c, float R, float s, float t)
	{
		if (a_race <= kHuman) {
			return;
		}
		const Look& L = LookOf(a_race);
		const float pulse = 0.5f + 0.5f * std::sin(t * 2.2f);
		auto        col = [&](float a) { return Col(L.r, L.g, L.b, a); };
		switch (a_race) {
		case kOrc:  // green veins pulsing outward, a fierce green rim
			for (int i = 0; i < 10; ++i) {
				const float a = i * 0.628f + 0.15f * std::sin(t * 0.7f + i);
				const float r0 = R * 0.38f, r1 = R * (0.62f + 0.08f * std::sin(t * 3.0f + i));
				KKMenu::AddLine(dl, V(c.x + std::cos(a) * r0, c.y + std::sin(a) * r0), V(c.x + std::cos(a + 0.12f) * r1, c.y + std::sin(a + 0.12f) * r1), col(0.35f + 0.3f * pulse), 1.6f * s);
			}
			KKMenu::AddCircle(dl, c, R * 0.4f, col(0.45f + 0.35f * pulse), 2.5f * s, 40);
			break;
		case kElf:  // golden motes rising
			for (int i = 0; i < 14; ++i) {
				const float ph = std::fmod(t * 0.2f + i * 0.0714f, 1.0f);
				const float x = c.x + std::sin(i * 2.3f) * R * 0.45f, y = c.y + R * 0.4f - ph * R * 0.9f;
				KKMenu::AddCircleFilled(dl, V(x, y), (1.2f + 1.2f * std::sin(i)) * s, col(0.8f * std::sin(3.14159f * ph)), 8);
			}
			KKMenu::AddCircle(dl, c, R * 0.42f, col(0.25f + 0.25f * pulse), 1.5f * s, 40);
			break;
		case kKhajiit:  // a soft furred halo
			for (int i = 0; i < 48; ++i) {
				const float a = i * 0.1309f + t * 0.1f, r0 = R * 0.4f, len = R * (0.05f + 0.04f * std::sin(i * 7.0f + t * 2.0f));
				KKMenu::AddLine(dl, V(c.x + std::cos(a) * r0, c.y + std::sin(a) * r0), V(c.x + std::cos(a) * (r0 + len), c.y + std::sin(a) * (r0 + len)), col(0.45f), 1.0f * s);
			}
			break;
		case kArgonian:  // scales shimmering in a slow ring
			for (int i = 0; i < 18; ++i) {
				const float a = i * 0.349f + t * 0.25f, r = R * 0.43f;
				const float sh = 0.5f + 0.5f * std::sin(t * 2.0f - i * 0.6f);
				KKMenu::AddCircle(dl, V(c.x + std::cos(a) * r, c.y + std::sin(a) * r), 3.0f * s, col(0.25f + 0.5f * sh), 1.2f * s, 6);
			}
			break;
		case kVampire:  // a slow crimson heartbeat around it
		{
			const float beat = std::pow(std::max(0.0f, std::sin(t * 2.6f)), 6.0f);
			KKMenu::AddCircleFilled(dl, c, R * (0.45f + 0.05f * beat), Col(120, 0, 20, 0.18f + 0.25f * beat), 40);
			KKMenu::AddCircle(dl, c, R * (0.42f + 0.06f * beat), col(0.5f + 0.4f * beat), 2.0f * s, 40);
			break;
		}
		case kDaedra:  // violet embers drifting up from a dark aura
			KKMenu::AddCircleFilled(dl, c, R * 0.5f, Col(30, 0, 40, 0.25f), 40);
			for (int i = 0; i < 16; ++i) {
				const float ph = std::fmod(t * 0.3f + i * 0.0625f, 1.0f);
				const float x = c.x + std::sin(i * 1.7f + t * 0.5f) * R * 0.35f, y = c.y + R * 0.3f - ph * R * 0.8f;
				KKMenu::AddCircleFilled(dl, V(x, y), 1.6f * s, col(0.9f * std::sin(3.14159f * ph)), 6);
			}
			KKMenu::AddCircle(dl, c, R * 0.42f, col(0.35f + 0.35f * pulse), 2.0f * s, 40);
			break;
		default:  // beasts: a warm, rough halo
			KKMenu::AddCircle(dl, c, R * 0.44f, col(0.35f + 0.3f * pulse), 3.0f * s, 24);
			break;
		}
	}

	// seed swimming in from the rim toward the egg (0.18.68: a real shape - a pearly head with its cap, a short neck and a
	// long tail the wave runs down - each man's seed faintly in his colours, in the share he has in her)
	inline void DrawSperm(void* dl, const Data& d, KKMenu::ImVec2 c, float rOut, float rIn, float s, float t)
	{
		const int n = std::min(28, 8 + d.sperm * 4);
		static const Data::Seed kNone{};
		for (int i = 0; i < n; ++i) {
			const Data::Seed* S = &kNone;
			if (d.seedN > 0) {
				float pick = std::fmod(i * 0.6180339f + 0.13f, 1.0f), acc = 0.0f;
				S = &d.seeds[d.seedN - 1];
				for (int k = 0; k < d.seedN; ++k) {
					acc += d.seeds[k].share;
					if (pick <= acc) { S = &d.seeds[k]; break; }
				}
			}
			const float a0 = i * 2.39996f;
			const float ph = std::fmod(t * 0.16f * S->speed + i * 0.137f, 1.0f);
			const float dist = rIn + (rOut - rIn) * (1.0f - ph);
			const float a = a0 + 0.35f * std::sin(t * 1.3f + i) * (1.0f - ph);
			const float ux = -std::cos(a), uy = -std::sin(a);  // heading inward
			const float vx = -uy, vy = ux;
			const float fade = std::sin(3.14159f * ph);
			const int   pr = static_cast<int>(255 * 0.62f + S->r * 0.38f), pg = static_cast<int>(255 * 0.62f + S->g * 0.38f), pb = static_cast<int>(255 * 0.62f + S->b * 0.38f);
			const auto  head = V(c.x + std::cos(a) * dist, c.y + std::sin(a) * dist);
			const float hl = 3.4f * s * (0.85f + 0.06f * S->head), hw = 2.3f * s * (0.85f + 0.06f * S->head);
			// tail: the wave runs from the neck to the tip, growing as it goes
			const float L = 24.0f * s * (S->tail / 10.0f);
			const int   seg = 14;
			KKMenu::ImVec2 prev = V(head.x - ux * hl, head.y - uy * hl);
			for (int j = 1; j <= seg; ++j) {
				const float k = static_cast<float>(j) / seg;
				const float w = std::sin(t * S->wiggle * 0.8f + i * 1.7f - k * 9.0f) * (0.5f + 4.5f * k) * s;
				const auto  p = V(head.x - ux * (hl + L * k) + vx * w, head.y - uy * (hl + L * k) + vy * w);
				KKMenu::AddLine(dl, prev, p, Col(pr, pg, pb, (0.55f - 0.4f * k) * fade), (j <= 2 ? 1.9f : 1.5f - 1.1f * k) * s);
				prev = p;
			}
			// his colour, faintly around the head
			KKMenu::AddCircleFilled(dl, head, hl * 1.9f, Col(S->r, S->g, S->b, (0.16f + S->glow * 0.4f) * fade), 12);
			// the head: an ellipse along the heading, its cap brighter, a glint
			KKMenu::ImVec2 el[12];
			for (int k = 0; k < 12; ++k) {
				const float q = 6.28318f * k / 12.0f, ex = std::cos(q) * hl, ey = std::sin(q) * hw;
				el[k] = V(head.x + ux * ex + vx * ey, head.y + uy * ex + vy * ey);
			}
			KKMenu::AddConvexPolyFilled(dl, el, 12, Col(pr, pg, pb, 0.92f * fade));
			KKMenu::ImVec2 cap[7];
			for (int k = 0; k < 7; ++k) {
				const float q = -1.5f + 3.0f * k / 6.0f, ex = hl * 0.35f + std::cos(q) * hl * 0.55f, ey = std::sin(q) * hw * 0.8f;
				cap[k] = V(head.x + ux * ex + vx * ey, head.y + uy * ex + vy * ey);
			}
			KKMenu::AddConvexPolyFilled(dl, cap, 7, Col(255, 255, 255, 0.5f * fade));
			KKMenu::AddCircleFilled(dl, V(head.x - ux * hl * 0.15f - vx * hw * 0.35f, head.y - uy * hl * 0.15f - vy * hw * 0.35f), hw * 0.3f, Col(255, 255, 255, 0.6f * fade), 6);
		}
	}
	// up to n UTF-8 characters
	inline std::string Cut(const std::string& a, int n)
	{
		std::size_t i = 0;
		int         k = 0;
		while (i < a.size() && k < n) {
			const unsigned char c = static_cast<unsigned char>(a[i]);
			i += c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
			++k;
		}
		return a.substr(0, std::min(i, a.size()));
	}

	inline void Draw(void* dl, KKMenu::ImVec2 vp, float dt, float t)
	{
		Data d;
		{
			std::scoped_lock l(g_lock);
			d = g_data;
		}
		const float s = 1.15f * g_scale * vp.y / 1080.0f;
		const float w = 330.0f * s, h = 240.0f * s, pad = 24.0f * s;
		const float x0 = (g_corner & 1) ? vp.x - w - pad : pad;
		const float y0 = (g_corner & 2) ? pad + 40.0f * s : vp.y - h - pad - 90.0f * s;
		const float pulse = 0.5f + 0.5f * std::sin(t * (2.0f + d.arousal / 40.0f));
		const float heat = std::clamp(d.arousal / 100.0f, 0.0f, 1.0f);

		// panel
		KKMenu::AddRectGradient(dl, V(x0, y0), V(x0 + w, y0 + h), Col(40, 8, 30, 0.55f), Col(40, 8, 30, 0.25f), Col(10, 0, 10, 0.05f), Col(20, 0, 15, 0.45f));
		KKMenu::AddRect(dl, V(x0, y0), V(x0 + w, y0 + h), Col(255, 150, 200, 0.25f + 0.2f * heat * pulse), 1.0f);

		// the womb: uterus, tubes, ovaries
		const KKMenu::ImVec2 c = V(x0 + 105.0f * s, y0 + 120.0f * s);
		const float          R = 46.0f * s;
		const bool           preg = d.state >= 4 && d.state <= 7;
		const float          grow = preg ? std::clamp(((d.state - 4) * 10.0f + d.daysIn) / 31.0f, 0.0f, 1.0f) : 0.0f;
		const float          Rw = R * (1.0f + 0.45f * grow);
		// the womb: an AI-painted orb (Data/BFHeredity/Orb) when present, else the drawn uterus
		const float          prog = std::clamp(d.daysIn / Length(d.state), 0.0f, 1.0f);
		static float         s_flashT = -100.0f;
		if (g_flashReq.exchange(false)) {
			s_flashT = t;
		}
		const char* orbName = d.state == 3 ? "menses" : (d.state >= 5 && d.state <= 7) ? "preg" : d.state == 4 ? (d.daysIn < 3.0f ? "morula" : "implant") : "egg";
		const float orbD = 178.0f * s;
		bool        orbOk = false;
		if (t - s_flashT < Orb::Length("flash")) {
			orbOk = Orb::Draw(dl, "flash", c.x, c.y, orbD, t - s_flashT, 1.0f, false, Tint(d.fatherLook));
		} else {
			// pregnant: the child of the father's race, growing in three steps (state 5 first / second half, then 6-7)
			if (d.state >= 5 && d.state <= 7) {
				static const char* kRaceKey[] = { "human", "orc", "elf", "khajiit", "argonian", "human", "human", "human" };
				const int   step = d.state == 5 ? (prog < 0.5f ? 1 : 2) : 3;
				const char* rk = kRaceKey[std::clamp(d.fatherLook, 0, 7)];
				char        nm[48];
				std::snprintf(nm, sizeof(nm), "fetus_%s_%d", rk, step);
				const bool  ownColours = d.fatherLook >= kOrc && d.fatherLook <= kArgonian;
				orbOk = Orb::Draw(dl, nm, c.x, c.y, orbD, t, 1.0f, true, ownColours ? 0xFFFFFFu : Tint(d.fatherLook));
				if (!orbOk) {
					std::snprintf(nm, sizeof(nm), "fetus_human_%d", step);
					orbOk = Orb::Draw(dl, nm, c.x, c.y, orbD, t, 1.0f, true, Tint(d.fatherLook));
				}
			}
			if (!orbOk) {
				orbOk = Orb::Draw(dl, orbName, c.x, c.y, orbD, t, d.state == 8 || d.state == 2 ? 0.75f : 1.0f, true, preg ? Tint(d.fatherLook) : 0xFFFFFFu);
			}
		}
		if (t - s_flashT < 2.5f) {  // 0.18.68: as it takes, the edges of her sight pulse warm and pink
			const float age = t - s_flashT, k = (1.0f - age / 2.5f) * (0.6f + 0.4f * std::sin(age * 7.5f));
			for (int i = 1; i <= 6; ++i) {
				const float m = 18.0f * s * i;
				KKMenu::AddRect(dl, V(m * 0.5f, m * 0.5f), V(vp.x - m * 0.5f, vp.y - m * 0.5f), Col(255, 80, 150, 0.06f * k), m);
			}
		}
		if (orbOk) {
			KKMenu::AddCircleFilled(dl, c, orbD * 0.62f, Col(255, 90, 160, 0.05f + 0.10f * heat * pulse), 40);  // warmth
			if (preg) {
				DrawZygoteAccent(dl, d.fatherLook, c, orbD, s, t);
			}
			if (d.sperm > 0 && d.state < 4 && t - s_flashT >= Orb::Length("flash")) {
				DrawSperm(dl, d, c, orbD * 0.47f, orbD * 0.12f, s, t);
			}
		} else {
			KKMenu::ImVec2       body[14];
			for (int i = 0; i < 14; ++i) {  // pear: wide fundus up top, narrowing to the cervix
				const float a = 3.14159f * 2.0f * i / 14.0f;
				const float sx = std::cos(a), sy = std::sin(a);
				const float narrow = sy > 0 ? 1.0f - 0.55f * sy : 1.0f;
				body[i] = V(c.x + sx * Rw * 0.95f * narrow, c.y + sy * Rw * (sy > 0 ? 1.25f : 0.8f));
			}
			const float glow = 0.35f + 0.35f * heat + (d.state == 1 ? 0.2f * pulse : 0.0f);
			const auto  wallCol = d.state == 3 ? Col(190, 40, 60, 0.75f) : Col(235, 120, 165, 0.55f + 0.25f * glow);
			KKMenu::AddCircleFilled(dl, c, Rw * 1.5f, Col(255, 90, 160, 0.08f + 0.12f * heat * pulse), 40);  // warmth
			KKMenu::AddConvexPolyFilled(dl, body, 14, wallCol);
			// inner cavity
			KKMenu::ImVec2 cav[12];
			for (int i = 0; i < 12; ++i) {
				const float a = 3.14159f * 2.0f * i / 12.0f;
				const float sx = std::cos(a), sy = std::sin(a);
				const float narrow = sy > 0 ? 1.0f - 0.7f * sy : 1.0f;
				cav[i] = V(c.x + sx * Rw * 0.62f * narrow, c.y - 4.0f * s + sy * Rw * (sy > 0 ? 0.95f : 0.5f));
			}
			KKMenu::AddConvexPolyFilled(dl, cav, 12, d.state == 3 ? Col(120, 10, 25, 0.8f) : Col(120, 30, 70, 0.75f));
			// tubes and ovaries
			const KKMenu::ImVec2 tl = V(c.x - Rw * 0.8f, c.y - Rw * 0.55f), tr = V(c.x + Rw * 0.8f, c.y - Rw * 0.55f);
			const KKMenu::ImVec2 ol = V(c.x - Rw * 1.75f, c.y - Rw * 0.1f), orr = V(c.x + Rw * 1.75f, c.y - Rw * 0.1f);
			const KKMenu::ImVec2 l1 = V(c.x - Rw * 1.3f, c.y - Rw * 1.2f), l2 = V(c.x - Rw * 1.9f, c.y - Rw * 0.9f);
			KKMenu::AddBezierCubic(dl, tl, l1, l2, ol, Col(235, 120, 165, 0.8f), 4.0f * s);
			KKMenu::AddBezierCubic(dl, tr, V(c.x + Rw * 1.3f, c.y - Rw * 1.2f), V(c.x + Rw * 1.9f, c.y - Rw * 0.9f), orr, Col(235, 120, 165, 0.8f), 4.0f * s);
			KKMenu::AddCircleFilled(dl, ol, 10.0f * s, Col(245, 170, 200, 0.9f));
			KKMenu::AddCircleFilled(dl, orr, 10.0f * s, Col(245, 170, 200, 0.9f));

				// the egg
			KKMenu::ImVec2 egg = ol;
			bool           showEgg = false;
			if (d.state == 0) {  // a follicle swelling on the ovary
				KKMenu::AddCircleFilled(dl, V(ol.x, ol.y - 4.0f * s), (3.0f + 6.0f * prog) * s, Col(255, 230, 180, 0.6f + 0.3f * prog));
			} else if (d.state == 1) {  // released, drifting down the tube
				egg = Bez(ol, l2, l1, tl, std::min(1.0f, prog * 1.1f));
				showEgg = true;
			} else if (d.state == 2) {
				egg = V(c.x, c.y - Rw * 0.2f);
				showEgg = prog < 0.5f;
			}
			if (showEgg) {
				KKMenu::AddCircleFilled(dl, egg, (12.0f + 4.0f * pulse) * s, Col(255, 220, 140, 0.18f));
				KKMenu::AddCircleFilled(dl, egg, 6.0f * s, Col(255, 236, 190, 0.95f));
			}
			// sperm swimming up from the cervix toward the egg (or the fundus)
			if (d.sperm > 0 && d.state < 4) {
				const int            n = std::min(14, 4 + d.sperm * 3);
				const KKMenu::ImVec2 cx = V(c.x, c.y + Rw * 1.15f);
				const KKMenu::ImVec2 goal = showEgg ? egg : V(c.x, c.y - Rw * 0.35f);
				for (int i = 0; i < n; ++i) {
					const float ph = std::fmod(t * 0.18f + i * 0.137f, 1.0f);
					const float wig = std::sin(t * 9.0f + i * 2.1f) * 5.0f * s * (1.0f - ph);
					const float ox = (std::fmod(i * 0.618f, 1.0f) - 0.5f) * 30.0f * s * (1.0f - ph);
					const auto  p = V(cx.x + (goal.x - cx.x) * ph + wig + ox, cx.y + (goal.y - cx.y) * ph);
					const float dx = (goal.x - cx.x), dy = (goal.y - cx.y), dl2 = std::sqrt(dx * dx + dy * dy) + 1e-3f;
					KKMenu::AddLine(dl, p, V(p.x - dx / dl2 * 9.0f * s - wig * 0.6f, p.y - dy / dl2 * 9.0f * s), Col(255, 255, 255, 0.55f), 1.2f * s);
					KKMenu::AddCircleFilled(dl, p, 2.2f * s, Col(255, 255, 255, 0.85f), 8);
				}
			}
			// the child
			if (preg) {
				const auto  fc = V(c.x, c.y - Rw * 0.05f);
				const float fr = (5.0f + 30.0f * grow) * s;
				const float beat = std::pow(std::max(0.0f, std::sin(t * 7.5f)), 8.0f);
				KKMenu::AddCircleFilled(dl, fc, fr * 1.5f, Col(255, 200, 220, 0.18f + 0.12f * beat));
				KKMenu::AddCircleFilled(dl, fc, fr, Col(255, 210, 200, 0.85f));
				KKMenu::AddCircleFilled(dl, V(fc.x + fr * 0.35f, fc.y - fr * 0.45f), fr * 0.45f, Col(255, 220, 210, 0.9f));
				KKMenu::AddCircleFilled(dl, V(fc.x - fr * 0.2f, fc.y + fr * 0.1f), fr * 0.12f + 1.5f * s, Col(255, 80, 120, 0.4f + 0.6f * beat));  // heart
			}

		}

		// cycle ring around the womb
		{
			const int   order[4] = { 3, 0, 1, 2 };
			float       total = 0;
			for (int i : order) {
				total += Length(i);
			}
			const float rr = orbOk ? orbD * 0.54f : Rw * 2.25f;
			float       a0 = -3.14159f * 0.5f;
			for (int i : order) {
				const float span = 6.28318f * Length(i) / total;
				const auto  col = i == 3 ? Col(200, 50, 70, 0.7f) : i == 0 ? Col(240, 150, 190, 0.6f) : i == 1 ? Col(255, 215, 120, 0.9f) : Col(170, 120, 220, 0.6f);
				const int   segs = 10;
				for (int k = 0; k < segs; ++k) {
					const float a = a0 + span * k / segs, b = a0 + span * (k + 1) / segs - 0.01f;
					KKMenu::AddLine(dl, V(c.x + std::cos(a) * rr, c.y + std::sin(a) * rr), V(c.x + std::cos(b) * rr, c.y + std::sin(b) * rr), col,
						(d.state == i ? 5.0f : 3.0f) * s);
				}
				if (d.state == i) {
					const float m = a0 + span * prog;
					KKMenu::AddCircleFilled(dl, V(c.x + std::cos(m) * rr, c.y + std::sin(m) * rr), (5.0f + 2.0f * pulse) * s, Col(255, 255, 255, 0.95f));
				}
				a0 += span;
			}
		}

		// words
		const float tx = x0 + 215.0f * s;
		char        buf[160];
		KKMenu::AddText(dl, 22.0f * s, V(tx, y0 + 18.0f * s), Col(255, 190, 220, 0.95f), Name(d.state));
		std::snprintf(buf, sizeof(buf), "%d日目", static_cast<int>(d.daysIn) + 1);
		KKMenu::AddText(dl, 15.0f * s, V(tx, y0 + 46.0f * s), Col(255, 230, 240, 0.7f), buf);
		if (preg && !d.father.empty() && d.state == 4 && d.daysIn < 1.0f) {  // 0.18.68: the first day
			KKMenu::AddText(dl, 14.0f * s, V(tx, y0 + 76.0f * s), Col(255, 210, 225, 0.9f), "卵を貫いたのは");
			KKMenu::AddText(dl, 17.0f * s, V(tx, y0 + 96.0f * s), Col(255, 240, 200, 0.95f), d.father.c_str());
			KKMenu::AddText(dl, 14.0f * s, V(tx, y0 + 120.0f * s), Col(255, 210, 225, 0.9f), "の熱い種");
		} else if (preg && !d.father.empty()) {
			KKMenu::AddText(dl, 14.0f * s, V(tx, y0 + 76.0f * s), Col(255, 210, 225, 0.9f), "宿しているのは");
			KKMenu::AddText(dl, 17.0f * s, V(tx, y0 + 96.0f * s), Col(255, 240, 200, 0.95f), d.father.c_str());
			std::snprintf(buf, sizeof(buf), "の子%s", d.unborn > 1 ? "（ふたり以上）" : "");
			KKMenu::AddText(dl, 14.0f * s, V(tx, y0 + 120.0f * s), Col(255, 210, 225, 0.9f), buf);
		} else if (d.sperm > 0 && d.state < 4) {
			KKMenu::AddText(dl, 13.0f * s, V(tx, y0 + 72.0f * s), Col(255, 200, 225, 0.9f), "奥で蠢く精");
			if (d.seedN > 0) {  // 0.18.68: each man, his colour and his share
				for (int k = 0; k < std::min(3, d.seedN); ++k) {
					const auto& S = d.seeds[k];
					const float ly = y0 + (92.0f + 17.0f * k) * s;
					KKMenu::AddCircleFilled(dl, V(tx + 5.0f * s, ly + 8.0f * s), 4.5f * s, Col(S.r, S.g, S.b, 0.95f), 10);
					KKMenu::AddText(dl, 11.0f * s, V(tx + 13.0f * s, ly + 1.0f * s), Col(255, 235, 240, 0.9f), Cut(S.name, 6).c_str());
					std::snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(S.share * 100.0f + 0.5f));
					KKMenu::AddText(dl, 12.0f * s, V(x0 + w - 36.0f * s, ly), Col(S.r, S.g, S.b, 0.95f), buf);
				}
			} else if (!d.donor.empty()) {
				KKMenu::AddText(dl, 14.0f * s, V(tx, y0 + 96.0f * s), Col(255, 220, 200, 0.75f), d.donor.c_str());
			}
		}
		std::snprintf(buf, sizeof(buf), "昂り %d", static_cast<int>(d.arousal));
		KKMenu::AddRectFilled(dl, V(tx, y0 + 150.0f * s), V(tx + 80.0f * s, y0 + 156.0f * s), Col(80, 30, 60, 0.6f));
		KKMenu::AddRectFilled(dl, V(tx, y0 + 150.0f * s), V(tx + 80.0f * s * heat, y0 + 156.0f * s), Col(255, 90 + static_cast<int>(60 * pulse), 150, 0.9f));
		KKMenu::AddText(dl, 13.0f * s, V(tx, y0 + 160.0f * s), Col(255, 220, 235, 0.7f), buf);
		// 0.18.10: Fill Her Up - how full she is, front and back
		if (d.fhuVag >= 0.0f) {
			const float fx = tx + 92.0f * s, fw = 70.0f * s;
			const float fv = std::clamp(d.fhuVag / std::max(d.fhuMax, 0.1f), 0.0f, 1.0f);
			const float fa = std::clamp(d.fhuAn / std::max(d.fhuMax, 0.1f), 0.0f, 1.0f);
			KKMenu::AddRectFilled(dl, V(fx, y0 + 146.0f * s), V(fx + fw, y0 + 150.0f * s), Col(80, 60, 70, 0.6f));
			KKMenu::AddRectFilled(dl, V(fx, y0 + 146.0f * s), V(fx + fw * fv, y0 + 150.0f * s), Col(255, 245, 235, 0.95f));
			KKMenu::AddRectFilled(dl, V(fx, y0 + 153.0f * s), V(fx + fw, y0 + 157.0f * s), Col(80, 60, 70, 0.6f));
			KKMenu::AddRectFilled(dl, V(fx, y0 + 153.0f * s), V(fx + fw * fa, y0 + 157.0f * s), Col(235, 225, 255, 0.95f));
			std::snprintf(buf, sizeof(buf), "満ち 前%.1f・後%.1f", d.fhuVag, std::max(0.0f, d.fhuAn));
			KKMenu::AddText(dl, 13.0f * s, V(fx, y0 + 160.0f * s), Col(255, 235, 240, 0.75f), buf);
		}
		// a whispered line under the picture
		KKMenu::AddText(dl, 14.0f * s, V(x0 + 14.0f * s, y0 + h - 26.0f * s), Col(255, 225, 238, 0.65f + 0.25f * pulse * heat), Mood(d.state, d.arousal, d.sperm));

		// toasts, centre of the screen: rise and fade
		std::scoped_lock l(g_lock);
		float            ty = vp.y * 0.30f;
		for (auto it = g_toasts.begin(); it != g_toasts.end();) {
			it->age += dt;
			const float life = 5.5f;
			if (it->age > life) {
				it = g_toasts.erase(it);
				continue;
			}
			const float in = std::clamp(it->age / 0.6f, 0.0f, 1.0f), out = std::clamp((life - it->age) / 1.2f, 0.0f, 1.0f);
			const float a = in * out;
			const float rise = (1.0f - in) * 30.0f * s + it->age * 4.0f * s;
			const float size = (34.0f + 6.0f * (1.0f - in)) * s;
			const float approxW = size * 0.95f * static_cast<float>(it->text.size()) / 3.0f;  // UTF-8 Japanese: 3 bytes a character
			const float px = vp.x * 0.5f - approxW * 0.5f;
			KKMenu::AddRectGradient(dl, V(px - 60.0f * s, ty - rise - 8.0f * s), V(px + approxW + 60.0f * s, ty - rise + size + 30.0f * s), Col(30, 0, 20, 0.0f),
				Col(30, 0, 20, 0.0f), Col(30, 0, 20, 0.45f * a), Col(30, 0, 20, 0.45f * a));
			KKMenu::AddText(dl, size, V(px + 2.0f * s, ty - rise + 2.0f * s), Col(0, 0, 0, 0.5f * a), it->text.c_str());
			KKMenu::AddText(dl, size, V(px, ty - rise), (it->col & 0x00FFFFFFu) | (static_cast<std::uint32_t>(a * 255.0f) << 24), it->text.c_str());
			if (!it->sub.empty()) {
				const float sub = 17.0f * s;
				const float sw = sub * 0.95f * static_cast<float>(it->sub.size()) / 3.0f;
				KKMenu::AddText(dl, sub, V(vp.x * 0.5f - sw * 0.5f, ty - rise + size + 6.0f * s), Col(255, 230, 240, 0.85f * a), it->sub.c_str());
			}
			ty += size + 46.0f * s;
			++it;
		}
	}

	inline std::atomic_bool g_popArt{ true };  // 0.18.42: hand-lettered pops
	inline std::wstring SfxDir() { return (std::filesystem::current_path() / L"Data" / L"SKSE" / L"Plugins" / L"BFHeredity" / L"sfx").wstring() + L"\\"; }
	inline std::wstring PopPath(const std::string& a_glyph)
	{
		const auto* u = reinterpret_cast<const unsigned char*>(a_glyph.c_str());
		std::uint32_t cp = 0;
		if (u[0] >= 0xE0 && u[0] < 0xF0 && u[1] && u[2]) cp = ((u[0] & 0x0F) << 12) | ((u[1] & 0x3F) << 6) | (u[2] & 0x3F);
		if (!cp) return {};
		wchar_t buf[16];
		std::swprintf(buf, 16, L"g%X.png", cp);
		return SfxDir() + buf;
	}
	inline void* PopTex(const std::string& a_glyph)
	{
		const auto p = PopPath(a_glyph);
		return p.empty() ? nullptr : BodyTex::Get(p);
	}
	inline void DrawPops(void* dl, KKMenu::ImVec2 vp, float dt)
	{
		std::scoped_lock l(g_lock);
		const float s = std::clamp(vp.y / 1080.0f, 0.6f, 2.0f) * std::clamp(g_scale, 0.6f, 1.6f);
		int         i = 0;
		for (auto it = g_pops.begin(); it != g_pops.end(); ++i) {
			it->age += dt;
			const float life = 2.2f;
			if (it->age > life) {
				it = g_pops.erase(it);
				continue;
			}
			const float k = it->age;
			// pop: overshoot then settle; rise slowly; fade at the end
			const float in = std::clamp(k / 0.18f, 0.0f, 1.0f);
			const float scale = in < 1.0f ? 0.4f + 0.9f * in : 1.0f + 0.25f * std::exp(-9.0f * (k - 0.18f)) * std::cos(18.0f * (k - 0.18f));
			const float a = std::clamp((life - k) / 0.5f, 0.0f, 1.0f) * std::clamp(k / 0.08f, 0.0f, 1.0f);
			const float big = 78.0f * s * scale, smallSz = 40.0f * s * scale;
			const float cx = vp.x * 0.64f + it->dx * s, cy = vp.y * 0.40f - k * 38.0f * s - static_cast<float>(i % 2) * 24.0f * s;
			const auto  A = [a](float m) { return static_cast<std::uint32_t>(std::clamp(a * m, 0.0f, 1.0f) * 255.0f) << 24; };
			const std::uint32_t rgb = it->col & 0x00FFFFFFu;
			// a soft burst behind
			KKMenu::AddCircleFilled(dl, V(cx + big * 0.45f, cy + big * 0.5f), big * (0.75f + 0.35f * in), rgb | A(0.18f * (1.0f - std::clamp(k / 0.9f, 0.0f, 1.0f)) + 0.06f), 40);
			KKMenu::AddCircle(dl, V(cx + big * 0.45f, cy + big * 0.5f), big * (0.6f + 1.1f * std::clamp(k / 0.5f, 0.0f, 1.0f)), rgb | A(0.55f * (1.0f - std::clamp(k / 0.5f, 0.0f, 1.0f))), 3.0f * s, 40);
			// 0.18.42: the hand-lettered sprite of the glyph (sfx/g<codepoint>.png), else the plain text as before
			if (void* tex = g_popArt.load() ? PopTex(it->glyph) : nullptr) {
				int iw = 1, ih = 1;
				BodyTex::Size(PopPath(it->glyph), iw, ih);
				const float h = big * 1.45f, w = h * static_cast<float>(iw) / static_cast<float>(std::max(ih, 1));
				KKMenu::AddImage(dl, tex, V(cx - w * 0.12f, cy - h * 0.18f), V(cx - w * 0.12f + w, cy - h * 0.18f + h), 0x00FFFFFFu | A(1.0f));
				if (!it->plus.empty() && k > 0.12f) {
					const float pk = std::clamp((k - 0.12f) / 0.15f, 0.0f, 1.0f);
					const bool  bang = it->plus.find("！") != std::string::npos;
					const std::wstring pp = SfxDir() + (bang ? L"bang.png" : L"plus.png");
					if (void* pt = BodyTex::Get(pp)) {
						int n = 0;
						for (auto c = reinterpret_cast<const unsigned char*>(it->plus.c_str()); *c; ++c) n += (*c & 0xC0) != 0x80;
						const float ps = smallSz * 1.1f;
						for (int j = 0; j < n; ++j) {
							const float qx = cx - w * 0.12f + w * 0.92f + j * ps * 0.62f, qy = cy + big * 0.28f - (1.0f - pk) * 14.0f * s - (j % 2) * 6.0f * s;
							KKMenu::AddImage(dl, pt, V(qx, qy), V(qx + ps, qy + ps), rgb | A(pk));
						}
					}
				}
				++it;
				continue;
			}
			// the character: a dark outline, a glow, then the colour
			const KKMenu::ImVec2 p = V(cx, cy);
			for (int ox = -1; ox <= 1; ++ox) {
				for (int oy = -1; oy <= 1; ++oy) {
					if (ox || oy) {
						KKMenu::AddText(dl, big, V(p.x + ox * 3.5f * s, p.y + oy * 3.5f * s), Col(40, 0, 25, 0.85f * a), it->glyph.c_str());
					}
				}
			}
			KKMenu::AddText(dl, big * 1.04f, V(p.x - big * 0.02f, p.y - big * 0.02f), rgb | A(0.35f), it->glyph.c_str());
			KKMenu::AddText(dl, big, p, 0x00FFFFFFu | A(1.0f), it->glyph.c_str());
			KKMenu::AddText(dl, big, V(p.x, p.y + big * 0.08f), rgb | A(0.55f), it->glyph.c_str());
			// the pluses, a little later and to the right
			if (!it->plus.empty() && k > 0.12f) {
				const float pk = std::clamp((k - 0.12f) / 0.15f, 0.0f, 1.0f);
				const KKMenu::ImVec2 q = V(cx + big * 0.95f, cy + big * 0.32f - (1.0f - pk) * 14.0f * s);
				for (int ox = -1; ox <= 1; ox += 2) {
					KKMenu::AddText(dl, smallSz, V(q.x + ox * 2.5f * s, q.y + 2.5f * s), Col(40, 0, 25, 0.8f * a * pk), it->plus.c_str());
				}
				KKMenu::AddText(dl, smallSz, q, rgb | A(pk), it->plus.c_str());
			}
			++it;
		}
	}

	inline void __stdcall Hud()
	{
		static auto s_last = std::chrono::steady_clock::now();
		static auto s_start = s_last;
		const auto  now = std::chrono::steady_clock::now();
		const float dt = std::clamp(std::chrono::duration<float>(now - s_last).count(), 0.0f, 0.1f);
		s_last = now;
		const float t = std::chrono::duration<float>(now - s_start).count();
		auto        dl = KKMenu::ForegroundDrawList();
		const auto  vp = KKMenu::MainViewportSize();
		if (!dl || vp.x <= 0.0f) {
			return;
		}
		int st;
		{
			std::scoped_lock l(g_lock);
			st = g_data.state;
		}
		if (g_show && st >= 0 && !g_hideForGame.load()) {
			Draw(dl, vp, dt, t);
		}
		DrawPops(dl, vp, dt);
	}
}

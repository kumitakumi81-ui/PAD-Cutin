#pragma once
// Minimal binding to SKSE Menu Framework 3 (QTR-Modding/SKSE-Menu-Framework-3-API, LGPL-2.1): only the calls this plugin
// uses, resolved by name from SKSEMenuFramework.dll exactly as the official header does. Everything is a no-op when the
// framework is not loaded.

namespace KKMenu
{
	struct ImVec2
	{
		float x, y;
	};

	using RenderFunction = void(__stdcall*)();

	inline HMODULE Module()
	{
		static HMODULE m = GetModuleHandleW(L"SKSEMenuFramework");
		return m;
	}

	// The framework's font atlas only bakes ImGui's Japanese range (common kanji + kana). Spell the few characters this
	// plugin uses that fall outside it in kana / plain marks, so nothing turns into "?".
	inline const char* J(const char* a_text)
	{
		if (!a_text) return a_text;
		static const std::pair<const char*, const char*> kMap[] = {
			// 0.18.11: race names saved in Simplified Chinese on older DNA bottles (longest first)
			{ "布莱顿人", "ブレトン" }, { "诺德人", "ノルド" }, { "帝国人", "インペリアル" }, { "红卫人", "レッドガード" }, { "高精灵", "アルトマー" },
			{ "暗精灵", "ダンマー" }, { "木精灵", "ボズマー" }, { "亚龙人", "アルゴニアン" }, { "虎人", "カジート" }, { "兽人", "オーク" },
			{ "媚", "び" }, { "烙", "らく" }, { "疼", "うず" }, { "煽", "あお" }, { "覗", "のぞ" }, { "軋", "きし" },
			{ "剃", "そ" }, { "叩", "たた" }, { "噛", "か" }, { "囁", "ささや" }, { "娼", "しょう" }, { "繋", "つな" },
			{ "腿", "もも" }, { "蝋", "ろう" }, { "跪", "ひざまず" }, { "錨", "いかり" }, { "頬", "ほお" }, { "頷", "うなず" },
			{ "★", "＊" }, { "☆", "・" }, { "♪", "〜" }, { "…", "..." }, { "―", "ー" }, { "●", "・" }, { "○", "・" }
		};
		bool hit = false;
		for (auto& [from, to] : kMap) {
			if (std::strstr(a_text, from)) { hit = true; break; }
		}
		if (!hit) return a_text;
		thread_local std::string ring[16];
		thread_local int         slot = 0;
		std::string&             out = ring[slot++ & 15];
		out = a_text;
		for (auto& [from, to] : kMap) {
			const std::size_t fl = std::strlen(from), tl = std::strlen(to);
			for (std::size_t pos = 0; (pos = out.find(from, pos)) != std::string::npos; pos += tl) out.replace(pos, fl, to);
		}
		return out.c_str();
	}

	template <class T>
	T Fn(const char* a_name)
	{
		auto m = Module();
		return m ? reinterpret_cast<T>(GetProcAddress(m, a_name)) : nullptr;
	}

	inline bool Installed() { return Module() != nullptr; }

	// the framework's main window; its first member is std::atomic<bool> IsOpen
	inline void OpenMainWindow()
	{
		static auto f = Fn<void* (*)()>("GetMainWindow");
		if (auto w = f ? f() : nullptr) {
			reinterpret_cast<std::atomic<bool>*>(w)->store(true);
		}
	}

	// A free-standing window that runs a render function wrapped in Begin/End; returns its IsOpen flag.
	inline std::atomic<bool>* AddWindow(RenderFunction a_render)
	{
		static auto f = Fn<void* (*)(RenderFunction)>("AddWindow");
		auto        w = f ? f(a_render) : nullptr;
		return w ? reinterpret_cast<std::atomic<bool>*>(w) : nullptr;
	}

	inline bool Begin(const char* a_name)
	{
		static auto f = Fn<bool (*)(const char*, bool*, int)>("igBegin");
		return f && f(J(a_name), nullptr, 0);
	}

	inline void End()
	{
		static auto f = Fn<void (*)()>("igEnd");
		if (f) {
			f();
		}
	}

	inline void AddSectionItem(const char* a_path, RenderFunction a_render)
	{
		static auto f = Fn<void (*)(const char*, RenderFunction)>("AddSectionItem");
		if (f) {
			f(a_path, a_render);
		}
	}

	inline bool Checkbox(const char* a_label, bool* a_v)
	{
		static auto f = Fn<bool (*)(const char*, bool*)>("igCheckbox");
		return f && f(J(a_label), a_v);
	}

	inline bool SliderFloat(const char* a_label, float* a_v, float a_min, float a_max, const char* a_fmt = "%.2f")
	{
		static auto f = Fn<bool (*)(const char*, float*, float, float, const char*, int)>("igSliderFloat");
		return f && f(J(a_label), a_v, a_min, a_max, a_fmt, 0);
	}

	inline bool SliderInt(const char* a_label, int* a_v, int a_min, int a_max, const char* a_fmt = "%d")
	{
		static auto f = Fn<bool (*)(const char*, int*, int, int, const char*, int)>("igSliderInt");
		return f && f(J(a_label), a_v, a_min, a_max, a_fmt, 0);
	}

	inline void Text(const char* a_text)
	{
		static auto f = Fn<void (*)(const char*, const char*)>("igTextUnformatted");
		if (f) {
			f(J(a_text), nullptr);
		}
	}

	inline void TextWrapped(const char* a_text)
	{
		static auto f = Fn<void (*)(const char*, va_list)>("igTextWrappedV");
		if (f) {
			const char* t = J(a_text);
			f("%s", reinterpret_cast<va_list>(&t));  // x64: a va_list is a pointer to the argument slots
		}
	}

	inline void SeparatorText(const char* a_label)
	{
		static auto f = Fn<void (*)(const char*)>("igSeparatorText");
		if (f) {
			f(J(a_label));
		}
	}

	inline bool Button(const char* a_label)
	{
		static auto f = Fn<bool (*)(const char*, const ImVec2)>("igButton");
		return f && f(J(a_label), ImVec2{ 0, 0 });
	}

	inline void SameLine()
	{
		static auto f = Fn<void (*)(float, float)>("igSameLine");
		if (f) {
			f(0.0f, -1.0f);
		}
	}

	inline void Spacing()
	{
		static auto f = Fn<void (*)()>("igSpacing");
		if (f) {
			f();
		}
	}

	inline bool CollapsingHeader(const char* a_label, bool a_openByDefault)
	{
		static auto f = Fn<bool (*)(const char*, int)>("igCollapsingHeader_TreeNodeFlags");
		return f && f(J(a_label), a_openByDefault ? (1 << 5) : 0);  // ImGuiTreeNodeFlags_DefaultOpen
	}

	inline void Tooltip(const char* a_text)
	{
		static auto hovered = Fn<bool (*)(int)>("igIsItemHovered");
		static auto tip = Fn<void (*)(const char*, va_list)>("igSetTooltipV");
		if (hovered && tip && hovered(0)) {
			const char* t = J(a_text);
			tip("%s", reinterpret_cast<va_list>(&t));
		}
	}

	inline void BeginDisabled(bool a_disabled)
	{
		static auto f = Fn<void (*)(bool)>("igBeginDisabled");
		if (f) {
			f(a_disabled);
		}
	}

	inline void EndDisabled()
	{
		static auto f = Fn<void (*)()>("igEndDisabled");
		if (f) {
			f();
		}
	}

	// ---- HUD drawing (cut-in letterbox)
	using HudCallback = void(__stdcall*)();

	inline std::int64_t RegisterHudElement(HudCallback a_cb)
	{
		static auto f = Fn<std::int64_t (*)(HudCallback)>("RegisterHudElement");
		return f ? f(a_cb) : 0;
	}

	inline void* ForegroundDrawList()
	{
		static auto f = Fn<void* (*)()>("igGetForegroundDrawList_Nil");
		return f ? f() : nullptr;
	}

	// ImGuiViewport: ImGuiID ID; int Flags; ImVec2 Pos; ImVec2 Size; ...
	inline ImVec2 MainViewportSize()
	{
		static auto f = Fn<void* (*)()>("igGetMainViewport");
		auto        vp = f ? static_cast<char*>(f()) : nullptr;
		return vp ? *reinterpret_cast<ImVec2*>(vp + 16) : ImVec2{ 0, 0 };
	}

	inline void AddRectFilled(void* a_list, ImVec2 a_min, ImVec2 a_max, std::uint32_t a_col)
	{
		static auto f = Fn<void (*)(void*, const ImVec2, const ImVec2, std::uint32_t, float, int)>("ImDrawList_AddRectFilled");
		if (f && a_list) {
			f(a_list, a_min, a_max, a_col, 0.0f, 0);
		}
	}

	// ImGui 1.90: ImTextureID is a void* (the D3D11 backend's ID3D11ShaderResourceView*)
	inline void AddImage(void* a_list, void* a_tex, ImVec2 a_min, ImVec2 a_max, std::uint32_t a_col)
	{
		static auto f = Fn<void (*)(void*, void*, const ImVec2, const ImVec2, const ImVec2, const ImVec2, std::uint32_t)>("ImDrawList_AddImage");
		if (f && a_list && a_tex) {
			f(a_list, a_tex, a_min, a_max, ImVec2{ 0, 0 }, ImVec2{ 1, 1 }, a_col);
		}
	}

	inline void AddRect(void* a_list, ImVec2 a_min, ImVec2 a_max, std::uint32_t a_col, float a_thickness)
	{
		static auto f = Fn<void (*)(void*, const ImVec2, const ImVec2, std::uint32_t, float, int, float)>("ImDrawList_AddRect");
		if (f && a_list) {
			f(a_list, a_min, a_max, a_col, 4.0f, 0, a_thickness);
		}
	}

	inline void AddTriangleFilled(void* a_list, ImVec2 a_p1, ImVec2 a_p2, ImVec2 a_p3, std::uint32_t a_col)
	{
		static auto f = Fn<void (*)(void*, const ImVec2, const ImVec2, const ImVec2, std::uint32_t)>("ImDrawList_AddTriangleFilled");
		if (f && a_list) {
			f(a_list, a_p1, a_p2, a_p3, a_col);
		}
	}

	// colours per corner: upper-left, upper-right, bottom-right, bottom-left
	inline void AddRectGradient(void* a_list, ImVec2 a_min, ImVec2 a_max, std::uint32_t a_ul, std::uint32_t a_ur, std::uint32_t a_br, std::uint32_t a_bl)
	{
		static auto f = Fn<void (*)(void*, const ImVec2, const ImVec2, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t)>(
			"ImDrawList_AddRectFilledMultiColor");
		if (f && a_list) {
			f(a_list, a_min, a_max, a_ul, a_ur, a_br, a_bl);
		}
	}

	// true / false: the current ImGui font has / lacks every one of these code points; nullopt: cannot tell (an older
	// framework without the two exports, or no font yet). Only valid inside a frame (a render or HUD callback).
	// ImWchar is 16 or 32 bit depending on the build; a code point below 0x10000 passed as 32 bit reads the same in both.
	inline bool GlyphQueryAvailable() { return Fn<void* (*)()>("igGetFont") && Fn<const void* (*)(void*, std::uint32_t)>("ImFont_FindGlyphNoFallback"); }

	inline std::optional<bool> FontHasGlyphs(std::initializer_list<std::uint32_t> a_codepoints)
	{
		static auto font = Fn<void* (*)()>("igGetFont");
		static auto find = Fn<const void* (*)(void*, std::uint32_t)>("ImFont_FindGlyphNoFallback");
		void*       f = font && find ? font() : nullptr;
		if (!f) {
			return std::nullopt;
		}
		for (auto c : a_codepoints) {
			if (!find(f, c)) {
				return false;
			}
		}
		return true;
	}

	// text in the current (Japanese-capable) font at any size
	inline void AddText(void* a_list, float a_size, ImVec2 a_pos, std::uint32_t a_col, const char* a_text)
	{
		static auto font = Fn<void* (*)()>("igGetFont");
		static auto f = Fn<void (*)(void*, const void*, float, const ImVec2, std::uint32_t, const char*, const char*, float, const void*)>(
			"ImDrawList_AddText_FontPtr");
		if (f && font && a_list) {
			f(a_list, font(), a_size, a_pos, a_col, J(a_text), nullptr, 0.0f, nullptr);
		}
	}

	inline void AddCircleFilled(void* a_list, ImVec2 a_c, float a_r, std::uint32_t a_col, int a_seg = 32)
	{
		static auto f = Fn<void (*)(void*, const ImVec2, float, std::uint32_t, int)>("ImDrawList_AddCircleFilled");
		if (f && a_list) {
			f(a_list, a_c, a_r, a_col, a_seg);
		}
	}

	inline void AddCircle(void* a_list, ImVec2 a_c, float a_r, std::uint32_t a_col, float a_thickness, int a_seg = 32)
	{
		static auto f = Fn<void (*)(void*, const ImVec2, float, std::uint32_t, int, float)>("ImDrawList_AddCircle");
		if (f && a_list) {
			f(a_list, a_c, a_r, a_col, a_seg, a_thickness);
		}
	}

	inline void AddLine(void* a_list, ImVec2 a_a, ImVec2 a_b, std::uint32_t a_col, float a_thickness)
	{
		static auto f = Fn<void (*)(void*, const ImVec2, const ImVec2, std::uint32_t, float)>("ImDrawList_AddLine");
		if (f && a_list) {
			f(a_list, a_a, a_b, a_col, a_thickness);
		}
	}

	inline void AddBezierCubic(void* a_list, ImVec2 a_p1, ImVec2 a_p2, ImVec2 a_p3, ImVec2 a_p4, std::uint32_t a_col, float a_thickness)
	{
		static auto f = Fn<void (*)(void*, const ImVec2, const ImVec2, const ImVec2, const ImVec2, std::uint32_t, float, int)>("ImDrawList_AddBezierCubic");
		if (f && a_list) {
			f(a_list, a_p1, a_p2, a_p3, a_p4, a_col, a_thickness, 0);
		}
	}

	inline void AddConvexPolyFilled(void* a_list, const ImVec2* a_pts, int a_n, std::uint32_t a_col)
	{
		static auto f = Fn<void (*)(void*, const ImVec2*, int, std::uint32_t)>("ImDrawList_AddConvexPolyFilled");
		if (f && a_list) {
			f(a_list, a_pts, a_n, a_col);
		}
	}

	inline void AddImageUV(void* a_list, void* a_tex, ImVec2 a_min, ImVec2 a_max, ImVec2 a_uv0, ImVec2 a_uv1, std::uint32_t a_col)
	{
		static auto f = Fn<void (*)(void*, void*, const ImVec2, const ImVec2, const ImVec2, const ImVec2, std::uint32_t)>("ImDrawList_AddImage");
		if (f && a_list && a_tex) {
			f(a_list, a_tex, a_min, a_max, a_uv0, a_uv1, a_col);
		}
	}

	// ---- 0.18: a free window with custom drawing (体の記録)
	inline bool BeginFlags(const char* a_name, int a_flags)
	{
		static auto f = Fn<bool (*)(const char*, bool*, int)>("igBegin");
		return f && f(J(a_name), nullptr, a_flags);
	}
	inline void SetNextWindowPos(ImVec2 a_pos)
	{
		static auto f = Fn<void (*)(const ImVec2, int, const ImVec2)>("igSetNextWindowPos");
		if (f) f(a_pos, 1, ImVec2{ 0, 0 });
	}
	inline void SetNextWindowSize(ImVec2 a_size)
	{
		static auto f = Fn<void (*)(const ImVec2, int)>("igSetNextWindowSize");
		if (f) f(a_size, 1);
	}
	inline void* WindowDrawList()
	{
		static auto f = Fn<void* (*)()>("igGetWindowDrawList");
		return f ? f() : nullptr;
	}
	inline ImVec2 MousePos()
	{
		static auto f = Fn<void (*)(ImVec2*)>("igGetMousePos");
		ImVec2      p{ -1, -1 };
		if (f) f(&p);
		return p;
	}
	inline bool MouseClicked()
	{
		static auto f = Fn<bool (*)(int, bool)>("igIsMouseClicked_Bool");
		return f && f(0, false);
	}
	inline bool KeyPressed(int a_key)
	{
		static auto f = Fn<bool (*)(int, bool)>("igIsKeyPressed_Bool");
		return f && f(a_key, false);
	}
	inline void SetCursorScreenPos(ImVec2 a_pos)
	{
		static auto f = Fn<void (*)(const ImVec2)>("igSetCursorScreenPos");
		if (f) f(a_pos);
	}
	inline bool Selectable(const char* a_label, bool a_sel)
	{
		static auto f = Fn<bool (*)(const char*, bool, int, const ImVec2)>("igSelectable_Bool");
		return f && f(J(a_label), a_sel, 0, ImVec2{ 0, 0 });
	}
	inline void PushItemWidth(float a_w)
	{
		static auto f = Fn<void (*)(float)>("igPushItemWidth");
		if (f) f(a_w);
	}
	inline void PopItemWidth()
	{
		static auto f = Fn<void (*)()>("igPopItemWidth");
		if (f) f();
	}
	inline void AddImageRounded(void* a_list, void* a_tex, ImVec2 a_min, ImVec2 a_max, ImVec2 a_uv0, ImVec2 a_uv1, std::uint32_t a_col, float a_round)
	{
		static auto f = Fn<void (*)(void*, void*, const ImVec2, const ImVec2, const ImVec2, const ImVec2, std::uint32_t, float, int)>("ImDrawList_AddImageRounded");
		if (f && a_list && a_tex) f(a_list, a_tex, a_min, a_max, a_uv0, a_uv1, a_col, a_round, 0);
	}
}

#include <Windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <thread>
#include <vector>
#include <wincodec.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <cwctype>
#include <algorithm>
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "gdi32.lib")

#include "BodyTex.h"

namespace BodyTex
{
	namespace
	{
		std::mutex                                                    g_lock;
		std::unordered_map<std::wstring, ID3D11ShaderResourceView*> g_cache;
		std::unordered_set<std::wstring>                              g_failed;
		std::unordered_map<std::wstring, std::pair<int, int>>         g_size;
		int                                                           g_lastW = 0, g_lastH = 0;

		ID3D11ShaderResourceView* Load(const std::wstring& a_path)
		{
			auto dev = reinterpret_cast<ID3D11Device*>(RE::BSGraphics::Renderer::GetDevice());
			if (!dev) {
				return nullptr;
			}
			const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			IWICImagingFactory*    fac = nullptr;
			IWICBitmapDecoder*     dec = nullptr;
			IWICBitmapFrameDecode* frm = nullptr;
			IWICFormatConverter*   cvt = nullptr;
			ID3D11ShaderResourceView* srv = nullptr;
			do {
				if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&fac)))) break;
				if (FAILED(fac->CreateDecoderFromFilename(a_path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) break;
				if (FAILED(dec->GetFrame(0, &frm))) break;
				if (FAILED(fac->CreateFormatConverter(&cvt))) break;
				if (FAILED(cvt->Initialize(frm, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) break;
				UINT w = 0, h = 0;
				cvt->GetSize(&w, &h);
				if (!w || !h || w > 8192 || h > 8192) break;
				g_lastW = static_cast<int>(w), g_lastH = static_cast<int>(h);
				std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4);
				if (FAILED(cvt->CopyPixels(nullptr, w * 4, static_cast<UINT>(px.size()), px.data()))) break;
				D3D11_TEXTURE2D_DESC d{};
				d.Width = w;
				d.Height = h;
				d.MipLevels = 1;
				d.ArraySize = 1;
				d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
				d.SampleDesc.Count = 1;
				d.Usage = D3D11_USAGE_IMMUTABLE;
				d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
				D3D11_SUBRESOURCE_DATA s{ px.data(), w * 4, 0 };
				ID3D11Texture2D* tex = nullptr;
				if (FAILED(dev->CreateTexture2D(&d, &s, &tex))) break;
				dev->CreateShaderResourceView(tex, nullptr, &srv);
				tex->Release();
			} while (false);
			if (cvt) cvt->Release();
			if (frm) frm->Release();
			if (dec) dec->Release();
			if (fac) fac->Release();
			if (SUCCEEDED(co)) CoUninitialize();
			return srv;
		}
	}

	void* Get(const std::wstring& a_path)
	{
		if (a_path.empty()) {
			return nullptr;
		}
		std::scoped_lock l(g_lock);
		if (auto it = g_cache.find(a_path); it != g_cache.end()) {
			return it->second;
		}
		if (g_failed.contains(a_path)) {
			return nullptr;
		}
		auto srv = Load(a_path);
		if (srv) {
			g_cache[a_path] = srv;
			g_size[a_path] = { g_lastW, g_lastH };
		} else {
			g_failed.insert(a_path);
		}
		return srv;
	}

	void Forget(const std::wstring& a_path)
	{
		std::scoped_lock l(g_lock);
		if (auto it = g_cache.find(a_path); it != g_cache.end()) {
			if (it->second) it->second->Release();
			g_cache.erase(it);
		}
		g_failed.erase(a_path);
		g_size.erase(a_path);
	}

	void ForgetUnder(const std::wstring& a_part)
	{
		std::scoped_lock l(g_lock);
		for (auto it = g_cache.begin(); it != g_cache.end();) {
			if (it->first.find(a_part) != std::wstring::npos) {
				if (it->second) it->second->Release();
				g_size.erase(it->first);
				it = g_cache.erase(it);
			} else {
				++it;
			}
		}
	}

	std::wstring UserDir()
	{
		static std::wstring dir = [] {
			PWSTR p = nullptr;
			std::wstring d;
			if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &p)) && p) {
				d = std::wstring(p) + L"\\BFH_体の画像";
			}
			if (p) CoTaskMemFree(p);
			std::error_code ec;
			if (!d.empty()) std::filesystem::create_directories(d, ec);
			return d;
		}();
		return dir;
	}

	std::vector<std::wstring> List()
	{
		std::vector<std::wstring> out;
		std::error_code           ec;
		const auto                dir = UserDir();
		if (dir.empty()) {
			return out;
		}
		for (auto& e : std::filesystem::directory_iterator(dir, ec)) {
			if (!e.is_regular_file(ec)) continue;
			auto ext = e.path().extension().wstring();
			for (auto& c : ext) c = static_cast<wchar_t>(towlower(c));
			if (ext == L".png" || ext == L".jpg" || ext == L".jpeg" || ext == L".bmp" || ext == L".webp") {
				out.push_back(e.path().filename().wstring());
			}
		}
		std::sort(out.begin(), out.end());
		return out;
	}

	bool Exists(const std::wstring& a_path)
	{
		std::error_code ec;
		return !a_path.empty() && std::filesystem::exists(a_path, ec);
	}

	bool Size(const std::wstring& a_path, int& a_w, int& a_h)
	{
		std::scoped_lock l(g_lock);
		auto it = g_size.find(a_path);
		if (it == g_size.end()) return false;
		a_w = it->second.first, a_h = it->second.second;
		return a_w > 0 && a_h > 0;
	}
	// 0.18.44: a snapshot of the game picture (render thread): the region (0..1 of the screen) is copied out of the back buffer
	// and written as a PNG on a worker thread, so the frame does not wait for the encoder.
	namespace
	{
		template <class R = RE::BSGraphics::Renderer>
		IDXGISwapChain* SwapChain()
		{
			if constexpr (requires { R::GetCurrentRenderWindow(); }) {
				auto w = R::GetCurrentRenderWindow();
				return w ? reinterpret_cast<IDXGISwapChain*>(w->swapChain) : nullptr;
			} else {
				auto r = R::GetSingleton();
				return r ? reinterpret_cast<IDXGISwapChain*>(r->GetRuntimeData().renderWindows[0].swapChain) : nullptr;
			}
		}
		void WritePng(std::wstring a_path, std::vector<std::uint8_t> a_bgra, int a_w, int a_h)
		{
			const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			IWICImagingFactory*    fac = nullptr;
			IWICStream*            st = nullptr;
			IWICBitmapEncoder*     enc = nullptr;
			IWICBitmapFrameEncode* frm = nullptr;
			do {
				if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&fac)))) break;
				if (FAILED(fac->CreateStream(&st))) break;
				const std::wstring tmp = a_path + L".tmp";
				if (FAILED(st->InitializeFromFilename(tmp.c_str(), GENERIC_WRITE))) break;
				if (FAILED(fac->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc))) break;
				if (FAILED(enc->Initialize(st, WICBitmapEncoderNoCache))) break;
				if (FAILED(enc->CreateNewFrame(&frm, nullptr))) break;
				if (FAILED(frm->Initialize(nullptr))) break;
				if (FAILED(frm->SetSize(a_w, a_h))) break;
				WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
				if (FAILED(frm->SetPixelFormat(&pf))) break;
				if (FAILED(frm->WritePixels(a_h, a_w * 4, static_cast<UINT>(a_bgra.size()), a_bgra.data()))) break;
				if (FAILED(frm->Commit()) || FAILED(enc->Commit())) break;
				frm->Release(), frm = nullptr;
				enc->Release(), enc = nullptr;
				st->Release(), st = nullptr;
				MoveFileExW(tmp.c_str(), a_path.c_str(), MOVEFILE_REPLACE_EXISTING);
			} while (false);
			if (frm) frm->Release();
			if (enc) enc->Release();
			if (st) st->Release();
			if (fac) fac->Release();
			if (SUCCEEDED(co)) CoUninitialize();
		}
	}
	bool Capture(const std::wstring& a_path, float a_x0, float a_y0, float a_x1, float a_y1)
	{
		auto dev = reinterpret_cast<ID3D11Device*>(RE::BSGraphics::Renderer::GetDevice());
		auto sc = SwapChain();
		if (!dev || !sc) return false;
		ID3D11Texture2D*     back = nullptr;
		ID3D11Texture2D*     stage = nullptr;
		ID3D11DeviceContext* ctx = nullptr;
		bool                 ok = false;
		do {
			if (FAILED(sc->GetBuffer(0, IID_PPV_ARGS(&back)))) break;
			D3D11_TEXTURE2D_DESC d{};
			back->GetDesc(&d);
			const bool rgba = d.Format == DXGI_FORMAT_R8G8B8A8_UNORM || d.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
			const bool bgra = d.Format == DXGI_FORMAT_B8G8R8A8_UNORM || d.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
			if ((!rgba && !bgra) || d.SampleDesc.Count != 1) break;
			D3D11_TEXTURE2D_DESC sd = d;
			sd.Usage = D3D11_USAGE_STAGING;
			sd.BindFlags = 0;
			sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			sd.MiscFlags = 0;
			sd.MipLevels = 1;
			sd.ArraySize = 1;
			if (FAILED(dev->CreateTexture2D(&sd, nullptr, &stage))) break;
			dev->GetImmediateContext(&ctx);
			if (!ctx) break;
			ctx->CopyResource(stage, back);
			D3D11_MAPPED_SUBRESOURCE m{};
			if (FAILED(ctx->Map(stage, 0, D3D11_MAP_READ, 0, &m))) break;
			const int x0 = std::clamp(static_cast<int>(a_x0 * d.Width), 0, static_cast<int>(d.Width) - 1);
			const int y0 = std::clamp(static_cast<int>(a_y0 * d.Height), 0, static_cast<int>(d.Height) - 1);
			const int x1 = std::clamp(static_cast<int>(a_x1 * d.Width), x0 + 1, static_cast<int>(d.Width));
			const int y1 = std::clamp(static_cast<int>(a_y1 * d.Height), y0 + 1, static_cast<int>(d.Height));
			const int w = x1 - x0, h = y1 - y0;
			std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4);
			for (int y = 0; y < h; ++y) {
				auto src = static_cast<const std::uint8_t*>(m.pData) + static_cast<std::size_t>(y0 + y) * m.RowPitch + static_cast<std::size_t>(x0) * 4;
				auto dst = px.data() + static_cast<std::size_t>(y) * w * 4;
				for (int x = 0; x < w; ++x) {
					dst[x * 4 + 0] = rgba ? src[x * 4 + 2] : src[x * 4 + 0];
					dst[x * 4 + 1] = src[x * 4 + 1];
					dst[x * 4 + 2] = rgba ? src[x * 4 + 0] : src[x * 4 + 2];
					dst[x * 4 + 3] = 255;
				}
			}
			ctx->Unmap(stage, 0);
			std::thread(WritePng, a_path, std::move(px), w, h).detach();
			ok = true;
		} while (false);
		if (ctx) ctx->Release();
		if (stage) stage->Release();
		if (back) back->Release();
		return ok;
	}

	namespace
	{
		struct TextKey
		{
			std::string t;
			int         px;
			bool        bold;
			bool operator==(const TextKey&) const = default;
		};
		struct TextKeyHash
		{
			std::size_t operator()(const TextKey& k) const { return std::hash<std::string>{}(k.t) ^ (static_cast<std::size_t>(k.px) * 131) ^ (k.bold ? 0x9e3779b9 : 0); }
		};
		std::unordered_map<TextKey, Line, TextKeyHash> g_text;
		bool                                           g_fontsLoaded = false;
		bool                                           g_haveShippori = false;

		void LoadFonts()
		{
			if (g_fontsLoaded) return;
			g_fontsLoaded = true;
			wchar_t exe[MAX_PATH]{};
			GetModuleFileNameW(nullptr, exe, MAX_PATH);
			auto dir = std::filesystem::path(exe).parent_path() / L"Data" / L"BFHeredity" / L"Fonts";
			std::error_code ec;
			for (auto& e : std::filesystem::directory_iterator(dir, ec)) {
				auto ext = e.path().extension().wstring();
				std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
				if (ext == L".ttf" || ext == L".otf") {
					if (AddFontResourceExW(e.path().c_str(), FR_PRIVATE, nullptr) > 0) g_haveShippori = true;
				}
			}
		}

		std::wstring Wide(const std::string& a)
		{
			if (a.empty()) return {};
			const int n = MultiByteToWideChar(CP_UTF8, 0, a.data(), static_cast<int>(a.size()), nullptr, 0);
			std::wstring w(n, L'\0');
			MultiByteToWideChar(CP_UTF8, 0, a.data(), static_cast<int>(a.size()), w.data(), n);
			return w;
		}

		Line Rasterise(const std::string& a_utf8, int a_px, bool a_bold)
		{
			Line out;
			auto dev = reinterpret_cast<ID3D11Device*>(RE::BSGraphics::Renderer::GetDevice());
			if (!dev) return out;
			LoadFonts();
			const std::wstring w = Wide(a_utf8);
			if (w.empty()) return out;
			const wchar_t* faces[] = { a_bold ? L"Shippori Mincho" : L"Shippori Mincho Medium", L"Yu Mincho", L"游明朝", L"MS Mincho", L"Microsoft YaHei" };
			HDC dc = CreateCompatibleDC(nullptr);
			HFONT font = nullptr;
			for (auto f : faces) {
				font = CreateFontW(-a_px, 0, 0, 0, a_bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, f);
				if (!font) continue;
				auto old = SelectObject(dc, font);
				wchar_t got[64]{};
				GetTextFaceW(dc, 64, got);
				SelectObject(dc, old);
				if (_wcsicmp(got, f) == 0) break;
				DeleteObject(font);
				font = nullptr;
			}
			if (!font) font = CreateFontW(-a_px, 0, 0, 0, a_bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, nullptr);
			auto oldFont = SelectObject(dc, font);
			SIZE sz{};
			GetTextExtentPoint32W(dc, w.c_str(), static_cast<int>(w.size()), &sz);
			const int pad = 2, W = std::max(1, static_cast<int>(sz.cx) + pad * 2), H = std::max(1, static_cast<int>(sz.cy) + pad * 2);
			BITMAPINFO bi{};
			bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
			bi.bmiHeader.biWidth = W;
			bi.bmiHeader.biHeight = -H;
			bi.bmiHeader.biPlanes = 1;
			bi.bmiHeader.biBitCount = 32;
			bi.bmiHeader.biCompression = BI_RGB;
			void* bits = nullptr;
			HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
			if (bmp && bits) {
				auto oldBmp = SelectObject(dc, bmp);
				std::memset(bits, 0, static_cast<std::size_t>(W) * H * 4);
				SetBkMode(dc, TRANSPARENT);
				SetTextColor(dc, RGB(255, 255, 255));
				TextOutW(dc, pad, pad, w.c_str(), static_cast<int>(w.size()));
				GdiFlush();
				std::vector<std::uint8_t> px(static_cast<std::size_t>(W) * H * 4);
				auto src = static_cast<const std::uint8_t*>(bits);
				for (std::size_t i = 0, n = static_cast<std::size_t>(W) * H; i < n; ++i) {
					const std::uint8_t c = std::max({ src[i * 4 + 0], src[i * 4 + 1], src[i * 4 + 2] });
					px[i * 4 + 0] = 255, px[i * 4 + 1] = 255, px[i * 4 + 2] = 255, px[i * 4 + 3] = c;
				}
				D3D11_TEXTURE2D_DESC d{};
				d.Width = W, d.Height = H, d.MipLevels = 1, d.ArraySize = 1, d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
				d.SampleDesc.Count = 1, d.Usage = D3D11_USAGE_IMMUTABLE, d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
				D3D11_SUBRESOURCE_DATA s{ px.data(), static_cast<UINT>(W * 4), 0 };
				ID3D11Texture2D* tex = nullptr;
				ID3D11ShaderResourceView* srv = nullptr;
				if (SUCCEEDED(dev->CreateTexture2D(&d, &s, &tex))) {
					dev->CreateShaderResourceView(tex, nullptr, &srv);
					tex->Release();
				}
				out.srv = srv, out.w = W, out.h = H;
				SelectObject(dc, oldBmp);
			}
			if (bmp) DeleteObject(bmp);
			SelectObject(dc, oldFont);
			DeleteObject(font);
			DeleteDC(dc);
			return out;
		}
	}

	bool Text(const std::string& a_utf8, int a_px, bool a_bold, Line& a_out)
	{
		if (a_utf8.empty() || a_px < 4 || a_px > 400) return false;
		std::scoped_lock l(g_lock);
		TextKey k{ a_utf8, a_px, a_bold };
		if (auto it = g_text.find(k); it != g_text.end()) {
			a_out = it->second;
			return a_out.srv != nullptr;
		}
		if (g_text.size() > 3000) {  // a new screen size or a long session: start over
			for (auto& [key, v] : g_text) if (v.srv) static_cast<ID3D11ShaderResourceView*>(v.srv)->Release();
			g_text.clear();
		}
		a_out = Rasterise(a_utf8, a_px, a_bold);
		g_text.emplace(std::move(k), a_out);
		return a_out.srv != nullptr;
	}
}

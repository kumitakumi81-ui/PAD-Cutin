#include <Windows.h>
#include <d3d11.h>
#include <wincodec.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <cwctype>
#include <algorithm>
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")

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
}

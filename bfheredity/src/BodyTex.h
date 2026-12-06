#pragma once
// Images for the 体の記録 screen: PNG/JPG files decoded with WIC into D3D11 textures (render thread only).
namespace BodyTex
{
	void*                     Get(const std::wstring& a_path);  // ID3D11ShaderResourceView*, nullptr when missing; cached
	void                      Forget(const std::wstring& a_path);
	void                      ForgetUnder(const std::wstring& a_part);  // every cached picture whose path holds a_part
	std::wstring              UserDir();                       // %Downloads%\BFH_体の画像 (created if missing)
	std::vector<std::wstring> List();                          // image files in UserDir()
	bool                      Exists(const std::wstring& a_path);
	bool                      Size(const std::wstring& a_path, int& a_w, int& a_h);  // after Get() loaded it
	// 0.18.54: a line of text drawn sharp at its exact pixel size (GDI, Shippori Mincho from Data\BFHeredity\Fonts), white with
	// the coverage in alpha, so the draw colour tints it. Cached by text + size + weight. Render thread only.
	struct Line { void* srv = nullptr; int w = 0, h = 0; };
	bool                      Text(const std::string& a_utf8, int a_px, bool a_bold, Line& a_out);
	bool                      Capture(const std::wstring& a_path, float a_x0, float a_y0, float a_x1, float a_y1);  // render thread: a PNG of that part of the screen
}

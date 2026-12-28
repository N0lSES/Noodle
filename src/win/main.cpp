// Noodle's window: a plain Windows one, with the screens (ui/) shown by the browser part Windows comes with
// (WebView2). No sound goes through here: see host.cpp and engine.cpp.
#include <windows.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <intrin.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl.h>
#include "WebView2.h"
#include "host.h"
#include "text.h"
#include <fstream>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using namespace noodle;
namespace fs = std::filesystem;

static const wchar_t* const HOME = L"https://noodle.nabbit/";
static std::unique_ptr<Host> host;
static ComPtr<ICoreWebView2Controller> controller;
static ComPtr<ICoreWebView2> web;
static ComPtr<ICoreWebView2Environment> environment;
static HWND window;
static fs::path shots; // --shot: pictures of each screen, then done (the build's own check)
static int shot = 0;

static fs::path special (REFKNOWNFOLDERID id)
{
	PWSTR p = nullptr; fs::path r;
	if (SUCCEEDED (SHGetKnownFolderPath (id, 0, nullptr, &p))) r = p;
	CoTaskMemFree (p);
	return r;
}
static std::vector<fs::path> pickFiles ()
{
	std::vector<wchar_t> buf (32768); OPENFILENAMEW o {};
	o.lStructSize = sizeof o; o.hwndOwner = window; o.lpstrFilter = L"Amp captures and cabinets (*.nam, *.wav)\0*.nam;*.wav\0"; o.lpstrFile = buf.data (); o.nMaxFile = (DWORD)buf.size ();
	o.Flags = OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_NOCHANGEDIR; o.lpstrTitle = L"Open an amp capture or a cabinet";
	std::vector<fs::path> r;
	if (!GetOpenFileNameW (&o)) return r;
	const fs::path first = buf.data (); const wchar_t* p = buf.data () + wcslen (buf.data ()) + 1;
	if (!*p) r.push_back (first);
	for (; *p; p += wcslen (p) + 1) r.push_back (first / p);
	return r;
}

// The screens' files are inside the program.
static HRESULT serve (ICoreWebView2WebResourceRequestedEventArgs* a)
{
	ComPtr<ICoreWebView2WebResourceRequest> q; LPWSTR uri = nullptr;
	a->get_Request (&q); q->get_Uri (&uri);
	std::wstring name = uri; CoTaskMemFree (uri);
	name = name.substr (std::min (name.size (), wcslen (HOME))); name = name.substr (0, name.find_first_of (L"?#"));
	if (name.empty ()) name = L"index.html";
	const HRSRC r = FindResourceW (nullptr, name.c_str (), RT_RCDATA);
	ComPtr<ICoreWebView2WebResourceResponse> reply;
	if (!r) environment->CreateWebResourceResponse (nullptr, 404, L"Not found", L"", &reply);
	else
	{
		const auto end = name.substr (name.rfind (L'.') + 1);
		const wchar_t* type = end == L"html" ? L"text/html; charset=utf-8" : end == L"css" ? L"text/css; charset=utf-8" : end == L"js" ? L"text/javascript; charset=utf-8" : end == L"png" ? L"image/png" : end == L"svg" ? L"image/svg+xml" : L"font/ttf";
		ComPtr<IStream> s; s.Attach (SHCreateMemStream ((const BYTE*)LockResource (LoadResource (nullptr, r)), SizeofResource (nullptr, r)));
		const std::wstring head = std::wstring (L"Content-Type: ") + type + L"\r\nContent-Security-Policy: default-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: https:; font-src 'self' data:";
		environment->CreateWebResourceResponse (s.Get (), 200, L"OK", head.c_str (), &reply);
	}
	return a->put_Response (reply.Get ());
}
static HRESULT heard (ICoreWebView2WebMessageReceivedEventArgs* a)
{
	LPWSTR from = nullptr, text = nullptr; a->get_Source (&from);
	const bool ours = from && std::wstring (from).rfind (HOME, 0) == 0; CoTaskMemFree (from);
	if (!ours || FAILED (a->TryGetWebMessageAsString (&text))) return S_OK;
	const std::string m = utf8 (text); CoTaskMemFree (text);
	if (m != "drop") { host->handle (m); return S_OK; }
	ComPtr<ICoreWebView2WebMessageReceivedEventArgs2> two; ComPtr<ICoreWebView2ObjectCollectionView> all; UINT32 n = 0; std::vector<fs::path> files;
	if (FAILED (a->QueryInterface (IID_PPV_ARGS (&two))) || FAILED (two->get_AdditionalObjects (&all)) || !all) return S_OK;
	all->get_Count (&n);
	for (UINT32 i = 0; i < n; i++) { ComPtr<IUnknown> u; ComPtr<ICoreWebView2File> f; LPWSTR p = nullptr; if (SUCCEEDED (all->GetValueAtIndex (i, &u)) && SUCCEEDED (u.As (&f)) && SUCCEEDED (f->get_Path (&p))) { files.push_back (p); CoTaskMemFree (p); } }
	host->files (files);
	return S_OK;
}

// ---- TONE3000's own pages: a second page, in a pane laid over the screen. It has no way to talk to Noodle but
// the address it ends on. ----
static HWND pane;
static ComPtr<ICoreWebView2Controller> tonesView;
static std::string tonesUrl;
static bool tonesOpening = false;
static void closeBrowse ()
{
	ShowWindow (pane, SW_HIDE); tonesUrl.clear ();
	// (closed after the event that ended it is over)
	if (tonesView) PostMessageW (window, WM_APP + 3, 0, 0);
	if (controller) controller->MoveFocus (COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}
static void openOutside (const std::wstring& u) { if (u.rfind (L"https://", 0) == 0) ShellExecuteW (window, L"open", u.c_str (), nullptr, nullptr, SW_SHOWNORMAL); }
static HRESULT tonesReady (HRESULT hr, ICoreWebView2Controller* c)
{
	tonesOpening = false;
	if (FAILED (hr) || !c) { host->browsed (std::string (Tone3000::kBack) + "?canceled=true"); return S_OK; }
	if (tonesUrl.empty ()) { c->Close (); return S_OK; } // (closed again already)
	tonesView = c;
	ComPtr<ICoreWebView2Controller2> look; if (SUCCEEDED (tonesView.As (&look))) look->put_DefaultBackgroundColor ({255, 28, 28, 27});
	ComPtr<ICoreWebView2> page; c->get_CoreWebView2 (&page); ComPtr<ICoreWebView2Settings> s; page->get_Settings (&s);
	s->put_IsWebMessageEnabled (FALSE); s->put_AreHostObjectsAllowed (FALSE); s->put_IsStatusBarEnabled (FALSE); s->put_AreDevToolsEnabled (FALSE);
	page->add_NavigationStarting (Callback<ICoreWebView2NavigationStartingEventHandler> ([] (ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT {
		LPWSTR u = nullptr; a->get_Uri (&u); const std::string url = u ? utf8 (u) : ""; CoTaskMemFree (u);
		if (url.rfind (Tone3000::kBack, 0) == 0) { a->put_Cancel (TRUE); if (!tonesUrl.empty ()) host->browsed (url); }
		else if (url.rfind ("https://", 0) != 0 && url != "about:blank") a->put_Cancel (TRUE);
		return S_OK;
	}).Get (), nullptr);
	page->add_NewWindowRequested (Callback<ICoreWebView2NewWindowRequestedEventHandler> ([] (ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* a) -> HRESULT { LPWSTR u = nullptr; a->get_Uri (&u); if (u) openOutside (u); CoTaskMemFree (u); return a->put_Handled (TRUE); }).Get (), nullptr);
	ComPtr<ICoreWebView2_4> four; if (SUCCEEDED (page.As (&four))) four->add_DownloadStarting (Callback<ICoreWebView2DownloadStartingEventHandler> ([] (ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* a) -> HRESULT { return a->put_Cancel (TRUE); }).Get (), nullptr);
	RECT r; GetClientRect (pane, &r); c->put_Bounds (r);
	page->Navigate (wide (tonesUrl).c_str ());
	c->MoveFocus (COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
	return S_OK;
}
static void browse (const std::string& url)
{
	tonesUrl = url; ShowWindow (pane, SW_SHOWNA); SetWindowPos (pane, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	if (tonesView) { ComPtr<ICoreWebView2> page; tonesView->get_CoreWebView2 (&page); page->Navigate (wide (url).c_str ()); return; }
	if (tonesOpening || !environment) return;
	tonesOpening = true;
	environment->CreateCoreWebView2Controller (pane, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> ([] (HRESULT r, ICoreWebView2Controller* k) { return tonesReady (r, k); }).Get ());
}
static void place (int x, int y, int w, int h)
{
	const int d = (int)GetDpiForWindow (window);
	SetWindowPos (pane, HWND_TOP, MulDiv (x, d, 96), MulDiv (y, d, 96), MulDiv (w, d, 96), MulDiv (h, d, 96), SWP_NOACTIVATE);
	if (tonesView) { RECT r; GetClientRect (pane, &r); tonesView->put_Bounds (r); }
}
static void forget ()
{
	ComPtr<ICoreWebView2_13> page; ComPtr<ICoreWebView2Profile> p; ComPtr<ICoreWebView2Profile2> two;
	if (web && SUCCEEDED (web.As (&page)) && SUCCEEDED (page->get_Profile (&p)) && SUCCEEDED (p.As (&two))) two->ClearBrowsingDataAll (Callback<ICoreWebView2ClearBrowsingDataCompletedHandler> ([] (HRESULT) -> HRESULT { return S_OK; }).Get ());
}

static void fit () { if (!controller) return; RECT r; GetClientRect (window, &r); controller->put_Bounds (r); }
static void fail (const wchar_t* what, HRESULT hr)
{
	wchar_t t[600]; swprintf_s (t, L"%s\n\nNoodle shows its screens with Microsoft's WebView2, which comes with Windows 11 and most of Windows 10. Install it from\nhttps://go.microsoft.com/fwlink/p/?LinkId=2124703\nand open Noodle again. (%08lx)", what, (unsigned long)hr);
	if (shots.empty ()) MessageBoxW (window, t, L"Noodle", MB_ICONWARNING); else std::ofstream (shots / L"why.txt") << utf8 (t);
	PostQuitMessage (2);
}

static void takeShot ()
{
	static const wchar_t* const DO[] = {L"noodleGo('rig')", L"noodleGo('tuner')", L"noodleGo('sound')", L"noodleTones(true)"};
	if (shot >= (host->kept.contains ("t3kKey") ? 4 : 3)) { PostQuitMessage (0); return; }
	web->ExecuteScript (DO[shot], nullptr);
	SetTimer (window, 2, shot == 3 ? 9000 : 900, nullptr);
}
static void saveShot ()
{
	KillTimer (window, 2);
	ComPtr<IStream> s; const auto to = shots / (std::to_wstring (shot) + L".png");
	SHCreateStreamOnFileEx (to.c_str (), STGM_CREATE | STGM_WRITE, FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &s);
	ComPtr<ICoreWebView2> page = web; if (shot == 3) { if (!tonesView || !IsWindowVisible (pane)) { fail (L"TONE3000's pane didn't open.", E_FAIL); return; } tonesView->get_CoreWebView2 (&page); }
	page->CapturePreview (COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, s.Get (), Callback<ICoreWebView2CapturePreviewCompletedHandler> ([s] (HRESULT) -> HRESULT { s->Commit (STGC_DEFAULT); shot++; takeShot (); return S_OK; }).Get ());
}

static HRESULT ready (HRESULT hr, ICoreWebView2Controller* c)
{
	if (FAILED (hr) || !c) { fail (L"The window couldn't be drawn.", hr); return S_OK; }
	controller = c; controller->get_CoreWebView2 (&web);
	ComPtr<ICoreWebView2Controller2> two; if (SUCCEEDED (controller.As (&two))) two->put_DefaultBackgroundColor ({255, 28, 28, 27});
	ComPtr<ICoreWebView2Settings> s; web->get_Settings (&s);
	s->put_AreDefaultContextMenusEnabled (FALSE); s->put_IsStatusBarEnabled (FALSE); s->put_IsZoomControlEnabled (FALSE); s->put_AreHostObjectsAllowed (FALSE);
#ifdef NDEBUG
	s->put_AreDevToolsEnabled (FALSE);
#endif
	ComPtr<ICoreWebView2Settings3> s3; if (SUCCEEDED (s.As (&s3))) s3->put_AreBrowserAcceleratorKeysEnabled (FALSE);
	web->AddWebResourceRequestedFilter (L"https://noodle.nabbit/*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
	web->add_WebResourceRequested (Callback<ICoreWebView2WebResourceRequestedEventHandler> ([] (ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* a) { return serve (a); }).Get (), nullptr);
	web->add_WebMessageReceived (Callback<ICoreWebView2WebMessageReceivedEventHandler> ([] (ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) { return heard (a); }).Get (), nullptr);
	// This window only ever shows Noodle.
	web->add_NavigationStarting (Callback<ICoreWebView2NavigationStartingEventHandler> ([] (ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT { LPWSTR u = nullptr; a->get_Uri (&u); if (!u || std::wstring (u).rfind (HOME, 0) != 0) a->put_Cancel (TRUE); CoTaskMemFree (u); return S_OK; }).Get (), nullptr);
	web->add_NewWindowRequested (Callback<ICoreWebView2NewWindowRequestedEventHandler> ([] (ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* a) -> HRESULT { return a->put_Handled (TRUE); }).Get (), nullptr);
	web->add_ProcessFailed (Callback<ICoreWebView2ProcessFailedEventHandler> ([] (ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs*) -> HRESULT { PostMessageW (window, WM_APP + 2, 0, 0); return S_OK; }).Get (), nullptr);
	if (!shots.empty ()) web->add_NavigationCompleted (Callback<ICoreWebView2NavigationCompletedEventHandler> ([] (ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* a) -> HRESULT { BOOL ok = FALSE; a->get_IsSuccess (&ok); if (ok) takeShot (); else fail (L"The screens didn't load.", E_FAIL); return S_OK; }).Get (), nullptr);
	fit ();
	web->Navigate (HOME);
	return S_OK;
}

static LRESULT CALLBACK proc (HWND h, UINT m, WPARAM w, LPARAM l)
{
	switch (m)
	{
		case WM_SIZE: fit (); if (controller) controller->put_IsVisible (w != SIZE_MINIMIZED); return 0;
		case WM_MOVE: if (controller) controller->NotifyParentWindowPositionChanged (); if (tonesView) tonesView->NotifyParentWindowPositionChanged (); return 0;
		case WM_SETFOCUS: if (controller) controller->MoveFocus (COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC); return 0;
		case WM_GETMINMAXINFO: { const int d = (int)GetDpiForWindow (h); ((MINMAXINFO*)l)->ptMinTrackSize = {MulDiv (1000, d, 96), MulDiv (680, d, 96)}; return 0; }
		case WM_DPICHANGED: { const RECT* r = (const RECT*)l; SetWindowPos (h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
		case WM_CTLCOLORSTATIC: return (LRESULT)GetClassLongPtrW (h, GCLP_HBRBACKGROUND);
		case WM_TIMER: if (w == 1 && host) host->tick (); else if (w == 2) saveShot (); return 0;
		case WM_APP + 2: if (web) web->Reload (); return 0;
		case WM_APP + 3: if (tonesView && tonesUrl.empty ()) { tonesView->Close (); tonesView.Reset (); } return 0;
		case WM_ENDSESSION: if (w && host) host->save (); return 0;
		case WM_CLOSE:
			if (host)
			{
				WINDOWPLACEMENT p {}; p.length = sizeof p; GetWindowPlacement (h, &p); const RECT& r = p.rcNormalPosition;
				host->kept["window"] = {r.left, r.top, r.right, r.bottom, p.showCmd == SW_SHOWMAXIMIZED ? 1 : 0}; host->save ();
			}
			DestroyWindow (h); return 0;
		case WM_DESTROY: KillTimer (h, 1); if (tonesView) { tonesView->Close (); tonesView.Reset (); } if (controller) controller->Close (); web.Reset (); controller.Reset (); PostQuitMessage (0); return 0;
		default: return DefWindowProcW (h, m, w, l);
	}
}

int WINAPI wWinMain (HINSTANCE me, HINSTANCE, PWSTR, int)
{
	int cpu[4]; __cpuidex (cpu, 7, 0);
	if (!(cpu[1] & (1 << 5))) { MessageBoxW (nullptr, L"Noodle needs a processor from about 2013 or later (one with AVX2).", L"Noodle", MB_ICONWARNING); return 1; }
	fs::path folder = special (FOLDERID_RoamingAppData) / L"Nabbit" / L"Noodle", cache = special (FOLDERID_LocalAppData) / L"Nabbit" / L"Noodle";
	int n = 0; LPWSTR* args = CommandLineToArgvW (GetCommandLineW (), &n);
	for (int i = 1; i + 1 < n; i++) if (!wcscmp (args[i], L"--shot")) { shots = args[i + 1]; folder = shots / L"settings"; cache = shots / L"cache"; fs::create_directories (shots); }
	LocalFree (args);
	if (shots.empty ())
	{
		CreateMutexW (nullptr, TRUE, L"NabbitNoodle");
		if (GetLastError () == ERROR_ALREADY_EXISTS) { if (HWND h = FindWindowW (L"NabbitNoodle", nullptr)) { if (IsIconic (h)) ShowWindow (h, SW_RESTORE); SetForegroundWindow (h); } return 0; }
	}
	if (FAILED (OleInitialize (nullptr))) return 1;

	WNDCLASSEXW c {}; c.cbSize = sizeof c; c.lpfnWndProc = proc; c.hInstance = me; c.lpszClassName = L"NabbitNoodle"; c.hCursor = LoadCursorW (nullptr, IDC_ARROW); c.hbrBackground = CreateSolidBrush (RGB (28, 28, 27));
	c.hIcon = (HICON)LoadImageW (me, MAKEINTRESOURCEW (1), IMAGE_ICON, GetSystemMetrics (SM_CXICON), GetSystemMetrics (SM_CYICON), 0); c.hIconSm = (HICON)LoadImageW (me, MAKEINTRESOURCEW (1), IMAGE_ICON, GetSystemMetrics (SM_CXSMICON), GetSystemMetrics (SM_CYSMICON), 0);
	RegisterClassExW (&c);
	window = CreateWindowExW (0, c.lpszClassName, L"Noodle", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 860, nullptr, nullptr, me, nullptr);
	pane = CreateWindowExW (0, L"STATIC", nullptr, WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 0, 0, window, nullptr, me, nullptr);
	const BOOL dark = TRUE; DwmSetWindowAttribute (window, 20, &dark, sizeof dark);

	Host::Window w; w.hwnd = window; w.pickFiles = pickFiles; w.browse = browse; w.place = place; w.closeBrowse = closeBrowse; w.forget = forget;
	w.send = [] (const std::string& s) { if (web) web->PostWebMessageAsJson (wide (s).c_str ()); };
	w.openLink = [] (const std::string& s) { ShellExecuteW (window, L"open", wide (s).c_str (), nullptr, nullptr, SW_SHOWNORMAL); };
	host = std::make_unique<Host> (folder, w);

	int show = SW_SHOWNORMAL;
	if (const auto& p = host->kept["window"]; p.is_array () && p.size () == 5 && shots.empty ())
	{
		RECT r {p[0].get<int> (), p[1].get<int> (), p[2].get<int> (), p[3].get<int> ()};
		if (MonitorFromRect (&r, MONITOR_DEFAULTTONULL)) SetWindowPos (window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
		if (p[4] == 1) show = SW_SHOWMAXIMIZED;
	}
	else { const int d = (int)GetDpiForWindow (window); SetWindowPos (window, nullptr, 0, 0, MulDiv (1280, d, 96), MulDiv (860, d, 96), SWP_NOMOVE | SWP_NOZORDER); }
	ShowWindow (window, show);
	SetTimer (window, 1, 50, nullptr);

	const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions (nullptr, cache.c_str (), nullptr, Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler> ([] (HRESULT got, ICoreWebView2Environment* e) -> HRESULT {
		if (FAILED (got) || !e) { fail (L"The window couldn't be drawn.", got); return S_OK; }
		environment = e;
		return e->CreateCoreWebView2Controller (window, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> ([] (HRESULT r, ICoreWebView2Controller* k) { return ready (r, k); }).Get ());
	}).Get ());
	if (FAILED (hr)) fail (L"WebView2 isn't on this PC.", hr);

	MSG m;
	while (GetMessageW (&m, nullptr, 0, 0) > 0) { TranslateMessage (&m); DispatchMessageW (&m); }
	host.reset (); environment.Reset ();
	OleUninitialize ();
	return (int)m.wParam;
}

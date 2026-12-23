// UTF-8 ↔ Windows' own text, and COM pointers.
#pragma once
#include <windows.h>
#include <objbase.h>
#include <string>

namespace noodle
{
inline std::wstring wide (const std::string& s)
{
	std::wstring w ((size_t)MultiByteToWideChar (CP_UTF8, 0, s.data (), (int)s.size (), nullptr, 0), 0);
	MultiByteToWideChar (CP_UTF8, 0, s.data (), (int)s.size (), w.data (), (int)w.size ());
	return w;
}
inline std::string utf8 (const std::wstring& w)
{
	std::string s ((size_t)WideCharToMultiByte (CP_UTF8, 0, w.data (), (int)w.size (), nullptr, 0, nullptr, nullptr), 0);
	WideCharToMultiByte (CP_UTF8, 0, w.data (), (int)w.size (), s.data (), (int)s.size (), nullptr, nullptr);
	return s;
}
template <class T> struct Com
{
	T* p = nullptr;
	Com () = default;
	Com (const Com& o) : p (o.p) { if (p) p->AddRef (); }
	Com (Com&& o) noexcept : p (o.p) { o.p = nullptr; }
	Com& operator= (Com o) noexcept { std::swap (p, o.p); return *this; }
	~Com () { if (p) p->Release (); }
	T* operator-> () const { return p; }
	explicit operator bool () const { return p != nullptr; }
	T** put () { if (p) { p->Release (); p = nullptr; } return &p; }
	void** out () { return (void**)put (); }
};
} // namespace noodle

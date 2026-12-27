/**
* Copyright (C) 2026 Elisha Riedlinger
*
* This software is  provided 'as-is', without any express  or implied  warranty. In no event will the
* authors be held liable for any damages arising from the use of this software.
* Permission  is granted  to anyone  to use  this software  for  any  purpose,  including  commercial
* applications, and to alter it and redistribute it freely, subject to the following restrictions:
*
*   1. The origin of this software must not be misrepresented; you must not claim that you  wrote the
*      original  software. If you use this  software  in a product, an  acknowledgment in the product
*      documentation would be appreciated but is not required.
*   2. Altered source versions must  be plainly  marked as such, and  must not be  misrepresented  as
*      being the original software.
*   3. This notice may not be removed or altered from any source distribution.
*/

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <algorithm>
#include <unordered_map>
#include "Libraries\ScopeGuard.h"
#include "WndProc.h"
#include "GDI.h"
#ifndef D3D9_ONLY
#include "ddraw\ddraw.h"
#endif
#include "d3d9\d3d9External.h"
#include "Utils\Utils.h"
#include "Settings\Settings.h"
#include "Logging\Logging.h"

#undef DefWindowProc

namespace WndProc
{
	SRWLOCK ListLock = SRWLOCK_INIT;

	struct WNDPROC_ENTRY
	{
		std::shared_ptr<DATASTRUCT> Data;
		bool IsUnicode = false;
	};

	std::unordered_map<HWND, WNDPROC_ENTRY> WndProcList;

	std::atomic<bool> SwitchingResolution = false;

	WNDPROC GetWndProc(HWND hWnd, bool isUnicode);
	LONG_PTR SetWndProc(HWND hWnd, bool isUnicode, WNDPROC ProcAddress);
	LRESULT CallWndProc(bool isUnicode, WNDPROC lpPrevWndFunc, HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
	LRESULT DefWndProc(bool isUnicode, HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
	LRESULT DefWndProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);
	bool IsExecutableAddress(void* address);

	bool GetWndProcEntry(HWND hWnd, std::shared_ptr<DATASTRUCT>& outData, bool& outIsUnicode);

	bool IsForeground(HWND hWnd);

	void HandleWindowFocus(HWND hWnd, DATASTRUCT* pDataStruct, bool IsActivating);
	void HandleClipMouseCursor(HWND hWnd, DATASTRUCT* pDataStruct, bool IsActivating);

	void SetKeyboardLayoutFocus(DATASTRUCT* pDataStruct, bool IsActivating);

	LRESULT CALLBACK Handler(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);

	struct ScopedWindowFocusChange
	{
	private:
		const HWND hWnd;
		DATASTRUCT* const pDataStruct;
		const bool IsActivating;
		const bool& FocusChanged;

	public:
		ScopedWindowFocusChange(HWND hWnd, DATASTRUCT* pDataStruct, const bool IsActivating, const bool& FocusChanged)
			: hWnd(hWnd), pDataStruct(pDataStruct), IsActivating(IsActivating), FocusChanged(FocusChanged)
		{
		}

		~ScopedWindowFocusChange()
		{
			if (FocusChanged)
			{
				HandleWindowFocus(hWnd, pDataStruct, IsActivating);
			}
		}
	};

	inline bool MessageNeedsStateQuery(UINT Msg)
	{
		switch (Msg)
		{
		case WM_ACTIVATEAPP:
		case WM_ACTIVATE:
		case WM_NCACTIVATE:
		case WM_SETFOCUS:
		case WM_KILLFOCUS:
		case WM_SHOWWINDOW:
		case WM_SIZE:
		case WM_ENTERSIZEMOVE:
		case WM_EXITSIZEMOVE:
		case WM_WINDOWPOSCHANGED:
		case WM_SYSCOMMAND:
			return true;
		default:
			return false;
		}
	}
}

using namespace WndProc;

bool WndProc::IsExecutableAddress(void* address)
{
	if (!address)
	{
		return false;
	}

	MEMORY_BASIC_INFORMATION mbi = {};
	SIZE_T result = VirtualQuery(address, &mbi, sizeof(mbi));
	if (result == 0)
	{
		return false;
	}

	return (mbi.State == MEM_COMMIT) &&
		(mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

WNDPROC WndProc::GetWndProc(HWND hWnd, bool isUnicode)
{
#ifdef _WIN64
	return reinterpret_cast<WNDPROC>(isUnicode ?
		GetWindowLongPtrW(hWnd, GWLP_WNDPROC) :
		GetWindowLongPtrA(hWnd, GWLP_WNDPROC));
#else
	return reinterpret_cast<WNDPROC>(isUnicode ?
		GetWindowLongW(hWnd, GWL_WNDPROC) :
		GetWindowLongA(hWnd, GWL_WNDPROC));
#endif
}

LONG_PTR WndProc::SetWndProc(HWND hWnd, bool isUnicode, WNDPROC ProcAddress)
{
#ifdef _WIN64
	return (isUnicode ?
		SetWindowLongPtrW(hWnd, GWLP_WNDPROC, (LONG_PTR)ProcAddress) :
		SetWindowLongPtrA(hWnd, GWLP_WNDPROC, (LONG_PTR)ProcAddress));
#else
	return (isUnicode ?
		SetWindowLongW(hWnd, GWL_WNDPROC, (LONG)ProcAddress) :
		SetWindowLongA(hWnd, GWL_WNDPROC, (LONG)ProcAddress));
#endif
}

LRESULT WndProc::CallWndProc(bool isUnicode, WNDPROC lpPrevWndFunc, HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
	return (isUnicode ?
		(lpPrevWndFunc ?
			CallWindowProcW(lpPrevWndFunc, hWnd, Msg, wParam, lParam) :
			DefWindowProcW(hWnd, Msg, wParam, lParam)) :
		(lpPrevWndFunc ?
			CallWindowProcA(lpPrevWndFunc, hWnd, Msg, wParam, lParam) :
			DefWindowProcA(hWnd, Msg, wParam, lParam)));
}

LRESULT WndProc::DefWndProc(bool isUnicode, HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
	return (isUnicode ?
		DefWindowProcW(hWnd, Msg, wParam, lParam) :
		DefWindowProcA(hWnd, Msg, wParam, lParam));
}

LRESULT WndProc::DefWndProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
	return DefWndProc(IsWindowUnicode(hWnd) != FALSE, hWnd, Msg, wParam, lParam);
}

bool WndProc::ShouldHook(HWND hWnd)
{
	if (!IsWindow(hWnd))
	{
		return false;
	}

	const LONG_PTR style = GetWindowLongPtr(hWnd, GWL_STYLE);

	// Child windows can NEVER be foreground
	if (style & WS_CHILD)
	{
		return false;
	}

	// Message-only windows can NEVER activate
	if (GetAncestor(hWnd, GA_PARENT) == HWND_MESSAGE)
	{
		return false;
	}

	// Must be true top-level
	if (GetAncestor(hWnd, GA_ROOT) != hWnd)
	{
		return false;
	}

	return true;
}

std::shared_ptr<DATASTRUCT> WndProc::AddWndProc(HWND hWnd)
{
	// Validate window handle
	if (!IsWindow(hWnd))
	{
		return nullptr;
	}

	// Helps concurrency
	AcquireSRWLockExclusive(&ListLock);

	// Check if window is already hooked
	auto it = WndProcList.find(hWnd);
	if (it != WndProcList.end())
	{
		if (it->second.Data)
		{
			auto existing = it->second.Data;
			ReleaseSRWLockExclusive(&ListLock);
			return existing;
		}
		WndProcList.erase(it);
	}

	// Cache Unicode flag once per HWND lifetime
	const bool isUnicode = (IsWindowUnicode(hWnd) != FALSE);

	// Get WndProc from hWnd
	WNDPROC CurrentAppWndProc = GetWndProc(hWnd, isUnicode);
	if (!CurrentAppWndProc)
	{
		ReleaseSRWLockExclusive(&ListLock);
		LOG_LIMIT(100, __FUNCTION__ << " Error: could not get WndProc: " << hWnd);
		return nullptr;
	}

	// Create structure
	auto pDataStruct = std::make_shared<DATASTRUCT>();
	pDataStruct->AppWndProc = CurrentAppWndProc;
	WndProcList.emplace(hWnd, WNDPROC_ENTRY{ pDataStruct, isUnicode });

	// Set new window pointer and store struct address
	LOG_LIMIT(100, __FUNCTION__ << " Creating WndProc instance! " << hWnd);
	SetWndProc(hWnd, isUnicode, Handler);

	ReleaseSRWLockExclusive(&ListLock);

	// Return
	return pDataStruct;
}

inline bool WndProc::GetWndProcEntry(HWND hWnd, std::shared_ptr<DATASTRUCT>& outData, bool& outIsUnicode)
{
	AcquireSRWLockShared(&ListLock);
	auto it = WndProcList.find(hWnd);
	if (it != WndProcList.end() && it->second.Data)
	{
		outData = it->second.Data;
		outIsUnicode = it->second.IsUnicode;
		ReleaseSRWLockShared(&ListLock);
		return true;
	}
	ReleaseSRWLockShared(&ListLock);
	return false;
}

DWORD WndProc::MakeKey(DWORD Val1, DWORD Val2)
{
	// Single-step mixer
	auto Mix = [](DWORD v) -> DWORD {
		v ^= v >> 16;
		v *= 0x7feb352d;
		v ^= v >> 15;
		v *= 0x846ca68b;
		v ^= v >> 16;
		return v;
		};

	// Combine two inputs in a simple, asymmetric way
	DWORD Result = Mix(Val1) + 0x9E3779B9;   // add golden ratio constant
	Result ^= Mix(Val2) + (Result << 6) + (Result >> 2);

	// Final avalanche
	return Mix(Result);
}

inline bool WndProc::IsForeground(HWND hWnd)
{
	HWND hwndForeground = GetForegroundWindow();

	if (hwndForeground == hWnd || IsChild(hwndForeground, hWnd))
	{
		return true;
	}

	return false;
}

inline void WndProc::HandleWindowFocus(HWND hWnd, DATASTRUCT* pDataStruct, bool IsActivating)
{
	// Handle keyboard layout
	if (Config.ForceKeyboardLayout)
	{
		SetKeyboardLayoutFocus(pDataStruct, IsActivating);
	}

	// Handle window clipping
	HandleClipMouseCursor(hWnd, pDataStruct, IsActivating);
}

inline void WndProc::HandleClipMouseCursor(HWND hWnd, DATASTRUCT* pDataStruct, bool IsActivating)
{
	if (Config.EnableCursorClip && pDataStruct->IsDirect3D9)
	{
		if (IsActivating && pDataStruct->InSizeMove == false)
		{
			Utils::ClipMouseCursor(hWnd, pDataStruct->ClipWidth, pDataStruct->ClipHeight);
		}
		else
		{
			Utils::UnClipMouseCursor();
		}
	}
}

inline void WndProc::SetKeyboardLayoutFocus(DATASTRUCT* pDataStruct, bool IsActivating)
{
	if (pDataStruct->InSizeMove)
	{
		return;
	}

	if (IsActivating)
	{
		KeyboardLayout::SetForcedKeyboardLayout();
	}
	else
	{
		KeyboardLayout::UnSetForcedKeyboardLayout();
	}
}

LRESULT CALLBACK WndProc::Handler(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
	if (Msg != WM_PAINT)
	{
		//Logging::Log() << __FUNCTION__ << " " << hWnd << " " << Logging::hex(Msg) << " " << wParam << " " << lParam << " IsIconic: " << IsIconic(hWnd) << " IsForeground: " << IsForeground(hWnd);
	}

	// Validate window handle
	if (!hWnd)
	{
		return DefWndProc(hWnd, Msg, wParam, lParam);
	}

	// Get struct
	std::shared_ptr<DATASTRUCT> pDataStruct;
	bool isUnicode = false;
	if (!GetWndProcEntry(hWnd, pDataStruct, isUnicode))
	{
		return DefWndProc(hWnd, Msg, wParam, lParam);
	}

	DATASTRUCT* const pData = pDataStruct.get();

	// Get original WndProc
	const WNDPROC pWndProc = pData->AppWndProc;
	if (!pWndProc)
	{
		LOG_LIMIT(100, __FUNCTION__ << " Error: couldn't find pWndProc: " << hWnd);
		return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
	}

	// Window data: query win32k state only when needed
	bool IsWindowForeground = pData->IsForeground;
	BOOL IsWindowIconic = pData->IsIconic;
	bool WindowFocusChange = false;
	const bool needStateQuery =
		MessageNeedsStateQuery(Msg) ||
		pData->IsDirectDraw ||
		Config.ForceKeyboardLayout ||
		Config.EnableCursorClip ||
		Config.HideWindowFocusChanges;
	if (needStateQuery)
	{
		IsWindowForeground = IsForeground(hWnd);
		IsWindowIconic = IsIconic(hWnd);

		// Store updated data
		WindowFocusChange = IsWindowForeground && (pData->IsForeground != IsWindowForeground);
		pData->IsForeground = IsWindowForeground;
		pData->IsIconic = IsWindowIconic;
	}

	// Handle focus change on function exit (raw ptr kept alive by local pDataStruct)
	ScopedWindowFocusChange HandleFocusChange(hWnd, pData, IsWindowForeground, WindowFocusChange);

	// Handle other window messages
	switch (Msg)
	{
	#ifndef D3D9_ONLY
	case WM_APP_CREATE_D3D9_DEVICE:
		if (WM_MAKE_KEY(hWnd, wParam) == lParam)
		{
			if (m_IDirectDrawX::CheckDirectDrawXInterface((void*)wParam))
			{
				((m_IDirectDrawX*)wParam)->CreateD9Device(__FUNCTION__);
			}
			return 0;
		}
		break;

	case WM_APP_RESET_D3D9_DEVICE:
		if (WM_MAKE_KEY(hWnd, wParam) == lParam)
		{
			LOG_LIMIT(3, __FUNCTION__ << " Handling device window activation. Iconic: " << IsWindowIconic);

			// Restore window
			if (IsWindowIconic)
			{
				LOG_LIMIT(3, __FUNCTION__ << " Restoring iconic window: " << hWnd);
				ShowWindow(hWnd, SW_RESTORE);
			}

			// Reset device once restored
			if (!IsIconic(hWnd))
			{
				LOG_LIMIT(3, __FUNCTION__ << " Attempting to reset device.");

#ifndef D3D9_ONLY
				HRESULT hr = m_IDirectDrawX::TriggerDeviceReset(hWnd);
#endif
				if (hr == DDERR_SURFACELOST || (FAILED(hr) && !IsForeground(hWnd)))
				{
					LOG_LIMIT(3, __FUNCTION__ << " Reset failed because device is still lost!");

					ShowWindow(hWnd, SW_MINIMIZE);
					ShowWindow(hWnd, SW_RESTORE);
#ifndef D3D9_ONLY
					m_IDirectDrawX::TriggerDeviceReset(hWnd);
#endif
				}
			}

			// Handle focus change
			if (!IsWindowForeground && IsForeground(hWnd))
			{
				PostMessage(hWnd, WM_ACTIVATE, WA_ACTIVE, 0);
			}

			return 0;
		}
		break;
#endif

	case WM_ACTIVATEAPP:
		// Handle window focus loss
		if (wParam == FALSE)
		{
			WindowFocusChange = false;
			HandleWindowFocus(hWnd, pData, false);
		}

		// Some games don't properly handle app activate in exclusive mode
		if (pData->IsDirectDraw)
		{
			static WPARAM IsActiveApp = pData->IsExclusiveMode && pData->DirectXVersion > 4 ? TRUE : 0xFFFF;

			const bool IsDuplicateMessage = (IsActiveApp == wParam);

			if (IsDuplicateMessage || Config.DdrawFilterActivateApp)
			{
				LOG_LIMIT(3, __FUNCTION__ << " Warning: filtering " << (IsDuplicateMessage ? "duplicate " : "") << "WM_ACTIVATEAPP: " << wParam);
				return 0;
			}
			IsActiveApp = wParam;
		}

		// Filter messages for loss of focus or minimize
		if (Config.HideWindowFocusChanges && wParam == FALSE)
		{
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}
		break;

	case WM_ACTIVATE:
		// Filter duplicate messages when using DirectDraw
		if (pData->IsDirectDraw)
		{
			const bool IsDuplicateMessage = (pData->WindowActive.data == wParam);
			const bool IsIconicMatches = (pData->WindowActive.iconic == IsWindowIconic);

			if (IsDuplicateMessage && IsIconicMatches)
			{
				LOG_LIMIT(3, __FUNCTION__ << " Warning: filtering duplicate WM_ACTIVATE: " << LOWORD(wParam) << " IsIconic: " << IsWindowIconic);
				return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
			}
			pData->WindowActive.data = wParam;
			pData->WindowActive.iconic = IsWindowIconic;
		}

		// Special handling for iconic state to prevent issues with some games
		if (pData->IsDirectDraw && IsWindowIconic)
		{
			const UINT activateState = LOWORD(wParam);
			const bool isActivating = (activateState == WA_ACTIVE || activateState == WA_CLICKACTIVE);
			const bool filterMessage = (pData->DirectXVersion <= 4);

			if (isActivating)
			{
				LOG_LIMIT(3, __FUNCTION__ << " Sending message to activate device window.");
				PostMessage(hWnd, WM_APP_RESET_D3D9_DEVICE, (WPARAM)hWnd, WM_MAKE_KEY(hWnd, hWnd));
			}

			HRESULT hr;
			if (filterMessage)
			{
				LOG_LIMIT(3, __FUNCTION__ << " Warning: filtering WM_ACTIVATE when iconic. Active: " << activateState);
				hr = DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
			}
			else
			{
				hr = CallWndProc(isUnicode, pWndProc, hWnd, Msg, wParam, lParam);;
			}

			if (isActivating)
			{
				PostMessage(hWnd, WM_APP_RESET_D3D9_DEVICE, (WPARAM)hWnd, WM_MAKE_KEY(hWnd, hWnd));
			}

			return hr;
		}

		// Filter messages for loss of focus or minimize
		if (Config.HideWindowFocusChanges && LOWORD(wParam) == WA_INACTIVE)
		{
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}
		break;

	case WM_NCACTIVATE:
		// Filter messages for loss of focus or minimize
		if (Config.HideWindowFocusChanges && wParam == FALSE)
		{
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}

		// Filter some messages while forcing windowed mode
		if (pData->IsDirectDraw && (Config.EnableWindowMode && pData->IsExclusiveMode))
		{
			LOG_LIMIT(3, __FUNCTION__ << " Warning: filtering WM_NCACTIVATE when forcing windowed mode. " <<
				hWnd << " " << Logging::hex(Msg) << " " << wParam << " " << lParam << " IsIconic: " << IsWindowIconic);
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}
		break;

	case WM_KILLFOCUS:
		// Filter messages for loss of focus or minimize
		if (Config.HideWindowFocusChanges && wParam == FALSE)
		{
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}
		break;

	case WM_SHOWWINDOW:
		// Filter messages for loss of focus or minimize
		if (Config.HideWindowFocusChanges && wParam == FALSE)
		{
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}
		break;

	case WM_MOVE:
		// Hide minimized window location from game
		if (pData->IsDirectDraw)
		{
			const int x = (int)(short)LOWORD(lParam);
			const int y = (int)(short)HIWORD(lParam);

			if (x == -32000 && y == -32000)
			{
				return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
			}
		}
		break;

	case WM_SIZE:
		// Handle window focus loss
		if (wParam == SIZE_MINIMIZED)
		{
			WindowFocusChange = false;
			HandleWindowFocus(hWnd, pData, false);
		}

		// Filter messages for loss of focus or minimize
		if (Config.HideWindowFocusChanges && wParam == SIZE_MINIMIZED)
		{
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}
		// Filter size change when creating device
		// Some games (e.g. Police Quest SWAT 2, Splintercell Chaos Theory) don't handle size messages well
		if (pData->IsCreatingDevice)
		{
			LOG_LIMIT(3, __FUNCTION__ << " Warning: filtering some messages when creating device. " <<
				hWnd << " " << Logging::hex(Msg) << " " << wParam << " " << lParam << " IsIconic: " << IsWindowIconic);
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}
		break;

	case WM_ENTERSIZEMOVE:
	case WM_EXITSIZEMOVE:
		// Handle window focus change
		pData->InSizeMove = (Msg == WM_ENTERSIZEMOVE);
		if (IsWindowForeground)
		{
			WindowFocusChange = true;
		}
		[[fallthrough]];

	case WM_STYLECHANGING:
	case WM_STYLECHANGED:
	case WM_SIZING:
	case WM_MOVING:
		// Filter some messages when creating device
		if (pData->IsCreatingDevice)
		{
			LOG_LIMIT(3, __FUNCTION__ << " Warning: filtering some messages when creating device. " <<
				hWnd << " " << Logging::hex(Msg) << " " << wParam << " " << lParam << " IsIconic: " << IsWindowIconic);
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}
		break;

	case WM_WINDOWPOSCHANGED:
		if (lParam)
		{
			WINDOWPOS* WinPos = reinterpret_cast<WINDOWPOS*>(lParam);

			// Handle window focus loss
			if ((wParam & 0xFFF0) == SC_MINIMIZE || (WinPos->flags & SWP_HIDEWINDOW))
			{
				WindowFocusChange = false;
				HandleWindowFocus(hWnd, pData, false);
			}

			// Handle window focus change if window is not minimizing or hiding
			else if (IsWindowForeground)
			{
				WindowFocusChange = true;
			}
		}
		[[fallthrough]];

	case WM_WINDOWPOSCHANGING:
		if (lParam)
		{
			WINDOWPOS* WinPos = reinterpret_cast<WINDOWPOS*>(lParam);

			// Disallow negative top, some games (e.g. The Summoner [-20]) will overwrite the y coordinate to a negative number
			if (WinPos->y < 0 && !GetMenu(hWnd))
			{
				WinPos->y = 0;
			}

			// Check if need to modify the size
			if (!(WinPos->flags & SWP_NOSIZE))
			{
				// Handle exclusive mode cases where the window is resized to be different than the display size (e.g. Call to Power 2)
				if (pData->IsDirectDraw && pData->IsExclusiveMode)
				{
#ifndef D3D9_ONLY
					m_IDirectDrawX::CheckFixWindowPos(hWnd, WinPos);
#endif
				}

				RECT rc = {};
				GetWindowRect(hWnd, &rc);

				const LONG CurCX = rc.right - rc.left;
				const LONG CurCY = rc.bottom - rc.top;

				// Don't resize if no changes in window size (e.g. Twisted Metal 2)
				if (WinPos->cx == CurCX && WinPos->cy == CurCY)
				{
					WinPos->flags |= SWP_NOSIZE;
				}
			}

			// Filter messages for loss of focus or minimize
			if (Config.HideWindowFocusChanges && (WinPos->flags & SWP_HIDEWINDOW))
			{
				return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
			}

			// Hide minimized window location from game
			if (pData->IsDirectDraw && WinPos->x == -32000 && WinPos->y == -32000)
			{
				return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
			}
		}
		break;

	case WM_PAINT:
		// Some games hang when attempting to paint while iconic
		if (pData->IsDirectDraw && IsWindowIconic)
		{
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}
		break;

	case WM_SYNCPAINT:
		// Send WM_SYNCPAINT to DefWindowProc
		return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);

	case WM_ERASEBKGND:
		// Filter background clear when creating device or in exclusive mode
		if (pData->IsCreatingDevice || pData->IsExclusiveMode)
		{
			return TRUE;
		}
		break;

	case WM_DISPLAYCHANGE:
		// Handle cases where monitor gets disconnected during resolution change
		if (pData->IsDirectDraw)
		{
			SwitchingResolution = true;
		}
		break;

	case WM_SYSCOMMAND:
		// Handle window focus loss
		if ((wParam & 0xFFF0) == SC_MINIMIZE)
		{
			WindowFocusChange = false;
			HandleWindowFocus(hWnd, pData, false);
		}

		// Filter messages for loss of focus or minimize
		if (Config.HideWindowFocusChanges && (wParam & 0xFFF0) == SC_MINIMIZE)
		{
			return DefWndProc(isUnicode, hWnd, Msg, wParam, lParam);
		}
		break;

	case WM_NCDESTROY:
		// Release d3d9 interface
		if (pData->IsDirectDraw)
		{
#ifndef D3D9_ONLY
			m_IDirectDrawX::TriggerDeviceRelease(hWnd);
#endif
		}

		// Final WndProc call
		LRESULT lr = CallWndProc(isUnicode, pWndProc, hWnd, Msg, wParam, lParam);

		// Helps concurrency
		AcquireSRWLockExclusive(&ListLock);

		// Remove instance
		WndProcList.erase(hWnd);

		ReleaseSRWLockExclusive(&ListLock);

		return lr;
	}

	// Handle debug overlay
#ifdef ENABLE_DEBUGOVERLAY
	if (Config.EnableImgui)
	{
		ImGuiWndProc(hWnd, Msg, wParam, lParam);
	}
#endif

	return CallWndProc(isUnicode, pWndProc, hWnd, Msg, wParam, lParam);
}

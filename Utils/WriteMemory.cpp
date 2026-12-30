/**
* Copyright (C) 2025 Elisha Riedlinger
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

#include "Settings\Settings.h"
#include "Utils.h"
#include "Logging\Logging.h"

namespace WriteMemory
{
	// Declare variables
	const bool& m_StopThreadFlag = Config.Exiting;
	bool m_ThreadRunningFlag = false;
	HANDLE m_hThread = nullptr;
	DWORD m_dwThreadID = 0;

	constexpr DWORD kReadableFlags = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
	constexpr DWORD kExecFlags = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;

	// Determine whether a read requires temporarily changing page protection without stripping WRITE from data pages
	bool NeedsReadProtect(void* addr, size_t size, DWORD& readProtectOut)
	{
		readProtectOut = PAGE_READONLY;
		MEMORY_BASIC_INFORMATION mbi = {};
		if (VirtualQuery(addr, &mbi, sizeof(mbi)) == 0)
		{
			return true;
		}
		const uintptr_t start = reinterpret_cast<uintptr_t>(addr);
		const uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
		const bool withinRegion = (size <= regionEnd - start);
		if ((mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0)
		{
			if (withinRegion && (mbi.Protect & kReadableFlags) != 0)
			{
				return false;
			}
			if ((mbi.Protect & kExecFlags) != 0)
			{
				readProtectOut = PAGE_EXECUTE_READ;
			}
		}
		return true;
	}

	// Preserve EXECUTE on code pages when making memory temporarily writable
	DWORD GetWriteProtect(void* addr)
	{
		MEMORY_BASIC_INFORMATION mbi = {};
		if (VirtualQuery(addr, &mbi, sizeof(mbi)) != 0 && (mbi.Protect & kExecFlags) != 0)
		{
			return PAGE_EXECUTE_READWRITE;
		}
		return PAGE_READWRITE;
	}

	// Function declarations
	bool WriteAllByteMemory();
	DWORD WINAPI StartThreadFunc(LPVOID);
	bool IsThreadRunning();
}

using namespace Utils;

// Checks the value of two data segments
bool WriteMemory::CheckMemoryAddress(void *dataAddr, void *dataBytes, size_t dataSize)
{
	if (!dataAddr || !dataBytes || !dataSize)
	{
		Logging::LogDebug() << __FUNCTION__ << " Error: invalid memory data";
		return false;
	}

	DWORD readProtect = PAGE_READONLY;
	const bool needProtect = NeedsReadProtect(dataAddr, dataSize, readProtect);
	DWORD dwPrevProtect = 0;
	if (needProtect && !VirtualProtect(dataAddr, dataSize, readProtect, &dwPrevProtect))
	{
		Logging::LogDebug() << __FUNCTION__ << " Error: could not read memory address";
		return false;
	}

	bool flag = (memcmp(dataAddr, dataBytes, dataSize) == 0);

	// Restore protection
	if (needProtect)
	{
		VirtualProtect(dataAddr, dataSize, dwPrevProtect, &dwPrevProtect);
	}

	// Return results
	return flag;
}

// Update memory
bool WriteMemory::UpdateMemoryAddress(void *dataAddr, void *dataBytes, size_t dataSize)
{
	if (!dataAddr || !dataBytes || !dataSize)
	{
		Logging::Log() << __FUNCTION__ << " Error: invalid memory data";
		return false;
	}

	// Preserve EXECUTE permission on code pages so concurrent threads never DEP-fault
	const DWORD writeProtect = GetWriteProtect(dataAddr);
	DWORD dwPrevProtect = 0;
	if (!VirtualProtect(dataAddr, dataSize, writeProtect, &dwPrevProtect))
	{
		Logging::Log() << __FUNCTION__ << " Error: could not write to memory address";
		return false;
	}

	// Update memory
	memcpy(dataAddr, dataBytes, dataSize);

	// Restore protection
	VirtualProtect(dataAddr, dataSize, dwPrevProtect, &dwPrevProtect);

	// Flush cache
	FlushInstructionCache(GetCurrentProcess(), dataAddr, dataSize);

	// Return
	return true;
}

// Writes all bytes in Config to memory
bool WriteMemory::WriteAllByteMemory()
{
	for (UINT x = 0; x < Config.MemoryInfo.size(); x++)
	{
		std::vector<byte> tmpArray;
		if (Config.MemoryInfo[x].AddressPointer && Config.MemoryInfo[x].Bytes.size())
		{
			// Backup memory (only protect target address if not already readable, never heap vector)
			if (Config.ResetMemoryAfter > 0)
			{
				const size_t byteCount = Config.MemoryInfo[x].Bytes.size();
				tmpArray.resize(byteCount, '\0');
				DWORD readProtect = PAGE_READONLY;
				const bool needProtect = NeedsReadProtect(Config.MemoryInfo[x].AddressPointer, byteCount, readProtect);
				DWORD dwPrevProtect = 0;
				if (needProtect && !VirtualProtect(Config.MemoryInfo[x].AddressPointer, byteCount, readProtect, &dwPrevProtect))
				{
					Logging::Log() << __FUNCTION__ << " Failed to backup memory...";
					return false;
				}
				memcpy(tmpArray.data(), Config.MemoryInfo[x].AddressPointer, byteCount);
				if (needProtect)
				{
					VirtualProtect(Config.MemoryInfo[x].AddressPointer, byteCount, dwPrevProtect, &dwPrevProtect);
				}
			}

			// Write bytes to memory
			if (!UpdateMemoryAddress(Config.MemoryInfo[x].AddressPointer, Config.MemoryInfo[x].Bytes.data(), Config.MemoryInfo[x].Bytes.size()))
			{
				Logging::Log() << __FUNCTION__ << " Failed to write bytes to memory...";
				return false;
			}

			// Prepare new memory to be written (heap-to-heap copy)
			if (Config.ResetMemoryAfter > 0)
			{
				memcpy(Config.MemoryInfo[x].Bytes.data(), tmpArray.data(), Config.MemoryInfo[x].Bytes.size());
			}
		}
	}
	return true;
}

// Thread to undo memory write after ResetMemoryAfter time
DWORD WINAPI WriteMemory::StartThreadFunc(LPVOID pvParam)
{
	UNREFERENCED_PARAMETER(pvParam);

	// Set thread flag to running
	m_ThreadRunningFlag = true;

	// Sleep for a while
	DWORD timer = 0;
	while (!m_StopThreadFlag && timer < Config.ResetMemoryAfter)
	{
		Sleep(120);
		timer += 120;
	};

	// Logging
	Logging::Log() << __FUNCTION__ << " Undoing memory write...";

	// Undo the memory write
	if (!WriteAllByteMemory())
	{
		// Logging
		Logging::Log() << __FUNCTION__ << " Failed to undo memory write!";
	}

	// Reset thread flag before exiting
	m_ThreadRunningFlag = false;

	// Set thread ID back to 0 (real handle is joined/closed by StopThread)
	InterlockedExchange(&m_dwThreadID, 0);

	// Return value
	return 0;
}

// Main sub for writing to the memory of the application
void WriteMemory::WriteMemory()
{
	for (size_t x = 0; x < Config.MemoryInfo.size(); x++)
	{
		Logging::Log() << __FUNCTION__ << " Found Address: " << Config.MemoryInfo[x].AddressPointer <<
			(!Config.MemoryInfo[x].PatternString.empty() ? std::string(" Pattern: " + Config.MemoryInfo[x].PatternString).c_str() : "");
	}

	if ((reinterpret_cast<uintptr_t>(Config.VerifyMemoryInfo.AddressPointer) == 0xFF && !Config.VerifyMemoryInfo.Bytes.empty() && Config.VerifyMemoryInfo.Bytes[0] == 0xFF) ||
		CheckMemoryAddress(Config.VerifyMemoryInfo.AddressPointer, Config.VerifyMemoryInfo.Bytes.data(), Config.VerifyMemoryInfo.Bytes.size()))
	{
		// Logging
		Logging::Log() << __FUNCTION__ << " Writing bytes to memory...";

		// Write bytes to memory
		if (!WriteAllByteMemory())
		{
			Logging::Log() << __FUNCTION__ << " Failed to write bytes to memory...";
			return;
		}

		// Starting thread to undo memory write after ResetMemoryAfter time
		if (Config.ResetMemoryAfter > 0)
		{
			HANDLE hThread = CreateThread(nullptr, 0, StartThreadFunc, nullptr, 0, &m_dwThreadID);
			if (hThread)
			{
				HANDLE oldHandle = InterlockedExchangePointer(&m_hThread, hThread);
				if (oldHandle)
				{
					CloseHandle(oldHandle);
				}
			}
			else
			{
				InterlockedExchange(&m_dwThreadID, 0);
				Logging::Log() << __FUNCTION__ << " Failed to create ResetMemoryAfter thread!";
			}
		}
	}
	else
	{
		if (Config.VerifyMemoryInfo.AddressPointer != nullptr)
		{
			Logging::Log() << __FUNCTION__ << " Failed verification for memory write!";
		}
	}
}

// Is thread running
bool WriteMemory::IsThreadRunning()
{
	HANDLE hThread = InterlockedCompareExchangePointer(&m_hThread, nullptr, nullptr);
	return hThread && WaitForSingleObject(hThread, 0) == WAIT_TIMEOUT;
}

// Stop thread
void WriteMemory::StopThread()
{
	HANDLE hThread = InterlockedExchangePointer(&m_hThread, nullptr);
	if (hThread)
	{
		if (WaitForSingleObject(hThread, 0) == WAIT_TIMEOUT)
		{
			Logging::Log() << __FUNCTION__ << " Stopping thread...";
			WaitForSingleObject(hThread, INFINITE);
			Logging::Log() << __FUNCTION__ << " thread stopped";
		}
		CloseHandle(hThread);
		InterlockedExchange(&m_dwThreadID, 0);
	}
}

#pragma once

#include <Windows.h>
#include <dinput.h>
#include <cstddef>
#include <cstdint>

namespace KartSimShm
{
	constexpr wchar_t SHM_NAME[] = L"Local\\KartSimDinput8V1";
	constexpr uint32_t MAGIC = 0x4B534438u; // 'KSD8'
	constexpr uint32_t VERSION = 1u;
	constexpr uint32_t RING_CAPACITY = 512u;

	constexpr uint32_t FLAG_ACTIVE = 1u << 0;
	constexpr uint32_t FLAG_EXCLUSIVE = 1u << 1;
	constexpr uint32_t FLAG_PRODUCER_READY = 1u << 2;

	constexpr wchar_t TRACE_SHM_NAME[] = L"Local\\KartSimDinput8TraceV1";
	constexpr uint32_t TRACE_MAGIC = 0x4B535431u; // 'KST1'
	constexpr uint32_t TRACE_VERSION = 1u;
	constexpr uint32_t TRACE_RING_CAPACITY = 4096u;

	constexpr uint32_t TRACE_SHM_FLAG_ENABLED = 1u << 0;

	constexpr uint8_t TRACE_REC_FLAG_ACTIVE = 1u << 0;
	constexpr uint8_t TRACE_REC_FLAG_EXCLUSIVE = 1u << 1;
	constexpr uint8_t TRACE_REC_FLAG_HR_OK = 1u << 2;
	constexpr uint8_t TRACE_REC_FLAG_SAME_POLL_CONT = 1u << 3;

	struct KartSimTraceRecord
	{
		int64_t poll_qpc;
		uint64_t run_seq;
		int32_t event_lag_us;
		uint32_t tick_index;
		uint16_t injected_count;
		uint16_t physical_count;
		uint8_t first_dik;
		uint8_t first_down;
		uint8_t flags;
		uint8_t seq_in_tick;
	};
	static_assert(sizeof(KartSimTraceRecord) == 32, "KartSimTraceRecord must be 32 bytes");
	static_assert(offsetof(KartSimTraceRecord, poll_qpc) == 0, "poll_qpc offset mismatch");
	static_assert(offsetof(KartSimTraceRecord, run_seq) == 8, "run_seq offset mismatch");
	static_assert(offsetof(KartSimTraceRecord, event_lag_us) == 16, "event_lag_us offset mismatch");
	static_assert(offsetof(KartSimTraceRecord, tick_index) == 20, "tick_index offset mismatch");
	static_assert(offsetof(KartSimTraceRecord, injected_count) == 24, "injected_count offset mismatch");
	static_assert(offsetof(KartSimTraceRecord, physical_count) == 26, "physical_count offset mismatch");
	static_assert(offsetof(KartSimTraceRecord, first_dik) == 28, "first_dik offset mismatch");
	static_assert(offsetof(KartSimTraceRecord, first_down) == 29, "first_down offset mismatch");
	static_assert(offsetof(KartSimTraceRecord, flags) == 30, "flags offset mismatch");
	static_assert(offsetof(KartSimTraceRecord, seq_in_tick) == 31, "seq_in_tick offset mismatch");

	struct KartSimDinput8TraceShmV1
	{
		uint32_t magic;
		uint32_t version;
		uint32_t struct_size;
		uint32_t capacity;
		uint32_t producer_pid;
		uint32_t flags;
		int64_t qpc_freq;
		uint64_t write_seq;
		uint64_t dropped;
		KartSimTraceRecord ring[TRACE_RING_CAPACITY];
	};
	static_assert(sizeof(KartSimDinput8TraceShmV1) == 131120, "KartSimDinput8TraceShmV1 must be 131120 bytes");
	static_assert(offsetof(KartSimDinput8TraceShmV1, qpc_freq) == 24, "qpc_freq offset mismatch");
	static_assert(offsetof(KartSimDinput8TraceShmV1, write_seq) == 32, "write_seq offset mismatch");
	static_assert(offsetof(KartSimDinput8TraceShmV1, dropped) == 40, "dropped offset mismatch");
	static_assert(offsetof(KartSimDinput8TraceShmV1, ring) == 48, "ring offset mismatch");

	struct KartSimDinput8Event
	{
		uint32_t dik_code;
		uint32_t down;
		uint32_t tick_index;
		uint32_t seq_in_tick;
		uint64_t qpc_time;
	};
	static_assert(sizeof(KartSimDinput8Event) == 24, "KartSimDinput8Event must be 24 bytes");

	struct KartSimDinput8ShmV1
	{
		uint32_t magic;
		uint32_t version;
		uint32_t struct_size;
		uint32_t flags;
		uint32_t producer_pid;
		uint32_t consumer_pid;
		uint64_t run_seq;
		uint64_t tick_index;
		int64_t last_write_qpc;
		int64_t last_poll_qpc;
		uint32_t ring_capacity;
		uint32_t _pad0;
		uint64_t write_seq;
		uint64_t read_seq;
		uint64_t state_seq;
		uint8_t key_state[256];
		uint32_t hook_hits_state;
		uint32_t hook_hits_data;
		uint64_t events_consumed;
		KartSimDinput8Event ring[RING_CAPACITY];
	};
	static_assert(sizeof(KartSimDinput8ShmV1) == 12648, "KartSimDinput8ShmV1 must be 12648 bytes");
	static_assert(offsetof(KartSimDinput8ShmV1, run_seq) == 24, "run_seq offset mismatch");
	static_assert(offsetof(KartSimDinput8ShmV1, write_seq) == 64, "write_seq offset mismatch");
	static_assert(offsetof(KartSimDinput8ShmV1, read_seq) == 72, "read_seq offset mismatch");
	static_assert(offsetof(KartSimDinput8ShmV1, key_state) == 88, "key_state offset mismatch");
	static_assert(offsetof(KartSimDinput8ShmV1, hook_hits_state) == 344, "hook_hits_state offset mismatch");
	static_assert(offsetof(KartSimDinput8ShmV1, hook_hits_data) == 348, "hook_hits_data offset mismatch");
	static_assert(offsetof(KartSimDinput8ShmV1, events_consumed) == 352, "events_consumed offset mismatch");
	static_assert(offsetof(KartSimDinput8ShmV1, ring) == 360, "ring offset mismatch");

	class TraceWriter
	{
	private:
		HANDLE hMapFile = nullptr;
		volatile KartSimDinput8TraceShmV1* shm = nullptr;
		ULONGLONG lastOpenAttemptMs = 0;
		int64_t cachedQpcFreq = 0;

		static bool ValidateHeader(const volatile KartSimDinput8TraceShmV1* s)
		{
			return s != nullptr
				&& s->magic == TRACE_MAGIC
				&& s->version == TRACE_VERSION
				&& s->struct_size == sizeof(KartSimDinput8TraceShmV1)
				&& s->capacity == TRACE_RING_CAPACITY;
		}

		static uint32_t AtomicLoad32(volatile uint32_t* ptr)
		{
			return static_cast<uint32_t>(InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(ptr), 0, 0));
		}

		static uint64_t AtomicLoad64(volatile uint64_t* ptr)
		{
			return static_cast<uint64_t>(InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(ptr), 0, 0));
		}

		int64_t GetQpcFreq(volatile KartSimDinput8TraceShmV1* s)
		{
			if (cachedQpcFreq <= 0)
			{
				LARGE_INTEGER freq = {};
				if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0)
				{
					cachedQpcFreq = freq.QuadPart;
				}
			}
			if (s && s->qpc_freq <= 0 && cachedQpcFreq > 0)
			{
				InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&s->qpc_freq), cachedQpcFreq);
			}
			return cachedQpcFreq;
		}

		static int32_t ComputeEventLagUs(int64_t pollQpc, uint64_t evQpc, int64_t qpcFreq)
		{
			if (evQpc == 0 || qpcFreq <= 0)
			{
				return -1;
			}
			if (pollQpc <= static_cast<int64_t>(evQpc))
			{
				return 0;
			}
			const uint64_t delta = static_cast<uint64_t>(pollQpc) - evQpc;
			const uint64_t maxDelta = static_cast<uint64_t>(qpcFreq) * 2000ull;
			if (delta >= maxDelta)
			{
				return 2147483647;
			}
			const uint64_t us = (delta * 1000000ull) / static_cast<uint64_t>(qpcFreq);
			return (us > 2147483647ull) ? 2147483647 : static_cast<int32_t>(us);
		}

		static void WriteRecord(volatile KartSimDinput8TraceShmV1* s, const KartSimTraceRecord& rec)
		{
			const uint64_t seq = AtomicLoad64(&s->write_seq);
			const size_t idx = static_cast<size_t>(seq % TRACE_RING_CAPACITY);
			volatile KartSimTraceRecord& dst = s->ring[idx];
			dst.poll_qpc = rec.poll_qpc;
			dst.run_seq = rec.run_seq;
			dst.event_lag_us = rec.event_lag_us;
			dst.tick_index = rec.tick_index;
			dst.injected_count = rec.injected_count;
			dst.physical_count = rec.physical_count;
			dst.first_dik = rec.first_dik;
			dst.first_down = rec.first_down;
			dst.flags = rec.flags;
			dst.seq_in_tick = rec.seq_in_tick;
			MemoryBarrier();
			InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&s->write_seq), static_cast<LONG64>(seq + 1));
		}

		static uint8_t BuildFlags(bool active, bool exclusive, bool hrOk, bool samePollCont)
		{
			uint8_t f = 0;
			if (active) f |= TRACE_REC_FLAG_ACTIVE;
			if (exclusive) f |= TRACE_REC_FLAG_EXCLUSIVE;
			if (hrOk) f |= TRACE_REC_FLAG_HR_OK;
			if (samePollCont) f |= TRACE_REC_FLAG_SAME_POLL_CONT;
			return f;
		}

	public:
		~TraceWriter()
		{
			Close();
		}

		void Close()
		{
			if (shm)
			{
				UnmapViewOfFile(const_cast<KartSimDinput8TraceShmV1*>(shm));
				shm = nullptr;
			}
			if (hMapFile)
			{
				CloseHandle(hMapFile);
				hMapFile = nullptr;
			}
		}

		volatile KartSimDinput8TraceShmV1* EnsureEnabled(DWORD processId)
		{
			const ULONGLONG nowMs = GetTickCount64();

			if (shm)
			{
				if (!ValidateHeader(shm) || (AtomicLoad32(&shm->flags) & TRACE_SHM_FLAG_ENABLED) == 0)
				{
					Close();
					lastOpenAttemptMs = nowMs;
					return nullptr;
				}
				return shm;
			}

			if (nowMs - lastOpenAttemptMs < 250)
			{
				return nullptr;
			}
			lastOpenAttemptMs = nowMs;

			HANDLE h = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, TRACE_SHM_NAME);
			if (!h)
			{
				return nullptr;
			}

			void* view = MapViewOfFile(h, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(KartSimDinput8TraceShmV1));
			if (!view)
			{
				CloseHandle(h);
				return nullptr;
			}

			auto* candidate = reinterpret_cast<volatile KartSimDinput8TraceShmV1*>(view);
			MemoryBarrier();
			if (!ValidateHeader(candidate) || (AtomicLoad32(&candidate->flags) & TRACE_SHM_FLAG_ENABLED) == 0)
			{
				UnmapViewOfFile(view);
				CloseHandle(h);
				return nullptr;
			}

			hMapFile = h;
			shm = candidate;
			InterlockedExchange(reinterpret_cast<volatile LONG*>(&shm->producer_pid), static_cast<LONG>(processId));
			GetQpcFreq(shm);
			return shm;
		}

		void EmitEmpty(volatile KartSimDinput8TraceShmV1* s, int64_t pollQpc, uint64_t runSeq, bool active, bool exclusive, bool hrOk, DWORD physicalCount)
		{
			if (!s)
			{
				return;
			}
			KartSimTraceRecord rec = {};
			rec.poll_qpc = pollQpc;
			rec.run_seq = runSeq;
			rec.event_lag_us = -1;
			rec.tick_index = 0;
			rec.injected_count = 0;
			rec.physical_count = (physicalCount > 0xFFFFu) ? 0xFFFFu : static_cast<uint16_t>(physicalCount);
			rec.first_dik = 0;
			rec.first_down = 0;
			rec.flags = BuildFlags(active, exclusive, hrOk, false);
			rec.seq_in_tick = 0;
			WriteRecord(s, rec);
		}

		void EmitEvent(volatile KartSimDinput8TraceShmV1* s, int64_t pollQpc, uint64_t runSeq, bool active, bool exclusive, bool hrOk, bool samePollCont, DWORD injectedCount, DWORD physicalCount, const KartSimDinput8Event& ev)
		{
			if (!s)
			{
				return;
			}
			const int64_t qpcFreq = GetQpcFreq(s);
			KartSimTraceRecord rec = {};
			rec.poll_qpc = pollQpc;
			rec.run_seq = runSeq;
			rec.event_lag_us = ComputeEventLagUs(pollQpc, ev.qpc_time, qpcFreq);
			rec.tick_index = ev.tick_index;
			rec.injected_count = (injectedCount > 0xFFFFu) ? 0xFFFFu : static_cast<uint16_t>(injectedCount);
			rec.physical_count = (physicalCount > 0xFFFFu) ? 0xFFFFu : static_cast<uint16_t>(physicalCount);
			rec.first_dik = static_cast<uint8_t>(ev.dik_code & 0xFFu);
			rec.first_down = ev.down ? 1u : 0u;
			rec.flags = BuildFlags(active, exclusive, hrOk, samePollCont);
			rec.seq_in_tick = static_cast<uint8_t>(ev.seq_in_tick & 0xFFu);
			WriteRecord(s, rec);
		}
	};

	class Consumer
	{
	private:
		HANDLE hMapFile = nullptr;
		volatile KartSimDinput8ShmV1* shm = nullptr;
		ULONGLONG lastOpenAttemptMs = 0;
		ULONGLONG lastAliveCheckMs = 0;
		DWORD lastTimeStamp = 0;
		DWORD sequenceCounter = 0;
		TraceWriter trace;

		static bool ValidateHeader(const volatile KartSimDinput8ShmV1* s)
		{
			return s != nullptr
				&& s->magic == MAGIC
				&& s->version == VERSION
				&& s->struct_size == sizeof(KartSimDinput8ShmV1)
				&& s->ring_capacity == RING_CAPACITY;
		}

		static bool IsProcessDead(uint32_t pid)
		{
			if (pid == 0)
			{
				return false;
			}
			HANDLE hProc = OpenProcess(SYNCHRONIZE, FALSE, pid);
			if (!hProc)
			{
				// ERROR_INVALID_PARAMETER indicates the PID no longer exists
				return GetLastError() == ERROR_INVALID_PARAMETER;
			}
			const DWORD waitRes = WaitForSingleObject(hProc, 0);
			CloseHandle(hProc);
			return waitRes == WAIT_OBJECT_0;
		}

		static uint32_t AtomicLoad32(volatile uint32_t* ptr)
		{
			return static_cast<uint32_t>(InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(ptr), 0, 0));
		}

		static uint64_t AtomicLoad64(volatile uint64_t* ptr)
		{
			return static_cast<uint64_t>(InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(ptr), 0, 0));
		}

		static void ReadConsistentRunAndCursors(
			volatile KartSimDinput8ShmV1* s,
			uint32_t& outFlags,
			uint64_t& outRunSeq,
			uint64_t& outWriteSeq,
			uint64_t& outReadSeq)
		{
			for (int attempt = 0; attempt < 3; ++attempt)
			{
				const uint64_t runBefore = AtomicLoad64(&s->run_seq);
				outFlags = AtomicLoad32(&s->flags);
				outRunSeq = runBefore;
				outWriteSeq = AtomicLoad64(&s->write_seq);
				outReadSeq = AtomicLoad64(&s->read_seq);
				MemoryBarrier();
				if (AtomicLoad64(&s->run_seq) == runBefore)
				{
					break;
				}
			}
		}

		DWORD NextTimeStamp()
		{
			DWORD ts = GetTickCount();
			if (ts < lastTimeStamp)
			{
				ts = lastTimeStamp;
			}
			lastTimeStamp = ts;
			return ts;
		}

	public:
		~Consumer()
		{
			Close();
		}

		void Close()
		{
			trace.Close();
			if (shm)
			{
				UnmapViewOfFile(const_cast<KartSimDinput8ShmV1*>(shm));
				shm = nullptr;
			}
			if (hMapFile)
			{
				CloseHandle(hMapFile);
				hMapFile = nullptr;
			}
		}

		volatile KartSimDinput8ShmV1* EnsureMapped()
		{
			const ULONGLONG nowMs = GetTickCount64();

			if (shm)
			{
				if (!ValidateHeader(shm))
				{
					Close();
					return nullptr;
				}

				const uint32_t flags = AtomicLoad32(&shm->flags);
				const uint64_t w = AtomicLoad64(&shm->write_seq);
				const uint64_t r = AtomicLoad64(&shm->read_seq);
				const bool pending = (w > r);

				// Detach from orphaned section if producer exited or shut down cleanly after queue drained
				if ((flags & FLAG_PRODUCER_READY) == 0 && !pending && (flags & FLAG_ACTIVE) == 0)
				{
					Close();
					lastOpenAttemptMs = nowMs;
					return nullptr;
				}

				if (nowMs - lastAliveCheckMs >= 500)
				{
					lastAliveCheckMs = nowMs;
					const uint32_t prodPid = AtomicLoad32(&shm->producer_pid);
					if (IsProcessDead(prodPid))
					{
						Close();
						lastOpenAttemptMs = nowMs;
						return nullptr;
					}
				}

				return shm;
			}

			if (nowMs - lastOpenAttemptMs < 100)
			{
				return nullptr;
			}
			lastOpenAttemptMs = nowMs;

			HANDLE h = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, SHM_NAME);
			if (!h)
			{
				return nullptr;
			}

			void* view = MapViewOfFile(h, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(KartSimDinput8ShmV1));
			if (!view)
			{
				CloseHandle(h);
				return nullptr;
			}

			auto* candidate = reinterpret_cast<volatile KartSimDinput8ShmV1*>(view);
			MemoryBarrier();
			if (!ValidateHeader(candidate))
			{
				UnmapViewOfFile(view);
				CloseHandle(h);
				return nullptr;
			}

			hMapFile = h;
			shm = candidate;
			lastAliveCheckMs = nowMs;
			InterlockedExchange(reinterpret_cast<volatile LONG*>(&shm->consumer_pid), static_cast<LONG>(GetCurrentProcessId()));
			return shm;
		}

		bool IsActiveOrPending()
		{
			volatile KartSimDinput8ShmV1* s = EnsureMapped();
			if (!s)
			{
				return false;
			}
			uint32_t flags = 0;
			uint64_t runSeq = 0;
			uint64_t writeSeq = 0;
			uint64_t readSeq = 0;
			ReadConsistentRunAndCursors(s, flags, runSeq, writeSeq, readSeq);
			return (flags & FLAG_ACTIVE) != 0 || writeSeq > readSeq;
		}

		HRESULT ProcessGetDeviceState(IDirectInputDevice8W* proxy, DWORD processId, DWORD cbData, LPVOID lpvData)
		{
			volatile KartSimDinput8ShmV1* s = EnsureMapped();
			if (!s || cbData != 256 || !lpvData)
			{
				return proxy->GetDeviceState(cbData, lpvData);
			}

			InterlockedExchange(reinterpret_cast<volatile LONG*>(&s->consumer_pid), static_cast<LONG>(processId));
			LARGE_INTEGER qpc = {};
			QueryPerformanceCounter(&qpc);
			InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&s->last_poll_qpc), qpc.QuadPart);
			InterlockedIncrement(reinterpret_cast<volatile LONG*>(&s->hook_hits_state));

			const uint32_t flags = AtomicLoad32(&s->flags);
			const bool active = (flags & FLAG_ACTIVE) != 0;
			const bool exclusive = active && ((flags & FLAG_EXCLUSIVE) != 0);

			HRESULT hr = DI_OK;
			if (exclusive)
			{
				ZeroMemory(lpvData, 256);
			}
			else
			{
				hr = proxy->GetDeviceState(cbData, lpvData);
				if (FAILED(hr))
				{
					if (!active)
					{
						return hr;
					}
					ZeroMemory(lpvData, 256);
					hr = DI_OK;
				}
			}

			if (active)
			{
				MemoryBarrier();
				BYTE* out = reinterpret_cast<BYTE*>(lpvData);
				for (size_t i = 0; i < 256; ++i)
				{
					out[i] |= static_cast<BYTE>(s->key_state[i] & 0x80u);
				}
			}

			return hr;
		}

		HRESULT ProcessGetDeviceData(IDirectInputDevice8W* proxy, DWORD processId, DWORD cbObjectData, LPDIDEVICEOBJECTDATA rgdod, LPDWORD pdwInOut, DWORD dwFlags)
		{
			const bool shouldTrace = (pdwInOut != nullptr) && (rgdod != nullptr) && ((dwFlags & DIGDD_PEEK) == 0);
			volatile KartSimDinput8TraceShmV1* traceShm = shouldTrace ? trace.EnsureEnabled(processId) : nullptr;
			int64_t pollQpc = 0;
			if (traceShm)
			{
				LARGE_INTEGER tq = {};
				QueryPerformanceCounter(&tq);
				pollQpc = tq.QuadPart;
			}

			volatile KartSimDinput8ShmV1* s = EnsureMapped();
			if (!s)
			{
				HRESULT hr = proxy->GetDeviceData(cbObjectData, rgdod, pdwInOut, dwFlags);
				if (traceShm)
				{
					const DWORD phys = (SUCCEEDED(hr) && pdwInOut) ? *pdwInOut : 0;
					trace.EmitEmpty(traceShm, pollQpc, 0, false, false, SUCCEEDED(hr), phys);
				}
				return hr;
			}

			InterlockedExchange(reinterpret_cast<volatile LONG*>(&s->consumer_pid), static_cast<LONG>(processId));
			LARGE_INTEGER qpc = {};
			if (pollQpc != 0)
			{
				qpc.QuadPart = pollQpc;
			}
			else
			{
				QueryPerformanceCounter(&qpc);
			}
			InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&s->last_poll_qpc), qpc.QuadPart);
			InterlockedIncrement(reinterpret_cast<volatile LONG*>(&s->hook_hits_data));

			uint32_t flags = 0;
			uint64_t runSeq = 0;
			uint64_t writeSeq = 0;
			uint64_t readSeq = 0;
			ReadConsistentRunAndCursors(s, flags, runSeq, writeSeq, readSeq);

			const bool active = (flags & FLAG_ACTIVE) != 0;
			const bool exclusive = active && ((flags & FLAG_EXCLUSIVE) != 0);

			bool overflowed = false;
			uint64_t availInj = 0;
			if (writeSeq > readSeq)
			{
				availInj = writeSeq - readSeq;
				if (availInj > RING_CAPACITY)
				{
					readSeq = writeSeq - RING_CAPACITY;
					availInj = RING_CAPACITY;
					overflowed = true;
				}
			}

			if (!active && availInj == 0)
			{
				HRESULT hr = proxy->GetDeviceData(cbObjectData, rgdod, pdwInOut, dwFlags);
				if (traceShm)
				{
					const DWORD phys = (SUCCEEDED(hr) && pdwInOut) ? *pdwInOut : 0;
					trace.EmitEmpty(traceShm, pollQpc, runSeq, false, false, SUCCEEDED(hr), phys);
				}
				return hr;
			}

			if (!pdwInOut || (rgdod && *pdwInOut == 0))
			{
				return DIERR_INVALIDPARAM;
			}
			if (rgdod && cbObjectData != sizeof(DIDEVICEOBJECTDATA_DX3) && cbObjectData != sizeof(DIDEVICEOBJECTDATA))
			{
				*pdwInOut = 0;
				return DIERR_INVALIDPARAM;
			}

			const bool isPeek = (dwFlags & DIGDD_PEEK) != 0;
			const bool isFlush = (rgdod == nullptr && *pdwInOut == INFINITE && !isPeek);
			const bool isOverflowQuery = (rgdod == nullptr && *pdwInOut == 0);

			if (isFlush)
			{
				proxy->GetDeviceData(cbObjectData, nullptr, pdwInOut, 0);
				InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&s->read_seq), static_cast<LONG64>(writeSeq));
				return DI_OK;
			}

			if (isOverflowQuery)
			{
				HRESULT hr = proxy->GetDeviceData(cbObjectData, nullptr, pdwInOut, dwFlags);
				if (overflowed)
				{
					return DI_BUFFEROVERFLOW;
				}
				if (exclusive && FAILED(hr))
				{
					*pdwInOut = 0;
					return DI_OK;
				}
				return hr;
			}

			if (rgdod == nullptr)
			{
				if (exclusive)
				{
					*pdwInOut = static_cast<DWORD>(availInj);
					return overflowed ? DI_BUFFEROVERFLOW : DI_OK;
				}
				HRESULT hr = proxy->GetDeviceData(cbObjectData, nullptr, pdwInOut, dwFlags);
				if (SUCCEEDED(hr))
				{
					const uint64_t total = static_cast<uint64_t>(*pdwInOut) + availInj;
					*pdwInOut = (total > 0xFFFFFFFFull) ? 0xFFFFFFFFu : static_cast<DWORD>(total);
				}
				else
				{
					*pdwInOut = static_cast<DWORD>(availInj);
					hr = DI_OK;
				}
				return (overflowed && hr == DI_OK) ? DI_BUFFEROVERFLOW : hr;
			}

			const DWORD requested = *pdwInOut;
			DWORD physCount = 0;
			HRESULT hr = DI_OK;

			if (exclusive)
			{
				DWORD flushCount = INFINITE;
				proxy->GetDeviceData(cbObjectData, nullptr, &flushCount, 0);
			}
			else
			{
				DWORD physReq = requested;
				hr = proxy->GetDeviceData(cbObjectData, rgdod, &physReq, dwFlags);
				if (SUCCEEDED(hr))
				{
					physCount = physReq;
					for (DWORD i = 0; i < physCount; ++i)
					{
						const DIDEVICEOBJECTDATA_DX3* entry = reinterpret_cast<const DIDEVICEOBJECTDATA_DX3*>(
							reinterpret_cast<const BYTE*>(rgdod) + static_cast<size_t>(i) * cbObjectData);
						if (entry->dwTimeStamp > lastTimeStamp)
						{
							lastTimeStamp = entry->dwTimeStamp;
						}
						if (entry->dwSequence > sequenceCounter)
						{
							sequenceCounter = entry->dwSequence;
						}
					}
				}
				else
				{
					physCount = 0;
					hr = DI_OK;
				}
			}

			const DWORD cap = (requested > physCount) ? (requested - physCount) : 0;
			const DWORD injToCopy = (availInj < static_cast<uint64_t>(cap)) ? static_cast<DWORD>(availInj) : cap;
			const DWORD ts = NextTimeStamp();
			const HRESULT resultHr = (overflowed || hr == DI_BUFFEROVERFLOW) ? DI_BUFFEROVERFLOW : DI_OK;

			for (DWORD i = 0; i < injToCopy; ++i)
			{
				const size_t ringIdx = static_cast<size_t>((readSeq + i) % RING_CAPACITY);
				const KartSimDinput8Event ev = {
					s->ring[ringIdx].dik_code,
					s->ring[ringIdx].down,
					s->ring[ringIdx].tick_index,
					s->ring[ringIdx].seq_in_tick,
					s->ring[ringIdx].qpc_time
				};

				BYTE* dst = reinterpret_cast<BYTE*>(rgdod) + static_cast<size_t>(physCount + i) * cbObjectData;
				DIDEVICEOBJECTDATA_DX3* dx3 = reinterpret_cast<DIDEVICEOBJECTDATA_DX3*>(dst);
				dx3->dwOfs = ev.dik_code & 0xFFu;
				dx3->dwData = ev.down ? 0x80u : 0x00u;
				dx3->dwTimeStamp = ts;
				dx3->dwSequence = ++sequenceCounter;

				if (cbObjectData == sizeof(DIDEVICEOBJECTDATA))
				{
					reinterpret_cast<LPDIDEVICEOBJECTDATA>(dst)->uAppData = 0;
				}

				if (traceShm)
				{
					trace.EmitEvent(traceShm, pollQpc, runSeq, active, exclusive, SUCCEEDED(resultHr), i > 0, injToCopy, physCount, ev);
				}
			}

			if (traceShm && injToCopy == 0)
			{
				trace.EmitEmpty(traceShm, pollQpc, runSeq, active, exclusive, SUCCEEDED(resultHr), physCount);
			}

			if (!isPeek && (injToCopy > 0 || overflowed))
			{
				InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&s->read_seq), static_cast<LONG64>(readSeq + injToCopy));
				if (injToCopy > 0)
				{
					InterlockedAdd64(reinterpret_cast<volatile LONG64*>(&s->events_consumed), static_cast<LONG64>(injToCopy));
				}
			}

			*pdwInOut = physCount + injToCopy;

			return resultHr;
		}
	};
}

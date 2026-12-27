#pragma once

#include "Settings\Settings.h"
#include "Logging\Logging.h"

class AddressLookupTableD3d9Object
{
private:
	IUnknown* m_lookupIdentity = nullptr;

public:
	virtual ~AddressLookupTableD3d9Object() {}
	IUnknown* GetLookupIdentity() const { return m_lookupIdentity; }
	void SetLookupIdentity(IUnknown* identity) { m_lookupIdentity = identity; }
};

class AddressLookupTableD3d9
{
private:
	static constexpr size_t MaxCacheIndex = 15;

	bool ConstructorFlag = false;
	IUnknown* m_pendingProxy = nullptr;
	IUnknown* m_pendingIdentity = nullptr;

	struct FlatPtrMap
	{
		static constexpr uintptr_t EMPTY_KEY = 0;
		static constexpr uintptr_t TOMBSTONE_KEY = 1;

		struct Slot
		{
			uintptr_t key = EMPTY_KEY;
			AddressLookupTableD3d9Object* value = nullptr;
		};

		Slot* slots = nullptr;
		size_t capacity = 0;
		size_t count = 0;
		size_t used = 0;
		unsigned int shift = 64;

		FlatPtrMap() = default;
		~FlatPtrMap() { delete[] slots; }
		FlatPtrMap(const FlatPtrMap&) = delete;
		FlatPtrMap& operator=(const FlatPtrMap&) = delete;

		inline size_t HashKey(uintptr_t k) const
		{
			return static_cast<size_t>(((k >> 4) * 0x9E3779B97F4A7C15ULL) >> shift);
		}

		inline size_t GetSize() const { return count; }
		inline bool Empty() const { return count == 0; }

		void ClearStorage()
		{
			delete[] slots;
			slots = nullptr;
			capacity = 0;
			count = 0;
			used = 0;
			shift = 64;
		}

		void Rehash(size_t newCap)
		{
			Slot* newSlots = new Slot[newCap]();
			unsigned int newShift = 64;
			for (size_t c = newCap; c > 1; c >>= 1)
			{
				--newShift;
			}

			size_t mask = newCap - 1;
			size_t newCount = 0;
			for (size_t i = 0; i < capacity; ++i)
			{
				if (slots[i].key > TOMBSTONE_KEY)
				{
					size_t idx = static_cast<size_t>(((slots[i].key >> 4) * 0x9E3779B97F4A7C15ULL) >> newShift);
					while (newSlots[idx].key != EMPTY_KEY)
					{
						idx = (idx + 1) & mask;
					}
					newSlots[idx] = slots[i];
					++newCount;
				}
			}

			delete[] slots;
			slots = newSlots;
			capacity = newCap;
			shift = newShift;
			count = newCount;
			used = newCount;
		}

		AddressLookupTableD3d9Object* Find(const void* ptr) const
		{
			uintptr_t k = reinterpret_cast<uintptr_t>(ptr);
			if (k <= TOMBSTONE_KEY || capacity == 0)
			{
				return nullptr;
			}

			size_t mask = capacity - 1;
			size_t idx = HashKey(k);
			for (;;)
			{
				const Slot& s = slots[idx];
				if (s.key == k)
				{
					return s.value;
				}
				if (s.key == EMPTY_KEY)
				{
					return nullptr;
				}
				idx = (idx + 1) & mask;
			}
		}

		void Insert(const void* ptr, AddressLookupTableD3d9Object* val)
		{
			uintptr_t k = reinterpret_cast<uintptr_t>(ptr);
			if (k <= TOMBSTONE_KEY)
			{
				return;
			}

			// First check if key already exists so overwriting doesn't trigger unnecessary growth
			if (capacity != 0)
			{
				size_t mask = capacity - 1;
				size_t idx = HashKey(k);
				for (;;)
				{
					Slot& s = slots[idx];
					if (s.key == k)
					{
						s.value = val;
						return;
					}
					if (s.key == EMPTY_KEY)
					{
						break;
					}
					idx = (idx + 1) & mask;
				}
			}

			if (capacity == 0)
			{
				Rehash(16);
			}
			else if ((used + 1) * 20 > capacity * 13)
			{
				// Compact tombstones in-place if fewer than half the slots are live
				Rehash((count * 2 < capacity) ? capacity : (capacity * 2));
			}

			size_t mask = capacity - 1;
			size_t idx = HashKey(k);
			size_t firstTomb = capacity;
			for (;;)
			{
				Slot& s = slots[idx];
				if (s.key == TOMBSTONE_KEY)
				{
					if (firstTomb == capacity)
					{
						firstTomb = idx;
					}
				}
				else if (s.key == EMPTY_KEY)
				{
					if (firstTomb != capacity)
					{
						slots[firstTomb].key = k;
						slots[firstTomb].value = val;
					}
					else
					{
						s.key = k;
						s.value = val;
						++used;
					}
					++count;
					return;
				}
				idx = (idx + 1) & mask;
			}
		}

		bool EraseKeyIfValue(const void* ptr, const AddressLookupTableD3d9Object* expected)
		{
			uintptr_t k = reinterpret_cast<uintptr_t>(ptr);
			if (k <= TOMBSTONE_KEY || capacity == 0)
			{
				return false;
			}

			size_t mask = capacity - 1;
			size_t idx = HashKey(k);
			for (;;)
			{
				Slot& s = slots[idx];
				if (s.key == k)
				{
					if (s.value == expected)
					{
						s.key = TOMBSTONE_KEY;
						s.value = nullptr;
						--count;
						return true;
					}
					return false;
				}
				if (s.key == EMPTY_KEY)
				{
					return false;
				}
				idx = (idx + 1) & mask;
			}
		}

		bool EraseByValue(const AddressLookupTableD3d9Object* expected)
		{
			for (size_t i = 0; i < capacity; ++i)
			{
				if (slots[i].key > TOMBSTONE_KEY && slots[i].value == expected)
				{
					slots[i].key = TOMBSTONE_KEY;
					slots[i].value = nullptr;
					--count;
					return true;
				}
			}
			return false;
		}

		bool ContainsValue(const AddressLookupTableD3d9Object* expected) const
		{
			for (size_t i = 0; i < capacity; ++i)
			{
				if (slots[i].key > TOMBSTONE_KEY && slots[i].value == expected)
				{
					return true;
				}
			}
			return false;
		}

		void Swap(FlatPtrMap& other) noexcept
		{
			std::swap(slots, other.slots);
			std::swap(capacity, other.capacity);
			std::swap(count, other.count);
			std::swap(used, other.used);
			std::swap(shift, other.shift);
		}
	};

	FlatPtrMap g_map[MaxCacheIndex];

	template <typename T>
	struct AddressCacheIndex {};
	template <>
	struct AddressCacheIndex<m_IDirect3DCubeTexture9> { static constexpr size_t CacheIndex = 0; };
	template <>
	struct AddressCacheIndex<m_IDirect3DIndexBuffer9> { static constexpr size_t CacheIndex = 1; };
	template <>
	struct AddressCacheIndex<m_IDirect3DPixelShader9> { static constexpr size_t CacheIndex = 2; };
	template <>
	struct AddressCacheIndex<m_IDirect3DQuery9> { static constexpr size_t CacheIndex = 3; };
	template <>
	struct AddressCacheIndex<m_IDirect3DStateBlock9> { static constexpr size_t CacheIndex = 4; };
	template <>
	struct AddressCacheIndex<m_IDirect3DSurface9> { static constexpr size_t CacheIndex = 5; };
	template <>
	struct AddressCacheIndex<m_IDirect3DSwapChain9Ex> { static constexpr size_t CacheIndex = 6; };
	template <>
	struct AddressCacheIndex<m_IDirect3DTexture9> { static constexpr size_t CacheIndex = 7; };
	template <>
	struct AddressCacheIndex<m_IDirect3DVertexBuffer9> { static constexpr size_t CacheIndex = 8; };
	template <>
	struct AddressCacheIndex<m_IDirect3DVertexDeclaration9> { static constexpr size_t CacheIndex = 9; };
	template <>
	struct AddressCacheIndex<m_IDirect3DVertexShader9> { static constexpr size_t CacheIndex = 10; };
	template <>
	struct AddressCacheIndex<m_IDirect3DVolume9> { static constexpr size_t CacheIndex = 11; };
	template <>
	struct AddressCacheIndex<m_IDirect3DVolumeTexture9> { static constexpr size_t CacheIndex = 12; };
	template <>
	struct AddressCacheIndex<m_IDirect3DVideoDevice9> { static constexpr size_t CacheIndex = 13; };
	template <>
	struct AddressCacheIndex<m_IDirect3DDXVADevice9> { static constexpr size_t CacheIndex = 14; };

	// General template function for CreateInterface
	template <typename T, typename D, typename L>
	inline T* CreateInterface(T* Proxy, D* Device, REFIID riid, L Data);

	template <typename T>
	inline IUnknown* GetIndentityInterface(IUnknown* Proxy)
	{
		ComPtr<IUnknown> pAddress;
		if (SUCCEEDED(Proxy->QueryInterface(IID_IUnknown, (void**)pAddress.GetAddressOf())) && pAddress.Get())
		{
			return pAddress.Get();
		}

		return Proxy;
	}

	template <typename T>
	inline T* FindInterface(IUnknown* Proxy, IUnknown* identity)
	{
		constexpr size_t CacheIndex = AddressCacheIndex<T>::CacheIndex;

		AddressLookupTableD3d9Object* found = g_map[CacheIndex].Find(identity);
		if (found)
		{
			T* addr = static_cast<T*>(found);
			addr->AddRef();
			Proxy->Release();
			return addr;
		}

		return nullptr;
	}

	template <typename T>
	inline T* FindInterface(IUnknown* Proxy)
	{
		return FindInterface<T>(Proxy, GetIndentityInterface<T>(Proxy));
	}

public:
	explicit AddressLookupTableD3d9() {}
	~AddressLookupTableD3d9()
	{
		ConstructorFlag = true;
		DeleteAll();
	}

	template <typename T, typename D, typename L>
	T* FindCreateAddress(IUnknown* Proxy, D* Device, REFIID riid, L Data)
	{
		if (!Proxy)
		{
			return nullptr;
		}

		IUnknown* identity = GetIndentityInterface<T>(Proxy);
		T* addr = FindInterface<T>(Proxy, identity);
		if (addr)
		{
			addr->InitInterface(Device, riid, Data);
			return addr;
		}

		struct PendingIdentityGuard
		{
			IUnknown*& proxySlot;
			IUnknown*& idSlot;
			~PendingIdentityGuard()
			{
				proxySlot = nullptr;
				idSlot = nullptr;
			}
		} guard{ m_pendingProxy, m_pendingIdentity };

		IUnknown* object = nullptr;
		if (SUCCEEDED(Proxy->QueryInterface(riid, (void**)&object)) && object)
		{
			Proxy->Release();
			m_pendingProxy = object;
			m_pendingIdentity = identity;
			return CreateInterface((T*)object, Device, riid, Data);
		}

		m_pendingProxy = Proxy;
		m_pendingIdentity = identity;
		return CreateInterface((T*)Proxy, Device, riid, Data);
	}

	template <typename T>
	T* FindAddress(IUnknown* Proxy)
	{
		if (!Proxy)
		{
			return nullptr;
		}

		T* addr = FindInterface<T>(Proxy);
		if (addr)
		{
			return addr;
		}

		LOG_LIMIT(100, __FUNCTION__ << " Error: could not find interface for index: " << AddressCacheIndex<T>::CacheIndex);
		return nullptr;
	}

	template <typename T, typename M>
	M* GetSafeProxyInterface(T* WrapperInterface)
	{
		constexpr size_t CacheIndex = AddressCacheIndex<T>::CacheIndex;

		if (g_map[CacheIndex].ContainsValue(WrapperInterface))
		{
			return WrapperInterface->GetProxyInterface();
		}

		return nullptr;
	}

	template <typename T>
	void SaveAddress(T* Wrapper, IUnknown* Proxy)
	{
		if (!Wrapper || !Proxy)
		{
			return;
		}

		constexpr UINT CacheIndex = AddressCacheIndex<T>::CacheIndex;

		IUnknown* identity = (m_pendingProxy == Proxy && m_pendingIdentity)
			? m_pendingIdentity
			: GetIndentityInterface<T>(Proxy);
		m_pendingProxy = nullptr;
		m_pendingIdentity = nullptr;

		// Record identity for O(1) DeleteAddress and save entry in map
		Wrapper->SetLookupIdentity(identity);
		g_map[CacheIndex].Insert(identity, Wrapper);
	}

	template <typename T>
	void DeleteAddress(T* Wrapper)
	{
		if (!Wrapper || ConstructorFlag)
		{
			return;
		}

		constexpr size_t CacheIndex = AddressCacheIndex<T>::CacheIndex;

		IUnknown* identity = Wrapper->GetLookupIdentity();
		if (identity && g_map[CacheIndex].EraseKeyIfValue(identity, Wrapper))
		{
			Wrapper->SetLookupIdentity(nullptr);
			return;
		}

		g_map[CacheIndex].EraseByValue(Wrapper);
		Wrapper->SetLookupIdentity(nullptr);
	}

	void DeleteAll()
	{
		for (size_t i = 0; i < MaxCacheIndex; ++i)
		{
			// Swap into local map so re-entrant calls see an empty table and cannot invalidate iteration
			FlatPtrMap local;
			g_map[i].Swap(local);
			for (size_t s = 0; s < local.capacity; ++s)
			{
				if (local.slots[s].key > FlatPtrMap::TOMBSTONE_KEY)
				{
					AddressLookupTableD3d9Object* InterfaceCache = local.slots[s].value;
					local.slots[s].key = FlatPtrMap::TOMBSTONE_KEY;
					local.slots[s].value = nullptr;
					if (InterfaceCache)
					{
						delete InterfaceCache;
					}
				}
			}
		}
	}

	size_t GetSize() const
	{
		size_t total = 0;
		for (size_t i = 0; i < MaxCacheIndex; ++i)
		{
			total += g_map[i].GetSize();
		}
		return total;
	}
};

class StateBlockCache
{
private:
	m_IDirect3DStateBlock9* head = nullptr;
	m_IDirect3DStateBlock9* tail = nullptr;
	size_t count = 0;

public:
	StateBlockCache() = default;
	~StateBlockCache() = default;

	inline size_t size() const { return count; }
	inline bool empty() const { return count == 0; }
	inline m_IDirect3DStateBlock9* back() const { return tail; }
	inline m_IDirect3DStateBlock9* front() const { return head; }
	void AddStateBlock(m_IDirect3DStateBlock9* stateBlock);
	void RemoveStateBlock(m_IDirect3DStateBlock9* stateBlock);
};

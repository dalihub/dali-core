#ifndef DALI_INTEGRATION_API_OPEN_HASH_SET_H
#define DALI_INTEGRATION_API_OPEN_HASH_SET_H

/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

// EXTERNAL INCLUDES
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

// INTERNAL INCLUDES
#include <dali/public-api/common/dali-common.h>

namespace DALI_NAMESPACE::Integration
{
/**
 * @brief Store unsigned keys directly and pointers as address-sized integers.
 * @tparam Key Unsigned integer or object pointer. Encodings 0 and 1 are reserved.
 */
template<typename Key>
struct OpenHashSetTraits
{
  using Storage = std::conditional_t<std::is_pointer_v<Key>, std::uintptr_t, Key>;

  /**
   * @brief Encode a key for storage.
   * @param[in] key The input key.
   * @return The slot value.
   */
  static Storage Encode(Key key)
  {
    if constexpr(std::is_pointer_v<Key>)
    {
      return key ? reinterpret_cast<std::uintptr_t>(key) : 0u;
    }
    else
    {
      return key;
    }
  }

  /**
   * @brief Recover a live key.
   * @param[in] value The slot value.
   * @return The original key.
   */
  static Key Decode(Storage value)
  {
    if constexpr(std::is_pointer_v<Key>)
    {
      return reinterpret_cast<Key>(value);
    }
    else
    {
      return value;
    }
  }
};

/**
 * @brief Linear-probing set with one unsigned integer per slot.
 *
 * Erase marks a tombstone without moving other keys. Insertion may rebuild
 * the table and invalidate all iterators. Iteration scans the capacity.
 * @tparam Key Type returned by iteration.
 * @tparam Traits Reversible encoding into an unsigned integer. Zero represents
 * an empty slot and one a tombstone. Live encodings must be unique and >= 2.
 */
template<typename Key, typename Traits = OpenHashSetTraits<Key>>
class OpenHashSet
{
  using Storage = typename Traits::Storage;
  static_assert(std::is_unsigned_v<Storage> && sizeof(Storage) <= sizeof(uint64_t));

  static constexpr Storage  EMPTY            = 0u;
  static constexpr Storage  TOMBSTONE        = 1u;
  static constexpr uint32_t INITIAL_CAPACITY = 8u;

public:
  /** @brief Create an empty table with no allocation. */
  OpenHashSet()                              = default;
  OpenHashSet(const OpenHashSet&)            = delete;
  OpenHashSet& operator=(const OpenHashSet&) = delete;

  /** @brief Read-only iterator that decodes live slots on demand. */
  class Iterator
  {
  public:
    /**
     * @brief Read the current key.
     * @return The decoded key by value.
     */
    Key operator*() const
    {
      return Traits::Decode(mSlots[mIndex]);
    }

    /**
     * @brief Advance to the next live slot.
     * @return This iterator.
     */
    Iterator& operator++()
    {
      ++mIndex;
      SkipUnused();
      return *this;
    }

    /**
     * @brief Compare positions.
     * @param[in] other Iterator to compare.
     * @return True for the same slot, false otherwise.
     */
    bool operator==(const Iterator& other) const
    {
      return mSlots == other.mSlots && mIndex == other.mIndex;
    }

    /**
     * @brief Compare positions.
     * @param[in] other Iterator to compare.
     * @return True for different slots, false otherwise.
     */
    bool operator!=(const Iterator& other) const
    {
      return !(*this == other);
    }

  private:
    friend class OpenHashSet;

    /**
     * @brief Start at or after a slot.
     * @param[in] set Set being traversed.
     * @param[in] index First slot to consider.
     */
    Iterator(const OpenHashSet& set, uint32_t index)
    : mSlots(set.mSlots.get()),
      mIndex(index),
      mCapacity(set.mCapacity)
    {
      SkipUnused();
    }

    /** @brief Skip empty and deleted slots. */
    void SkipUnused()
    {
      while(mIndex < mCapacity && mSlots[mIndex] <= TOMBSTONE)
      {
        ++mIndex;
      }
    }

    const Storage* mSlots;
    uint32_t       mIndex;
    uint32_t       mCapacity;
  };

  /**
   * @brief Get the first live slot.
   * @return The first iterator or end() for an empty set.
   */
  Iterator begin() const
  {
    return Iterator(*this, mSize ? 0u : mCapacity);
  }

  /**
   * @brief Get the end position.
   * @return The past-the-end iterator.
   */
  Iterator end() const
  {
    return Iterator(*this, mCapacity);
  }

  /**
   * @brief Look up a key.
   * @param[in] key Key to locate.
   * @return Iterator to the key, or end() if absent.
   */
  Iterator Find(Key key) const
  {
    return Iterator(*this, Locate(Traits::Encode(key)));
  }

  /**
   * @brief Insert a key without duplicates.
   * @param[in] key Key with a non-reserved encoding.
   * @return True if inserted, false if already present.
   */
  bool Insert(Key key)
  {
    const Storage value = Traits::Encode(key);
    DALI_ASSERT_ALWAYS(value > TOMBSTONE && "Reserved OpenHashSet encoding");
    // As in OpenHashMap, compact at 75% occupancy unless >= 62.5% is live.
    if(mOccupied >= mCapacity - mCapacity / 4u)
    {
      const bool grow = mSize >= mCapacity / 8u * 5u;
      DALI_ASSERT_ALWAYS(!grow || mCapacity < (1u << 31u));
      Rebuild(mCapacity == 0u ? INITIAL_CAPACITY : (grow ? mCapacity * 2u : mCapacity));
    }

    uint32_t index   = HashIndex(value);
    uint32_t deleted = mCapacity;
    while(mSlots[index] != EMPTY)
    {
      if(mSlots[index] == value)
      {
        return false;
      }
      if(mSlots[index] == TOMBSTONE && deleted == mCapacity)
      {
        deleted = index;
      }
      index = (index + 1u) & (mCapacity - 1u);
    }
    if(deleted != mCapacity)
    {
      index = deleted;
    }
    else
    {
      ++mOccupied;
    }
    mSlots[index] = value;
    ++mSize;
    return true;
  }

  /**
   * @brief Mark a key deleted without rebuilding or shifting entries.
   * @param[in] key Key to remove.
   * @return True if removed, false if absent.
   */
  bool Erase(Key key)
  {
    const uint32_t index = Locate(Traits::Encode(key));
    if(index == mCapacity)
    {
      return false;
    }
    mSlots[index] = TOMBSTONE;
    --mSize;
    return true;
  }

  /**
   * @brief Count live keys.
   * @return Number of keys.
   */
  uint32_t Count() const
  {
    return mSize;
  }

  /**
   * @brief Query allocated storage.
   * @return Number of slots including empty and deleted slots.
   */
  uint32_t Capacity() const
  {
    return mCapacity;
  }

  /**
   * @brief Exchange tables without visiting keys.
   * @param[in,out] other Set to exchange with.
   */
  void Swap(OpenHashSet& other)
  {
    mSlots.swap(other.mSlots);
    std::swap(mSize, other.mSize);
    std::swap(mOccupied, other.mOccupied);
    std::swap(mCapacity, other.mCapacity);
  }

  /** @brief Free an empty table or shrink below 25% live occupancy. */
  void ShrinkToFitIfNeeded()
  {
    if(mSize == 0u)
    {
      OpenHashSet empty;
      Swap(empty);
    }
    else if(mSize < mCapacity / 4u && mCapacity > INITIAL_CAPACITY)
    {
      uint32_t capacity = INITIAL_CAPACITY;
      while(mSize >= capacity - capacity / 4u)
      {
        capacity *= 2u;
      }
      Rebuild(capacity);
    }
  }

private:
  /**
   * @brief Mix high and low bits before masking, as in OpenHashMap.
   * @param[in] value Encoded key.
   * @return Initial probe slot.
   */
  uint32_t HashIndex(Storage value) const
  {
    uint64_t hash = value;
    hash ^= hash >> 33;
    hash *= 0xff51afd7ed558ccdULL;
    hash ^= hash >> 33;
    return static_cast<uint32_t>(hash) & (mCapacity - 1u);
  }

  /**
   * @brief Probe through tombstones until a match or an empty slot.
   * @param[in] value Encoded key.
   * @return Matching slot or mCapacity if absent.
   */
  uint32_t Locate(Storage value) const
  {
    if(mSize && value > TOMBSTONE)
    {
      uint32_t index = HashIndex(value);
      while(mSlots[index] != EMPTY)
      {
        if(mSlots[index] == value)
        {
          return index;
        }
        index = (index + 1u) & (mCapacity - 1u);
      }
    }
    return mCapacity;
  }

  /**
   * @brief Reinsert only live slots into a zero-initialized table.
   * @param[in] capacity New power-of-two capacity.
   */
  void Rebuild(uint32_t capacity)
  {
    auto           slots    = std::make_unique<Storage[]>(capacity);
    const uint32_t previous = mCapacity;
    mCapacity               = capacity;
    for(uint32_t i = 0u; i < previous; ++i)
    {
      const Storage value = mSlots[i];
      if(value > TOMBSTONE)
      {
        uint32_t index = HashIndex(value);
        while(slots[index] != EMPTY)
        {
          index = (index + 1u) & (mCapacity - 1u);
        }
        slots[index] = value;
      }
    }
    mSlots.swap(slots);
    mOccupied = mSize;
  }

private:
  std::unique_ptr<Storage[]> mSlots;
  uint32_t                   mCapacity{0u};
  uint32_t                   mOccupied{0u};
  uint32_t                   mSize{0u};
};
} // namespace DALI_NAMESPACE::Integration

#endif // DALI_INTEGRATION_API_OPEN_HASH_SET_H

#ifndef DALI_INTERNAL_OWNER_UNORDERED_SET_H
#define DALI_INTERNAL_OWNER_UNORDERED_SET_H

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
 *
 */

// EXTERNAL INCLUDES
#include <memory>

// INTERNAL INCLUDES
#include <dali/integration-api/open-hash-set.h>

namespace DALI_NAMESPACE::Internal
{
namespace Detail
{
/**
 * @brief Owns objects by unique key with unspecified iteration order.
 * @tparam Key Pointer or pool key identifying an object.
 * @tparam Traits Encoding for the stored key.
 * @tparam Deleter Deletes the object identified by a key.
 */
template<typename Key, typename Traits, typename Deleter>
class OwnerUnorderedSetBase
{
  using Container = Integration::OpenHashSet<Key, Traits>;

public:
  using KeyType = Key;

  /** @brief Creates an empty set. */
  OwnerUnorderedSetBase()                                        = default;
  OwnerUnorderedSetBase(const OwnerUnorderedSetBase&)            = delete;
  OwnerUnorderedSetBase& operator=(const OwnerUnorderedSetBase&) = delete;

  /** @brief Deletes all remaining objects. */
  ~OwnerUnorderedSetBase()
  {
    Clear();
  }

  /**
   * @brief Checks whether the set is empty.
   * @return True if empty, false otherwise.
   */
  bool Empty() const
  {
    return mItems.Count() == 0u;
  }

  /**
   * @brief Counts owned objects.
   * @return The number of objects.
   */
  std::size_t Count() const
  {
    return mItems.Count();
  }

  /**
   * @brief Starts iteration over the keys.
   * @return The first iterator, or end() if empty.
   */
  auto begin() const
  {
    return mItems.begin();
  }

  /**
   * @brief Marks the end of iteration.
   * @return The past-the-end iterator.
   */
  auto end() const
  {
    return mItems.end();
  }

  /**
   * @brief Looks up a key.
   * @param[in] key The key to find.
   * @return An iterator to the key or end() if absent.
   */
  auto Find(Key key) const
  {
    return mItems.Find(key);
  }

  /**
   * @brief Takes ownership, ignoring invalid and duplicate keys.
   * @param[in] key The key of the object to own.
   */
  void Insert(Key key)
  {
    if(key)
    {
      mItems.Insert(key);
    }
  }

  /**
   * @brief Transfers ownership to the caller.
   * @param[in] key The key to remove.
   * @return The released key or an invalid key if absent.
   */
  Key Release(Key key)
  {
    return mItems.Erase(key) ? key : Key{};
  }

  /**
   * @brief Deletes the object if owned by this set.
   * @param[in] key The key to remove.
   */
  void Erase(Key key)
  {
    if(Release(key))
    {
      Deleter{}(key);
    }
  }

  /** @brief Deletes owned objects and frees bucket storage. */
  void Clear()
  {
    Container items;
    mItems.Swap(items);
    for(auto key : items)
    {
      Deleter{}(key);
    }
  }

  /** @brief Reclaims excess buckets after substantial removals. */
  void ShrinkToFitIfNeeded()
  {
    mItems.ShrinkToFitIfNeeded();
  }

private:
  Container mItems;
};
} // namespace Detail

/**
 * @brief Owns objects by pointer with average constant-time insertion and removal.
 * @tparam ObjectType Type of the owned objects.
 */
template<typename ObjectType>
using OwnerUnorderedSet = Detail::OwnerUnorderedSetBase<ObjectType*, Integration::OpenHashSetTraits<ObjectType*>, std::default_delete<ObjectType>>;
} // namespace DALI_NAMESPACE::Internal

#endif // DALI_INTERNAL_OWNER_UNORDERED_SET_H

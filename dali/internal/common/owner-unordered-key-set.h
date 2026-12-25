#ifndef DALI_INTERNAL_OWNER_UNORDERED_KEY_SET_H
#define DALI_INTERNAL_OWNER_UNORDERED_KEY_SET_H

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

// INTERNAL INCLUDES
#include <dali/internal/common/memory-pool-key.h>
#include <dali/internal/common/owner-unordered-set.h>

namespace DALI_NAMESPACE::Internal
{
namespace Detail
{
struct PoolKeyHash
{
  /**
   * @brief Hashes a pool key without looking up the object.
   * @tparam T Pool object type.
   * @param[in] key The key to hash.
   * @return The integer representation of the key.
   */
  template<typename T>
  std::size_t operator()(const MemoryPoolKey<T>& key) const noexcept
  {
    return key.Value();
  }
};

struct PoolKeyDeleter
{
  /**
   * @brief Deletes a pool object.
   * @tparam T Pool object type.
   * @param[in] key The key of the owned object.
   */
  template<typename T>
  void operator()(const MemoryPoolKey<T>& key) const
  {
    delete key.Get();
  }
};
} // namespace Detail

/**
 * @brief Owns pool objects by key with average constant-time insertion and removal.
 * @tparam ObjectType Type of the owned objects.
 */
template<typename ObjectType>
using OwnerUnorderedKeySet = Detail::OwnerUnorderedSetBase<MemoryPoolKey<ObjectType>, Detail::PoolKeyHash, Detail::PoolKeyDeleter>;
} // namespace DALI_NAMESPACE::Internal

#endif // DALI_INTERNAL_OWNER_UNORDERED_KEY_SET_H

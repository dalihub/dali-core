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

// EXTERNAL INCLUDES
#include <cstdint>

// INTERNAL INCLUDES
#include <dali/internal/common/memory-pool-key.h>
#include <dali/internal/common/owner-unordered-set.h>

namespace DALI_NAMESPACE::Internal
{
namespace Detail
{
/**
 * @brief Preserve the four-byte pool key on both pointer widths.
 * @tparam T Type of the pool object.
 */
template<typename T>
struct PoolKeyTraits
{
#if defined(__LP64__) || defined(_WIN64)
  using Storage = uint32_t;
#else
  using Storage = std::uintptr_t;
#endif

  /**
   * @brief Encode a pool key without resolving the object.
   *
   * On 64-bit builds the first two keys are 0 and 1. Inversion maps INVALID
   * to the empty slot and reserves 0xfffffffe for the tombstone. The latter
   * lies outside the block IDs issued by MemoryPoolObjectAllocator.
   * On 32-bit builds the pool returns aligned pointers directly.
   * @param[in] key Pool key to store.
   * @return Encoded slot value.
   */
  static Storage Encode(const MemoryPoolKey<T>& key)
  {
#if defined(__LP64__) || defined(_WIN64)
    return ~static_cast<Storage>(key.Value());
#else
    return key.Value();
#endif
  }

  /**
   * @brief Recover a live pool key during iteration.
   * @param[in] value Encoded slot value.
   * @return Original pool key.
   */
  static MemoryPoolKey<T> Decode(Storage value)
  {
#if defined(__LP64__) || defined(_WIN64)
    return MemoryPoolKey<T>(~value);
#else
    return MemoryPoolKey<T>(reinterpret_cast<void*>(value));
#endif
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
using OwnerUnorderedKeySet = Detail::OwnerUnorderedSetBase<MemoryPoolKey<ObjectType>, Detail::PoolKeyTraits<ObjectType>, Detail::PoolKeyDeleter>;
} // namespace DALI_NAMESPACE::Internal

#endif // DALI_INTERNAL_OWNER_UNORDERED_KEY_SET_H

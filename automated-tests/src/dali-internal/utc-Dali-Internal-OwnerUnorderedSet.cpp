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
#include <array>
#include <cstdint>

// INTERNAL INCLUDES
#include <dali-test-suite-utils.h>
#include <dali/internal/common/owner-unordered-key-set.h>
#include <dali/internal/common/owner-unordered-set.h>

using namespace Dali;

/** @brief Initializes the test result. */
void utc_dali_internal_owner_unordered_set_startup(void)
{
  test_return_value = TET_UNDEF;
}

/** @brief Completes the test case. */
void utc_dali_internal_owner_unordered_set_cleanup(void)
{
  test_return_value = TET_PASS;
}

namespace
{
struct TestObject
{
  /** @brief Tracks object deletion independently of key removal. */
  ~TestObject()
  {
    ++mDeleted;
  }

  /**
   * @brief Resolves an integer pool key on 64-bit builds.
   * @param[in] index The pool slot.
   * @return The object in that slot.
   */
  static TestObject* Get(uint32_t index)
  {
    return objects[index];
  }

  inline static std::array<TestObject*, 128u> objects{};
  uint32_t&                                   mDeleted;
};

using KeySet = Internal::OwnerUnorderedKeySet<TestObject>;
using Key    = KeySet::KeyType;

/**
 * @brief Allocates an object using the native memory pool key representation.
 * @param[in] index The pool slot.
 * @param[in,out] deleted Counter incremented when the object is destroyed.
 * @return The key of the new object.
 */
Key NewKey([[maybe_unused]] uint32_t index, uint32_t& deleted)
{
  auto* object = new TestObject{deleted};
#if defined(__LP64__) || defined(_WIN64)
  TestObject::objects[index] = object;
  return Key(index);
#else
  return Key(object);
#endif
}
} // unnamed namespace

int UtcDaliOwnerUnorderedKeySetOwnership(void)
{
  uint32_t deleted = 0u;
  {
    KeySet keys;
    DALI_TEST_CHECK(keys.Empty());
    keys.Insert(Key{});
    DALI_TEST_CHECK(keys.Empty());

    auto first  = NewKey(0u, deleted);
    auto second = NewKey(1u, deleted);
    keys.Insert(first);
    keys.Insert(second);
    keys.Insert(first);
    DALI_TEST_EQUALS(keys.Count(), 2u, TEST_LOCATION);
    DALI_TEST_CHECK(keys.Find(first) != keys.end());

    auto released = keys.Release(first);
    DALI_TEST_CHECK(released == first);
    DALI_TEST_CHECK(keys.Find(first) == keys.end());
    DALI_TEST_CHECK(!keys.Release(first));
    keys.Erase(first);
    DALI_TEST_EQUALS(deleted, 0u, TEST_LOCATION);
    keys.Insert(released);
    DALI_TEST_CHECK(keys.Find(second) != keys.end());
    keys.Erase(second);
    DALI_TEST_EQUALS(deleted, 1u, TEST_LOCATION);
    keys.Clear();
    DALI_TEST_EQUALS(deleted, 2u, TEST_LOCATION);
    DALI_TEST_CHECK(keys.Empty());
    keys.Insert(NewKey(0u, deleted));
  }
  DALI_TEST_EQUALS(deleted, 3u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliOwnerUnorderedKeySetRehash(void)
{
  uint32_t              deleted = 0u;
  KeySet                keys;
  std::array<Key, 128u> original{};
  for(uint32_t i = 0u; i < original.size(); ++i)
  {
    original[i] = NewKey(i, deleted);
    keys.Insert(original[i]);
  }

  uint32_t position = 0u;
  for(auto iter = keys.begin(); iter != keys.end(); ++iter, ++position)
  {
    DALI_TEST_CHECK(keys.Find(original[position]) != keys.end());
    DALI_TEST_CHECK(keys.Find(*iter) == iter);
  }
  DALI_TEST_EQUALS(position, 128u, TEST_LOCATION);

  for(uint32_t i = 1u; i < original.size() - 1u; ++i)
  {
    keys.Erase(original[i]);
  }
  keys.ShrinkToFitIfNeeded();
  DALI_TEST_EQUALS(deleted, 126u, TEST_LOCATION);
  DALI_TEST_CHECK(keys.Find(original.front()) != keys.end());
  DALI_TEST_CHECK(keys.Release(original.front()) == original.front());
  delete original.front().Get();
  keys.Clear();
  DALI_TEST_EQUALS(deleted, 128u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliOwnerUnorderedSetOwnership(void)
{
  uint32_t deleted = 0u;
  {
    Internal::OwnerUnorderedSet<TestObject> objects;
    objects.Insert(nullptr);
    DALI_TEST_CHECK(objects.Empty());
    auto* first  = new TestObject{deleted};
    auto* second = new TestObject{deleted};
    objects.Insert(first);
    objects.Insert(first);
    objects.Insert(second);
    DALI_TEST_EQUALS(objects.Count(), 2u, TEST_LOCATION);
    DALI_TEST_CHECK(objects.Release(first) == first);
    DALI_TEST_CHECK(objects.Release(first) == nullptr);
    objects.Erase(first);
    DALI_TEST_EQUALS(deleted, 0u, TEST_LOCATION);
    DALI_TEST_CHECK(objects.Find(first) == objects.end());
    DALI_TEST_CHECK(*objects.begin() == second);
    objects.Erase(second);
    DALI_TEST_EQUALS(deleted, 1u, TEST_LOCATION);
    objects.ShrinkToFitIfNeeded();
    objects.Insert(first);
    objects.Clear();
    DALI_TEST_EQUALS(deleted, 2u, TEST_LOCATION);
    objects.Insert(new TestObject{deleted});
  }
  DALI_TEST_EQUALS(deleted, 3u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliOwnerUnorderedKeySetSlotEncoding(void)
{
  using Traits = Internal::Detail::PoolKeyTraits<TestObject>;
  static_assert(sizeof(Traits::Storage) == sizeof(uint32_t));
#if defined(__LP64__) || defined(_WIN64)
  DALI_TEST_EQUALS(Traits::Encode(Key{}), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(Traits::Encode(Key(0u)), 0xffffffffu, TEST_LOCATION);
  DALI_TEST_EQUALS(Traits::Encode(Key(1u)), 0xfffffffeu, TEST_LOCATION);
  const Key blockKey(0x08000001u);
  DALI_TEST_CHECK(Traits::Decode(Traits::Encode(blockKey)) == blockKey);
#else
  uint32_t   deleted = 0u;
  TestObject object{deleted};
  const Key  key(&object);
  DALI_TEST_EQUALS(Traits::Encode(key), reinterpret_cast<std::uintptr_t>(&object), TEST_LOCATION);
  DALI_TEST_CHECK(Traits::Decode(Traits::Encode(key)) == key);
#endif
  END_TEST;
}

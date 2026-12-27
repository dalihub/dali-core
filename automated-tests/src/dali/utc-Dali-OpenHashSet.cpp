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
#include <dali-test-suite-utils.h>
#include <dali/integration-api/open-hash-set.h>

using Dali::Integration::OpenHashSet;

/** @brief Initialize the test result. */
void utc_dali_open_hash_set_startup(void)
{
  test_return_value = TET_UNDEF;
}

/** @brief Finish the test case. */
void utc_dali_open_hash_set_cleanup(void)
{
  test_return_value = TET_PASS;
}

int UtcDaliOpenHashSetCollisions(void)
{
  OpenHashSet<uint32_t> keys;
  DALI_TEST_EQUALS(keys.Capacity(), 0u, TEST_LOCATION);
  DALI_TEST_CHECK(keys.begin() == keys.end());
  DALI_TEST_CHECK(!keys.Erase(8u));

  // These keys start at slot seven in the initial table and wrap around.
  DALI_TEST_CHECK(keys.Insert(8u));
  DALI_TEST_CHECK(keys.Insert(16u));
  DALI_TEST_CHECK(keys.Insert(24u));
  const auto survivor = keys.Find(24u);
  DALI_TEST_CHECK(survivor != keys.end());
  DALI_TEST_CHECK(keys.Erase(8u));
  DALI_TEST_CHECK(!keys.Erase(8u));
  DALI_TEST_CHECK(keys.Find(1u) == keys.end());
  DALI_TEST_CHECK(keys.Find(24u) == survivor);
  DALI_TEST_EQUALS(*survivor, 24u, TEST_LOCATION);
  DALI_TEST_CHECK(!keys.Insert(24u));
  DALI_TEST_CHECK(keys.Insert(33u));
  DALI_TEST_EQUALS(keys.Count(), 3u, TEST_LOCATION);
  DALI_TEST_CHECK(keys.Erase(16u));
  uint32_t sum = 0u;
  for(auto key : keys)
  {
    sum += key;
  }
  DALI_TEST_EQUALS(sum, 57u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliOpenHashSetCompaction(void)
{
  OpenHashSet<uint32_t> keys;
  for(uint32_t key = 2u; key < 8u; ++key)
  {
    keys.Insert(key);
  }
  const auto capacity = keys.Capacity();
  keys.Erase(2u);
  keys.Erase(3u);
  DALI_TEST_CHECK(keys.Insert(8u));
  DALI_TEST_EQUALS(keys.Capacity(), capacity, TEST_LOCATION);
  for(uint32_t key = 4u; key <= 8u; ++key)
  {
    DALI_TEST_CHECK(keys.Find(key) != keys.end());
  }
  for(uint32_t key = 9u; key < 2000u; ++key)
  {
    DALI_TEST_CHECK(keys.Erase(key - 5u));
    DALI_TEST_CHECK(keys.Insert(key));
  }
  DALI_TEST_EQUALS(keys.Count(), 5u, TEST_LOCATION);
  DALI_TEST_EQUALS(keys.Capacity(), capacity, TEST_LOCATION);
  END_TEST;
}

int UtcDaliOpenHashSetGrowthAndShrink(void)
{
  OpenHashSet<uint32_t> keys;
  for(uint32_t key = 2u; key < 258u; ++key)
  {
    keys.Insert(key);
  }
  const auto capacity = keys.Capacity();
  keys.ShrinkToFitIfNeeded();
  DALI_TEST_EQUALS(keys.Capacity(), capacity, TEST_LOCATION);
  for(uint32_t key = 2u; key < 242u; ++key)
  {
    DALI_TEST_CHECK(keys.Erase(key));
  }
  DALI_TEST_EQUALS(keys.Capacity(), capacity, TEST_LOCATION);
  keys.ShrinkToFitIfNeeded();
  DALI_TEST_CHECK(keys.Capacity() < capacity);
  DALI_TEST_EQUALS(keys.Count(), 16u, TEST_LOCATION);
  for(uint32_t key = 242u; key < 258u; ++key)
  {
    DALI_TEST_CHECK(keys.Erase(key));
  }
  DALI_TEST_CHECK(keys.begin() == keys.end());
  keys.ShrinkToFitIfNeeded();
  DALI_TEST_EQUALS(keys.Capacity(), 0u, TEST_LOCATION);
  END_TEST;
}

int UtcDaliOpenHashSetPointers(void)
{
  int               first  = 0;
  int               second = 1;
  OpenHashSet<int*> a;
  OpenHashSet<int*> b;
  a.Insert(&first);
  b.Insert(&second);
  a.Swap(b);
  DALI_TEST_CHECK(*a.begin() == &second);
  DALI_TEST_CHECK(*b.begin() == &first);
  DALI_TEST_CHECK(!a.Erase(nullptr));
  DALI_TEST_CHECK(a.Erase(&second));
  DALI_TEST_CHECK(a.begin() == a.end());
  END_TEST;
}

int UtcDaliOpenHashSetReservedSlots(void)
{
  OpenHashSet<uint32_t> keys;
  for(uint32_t key = 0u; key < 2u; ++key)
  {
    bool rejected = false;
    try
    {
      keys.Insert(key);
    }
    catch(const Dali::DaliException&)
    {
      rejected = true;
    }
    DALI_TEST_CHECK(rejected);
  }
  DALI_TEST_EQUALS(keys.Count(), 0u, TEST_LOCATION);
  DALI_TEST_CHECK(keys.Insert(2u));
  END_TEST;
}

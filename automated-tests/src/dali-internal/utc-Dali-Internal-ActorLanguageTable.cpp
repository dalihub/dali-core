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

#include <dali-test-suite-utils.h>
#include <dali/devel-api/actors/actor-devel.h>
#include <dali/integration-api/core.h>
#include <dali/public-api/dali-core.h>

// Internal headers are allowed here
#include <dali/internal/event/actors/actor-impl.h>
#include <dali/internal/event/actors/actor-language-table.h>

using namespace Dali;

void utc_dali_internal_actor_language_table_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_internal_actor_language_table_cleanup(void)
{
  test_return_value = TET_PASS;
}

int UtcDaliInternalActorLanguageTableExplicitCountP(void)
{
  TestApplication application;
  tet_infoline("Testing the explicit language count of the actor language table");

  Internal::ActorLanguageTable* table = Internal::ActorLanguageTable::Get();
  DALI_TEST_CHECK(table != nullptr);
  DALI_TEST_EQUALS(table->GetExplicitLanguageCount(), 0u, TEST_LOCATION);

  Dali::Actor first  = Dali::Actor::New();
  Dali::Actor second = Dali::Actor::New();

  DevelActor::SetLanguage(first, "ar_EG");
  DALI_TEST_EQUALS(table->GetExplicitLanguageCount(), 1u, TEST_LOCATION);
  DALI_TEST_CHECK(GetImplementation(first).HasExplicitLanguage());
  DALI_TEST_CHECK(!GetImplementation(second).HasExplicitLanguage());

  DevelActor::SetLanguage(second, "ja_JP");
  DALI_TEST_EQUALS(table->GetExplicitLanguageCount(), 2u, TEST_LOCATION);
  DALI_TEST_CHECK(GetImplementation(second).HasExplicitLanguage());

  // Setting another language keeps the entry
  DevelActor::SetLanguage(first, "ko_KR");
  DALI_TEST_EQUALS(table->GetExplicitLanguageCount(), 2u, TEST_LOCATION);
  DALI_TEST_CHECK(GetImplementation(first).HasExplicitLanguage());

  DevelActor::SetLanguage(first, Dali::DevelActor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(table->GetExplicitLanguageCount(), 1u, TEST_LOCATION);
  DALI_TEST_CHECK(!GetImplementation(first).HasExplicitLanguage());

  // Destruction removes the entry
  second.Reset();
  DALI_TEST_EQUALS(table->GetExplicitLanguageCount(), 0u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliInternalActorLanguageTableSignalCountP(void)
{
  TestApplication application;
  tet_infoline("Testing the signal count and the count of values last notified that differ from the default language");

  application.GetCore().SetDefaultLanguage("ko_KR");

  Internal::ActorLanguageTable* table = Internal::ActorLanguageTable::Get();
  DALI_TEST_CHECK(table != nullptr);

  Dali::Actor parent = Dali::Actor::New();
  Dali::Actor child  = Dali::Actor::New();
  parent.Add(child);
  DevelActor::SetLanguage(parent, "ar_EG");

  DALI_TEST_CHECK(!GetImplementation(child).HasLanguageSignal());
  DevelActor::LanguageChangedSignal(child);
  DALI_TEST_CHECK(GetImplementation(child).HasLanguageSignal());
  DALI_TEST_EQUALS(table->GetLanguageSignalCount(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 1u, TEST_LOCATION);

  // The emission of the default language makes the value last notified equal to it
  DevelActor::SetLanguage(parent, Dali::DevelActor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(table->GetLanguageSignalCount(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 0u, TEST_LOCATION);

  // Destroying an entry that differs from the default language decrements the count
  Dali::Actor other = Dali::Actor::New();
  DevelActor::SetLanguage(other, "ja_JP");
  DevelActor::LanguageChangedSignal(other);
  DALI_TEST_EQUALS(table->GetLanguageSignalCount(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 1u, TEST_LOCATION);

  other.Reset();
  DALI_TEST_EQUALS(table->GetLanguageSignalCount(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 0u, TEST_LOCATION);

  parent.Reset();
  child.Reset();
  DALI_TEST_EQUALS(table->GetLanguageSignalCount(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 0u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliInternalActorLanguageTableTraversalRequiredP(void)
{
  TestApplication application;
  tet_infoline("Testing when a traversal is required");

  application.GetCore().SetDefaultLanguage("ko_KR");

  Internal::ActorLanguageTable* table = Internal::ActorLanguageTable::Get();
  DALI_TEST_CHECK(table != nullptr);

  // An explicit language without any signal
  Dali::Actor explicitActor = Dali::Actor::New();
  DevelActor::SetLanguage(explicitActor, "ar_EG");
  DALI_TEST_CHECK(!table->IsTraversalRequired());

  // A signal without any explicit language, and every value last notified equals the default language
  DevelActor::SetLanguage(explicitActor, Dali::DevelActor::INHERIT_LANGUAGE);
  Dali::Actor signalActor = Dali::Actor::New();
  DevelActor::LanguageChangedSignal(signalActor);
  DALI_TEST_CHECK(!table->IsTraversalRequired());

  // A signal and an explicit language
  Dali::Actor parent = Dali::Actor::New();
  DevelActor::SetLanguage(parent, "ar_EG");
  DALI_TEST_CHECK(table->IsTraversalRequired());

  // No explicit language is left, but a value last notified differs from the default language
  Dali::Actor child = Dali::Actor::New();
  parent.Add(child);
  DevelActor::LanguageChangedSignal(child);
  parent.Reset();
  DALI_TEST_EQUALS(table->GetExplicitLanguageCount(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 1u, TEST_LOCATION);
  DALI_TEST_CHECK(table->IsTraversalRequired());

  END_TEST;
}

int UtcDaliInternalActorLanguageTableRecountP(void)
{
  tet_infoline("Testing that the default language change counts the values last notified again");

  // A later default language
  {
    TestApplication application;
    application.GetCore().SetDefaultLanguage("ko_KR");

    Internal::ActorLanguageTable* table = Internal::ActorLanguageTable::Get();
    DALI_TEST_CHECK(table != nullptr);

    Dali::Actor explicitParent = Dali::Actor::New();
    Dali::Actor child          = Dali::Actor::New();
    DevelActor::SetLanguage(explicitParent, "ar_EG");
    explicitParent.Add(child);
    DevelActor::LanguageChangedSignal(child);

    Dali::Actor onScene = Dali::Actor::New();
    application.GetScene().Add(onScene);
    DevelActor::LanguageChangedSignal(onScene);
    DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 1u, TEST_LOCATION);

    application.GetCore().SetDefaultLanguage("fr_FR");
    DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 1u, TEST_LOCATION);

    explicitParent.Reset();
    DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 1u, TEST_LOCATION);
    DALI_TEST_CHECK(table->IsTraversalRequired());
  }

  // The first default language
  {
    TestApplication application;

    Internal::ActorLanguageTable* table = Internal::ActorLanguageTable::Get();
    DALI_TEST_CHECK(table != nullptr);

    Dali::Actor follower = Dali::Actor::New();
    DevelActor::LanguageChangedSignal(follower);

    Dali::Actor explicitParent = Dali::Actor::New();
    Dali::Actor child          = Dali::Actor::New();
    DevelActor::SetLanguage(explicitParent, "ar_EG");
    explicitParent.Add(child);
    DevelActor::LanguageChangedSignal(child);
    DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 1u, TEST_LOCATION);

    // Last notified "ko_KR": it differs from the empty default language, but not from the first one below
    Dali::Actor sameParent = Dali::Actor::New();
    Dali::Actor sameChild  = Dali::Actor::New();
    DevelActor::SetLanguage(sameParent, "ko_KR");
    sameParent.Add(sameChild);
    DevelActor::LanguageChangedSignal(sameChild);
    DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 2u, TEST_LOCATION);

    // sameChild no longer differs; without counting again on the first default language, the count would stay 2
    application.GetCore().SetDefaultLanguage("ko_KR");
    DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 1u, TEST_LOCATION);
    DALI_TEST_CHECK(table->GetDefaultLanguage() == "ko_KR");

    // No explicit language is left, but the child was last notified "ar_EG"
    sameParent.Reset();
    explicitParent.Reset();
    DALI_TEST_EQUALS(table->GetExplicitLanguageCount(), 0u, TEST_LOCATION);
    DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 1u, TEST_LOCATION);
    DALI_TEST_CHECK(table->IsTraversalRequired());
  }

  END_TEST;
}

int UtcDaliInternalActorLanguageTableGetN(void)
{
  tet_infoline("Testing that the actor language table is reachable only while Core runs");

  {
    TestApplication application;
    DALI_TEST_CHECK(Internal::ActorLanguageTable::Get() != nullptr);
  }
  DALI_TEST_CHECK(Internal::ActorLanguageTable::Get() == nullptr);

  END_TEST;
}

int UtcDaliInternalActorLanguageTableInheritedQueryP(void)
{
  TestApplication application;
  tet_infoline("Testing that inherited language queries do not create table entries or signals");

  Internal::ActorLanguageTable* table  = Internal::ActorLanguageTable::Get();
  Dali::Actor                   parent = Dali::Actor::New();
  Dali::Actor                   child  = Dali::Actor::New();
  parent.Add(child);
  for(unsigned int i = 0; i < 3u; ++i)
  {
    DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  }
  DALI_TEST_EQUALS(table->GetExplicitLanguageCount(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(table->GetLanguageSignalCount(), 0u, TEST_LOCATION);

  DevelActor::SetLanguage(parent, "ko_KR");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  DALI_TEST_EQUALS(table->GetExplicitLanguageCount(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(table->GetLanguageSignalCount(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(table->GetDifferentLastNotifiedCount(), 0u, TEST_LOCATION);
  DALI_TEST_CHECK(!GetImplementation(child).HasExplicitLanguage());
  DALI_TEST_CHECK(!GetImplementation(child).HasLanguageSignal());

  END_TEST;
}

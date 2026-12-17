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
#include <dali/integration-api/scene.h>
#include <dali/integration-api/string-utils.h>
#include <dali/public-api/dali-core.h>

#include <string>
#include <vector>

// Internal headers are allowed here
#include "test-render-surface.h"

//& set: DaliActorLanguage

using namespace Dali;

void utc_dali_actor_language_startup(void)
{
  test_return_value = TET_UNDEF;
}

void utc_dali_actor_language_cleanup(void)
{
  test_return_value = TET_PASS;
}

namespace
{
struct LanguageRecord
{
  Actor       actor;    ///< The actor whose LanguageChangedSignal was emitted
  std::string language; ///< The language passed to the callback
};

/**
 * Functor that records the emissions of LanguageChangedSignal.
 */
struct LanguageRecorder
{
  explicit LanguageRecorder(std::vector<LanguageRecord>& records)
  : mRecords(records)
  {
  }

  void operator()(Actor changedActor, StringView changedLanguage)
  {
    mRecords.push_back({changedActor, Dali::Integration::ToStdString(changedLanguage)});
  }

  std::vector<LanguageRecord>& mRecords;
};

/**
 * Connection tracker that records the emissions of LanguageChangedSignal with a member function.
 */
struct LanguageReceiver : public ConnectionTracker
{
  explicit LanguageReceiver(std::vector<LanguageRecord>& records)
  : mRecords(records)
  {
  }

  void OnLanguageChanged(Actor changedActor, StringView changedLanguage)
  {
    mRecords.push_back({changedActor, Dali::Integration::ToStdString(changedLanguage)});
  }

  std::vector<LanguageRecord>& mRecords;
};

/**
 * Functor for a connection by name, which calls a void() functor without the signal arguments.
 */
struct LanguageChangedVoidFunctor
{
  explicit LanguageChangedVoidFunctor(bool& signalCalled)
  : mSignalCalled(signalCalled)
  {
  }

  void operator()()
  {
    mSignalCalled = true;
  }

  bool& mSignalCalled;
};

/**
 * Gets the languages recorded for an actor, in emission order.
 */
std::vector<std::string> GetRecordedLanguages(const std::vector<LanguageRecord>& records, const Actor& recordedActor)
{
  std::vector<std::string> languages;
  for(const auto& record : records)
  {
    if(record.actor == recordedActor)
    {
      languages.push_back(record.language);
    }
  }
  return languages;
}

} // namespace

int UtcDaliActorInheritLanguageConstantP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::INHERIT_LANGUAGE");

  DALI_TEST_CHECK(std::string(DevelActor::INHERIT_LANGUAGE).empty());

  Actor actor = Actor::New();
  DALI_TEST_CHECK(DevelActor::GetLanguage(actor) == DevelActor::INHERIT_LANGUAGE);

  DevelActor::SetLanguage(actor, "ar_EG");
  DALI_TEST_EQUALS(DevelActor::GetLanguage(actor), "ar_EG", TEST_LOCATION);

  DevelActor::SetLanguage(actor, DevelActor::INHERIT_LANGUAGE);
  DALI_TEST_CHECK(DevelActor::GetLanguage(actor) == DevelActor::INHERIT_LANGUAGE);

  END_TEST;
}

int UtcDaliActorGetEffectiveLanguageWithoutDefaultLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing that the effective language is empty before the default language is set");

  Actor detached = Actor::New();
  Actor onScene  = Actor::New();
  application.GetScene().Add(onScene);

  DALI_TEST_CHECK(DevelActor::GetEffectiveLanguage(detached).Empty());
  DALI_TEST_CHECK(DevelActor::GetEffectiveLanguage(onScene).Empty());
  DALI_TEST_CHECK(DevelActor::GetEffectiveLanguage(application.GetScene().GetRootLayer()).Empty());

  END_TEST;
}

int UtcDaliActorGetEffectiveLanguageDefaultLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing that actors without an explicit language use the default language");

  application.GetCore().SetDefaultLanguage("ko_KR");

  Actor detached = Actor::New();
  Actor onScene  = Actor::New();
  Layer layer    = Layer::New();
  application.GetScene().Add(onScene);
  application.GetScene().Add(layer);

  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(detached), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(onScene), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(application.GetScene().GetRootLayer()), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(layer), "ko_KR", TEST_LOCATION);
  DALI_TEST_CHECK(DevelActor::GetLanguage(onScene).Empty());

  END_TEST;
}

int UtcDaliActorSetLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::SetLanguage, GetLanguage and GetEffectiveLanguage");

  application.GetCore().SetDefaultLanguage("ko_KR");

  Actor parent        = Actor::New();
  Actor child         = Actor::New();
  Actor grandChild    = Actor::New();
  Actor explicitChild = Actor::New();
  parent.Add(child);
  child.Add(grandChild);
  child.Add(explicitChild);
  DevelActor::SetLanguage(explicitChild, "ja_JP");

  DevelActor::SetLanguage(parent, "ar_EG");
  DALI_TEST_EQUALS(DevelActor::GetLanguage(parent), "ar_EG", TEST_LOCATION);
  DALI_TEST_CHECK(DevelActor::GetLanguage(child).Empty());
  DALI_TEST_CHECK(DevelActor::GetLanguage(grandChild).Empty());
  DALI_TEST_EQUALS(DevelActor::GetLanguage(explicitChild), "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(parent), "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(grandChild), "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(explicitChild), "ja_JP", TEST_LOCATION);

  // Follow the parent again
  DevelActor::SetLanguage(parent, DevelActor::INHERIT_LANGUAGE);
  DALI_TEST_CHECK(DevelActor::GetLanguage(parent).Empty());
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(parent), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(grandChild), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(explicitChild), "ja_JP", TEST_LOCATION);

  // Change the explicit language, then clear it with an empty string
  DevelActor::SetLanguage(parent, "ar_EG");
  DevelActor::SetLanguage(parent, "fr_FR");
  DALI_TEST_EQUALS(DevelActor::GetLanguage(parent), "fr_FR", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(grandChild), "fr_FR", TEST_LOCATION);

  DevelActor::SetLanguage(parent, "");
  DALI_TEST_CHECK(DevelActor::GetLanguage(parent).Empty());
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(grandChild), "ko_KR", TEST_LOCATION);

  END_TEST;
}

int UtcDaliActorSetLanguageStoredAsGivenP(void)
{
  TestApplication application;
  tet_infoline("Testing that the language is stored as given and compared as a string");

  Actor actor = Actor::New();
  DevelActor::SetLanguage(actor, "ko_KR.UTF-8");
  DALI_TEST_EQUALS(DevelActor::GetLanguage(actor), "ko_KR.UTF-8", TEST_LOCATION);
  DevelActor::SetLanguage(actor, "ar-EG");
  DALI_TEST_EQUALS(DevelActor::GetLanguage(actor), "ar-EG", TEST_LOCATION);
  DevelActor::SetLanguage(actor, "ko");
  DALI_TEST_EQUALS(DevelActor::GetLanguage(actor), "ko", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(actor), "ko", TEST_LOCATION);

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.Add(child);
  DevelActor::SetLanguage(parent, "ko_KR");
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  // The same language with the encoding is a different value
  DevelActor::SetLanguage(parent, "ko_KR.UTF-8");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ko_KR.UTF-8", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR.UTF-8", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorSetLanguageLayerP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::SetLanguage on a root layer and on a layer");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor onScene = Actor::New();
  application.GetScene().Add(onScene);
  DevelActor::LanguageChangedSignal(onScene).Connect(&application, LanguageRecorder(records));

  Layer rootLayer = application.GetScene().GetRootLayer();
  DevelActor::SetLanguage(rootLayer, "ar_EG");
  DALI_TEST_EQUALS(DevelActor::GetLanguage(rootLayer), "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(rootLayer), "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, onScene, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);

  // A layer that is not a root layer
  Layer layer      = Layer::New();
  Actor layerChild = Actor::New();
  layer.Add(layerChild);
  application.GetScene().Add(layer);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(layerChild), "ar_EG", TEST_LOCATION);

  DevelActor::SetLanguage(layer, "ja_JP");
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(layer), "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(layerChild), "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(onScene), "ar_EG", TEST_LOCATION);

  DevelActor::SetLanguage(rootLayer, DevelActor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(onScene), "ko_KR", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorSetLanguageDefaultLanguageValueP(void)
{
  TestApplication application;
  tet_infoline("Testing that setting the default language value makes the language explicit");

  application.GetCore().SetDefaultLanguage("fr_FR");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.Add(child);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  // The effective language does not change
  DevelActor::SetLanguage(parent, "fr_FR");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // The actor no longer follows the default language
  application.GetCore().SetDefaultLanguage("de_DE");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "fr_FR", TEST_LOCATION);

  // Follow the default language again
  DevelActor::SetLanguage(parent, DevelActor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "de_DE", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorSetLanguageKeepsLayoutDirectionP(void)
{
  TestApplication application;
  tet_infoline("Testing that Dali::DevelActor::SetLanguage does not change the layout direction");

  application.GetCore().SetDefaultLanguage("ko_KR");

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.Add(child);
  application.GetScene().Add(parent);

  bool directionChanged  = false;
  auto directionCallback = [&directionChanged](Actor, LayoutDirection::Type)
  { directionChanged = true; };
  parent.LayoutDirectionChangedSignal().Connect(&application, directionCallback);
  child.LayoutDirectionChangedSignal().Connect(&application, directionCallback);

  DevelActor::SetLanguage(parent, "ar_EG");

  DALI_TEST_EQUALS(static_cast<int>(parent.GetLayoutDirection()), static_cast<int>(LayoutDirection::INHERIT), TEST_LOCATION);
  DALI_TEST_EQUALS(static_cast<int>(child.GetLayoutDirection()), static_cast<int>(LayoutDirection::INHERIT), TEST_LOCATION);
  DALI_TEST_EQUALS(static_cast<int>(parent.GetEffectiveLayoutDirection()), static_cast<int>(LayoutDirection::LEFT_TO_RIGHT), TEST_LOCATION);
  DALI_TEST_EQUALS(static_cast<int>(child.GetEffectiveLayoutDirection()), static_cast<int>(LayoutDirection::LEFT_TO_RIGHT), TEST_LOCATION);
  DALI_TEST_CHECK(!directionChanged);

  END_TEST;
}

int UtcDaliActorLanguageChangedSignalSetLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::LanguageChangedSignal emitted by SetLanguage on an ancestor");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent     = Actor::New();
  Actor child      = Actor::New();
  Actor grandChild = Actor::New();
  parent.Add(child);
  child.Add(grandChild);
  application.GetScene().Add(parent);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));
  DevelActor::LanguageChangedSignal(grandChild).Connect(&application, LanguageRecorder(records));

  DevelActor::SetLanguage(parent, "ar_EG");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, grandChild, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "ar_EG", TEST_LOCATION);

  // The same language again
  records.clear();
  DevelActor::SetLanguage(parent, "ar_EG");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  DevelActor::SetLanguage(parent, "ja_JP");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, grandChild, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "ja_JP", TEST_LOCATION);

  // A tree that is not on a scene behaves the same
  records.clear();
  Actor detachedParent     = Actor::New();
  Actor detachedChild      = Actor::New();
  Actor detachedGrandChild = Actor::New();
  detachedParent.Add(detachedChild);
  detachedChild.Add(detachedGrandChild);
  DevelActor::LanguageChangedSignal(detachedChild).Connect(&application, LanguageRecorder(records));
  DevelActor::LanguageChangedSignal(detachedGrandChild).Connect(&application, LanguageRecorder(records));

  DevelActor::SetLanguage(detachedParent, "ar_EG");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, detachedChild, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, detachedGrandChild, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "ar_EG", TEST_LOCATION);

  records.clear();
  DevelActor::SetLanguage(detachedParent, "ar_EG");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  DevelActor::SetLanguage(detachedParent, "ja_JP");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, detachedChild, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, detachedGrandChild, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "ja_JP", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalSelfP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::LanguageChangedSignal emitted by SetLanguage on the actor itself");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor actor = Actor::New();
  DevelActor::LanguageChangedSignal(actor).Connect(&application, LanguageRecorder(records));

  DevelActor::SetLanguage(actor, "ar_EG");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, actor, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);

  DevelActor::SetLanguage(actor, DevelActor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, actor, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "ko_KR", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalExplicitSubtreeSkippedP(void)
{
  TestApplication application;
  tet_infoline("Testing that a descendant with an explicit language and its subtree are not notified");

  application.GetCore().SetDefaultLanguage("en_US");

  std::vector<LanguageRecord> records;

  Actor parent        = Actor::New();
  Actor explicitChild = Actor::New();
  Actor grandChild    = Actor::New();
  Actor sibling       = Actor::New();
  parent.Add(explicitChild);
  parent.Add(sibling);
  explicitChild.Add(grandChild);
  DevelActor::SetLanguage(explicitChild, "ko_KR");
  DevelActor::LanguageChangedSignal(explicitChild).Connect(&application, LanguageRecorder(records));
  DevelActor::LanguageChangedSignal(grandChild).Connect(&application, LanguageRecorder(records));
  DevelActor::LanguageChangedSignal(sibling).Connect(&application, LanguageRecorder(records));

  DevelActor::SetLanguage(parent, "ar_EG");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, sibling, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(explicitChild), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(grandChild), "ko_KR", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalEffectiveUnchangedP(void)
{
  TestApplication application;
  tet_infoline("Testing that SetLanguage that keeps the effective language emits nothing when every actor is up to date");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor grandParent = Actor::New();
  Actor parent      = Actor::New();
  Actor child       = Actor::New();
  DevelActor::SetLanguage(grandParent, "ar_EG");
  grandParent.Add(parent);
  parent.Add(child);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  // The parent already uses "ar_EG" from the grand parent
  DevelActor::SetLanguage(parent, "ar_EG");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DevelActor::SetLanguage(parent, DevelActor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ar_EG", TEST_LOCATION);

  END_TEST;
}

int UtcDaliActorLanguageChangedSignalEffectiveUnchangedAfterRemoveP(void)
{
  TestApplication application;
  tet_infoline("Testing that SetLanguage that keeps the effective language notifies a descendant whose removal was not notified");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor explicitParent = Actor::New();
  Actor removed        = Actor::New();
  Actor middle         = Actor::New();
  Actor leaf           = Actor::New();
  DevelActor::SetLanguage(explicitParent, "ar_EG");
  explicitParent.Add(removed);
  removed.Add(middle);
  middle.Add(leaf);
  DevelActor::LanguageChangedSignal(leaf).Connect(&application, LanguageRecorder(records));

  // Removal is not notified: the leaf uses the default language now, but was last notified "ar_EG"
  explicitParent.Remove(removed);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(leaf), "ko_KR", TEST_LOCATION);

  // The effective language of the middle actor stays "ko_KR", but its subtree is compared
  DevelActor::SetLanguage(middle, "ko_KR");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, leaf, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ko_KR", TEST_LOCATION);

  // Adding the removed actor again does not visit the subtree of the middle actor, which is up to date
  Actor plainParent = Actor::New();
  plainParent.Add(removed);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(leaf), "ko_KR", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalInitialValueP(void)
{
  TestApplication application;
  tet_infoline("Testing that the value last notified starts as the effective language at the first retrieval");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.Add(child);

  // Changes made before the signal is retrieved are not notified
  DevelActor::SetLanguage(parent, "ar_EG");
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // The value last notified is "ar_EG", not the default language or an empty value, so moving to another
  // "ar_EG" parent notifies nothing
  Actor otherParent = Actor::New();
  DevelActor::SetLanguage(otherParent, "ar_EG");
  otherParent.Add(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  DevelActor::SetLanguage(otherParent, "ja_JP");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ja_JP", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalWithoutSlotP(void)
{
  TestApplication application;
  tet_infoline("Testing that a change is recorded as notified when the signal has no slot");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.Add(child);

  // Retrieve the signal without connecting
  DevelActor::LanguageChangedSignal(child);
  DevelActor::SetLanguage(parent, "ar_EG");

  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));
  DevelActor::SetLanguage(parent, "ar_EG");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // The value last notified is already "ar_EG", so moving to another "ar_EG" parent notifies nothing
  Actor otherParent = Actor::New();
  DevelActor::SetLanguage(otherParent, "ar_EG");
  otherParent.Add(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  DevelActor::SetLanguage(otherParent, "ja_JP");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ja_JP", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalAddP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::LanguageChangedSignal emitted when the actor is added to a parent");

  application.GetCore().SetDefaultLanguage("fr_FR");

  std::vector<LanguageRecord> records;

  Actor japaneseParent = Actor::New();
  Actor child          = Actor::New();
  DevelActor::SetLanguage(japaneseParent, "ja_JP");
  japaneseParent.Add(child);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  Actor plainParent = Actor::New();
  plainParent.Add(child);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "fr_FR", TEST_LOCATION);

  // Removal is not notified
  plainParent.Remove(child);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);

  Actor koreanParent = Actor::New();
  DevelActor::SetLanguage(koreanParent, "ko_KR");
  koreanParent.Add(child);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "ko_KR", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalAddSubtreeP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::LanguageChangedSignal emitted for the descendants of an added actor");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor subtreeRoot   = Actor::New();
  Actor inheriting    = Actor::New();
  Actor explicitChild = Actor::New();
  Actor underExplicit = Actor::New();
  subtreeRoot.Add(inheriting);
  subtreeRoot.Add(explicitChild);
  explicitChild.Add(underExplicit);
  DevelActor::SetLanguage(explicitChild, "ja_JP");
  DevelActor::LanguageChangedSignal(inheriting).Connect(&application, LanguageRecorder(records));
  DevelActor::LanguageChangedSignal(underExplicit).Connect(&application, LanguageRecorder(records));

  Actor parent = Actor::New();
  DevelActor::SetLanguage(parent, "ar_EG");
  parent.Add(subtreeRoot);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, inheriting, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(underExplicit), "ja_JP", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalInsertAboveBelowP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::LanguageChangedSignal emitted by InsertAbove and InsertBelow");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor target = Actor::New();
  parent.Add(target);
  DevelActor::SetLanguage(parent, "ar_EG");

  Actor above = Actor::New();
  Actor below = Actor::New();
  DevelActor::LanguageChangedSignal(above).Connect(&application, LanguageRecorder(records));
  DevelActor::LanguageChangedSignal(below).Connect(&application, LanguageRecorder(records));

  parent.InsertAbove(above, target);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, above, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);

  parent.InsertBelow(below, target);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, below, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "ar_EG", TEST_LOCATION);

  // Reordering an existing child is not an attach
  parent.InsertBelow(above, target);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(above.GetParent(), parent, TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalSwitchParentP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::LanguageChangedSignal emitted by DevelActor::SwitchParent");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor oldParent = Actor::New();
  Actor newParent = Actor::New();
  application.GetScene().Add(oldParent);
  application.GetScene().Add(newParent);
  DevelActor::SetLanguage(oldParent, "ar_EG");
  DevelActor::SetLanguage(newParent, "ja_JP");

  Actor child = Actor::New();
  oldParent.Add(child);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  DevelActor::SwitchParent(child, newParent);
  DALI_TEST_EQUALS(child.GetParent(), newParent, TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ja_JP", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalNotEmittedOnDetachP(void)
{
  TestApplication application;
  tet_infoline("Testing that Dali::DevelActor::LanguageChangedSignal is not emitted when the actor is removed");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  DevelActor::SetLanguage(parent, "ar_EG");
  parent.Add(child);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  // Remove()
  parent.Remove(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR", TEST_LOCATION);
  parent.Add(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // Unparent()
  child.Unparent();
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  parent.Add(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // RemoveAll()
  parent.RemoveAll();
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  parent.Add(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // Destruction of the parent
  parent.Reset();
  DALI_TEST_CHECK(!child.GetParent());
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // The value last notified is still "ar_EG"
  Actor secondParent = Actor::New();
  DevelActor::SetLanguage(secondParent, "ar_EG");
  secondParent.Add(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  Actor thirdParent = Actor::New();
  DevelActor::SetLanguage(thirdParent, "ja_JP");
  thirdParent.Add(child);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ja_JP", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalSceneDiscardP(void)
{
  TestApplication application;
  tet_infoline("Testing that Dali::DevelActor::LanguageChangedSignal is not emitted when a scene is discarded");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  // Create a new Scene
  TestRenderSurface*               surface = new TestRenderSurface(Dali::PositionSize(0, 0, 480, 800));
  Graphics::RenderTargetCreateInfo rtInfo{};
  rtInfo.SetExtent({480u, 800u});
  rtInfo.SetSurface(surface);
  Dali::Integration::Scene scene = Dali::Integration::Scene::New(rtInfo, Size(480.0f, 800.0f));
  DALI_TEST_CHECK(scene);

  DevelActor::SetLanguage(scene.GetRootLayer(), "ar_EG");
  Actor child = Actor::New();
  scene.Add(child);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ar_EG", TEST_LOCATION);

  application.SendNotification();
  application.Render(0);

  // Discard the scene; its root layer is destroyed with it
  scene.RemoveSceneObject();
  scene.Discard();
  scene.Reset();

  application.SendNotification();
  application.Render(0);

  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_CHECK(!child.GetParent());
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR", TEST_LOCATION);

  // The comparison is made when the actor is added again
  application.GetScene().Add(child);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ko_KR", TEST_LOCATION);

  records.clear();
  child.Unparent();
  child.Reset();

  application.SendNotification();
  application.Render(0);

  delete surface;
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalDefaultLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::LanguageChangedSignal emitted when the default language changes");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor onScene = Actor::New();
  application.GetScene().Add(onScene);

  Actor explicitParent = Actor::New();
  Actor underExplicit  = Actor::New();
  DevelActor::SetLanguage(explicitParent, "ar_EG");
  explicitParent.Add(underExplicit);
  application.GetScene().Add(explicitParent);

  Actor detached = Actor::New();

  DevelActor::LanguageChangedSignal(onScene).Connect(&application, LanguageRecorder(records));
  DevelActor::LanguageChangedSignal(underExplicit).Connect(&application, LanguageRecorder(records));
  DevelActor::LanguageChangedSignal(detached).Connect(&application, LanguageRecorder(records));

  application.GetCore().SetDefaultLanguage("fr_FR");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);

  // The order of the actors is not specified
  std::vector<std::string> onSceneLanguages = GetRecordedLanguages(records, onScene);
  DALI_TEST_EQUALS(onSceneLanguages.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(onSceneLanguages[0], "fr_FR", TEST_LOCATION);
  std::vector<std::string> detachedLanguages = GetRecordedLanguages(records, detached);
  DALI_TEST_EQUALS(detachedLanguages.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(detachedLanguages[0], "fr_FR", TEST_LOCATION);
  DALI_TEST_EQUALS(GetRecordedLanguages(records, underExplicit).size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(underExplicit), "ar_EG", TEST_LOCATION);

  // The same language again
  records.clear();
  application.GetCore().SetDefaultLanguage("fr_FR");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliActorLanguageChangedSignalFirstDefaultLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing that the first default language is not notified");

  std::vector<LanguageRecord> records;

  Actor actor = Actor::New();
  DevelActor::LanguageChangedSignal(actor).Connect(&application, LanguageRecorder(records));
  DALI_TEST_CHECK(DevelActor::GetEffectiveLanguage(actor).Empty());

  application.GetCore().SetDefaultLanguage("ko_KR");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(actor), "ko_KR", TEST_LOCATION);

  // An explicit language elsewhere makes the attach compare the languages:
  // the value last notified has become "ko_KR", so there is nothing to notify.
  Actor other = Actor::New();
  DevelActor::SetLanguage(other, "ja_JP");
  application.GetScene().Add(actor);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  application.GetCore().SetDefaultLanguage("fr_FR");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, actor, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "fr_FR", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalBeforeDefaultLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::DevelActor::LanguageChangedSignal before the default language is set");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.Add(child);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  DevelActor::SetLanguage(parent, "ar_EG");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);

  DevelActor::SetLanguage(parent, DevelActor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_CHECK(records[1].language.empty());
  DALI_TEST_CHECK(DevelActor::GetEffectiveLanguage(child).Empty());

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalRecountP(void)
{
  TestApplication application;
  tet_infoline("Testing that a value last notified that differs from a new default language is caught up on attach");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor explicitParent = Actor::New();
  Actor child          = Actor::New();
  DevelActor::SetLanguage(explicitParent, "ar_EG");
  explicitParent.Add(child);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  Actor onScene = Actor::New();
  application.GetScene().Add(onScene);
  DevelActor::LanguageChangedSignal(onScene).Connect(&application, LanguageRecorder(records));

  application.GetCore().SetDefaultLanguage("fr_FR");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, onScene, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "fr_FR", TEST_LOCATION);

  // No explicit language is left, but the child was last notified "ar_EG"
  explicitParent.Reset();
  DALI_TEST_CHECK(!child.GetParent());
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);

  application.GetScene().Add(child);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "fr_FR", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalRecountFirstDefaultLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing that the first default language also counts the values last notified again");

  std::vector<LanguageRecord> records;

  Actor follower = Actor::New();
  DevelActor::LanguageChangedSignal(follower).Connect(&application, LanguageRecorder(records));

  Actor explicitParent = Actor::New();
  Actor child          = Actor::New();
  DevelActor::SetLanguage(explicitParent, "ar_EG");
  explicitParent.Add(child);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  // Last notified "ko_KR": it differs from the empty default language, but not from the first one below
  Actor sameParent = Actor::New();
  Actor sameChild  = Actor::New();
  DevelActor::SetLanguage(sameParent, "ko_KR");
  sameParent.Add(sameChild);
  DevelActor::LanguageChangedSignal(sameChild).Connect(&application, LanguageRecorder(records));

  application.GetCore().SetDefaultLanguage("ko_KR");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(follower), "ko_KR", TEST_LOCATION);

  // No explicit language is left, but the child was last notified "ar_EG"
  sameParent.Reset();
  explicitParent.Reset();
  application.GetScene().Add(child);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ko_KR", TEST_LOCATION);

  // The value last notified to sameChild already equals its effective language
  application.GetScene().Add(sameChild);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(sameChild), "ko_KR", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalCallbackSetLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing a callback that changes the language of an ancestor during the emission");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor first  = Actor::New();
  Actor second = Actor::New();
  parent.Add(first);
  parent.Add(second);

  DevelActor::LanguageChangedSignal(first).Connect(&application, [&records, &parent](Actor signalActor, StringView signalLanguage)
  {
    records.push_back({signalActor, Dali::Integration::ToStdString(signalLanguage)});
    if(signalLanguage == "ar_EG")
    {
      DevelActor::SetLanguage(parent, "ja_JP");
    }
  });
  DevelActor::LanguageChangedSignal(second).Connect(&application, LanguageRecorder(records));

  DevelActor::SetLanguage(parent, "ar_EG");

  // The first child receives both values in order; the second child receives only the newest value
  std::vector<std::string> firstLanguages = GetRecordedLanguages(records, first);
  DALI_TEST_EQUALS(firstLanguages.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(firstLanguages[0], "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(firstLanguages[1], "ja_JP", TEST_LOCATION);
  std::vector<std::string> secondLanguages = GetRecordedLanguages(records, second);
  DALI_TEST_EQUALS(secondLanguages.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(secondLanguages[0], "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(first), "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(second), "ja_JP", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalCallbackSetOwnLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing a callback that changes the language of its own actor during the emission");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.Add(child);

  // Falls back to another language when the language is not supported
  DevelActor::LanguageChangedSignal(child).Connect(&application, [&records](Actor signalActor, StringView signalLanguage)
  {
    records.push_back({signalActor, Dali::Integration::ToStdString(signalLanguage)});
    if(signalLanguage == "xx_XX")
    {
      DevelActor::SetLanguage(signalActor, "en_US");
    }
  });

  DevelActor::SetLanguage(parent, "xx_XX");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "xx_XX", TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "en_US", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetLanguage(child), "en_US", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "en_US", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalCallbackMoveP(void)
{
  TestApplication application;
  tet_infoline("Testing a callback that moves and removes collected actors during the emission");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent    = Actor::New();
  Actor first     = Actor::New();
  Actor moved     = Actor::New();
  Actor removed   = Actor::New();
  Actor newParent = Actor::New();
  DevelActor::SetLanguage(newParent, "ja_JP");
  parent.Add(first);
  parent.Add(moved);
  parent.Add(removed);

  DevelActor::LanguageChangedSignal(first).Connect(&application, [&records, &moved, &removed, &newParent](Actor signalActor, StringView signalLanguage)
  {
    records.push_back({signalActor, Dali::Integration::ToStdString(signalLanguage)});
    if(signalLanguage == "ar_EG")
    {
      newParent.Add(moved);
      removed.Unparent();
    }
  });
  DevelActor::LanguageChangedSignal(moved).Connect(&application, LanguageRecorder(records));
  DevelActor::LanguageChangedSignal(removed).Connect(&application, LanguageRecorder(records));

  DevelActor::SetLanguage(parent, "ar_EG");

  std::vector<std::string> firstLanguages = GetRecordedLanguages(records, first);
  DALI_TEST_EQUALS(firstLanguages.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(firstLanguages[0], "ar_EG", TEST_LOCATION);

  // The moved actor receives only its current language
  std::vector<std::string> movedLanguages = GetRecordedLanguages(records, moved);
  DALI_TEST_EQUALS(movedLanguages.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(movedLanguages[0], "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(moved.GetParent(), newParent, TEST_LOCATION);

  // The removed actor uses the default language again, which is the value last notified
  DALI_TEST_EQUALS(GetRecordedLanguages(records, removed).size(), 0u, TEST_LOCATION);
  DALI_TEST_CHECK(!removed.GetParent());
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(removed), "ko_KR", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalCallbackDestroyP(void)
{
  TestApplication application;
  tet_infoline("Testing a callback that drops the last handle of a collected actor during the emission");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  // During a traversal of SetLanguage
  {
    Actor parent  = Actor::New();
    Actor first   = Actor::New();
    Actor dropped = Actor::New();
    parent.Add(first);
    parent.Add(dropped);
    WeakHandle<Actor> weakDropped(dropped);
    bool              aliveInCallback = false;

    DevelActor::LanguageChangedSignal(first).Connect(&application, [&dropped, &weakDropped, &aliveInCallback](Actor, StringView)
    {
      if(dropped)
      {
        dropped.Unparent();
        dropped.Reset();
        // The emission still holds the collected actor
        aliveInCallback = static_cast<bool>(weakDropped.GetHandle());
      }
    });
    DevelActor::LanguageChangedSignal(dropped).Connect(&application, LanguageRecorder(records));

    DevelActor::SetLanguage(parent, "ar_EG");
    DALI_TEST_CHECK(aliveInCallback);
    DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
    DALI_TEST_CHECK(!dropped);
    DALI_TEST_CHECK(!weakDropped.GetHandle());
  }

  // During a default language change
  {
    Actor first     = Actor::New();
    Actor collected = Actor::New();
    application.GetScene().Add(first);
    application.GetScene().Add(collected);

    std::vector<LanguageRecord> createdRecords;
    Actor                       created;

    DevelActor::LanguageChangedSignal(first).Connect(&application, [&application, &createdRecords, &created, &collected](Actor, StringView)
    {
      if(!created)
      {
        created = Actor::New();
        DevelActor::LanguageChangedSignal(created).Connect(&application, LanguageRecorder(createdRecords));
      }
      if(collected)
      {
        collected.Unparent();
        collected.Reset();
      }
    });
    DevelActor::LanguageChangedSignal(collected).Connect(&application, LanguageRecorder(records));

    application.GetCore().SetDefaultLanguage("fr_FR");

    // The collected actor receives its current language once, whichever actor is notified first
    DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
    DALI_TEST_EQUALS(records[0].language, "fr_FR", TEST_LOCATION);
    DALI_TEST_CHECK(!collected);

    // An actor whose signal is created during the emission is not notified
    DALI_TEST_CHECK(created);
    DALI_TEST_EQUALS(createdRecords.size(), 0u, TEST_LOCATION);
    DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(created), "fr_FR", TEST_LOCATION);

    records.clear();
    first.Unparent();
  }

  END_TEST;
}

int UtcDaliActorLanguageChangedSignalAfterAttachP(void)
{
  TestApplication application;
  tet_infoline("Testing that Dali::DevelActor::LanguageChangedSignal on attach is emitted after the attach is complete");

  application.GetCore().SetDefaultLanguage("ko_KR");

  Actor parent = Actor::New();
  application.GetScene().Add(parent);
  parent.SetLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  DevelActor::SetLanguage(parent, "ar_EG");

  bool childAdded = false;
  parent.ChildAddedSignal().Connect(&application, [&childAdded](Actor, Actor)
  { childAdded = true; });

  bool                  called               = false;
  bool                  childAddedInCallback = false;
  bool                  connectedInCallback  = false;
  LayoutDirection::Type directionInCallback  = LayoutDirection::LEFT_TO_RIGHT;
  std::string           languageInCallback;

  Actor child = Actor::New();
  DevelActor::LanguageChangedSignal(child).Connect(&application, [&](Actor signalActor, StringView signalLanguage)
  {
    called               = true;
    childAddedInCallback = childAdded;
    connectedInCallback  = signalActor.GetProperty<bool>(Actor::Property::CONNECTED_TO_SCENE);
    directionInCallback  = signalActor.GetEffectiveLayoutDirection();
    languageInCallback   = Dali::Integration::ToStdString(signalLanguage);
  });

  parent.Add(child);
  DALI_TEST_CHECK(called);
  DALI_TEST_CHECK(childAddedInCallback);
  DALI_TEST_CHECK(connectedInCallback);
  DALI_TEST_EQUALS(static_cast<int>(directionInCallback), static_cast<int>(LayoutDirection::RIGHT_TO_LEFT), TEST_LOCATION);
  DALI_TEST_EQUALS(languageInCallback, "ar_EG", TEST_LOCATION);

  END_TEST;
}

int UtcDaliActorLanguageChangedSignalByNameP(void)
{
  TestApplication application;
  tet_infoline("Testing that Dali::DevelActor::LanguageChangedSignal can be connected by name");

  application.GetCore().SetDefaultLanguage("ko_KR");

  Actor actor        = Actor::New();
  bool  signalCalled = false;
  DALI_TEST_CHECK(actor.ConnectSignal(&application, "languageChanged", LanguageChangedVoidFunctor(signalCalled)));
  DALI_TEST_EQUALS(DevelActor::LanguageChangedSignal(actor).GetConnectionCount(), 1u, TEST_LOCATION);
  DALI_TEST_CHECK(!signalCalled);

  DevelActor::SetLanguage(actor, "ar_EG");
  DALI_TEST_CHECK(signalCalled);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(actor), "ar_EG", TEST_LOCATION);

  // The same language again
  signalCalled = false;
  DevelActor::SetLanguage(actor, "ar_EG");
  DALI_TEST_CHECK(!signalCalled);

  // Follow the default language again
  DevelActor::SetLanguage(actor, DevelActor::INHERIT_LANGUAGE);
  DALI_TEST_CHECK(signalCalled);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(actor), "ko_KR", TEST_LOCATION);

  // A default language change
  signalCalled = false;
  application.GetCore().SetDefaultLanguage("fr_FR");
  DALI_TEST_CHECK(signalCalled);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(actor), "fr_FR", TEST_LOCATION);

  END_TEST;
}

int UtcDaliActorLanguageDestroyP(void)
{
  TestApplication application;
  tet_infoline("Testing the destruction of an actor that has a language and a language changed signal");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  // The connection tracker is destroyed before the actor
  {
    Actor parent = Actor::New();
    Actor child  = Actor::New();
    parent.Add(child);
    DevelActor::SetLanguage(parent, "ar_EG");
    {
      ConnectionTracker tracker;
      DevelActor::LanguageChangedSignal(parent).Connect(&tracker, LanguageRecorder(records));
      DevelActor::LanguageChangedSignal(child).Connect(&tracker, LanguageRecorder(records));
      DALI_TEST_EQUALS(tracker.GetConnectionCount(), 2u, TEST_LOCATION);
    }

    parent.Reset();
    DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
    DALI_TEST_CHECK(!child.GetParent());
    DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR", TEST_LOCATION);
  }

  // The connection tracker outlives the actor
  {
    ConnectionTracker tracker;
    Actor             child = Actor::New();
    {
      Actor parent = Actor::New();
      parent.Add(child);
      DevelActor::SetLanguage(parent, "ar_EG");
      DevelActor::LanguageChangedSignal(parent).Connect(&tracker, LanguageRecorder(records));
      DevelActor::LanguageChangedSignal(child).Connect(&tracker, LanguageRecorder(records));
      DALI_TEST_EQUALS(tracker.GetConnectionCount(), 2u, TEST_LOCATION);
    }

    // Destroying the parent destroyed its signal
    DALI_TEST_EQUALS(tracker.GetConnectionCount(), 1u, TEST_LOCATION);
    DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
    DALI_TEST_CHECK(!child.GetParent());
    DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR", TEST_LOCATION);

    child.Reset();
    DALI_TEST_EQUALS(tracker.GetConnectionCount(), 0u, TEST_LOCATION);
  }

  END_TEST;
}

int UtcDaliActorLanguageAfterCoreDestroyedP(void)
{
  tet_infoline("Testing the language functions of actors that outlive Core");

  std::vector<LanguageRecord> records;
  ConnectionTracker           tracker;
  Actor                       detached;
  Actor                       onScene;
  {
    TestApplication application;
    application.GetCore().SetDefaultLanguage("ko_KR");

    detached = Actor::New();
    onScene  = Actor::New();
    application.GetScene().Add(onScene);
    DevelActor::SetLanguage(detached, "ar_EG");
    DevelActor::SetLanguage(onScene, "ja_JP");
    DevelActor::LanguageChangedSignal(detached).Connect(&tracker, LanguageRecorder(records));
    DevelActor::LanguageChangedSignal(onScene).Connect(&tracker, LanguageRecorder(records));
    DALI_TEST_EQUALS(tracker.GetConnectionCount(), 2u, TEST_LOCATION);
  }

  // Nothing is notified while Core is destroyed, and the signals are destroyed with Core
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(tracker.GetConnectionCount(), 0u, TEST_LOCATION);

  DALI_TEST_CHECK(DevelActor::GetLanguage(detached).Empty());
  DALI_TEST_CHECK(DevelActor::GetEffectiveLanguage(detached).Empty());
  DALI_TEST_CHECK(DevelActor::GetLanguage(onScene).Empty());
  DALI_TEST_CHECK(DevelActor::GetEffectiveLanguage(onScene).Empty());

  // SetLanguage does nothing without Core
  DevelActor::SetLanguage(detached, "ja_JP");
  DALI_TEST_CHECK(DevelActor::GetLanguage(detached).Empty());

  detached.Reset();
  onScene.Reset();
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliActorLanguageChangedSignalWithoutCoreP(void)
{
  tet_infoline("Testing that Dali::DevelActor::LanguageChangedSignal can be connected and disconnected without Core, and is never emitted");

  std::vector<LanguageRecord> records;
  LanguageReceiver            receiver(records);
  Actor                       actor;
  {
    TestApplication application;
    actor = Actor::New();
    DevelActor::LanguageChangedSignal(actor).Connect(&receiver, &LanguageReceiver::OnLanguageChanged);
    DALI_TEST_EQUALS(receiver.GetConnectionCount(), 1u, TEST_LOCATION);
  }

  // The signal of the actor is destroyed with Core
  DALI_TEST_EQUALS(receiver.GetConnectionCount(), 0u, TEST_LOCATION);

  try
  {
    // Disconnecting after Core destruction, e.g. in a destructor at exit, does nothing
    DevelActor::LanguageChangedSignal(actor).Disconnect(&receiver, &LanguageReceiver::OnLanguageChanged);
    DALI_TEST_EQUALS(receiver.GetConnectionCount(), 0u, TEST_LOCATION);

    // A member function can be connected and disconnected
    DevelActor::LanguageChangedSignal(actor).Connect(&receiver, &LanguageReceiver::OnLanguageChanged);
    DALI_TEST_EQUALS(receiver.GetConnectionCount(), 1u, TEST_LOCATION);
    DALI_TEST_EQUALS(DevelActor::LanguageChangedSignal(actor).GetConnectionCount(), 1u, TEST_LOCATION);

    // SetLanguage does nothing without Core, so nothing is emitted
    DevelActor::SetLanguage(actor, "ar_EG");
    DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

    DevelActor::LanguageChangedSignal(actor).Disconnect(&receiver, &LanguageReceiver::OnLanguageChanged);
    DALI_TEST_EQUALS(receiver.GetConnectionCount(), 0u, TEST_LOCATION);
    DALI_TEST_CHECK(DevelActor::LanguageChangedSignal(actor).Empty());

    // A functor is disconnected when its tracker is destroyed
    {
      ConnectionTracker tracker;
      DevelActor::LanguageChangedSignal(actor).Connect(&tracker, LanguageRecorder(records));
      DALI_TEST_EQUALS(tracker.GetConnectionCount(), 1u, TEST_LOCATION);
    }
    DALI_TEST_CHECK(DevelActor::LanguageChangedSignal(actor).Empty());
  }
  catch(Dali::DaliException& e)
  {
    DALI_TEST_PRINT_ASSERT(e);
    tet_printf("Unexpected exception without Core\n");
    tet_result(TET_FAIL);
  }

  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliCoreSetDefaultLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::Integration::Core::SetDefaultLanguage");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor follower = Actor::New();
  application.GetScene().Add(follower);
  DevelActor::LanguageChangedSignal(follower).Connect(&application, LanguageRecorder(records));

  Actor explicitParent = Actor::New();
  Actor child          = Actor::New();
  DevelActor::SetLanguage(explicitParent, "ar_EG");
  explicitParent.Add(child);
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  // The same value is not notified
  application.GetCore().SetDefaultLanguage("ko_KR");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // An empty value after the first value is notified
  application.GetCore().SetDefaultLanguage("");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, follower, TEST_LOCATION);
  DALI_TEST_CHECK(records[0].language.empty());
  DALI_TEST_CHECK(DevelActor::GetEffectiveLanguage(follower).Empty());

  application.GetCore().SetDefaultLanguage("fr_FR");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, follower, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "fr_FR", TEST_LOCATION);
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ar_EG", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliDevelActorGetInheritedLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing the nearest explicit language, including self");
  application.GetCore().SetDefaultLanguage("ko_KR");

  Actor root   = Actor::New();
  Actor parent = Actor::New();
  Actor child  = Actor::New();
  root.Add(parent);
  parent.Add(child);
  application.GetScene().Add(root);

  DALI_TEST_CHECK(DevelActor::GetLanguage(child).Empty());
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR", TEST_LOCATION);
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());

  DevelActor::SetLanguage(root, "zh_CN");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "zh_CN");
  DevelActor::SetLanguage(parent, "ja_JP");
  DevelActor::SetLanguage(root, "ko_KR");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ja_JP");
  DALI_TEST_CHECK(DevelActor::GetLanguage(child).Empty());
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ja_JP", TEST_LOCATION);

  DevelActor::SetLanguage(child, "en_US");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "en_US");
  DevelActor::SetLanguage(child, "");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ja_JP");
  DevelActor::SetLanguage(parent, "zh_CN");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "zh_CN");
  DevelActor::SetLanguage(parent, "");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  DevelActor::SetLanguage(root, "");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  DevelActor::SetLanguage(child, "ko_KR");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  DevelActor::SetLanguage(child, "");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());

  END_TEST;
}

int UtcDaliDevelActorGetInheritedLanguageDefaultP(void)
{
  TestApplication application;
  tet_infoline("Testing explicit language equal to the default without changing public signals");
  application.GetCore().SetDefaultLanguage("ko_KR");

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.Add(child);
  application.GetScene().Add(parent);
  std::vector<LanguageRecord> records;
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));

  DevelActor::SetLanguage(parent, "ko_KR");
  DALI_TEST_CHECK(DevelActor::GetLanguage(child).Empty());
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR", TEST_LOCATION);
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  DevelActor::SetLanguage(parent, "");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  DevelActor::SetLanguage(parent, "ko_KR");
  application.GetCore().SetDefaultLanguage("ja_JP");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  DevelActor::SetLanguage(parent, "");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ja_JP", TEST_LOCATION);
  application.GetCore().SetDefaultLanguage("ko_KR");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  DALI_TEST_EQUALS(DevelActor::GetEffectiveLanguage(child), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliDevelActorGetInheritedLanguageOffSceneP(void)
{
  TestApplication application;
  tet_infoline("Testing immediate hierarchy queries off scene, including reparent and detach");

  Actor first  = Actor::New();
  Actor second = Actor::New();
  Actor parent = Actor::New();
  Actor child  = Actor::New();
  DevelActor::SetLanguage(first, "ja_JP");
  DevelActor::SetLanguage(second, "zh_CN");
  first.Add(parent);
  parent.Add(child);
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ja_JP");
  DevelActor::SetLanguage(child, "ko_KR");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  DevelActor::SetLanguage(child, "");

  std::vector<LanguageRecord> records;
  DevelActor::LanguageChangedSignal(child).Connect(&application, LanguageRecorder(records));
  parent.Unparent();
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  second.Add(parent);
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "zh_CN");
  child.Unparent();
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());

  // Explicit languages elsewhere in Core are not inherited by an unrelated actor.
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(Actor::New()).Empty());

  END_TEST;
}

int UtcDaliDevelActorGetInheritedLanguageViewP(void)
{
  TestApplication application;
  tet_infoline("Testing raw language values and the lifetime of the returned view");

  Actor      child = Actor::New();
  StringView original;
  {
    Actor parent = Actor::New();
    parent.Add(child);
    DevelActor::SetLanguage(parent, "ja_JP");
    original = DevelActor::GetInheritedLanguage(child);
    DevelActor::SetLanguage(parent, "ja_JP");
    DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ja_JP");
    for(const char* language : {"ja-jp", "ja_JP.UTF-8", "not a language"})
    {
      DevelActor::SetLanguage(parent, language);
      DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == language);
      DALI_TEST_CHECK(original == "ja_JP");
    }
  }
  DALI_TEST_CHECK(!child.GetParent());
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  child.Reset();
  DALI_TEST_CHECK(original == "ja_JP");

  END_TEST;
}

int UtcDaliDevelActorGetInheritedLanguageWithoutCoreP(void)
{
  tet_infoline("Testing the inherited language query after Core destruction");
  Actor actor;
  {
    TestApplication application;
    actor = Actor::New();
    DevelActor::SetLanguage(actor, "ja_JP");
    DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(actor) == "ja_JP");
  }
  DALI_TEST_CHECK(DevelActor::GetLanguage(actor).Empty());
  DALI_TEST_CHECK(DevelActor::GetEffectiveLanguage(actor).Empty());
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(actor).Empty());

  END_TEST;
}

int UtcDaliDevelActorGetInheritedLanguageN(void)
{
  TestApplication application;
  tet_infoline("Testing the inherited language query with an uninitialized handle");
  Actor actor;
  DALI_TEST_ASSERTION(DevelActor::GetInheritedLanguage(actor), "actor");

  END_TEST;
}

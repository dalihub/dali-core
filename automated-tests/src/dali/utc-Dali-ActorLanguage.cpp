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
  tet_infoline("Testing Dali::Actor::INHERIT_LANGUAGE");

  DALI_TEST_CHECK(std::string(Actor::INHERIT_LANGUAGE).empty());

  Actor actor = Actor::New();
  DALI_TEST_CHECK(actor.GetLanguage() == Actor::INHERIT_LANGUAGE);

  actor.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(actor.GetLanguage(), "ar_EG", TEST_LOCATION);

  actor.SetLanguage(Actor::INHERIT_LANGUAGE);
  DALI_TEST_CHECK(actor.GetLanguage() == Actor::INHERIT_LANGUAGE);

  END_TEST;
}

int UtcDaliActorGetEffectiveLanguageWithoutDefaultLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing that the effective language is empty before the default language is set");

  Actor detached = Actor::New();
  Actor onScene  = Actor::New();
  application.GetScene().Add(onScene);

  DALI_TEST_CHECK(detached.GetEffectiveLanguage().Empty());
  DALI_TEST_CHECK(onScene.GetEffectiveLanguage().Empty());
  DALI_TEST_CHECK(application.GetScene().GetRootLayer().GetEffectiveLanguage().Empty());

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

  DALI_TEST_EQUALS(detached.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(onScene.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(application.GetScene().GetRootLayer().GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(layer.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_CHECK(onScene.GetLanguage().Empty());

  END_TEST;
}

int UtcDaliActorSetLanguageP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::Actor::SetLanguage, GetLanguage and GetEffectiveLanguage");

  application.GetCore().SetDefaultLanguage("ko_KR");

  Actor parent        = Actor::New();
  Actor child         = Actor::New();
  Actor grandChild    = Actor::New();
  Actor explicitChild = Actor::New();
  parent.Add(child);
  child.Add(grandChild);
  child.Add(explicitChild);
  explicitChild.SetLanguage("ja_JP");

  parent.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(parent.GetLanguage(), "ar_EG", TEST_LOCATION);
  DALI_TEST_CHECK(child.GetLanguage().Empty());
  DALI_TEST_CHECK(grandChild.GetLanguage().Empty());
  DALI_TEST_EQUALS(explicitChild.GetLanguage(), "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(parent.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(grandChild.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(explicitChild.GetEffectiveLanguage(), "ja_JP", TEST_LOCATION);

  // Follow the parent again
  parent.SetLanguage(Actor::INHERIT_LANGUAGE);
  DALI_TEST_CHECK(parent.GetLanguage().Empty());
  DALI_TEST_EQUALS(parent.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(grandChild.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(explicitChild.GetEffectiveLanguage(), "ja_JP", TEST_LOCATION);

  // Change the explicit language, then clear it with an empty string
  parent.SetLanguage("ar_EG");
  parent.SetLanguage("fr_FR");
  DALI_TEST_EQUALS(parent.GetLanguage(), "fr_FR", TEST_LOCATION);
  DALI_TEST_EQUALS(grandChild.GetEffectiveLanguage(), "fr_FR", TEST_LOCATION);

  parent.SetLanguage("");
  DALI_TEST_CHECK(parent.GetLanguage().Empty());
  DALI_TEST_EQUALS(grandChild.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

  END_TEST;
}

int UtcDaliActorSetLanguageStoredAsGivenP(void)
{
  TestApplication application;
  tet_infoline("Testing that the language is stored as given and compared as a string");

  Actor actor = Actor::New();
  actor.SetLanguage("ko_KR.UTF-8");
  DALI_TEST_EQUALS(actor.GetLanguage(), "ko_KR.UTF-8", TEST_LOCATION);
  actor.SetLanguage("ar-EG");
  DALI_TEST_EQUALS(actor.GetLanguage(), "ar-EG", TEST_LOCATION);
  actor.SetLanguage("ko");
  DALI_TEST_EQUALS(actor.GetLanguage(), "ko", TEST_LOCATION);
  DALI_TEST_EQUALS(actor.GetEffectiveLanguage(), "ko", TEST_LOCATION);

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.Add(child);
  parent.SetLanguage("ko_KR");
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  // The same language with the encoding is a different value
  parent.SetLanguage("ko_KR.UTF-8");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ko_KR.UTF-8", TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR.UTF-8", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorSetLanguageLayerP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::Actor::SetLanguage on a root layer and on a layer");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor onScene = Actor::New();
  application.GetScene().Add(onScene);
  onScene.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  Layer rootLayer = application.GetScene().GetRootLayer();
  rootLayer.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(rootLayer.GetLanguage(), "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, onScene, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);

  // A layer that is not a root layer
  Layer layer      = Layer::New();
  Actor layerChild = Actor::New();
  layer.Add(layerChild);
  application.GetScene().Add(layer);
  DALI_TEST_EQUALS(layerChild.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);

  layer.SetLanguage("ja_JP");
  DALI_TEST_EQUALS(layer.GetEffectiveLanguage(), "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(layerChild.GetEffectiveLanguage(), "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(onScene.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);

  rootLayer.SetLanguage(Actor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(onScene.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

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
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  // The effective language does not change
  parent.SetLanguage("fr_FR");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // The actor no longer follows the default language
  application.GetCore().SetDefaultLanguage("de_DE");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "fr_FR", TEST_LOCATION);

  // Follow the default language again
  parent.SetLanguage(Actor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "de_DE", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorSetLanguageKeepsLayoutDirectionP(void)
{
  TestApplication application;
  tet_infoline("Testing that Dali::Actor::SetLanguage does not change the layout direction");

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

  parent.SetLanguage("ar_EG");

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
  tet_infoline("Testing Dali::Actor::LanguageChangedSignal emitted by SetLanguage on an ancestor");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent     = Actor::New();
  Actor child      = Actor::New();
  Actor grandChild = Actor::New();
  parent.Add(child);
  child.Add(grandChild);
  application.GetScene().Add(parent);
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  grandChild.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  parent.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, grandChild, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "ar_EG", TEST_LOCATION);

  // The same language again
  records.clear();
  parent.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  parent.SetLanguage("ja_JP");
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
  detachedChild.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  detachedGrandChild.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  detachedParent.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, detachedChild, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, detachedGrandChild, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "ar_EG", TEST_LOCATION);

  records.clear();
  detachedParent.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  detachedParent.SetLanguage("ja_JP");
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
  tet_infoline("Testing Dali::Actor::LanguageChangedSignal emitted by SetLanguage on the actor itself");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor actor = Actor::New();
  actor.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  actor.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, actor, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);

  actor.SetLanguage(Actor::INHERIT_LANGUAGE);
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
  explicitChild.SetLanguage("ko_KR");
  explicitChild.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  grandChild.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  sibling.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  parent.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, sibling, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(explicitChild.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(grandChild.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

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
  grandParent.SetLanguage("ar_EG");
  grandParent.Add(parent);
  parent.Add(child);
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  // The parent already uses "ar_EG" from the grand parent
  parent.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  parent.SetLanguage(Actor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);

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
  explicitParent.SetLanguage("ar_EG");
  explicitParent.Add(removed);
  removed.Add(middle);
  middle.Add(leaf);
  leaf.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  // Removal is not notified: the leaf uses the default language now, but was last notified "ar_EG"
  explicitParent.Remove(removed);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(leaf.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

  // The effective language of the middle actor stays "ko_KR", but its subtree is compared
  middle.SetLanguage("ko_KR");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, leaf, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ko_KR", TEST_LOCATION);

  // Adding the removed actor again does not visit the subtree of the middle actor, which is up to date
  Actor plainParent = Actor::New();
  plainParent.Add(removed);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(leaf.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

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
  parent.SetLanguage("ar_EG");
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // The value last notified is "ar_EG", not the default language or an empty value, so moving to another
  // "ar_EG" parent notifies nothing
  Actor otherParent = Actor::New();
  otherParent.SetLanguage("ar_EG");
  otherParent.Add(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  otherParent.SetLanguage("ja_JP");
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
  child.LanguageChangedSignal();
  parent.SetLanguage("ar_EG");

  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  parent.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // The value last notified is already "ar_EG", so moving to another "ar_EG" parent notifies nothing
  Actor otherParent = Actor::New();
  otherParent.SetLanguage("ar_EG");
  otherParent.Add(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  otherParent.SetLanguage("ja_JP");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ja_JP", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalAddP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::Actor::LanguageChangedSignal emitted when the actor is added to a parent");

  application.GetCore().SetDefaultLanguage("fr_FR");

  std::vector<LanguageRecord> records;

  Actor japaneseParent = Actor::New();
  Actor child          = Actor::New();
  japaneseParent.SetLanguage("ja_JP");
  japaneseParent.Add(child);
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  Actor plainParent = Actor::New();
  plainParent.Add(child);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "fr_FR", TEST_LOCATION);

  // Removal is not notified
  plainParent.Remove(child);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);

  Actor koreanParent = Actor::New();
  koreanParent.SetLanguage("ko_KR");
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
  tet_infoline("Testing Dali::Actor::LanguageChangedSignal emitted for the descendants of an added actor");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor subtreeRoot   = Actor::New();
  Actor inheriting    = Actor::New();
  Actor explicitChild = Actor::New();
  Actor underExplicit = Actor::New();
  subtreeRoot.Add(inheriting);
  subtreeRoot.Add(explicitChild);
  explicitChild.Add(underExplicit);
  explicitChild.SetLanguage("ja_JP");
  inheriting.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  underExplicit.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  Actor parent = Actor::New();
  parent.SetLanguage("ar_EG");
  parent.Add(subtreeRoot);
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, inheriting, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(underExplicit.GetEffectiveLanguage(), "ja_JP", TEST_LOCATION);

  records.clear();
  END_TEST;
}

int UtcDaliActorLanguageChangedSignalInsertAboveBelowP(void)
{
  TestApplication application;
  tet_infoline("Testing Dali::Actor::LanguageChangedSignal emitted by InsertAbove and InsertBelow");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor target = Actor::New();
  parent.Add(target);
  parent.SetLanguage("ar_EG");

  Actor above = Actor::New();
  Actor below = Actor::New();
  above.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  below.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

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
  tet_infoline("Testing Dali::Actor::LanguageChangedSignal emitted by DevelActor::SwitchParent");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor oldParent = Actor::New();
  Actor newParent = Actor::New();
  application.GetScene().Add(oldParent);
  application.GetScene().Add(newParent);
  oldParent.SetLanguage("ar_EG");
  newParent.SetLanguage("ja_JP");

  Actor child = Actor::New();
  oldParent.Add(child);
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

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
  tet_infoline("Testing that Dali::Actor::LanguageChangedSignal is not emitted when the actor is removed");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.SetLanguage("ar_EG");
  parent.Add(child);
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  // Remove()
  parent.Remove(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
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
  secondParent.SetLanguage("ar_EG");
  secondParent.Add(child);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  Actor thirdParent = Actor::New();
  thirdParent.SetLanguage("ja_JP");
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
  tet_infoline("Testing that Dali::Actor::LanguageChangedSignal is not emitted when a scene is discarded");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  // Create a new Scene
  TestRenderSurface*               surface = new TestRenderSurface(Dali::PositionSize(0, 0, 480, 800));
  Graphics::RenderTargetCreateInfo rtInfo{};
  rtInfo.SetExtent({480u, 800u});
  rtInfo.SetSurface(surface);
  Dali::Integration::Scene scene = Dali::Integration::Scene::New(rtInfo, Size(480.0f, 800.0f));
  DALI_TEST_CHECK(scene);

  scene.GetRootLayer().SetLanguage("ar_EG");
  Actor child = Actor::New();
  scene.Add(child);
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);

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
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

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
  tet_infoline("Testing Dali::Actor::LanguageChangedSignal emitted when the default language changes");

  application.GetCore().SetDefaultLanguage("ko_KR");

  std::vector<LanguageRecord> records;

  Actor onScene = Actor::New();
  application.GetScene().Add(onScene);

  Actor explicitParent = Actor::New();
  Actor underExplicit  = Actor::New();
  explicitParent.SetLanguage("ar_EG");
  explicitParent.Add(underExplicit);
  application.GetScene().Add(explicitParent);

  Actor detached = Actor::New();

  onScene.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  underExplicit.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  detached.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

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
  DALI_TEST_EQUALS(underExplicit.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);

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
  actor.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  DALI_TEST_CHECK(actor.GetEffectiveLanguage().Empty());

  application.GetCore().SetDefaultLanguage("ko_KR");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(actor.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

  // An explicit language elsewhere makes the attach compare the languages:
  // the value last notified has become "ko_KR", so there is nothing to notify.
  Actor other = Actor::New();
  other.SetLanguage("ja_JP");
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
  tet_infoline("Testing Dali::Actor::LanguageChangedSignal before the default language is set");

  std::vector<LanguageRecord> records;

  Actor parent = Actor::New();
  Actor child  = Actor::New();
  parent.Add(child);
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  parent.SetLanguage("ar_EG");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "ar_EG", TEST_LOCATION);

  parent.SetLanguage(Actor::INHERIT_LANGUAGE);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_CHECK(records[1].language.empty());
  DALI_TEST_CHECK(child.GetEffectiveLanguage().Empty());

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
  explicitParent.SetLanguage("ar_EG");
  explicitParent.Add(child);
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  Actor onScene = Actor::New();
  application.GetScene().Add(onScene);
  onScene.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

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
  follower.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  Actor explicitParent = Actor::New();
  Actor child          = Actor::New();
  explicitParent.SetLanguage("ar_EG");
  explicitParent.Add(child);
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  // Last notified "ko_KR": it differs from the empty default language, but not from the first one below
  Actor sameParent = Actor::New();
  Actor sameChild  = Actor::New();
  sameParent.SetLanguage("ko_KR");
  sameParent.Add(sameChild);
  sameChild.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  application.GetCore().SetDefaultLanguage("ko_KR");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(follower.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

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
  DALI_TEST_EQUALS(sameChild.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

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

  first.LanguageChangedSignal().Connect(&application, [&records, &parent](Actor signalActor, StringView signalLanguage)
  {
    records.push_back({signalActor, Dali::Integration::ToStdString(signalLanguage)});
    if(signalLanguage == "ar_EG")
    {
      parent.SetLanguage("ja_JP");
    }
  });
  second.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  parent.SetLanguage("ar_EG");

  // The first child receives both values in order; the second child receives only the newest value
  std::vector<std::string> firstLanguages = GetRecordedLanguages(records, first);
  DALI_TEST_EQUALS(firstLanguages.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(firstLanguages[0], "ar_EG", TEST_LOCATION);
  DALI_TEST_EQUALS(firstLanguages[1], "ja_JP", TEST_LOCATION);
  std::vector<std::string> secondLanguages = GetRecordedLanguages(records, second);
  DALI_TEST_EQUALS(secondLanguages.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(secondLanguages[0], "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(first.GetEffectiveLanguage(), "ja_JP", TEST_LOCATION);
  DALI_TEST_EQUALS(second.GetEffectiveLanguage(), "ja_JP", TEST_LOCATION);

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
  child.LanguageChangedSignal().Connect(&application, [&records](Actor signalActor, StringView signalLanguage)
  {
    records.push_back({signalActor, Dali::Integration::ToStdString(signalLanguage)});
    if(signalLanguage == "xx_XX")
    {
      signalActor.SetLanguage("en_US");
    }
  });

  parent.SetLanguage("xx_XX");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].language, "xx_XX", TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "en_US", TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetLanguage(), "en_US", TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "en_US", TEST_LOCATION);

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
  newParent.SetLanguage("ja_JP");
  parent.Add(first);
  parent.Add(moved);
  parent.Add(removed);

  first.LanguageChangedSignal().Connect(&application, [&records, &moved, &removed, &newParent](Actor signalActor, StringView signalLanguage)
  {
    records.push_back({signalActor, Dali::Integration::ToStdString(signalLanguage)});
    if(signalLanguage == "ar_EG")
    {
      newParent.Add(moved);
      removed.Unparent();
    }
  });
  moved.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
  removed.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  parent.SetLanguage("ar_EG");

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
  DALI_TEST_EQUALS(removed.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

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

    first.LanguageChangedSignal().Connect(&application, [&dropped, &weakDropped, &aliveInCallback](Actor, StringView)
    {
      if(dropped)
      {
        dropped.Unparent();
        dropped.Reset();
        // The emission still holds the collected actor
        aliveInCallback = static_cast<bool>(weakDropped.GetHandle());
      }
    });
    dropped.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

    parent.SetLanguage("ar_EG");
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

    first.LanguageChangedSignal().Connect(&application, [&application, &createdRecords, &created, &collected](Actor, StringView)
    {
      if(!created)
      {
        created = Actor::New();
        created.LanguageChangedSignal().Connect(&application, LanguageRecorder(createdRecords));
      }
      if(collected)
      {
        collected.Unparent();
        collected.Reset();
      }
    });
    collected.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

    application.GetCore().SetDefaultLanguage("fr_FR");

    // The collected actor receives its current language once, whichever actor is notified first
    DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
    DALI_TEST_EQUALS(records[0].language, "fr_FR", TEST_LOCATION);
    DALI_TEST_CHECK(!collected);

    // An actor whose signal is created during the emission is not notified
    DALI_TEST_CHECK(created);
    DALI_TEST_EQUALS(createdRecords.size(), 0u, TEST_LOCATION);
    DALI_TEST_EQUALS(created.GetEffectiveLanguage(), "fr_FR", TEST_LOCATION);

    records.clear();
    first.Unparent();
  }

  END_TEST;
}

int UtcDaliActorLanguageChangedSignalAfterAttachP(void)
{
  TestApplication application;
  tet_infoline("Testing that Dali::Actor::LanguageChangedSignal on attach is emitted after the attach is complete");

  application.GetCore().SetDefaultLanguage("ko_KR");

  Actor parent = Actor::New();
  application.GetScene().Add(parent);
  parent.SetLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  parent.SetLanguage("ar_EG");

  bool childAdded = false;
  parent.ChildAddedSignal().Connect(&application, [&childAdded](Actor, Actor)
  { childAdded = true; });

  bool                  called               = false;
  bool                  childAddedInCallback = false;
  bool                  connectedInCallback  = false;
  LayoutDirection::Type directionInCallback  = LayoutDirection::LEFT_TO_RIGHT;
  std::string           languageInCallback;

  Actor child = Actor::New();
  child.LanguageChangedSignal().Connect(&application, [&](Actor signalActor, StringView signalLanguage)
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
  tet_infoline("Testing that Dali::Actor::LanguageChangedSignal can be connected by name");

  application.GetCore().SetDefaultLanguage("ko_KR");

  Actor actor        = Actor::New();
  bool  signalCalled = false;
  DALI_TEST_CHECK(actor.ConnectSignal(&application, "languageChanged", LanguageChangedVoidFunctor(signalCalled)));
  DALI_TEST_EQUALS(actor.LanguageChangedSignal().GetConnectionCount(), 1u, TEST_LOCATION);
  DALI_TEST_CHECK(!signalCalled);

  actor.SetLanguage("ar_EG");
  DALI_TEST_CHECK(signalCalled);
  DALI_TEST_EQUALS(actor.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);

  // The same language again
  signalCalled = false;
  actor.SetLanguage("ar_EG");
  DALI_TEST_CHECK(!signalCalled);

  // Follow the default language again
  actor.SetLanguage(Actor::INHERIT_LANGUAGE);
  DALI_TEST_CHECK(signalCalled);
  DALI_TEST_EQUALS(actor.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

  // A default language change
  signalCalled = false;
  application.GetCore().SetDefaultLanguage("fr_FR");
  DALI_TEST_CHECK(signalCalled);
  DALI_TEST_EQUALS(actor.GetEffectiveLanguage(), "fr_FR", TEST_LOCATION);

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
    parent.SetLanguage("ar_EG");
    {
      ConnectionTracker tracker;
      parent.LanguageChangedSignal().Connect(&tracker, LanguageRecorder(records));
      child.LanguageChangedSignal().Connect(&tracker, LanguageRecorder(records));
      DALI_TEST_EQUALS(tracker.GetConnectionCount(), 2u, TEST_LOCATION);
    }

    parent.Reset();
    DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
    DALI_TEST_CHECK(!child.GetParent());
    DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  }

  // The connection tracker outlives the actor
  {
    ConnectionTracker tracker;
    Actor             child = Actor::New();
    {
      Actor parent = Actor::New();
      parent.Add(child);
      parent.SetLanguage("ar_EG");
      parent.LanguageChangedSignal().Connect(&tracker, LanguageRecorder(records));
      child.LanguageChangedSignal().Connect(&tracker, LanguageRecorder(records));
      DALI_TEST_EQUALS(tracker.GetConnectionCount(), 2u, TEST_LOCATION);
    }

    // Destroying the parent destroyed its signal
    DALI_TEST_EQUALS(tracker.GetConnectionCount(), 1u, TEST_LOCATION);
    DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
    DALI_TEST_CHECK(!child.GetParent());
    DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);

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
    detached.SetLanguage("ar_EG");
    onScene.SetLanguage("ja_JP");
    detached.LanguageChangedSignal().Connect(&tracker, LanguageRecorder(records));
    onScene.LanguageChangedSignal().Connect(&tracker, LanguageRecorder(records));
    DALI_TEST_EQUALS(tracker.GetConnectionCount(), 2u, TEST_LOCATION);
  }

  // Nothing is notified while Core is destroyed, and the signals are destroyed with Core
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(tracker.GetConnectionCount(), 0u, TEST_LOCATION);

  DALI_TEST_CHECK(detached.GetLanguage().Empty());
  DALI_TEST_CHECK(detached.GetEffectiveLanguage().Empty());
  DALI_TEST_CHECK(onScene.GetLanguage().Empty());
  DALI_TEST_CHECK(onScene.GetEffectiveLanguage().Empty());

  // SetLanguage does nothing without Core
  detached.SetLanguage("ja_JP");
  DALI_TEST_CHECK(detached.GetLanguage().Empty());

  detached.Reset();
  onScene.Reset();
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliActorLanguageChangedSignalWithoutCoreP(void)
{
  tet_infoline("Testing that Dali::Actor::LanguageChangedSignal can be connected and disconnected without Core, and is never emitted");

  std::vector<LanguageRecord> records;
  LanguageReceiver            receiver(records);
  Actor                       actor;
  {
    TestApplication application;
    actor = Actor::New();
    actor.LanguageChangedSignal().Connect(&receiver, &LanguageReceiver::OnLanguageChanged);
    DALI_TEST_EQUALS(receiver.GetConnectionCount(), 1u, TEST_LOCATION);
  }

  // The signal of the actor is destroyed with Core
  DALI_TEST_EQUALS(receiver.GetConnectionCount(), 0u, TEST_LOCATION);

  try
  {
    // Disconnecting after Core destruction, e.g. in a destructor at exit, does nothing
    actor.LanguageChangedSignal().Disconnect(&receiver, &LanguageReceiver::OnLanguageChanged);
    DALI_TEST_EQUALS(receiver.GetConnectionCount(), 0u, TEST_LOCATION);

    // A member function can be connected and disconnected
    actor.LanguageChangedSignal().Connect(&receiver, &LanguageReceiver::OnLanguageChanged);
    DALI_TEST_EQUALS(receiver.GetConnectionCount(), 1u, TEST_LOCATION);
    DALI_TEST_EQUALS(actor.LanguageChangedSignal().GetConnectionCount(), 1u, TEST_LOCATION);

    // SetLanguage does nothing without Core, so nothing is emitted
    actor.SetLanguage("ar_EG");
    DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

    actor.LanguageChangedSignal().Disconnect(&receiver, &LanguageReceiver::OnLanguageChanged);
    DALI_TEST_EQUALS(receiver.GetConnectionCount(), 0u, TEST_LOCATION);
    DALI_TEST_CHECK(actor.LanguageChangedSignal().Empty());

    // A functor is disconnected when its tracker is destroyed
    {
      ConnectionTracker tracker;
      actor.LanguageChangedSignal().Connect(&tracker, LanguageRecorder(records));
      DALI_TEST_EQUALS(tracker.GetConnectionCount(), 1u, TEST_LOCATION);
    }
    DALI_TEST_CHECK(actor.LanguageChangedSignal().Empty());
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
  follower.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  Actor explicitParent = Actor::New();
  Actor child          = Actor::New();
  explicitParent.SetLanguage("ar_EG");
  explicitParent.Add(child);
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  // The same value is not notified
  application.GetCore().SetDefaultLanguage("ko_KR");
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // An empty value after the first value is notified
  application.GetCore().SetDefaultLanguage("");
  DALI_TEST_EQUALS(records.size(), 1u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, follower, TEST_LOCATION);
  DALI_TEST_CHECK(records[0].language.empty());
  DALI_TEST_CHECK(follower.GetEffectiveLanguage().Empty());

  application.GetCore().SetDefaultLanguage("fr_FR");
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, follower, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].language, "fr_FR", TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ar_EG", TEST_LOCATION);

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

  DALI_TEST_CHECK(child.GetLanguage().Empty());
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());

  root.SetLanguage("zh_CN");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "zh_CN");
  parent.SetLanguage("ja_JP");
  root.SetLanguage("ko_KR");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ja_JP");
  DALI_TEST_CHECK(child.GetLanguage().Empty());
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ja_JP", TEST_LOCATION);

  child.SetLanguage("en_US");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "en_US");
  child.SetLanguage("");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ja_JP");
  parent.SetLanguage("zh_CN");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "zh_CN");
  parent.SetLanguage("");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  root.SetLanguage("");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  child.SetLanguage("ko_KR");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  child.SetLanguage("");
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
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));

  parent.SetLanguage("ko_KR");
  DALI_TEST_CHECK(child.GetLanguage().Empty());
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  parent.SetLanguage("");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  parent.SetLanguage("ko_KR");
  application.GetCore().SetDefaultLanguage("ja_JP");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  parent.SetLanguage("");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ja_JP", TEST_LOCATION);
  application.GetCore().SetDefaultLanguage("ko_KR");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child).Empty());
  DALI_TEST_EQUALS(child.GetEffectiveLanguage(), "ko_KR", TEST_LOCATION);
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
  first.SetLanguage("ja_JP");
  second.SetLanguage("zh_CN");
  first.Add(parent);
  parent.Add(child);
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ja_JP");
  child.SetLanguage("ko_KR");
  DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ko_KR");
  child.SetLanguage("");

  std::vector<LanguageRecord> records;
  child.LanguageChangedSignal().Connect(&application, LanguageRecorder(records));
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
    parent.SetLanguage("ja_JP");
    original = DevelActor::GetInheritedLanguage(child);
    parent.SetLanguage("ja_JP");
    DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(child) == "ja_JP");
    for(const char* language : {"ja-jp", "ja_JP.UTF-8", "not a language"})
    {
      parent.SetLanguage(language);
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
    actor.SetLanguage("ja_JP");
    DALI_TEST_CHECK(DevelActor::GetInheritedLanguage(actor) == "ja_JP");
  }
  DALI_TEST_CHECK(actor.GetLanguage().Empty());
  DALI_TEST_CHECK(actor.GetEffectiveLanguage().Empty());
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

namespace
{
struct DirectionRecord
{
  Actor                 actor;     ///< The actor whose LayoutDirectionChangedSignal was emitted
  LayoutDirection::Type direction; ///< The direction passed to the callback
};

/**
 * Functor that records the emissions of LayoutDirectionChangedSignal.
 */
struct DirectionRecorder
{
  explicit DirectionRecorder(std::vector<DirectionRecord>& records)
  : mRecords(records)
  {
  }

  void operator()(Actor changedActor, LayoutDirection::Type changedDirection)
  {
    mRecords.push_back({changedActor, changedDirection});
  }

  std::vector<DirectionRecord>& mRecords;
};

/**
 * Creates a scene with a new surface, which the caller deletes.
 */
Dali::Integration::Scene CreateSceneWithSurface(TestRenderSurface*& surface)
{
  surface = new TestRenderSurface(Dali::PositionSize(0, 0, 480, 800));
  Graphics::RenderTargetCreateInfo rtInfo{};
  rtInfo.SetExtent({480u, 800u});
  rtInfo.SetSurface(surface);
  return Dali::Integration::Scene::New(rtInfo, Size(480.0f, 800.0f));
}

} // namespace

int UtcDaliCoreSetDefaultLayoutDirectionP(void)
{
  TestApplication application;
  tet_infoline("Testing that a root layer that inherits uses the default layout direction");

  Layer rootLayer = application.GetScene().GetRootLayer();
  Actor child     = Actor::New();
  Actor fixed     = Actor::New();
  Actor grandson  = Actor::New();
  rootLayer.Add(child);
  rootLayer.Add(fixed);
  fixed.Add(grandson);
  fixed.SetLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);

  // Before the default layout direction is set, the root layer inherits and uses LEFT_TO_RIGHT
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::INHERIT, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);

  std::vector<DirectionRecord> records;
  rootLayer.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));
  child.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));
  fixed.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));
  grandson.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);

  // The root layer still reads INHERIT, and passes the direction to the descendants that inherit
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::INHERIT, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetProperty<int>(Actor::Property::LAYOUT_DIRECTION), static_cast<int>(LayoutDirection::INHERIT), TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(fixed.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(grandson.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);

  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, rootLayer, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].direction, LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, child, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].direction, LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  // and follows the next change
  records.clear();
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::INHERIT, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);

  // An actor added afterwards inherits the direction of the root layer
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  Actor added = Actor::New();
  rootLayer.Add(added);
  DALI_TEST_EQUALS(added.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  END_TEST;
}

int UtcDaliCoreSetDefaultLayoutDirectionSameValueP(void)
{
  TestApplication application;
  tet_infoline("Testing that setting the same default layout direction notifies nothing");

  Layer rootLayer = application.GetScene().GetRootLayer();
  Actor child     = Actor::New();
  rootLayer.Add(child);

  std::vector<DirectionRecord> records;
  rootLayer.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));
  child.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));

  // LEFT_TO_RIGHT is the default layout direction before any is set
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);

  records.clear();
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  END_TEST;
}

int UtcDaliCoreSetDefaultLayoutDirectionRootSetByApplicationP(void)
{
  TestApplication application;
  tet_infoline("Testing that a root layer set to a direction keeps it when the default layout direction changes");

  Layer rootLayer = application.GetScene().GetRootLayer();
  Actor child     = Actor::New();
  rootLayer.Add(child);

  rootLayer.SetLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  std::vector<DirectionRecord> records;
  rootLayer.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));
  child.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  // The direction the root layer uses while it inherits, set as a string, is kept as well
  rootLayer.SetLayoutDirection(LayoutDirection::INHERIT);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  records.clear();
  rootLayer.SetProperty(Actor::Property::LAYOUT_DIRECTION, "LEFT_TO_RIGHT");
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliCoreSetDefaultLayoutDirectionRootInheritP(void)
{
  TestApplication application;
  tet_infoline("Testing that a root layer set back to INHERIT uses the default layout direction at once");

  Layer rootLayer = application.GetScene().GetRootLayer();
  Actor child     = Actor::New();
  rootLayer.Add(child);

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  rootLayer.SetLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);

  std::vector<DirectionRecord> records;
  rootLayer.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));
  child.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));

  rootLayer.SetLayoutDirection(LayoutDirection::INHERIT);
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::INHERIT, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].actor, rootLayer, TEST_LOCATION);
  DALI_TEST_EQUALS(records[0].direction, LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(records[1].actor, child, TEST_LOCATION);

  // From then on the root layer follows the default layout direction
  records.clear();
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(records.size(), 2u, TEST_LOCATION);

  // INHERIT set again on a root layer that inherits changes nothing
  records.clear();
  rootLayer.SetProperty(Actor::Property::LAYOUT_DIRECTION, LayoutDirection::INHERIT);
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);

  END_TEST;
}

int UtcDaliCoreSetDefaultLayoutDirectionLegacyPropertiesP(void)
{
  TestApplication application;
  tet_infoline("Testing the legacy layout direction properties on a root layer with the default layout direction");

  Layer rootLayer = application.GetScene().GetRootLayer();
  Actor child     = Actor::New();
  rootLayer.Add(child);

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  DALI_TEST_EQUALS(rootLayer.GetProperty<bool>(DevelActor::Property::INHERIT_LAYOUT_DIRECTION_LEGACY), true, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetProperty<int>(DevelActor::Property::LAYOUT_DIRECTION_LEGACY), static_cast<int>(LayoutDirection::RIGHT_TO_LEFT), TEST_LOCATION);

  // A direction set through the legacy property is kept
  rootLayer.SetProperty(DevelActor::Property::LAYOUT_DIRECTION_LEGACY, LayoutDirection::LEFT_TO_RIGHT);
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  DALI_TEST_EQUALS(rootLayer.GetProperty<bool>(DevelActor::Property::INHERIT_LAYOUT_DIRECTION_LEGACY), false, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);

  // The legacy inherit flag makes the root layer use the default layout direction at once
  rootLayer.SetProperty(DevelActor::Property::INHERIT_LAYOUT_DIRECTION_LEGACY, true);
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::INHERIT, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  // Clearing the flag keeps the direction the root layer uses
  rootLayer.SetProperty(DevelActor::Property::INHERIT_LAYOUT_DIRECTION_LEGACY, false);
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  END_TEST;
}

int UtcDaliCoreSetDefaultLayoutDirectionNewSceneP(void)
{
  TestApplication application;
  tet_infoline("Testing that the root layer of a scene created afterwards starts with the default layout direction");

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);

  TestRenderSurface*       surface = nullptr;
  Dali::Integration::Scene scene   = CreateSceneWithSurface(surface);
  DALI_TEST_CHECK(scene);

  Layer rootLayer = scene.GetRootLayer();
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::INHERIT, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  Actor child = Actor::New();
  scene.Add(child);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  rootLayer.Reset();
  child.Unparent();
  scene.RemoveSceneObject();
  scene.Discard();
  scene.Reset();
  application.SendNotification();
  application.Render(0);

  delete surface;
  END_TEST;
}

int UtcDaliCoreSetDefaultLayoutDirectionMultipleScenesP(void)
{
  TestApplication application;
  tet_infoline("Testing that each root layer keeps its direction or follows the default layout direction on its own");

  TestRenderSurface*       surface     = nullptr;
  Dali::Integration::Scene firstScene  = application.GetScene();
  Dali::Integration::Scene secondScene = CreateSceneWithSurface(surface);
  Layer                    firstRoot   = firstScene.GetRootLayer();
  Layer                    secondRoot  = secondScene.GetRootLayer();

  firstRoot.SetLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  DALI_TEST_EQUALS(firstRoot.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(secondRoot.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  // Setting one root layer back to INHERIT does not change the other
  secondRoot.SetLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  firstRoot.SetLayoutDirection(LayoutDirection::INHERIT);
  DALI_TEST_EQUALS(firstRoot.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(secondRoot.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  DALI_TEST_EQUALS(firstRoot.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(secondRoot.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);

  secondRoot.Reset();
  secondScene.RemoveSceneObject();
  secondScene.Discard();
  secondScene.Reset();
  application.SendNotification();
  application.Render(0);

  delete surface;
  END_TEST;
}

int UtcDaliCoreSetDefaultLayoutDirectionSceneDiscardedP(void)
{
  TestApplication application;
  tet_infoline("Testing that the root layer of a discarded scene does not follow the default layout direction");

  TestRenderSurface*       surface = nullptr;
  Dali::Integration::Scene scene   = CreateSceneWithSurface(surface);
  Layer                    root    = scene.GetRootLayer();

  application.SendNotification();
  application.Render(0);

  // The root layer lives on through its handle
  scene.RemoveSceneObject();
  scene.Discard();
  scene.Reset();
  application.SendNotification();
  application.Render(0);

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);
  DALI_TEST_EQUALS(root.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(application.GetScene().GetRootLayer().GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  root.Reset();
  application.SendNotification();
  application.Render(0);

  delete surface;
  END_TEST;
}

int UtcDaliCoreSetDefaultLayoutDirectionChangedInCallbackP(void)
{
  TestApplication application;
  tet_infoline("Testing a default layout direction set again from a callback while the root layers are updated");

  TestRenderSurface*       surface     = nullptr;
  Dali::Integration::Scene secondScene = CreateSceneWithSurface(surface);
  Layer                    firstRoot   = application.GetScene().GetRootLayer();
  Layer                    secondRoot  = secondScene.GetRootLayer();

  // The child is the last actor the first scene updates, so the first scene is done when the callback returns
  Actor child = Actor::New();
  firstRoot.Add(child);

  bool changed  = false;
  auto callback = [&](Actor, LayoutDirection::Type)
  {
    if(!changed)
    {
      changed = true;
      application.GetCore().SetDefaultLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
    }
  };
  child.LayoutDirectionChangedSignal().Connect(&application, callback);

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);

  // The direction set by the callback is not overwritten in the scene updated after it
  DALI_TEST_CHECK(changed);
  DALI_TEST_EQUALS(firstRoot.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);
  DALI_TEST_EQUALS(secondRoot.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);

  // The default layout direction is the one the callback set
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  DALI_TEST_EQUALS(secondRoot.GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);

  secondRoot.Reset();
  secondScene.RemoveSceneObject();
  secondScene.Discard();
  secondScene.Reset();
  application.SendNotification();
  application.Render(0);

  delete surface;
  END_TEST;
}

int UtcDaliCoreSetDefaultLayoutDirectionSceneChangedInCallbackP(void)
{
  TestApplication application;
  tet_infoline("Testing scenes created and discarded from a callback while the root layers are updated");

  TestRenderSurface*       discardedSurface = nullptr;
  TestRenderSurface*       createdSurface   = nullptr;
  Dali::Integration::Scene discardedScene   = CreateSceneWithSurface(discardedSurface);
  Dali::Integration::Scene createdScene;

  Layer firstRoot = application.GetScene().GetRootLayer();
  Actor child     = Actor::New();
  firstRoot.Add(child);

  auto callback = [&](Actor, LayoutDirection::Type)
  {
    if(!createdScene)
    {
      createdScene = CreateSceneWithSurface(createdSurface);
      discardedScene.RemoveSceneObject();
      discardedScene.Discard();
      discardedScene.Reset();
    }
  };
  child.LayoutDirectionChangedSignal().Connect(&application, callback);

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);

  // The scene created by the callback starts with the new default layout direction
  DALI_TEST_CHECK(createdScene);
  DALI_TEST_CHECK(!discardedScene);
  DALI_TEST_EQUALS(firstRoot.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(createdScene.GetRootLayer().GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  DALI_TEST_EQUALS(createdScene.GetRootLayer().GetEffectiveLayoutDirection(), LayoutDirection::LEFT_TO_RIGHT, TEST_LOCATION);

  createdScene.RemoveSceneObject();
  createdScene.Discard();
  createdScene.Reset();
  application.SendNotification();
  application.Render(0);

  delete discardedSurface;
  delete createdSurface;
  END_TEST;
}

int UtcDaliCoreSetDefaultLayoutDirectionN(void)
{
  TestApplication application;
  tet_infoline("Testing that a value that is not LEFT_TO_RIGHT or RIGHT_TO_LEFT is ignored as the default layout direction");

  Layer rootLayer = application.GetScene().GetRootLayer();
  Actor child     = Actor::New();
  rootLayer.Add(child);
  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::RIGHT_TO_LEFT);

  std::vector<DirectionRecord> records;
  rootLayer.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));
  child.LayoutDirectionChangedSignal().Connect(&application, DirectionRecorder(records));

  application.GetCore().SetDefaultLayoutDirection(LayoutDirection::INHERIT);
  application.GetCore().SetDefaultLayoutDirection(static_cast<LayoutDirection::Type>(3));
  DALI_TEST_EQUALS(records.size(), 0u, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetLayoutDirection(), LayoutDirection::INHERIT, TEST_LOCATION);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);
  DALI_TEST_EQUALS(child.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  // The default layout direction is still RIGHT_TO_LEFT
  rootLayer.SetLayoutDirection(LayoutDirection::LEFT_TO_RIGHT);
  rootLayer.SetLayoutDirection(LayoutDirection::INHERIT);
  DALI_TEST_EQUALS(rootLayer.GetEffectiveLayoutDirection(), LayoutDirection::RIGHT_TO_LEFT, TEST_LOCATION);

  END_TEST;
}

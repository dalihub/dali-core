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

// CLASS HEADER
#include <dali/internal/event/actors/actor-language-table.h>

// INTERNAL INCLUDES
#include <dali/integration-api/string-utils.h>
#include <dali/internal/event/actors/actor-impl.h>
#include <dali/internal/event/common/thread-local-storage.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace
{
/**
 * Sets a flag while the scope is alive, and clears it on exit (also when a callback throws).
 */
struct FlagScope
{
  explicit FlagScope(bool& flag)
  : mFlag(flag)
  {
    mFlag = true;
  }

  ~FlagScope()
  {
    mFlag = false;
  }

  bool& mFlag;
};
} // unnamed namespace

ActorLanguageTable* ActorLanguageTable::Get()
{
  ThreadLocalStorage* tls = ThreadLocalStorage::GetInternal();
  return tls ? &tls->GetActorLanguageTable() : nullptr;
}

ActorLanguageTable::ActorLanguageTable()  = default;
ActorLanguageTable::~ActorLanguageTable() = default;

void ActorLanguageTable::SetExplicitLanguage(const Actor& actor, ConstString language)
{
  mExplicitLanguages[&actor] = language;
}

void ActorLanguageTable::ClearExplicitLanguage(const Actor& actor)
{
  mExplicitLanguages.erase(&actor);
}

ConstString ActorLanguageTable::GetExplicitLanguage(const Actor& actor) const
{
  const auto iter = mExplicitLanguages.find(&actor);
  return (iter != mExplicitLanguages.end()) ? iter->second : ConstString();
}

ConstString ActorLanguageTable::FindLanguage(const Actor& actor, ConstString fallback) const
{
  // Without any explicit language, no parent traversal is needed.
  if(!mExplicitLanguages.empty())
  {
    for(const Actor* current = &actor; current != nullptr; current = current->GetParent())
    {
      if(current->HasExplicitLanguage())
      {
        return GetExplicitLanguage(*current);
      }
    }
  }
  return fallback;
}

ConstString ActorLanguageTable::GetInheritedLanguage(const Actor& actor) const
{
  return FindLanguage(actor, ConstString());
}

ConstString ActorLanguageTable::GetEffectiveLanguage(const Actor& actor) const
{
  return FindLanguage(actor, mDefaultLanguage);
}

Dali::DevelActor::LanguageChangedSignalType& ActorLanguageTable::LanguageChangedSignal(Actor& actor)
{
  auto [iter, inserted] = mSignalEntries.try_emplace(&actor);
  if(inserted)
  {
    iter->second.lastNotifiedLanguage = GetEffectiveLanguage(actor);
    if(iter->second.lastNotifiedLanguage != mDefaultLanguage)
    {
      ++mDifferentLastNotifiedCount;
    }
  }
  return iter->second.changedSignal;
}

ConstString ActorLanguageTable::GetLastNotifiedLanguage(Actor& actor) const
{
  const auto iter = mSignalEntries.find(&actor);
  return (iter != mSignalEntries.end()) ? iter->second.lastNotifiedLanguage : ConstString();
}

bool ActorLanguageTable::IsTraversalRequired() const
{
  return !mSignalEntries.empty() && (!mExplicitLanguages.empty() || mDifferentLastNotifiedCount > 0u);
}

void ActorLanguageTable::Emit(const ActorContainer& actors)
{
  for(const auto& actor : actors)
  {
    EmitIfChanged(*actor);
  }
}

void ActorLanguageTable::SetDefaultLanguage(ConstString language)
{
  if(language.IsEmpty())
  {
    language.Clear();
  }
  if(language == mDefaultLanguage)
  {
    return;
  }

  // The first default language is stored without notification.
  const bool notify        = mDefaultLanguageReceived;
  mDefaultLanguage         = language;
  mDefaultLanguageReceived = true;

  // Collect first and emit afterwards: callbacks may add or remove entries.
  // The count depends on the default language, so count it again against the new one.
  ActorContainer changedActors;
  mDifferentLastNotifiedCount = 0u;
  for(auto& [actor, entry] : mSignalEntries)
  {
    const ConstString effectiveLanguage = GetEffectiveLanguage(*actor);
    if(effectiveLanguage != entry.lastNotifiedLanguage)
    {
      if(!notify)
      {
        entry.lastNotifiedLanguage = effectiveLanguage;
      }
      else if(actor->ReferenceCount() > 0u) // Skip an actor whose destructor is running
      {
        changedActors.push_back(ActorPtr(actor));
      }
    }
    if(entry.lastNotifiedLanguage != mDefaultLanguage)
    {
      ++mDifferentLastNotifiedCount;
    }
  }

  Emit(changedActors);
}

void ActorLanguageTable::RemoveActor(Actor& actor)
{
  mExplicitLanguages.erase(&actor);

  const auto iter = mSignalEntries.find(&actor);
  if(iter != mSignalEntries.end())
  {
    if(iter->second.lastNotifiedLanguage != mDefaultLanguage)
    {
      --mDifferentLastNotifiedCount;
    }
    mSignalEntries.erase(iter); // Destroying the signal disconnects its callbacks
  }
}

void ActorLanguageTable::SetLastNotifiedLanguage(SignalEntry& entry, ConstString language)
{
  if(entry.lastNotifiedLanguage != mDefaultLanguage)
  {
    --mDifferentLastNotifiedCount;
  }
  if(language != mDefaultLanguage)
  {
    ++mDifferentLastNotifiedCount;
  }
  entry.lastNotifiedLanguage = language;
}

void ActorLanguageTable::EmitIfChanged(Actor& actor)
{
  const auto iter = mSignalEntries.find(&actor);
  if(iter == mSignalEntries.end() || iter->second.emitting)
  {
    // No signal, or a callback of this signal is running: that emission checks the language again
    // after the callback returns.
    return;
  }

  // The entry stays valid while callbacks add or erase other entries; it is erased only by ~Actor,
  // which cannot run while the caller holds the actor.
  SignalEntry& entry = iter->second;
  FlagScope    emittingScope(entry.emitting);
  for(ConstString language = GetEffectiveLanguage(actor); language != entry.lastNotifiedLanguage; language = GetEffectiveLanguage(actor))
  {
    SetLastNotifiedLanguage(entry, language);
    if(!entry.changedSignal.Empty())
    {
      Dali::Actor handle(&actor);
      entry.changedSignal.Emit(handle, Integration::ToDaliStringView(language.GetStringView()));
    }
  }
}

} // namespace Internal

} // namespace DALI_NAMESPACE

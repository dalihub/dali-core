#ifndef DALI_INTERNAL_ACTOR_LANGUAGE_TABLE_H
#define DALI_INTERNAL_ACTOR_LANGUAGE_TABLE_H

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
#include <unordered_map>

// INTERNAL INCLUDES
#include <dali/internal/common/const-string.h>
#include <dali/internal/event/actors/actor-declarations.h>
#include <dali/public-api/actors/actor.h>

namespace DALI_NAMESPACE
{
namespace Internal
{
/**
 * @brief Stores the explicit languages and the language changed signals of the actors, the default language and
 * the default layout direction.
 *
 * Owned by Core and used on the event thread only. An actor marks its entries with Actor::HasExplicitLanguage()
 * and Actor::HasLanguageSignal(), so Actor does not grow. Languages are uniqued ConstStrings; an empty language
 * is always the empty ConstString, so comparing two languages compares the strings.
 */
class ActorLanguageTable
{
public:
  /**
   * @brief Gets the table of the Core running on this thread.
   * @return The table, or nullptr if no Core is running on this thread (e.g. during or after Core destruction)
   */
  static ActorLanguageTable* Get();

  /**
   * @brief Constructor.
   */
  ActorLanguageTable();

  /**
   * @brief Destructor.
   */
  ~ActorLanguageTable();

  /**
   * @brief Sets the explicit language of an actor.
   * @param[in] actor The actor
   * @param[in] language The language, not empty
   */
  void SetExplicitLanguage(const Actor& actor, ConstString language);

  /**
   * @brief Clears the explicit language of an actor.
   * @param[in] actor The actor
   */
  void ClearExplicitLanguage(const Actor& actor);

  /**
   * @brief Gets the explicit language of an actor.
   * @param[in] actor The actor
   * @return The explicit language, or an empty string if the actor has none
   */
  ConstString GetExplicitLanguage(const Actor& actor) const;

  /**
   * @brief Gets the first explicit language from the actor up through its ancestors.
   * @param[in] actor The actor, included in the search
   * @return The explicit language, or an empty string if none is set
   */
  ConstString GetInheritedLanguage(const Actor& actor) const;

  /**
   * @brief Gets the effective language of an actor: the first explicit language from the actor up through
   * its ancestors, or the default language.
   * @param[in] actor The actor
   * @return The effective language
   */
  ConstString GetEffectiveLanguage(const Actor& actor) const;

  /**
   * @brief Gets the default language.
   * @return The default language, or an empty string before the first SetDefaultLanguage()
   */
  ConstString GetDefaultLanguage() const
  {
    return mDefaultLanguage;
  }

  /**
   * @brief Gets the language changed signal of an actor, creating it on the first call.
   * The value last notified starts as the effective language of the actor at the first call.
   * @param[in] actor The actor
   * @return The signal, which stays at the same address until the actor is destroyed
   */
  Dali::Actor::LanguageChangedSignalType& LanguageChangedSignal(Actor& actor);

  /**
   * @brief Gets the language last notified to an actor.
   * @param[in] actor The actor
   * @return The language, or an empty string if the actor has no signal
   */
  ConstString GetLastNotifiedLanguage(Actor& actor) const;

  /**
   * @brief Queries whether a traversal can find a language to notify.
   * @return False if no actor has a signal, or if no actor has an explicit language and every language last
   *         notified equals the default language
   */
  bool IsTraversalRequired() const;

  /**
   * @brief Emits the language changed signal of the actors, in order, whose effective language differs from
   * the language last notified to them. The effective language is computed right before each emission.
   * @param[in] actors The actors collected by a traversal or by SetDefaultLanguage()
   */
  void Emit(const ActorContainer& actors);

  /**
   * @copydoc Dali::Integration::Core::SetDefaultLanguage()
   */
  void SetDefaultLanguage(ConstString language);

  /**
   * @brief Gets the default layout direction, which a root layer that inherits its layout direction uses.
   * @return The default layout direction; LayoutDirection::LEFT_TO_RIGHT before the first SetDefaultLayoutDirection()
   */
  LayoutDirection::Type GetDefaultLayoutDirection() const
  {
    return mDefaultLayoutDirection;
  }

  /**
   * @brief Stores the default layout direction. The root layers are not updated here.
   * @param[in] direction LayoutDirection::LEFT_TO_RIGHT or LayoutDirection::RIGHT_TO_LEFT
   */
  void SetDefaultLayoutDirection(LayoutDirection::Type direction)
  {
    mDefaultLayoutDirection = direction;
  }

  /**
   * @brief Removes the entries of an actor being destroyed.
   * @param[in] actor The actor
   */
  void RemoveActor(Actor& actor);

  /**
   * @brief Gets the number of actors that have an explicit language.
   * @return The number of actors
   */
  uint32_t GetExplicitLanguageCount() const
  {
    return static_cast<uint32_t>(mExplicitLanguages.size());
  }

  /**
   * @brief Gets the number of actors that have a language changed signal.
   * @return The number of actors
   */
  uint32_t GetLanguageSignalCount() const
  {
    return static_cast<uint32_t>(mSignalEntries.size());
  }

  /**
   * @brief Gets the number of signals whose language last notified differs from the default language.
   * @return The number of signals
   */
  uint32_t GetDifferentLastNotifiedCount() const
  {
    return mDifferentLastNotifiedCount;
  }

private:
  /**
   * @brief Finds the nearest explicit language, or returns the supplied fallback.
   */
  ConstString FindLanguage(const Actor& actor, ConstString fallback) const;

  struct SignalEntry
  {
    Dali::Actor::LanguageChangedSignalType changedSignal;        ///< The signal of the actor
    ConstString                            lastNotifiedLanguage; ///< The language last notified to the actor
    bool                                   emitting{false};      ///< Whether a callback of the signal is running
  };

  /**
   * @brief Sets the language last notified to a signal, keeping mDifferentLastNotifiedCount.
   * @param[in,out] entry The signal entry
   * @param[in] language The language
   */
  void SetLastNotifiedLanguage(SignalEntry& entry, ConstString language);

  /**
   * @brief Emits the signal of an actor until the language last notified equals its effective language.
   * @param[in] actor The actor
   */
  void EmitIfChanged(Actor& actor);

  ActorLanguageTable(const ActorLanguageTable&)            = delete;
  ActorLanguageTable& operator=(const ActorLanguageTable&) = delete;

private:
  std::unordered_map<const Actor*, ConstString> mExplicitLanguages;                                      ///< Explicit language of each actor, never empty
  std::unordered_map<Actor*, SignalEntry>       mSignalEntries;                                          ///< Signal and language last notified of each actor
  ConstString                                   mDefaultLanguage;                                        ///< The default language
  uint32_t                                      mDifferentLastNotifiedCount{0u};                         ///< Signals whose language last notified differs from mDefaultLanguage
  bool                                          mDefaultLanguageReceived{false};                         ///< Whether a non-empty default language has been received
  LayoutDirection::Type                         mDefaultLayoutDirection{LayoutDirection::LEFT_TO_RIGHT}; ///< The default layout direction
};

} // namespace Internal

} // namespace DALI_NAMESPACE

#endif // DALI_INTERNAL_ACTOR_LANGUAGE_TABLE_H
